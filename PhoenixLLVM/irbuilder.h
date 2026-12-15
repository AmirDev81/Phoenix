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


// ============================================================
// CODE GENERATOR
// ============================================================

class CodeGenerator
{
private:
    std::unordered_map<std::string, VariableSymbol> variables;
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
        llvm::FunctionType* type = llvm::FunctionType::get(getType(fio.ret), false);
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
        llvm::FunctionType* printfType =
            llvm::FunctionType::get(
                _builder.getInt32Ty(),
                _builder.getInt8Ty()->getPointerTo(),
                true
            );

        _printf = _module.getOrInsertFunction(
            "printf",
            printfType
        );

        if (!statement.t_exp)
            return;

        int a = 0;
        if (statement.t_exp->value.kind == token_kind::lit_int) {
            a = std::stoi(statement.t_exp->value.value);
        }
        else {
            a = std::stoi(variables[statement.t_exp->value.value].exp_value.value.value);
        }

        llvm::Value* number = _builder.getInt32(a);
        llvm::Constant* formatString = llvm::ConstantDataArray::getString(_context,statement.newLine ? "%d\n" : "%d",true);


        auto* globalString = new llvm::GlobalVariable(
            _module,
            formatString->getType(),
            true,
            llvm::GlobalValue::PrivateLinkage,
            formatString,
            ".str"
        );

        _formatString = llvm::ConstantExpr::getPointerCast(globalString,_builder.getInt8Ty()->getPointerTo() );
        assert(_formatString != nullptr);
        assert(_printf.getCallee() != nullptr);
        _builder.CreateCall(_printf,{ _formatString, number });
    }
    void visit_module_dec(const module_decl_node& item) {
        auto exp = std::make_unique<expr>();
        if (item.t_exp != nullptr) {
            exp->value = item.t_exp->value;
        }
        else {
            //assign defualt value based on type
            //get defulat values function later
            exp->value.value = "0";
        }
        variables.insert(std::make_pair(item.t_ident.value, VariableSymbol{ item.t_ident.value,item.t_mutability,item.t_type,*exp }));
    }

    void visit_assignment(const module_assignment& item) {
        variables[item.t_ident.value].exp_value.value.value = item.t_exp->value.value;

    }

    llvm::Type* getType(Type t) {
        if (t == Type::Int)
            return _builder.getInt32Ty();
        return _builder.getVoidTy();

    }
};
