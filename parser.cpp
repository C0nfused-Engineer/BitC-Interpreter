#include "parser.h"
#include <stdexcept>

Parser::Parser(const std::vector<Token>& tokens) : tokens(tokens), pos(0) {}

Token& Parser::current() { return tokens[pos]; }

Token& Parser::peek(int offset) {
	int i = pos + offset;
	if (i >= (int)tokens.size()) return tokens.back();
	return tokens[i];
}

Token& Parser::advance() {
	Token& t = tokens[pos];
	if (pos < (int)tokens.size() - 1) pos++;
	return t;
}

bool Parser::check(TokenType type) {
	return current().type == type;
}

bool Parser::match(TokenType type) {
	if (check(type)) { advance(); return true; }
	return false;
}

// " at line L col C", plus the file name when the token came from an include.
std::string Parser::where(const Token& t) {
	std::string s = " at line " + std::to_string(t.line) + " col " + std::to_string(t.col);
	if (!t.file.empty() && t.file != tokens.back().file)
		s += " in " + t.file;
	return s;
}

[[noreturn]] void Parser::error(const std::string& msg) {
	if (check(TokenType::END_OF_FILE))
		throw std::runtime_error(msg + " at end of file");
	throw std::runtime_error(msg + where(current()) + " (got '" + current().text + "')");
}

Token Parser::expect(TokenType type, const std::string& msg) {
	if (!check(type)) error(msg);
	return advance();
}

static bool isReserved(TokenType t) {
	return t == TokenType::NULL_KW || t == TokenType::OVERLOAD ||
		t == TokenType::PTR || t == TokenType::ALIAS;
}

// An identifier where a name is being declared or used. Reserved words get
// the spec's dedicated error instead of a generic "expected identifier".
Token Parser::expectIdent(const std::string& msg) {
	if (isReserved(current().type)) {
		throw std::runtime_error("keyword '" + current().text
			+ "' is reserved and not yet implemented" + where(current()));
	}
	return expect(TokenType::IDENTIFIER, msg);
}

// The N in bit[N]. "1" lexes as a bit literal, so accept that too.
int Parser::parseArraySize(const std::string& what) {
	expect(TokenType::LBRACKET, "expected '['");
	Token sz = current();
	if (!check(TokenType::NUMBER) && !check(TokenType::BIT_LITERAL))
		error("expected " + what);
	if (sz.text == "true" || sz.text == "false")
		error("expected " + what);
	advance();
	int n = std::stoi(sz.text);
	if (n <= 0)
		throw std::runtime_error("array size must be at least 1" + where(sz));
	expect(TokenType::RBRACKET, "expected ']'");
	return n;
}

std::vector<NodePtr> Parser::parse() {
	std::vector<NodePtr> statements;
	while (!check(TokenType::END_OF_FILE)) {
		statements.push_back(parseStatement());
	}
	return statements;
}

std::vector<NodePtr> Parser::parseBlock() {
	expect(TokenType::LBRACE, "expected '{'");
	std::vector<NodePtr> body;
	while (!check(TokenType::RBRACE) && !check(TokenType::END_OF_FILE)) {
		body.push_back(parseStatement());
	}
	expect(TokenType::RBRACE, "expected '}'");
	return body;
}

NodePtr Parser::parseStatement() {
	// reserved keyword guards — error immediately, do not parse further
	if (isReserved(current().type)) {
		throw std::runtime_error("keyword '" + current().text
			+ "' is reserved and not yet implemented" + where(current()));
	}

	if (check(TokenType::FN)) return parseFuncDecl();

	if (check(TokenType::BIT)) {
		NodePtr decl = parseVarDecl();
		expect(TokenType::SEMICOLON, "expected ';'");
		return decl;
	}
	if (check(TokenType::IF))     return parseIf();
	if (check(TokenType::WHILE))  return parseWhile();
	if (check(TokenType::FOR))    return parseFor();
	if (check(TokenType::RETURN)) return parseReturn();
	if (check(TokenType::PRINT))  return parsePrint();

	if (check(TokenType::BREAK)) {
		int ln = current().line, cl = current().col;
		advance();
		expect(TokenType::SEMICOLON, "expected ';' after break");
		auto node = std::make_unique<BreakNode>();
		node->line = ln; node->col = cl;
		return node;
	}
	if (check(TokenType::CONTINUE)) {
		int ln = current().line, cl = current().col;
		advance();
		expect(TokenType::SEMICOLON, "expected ';' after continue");
		auto node = std::make_unique<ContinueNode>();
		node->line = ln; node->col = cl;
		return node;
	}

	if (check(TokenType::INCLUDE)) {
		// tokenizeFile() splices includes away, so one only reaches the parser
		// when a program is parsed from a string rather than from a file.
		error("include is only supported when running a file");
	}

	// IDENTIFIER — either a function call statement or an assignment.
	if (check(TokenType::IDENTIFIER)) {
		if (peek(1).type == TokenType::LPAREN) {
			int ln = current().line, cl = current().col;
			std::string name = advance().text;
			NodePtr call = parseFuncCall(name, ln, cl);
			expect(TokenType::SEMICOLON, "expected ';' after function call");
			return call;
		}
		NodePtr assign = parseAssign();
		expect(TokenType::SEMICOLON, "expected ';'");
		return assign;
	}

	error("unexpected token");
}

