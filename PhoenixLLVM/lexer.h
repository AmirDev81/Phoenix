#pragma once

#include<string>
#include<format>

enum class token_kind {
	ident,
	lit_int,
	lit_string,
	lit_char,
	lit_float,


	kw_true,
	kw_false,
	kw_const,
	kw_mut,
	kw_int,
	kw_float,
	kw_string,
	kw_char,
	kw_bool,
	kw_forge,
	kw_print,
	kw_println,
	kw_return,
	kw_var,

	// Arithmetic
	op_plus,       
	op_minus,      
	op_multiply,   
	op_divide,     
	op_modulo,     // %

	// Comparison
	op_equal,      // =:
	op_not_equal,  // !:
	op_less,       // <
	op_greater,    // >
	op_less_equal, // <=
	op_greater_equal, // >=

	// Logical
	op_and,        // &&
	op_or,         // ||
	op_not,        // !

	// Assignment
	op_assign,     // =
	op_plus_assign,    // +=
	op_minus_assign,   // -=
	op_multiply_assign,// *=
	op_divide_assign,   // /=

	semi,
	ascr,
	colon,
	lparen,
	rparen,
	lbrace,
	rbrace,
	dot,
	single_quotes,
	double_quotes,
	comma,//comma

	error,
	eof
};

struct token {
	token_kind kind;
	std::string value;
	int _line = 1;
	int _column = 1;
};

class LexerError : public std::runtime_error {
public:
	LexerError(const std::string& message, const token& t)
		: std::runtime_error(message + std::format(" at line {} column {}", t._line, t._column)) {}
	LexerError(const std::string& message, int line, int column)
		: std::runtime_error(message + std::format(" at line {} column {}", line, column)) {}
};

class Lexer {
private:
	size_t _start = 0;
	size_t _pos = 0;
	int _line = 1;
	int _start_line = 1;
	int _start_column = 1;
	int _column = 1;

