#pragma once
#include <string>
#include <format>
#include "ast.h"
#include"lexer.h"

#include<cstddef>
class ParserError : public std::runtime_error {
public:
	ParserError(const std::string& message, token t)
		: std::runtime_error(message + std::format(" at line {} column {}", t._line, t._column)) {}
};

class Parser {
	//=======================================================OPERATIONS=========================================
	std::ptrdiff_t _token_index = 0;
	std::vector<token> _tokens;
	const token& current() {
		return _tokens[_token_index];
	}
	const token& expect(token_kind tok, const std::string& msg = "Syntax Error") {
		const token& _token = current();
		const token& curr = _token;
		if (_token.kind == tok) {
			advance();
			return curr;
		}
		throw ParserError(msg, current());
	}
	token_kind peek(int offset = 0) {
		std::ptrdiff_t index = _token_index + offset;
		if (at_end() || index < 0) return current().kind;
		if (index >= static_cast<std::ptrdiff_t>(_tokens.size())) return _tokens[_tokens.size() - 1].kind;
		return _tokens[index].kind;
	}
	void advance() {
		if (!at_end())
			_token_index++;
	}
	bool at_end() {
		return current().kind == token_kind::eof;
	}
	bool consume(const token_kind& tok) {
		if (current().kind == tok) {
			advance();
			return true;
		}
		return false;
	}
	bool check(const token_kind& tok) {
		return current().kind == tok;
	}

