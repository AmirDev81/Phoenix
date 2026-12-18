#include "lexer.h"
#include "ast.h"
#include "parser.h"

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

std::unique_ptr<expr> Parser::parse_prefix()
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

std::unique_ptr<expr> Parser::parse_primary() {
	token tok = current();
	if (is_literal())
	{
		advance();

		auto node = std::make_unique<literal_expr>();
		node->value = tok;
		node->type = parse_literal_type(tok);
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

std::unique_ptr<expr> Parser::parse_expr(int min_prec)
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

std::unique_ptr<expr> Parser::parse_postfix(std::unique_ptr<expr> node)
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