	const std::string& _src;
	//== == == == == == == == == == == == == == == == == == == == == == == == == == == == == == Internal Operations 
	bool check(const char& c) {
		return static_cast<unsigned char>(peek()) == c;
	}
	bool match(const char& c) {
		if (peek() != c) return false;
		advance();
		return true;
	}
	bool at_end() {
		return _pos >= _src.size();
	}
	bool isLetterOrNumber(const char& c) {
		return ((c & 223) >= 'A' && (c & 223) <= 'Z') || (c >= '0' && c <= '9');
	}
	bool isLetter(const char& c) {
		return ((c & 223) >= 'A' && (c & 223) <= 'Z');
	}
	const char& peek(int off = 0) {
		return (_pos + off) < _src.size() ? _src[(_pos + off)] : '\0';
	}
	const char& advance() {
		if (at_end()) return '\0';
		const char& c = _src[_pos++];
		if (c == '\n') { ++_line; _column = 1; }
		else { ++_column; }
		return _src[_pos];
	}
	token make_token(const token_kind& t) {
		const std::string& s = _src.substr(_start, _pos - _start);
		return token{ t,s,_start_line,_start_column };
	}
	void begin_token() {
		_start = _pos;
		_start_line = _line;
		_start_column = _column;
	}
	//====================================================================================================LEXING
	void skip_whitespace_and_comments() {
		begin_token();
		while (true) {
			if (at_end()) return;
			if (isspace(static_cast<unsigned char>(peek()))) { advance(); continue; }
			if (peek() == '/' && peek(1) == '/') {
				while (!at_end() && peek() != '\n') advance();
				continue;
			}
			if (peek() == '/' && peek(1) == '*') {
				begin_token();                 // error location = comment start
				advance(); advance();
				while (!at_end() && !(peek() == '*' && peek(1) == '/')) advance();
				if (at_end()) fail("unterminated block comment", _start_line, _start_column);
				advance(); advance();
				continue;
			}
			return;
		}
	}
	token read_identifier_keyword() {
		begin_token();
		while ((isLetterOrNumber(static_cast<unsigned char>(peek())) || check('_')) && !at_end()) {
			advance();
		}
		return check_keyword();
	}
	token check_keyword() {
		const std::string& s = _src.substr(_start, _pos - _start);
		if (s == "print") return make_token(token_kind::kw_print);
		if (s == "printline") return make_token(token_kind::kw_println);
		
		if (s == "forge") return make_token(token_kind::kw_forge);
		if (s == "float") return make_token(token_kind::kw_float);
		if (s == "false") return make_token(token_kind::kw_false);
		
		if (s == "int") return make_token(token_kind::kw_int);
		if (s == "mut") return make_token(token_kind::kw_mut);
		if (s == "var") return make_token(token_kind::kw_var);
		if (s == "char") return make_token(token_kind::kw_char);
		if (s == "true") return make_token(token_kind::kw_true);
		if (s == "bool") return make_token(token_kind::kw_bool);
		if (s == "const") return make_token(token_kind::kw_const);
		if (s == "string") return make_token(token_kind::kw_string);
		if (s == "return") return make_token(token_kind::kw_return);
		return make_token(token_kind::ident);
	}
	token read_number() {
		bool is_float = false;
		begin_token();
		while (isdigit(static_cast<unsigned char>(peek())) && !at_end()) {
			advance();
			if (match('.')) {
				if (!is_float)
					is_float = true;
				else
					fail("Invalid form of floating point token");
			}
		}
		return make_token(is_float ? token_kind::lit_float : token_kind::lit_int);
	}
	token read_operator_punctuation() {
		begin_token();

		if (match(';')) { return make_token(token_kind::semi); }
		if (match('(')) { return make_token(token_kind::lparen); }
		if (match(')')) { return make_token(token_kind::rparen); }
		if (match('{')) { return make_token(token_kind::lbrace); }
		if (match('}')) { return make_token(token_kind::rbrace); }
		if (match('.')) { return make_token(token_kind::dot); }
		if (match('\'')){ return make_token(token_kind::single_quotes); }
		if (match('"')) { return make_token(token_kind::double_quotes); }
		if (match('%')) { return make_token(token_kind::op_modulo); }
		if (match('=')) { return make_token(match(':') ? token_kind::op_equal : token_kind::op_assign); }
		if (match(':')) { return make_token(match(':') ? token_kind::ascr : token_kind::colon); }
		if (match('+')) { return make_token(match('=') ? token_kind::op_plus_assign : token_kind::op_plus);}
		if (match('-')) { return make_token(match('=') ? token_kind::op_minus_assign : token_kind::op_minus); }
		if (match('*')) { return make_token(match('=') ? token_kind::op_multiply_assign : token_kind::op_multiply); }
		if (match('/')) { return make_token(match('=') ? token_kind::op_divide_assign : token_kind::op_divide); }
		if (match('!')) { return make_token( match(':') ? token_kind::op_not_equal : token_kind::op_not); }
		if (match('<')) { return make_token( match('=') ? token_kind::op_less_equal : token_kind::op_less); }
		if (match('>')) { return make_token( match('=') ? token_kind::op_greater_equal : token_kind::op_greater); }
		if (match('&')) { if (match('&')) return make_token(token_kind::op_and);}
		if (match('|')) { if (match('|')) return make_token(token_kind::op_or);}
		if (match(',')) { return make_token(token_kind::comma);}

		fail("unknow token");
	}
	token read_string_literal() {
		advance();
		begin_token();
		while (!at_end()) {
			if (check('\\')) {
				advance();
				if (at_end()) fail("unterminated string literal");
				char esc = static_cast<unsigned char>(peek());
				switch (esc) {
				case 'n': case 't': case 'r': case '\\':
				case '\'': case '"': case '0':
					break;
				default:
					fail(std::format("unknown escape '\\{}'", esc));
				}
				continue;
			}
			if (check('\"')) 
			{ 
				token t = make_token(token_kind::lit_string);
				advance(); 
				return t;
			}
			advance();
		}
		fail("unterminated string literal");
	}
	token read_char_literal() {
		advance();
		begin_token();
		int logical = 0;
		while (!at_end()) {
			if (check('\\')) {
				advance();
				if (at_end()) break;
				char esc = advance();
				switch (esc) {
				case 'n': case 't': case 'r': case '\\':
				case '\'': case '"': case '0':
					break;
				default:
					fail(std::format("unknown escape '\\{}'", esc));
				}
				++logical;
				continue;
			}
			if (check('\'')) {
				if (logical != 1)
					fail("char literal must be exactly one character");
				advance();
				return make_token(token_kind::lit_char);
			}
			advance();
			++logical;
		}
		fail("unterminated char literal");
	}
public:
	Lexer(const std::string& src) : _src(src) {}
	inline token next() {
		skip_whitespace_and_comments();

		if (at_end()) {
			begin_token();
			return make_token(token_kind::eof);
		}
		const char& c = static_cast<unsigned char>(peek());
		if (isLetter(c) || c == '_') {
			return read_identifier_keyword();
		}
		if (isdigit(c)) {
			return read_number();
		}
		if (c == '"') {
			return read_string_literal();
		}
		if (c == '\'') {
			return read_char_literal();
		}
		return read_operator_punctuation();

	}
	[[noreturn]] void fail(const std::string& msg) {
		throw LexerError(msg, make_token(token_kind::error));
	}
	[[noreturn]] void fail(const std::string& msg, int l, int c) {
		throw LexerError(msg, l, c);
	}
};