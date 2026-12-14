#pragma once

#include<string>
#include<format>

enum class token_kind {
	ident,
	lit_int,

	kw_const,
	kw_mut,
	kw_int,
	kw_fio,
	kw_print,
	kw_println,
	kw_return,

	op_assign,

	semi,
	ascr,
	colon,
	lparen,
	rparen,
	lbrace,
	rbrace,


	error,
	eof
};
static std::string show_token(token_kind k) {
	switch (k) {

	case token_kind::ident:
		return "identifier";
	case token_kind::lit_int:
		return "integer literal";
	case token_kind::kw_int:
		return "integer keyword";
	case token_kind::kw_const:
		return "const keyword";
	case token_kind::kw_mut:
		return "mut keyword";
	case token_kind::semi:
		return "semicolon";
	case token_kind::ascr:
		return "ascription";
	case token_kind::lparen:
		return "leftParentethis";
	case token_kind::rparen:
		return "rightParentethis";
	case token_kind::op_assign:
		return "assign";
	case token_kind::eof:
		return "end of file";
	default:
		return "error";
	}
}
struct token {
	token_kind kind;
	std::string value;
	int _line = 1;
	int _column = 1;
};
class LexerError : public std::runtime_error {

public:
	LexerError(const std::string& message, token t)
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
	const char& peek(int off = 0) {
		return (_pos + off) < _src.size() ? _src[(_pos + off)] : '\0';
	}
	bool at_end() {
		return _pos >= _src.size();
	}
	const char& advance() {
		if (at_end()) return '\0';
		const char& c = _src[_pos++];
		if (c == '\n') { ++_line; _column = 1; }
		else { ++_column; }
		return _src[_pos];
	}
	token make_token(token_kind t) {
		const std::string& s = _src.substr(_start, _pos - _start);
		return token{ t,s,_start_line,_start_column };
	}
	void begin_token() {
		_start = _pos;
		_start_line = _line;
		_start_column = _column;
	}
	bool isLetterOrNumber(const char& c) {
		return ((c & 223) > 64 && (c & 223) < 91) || ((c & 223) > 47 && (c & 223) < 58);
	}
	bool isLetter(const char& c) {
		return ((c & 223) > 64 && (c & 223) < 91);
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
		while (isLetterOrNumber(static_cast<unsigned char>(peek())) && !at_end()) {
			advance();
		}
		return check_keyword();
	}
	token check_keyword() {
		const std::string& s = _src.substr(_start, _pos - _start);
		if (s == "int") return make_token(token_kind::kw_int);
		if (s == "const") return make_token(token_kind::kw_const);
		if (s == "mut") return make_token(token_kind::kw_mut);
		if (s == "print") return make_token(token_kind::kw_print);
		if (s == "printLine") return make_token(token_kind::kw_println);
		if (s == "fio") return make_token(token_kind::kw_fio);
		if (s == "return") return make_token(token_kind::kw_return);
		return make_token(token_kind::ident);
	}
	token read_number() {
		begin_token();
		while (isdigit(static_cast<unsigned char>(peek())) && !at_end())
			advance();
		return make_token(token_kind::lit_int);
	}
	token read_operator_punctuation() {
		begin_token();
		if (match('=')) { return make_token(token_kind::op_assign); }
		if (match(':')) { return (match(':')) ? make_token(token_kind::ascr) : make_token(token_kind::colon); }
		if (match(';')) { return make_token(token_kind::semi); }
		if (match('(')) { return make_token(token_kind::lparen); }
		if (match(')')) { return make_token(token_kind::rparen); }
		if (match('{')) { return make_token(token_kind::lbrace); }
		if (match('}')) { return make_token(token_kind::rbrace); }
		fail("unknow token");
	}

public:
	Lexer(const std::string& src) : _src(src) {}
	token next() {
		skip_whitespace_and_comments();

		if (at_end()) {
			begin_token();
			return make_token(token_kind::eof);
		}
		if (isLetter(static_cast<unsigned char>(peek()))) {
			return read_identifier_keyword();
		}
		if (isdigit(peek())) {
			return read_number();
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