	//==================================================INTERANL PARSING==============================================
	std::unique_ptr<module> parse_module() {
		if (check(token_kind::kw_const) || check(token_kind::kw_mut) || check(token_kind::ident)) {
			return parse_module_decl();
		}
		if (check(token_kind::kw_forge)) {
			return parse_fio();
		}
		throw ParserError("Invalid module", current());
	}
	std::unique_ptr<fio_decl> parse_fio() {
		advance();
		auto item = std::make_unique<fio_decl>();
		item->ident = expect(token_kind::ident, "Identifier Expected");
		expect(token_kind::lparen, "'(' Expected");
		expect(token_kind::rparen, "')' Expected");
		if (check(token_kind::ascr)) {
			advance();
			const token& type_token = parse_type();
			item->ret = parse_type_type(type_token.kind);
		}
		else
			item->ret = Type::Void;

		item->block = parse_block();
		return item;
	}
	std::unique_ptr<module_decl_node> parse_module_decl() {
		auto item = std::make_unique<module_decl_node>();
		if (check(token_kind::kw_const) || check(token_kind::kw_mut)) {
			item->t_mutability = check(token_kind::kw_const) ? false : true;
			advance();
		}
		item->t_ident = expect(token_kind::ident, "Identifier Expected");
		expect(token_kind::ascr, "'::' Expected in Module Declations");

		const token& type_token = parse_type();
		item->t_type = parse_type_type(type_token.kind);

		if (consume(token_kind::op_assign)) {
			item->t_exp = parse_expr();
		}
		expect(token_kind::semi, "';' Expected");
		return item;
	}
	std::unique_ptr<block_node> parse_block () {
		auto item = std::make_unique<block_node>();
		expect(token_kind::lbrace, "'{' Expected");
		while (!check(token_kind::rbrace)) {
			item->items.push_back(parse_block_item());
		}
		expect(token_kind::rbrace, "'}' Expected");
		return item;
	}
	std::unique_ptr<block_item> parse_block_item() 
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
				auto item = std::make_unique<fio_call>();
				item->ident = expect(token_kind::ident, "Identifier Expected");
				expect(token_kind::lparen, "'(' Expected");
				expect(token_kind::rparen, "')' Expected");
				expect(token_kind::semi, "';' Expected");
				return item;
			}
			else if(peek(1) == token_kind::op_assign)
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
		throw ParserError("Invalid Block Item",current());
	}
	std::unique_ptr<local_decl_node> parse_local_decl() 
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
			const token& type_token = parse_type();
			item->type = parse_type_type(type_token.kind);
		}
		if (item->type == Type::Undefined) {
			expect(token_kind::op_assign, "inferred types must initialzie the variable");
			item->t_exp = parse_expr();
		}else if (consume(token_kind::op_assign)) {
			item->t_exp = parse_expr();
		}
		expect(token_kind::semi, "';' Expected");
		return item;
	}
	std::unique_ptr<module_assignment> parse_assignment() {
		auto item = std::make_unique<module_assignment>();
		item->t_ident = expect(token_kind::ident, "Identifier Expected");
		expect(token_kind::op_assign, "'=' Expected");
		item->t_exp = parse_expr();

		expect(token_kind::semi, "';' Expected");

		return item;
	}
	std::unique_ptr<print_call> parse_print() {
		auto item = std::make_unique<print_call>();
		item->newLine = check(token_kind::kw_print) ? false : true;
		advance();
		expect(token_kind::lparen, "( expected");

		item->t_exp = parse_expr();

		expect(token_kind::rparen, ") expected");
		expect(token_kind::semi, "';' Expected");
		return item;
	}

	std::unique_ptr<expr> parse_prefix()
	{
		token tok = current();
		// unary
		if (check(token_kind::op_minus) ||
			check(token_kind::op_not))
		{
			advance();

			auto node = std::make_unique<unary_expr>();
			node->op = tok;
			node->operand = parse_prefix();
			node->kind = ExprKind::Unary;

			return node;
		}
		else {
			return parse_postfix(parse_primary());
		}
	}

	std::unique_ptr<expr> parse_primary() {
		token tok = current();
		if (is_literal())
		{
			advance();

			auto node = std::make_unique<literal_expr>();
			node->value = tok;
			node->type = parse_type_type(tok.kind);
			node->kind = ExprKind::Literal;

			return node;
		}
		//names
		if (consume(token_kind::ident))
		{
			auto node = std::make_unique<name_expr>();
			node->ident = tok;
			node->kind = ExprKind::Name;

			return node;
		}
		//parantesis
		if (consume(token_kind::lparen))
		{
			auto node = parse_expr();
			expect(token_kind::rparen);
			return node;
		}
		throw ParserError("Expected an expression", current());
	}
	std::unique_ptr<expr> parse_expr(int min_prec = 1)
	{
		auto left = parse_prefix();

		while (true)
		{
			int prec = get_precedence(current().kind);

			if (prec < min_prec)
				break;

			token op = current();

			advance();
			auto right = parse_expr(prec + 1);

			auto binary = std::make_unique<binary_expr>();
			binary->left = std::move(left);
			binary->op = op;
			binary->right = std::move(right);
			left = std::move(binary);
			left->kind = ExprKind::Binary;
		}

		return left;
	}

	std::unique_ptr<expr> parse_postfix(std::unique_ptr<expr> node)
	{
		while (check(token_kind::lparen))
		{
			auto* name = dynamic_cast<name_expr*>(node.get());

			if (!name)
				throw ParserError("Invalid function call", current());

			auto call = std::make_unique<call_expr>();
			call->ident = name->ident;
			call->kind = ExprKind::Call;

			expect(token_kind::lparen);

			if (!check(token_kind::rparen))
			{
				do
				{
					call->args.push_back(parse_expr());
				} while (consume(token_kind::comma));
			}

			expect(token_kind::rparen);
			node = std::move(call);
		}

		return node;
	}

	bool is_literal() {
		return
			check(token_kind::lit_int) ||
			check(token_kind::lit_string) ||
			check(token_kind::lit_float) ||
			check(token_kind::lit_char) ||
			check(token_kind::kw_true) ||
			check(token_kind::kw_false);
	}
	const token& parse_type() {
		if (
			check(token_kind::kw_int) ||
			check(token_kind::kw_float) ||
			check(token_kind::kw_char) ||
			check(token_kind::kw_string) ||
			check(token_kind::kw_bool)
			) {
			const token& t = current();
			advance();
			return t;
		}
		else {
			throw ParserError("Valid Type Expected", current());
		}
	}
	


	Type parse_type_type(const token_kind& t) {
		switch (t) {
		case token_kind::kw_int : 
			return Type::Int;
		case token_kind::lit_int:
			return Type::Int;

		case token_kind::kw_float:
			return Type::Float;
		case token_kind::lit_float:
			return Type::Float;

		case token_kind::kw_bool:
			return Type::Bool;
		case token_kind::kw_true:
			return Type::Bool;
		case token_kind::kw_false:
			return Type::Bool;

		case token_kind::kw_char:
			return Type::Char;
		case token_kind::lit_char:
			return Type::Char;

		case token_kind::kw_string:
			return Type::String;
		case token_kind::lit_string:
			return Type::String;

		default:
			return Type::Undefined;
		}
	}
	bool check_assignment(int off = 0) {
		return peek(off) == token_kind::op_assign;
	}
public:
	//============================================================PUBLIC METHODES=====================================================
	std::unique_ptr<program> parse() {
		auto item = std::make_unique<program>();
		while (!at_end()) {
			item->n_modules.push_back(parse_module());
		}
		expect(token_kind::eof, "End of file error");
		return item;
	}
	Parser(const std::string& contents) {

		Lexer lex(contents);
		while (1) {
			token t = lex.next();
			_tokens.push_back(t);
			if (t.kind == token_kind::eof)
				break;
		}
	}
	int get_precedence(token_kind);
};


int Parser::get_precedence(token_kind kind)
{
	switch (kind)
	{
	case token_kind::op_or:
		return 1;

	case token_kind::op_and:
		return 2;

	case token_kind::op_equal:
	case token_kind::op_not_equal:
		return 3;

	case token_kind::op_less:
	case token_kind::op_greater:
	case token_kind::op_less_equal:
	case token_kind::op_greater_equal:
		return 4;

	case token_kind::op_plus:
	case token_kind::op_minus:
		return 5;

	case token_kind::op_multiply:
	case token_kind::op_divide:
	case token_kind::op_modulo:
		return 6;

	default:
		return -1;
	}
}