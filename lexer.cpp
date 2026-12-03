#include "lexer.h"
#include <stdexcept>
#include <unordered_map>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>

Lexer::Lexer(const std::string& source) : source(source), pos(0), line(1), col(1) {}

char Lexer::current() {
	if (pos >= (int)source.size()) return '\0';
	return source[pos];
}

char Lexer::peek(int offset) {
	int i = pos + offset;
	if (i >= (int)source.size()) return '\0';
	return source[i];
}

char Lexer::advance() {
	char c = source[pos++];
	if (c == '\n') {
		line++;
		col = 1;
	} else {
		col++;
	}

	return c;
}

Token Lexer::makeToken(TokenType type, const std::string& text, int startCol) {
	return { type, text, line, startCol, "" };
}

void Lexer::skipWhitespace() {
	while (pos < (int)source.size() && isspace(current())) {
		advance();
	}
}

void Lexer::skipLineComment() {
	while (pos < (int)source.size() && current() != '\n') {
		advance();
	}
}

Token Lexer::readIdentKey() {
	int startCol = col;
	std::string text;

	while (pos < (int)source.size() && (isalnum(current()) || current() == '_')) {
		text += advance();
	}

	static const std::unordered_map<std::string, TokenType> keywords = {
		{"bit",      TokenType::BIT},
		{"void",     TokenType::VOID},
		{"if",       TokenType::IF},
		{"else",     TokenType::ELSE},
		{"while",    TokenType::WHILE},
		{"return",   TokenType::RETURN},
		{"break",    TokenType::BREAK},
		{"for",      TokenType::FOR},
		{"continue", TokenType::CONTINUE},
		{"include",  TokenType::INCLUDE},
		{"print",    TokenType::PRINT},
		{"true",     TokenType::BIT_LITERAL},
		{"false",    TokenType::BIT_LITERAL},
		{"NULL",     TokenType::NULL_KW},
		{"fn",       TokenType::FN},
		{"in",       TokenType::IN},
		{"overload", TokenType::OVERLOAD},
		{"ptr",      TokenType::PTR},
		{"alias",    TokenType::ALIAS},
	};

	auto it = keywords.find(text);
	TokenType type = (it != keywords.end()) ? it->second : TokenType::IDENTIFIER;
	return makeToken(type, text, startCol);
}

// A run of digits. "0" and "1" on their own are bit literals; anything else
// ("8", "16", "10") is a NUMBER, used for array sizes, indexes and shift amounts.
Token Lexer::readNumber() {
	int startCol = col;
	std::string text;

	while (pos < (int)source.size() && isdigit(current())) {
		text += advance();
	}

	if (text == "0" || text == "1")
		return makeToken(TokenType::BIT_LITERAL, text, startCol);
	return makeToken(TokenType::NUMBER, text, startCol);
}

// "path" -- only meaningful after include; there are no string values in BitC.
Token Lexer::readString() {
	int startCol = col;
	advance(); // opening quote
	std::string text;
	while (pos < (int)source.size() && current() != '"') {
		if (current() == '\n')
			throw std::runtime_error("unterminated string at line " + std::to_string(line)
				+ " col " + std::to_string(startCol));
		text += advance();
	}
	if (pos >= (int)source.size())
		throw std::runtime_error("unterminated string at line " + std::to_string(line)
			+ " col " + std::to_string(startCol));
	advance(); // closing quote
	return makeToken(TokenType::STRING, text, startCol);
}

Token Lexer::readSymbol() {
	int startCol = col;
	char c = advance();

	switch(c) {
		case '&':
			if (current() == '&') { advance(); throw std::runtime_error("'&&' is not valid in BC26; use '&' for bitwise AND at line " + std::to_string(line) + " col " + std::to_string(startCol)); }
			if(current() == '=') { advance(); return makeToken(TokenType::AMP_EQ, "&=", startCol); }
			return makeToken(TokenType::AMP, "&", startCol);
		case '|':
			if (current() == '|') { advance(); throw std::runtime_error("'||' is not valid in BC26; use '|' for bitwise OR at line " + std::to_string(line) + " col " + std::to_string(startCol)); }
			if(current() == '=') { advance(); return makeToken(TokenType::PIPE_EQ, "|=", startCol); }
			return makeToken(TokenType::PIPE, "|", startCol);

		case '=':
			if(current() == '=') { advance(); return makeToken(TokenType::EQ_EQ, "==", startCol); }
			return makeToken(TokenType::EQUALS, "=", startCol);

		case '!':
			if(current() == '=') { advance(); return makeToken(TokenType::EXC_EQ, "!=", startCol); }
			return makeToken(TokenType::EXC, "!", startCol);

		case '<':
			if(current() == '<') { advance(); return makeToken(TokenType::LSHIFT, "<<", startCol); }
			return makeToken(TokenType::LANGLE, "<", startCol);

		case '>':
			if(current() == '>') { advance(); return makeToken(TokenType::RSHIFT, ">>", startCol); }
			return makeToken(TokenType::RANGLE, ">", startCol);

		case '-':
			if(current() == '>') { advance(); return makeToken(TokenType::ARROW, "->", startCol); }
			// bare minus not supported yet — fall through to error
			break;

		case '^':
			if(current() == '=') { advance(); return makeToken(TokenType::CARET_EQ, "^=", startCol); }
			return makeToken(TokenType::CARET, "^", startCol);
		case '~': return makeToken(TokenType::TILDE, "~", startCol);
		case '#': return makeToken(TokenType::HASH, "#", startCol);
		case '.': return makeToken(TokenType::DOT, ".", startCol);
		case ';': return makeToken(TokenType::SEMICOLON, ";", startCol);
		case ',': return makeToken(TokenType::COMMA, ",", startCol);
		case '(': return makeToken(TokenType::LPAREN, "(", startCol);
		case ')': return makeToken(TokenType::RPAREN, ")", startCol);
		case '{': return makeToken(TokenType::LBRACE, "{", startCol);
		case '}': return makeToken(TokenType::RBRACE, "}", startCol);
		case '[': return makeToken(TokenType::LBRACKET, "[", startCol);
		case ']': return makeToken(TokenType::RBRACKET, "]", startCol);

		case ':':
			if(current() == ':') { advance(); return makeToken(TokenType::COLON_COLON, "::", startCol); }
			return makeToken(TokenType::COLON, ":", startCol);
	}

	throw std::runtime_error("unexpected character '" + std::string(1, c)
		+ "' at line " + std::to_string(line)
		+ " col " + std::to_string(startCol));
}