// -----------------------------------------------------------------------
// Variable / array declarations (the caller consumes the ';')
// -----------------------------------------------------------------------

NodePtr Parser::parseVarDecl() {
	int ln = current().line, cl = current().col;
	expect(TokenType::BIT, "expected 'bit'");

	if (check(TokenType::LBRACKET)) {
		return parseArrayDecl(ln, cl);
	}

	Token name = expectIdent("expected variable name");
	expect(TokenType::EQUALS, "expected '='");
	NodePtr init = parseExpression();

	auto node = std::make_unique<VarDeclNode>();
	node->line = ln; node->col = cl;
	node->name = name.text;
	node->initializer = std::move(init);
	return node;
}

NodePtr Parser::parseArrayDecl(int ln, int cl) {
	// 'bit' already consumed, now at '['
	int size = parseArraySize("array size");

	Token name = expectIdent("expected array name");
	expect(TokenType::EQUALS, "expected '='");
	NodePtr init = parseExpression();

	auto node = std::make_unique<ArrayDeclNode>();
	node->line = ln; node->col = cl;
	node->name = name.text;
	node->size = size;
	node->initializer = std::move(init);
	return node;
}

// -----------------------------------------------------------------------
// Function declaration
// Grammar: fn NAME ( paramList ) -> returnType { body }
//       or fn NAME ( paramList )              { body }   (void)
// -----------------------------------------------------------------------

NodePtr Parser::parseFuncDecl() {
	int ln = current().line, cl = current().col;
	expect(TokenType::FN, "expected 'fn'");

	Token name = expectIdent("expected function name");
	expect(TokenType::LPAREN, "expected '(' after function name");

	std::vector<ParamNode> params;
	while (!check(TokenType::RPAREN) && !check(TokenType::END_OF_FILE)) {
		ParamNode param;
		expect(TokenType::BIT, "expected 'bit' in parameter type");

		if (check(TokenType::LBRACKET)) {
			param.isArray = true;
			param.arraySize = parseArraySize("array size in parameter type");
		}

		Token pname = expectIdent("expected parameter name");
		param.name = pname.text;
		params.push_back(param);

		if (!check(TokenType::RPAREN)) {
			expect(TokenType::COMMA, "expected ',' between parameters");
		}
	}
	expect(TokenType::RPAREN, "expected ')'");

	auto node = std::make_unique<FuncDeclNode>();
	node->line = ln; node->col = cl;
	node->name = name.text;
	node->params = std::move(params);

	// Optional return type: -> bit  or  -> bit[N]
	if (match(TokenType::ARROW)) {
		expect(TokenType::BIT, "expected 'bit' as return type after '->'");
		node->returnsVoid = false;
		if (check(TokenType::LBRACKET)) {
			node->returnsArray = true;
			node->returnSize = parseArraySize("return array size");
		}
	}

	if (!check(TokenType::LBRACE)) error("expected '{' before function body");
	node->body = parseBlock();
	return node;
}

// -----------------------------------------------------------------------
// Function call (called from parsePrimary and parseStatement)
// The identifier has already been consumed by the caller.
// -----------------------------------------------------------------------

NodePtr Parser::parseFuncCall(const std::string& name, int ln, int cl) {
	expect(TokenType::LPAREN, "expected '(' in function call");

	auto node = std::make_unique<FuncCallNode>();
	node->line = ln; node->col = cl;
	node->name = name;

	while (!check(TokenType::RPAREN) && !check(TokenType::END_OF_FILE)) {
		node->args.push_back(parseExpression());
		if (!check(TokenType::RPAREN)) {
			expect(TokenType::COMMA, "expected ',' between arguments");
		}
	}
	expect(TokenType::RPAREN, "expected ')' after arguments");

	return node;
}

