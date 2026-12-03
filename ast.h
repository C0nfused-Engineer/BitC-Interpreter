#pragma once
#include <string>
#include <vector>
#include <memory>

struct ASTNode {
	virtual ~ASTNode() = default;
	int line = 0;
	int col = 0;
};

using NodePtr = std::unique_ptr<ASTNode>;

struct BitLiteralNode : ASTNode {
	int value = 0; // 0 or 1
};

struct NumberNode : ASTNode {
	int value = 0;
};

struct IdentifierNode : ASTNode {
	std::string name;
};

struct BinaryOpNode : ASTNode {
	std::string op;
	NodePtr left;
	NodePtr right;
};

struct UnaryOpNode : ASTNode {
	std::string op;
	NodePtr operand;
};

struct ArrayLiteralNode : ASTNode {
	std::vector<NodePtr> elements;
};

struct VarDeclNode : ASTNode {
	std::string name;
	NodePtr initializer;
};

struct ArrayDeclNode : ASTNode {
	std::string name;
	int size = 0;
	NodePtr initializer;
};

// a[i] used as an expression
struct IndexNode : ASTNode {
	std::string name;
	NodePtr index;
};

// x = v;  x &= v;  a[i] = v;  a[i] ^= v;
struct AssignNode : ASTNode {
	std::string name;
	std::string op = "=";   // "=", "&=", "|=" or "^="
	NodePtr index;          // set when assigning to a single element
	NodePtr value;
};

// else if is stored as an elseBody holding a single nested IfNode
struct IfNode : ASTNode {
	NodePtr condition;
	std::vector<NodePtr> thenBody;
	std::vector<NodePtr> elseBody;
};

struct WhileNode : ASTNode {
	NodePtr condition;
	std::vector<NodePtr> body;
};

// for (init; condition; step) { body }  -- any of the three may be empty
struct ForNode : ASTNode {
	NodePtr init;       // VarDeclNode, ArrayDeclNode or AssignNode
	NodePtr condition;  // empty means "always true"
	NodePtr step;       // AssignNode
	std::vector<NodePtr> body;
};

struct ReturnNode : ASTNode {
	NodePtr value;
};

struct BreakNode : ASTNode {};

struct ContinueNode : ASTNode {};

struct PrintNode : ASTNode {
	NodePtr value;
};

struct BlockNode : ASTNode {
	std::vector<NodePtr> statements;
};

struct ParamNode {
	bool        isArray = false;
	int         arraySize = 0; 
	std::string name;
};

struct FuncDeclNode : ASTNode {
	std::string            name;
	std::vector<ParamNode> params;
	bool                   returnsVoid = true;
	bool                   returnsArray = false;
	int                    returnSize = 0;
	std::vector<NodePtr>   body;
};

struct FuncCallNode : ASTNode {
	std::string          name;
	std::vector<NodePtr> args;
};

struct InNode : ASTNode {};