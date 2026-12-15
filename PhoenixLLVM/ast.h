#pragma once

#include <optional>
#include<vector>
#include "lexer.h"

struct node;
struct program;
struct module_decl_node;
struct module;
struct expr;
struct block_node;
struct block_item;
struct stmt;
struct return_stmt;

enum Type {

	Int,
	Bool,
	Char,
	String,
	Float,
	Undefined,
	Void,
};

std::string getTypeString(Type type) {
	switch (type) {
		case Type::Void :
			return "void";
		case Type::Int:
			return "int";
		case Type::Float:
			return "float";
		case Type::Char:
			return "char";
		case Type::String:
			return "string";
		case Type::Bool :
			return "bool";
		default:
			return "undefined Type";
	}
}

struct node {
	virtual ~node() {};
};
struct module : node {
	virtual ~module() {};
};
struct block_item : node {
	virtual ~block_item() {};
};
struct stmt : block_item {
	virtual ~stmt() {};
};

struct program {
	std::vector<std::unique_ptr<module>> n_modules;
};

struct module_decl_node : module {
	bool t_mutability;
	token t_ident;
	Type t_type;
	std::unique_ptr<expr> t_exp;
};

struct fio_decl : module {
	token ident;
	Type ret;
	std::unique_ptr<block_node> block;
};

struct module_assignment : block_item {
	token t_ident;
	std::unique_ptr<expr> t_exp;
};

struct print_call : block_item {
	bool newLine = false;
	std::unique_ptr<expr> t_exp;
};

struct fio_call : stmt {
	token ident;
	const fio_decl* ref = nullptr;
};
struct return_stmt : stmt {
	std::unique_ptr<expr> exp;
};

struct block_node {
	std::vector<std::unique_ptr<block_item>> items;
};

struct expr : node {
	token value;
	Type type;
};