// x = e   x &= e   x |= e   x ^= e   a[i] = e   a[i] ^= e
// (the caller consumes the ';' so this can also be a for-loop step)
NodePtr Parser::parseAssign() {
	int ln = current().line, cl = current().col;
	Token name = expectIdent("expected identifier");

	auto node = std::make_unique<AssignNode>();
	node->line = ln; node->col = cl;
	node->name = name.text;

	if (match(TokenType::LBRACKET)) {
		node->index = parseExpression();
		expect(TokenType::RBRACKET, "expected ']' after index");
	}

	if      (match(TokenType::EQUALS))   node->op = "=";
	else if (match(TokenType::AMP_EQ))   node->op = "&=";
	else if (match(TokenType::PIPE_EQ))  node->op = "|=";
	else if (match(TokenType::CARET_EQ)) node->op = "^=";
	else error("expected '=', '&=', '|=' or '^='");

	node->value = parseExpression();
	return node;
}

// if (c) { } else if (c) { } else { }
NodePtr Parser::parseIf() {
	int ln = current().line, cl = current().col;
	expect(TokenType::IF, "expected 'if'");
	expect(TokenType::LPAREN, "expected '('");
	NodePtr cond = parseExpression();
	expect(TokenType::RPAREN, "expected ')'");

	auto node = std::make_unique<IfNode>();
	node->line = ln; node->col = cl;
	node->condition = std::move(cond);
	node->thenBody = parseBlock();

	if (match(TokenType::ELSE)) {
		if (check(TokenType::IF)) {
			node->elseBody.push_back(parseIf());
		} else {
			node->elseBody = parseBlock();
		}
	}
	return node;
}

NodePtr Parser::parseWhile() {
	int ln = current().line, cl = current().col;
	expect(TokenType::WHILE, "expected 'while'");
	expect(TokenType::LPAREN, "expected '('");
	NodePtr cond = parseExpression();
	expect(TokenType::RPAREN, "expected ')'");

	auto node = std::make_unique<WhileNode>();
	node->line = ln; node->col = cl;
	node->condition = std::move(cond);
	node->body = parseBlock();
	return node;
}

// for (init; condition; step) { body }
//   init:      a declaration (bit x = ..., bit[N] a = ...) or an assignment, or empty
//   condition: any bit expression, or empty for "always"
//   step:      an assignment, or empty
NodePtr Parser::parseFor() {
	int ln = current().line, cl = current().col;
	expect(TokenType::FOR, "expected 'for'");
	expect(TokenType::LPAREN, "expected '(' after 'for'");

	auto node = std::make_unique<ForNode>();
	node->line = ln; node->col = cl;

	if (!check(TokenType::SEMICOLON)) {
		if (check(TokenType::BIT)) node->init = parseVarDecl();
		else                       node->init = parseAssign();
	}
	expect(TokenType::SEMICOLON, "expected ';' after for-loop initializer");

	if (!check(TokenType::SEMICOLON)) node->condition = parseExpression();
	expect(TokenType::SEMICOLON, "expected ';' after for-loop condition");

	if (!check(TokenType::RPAREN)) node->step = parseAssign();
	expect(TokenType::RPAREN, "expected ')' after for-loop step");

	node->body = parseBlock();
	return node;
}

NodePtr Parser::parseReturn() {
	int ln = current().line, cl = current().col;
	expect(TokenType::RETURN, "expected 'return'");

	auto node = std::make_unique<ReturnNode>();
	node->line = ln; node->col = cl;

	if (!check(TokenType::SEMICOLON)) {
		node->value = parseExpression();
	}
	expect(TokenType::SEMICOLON, "expected ';'");
	return node;
}

// print(expr);
NodePtr Parser::parsePrint() {
	int ln = current().line, cl = current().col;
	expect(TokenType::PRINT, "expected 'print'");
	expect(TokenType::LPAREN, "expected '(' after 'print'");
	NodePtr val = parseExpression();
	expect(TokenType::RPAREN, "expected ')' after print expression");
	expect(TokenType::SEMICOLON, "expected ';'");

	auto node = std::make_unique<PrintNode>();
	node->line = ln; node->col = cl;
	node->value = std::move(val);
	return node;
}

// in() — parsed as a primary expression, no arguments
NodePtr Parser::parseIn() {
	int ln = current().line, cl = current().col;
	expect(TokenType::IN, "expected 'in'");
	expect(TokenType::LPAREN, "expected '(' after 'in'");
	expect(TokenType::RPAREN, "expected ')' - in() takes no arguments");

	auto node = std::make_unique<InNode>();
	node->line = ln; node->col = cl;
	return node;
}

// -----------------------------------------------------------------------
// Expressions (precedence climbing — lowest to highest)
// -----------------------------------------------------------------------

