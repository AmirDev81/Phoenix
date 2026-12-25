#pragma once

#include <optional>
#include<vector>
#include<memory>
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
struct forge_decl;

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

enum Type {
	Void,
	Int,
	Bool,
	Char,
	String,
	Float,
	Undefined,
};

enum class ExprKind {
	Literal,
	Name,
	Unary,
	Binary,
	Call,
	Assignment
};

struct expr : node {
	ExprKind kind;
	Type type = Type::Undefined;
	expr(){}
	explicit expr(ExprKind kind) : kind(kind) {}
};

struct literal_expr : expr {
	token value;
	literal_expr() {}
	literal_expr(token value)
		: expr(ExprKind::Literal), value(value) {
	}
};

struct assignment_expr : expr,block_item {
	std::unique_ptr<expr> target;
	token op;
	std::unique_ptr<expr> value;

	assignment_expr() {}
	assignment_expr(
			std::unique_ptr<expr> left,
			token op,
			std::unique_ptr<expr> right
		)
		: expr(ExprKind::Assignment),
		target(std::move(left)),
		op(op),
		value(std::move(right)) {
	}
};

struct name_expr : expr {
	token ident;
	name_expr() {}

	name_expr(token ident)
		: expr(ExprKind::Name), ident(ident) {
	}
};

struct unary_expr : expr {
	token op;
	std::unique_ptr<expr> operand;


	unary_expr() {}
	unary_expr(token op, std::unique_ptr<expr> operand)
		: expr(ExprKind::Unary),
		op(op),
		operand(std::move(operand)) {
	}
};

struct binary_expr : expr {
	std::unique_ptr<expr> left;
	token op;
	std::unique_ptr<expr> right;

	binary_expr() {}
	binary_expr(
		std::unique_ptr<expr> left,
		token op,
		std::unique_ptr<expr> right
	)
		: expr(ExprKind::Binary),
		left(std::move(left)),
		op(op),
		right(std::move(right)) {
	}
};

struct call_expr : expr {
	token ident;
	std::vector<expr> args;
	const forge_decl* ref = nullptr;

	call_expr() {}
	call_expr(token ident)
		: expr(ExprKind::Call), ident(ident) {
	}
};

struct parameter
{
	token ident;
	Type type;
	bool is_mutable = false;
};


inline std::string getTypeString(Type type) {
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

struct program {
	std::vector<std::unique_ptr<module>> n_modules;
};

struct module_decl_node : module {
	bool t_mutability;
	token t_ident;
	Type t_type;
	std::unique_ptr<expr> t_exp;
};

struct local_decl_node : block_item {
	bool t_mutability;
	token ident;
	Type type;
	std::unique_ptr<expr> t_exp;
	local_decl_node() :type(Type::Undefined),t_mutability(true){

	}
};

struct forge_decl : module {
	token ident;
	Type ret;
	std::unique_ptr<block_node> block;
	std::vector<parameter> parameters;
};

struct print_call : block_item {
	bool newLine = false;
	std::unique_ptr<expr> t_exp;
};

struct forge_call : stmt {
	token ident;
	const forge_decl* ref = nullptr;
	std::vector<expr> arguments;
};
struct return_stmt : stmt {
	std::unique_ptr<expr> exp;
};

struct block_node {
	std::vector<std::unique_ptr<block_item>> items;
};
