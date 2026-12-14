#pragma once
#include<unordered_map>
#include<unordered_set>
#include<string>
#include "ast.h"
#include <iostream>

struct VariableSymbol {
    std::string name;
    bool _mutable;
    token type;
    expr exp_value;
};

struct FunctionSymbol {
    std::string name;
    token type;
    const fio_decl* declaration;
    // Return type comes later.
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

    std::unordered_map<std::string, VariableSymbol> variables;
    std::unordered_map<std::string, FunctionSymbol> functions;
    std::unordered_set<std::string> all_names;

    void check(const program& p) {
        for (const auto& item : p.n_modules)
        {
            if (auto* fio = dynamic_cast<fio_decl*>(item.get()))
                register_fio_decl(*fio);
        }

        auto mainSearch = functions.find("mio");
        if (mainSearch == functions.end()) throw CheckerError("No Main Function");
        if (mainSearch->second.type.kind != token_kind::kw_int) throw CheckerError("Main Function should have 'int' return type");

        for (const auto& item : p.n_modules)
        {
            if (auto* moduleDecl = dynamic_cast<module_decl_node*>(item.get()))
                walk_module_decl(*moduleDecl);

            if (auto* fio = dynamic_cast<fio_decl*>(item.get()))
                check_fio_body(*fio);
        }
    }

private:
    void register_fio_decl(const fio_decl& item)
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
            throw CheckerError(
                "Cannot declare an identifier more than once",
                item.ident
            );
        }
    }
    void check_fio_body(fio_decl& item)
    {
        //optional later
        bool hasReturn = false;
        for (const auto& b : item.block->items)
        {
            walk_block_item(*b);

            if (auto* s = dynamic_cast<const return_stmt*>(b.get())) {
                //return type check item.ret and s->exp.get()->value
                hasReturn = true;
            }
        }
        if (!hasReturn) {
            throw CheckerError(std::format("{} Must return a value",item.ident.value));
        }
    }
    void walk_module_item(const module& item) {
        if (auto* a = dynamic_cast<const module_decl_node*>(&item)) {
            walk_module_decl(*a);
        }
        if (auto* s = dynamic_cast<const fio_decl*>(&item)) {
            walk_fio_decl(*s);
        }
    }
    void walk_module_decl(const module_decl_node& item) {
        all_dublicate_check(item.t_ident);
        variables_dublicate_check(item);
    }
    void walk_fio_decl(const fio_decl& item) {
        all_dublicate_check(item.ident);
        functions_dublicate_check(item);
    }
    void variables_dublicate_check(const module_decl_node& item) {

        if (variables.contains(item.t_ident.value))
        {
            throw CheckerError("Cannot declare an identifier more than once", item.t_ident);
        }
        else {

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
    }
    void functions_dublicate_check(const fio_decl& item)
    {
        if (!functions.insert(std::make_pair(item.ident.value, FunctionSymbol { item.ident.value,item.ret,&item})).second)
        {
            throw CheckerError("Cannot declare an identifier more than once", item.ident);
        }

        for (const auto& b : item.block->items) {
            walk_block_item(*b);
        }
    }
    void walk_fio_call(const fio_call& item)
    {
        auto search = functions.find(item.ident.value);

        if (search == functions.end()) {
            throw CheckerError("Undefined Function", item.ident);
        }

        // Resolve the AST reference.
        const_cast<fio_call&>(item).ref = search->second.declaration;
    }
    void walk_block_item(block_item& item) {

        if (auto* s = dynamic_cast<const print_call*>(&item)) {
            check_for_declared_variable(s->t_exp->value);
        }
        if (auto* s = dynamic_cast<const module_assignment*>(&item)) {
            check_for_declared_variable(s->t_exp->value);
            walk_module_assignment(*s);
        }
        if (auto* s = dynamic_cast<const fio_call*>(&item)) {
            walk_fio_call(*s);
        }


    }
    void check_for_declared_variable(const token& item) {
        if (item.kind == token_kind::ident) {
            if (!variables.contains(item.value)) {
                throw CheckerError("Undefined Identifier", item);
            }
        }
    }
    void all_dublicate_check(const token& t) {

        if (!all_names.insert(t.value).second) {
            throw CheckerError(
                "Cannot declare an identifier more than once", t
            );
        }
    }
    void walk_module_assignment(const module_assignment& item) {

        //auto search = variables.find(item.t_ident.value); search != variables.end()
        if (!variables.contains(item.t_ident.value)){
            throw CheckerError("Cant assign a variable without declaring it first", item.t_ident);
        }
        else if(variables[item.t_ident.value]._mutable) {
            //type check later
            variables[item.t_ident.value].exp_value.value.value = item.t_exp->value.value;
        }
        else {
            throw CheckerError("Cant modify an immutable variable[use 'mut' keyword]", item.t_ident);
        }
    }
    bool is_same_type(const token_kind& first, const token_kind& second)
    {
        if (first == second) return true;
        if (first == token_kind::kw_int && second == token_kind::lit_int) return true;
        if (second == token_kind::kw_int && first == token_kind::lit_int) return true;
        return false;
    }
};