NodePtr Parser::makeBinary(const Token& opTok, NodePtr left, NodePtr right) {
	auto node = std::make_unique<BinaryOpNode>();
	node->line = opTok.line; node->col = opTok.col;
	node->op = opTok.text;
	node->left = std::move(left);
	node->right = std::move(right);
	return node;
}

NodePtr Parser::parseExpression() {
	return parseComparison();
}

NodePtr Parser::parseComparison() {
	NodePtr left = parseBitOr();

	while (check(TokenType::EQ_EQ) || check(TokenType::EXC_EQ) ||
		check(TokenType::LANGLE) || check(TokenType::RANGLE)) {
		Token op = advance();
		NodePtr right = parseBitOr();
		left = makeBinary(op, std::move(left), std::move(right));
	}
	return left;
}

NodePtr Parser::parseBitOr() {
	NodePtr left = parseBitXor();

	while (check(TokenType::PIPE)) {
		Token op = advance();
		NodePtr right = parseBitXor();
		left = makeBinary(op, std::move(left), std::move(right));
	}
	return left;
}

NodePtr Parser::parseBitXor() {
	NodePtr left = parseBitAnd();

	while (check(TokenType::CARET)) {
		Token op = advance();
		NodePtr right = parseBitAnd();
		left = makeBinary(op, std::move(left), std::move(right));
	}
	return left;
}

NodePtr Parser::parseBitAnd() {
	NodePtr left = parseShift();

	while (check(TokenType::AMP)) {
		Token op = advance();
		NodePtr right = parseShift();
		left = makeBinary(op, std::move(left), std::move(right));
	}
	return left;
}

NodePtr Parser::parseShift() {
	NodePtr left = parseUnary();

	while (check(TokenType::LSHIFT) || check(TokenType::RSHIFT)) {
		Token op = advance();
		NodePtr right = parseUnary();
		left = makeBinary(op, std::move(left), std::move(right));
	}
	return left;
}

NodePtr Parser::parseUnary() {
	if (check(TokenType::TILDE) || check(TokenType::EXC)) {
		Token op = advance();
		NodePtr operand = parseUnary(); // right-associative

		auto node = std::make_unique<UnaryOpNode>();
		node->line = op.line; node->col = op.col;
		node->op = op.text;
		node->operand = std::move(operand);
		return node;
	}
	return parsePrimary();
}

NodePtr Parser::parsePrimary() {
	// parenthesised expression
	if (check(TokenType::LPAREN)) {
		advance();
		NodePtr expr = parseExpression();
		expect(TokenType::RPAREN, "expected ')'");
		return expr;
	}

	// array literal {1, 0, 1, 0}
	if (check(TokenType::LBRACE)) {
		int ln = current().line, cl = current().col;
		advance();
		auto node = std::make_unique<ArrayLiteralNode>();
		node->line = ln; node->col = cl;

		if (!check(TokenType::RBRACE)) {
			node->elements.push_back(parseExpression());
			while (match(TokenType::COMMA)) {
				node->elements.push_back(parseExpression());
			}
		}
		expect(TokenType::RBRACE, "expected '}'");
		return node;
	}

	if (check(TokenType::IN)) {
		return parseIn();
	}

	// bit literal: 0, 1, true, false
	if (check(TokenType::BIT_LITERAL)) {
		int ln = current().line, cl = current().col;
		Token t = advance();
		auto node = std::make_unique<BitLiteralNode>();
		node->line = ln; node->col = cl;
		node->value = (t.text == "1" || t.text == "true") ? 1 : 0;
		return node;
	}

	// number (index or shift amount)
	if (check(TokenType::NUMBER)) {
		int ln = current().line, cl = current().col;
		Token t = advance();
		auto node = std::make_unique<NumberNode>();
		node->line = ln; node->col = cl;
		node->value = std::stoi(t.text);
		return node;
	}

	if (isReserved(current().type)) {
		throw std::runtime_error("keyword '" + current().text
			+ "' is reserved and not yet implemented" + where(current()));
	}

	// identifier, function call or a[i]
	if (check(TokenType::IDENTIFIER)) {
		int ln = current().line, cl = current().col;
		Token t = advance();

		if (check(TokenType::LPAREN)) {
			return parseFuncCall(t.text, ln, cl);
		}

		if (match(TokenType::LBRACKET)) {
			auto node = std::make_unique<IndexNode>();
			node->line = ln; node->col = cl;
			node->name = t.text;
			node->index = parseExpression();
			expect(TokenType::RBRACKET, "expected ']' after index");
			return node;
		}

		auto node = std::make_unique<IdentifierNode>();
		node->line = ln; node->col = cl;
		node->name = t.text;
		return node;
	}

	error("unexpected token");
}
