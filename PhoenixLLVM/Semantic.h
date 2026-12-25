#pragma once
#include<unordered_map>
#include<unordered_set>
#include<string>
#include "ast.h"
#include <iostream>


struct VariableSymbol {
    std::string name;
    bool _mutable;
    Type type;
    bool is_initialized = false;
};

struct FunctionSymbol {
    std::string name;
    Type type;
    const forge_decl* declaration;
    std::vector<parameter> parameters;
    // Parameter information comes later.
};

class CheckerError : public std::runtime_error {

public:
    CheckerError(const std::string& message, token t)
        : std::runtime_error(message + std::format(" at line {} column {}", t._line, t._column)) {}
    CheckerError(const std::string& message)
        : std::runtime_error(message) {}
};

class checker {

public:

    std::unordered_map<std::string, VariableSymbol> global_variables;
    std::unordered_map<std::string, VariableSymbol> local_variables;
    std::unordered_map<std::string, FunctionSymbol> functions;
    std::unordered_set<std::string> all_names;
    void check(program& p)
    {
        global_variables.clear();
        local_variables.clear();
        functions.clear();
        all_names.clear();

        // Pass 1: register function declarations.
        for (auto& item : p.n_modules)
        {
            if (auto* function = dynamic_cast<forge_decl*>(item.get()))
                register_fio_decl(*function);
        }

        // Pass 2: register global variables.
        for (auto& item : p.n_modules)
        {
            if (auto* declaration =
                dynamic_cast<module_decl_node*>(item.get()))
            {
                register_global(*declaration);
            }
        }

        // Check main.
        auto main_it = functions.find("main");

        if (main_it == functions.end())
            throw CheckerError("No Main Function");

        if (main_it->second.type != Type::Int)
            throw CheckerError(
                "Main Function should have 'int' return type"
            );

        // Pass 3: check global initializers.
        for (auto& item : p.n_modules)
        {
            if (auto* declaration =
                dynamic_cast<module_decl_node*>(item.get()))
            {
                check_global_initializer(*declaration);
            }
        }

        // Pass 4: check function bodies.
        for (auto& item : p.n_modules)
        {
            if (auto* function = dynamic_cast<forge_decl*>(item.get()))
                check_forge_body(*function);
        }
    }

private:
    void register_fio_decl(const forge_decl& item)
    {
        all_dublicate_check(item.ident);

        if (!functions.insert({
            item.ident.value,
            FunctionSymbol{
                item.ident.value,
                item.ret,
                &item
            }
            }).second)
        {
            throw CheckerError("Cannot declare an identifier more than once",item.ident);
        }

        auto f = functions.find(item.ident.value);

        if (f != functions.end()) {
            for (auto i : item.parameters) {
                f->second.parameters.push_back(i);
            }
        }
    }
    void check_forge_body(forge_decl& item)
    {
        local_variables.clear();
        bool hasReturn = false;

        for (auto& block_item : item.block->items)
        {
            if (auto* statement =
                dynamic_cast<return_stmt*>(block_item.get()))
            {
                hasReturn = true;

                if (statement->exp)
                {
                    Type returned_type = check_expr(*statement->exp);

                    if (item.ret == Type::Void)
                        throw CheckerError("Void function cannot return a value");

                    if (returned_type != item.ret)
                        throw CheckerError("Returned value must match function return type");
                }
                else if (item.ret != Type::Void)
                {
                    throw CheckerError("Function must return a value",item.ident);
                }
                continue;
            }

            walk_block_item(*block_item);
        }

        if (item.ret != Type::Void && !hasReturn)
            throw CheckerError(
                "Function must return a value",
                item.ident
            );
    }
    void walk_forge_call(const forge_call& item)
    {
        auto search = functions.find(item.ident.value);
        if (search == functions.end()) {
            throw CheckerError("Undefined Function", item.ident);
        }
        const_cast<forge_call&>(item).ref = search->second.declaration;

        if (search->second.parameters.size() != item.arguments.size()) {
            throw CheckerError(std::format("argument count dont match the function {}", item.ident.value));
        }
    }
    void walk_block_item(block_item& item)
    {
        if (auto* declaration = dynamic_cast<local_decl_node*>(&item))
        {
            check_local_decl(*declaration);
            return;
        }

        if (auto* print = dynamic_cast<print_call*>(&item))
        {
            if (print->t_exp)
                check_expr(*print->t_exp);

            return;
        }

        if (auto* assignment = dynamic_cast<assignment_expr*>(&item))
        {
            walk_module_assignment(*assignment);
            return;
        }

        if (auto* call = dynamic_cast<forge_call*>(&item))
        {
            walk_forge_call(*call);
            return;
        }

        if (auto* statement = dynamic_cast<return_stmt*>(&item))
        {
            if (statement->exp)
                check_expr(*statement->exp);

            return;
        }

        throw std::runtime_error("Unknown block item");
    }
    void all_dublicate_check(const token& t) {

        if (!all_names.insert(t.value).second) {
            throw CheckerError("Cannot declare an identifier more than once", t);
        }
    }
    void walk_module_assignment(const assignment_expr& item)
    {
        auto* a = dynamic_cast<const name_expr*>(item.target.get());
        token t = a->ident;
        if (a) {
            const VariableSymbol& symbol = find_variable(a->ident);
            
            item.target->type = symbol.type;
            if (!symbol._mutable)
                throw CheckerError("Cannot assign to an immutable variable", a->ident);
            Type assigned_type = check_expr(*item.value);

            if (assigned_type != symbol.type)
                throw CheckerError("Assigned value must match variable type", a->ident);
        }
        else {
            throw CheckerError("indentifier conversion failed : internal error",t);
        }
    }
    const VariableSymbol& find_variable(const token& name) const
    {
        auto local = local_variables.find(name.value);

        if (local != local_variables.end())
            return local->second;

        auto global = global_variables.find(name.value);

        if (global != global_variables.end())
            return global->second;

        throw CheckerError("Variable is not declared", name);
    }
    Type check_expr(expr& e)
    {
        switch (e.kind)
        {
            case ExprKind::Literal:
        {
            auto& literal = static_cast<literal_expr&>(e);
            switch (literal.value.kind)
            {
            case token_kind::lit_int:
            case token_kind::lit_float:
            case token_kind::lit_char:
            case token_kind::lit_string:
            case token_kind::kw_true:
            case token_kind::kw_false:
                return literal.type;
            default:
                throw CheckerError("Invalid literal",literal.value);
            }
        }
            case ExprKind::Name:
        {
                auto& name = static_cast<name_expr&>(e);
                const auto& symbol = find_variable(name.ident);
                return e.type = symbol.type;
        }
            case ExprKind::Call:
        {
            auto& call = static_cast<call_expr&>(e);
            auto it = functions.find(call.ident.value);

            if (it == functions.end())
                throw CheckerError("Undefined Function",call.ident);

            call.ref = it->second.declaration;

            if (!call.args.empty()) {
                if (it->second.parameters.size() != call.args.size()) {
                    throw CheckerError("argument count dont match the function", call.ident);
                }
            }
            return e.type = it->second.type;
        }
            case ExprKind::Unary:
            {
                auto& unary = static_cast<unary_expr&>(e);
                Type operandType = check_expr(*unary.operand);
                if (unary.op.kind == token_kind::op_minus)
                {
                    if (operandType != Type::Int && operandType != Type::Float)
                    {
                        throw CheckerError("Unary minus requires a numeric operand", unary.op);
                    }
                    return e.type = operandType;
                }
                if (unary.op.kind == token_kind::op_not) {
                    if (operandType != Type::Bool) {
                        throw CheckerError("Unary not requires a boolean operand", unary.op);
                    }
                    return e.type = operandType;
                }
                throw CheckerError("Unsupported unary operator", unary.op);
            }
            case ExprKind::Binary:

            {
                auto& binary = static_cast<binary_expr&>(e);

                Type left = check_expr(*binary.left);
                Type right = check_expr(*binary.right);

                if (left != right)
                    throw CheckerError("Binary operands must have matching types", binary.op);

                switch (binary.op.kind)
                {
                case token_kind::op_plus:
                case token_kind::op_minus:
                case token_kind::op_multiply:
                case token_kind::op_divide:
                case token_kind::op_modulo:

                    if (left != Type::Int && left != Type::Float)
                        throw CheckerError("Arithmetic requires numeric operands", binary.op);

                    return e.type = left;

                case token_kind::op_equal:
                case token_kind::op_not_equal:
                case token_kind::op_less:
                case token_kind::op_greater:
                case token_kind::op_less_equal:
                case token_kind::op_greater_equal:
                    return e.type = Type::Bool;

                case token_kind::op_or:
                case token_kind::op_and:
                    if (left != Type::Bool || right != Type::Bool)
                        throw std::runtime_error(
                            "Logical operators require boolean operands."
                        );

                    e.type = Type::Bool;
                    return Type::Bool;
                default:
                    throw CheckerError("Unsupported binary operator", binary.op);
                }
            }
            case ExprKind::Assignment: {
                auto& binary = static_cast<assignment_expr&>(e);

                Type target = check_expr(*binary.target);
                Type value = check_expr(*binary.value);

                if (target != value)
                    throw CheckerError("Assignment operands must have matching types", binary.op);
                if (binary.target->kind != ExprKind::Name) {
                    throw CheckerError("left side of assignment should be a variable name");
                }
                return value;
            }
        }
        return Type::Undefined;
    }
    void check_local_decl(local_decl_node& item)
    {
        const std::string& name = item.ident.value;

        if (local_variables.contains(name))
            throw CheckerError(
                "Cannot declare an identifier more than once",
                item.ident
            );

        if (item.t_exp)
        {
            Type actual_type = check_expr(*item.t_exp);

            if (item.type == Type::Undefined) {
                item.type = actual_type;
            }else if (actual_type != item.type)
                throw CheckerError(
                    "Initializer type must match variable type",
                    item.ident
                );
        }

        local_variables.emplace(
            name,
            VariableSymbol{
                name,
                item.t_mutability,
                item.type
            }
        );
    }

    void register_global(const module_decl_node& item)
    {
        const std::string& name = item.t_ident.value;

        if (!all_names.insert(name).second)
            throw CheckerError(
                "Cannot declare an identifier more than once",
                item.t_ident
            );

        global_variables.emplace(
            name,
            VariableSymbol{
                name,
                item.t_mutability,
                item.t_type
            }
        );
    }

    void check_global_initializer(module_decl_node& item)
    {
        if (!item.t_exp)
            return;

        Type actual_type = check_expr(*item.t_exp);

        if (actual_type != item.t_type)
            throw CheckerError(
                "Initializer type must match variable type",
                item.t_ident);
    }
};