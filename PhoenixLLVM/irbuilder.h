#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <cassert>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>
#include <filesystem>
#include <Windows.h>

#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/Verifier.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/LegacyPassManager.h>

#include <llvm/Support/raw_ostream.h>
#include <llvm/Support/TargetSelect.h>
#include <llvm/Support/FileSystem.h>

#include <llvm/Target/TargetMachine.h>
#include <llvm/MC/TargetRegistry.h>
#include <llvm/TargetParser/Host.h>

#include<unordered_map>
#include "ast.h"
#include "Semantic.h"

// ============================================================
// LINKER
// ============================================================

class Linker
{
public:

    static bool invoke(std::filesystem::path objectPath, std::filesystem::path executablePath)
    {
        const std::wstring linkerPath =
            L"C:\\Program Files\\Microsoft Visual Studio\\2022\\Community\\VC\\Tools\\MSVC\\14.44.35207\\bin\\Hostx64\\x64\\link.exe";

        const std::wstring libraryPaths =
            L"C:\\Program Files\\Microsoft Visual Studio\\2022\\Community\\VC\\Tools\\MSVC\\14.44.35207\\lib\\x64;"
            L"C:\\Program Files (x86)\\Windows Kits\\10\\Lib\\10.0.26100.0\\ucrt\\x64;"
            L"C:\\Program Files (x86)\\Windows Kits\\10\\Lib\\10.0.26100.0\\um\\x64";

        // Configure the library search paths.
        if (!SetEnvironmentVariableW(L"LIB", libraryPaths.c_str()))
        {
            std::wcerr << L"Failed to configure linker libraries: "
                << GetLastError() << L'\n';

            return false;
        }

        std::wstring command =
            L"\"" + linkerPath + L"\" "
            L"\"" + objectPath.wstring() + L"\" "
            L"/OUT:\"" + executablePath.wstring() + L"\" "
            L"/SUBSYSTEM:CONSOLE "
            L"/NODEFAULTLIB "
            L"libcmt.lib "
            L"libvcruntime.lib "
            L"libucrt.lib "
            L"kernel32.lib";


        std::vector<wchar_t> commandBuffer(
            command.begin(),
            command.end()
        );

        commandBuffer.push_back(L'\0');

        // Get working directory.
        wchar_t currentDirectory[MAX_PATH];

        if (!GetCurrentDirectoryW(MAX_PATH, currentDirectory))
        {
            std::wcerr << L"Failed to get working directory: "
                << GetLastError() << L'\n';

            return false;
        }


        STARTUPINFOW startupInfo{};
        startupInfo.cb = sizeof(startupInfo);

        startupInfo.dwFlags |= STARTF_USESTDHANDLES;

        HANDLE nullHandle = CreateFileW(
            L"NUL",
            GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        );

        startupInfo.hStdOutput = nullHandle;
        startupInfo.hStdError = nullHandle;
        startupInfo.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

        PROCESS_INFORMATION processInfo{};

        // Launch linker.
        BOOL success = CreateProcessW(
            linkerPath.c_str(),
            commandBuffer.data(),
            nullptr,
            nullptr,
            FALSE,
            0,
            nullptr,
            currentDirectory,
            &startupInfo,
            &processInfo
        );

        if (!success)
        {
            std::wcerr << L"Failed to launch linker: "
                << GetLastError() << L'\n';

            return false;
        }

        // Wait for linker.
        DWORD waitResult = WaitForSingleObject(
            processInfo.hProcess,
            INFINITE
        );

        if (waitResult != WAIT_OBJECT_0)
        {
            std::wcerr << L"Failed while waiting for linker: "
                << GetLastError() << L'\n';

            CloseHandle(processInfo.hProcess);
            CloseHandle(processInfo.hThread);

            return false;
        }

        // Retrieve linker exit code.
        DWORD exitCode = 1;

        BOOL exitCodeRetrieved = GetExitCodeProcess(
            processInfo.hProcess,
            &exitCode
        );

        CloseHandle(processInfo.hProcess);
        CloseHandle(processInfo.hThread);

        if (!exitCodeRetrieved)
        {
            std::wcerr << L"Failed to retrieve linker exit code: "
                << GetLastError() << L'\n';

            return false;
        }

        if (exitCode != 0)
        {
            std::wcerr << L"Linker failed with exit code: "
                << exitCode << L'\n';

            return false;
        }

        std::wcout << L"\nCompiled Succesfully!\n\n";

        return true;
    }
};


struct VariableSymbolIR {
    std::string name;
    bool _mutable;
    Type type;
    expr exp_value;
};


// ============================================================
// CODE GENERATOR
// ============================================================

class CodeGenerator
{
private:
    std::unordered_map<std::string, VariableSymbolIR> variables;
    llvm::LLVMContext _context;
    llvm::Module _module;
    llvm::IRBuilder<> _builder;
    checker checker_instance;
    llvm::FunctionCallee _printf;
    llvm::Value* _formatString = nullptr;
    std::unordered_map<std::string, llvm::Function*> _functions;
public:

