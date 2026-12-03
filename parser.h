#pragma once
#include <string>
#include <vector>
#include "token.h"
#include "ast.h"

class Parser {
public:
	Parser(const std::vector<Token>& tokens);
	std::vector<NodePtr> parse();

private:
	std::vector<Token> tokens;
	int pos;

	Token& current();
	Token& peek(int offset);
	Token& advance();
	bool check(TokenType type);
	bool match(TokenType type);
	Token expect(TokenType type, const std::string& msg);
	Token expectIdent(const std::string& msg);
	std::string where(const Token& t);
	[[noreturn]] void error(const std::string& msg);

	int parseArraySize(const std::string& what);
	std::vector<NodePtr> parseBlock();

	NodePtr parseStatement();
	NodePtr parseVarDecl();
	NodePtr parseArrayDecl(int ln, int cl);
	NodePtr parseFuncDecl();
	NodePtr parseFuncCall(const std::string& name, int ln, int cl);
	NodePtr parseAssign();
	NodePtr parseIf();
	NodePtr parseWhile();
	NodePtr parseFor();
	NodePtr parseReturn();
	NodePtr parsePrint();
	NodePtr parseIn();

	NodePtr makeBinary(const Token& opTok, NodePtr left, NodePtr right);
	NodePtr parseExpression();
	NodePtr parseComparison();
	NodePtr parseBitOr();
	NodePtr parseBitXor();
	NodePtr parseBitAnd();
	NodePtr parseShift();
	NodePtr parseUnary();
	NodePtr parsePrimary();
};
