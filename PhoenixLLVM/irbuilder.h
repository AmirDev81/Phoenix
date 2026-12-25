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
#include <cstdint>

#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/Verifier.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/LegacyPassManager.h>
#include <llvm/IR/GlobalVariable.h>
#include <llvm/IR/BasicBlock.h>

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
    llvm::Value* storage = nullptr;
};


// ============================================================
// CODE GENERATOR
// ============================================================

class CodeGenerator
{
private:
    std::unordered_map<std::string, VariableSymbolIR> global_variables;
    std::vector<const module_decl_node*> _global_initializers;
    std::unordered_map<std::string, VariableSymbolIR> local_variables;
    std::unordered_map<std::string, llvm::Function*> _functions;
    llvm::LLVMContext _context;
    llvm::Module _module;
    llvm::IRBuilder<> _builder;
    checker checker_instance;
    llvm::FunctionCallee _printf;
    llvm::Value* _formatString = nullptr;
public:

    CodeGenerator()
        : _context(),
        _module("Phoenix Language", _context),
        _builder(_context)
    {
        llvm::InitializeNativeTarget();
        llvm::InitializeNativeTargetAsmPrinter();
    }

    void initialize_globals()
    {
        for (const module_decl_node* declaration : _global_initializers)
        {
            if (!declaration->t_exp)
                continue;

            auto& symbol =
                global_variables.at(declaration->t_ident.value);

            llvm::Value* value = get_expression(*declaration->t_exp);

            _builder.CreateStore(value, symbol.storage);
        }
    }
    void generate(const program& program, const std::filesystem::path& outputPath)
    {
        define_printf();
        // Declare all functions first.
        for (const auto& item : program.n_modules)
        {
            if (auto* fio = dynamic_cast<const forge_decl*>(item.get()))
                declare_fio(*fio);
        }

        // Create all global storage.
        for (const auto& item : program.n_modules)
        {
            if (auto* global =
                dynamic_cast<const module_decl_node*>(item.get()))
            {
                visit_module_dec(*global);
                _global_initializers.push_back(global);
            }
        }

        // Generate function bodies.
        for (const auto& item : program.n_modules)
        {
            if (auto* fio = dynamic_cast<const forge_decl*>(item.get()))
                define_fio(*fio);
        }

        if (!linking_excuting(outputPath))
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
    void declare_fio(const forge_decl& fio)
    {
        llvm::FunctionType* type = llvm::FunctionType::get(get_type(fio.ret), false);
        std::string llvmName = fio.ident.value;
        llvm::Function* function = llvm::Function::Create(type,llvm::Function::ExternalLinkage,llvmName,_module);
        _functions[fio.ident.value] = function;
    }
    void define_fio(const forge_decl& fio)
    {
        local_variables.clear();

        llvm::Function* function = _functions.at(fio.ident.value);

        llvm::BasicBlock* entry =
            llvm::BasicBlock::Create(_context, "entry", function);

        _builder.SetInsertPoint(entry);

        if (fio.ident.value == "main")
            initialize_globals();

        auto returned = visit_block(*fio.block);

        if (fio.ret == Type::Void && !returned)
            _builder.CreateRetVoid();
    }
    void visit_fio_call(const forge_call& call)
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
    bool visit_block(const block_node& item)
    {
        bool returned = false;

        for (const auto& b : item.items)
        {
            if (returned)
                break;

            if (auto* declaration =
                dynamic_cast<const local_decl_node*>(b.get()))
            {
                visit_local_decl(*declaration);
            }
            else if (auto* p =
                dynamic_cast<const print_call*>(b.get()))
            {
                visit_print(*p);
            }
            else if (auto* c =
                dynamic_cast<const forge_call*>(b.get()))
            {
                visit_fio_call(*c);
            }
            else if (auto* r =
                dynamic_cast<const return_stmt*>(b.get()))
            {
                visit_return(*r);
                returned = true;
            }
            else if (auto* a =
                dynamic_cast<const assignment_expr*>(b.get()))
            {
                visit_assignment(*a);
            }
        }

        return returned;
    }
    void visit_return(const return_stmt& item)
    {
        if (!item.exp)
        {
            _builder.CreateRetVoid();
            return;
        }

        llvm::Value* value = get_expression(*item.exp);

        if (!_builder.GetInsertBlock()->getTerminator())
            _builder.CreateRet(value);
    }
    void visit_print(const print_call& statement)
    {
        if (!statement.t_exp)
            return;



        Type type = statement.t_exp->type;

        llvm::Value* value = get_expression(*statement.t_exp);

        if (type == Type::Float)
        {
            value = _builder.CreateFPExt(
                value,
                llvm::Type::getDoubleTy(_context)
            );
        }

        if (type == Type::Bool)
        {
            value = _builder.CreateSelect(
                value,
                _builder.CreateGlobalStringPtr("True"),
                _builder.CreateGlobalStringPtr("False")
            );
        }

        llvm::Value* format =
            get_format_string(type, statement.newLine);

        _builder.CreateCall(_printf, { format, value });
    }
    void define_printf()
    {
        llvm::FunctionType* printf_type =
            llvm::FunctionType::get(
                _builder.getInt32Ty(),
                _builder.getInt8Ty()->getPointerTo(),
                true
            );

        _printf = _module.getOrInsertFunction("printf", printf_type);
    }
    void visit_module_dec(const module_decl_node& item)
    {
        llvm::Type* type = get_type(item.t_type);

        llvm::Constant* initial_value = llvm::Constant::getNullValue(type);

        auto* global = new llvm::GlobalVariable(_module,type,false
            ,llvm::GlobalValue::ExternalLinkage
            ,initial_value
            ,item.t_ident.value
        );

        global_variables.emplace(
            item.t_ident.value,
            VariableSymbolIR{
                item.t_ident.value,
                item.t_mutability,
                item.t_type,
                global
            }
        );
    }
    void visit_local_decl(const local_decl_node& item)
    {
        llvm::AllocaInst* storage =
            _builder.CreateAlloca(
                get_type(item.type),
                nullptr,
                item.ident.value
            );

        llvm::Value* initial_value = item.t_exp
            ? get_expression(*item.t_exp)
            : llvm::Constant::getNullValue(get_type(item.type));

        _builder.CreateStore(initial_value, storage);

        local_variables.emplace(
            item.ident.value,
            VariableSymbolIR{
                item.ident.value,
                item.t_mutability,
                item.type,
                storage
            }
        );
    }


    void visit_assignment(const assignment_expr& item)
    {
        if (auto* a = dynamic_cast<const name_expr*>(item.target.get())) {
            auto& symbol = find_variable(a->ident.value);
            llvm::Value* value = get_expression(item);
            //_builder.CreateStore(value, symbol.storage);
        }else
        throw std::runtime_error("indentifier conversion failed : internal error");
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
            return _builder.CreateGlobalStringPtr(newLine ? "%s\n" : "%s");
        case String:
            return _builder.CreateGlobalStringPtr(newLine ? "%s\n" : "%s");
        default:
            throw std::runtime_error("Unsupported print type");
        }
    }