    CodeGenerator()
        : _context(),
        _module("Phoenix Language", _context),
        _builder(_context)
    {
        llvm::InitializeNativeTarget();
        llvm::InitializeNativeTargetAsmPrinter();
    }


    void generate(const program& program, const std::filesystem::path& outputPath)
    {
        for (const auto& item : program.n_modules)
        {
            if (auto* fio = dynamic_cast<const fio_decl*>(item.get()))
                declare_fio(*fio);
            if (auto* m = dynamic_cast<const module_decl_node*>(item.get()))
                visit_module_dec(*m);
        }
        for (const auto& item : program.n_modules)
        {
            if (auto* fio = dynamic_cast<const fio_decl*>(item.get()))
                define_fio(*fio);
        }

        //_module.print(llvm::outs(), nullptr);
        if(!linking_excuting(outputPath))
            return;
    }
    bool linking_excuting(const std::filesystem::path& outputPath)
    {

        // ----------------------------------------------------
        // 3. Verify LLVM module
        // ----------------------------------------------------

        if (llvm::verifyModule(_module, &llvm::errs()))
        {
            llvm::errs() << "LLVM Module verification failed!\n";
            return false;
        }


        // ----------------------------------------------------
        // 4. Configure target
        // ----------------------------------------------------

        std::string targetTriple =
            llvm::sys::getDefaultTargetTriple();

        _module.setTargetTriple(targetTriple);

        std::string error;

        const llvm::Target* target =
            llvm::TargetRegistry::lookupTarget(
                targetTriple,
                error
            );

        if (!target)
        {
            llvm::errs() << error << '\n';
            return false;
        }

        llvm::TargetOptions options;

        std::unique_ptr<llvm::TargetMachine> targetMachine(
            target->createTargetMachine(
                targetTriple,
                    "generic",
                    "",
                    options,
                    std::nullopt
                    )
                    );

                    if (!targetMachine)
                    {
                        llvm::errs() << "Failed to create TargetMachine!\n";
                        return false;
                    }

                    _module.setDataLayout(
                        targetMachine->createDataLayout()
                    );

                    // ----------------------------------------------------
                    // 5. Generate object file
                    // ----------------------------------------------------

                    std::error_code errorCode;

                    std::filesystem::path objectPath = outputPath;
                    objectPath.replace_extension(".obj");

                    std::filesystem::path executablePath = outputPath;
                    executablePath.replace_extension(".exe");

                    llvm::raw_fd_ostream output(
                        objectPath.string(),
                        errorCode,
                        llvm::sys::fs::OF_None
                    );

                    if (errorCode)
                    {
                        llvm::errs() << "Could not open output file: "
                            << errorCode.message() << '\n';

                        return false;
                    }

                    llvm::legacy::PassManager pass;

                    if (targetMachine->addPassesToEmitFile(
                        pass,
                        output,
                        nullptr,
                        llvm::CodeGenFileType::ObjectFile
                    ))
                    {
                        llvm::errs() << "TargetMachine cannot emit object files!\n";
                        return false;
                    }

                    pass.run(_module);

                    output.flush();
                    output.close();

                    // ----------------------------------------------------
                    // 6. Link object file into executable
                    // ----------------------------------------------------

                    if (!Linker::invoke(objectPath, executablePath))
                    {
                        llvm::errs() << "Executable generation failed!\n";
                        return false;
                    }
                    return true;
    }
    void declare_fio(const fio_decl& fio)
    {
        llvm::FunctionType* type = llvm::FunctionType::get(get_type(fio.ret), false);
        std::string llvmName = fio.ident.value;
        llvm::Function* function = llvm::Function::Create(type,llvm::Function::ExternalLinkage,llvmName,_module);
        _functions[fio.ident.value] = function;
    }
    void define_fio(const fio_decl& fio)
    {
        llvm::Function* function = _functions.at(fio.ident.value);
        llvm::BasicBlock* entry = llvm::BasicBlock::Create( _context,"entry",function);
        _builder.SetInsertPoint(entry);
        auto returned = visit_block(*fio.block);
        if (fio.ret == Type::Void && !returned) {
            _builder.CreateRetVoid();
        }
    }
    void visit_fio_call(const fio_call& call)
    {
        if (!call.ref) {
            std::cout << "ERROR: call.ref is nullptr\n";
            return;
        }
        llvm::Function* function =_functions.at(call.ref->ident.value);
        _builder.CreateCall(function, {});
    }
    // ========================================================
    // AST VISITORS
    // ========================================================
    bool visit_block(const block_node& item) {
        bool Return = false;
        for (const auto& b : item.items) {
            if (Return) {
                return Return;
            }
            if (auto p = dynamic_cast<const print_call*>(&(*b))) {
                visit_print(*p);
            }
            if (auto c = dynamic_cast<const fio_call*>(&(*b))) {
                visit_fio_call(*c);
            }
            if (auto r = dynamic_cast<const return_stmt*>(&(*b))) {
                visit_return(*r);
                Return = true;
            }
            if (auto r = dynamic_cast<const module_assignment*>(&(*b))) {
                visit_assignment(*r);
            }
        }
        return Return;
    }
    void visit_return(const return_stmt& item) {
        if (item.exp == nullptr) {
            _builder.CreateRetVoid();
            return;
        }
        int expr =  std::stoi(item.exp->value.value);
        
        if (!_builder.GetInsertBlock()->getTerminator()) {
            
            _builder.CreateRet(_builder.getInt32(expr));

        }
    }
    void visit_print(const print_call& statement)
    {
        llvm::FunctionType* printfType = llvm::FunctionType::get(_builder.getInt32Ty(),_builder.getInt8Ty()->getPointerTo(),true);
        _printf = _module.getOrInsertFunction("printf",printfType);

        if (!statement.t_exp)
            return;


        llvm::Value* value;

        if (statement.t_exp->type == Type::Undefined) {
            statement.t_exp->type = variables[statement.t_exp->value.value].type;
            auto t = variables[statement.t_exp->value.value].exp_value;
            value = get_expression(t,true, statement.t_exp->value.value);
        }
        else {
            value = get_expression(*statement.t_exp.get(),false);
        }

        llvm::Value* _formatString = get_format_string(statement.t_exp->type,statement.newLine);

        assert(_formatString != nullptr);
        assert(_printf.getCallee() != nullptr);
        _builder.CreateCall(_printf,{ _formatString, value });
    }
    void visit_module_dec(const module_decl_node& item) {
        auto exp = std::make_unique<expr>();
        if (item.t_exp != nullptr) {
            exp->value = item.t_exp->value;
            exp->type = item.t_exp->type;
        }
        else {
            //assign defualt value based on type
            //get defulat values function later
            exp->value.value = get_defualt_uninitialized(item.t_type);;
        }
        variables.insert(std::make_pair(item.t_ident.value, VariableSymbolIR{ item.t_ident.value,item.t_mutability,item.t_type,*exp }));
    }
    void visit_assignment(const module_assignment& item) {
        variables[item.t_ident.value].exp_value.value.value = item.t_exp->value.value;
    }
    std::string get_defualt_uninitialized(Type t) {

        switch (t) {
            case Type::Int:
                return "0";
            case Type::Bool:
                return "0";
            case Type::Char:
            case Type::String:
                return "";
            case Type::Float:
                return "0";
            default :
                return "";
        }

    }
    llvm::Type* get_type(Type t) {

        switch (t) {
        case Type::Int:
            return _builder.getInt32Ty();
        case Type::Bool:
            return _builder.getInt1Ty();
        case Type::Char:
            return _builder.getInt8Ty();
        case Type::String:
            return llvm::PointerType::getUnqual(_context);
        case Type::Float:
            return _builder.getFloatTy();;
        case Type::Void:
            return _builder.getVoidTy();
        default:
            return nullptr;
        }
    }
    llvm::Value* get_format_string(Type t,bool newLine) {
        switch (t)
        {
        case Int:
            return _builder.CreateGlobalStringPtr(newLine ? "%d\n" : "%d");
        case Char:
            return _builder.CreateGlobalStringPtr(newLine ? "%c\n" : "%c");
        case Float :
            return _builder.CreateGlobalStringPtr(newLine ? "%g\n" : "%g");
        case Bool :
            return _builder.CreateGlobalStringPtr(newLine ? "%c\n" : "%c");
        case String:
            return _builder.CreateGlobalStringPtr(newLine ? "%s\n" : "%s");
        default:
            throw std::runtime_error("Unsupported print type");
        }
    }
    llvm::Value* get_expression(const expr& e,bool fromTable,const std::string add = "") {

        auto exp = fromTable ? variables[add].exp_value : e;
        switch (exp.type) {
        case Int:
            if (exp.value.kind == token_kind::lit_int) {
                return _builder.getInt32(std::stoi(exp.value.value));
            }
            else {
                return _builder.getInt32(std::stoi(variables[exp.value.value].exp_value.value.value));
            }

        case Float:
            if (exp.value.kind == token_kind::lit_float) {
                return _builder.CreateFPExt(llvm::ConstantFP::get(llvm::Type::getFloatTy(_context), std::stof(exp.value.value)), llvm::Type::getDoubleTy(_context));
            }
            else {
                return _builder.CreateFPExt(llvm::ConstantFP::get(llvm::Type::getFloatTy(_context), std::stof(variables[exp.value.value].exp_value.value.value)), llvm::Type::getDoubleTy(_context));
            }
        case Char:
            if (exp.value.kind == token_kind::lit_char) {
                return _builder.getInt8(std::stoi(exp.value.value));
            }
            else {
                return _builder.getInt8(std::stoi(variables[exp.value.value].exp_value.value.value));
            }

        case Bool:
            if (exp.value.kind == token_kind::kw_true) {
                return _builder.CreateGlobalStringPtr("True");
            }
            if (exp.value.kind == token_kind::kw_false) {
                return _builder.CreateGlobalStringPtr("False");
            }
            else {
                if (std::stoi(variables[exp.value.value].exp_value.value.value) == 1)
                    return _builder.CreateGlobalStringPtr("True");
                else
                    return _builder.CreateGlobalStringPtr("False");
            }
        case String:
            return _builder.CreateGlobalStringPtr(exp.value.value);
        }
    }
};
