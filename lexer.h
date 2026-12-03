#pragma once
#include <string>
#include <vector>
#include "token.h"

class Lexer {
	public:
		Lexer(const std::string& source);
		std::vector<Token> tokenize();

	private:
		std::string source;
		int pos;
		int line;
		int col;

		char current();
		char peek(int offset);
		char advance();

		void skipWhitespace();
		void skipLineComment();

		Token readIdentKey();
		Token readNumber();
		Token readString();
		Token readSymbol();

		Token makeToken(TokenType type, const std::string& text, int startCol);
};

// Reads a .bc file, lexes it and splices in every `include "file";`.
// Throws std::runtime_error on lexer errors, missing files and circular includes.
std::vector<Token> tokenizeFile(const std::string& path);
