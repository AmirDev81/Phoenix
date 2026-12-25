#include "lexer.h"
#include "ast.h"
#include "parser.h"

int Parser::get_precedence(token_kind kind)
{
	switch (kind)
	{
	case token_kind::op_assign:
	case token_kind::op_plus_assign:
	case token_kind::op_minus_assign:
	case token_kind::op_multiply_assign:
	case token_kind::op_divide_assign:
		return 1;
	case token_kind::op_or:
		return 2;

	case token_kind::op_and:
		return 3;

	case token_kind::op_equal:
	case token_kind::op_not_equal:
		return 4;

	case token_kind::op_less:
	case token_kind::op_greater:
	case token_kind::op_less_equal:
	case token_kind::op_greater_equal:
		return 5;

	case token_kind::op_plus:
	case token_kind::op_minus:
		return 6;

	case token_kind::op_multiply:
	case token_kind::op_divide:
	case token_kind::op_modulo:
		return 7;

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

		token op = advance();

		auto right = parse_expr(is_right_associative(op.kind) ? prec : prec + 1);

		if (is_assignment_operator(op.kind))
		{
			auto assignment = std::make_unique<assignment_expr>();
			assignment->kind = ExprKind::Assignment;
			assignment->target = std::move(left);
			assignment->op = op;
			assignment->value = std::move(right);

			left = std::move(assignment);
		}
		else
		{
			auto binary = std::make_unique<binary_expr>();

			binary->left = std::move(left);
			binary->op = op;
			binary->right = std::move(right);

			left = std::move(binary);
			left->kind = ExprKind::Binary;
		}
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
				call->args.push_back(*parse_expr());
			} while (consume(token_kind::comma));
		}

		expect(token_kind::rparen);
		node = std::move(call);
	}

	return node;
}

bool Parser::is_right_associative(token_kind t) {
	switch (t) {
		case token_kind::op_assign:
		case token_kind::op_plus_assign:
		case token_kind::op_minus_assign:
		case token_kind::op_multiply_assign:
		case token_kind::op_divide_assign:
			return true;
		default:
			return false;
	}
}
bool Parser::is_assignment_operator(token_kind t)
{
	switch (t) {
		case token_kind::op_assign:
		case token_kind::op_plus_assign:
		case token_kind::op_minus_assign:
		case token_kind::op_multiply_assign:
		case token_kind::op_divide_assign:
			return true;
		default:
			return false;
	}
}