    llvm::Value* get_expression(const expr& e)
    {
        switch (e.kind)
        {
        case ExprKind::Literal:
        {
            const auto& literal = static_cast<const literal_expr&>(e);
            const token& value = literal.value;

            switch (e.type)
            {
            case Type::Int:{
                long long v = std::stoll(value.value);
                if (v < INT32_MIN || v > INT32_MAX) {
                    throw std::runtime_error("Integer literal out of range");

                    //this should allow -2147483648 but it doesnt so fix later
                }
                return _builder.getInt32(std::stoi(value.value));
            }

            case Type::Float:
                return llvm::ConstantFP::get(
                    get_type(Type::Float),
                    std::stof(value.value)
                );

            case Type::Char:
            {
                // Assumes the lexer has already decoded character escapes.
                if (value.value.empty())
                    throw std::runtime_error("Empty character literal");

                return _builder.getInt8(
                    static_cast<unsigned char>(value.value[0])
                );
            }

            case Type::Bool:
                return _builder.getInt1(
                    value.kind == token_kind::kw_true
                );

            case Type::String:
                return _builder.CreateGlobalStringPtr(value.value);

            default:
                throw std::runtime_error("Invalid literal type");
            }
        }

        case ExprKind::Name:
        {
            const auto& name = static_cast<const name_expr&>(e);

            auto& symbol = find_variable(name.ident.value);

            return _builder.CreateLoad(
                get_type(symbol.type),
                symbol.storage,
                name.ident.value + "_value"
            );
        }

        case ExprKind::Call:
        {
            const auto& call = static_cast<const call_expr&>(e);

            if (!call.ref)
                throw std::runtime_error(
                    "Function call was not resolved by semantic analysis"
                );

            llvm::Function* function =
                _functions.at(call.ref->ident.value);

            // Phoenix functions currently have no parameters.
            return _builder.CreateCall(function, {});
        }

        case ExprKind::Unary:
        {
            const auto& unary = static_cast<const unary_expr&>(e);

            llvm::Value* operand = get_expression(*unary.operand);

            if (unary.op.kind == token_kind::op_minus)
            {
                if (e.type == Type::Int) {
                    return _builder.CreateNeg(operand, "neg");
                }

                if (e.type == Type::Float)
                    return _builder.CreateFNeg(operand, "fneg");
            }
            if (unary.op.kind == token_kind::op_not)
            {
                return _builder.CreateNot(operand, "not");
            }
            throw std::runtime_error("Unsupported unary expression");
        }

        case ExprKind::Binary:
        {
            const auto& binary = static_cast<const binary_expr&>(e);

            if (binary.op.kind == token_kind::op_and ||
                binary.op.kind == token_kind::op_or)
            {
                return generate_logical_expression(binary);
            }

            llvm::Value* left = get_expression(*binary.left);
            llvm::Value* right = get_expression(*binary.right);

            bool is_float = binary.left->type == Type::Float;
            bool is_char = binary.left->type == Type::Char;

            switch (binary.op.kind)
            {
            case token_kind::op_plus:  return is_float ? _builder.CreateFAdd(left, right, "fadd") : _builder.CreateAdd(left, right, "add");

            case token_kind::op_minus: return is_float ? _builder.CreateFSub(left, right, "fsub") : _builder.CreateSub(left, right, "sub");

            case token_kind::op_multiply: return is_float ? _builder.CreateFMul(left, right, "fmul") : _builder.CreateMul(left, right, "mul");

            case token_kind::op_divide:
            {
                if (is_float) return _builder.CreateFDiv(left, right, "fdiv");
                check_devision_by_zero(right);
                    
                 return _builder.CreateSDiv(left, right, "div");
            }
            case token_kind::op_modulo:

                check_devision_by_zero(right);
                return _builder.CreateSRem(left, right, "mod");

                // Equality
            case token_kind::op_equal:
                return is_float
                    ? _builder.CreateFCmpOEQ(left, right, "feq")
                    : _builder.CreateICmpEQ(left, right, "eq");

            case token_kind::op_not_equal:
                return is_float
                    ? _builder.CreateFCmpONE(left, right, "fne")
                    : _builder.CreateICmpNE(left, right, "ne");
                // Ordering
            case token_kind::op_less:
                if (is_float)
                    return _builder.CreateFCmpOLT(left, right, "flt");

                return is_char
                    ? _builder.CreateICmpULT(left, right, "clt")
                    : _builder.CreateICmpSLT(left, right, "ilt");

            case token_kind::op_greater:
                if (is_float)
                    return _builder.CreateFCmpOGT(left, right, "fgt");

                return is_char
                    ? _builder.CreateICmpUGT(left, right, "cgt")
                    : _builder.CreateICmpSGT(left, right, "igt");

            case token_kind::op_less_equal:
                if (is_float)
                    return _builder.CreateFCmpOLE(left, right, "fle");

                return is_char
                    ? _builder.CreateICmpULE(left, right, "cle")
                    : _builder.CreateICmpSLE(left, right, "ile");

            case token_kind::op_greater_equal:
                if (is_float)
                    return _builder.CreateFCmpOGE(left, right, "fge");

                return is_char
                    ? _builder.CreateICmpUGE(left, right, "cge")
                    : _builder.CreateICmpSGE(left, right, "ige");
            default:
                throw std::runtime_error("Unsupported binary operator");
            }
        }

        default:
            if (e.kind == ExprKind::Assignment) {
                const auto& binary = static_cast<const assignment_expr&>(e);

                llvm::Value* left1;
                left1 = get_expression(*binary.target);
                llvm::Value* right2;
                right2 = get_expression(*binary.value);


                bool is_valid = binary.value->type == Type::Float || binary.value->type == Type::Int;
                bool is_float1;
                is_float1 = binary.target->type == Type::Float;
                auto* a = dynamic_cast<const name_expr*>(binary.target.get());
                if(!a)
                    throw std::runtime_error("indentifier conversion failed : internal error");
                auto& symbol = find_variable(a->ident.value);

                switch (binary.op.kind)
                {
                case token_kind::op_assign:
                    _builder.CreateStore(right2, symbol.storage);
                     return right2;

                case token_kind::op_plus_assign: {

                    if(!is_valid)
                        throw std::runtime_error("+= can only be used with floats and integers");
                    llvm::Value* result = is_float1
                        ? _builder.CreateFAdd(left1, right2, "fadd")
                        : _builder.CreateAdd(left1, right2, "add");

                    _builder.CreateStore(result, symbol.storage);
                    return result;
                }

                case token_kind::op_minus_assign: {
                    if (!is_valid)
                        throw std::runtime_error("-= can only be used with floats and integers");
                    llvm::Value* result = is_float1
                        ? _builder.CreateFSub(left1, right2, "fsub")
                        : _builder.CreateSub(left1, right2, "sub");
                    _builder.CreateStore(result, symbol.storage);
                    return result;
                }
                case token_kind::op_multiply_assign: {
                    if (!is_valid)
                        throw std::runtime_error("*= can only be used with floats and integers");
                    llvm::Value* result = is_float1
                        ? _builder.CreateFMul(left1, right2, "fmul")
                        : _builder.CreateMul(left1, right2, "mul");
                    _builder.CreateStore(result, symbol.storage);
                    return result;
                }
                case token_kind::op_divide_assign: {
                    if (is_float1) {

                        auto r =  _builder.CreateFDiv(left1, right2, "fdiv");
                        return _builder.CreateStore(r, symbol.storage);

                    }

                    check_devision_by_zero(right2);
                    
                    if (!is_valid)
                        throw std::runtime_error("/= can only be used with floats and integers");
                    llvm::Value* result = is_float1
                        ? _builder.CreateFDiv(left1, right2, "fdiv")
                        : _builder.CreateSDiv(left1, right2, "div");
                    _builder.CreateStore(result, symbol.storage);
                    return result;
                }
                }
            }
        }
        throw std::runtime_error("Unknown expression kind");
    }
    void check_devision_by_zero(llvm::Value* right)
    {
        llvm::Value* is_zero = _builder.CreateICmpEQ(
            right,
            llvm::Constant::getNullValue(right->getType()),
            "div.zero"
        );
        llvm::Function* function =
            _builder.GetInsertBlock()->getParent();

        llvm::BasicBlock* error_block =
            llvm::BasicBlock::Create(_context, "div.error", function);

        llvm::BasicBlock* continue_block =
            llvm::BasicBlock::Create(_context, "div.continue", function);

        _builder.CreateCondBr(is_zero, error_block, continue_block);

        // Error path
        _builder.SetInsertPoint(error_block);

        llvm::Value* error_message = _builder.CreateGlobalStringPtr(
            "Runtime Error: Division by zero.\n"
        );

        _builder.CreateCall(_printf, { error_message });

        auto* exit_type = llvm::FunctionType::get(
            llvm::Type::getVoidTy(_context),
            { llvm::Type::getInt32Ty(_context) },
            false
        );

        auto exit_function = _module.getOrInsertFunction("exit", exit_type);

        _builder.CreateCall(
            exit_function,
            { llvm::ConstantInt::get(llvm::Type::getInt32Ty(_context), 1) }
        );

        _builder.CreateUnreachable();

        // Normal path
        _builder.SetInsertPoint(continue_block);
    }
    llvm::Value* generate_logical_expression(const binary_expr& binary)
    {
        llvm::Value* left = get_expression(*binary.left);

        llvm::Function* function = _builder.GetInsertBlock()->getParent();

        llvm::BasicBlock* left_block = _builder.GetInsertBlock();

        llvm::BasicBlock* right_block = llvm::BasicBlock::Create(_context, "logic.right", function);

        llvm::BasicBlock* merge_block = llvm::BasicBlock::Create(_context, "logic.end", function);

        bool is_and = binary.op.kind == token_kind::op_and;


        _builder.CreateCondBr(left, is_and ? right_block : merge_block, is_and ? merge_block : right_block);

        _builder.SetInsertPoint(right_block);

        llvm::Value* right = get_expression(*binary.right);

        llvm::BasicBlock* actual_right_block = _builder.GetInsertBlock();

        _builder.CreateBr(merge_block);

        _builder.SetInsertPoint(merge_block);

        llvm::PHINode* phi = llvm::PHINode::Create(
            llvm::Type::getInt1Ty(_context),
            2,
            "logic.result",
            merge_block
        );

        llvm::Value* value = llvm::ConstantInt::getTrue(_context);

        phi->addIncoming(
            llvm::ConstantInt::get(
                llvm::Type::getInt1Ty(_context),
                is_and ? 0 : 1),
            left_block
        );

        phi->addIncoming(right, actual_right_block);

        return phi;
    }
    VariableSymbolIR& find_variable(const std::string& name)
    {
        auto local = local_variables.find(name);

        if (local != local_variables.end())
            return local->second;

        auto global = global_variables.find(name);

        if (global != global_variables.end())
            return global->second;

        throw std::runtime_error("Unknown variable: " + name);
    }
};
