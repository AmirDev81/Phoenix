#pragma once
#include "lexer.h"
#include "ast.h"
#include "parser.h"

//=======================================================OPERATIONS=========================================
const token& Parser::current() {
	return _tokens[_token_index];
}

const token& Parser::expect(token_kind tok, const std::string& msg) {
	const token& _token = current();
	const token& curr = _token;
	if (_token.kind == tok) {
		advance();
		return curr;
	}
	throw ParserError(msg, current());
}

token_kind Parser::peek(int offset = 0) {
	std::ptrdiff_t index = _token_index + offset;
	if (at_end() || index < 0) return current().kind;
	if (index >= static_cast<std::ptrdiff_t>(_tokens.size())) return _tokens[_tokens.size() - 1].kind;
	return _tokens[index].kind;
}

const token& Parser::advance() {
	const token& t = _tokens[_token_index];
	if (!at_end())
		_token_index++;
	return t;
}

bool Parser::at_end() {
	return current().kind == token_kind::eof;
}

bool Parser::consume(const token_kind& tok) {
	if (current().kind == tok) {
		advance();
		return true;
	}
	return false;
}

bool Parser::check(const token_kind& tok) {
	return current().kind == tok;
}

//================================================== PARSING ==============================================

std::unique_ptr<module> Parser::parse_module() {
	if (check(token_kind::kw_const) || check(token_kind::kw_mut) || check(token_kind::ident)) {
		return parse_module_decl();
	}
	if (check(token_kind::kw_forge)) {
		return parse_forge_decl();
	}
	throw ParserError("Invalid module", current());
}

std::unique_ptr<parameter> Parser:: parse_prameter() {

	auto item = std::make_unique<parameter>();
	if (check(token_kind::kw_const) || check(token_kind::kw_mut)) {
		item->is_mutable = check(token_kind::kw_const) ? false : true;
		advance();
	}
	item->ident = expect(token_kind::ident, "Identifier Expected");
	expect(token_kind::ascr, "'::' Expected in Module Declations");

	item->type = parse_data_type();

	//defualt parameters
	//if (consume(token_kind::op_assign)) {
	//	item->t_exp = parse_expr();
	//}
	return item;
}

std::unique_ptr<forge_decl> Parser::parse_forge_decl() {
	advance();
	auto item = std::make_unique<forge_decl>();
	item->ident = expect(token_kind::ident, "Identifier Expected");
	expect(token_kind::lparen, "'(' Expected");
	if (check(token_kind::ident) || check(token_kind::kw_const) || check(token_kind::kw_mut)) {
		item->parameters.push_back(*parse_prameter());
		while (consume(token_kind::comma)) {
			item->parameters.push_back(*parse_prameter());
		}
	}
	expect(token_kind::rparen, "')' Expected");

	if (check(token_kind::ascr)) {
		advance();

		item->ret = parse_data_type();
	}
	else
		item->ret = Type::Void;

	item->block = parse_block();
	return item;
}

std::unique_ptr<module_decl_node> Parser::parse_module_decl() {
	auto item = std::make_unique<module_decl_node>();
	if (check(token_kind::kw_const) || check(token_kind::kw_mut)) {
		item->t_mutability = check(token_kind::kw_const) ? false : true;
		advance();
	}
	item->t_ident = expect(token_kind::ident, "Identifier Expected");
	expect(token_kind::ascr, "'::' Expected in Module Declations");

	item->t_type = parse_data_type();

	if (consume(token_kind::op_assign)) {
		item->t_exp = parse_expr();
	}
	expect(token_kind::semi, "';' Expected");
	return item;
}

std::unique_ptr<block_node> Parser::parse_block() {
	auto item = std::make_unique<block_node>();
	expect(token_kind::lbrace, "'{' Expected");
	while (!check(token_kind::rbrace)) {
		item->items.push_back(parse_block_item());
	}
	expect(token_kind::rbrace, "'}' Expected");

	return item;
}

