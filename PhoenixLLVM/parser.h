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
	std::ptrdiff_t _token_index = 0;
	std::vector<token> _tokens;

	const token& current();

	//=== === === === === === === === === === === === === === === === === Expressison Declarations === === === === === === === === === === === === === === === ===
	
	int get_precedence(token_kind);
	const token& expect(token_kind, const std::string& = "Syntax Error");
	const token& advance();

	bool at_end();
	bool consume(const token_kind&);
	bool check(const token_kind&);
	bool is_literal();
	bool check_assignment(int);
	const Type& parse_literal_type(const token&);

	const Type& parse_data_type();

	token_kind peek(int);
	std::unique_ptr<expr> parse_prefix();
	std::unique_ptr<expr> parse_primary();
	std::unique_ptr<expr> parse_expr(int min_prec = 1);
	std::unique_ptr<expr> parse_postfix(std::unique_ptr<expr> node);
	//=======================================================OPERATIONS=========================================


	//==================================================INTERANL PARSING==============================================

	std::unique_ptr<module> parse_module();
	std::unique_ptr<fio_decl> parse_fio();
	std::unique_ptr<module_decl_node> parse_module_decl();
	std::unique_ptr<block_node> parse_block();
	std::unique_ptr<block_item> parse_block_item();
	std::unique_ptr<local_decl_node> parse_local_decl();
	std::unique_ptr<module_assignment> parse_assignment();
	std::unique_ptr<print_call> parse_print();


public:
	//============================================================PUBLIC METHODES=====================================================
	std::unique_ptr<program> parse();
	Parser(const std::string& contents);
};