std::vector<Token> Lexer::tokenize() {
	std::vector<Token> tokens;

	while(true) {
		skipWhitespace();

		if(pos >= (int)source.size()) {
			tokens.push_back(makeToken(TokenType::END_OF_FILE, "", col));
			break;
		}

		char c = current();

		if(c == '/' && peek(1) == '/') {
			skipLineComment();
			continue;
		}

		if(isalpha(c) || c == '_') {
			tokens.push_back(readIdentKey());
		} else if (isdigit(c)) {
			tokens.push_back(readNumber());
		} else if (c == '"') {
			tokens.push_back(readString());
		} else {
			tokens.push_back(readSymbol());
		}
	}

	return tokens;
}

// ─── Files and includes ──────────────────────────────────────────────────────

static bool readWholeFile(const std::string& path, std::string& src) {
	std::ifstream file(path, std::ios::binary);
	if (!file.is_open()) return false;
	std::stringstream buffer;
	buffer << file.rdbuf();
	src = buffer.str();
	if (src.size() >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF)
		src.erase(0, 3); // UTF-8 BOM
	return true;
}

// Spec §8.1: `include "file.bc";` inserts the named file at the include site.
// Paths are relative to the including file's directory; a file that includes
// itself, directly or through others, is an error.
// A short name for messages: relative to the working directory when possible.
static std::string displayName(const std::filesystem::path& p) {
	std::error_code ec;
	std::filesystem::path rel = std::filesystem::relative(p, ec);
	std::string r = rel.generic_string();
	return (ec || r.empty() || r.rfind("..", 0) == 0) ? p.string() : r;
}

static std::vector<Token> loadFile(const std::filesystem::path& path,
                                   std::vector<std::filesystem::path>& stack) {
	namespace fs = std::filesystem;
	bool isRoot = stack.size() == 1;
	std::string shown = displayName(path);
	std::string src;
	if (!readWholeFile(path.string(), src))
		throw std::runtime_error("could not open file '" + shown + "'");

	std::vector<Token> raw;
	try {
		raw = Lexer(src).tokenize();
	} catch (std::exception& e) {
		throw std::runtime_error(std::string(e.what()) + (isRoot ? "" : " in " + shown));
	}
	for (Token& t : raw) t.file = shown;

	std::vector<Token> out;
	for (size_t i = 0; i < raw.size(); i++) {
		Token& t = raw[i];
		if (t.type == TokenType::END_OF_FILE) break;
		if (t.type != TokenType::INCLUDE) { out.push_back(t); continue; }

		auto where = [&](const Token& at) {
			return " at line " + std::to_string(at.line) + " col " + std::to_string(at.col)
				+ (isRoot ? "" : " in " + shown);
		};
		if (i + 1 >= raw.size() || raw[i + 1].type != TokenType::STRING)
			throw std::runtime_error("expected a file path in quotes after 'include'" + where(t));
		if (i + 2 >= raw.size() || raw[i + 2].type != TokenType::SEMICOLON)
			throw std::runtime_error("expected ';' after include path" + where(raw[i + 1]));

		fs::path target = fs::weakly_canonical(path.parent_path() / raw[i + 1].text);
		if (std::find(stack.begin(), stack.end(), target) != stack.end())
			throw std::runtime_error("circular include of '" + raw[i + 1].text + "'" + where(raw[i + 1]));
		if (!fs::exists(target))
			throw std::runtime_error("could not open include file '" + raw[i + 1].text + "'" + where(raw[i + 1]));

		stack.push_back(target);
		std::vector<Token> inner = loadFile(target, stack);
		stack.pop_back();
		out.insert(out.end(), inner.begin(), inner.end());
		i += 2; // skip STRING and SEMICOLON
	}
	return out;
}

std::vector<Token> tokenizeFile(const std::string& path) {
	namespace fs = std::filesystem;
	fs::path root = fs::weakly_canonical(fs::path(path));
	std::vector<fs::path> stack{ root };
	std::vector<Token> tokens = loadFile(root, stack);
	Token eof{ TokenType::END_OF_FILE, "", tokens.empty() ? 1 : tokens.back().line, 0, displayName(root) };
	tokens.push_back(eof);
	return tokens;
}