std::unique_ptr<block_item> Parser::parse_block_item()
{

	if (check(token_kind::kw_print) || check(token_kind::kw_println)) {
		return parse_print();
	}
	if (check(token_kind::kw_const) || check(token_kind::kw_mut) || check(token_kind::kw_var)) {
		return parse_local_decl();
	}
	if (check(token_kind::ident)) {

		if (peek(1) == token_kind::ascr) {
			return parse_local_decl();
		}
		if (peek(1) == token_kind::lparen) {
			return parse_function_call();
		}
		else if (is_assignment_operator(peek(1)))
		{
			return parse_assignment();
		}
		throw ParserError("Invalid use of an identifier", current());
	}
	if (consume(token_kind::kw_return)) {
		auto item = std::make_unique<return_stmt>();
		item->exp = parse_expr();
		expect(token_kind::semi, "';' Expected");
		return item;
	}
	throw ParserError("Invalid Block Item", current());
}

std::unique_ptr<forge_call> Parser::parse_function_call()
{
	auto item = std::make_unique<forge_call>();
	item->ident = expect(token_kind::ident, "Identifier Expected");
	expect(token_kind::lparen, "'(' Expected");

	if (!check(token_kind::rparen)) {
		item->arguments.push_back(*parse_expr());
		while (consume(token_kind::comma)) {
			item->arguments.push_back(*parse_expr());
		}
	}

	expect(token_kind::rparen, "')' Expected");
	expect(token_kind::semi, "';' Expected");
	return item;
}


std::unique_ptr<local_decl_node> Parser::parse_local_decl()
{
	auto item = std::make_unique<local_decl_node>();
	if (check(token_kind::kw_const) || check(token_kind::kw_mut)) {
		item->t_mutability = check(token_kind::kw_const) ? false : true;
		advance();
	}
	consume(token_kind::kw_var);
	item->ident = expect(token_kind::ident, "Identifier Expected");

	if (check(token_kind::ascr)) {
		advance();
		item->type = parse_data_type();
	}
	if (item->type == Type::Undefined) {
		expect(token_kind::op_assign, "inferred types must initialzie the variable");
		item->t_exp = parse_expr();
	}
	else if (consume(token_kind::op_assign)) {
		item->t_exp = parse_expr();
	}
	expect(token_kind::semi, "';' Expected");
	return item;
}

std::unique_ptr<assignment_expr> Parser::parse_assignment() {
	auto item = std::make_unique<assignment_expr>();
	item->kind = ExprKind::Assignment;
	item->target = parse_primary();
	item->op = advance();
	if (!is_assignment_operator(item->op.kind)) {
		throw ParserError("Invalid Assignment Operator", item->op);
	}
	item->value = parse_expr();
	expect(token_kind::semi, "';' Expected");
	return item;
}

std::unique_ptr<print_call> Parser::parse_print() {
	auto item = std::make_unique<print_call>();
	item->newLine = check(token_kind::kw_print) ? false : true;
	advance();
	expect(token_kind::lparen, "( expected");

	item->t_exp = parse_expr();

	expect(token_kind::rparen, ") expected");
	expect(token_kind::semi, "';' Expected");
	return item;
}

bool Parser::is_literal() {
	return
		check(token_kind::lit_int) ||
		check(token_kind::lit_string) ||
		check(token_kind::lit_float) ||
		check(token_kind::lit_char) ||
		check(token_kind::kw_true) ||
		check(token_kind::kw_false);
}

const Type& Parser::parse_literal_type(const token& t) {
	switch (t.kind) {
	case token_kind::lit_int:
		return Type::Int;
	case token_kind::lit_float:
		return Type::Float;
	case token_kind::kw_true:
	case token_kind::kw_false:
		return Type::Bool;
	case token_kind::lit_char:
		return Type::Char;
	case token_kind::lit_string:
		return Type::String;
	default:
		return Type::Undefined;
	}
}

const Type& Parser::parse_data_type() {
	const token& t = advance();
	switch (t.kind) {
	case token_kind::kw_int:
		return Type::Int;
	case token_kind::kw_float:
		return Type::Float;
	case token_kind::kw_bool:
		return Type::Bool;
	case token_kind::kw_char:
		return Type::Char;
	case token_kind::kw_string:
		return Type::String;
	default:
		throw ParserError("Valid Type Expected", t);
	}
}

std::unique_ptr<program> Parser::parse() {
	auto item = std::make_unique<program>();
	while (!at_end()) {
		item->n_modules.push_back(parse_module());
	}
	expect(token_kind::eof, "End of file error");
	return item;
}

Parser::Parser(const std::string& contents) {

	Lexer lex(contents);
	while (1) {
		token t = lex.next();
		_tokens.push_back(t);
		if (t.kind == token_kind::eof)
			break;
	}
}

