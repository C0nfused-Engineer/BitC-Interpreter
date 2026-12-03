#pragma once
#include <string>
#include <vector>
#include <unordered_map>
#include "ast.h"

struct BitValue {
    bool isArray = false;
    int bit = 0;
    std::vector<int> bits;
};

// "bit" or "bit[N]", for error messages
std::string typeName(const BitValue& v);

// signals for break/continue/return
struct BreakSignal {};
struct ContinueSignal {};
struct ReturnSignal { BitValue value; bool hasValue = false; ASTNode* at = nullptr; };

// Parent-chained scope. declare() writes to THIS scope only; find() walks up
// the chain so assignments update the binding where it lives.
class Environment {
public:
    explicit Environment(Environment* parent = nullptr) : parent(parent) {}

    bool      declare(const std::string& name, BitValue val); // false if already in this scope
    BitValue* find(const std::string& name);                  // nullptr if undeclared

private:
    std::unordered_map<std::string, BitValue> vars;
    Environment* parent;
};

class Interpreter {
public:
    void runProgram(const std::vector<NodePtr>& statements);

    // Deepest allowed chain of nested calls before "stack overflow" (spec §9.2).
    static constexpr int MAX_CALL_DEPTH = 1000;

private:
    Environment  globalEnv;
    Environment* currentEnv = &globalEnv;
    std::unordered_map<std::string, FuncDeclNode*> functions;
    int callDepth = 0;

    [[noreturn]] void fail(ASTNode* at, const std::string& msg);

    void     execStatement(ASTNode* node);
    void     execBody(const std::vector<NodePtr>& body);   // runs in a fresh child scope
    BitValue evalExpr(ASTNode* node);
    long long evalIndex(ASTNode* node);                    // index / shift amount

    void     declare(ASTNode* at, const std::string& name, const BitValue& val);
    void     execVarDecl(VarDeclNode* node);
    void     execArrayDecl(ArrayDeclNode* node);
    void     execAssign(AssignNode* node);
    void     execIf(IfNode* node);
    void     execWhile(WhileNode* node);
    void     execFor(ForNode* node);
    void     execPrint(PrintNode* node);

    BitValue applyBinary(ASTNode* at, const std::string& op, const BitValue& left, const BitValue& right);
    BitValue evalBinaryOp(BinaryOpNode* node);
    BitValue evalShift(BinaryOpNode* node);
    BitValue evalUnaryOp(UnaryOpNode* node);
    BitValue evalIdentifier(IdentifierNode* node);
    BitValue evalIndexExpr(IndexNode* node);
    BitValue evalFuncCall(FuncCallNode* node);
    BitValue evalIn(InNode* node);
};
