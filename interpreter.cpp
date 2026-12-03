#include "interpreter.h"
#include <stdexcept>
#include <iostream>

// ─── Helpers ─────────────────────────────────────────────────────────────────

std::string typeName(const BitValue& v) {
    return v.isArray ? "bit[" + std::to_string(v.bits.size()) + "]" : "bit";
}

static BitValue scalar(int b) { return { false, b ? 1 : 0, {} }; }

// Runtime errors follow spec §9.3: "<description> at line L col C".
// main() adds the leading "Error: ".
void Interpreter::fail(ASTNode* at, const std::string& msg) {
    if (at && at->line > 0)
        throw std::runtime_error(msg + " at line " + std::to_string(at->line)
            + " col " + std::to_string(at->col));
    throw std::runtime_error(msg);
}

// ─── Environment ─────────────────────────────────────────────────────────────

bool Environment::declare(const std::string& name, BitValue val) {
    if (vars.count(name)) return false;
    vars[name] = std::move(val);
    return true;
}

BitValue* Environment::find(const std::string& name) {
    auto it = vars.find(name);
    if (it != vars.end()) return &it->second;
    if (parent)           return parent->find(name);
    return nullptr;
}

// ─── Top level ───────────────────────────────────────────────────────────────

// Two-pass execution.
// Pass 1 — register every function declaration so forward calls resolve.
// Pass 2 — execute all non-function statements in order.
void Interpreter::runProgram(const std::vector<NodePtr>& statements) {
    for (auto& stmt : statements) {
        if (auto* fn = dynamic_cast<FuncDeclNode*>(stmt.get())) {
            if (functions.count(fn->name))
                fail(fn, "duplicate function definition '" + fn->name + "'");
            functions[fn->name] = fn;
        }
    }

    for (auto& stmt : statements) {
        if (dynamic_cast<FuncDeclNode*>(stmt.get())) continue;
        try {
            execStatement(stmt.get());
        }
        catch (BreakSignal&)    { fail(stmt.get(), "'break' outside of a loop"); }
        catch (ContinueSignal&) { fail(stmt.get(), "'continue' outside of a loop"); }
        catch (ReturnSignal& r) { fail(r.at, "'return' outside of a function"); }
    }
}

// ─── Statement dispatch ───────────────────────────────────────────────────────

void Interpreter::execStatement(ASTNode* node) {
    if (auto* n = dynamic_cast<VarDeclNode*>(node))   { execVarDecl(n);   return; }
    if (auto* n = dynamic_cast<ArrayDeclNode*>(node)) { execArrayDecl(n); return; }
    if (auto* n = dynamic_cast<AssignNode*>(node))    { execAssign(n);    return; }
    if (auto* n = dynamic_cast<IfNode*>(node))        { execIf(n);        return; }
    if (auto* n = dynamic_cast<WhileNode*>(node))     { execWhile(n);     return; }
    if (auto* n = dynamic_cast<ForNode*>(node))       { execFor(n);       return; }
    if (auto* n = dynamic_cast<PrintNode*>(node))     { execPrint(n);     return; }

    if (dynamic_cast<BreakNode*>(node))    { throw BreakSignal{}; }
    if (dynamic_cast<ContinueNode*>(node)) { throw ContinueSignal{}; }

    if (auto* n = dynamic_cast<ReturnNode*>(node)) {
        ReturnSignal sig;
        sig.at = n;
        if (n->value) { sig.value = evalExpr(n->value.get()); sig.hasValue = true; }
        throw sig;
    }

    // function call used as a statement (void call or discarded value)
    if (auto* n = dynamic_cast<FuncCallNode*>(node)) {
        evalFuncCall(n);
        return;
    }

    if (dynamic_cast<FuncDeclNode*>(node))
        fail(node, "functions may not be declared inside other functions");

    fail(node, "unknown statement");
}

// Runs a block body in its own child scope; the scope is dropped however the
// block is left (normally, break, continue, return or an error).
void Interpreter::execBody(const std::vector<NodePtr>& body) {
    Environment childEnv(currentEnv);
    Environment* saved = currentEnv;
    currentEnv = &childEnv;
    try {
        for (auto& stmt : body)
            execStatement(stmt.get());
    }
    catch (...) {
        currentEnv = saved;
        throw;
    }
    currentEnv = saved;
}

// ─── Statements ──────────────────────────────────────────────────────────────

void Interpreter::declare(ASTNode* at, const std::string& name, const BitValue& val) {
    if (functions.count(name) && currentEnv == &globalEnv)
        fail(at, "'" + name + "' is already the name of a function");
    if (!currentEnv->declare(name, val))
        fail(at, "'" + name + "' is already declared in this scope");
}

void Interpreter::execVarDecl(VarDeclNode* node) {
    BitValue val = evalExpr(node->initializer.get());
    if (val.isArray)
        fail(node, "type mismatch: cannot initialise bit '" + node->name
            + "' with a " + typeName(val));
    declare(node, node->name, val);
}

void Interpreter::execArrayDecl(ArrayDeclNode* node) {
    BitValue val = evalExpr(node->initializer.get());
    if (!val.isArray)
        fail(node, "type mismatch: cannot initialise bit[" + std::to_string(node->size)
            + "] '" + node->name + "' with a bit");
    if ((int)val.bits.size() != node->size)
        fail(node, "type mismatch: cannot initialise bit[" + std::to_string(node->size)
            + "] '" + node->name + "' with a " + typeName(val));
    declare(node, node->name, val);
}

// x = e;  x op= e;  a[i] = e;  a[i] op= e;
void Interpreter::execAssign(AssignNode* node) {
    BitValue* target = currentEnv->find(node->name);
    if (!target)
        fail(node, "undeclared identifier '" + node->name + "'");

    BitValue rhs = evalExpr(node->value.get());
    std::string binop = node->op == "=" ? "" : node->op.substr(0, 1);

    if (node->index) {
        if (!target->isArray)
            fail(node, "cannot index '" + node->name + "': it is a bit, not an array");
        long long i = evalIndex(node->index.get());
        if (i < 0 || i >= (long long)target->bits.size())
            fail(node->index.get(), "array index " + std::to_string(i)
                + " out of bounds for " + typeName(*target) + " '" + node->name + "'");
        if (rhs.isArray)
            fail(node, "type mismatch: cannot assign a " + typeName(rhs)
                + " to element '" + node->name + "[" + std::to_string(i) + "]' of type bit");
        if (!binop.empty())
            rhs = applyBinary(node, binop, scalar(target->bits[i]), rhs);
        target->bits[i] = rhs.bit;
        return;
    }

    if (!binop.empty()) {
        rhs = applyBinary(node, binop, *target, rhs);
    }
    else if (rhs.isArray != target->isArray ||
             (rhs.isArray && rhs.bits.size() != target->bits.size())) {
        // spec §3.3: no implicit conversion
        fail(node, "type mismatch: cannot assign a " + typeName(rhs) + " to '"
            + node->name + "' of type " + typeName(*target));
    }
    *target = rhs;
}

void Interpreter::execIf(IfNode* node) {
    BitValue cond = evalExpr(node->condition.get());
    if (cond.isArray)
        fail(node->condition.get(), "if condition must be a single bit, got a " + typeName(cond));

    if (cond.bit) execBody(node->thenBody);
    else          execBody(node->elseBody);
}

void Interpreter::execWhile(WhileNode* node) {
    while (true) {
        BitValue cond = evalExpr(node->condition.get());
        if (cond.isArray)
            fail(node->condition.get(), "while condition must be a single bit, got a " + typeName(cond));
        if (!cond.bit) break;

        try { execBody(node->body); }
        catch (BreakSignal&)    { break; }
        catch (ContinueSignal&) { continue; }
    }
}

// The initializer gets its own scope that encloses the whole loop, so a
// variable declared there is visible in the condition, step and body, and
// disappears when the loop ends.
void Interpreter::execFor(ForNode* node) {
    Environment loopEnv(currentEnv);
    Environment* saved = currentEnv;
    currentEnv = &loopEnv;

    try {
        if (node->init) execStatement(node->init.get());

        while (true) {
            if (node->condition) {
                BitValue cond = evalExpr(node->condition.get());
                if (cond.isArray)
                    fail(node->condition.get(), "for condition must be a single bit, got a " + typeName(cond));
                if (!cond.bit) break;
            }

            bool stop = false;
            try { execBody(node->body); }
            catch (BreakSignal&)    { stop = true; }
            catch (ContinueSignal&) { /* fall through to the step */ }
            if (stop) break;

            if (node->step) execStatement(node->step.get());
        }
    }
    catch (...) {
        currentEnv = saved;
        throw;
    }
    currentEnv = saved;
}

// scalar prints bare 0/1; array prints [1, 0, 1, 0]
void Interpreter::execPrint(PrintNode* node) {
    BitValue val = evalExpr(node->value.get());
    if (val.isArray) {
        std::cout << "[";
        for (int i = 0; i < (int)val.bits.size(); i++) {
            if (i > 0) std::cout << ", ";
            std::cout << val.bits[i];
        }
        std::cout << "]\n";
    }
    else {
        std::cout << val.bit << "\n";
    }
}

// ─── Expression evaluator ────────────────────────────────────────────────────

BitValue Interpreter::evalExpr(ASTNode* node) {
    if (auto* n = dynamic_cast<BitLiteralNode*>(node))   return scalar(n->value);
    if (auto* n = dynamic_cast<IdentifierNode*>(node))   return evalIdentifier(n);
    if (auto* n = dynamic_cast<IndexNode*>(node))        return evalIndexExpr(n);
    if (auto* n = dynamic_cast<BinaryOpNode*>(node))     return evalBinaryOp(n);
    if (auto* n = dynamic_cast<UnaryOpNode*>(node))      return evalUnaryOp(n);
    if (auto* n = dynamic_cast<FuncCallNode*>(node))     return evalFuncCall(n);
    if (auto* n = dynamic_cast<InNode*>(node))           return evalIn(n);

    if (auto* n = dynamic_cast<NumberNode*>(node))
        fail(n, "the number " + std::to_string(n->value)
            + " is not a bit; numbers are only allowed as array sizes, indexes and shift amounts");

    if (auto* n = dynamic_cast<ArrayLiteralNode*>(node)) {
        if (n->elements.empty())
            fail(n, "an array literal needs at least one element");
        BitValue result;
        result.isArray = true;
        for (auto& elem : n->elements) {
            BitValue v = evalExpr(elem.get());
            if (v.isArray)
                fail(elem.get(), "nested arrays are not supported");
            result.bits.push_back(v.bit);
        }
        return result;
    }

    fail(node, "unknown expression");
}

// An index or shift amount. It may be a number literal (a[3], x << 2), a bit,
// or a bit[N] read as an unsigned binary number with element 0 as the MSB.
long long Interpreter::evalIndex(ASTNode* node) {
    if (auto* n = dynamic_cast<NumberNode*>(node)) return n->value;

    BitValue v = evalExpr(node);
    if (!v.isArray) return v.bit;
    if (v.bits.size() > 62)
        fail(node, "a " + typeName(v) + " is too wide to use as an index (max 62 bits)");
    long long n = 0;
    for (int b : v.bits) n = (n << 1) | b;
    return n;
}

BitValue Interpreter::evalIdentifier(IdentifierNode* node) {
    BitValue* v = currentEnv->find(node->name);
    if (!v) fail(node, "undeclared identifier '" + node->name + "'");
    return *v;
}

BitValue Interpreter::evalIndexExpr(IndexNode* node) {
    BitValue* v = currentEnv->find(node->name);
    if (!v) fail(node, "undeclared identifier '" + node->name + "'");
    if (!v->isArray)
        fail(node, "cannot index '" + node->name + "': it is a bit, not an array");
    long long i = evalIndex(node->index.get());
    if (i < 0 || i >= (long long)v->bits.size())
        fail(node->index.get(), "array index " + std::to_string(i)
            + " out of bounds for " + typeName(*v) + " '" + node->name + "'");
    return scalar(v->bits[i]);
}

BitValue Interpreter::evalFuncCall(FuncCallNode* node) {
    auto it = functions.find(node->name);
    if (it == functions.end())
        fail(node, "undeclared function '" + node->name + "'");

    FuncDeclNode* fn = it->second;

    if (node->args.size() != fn->params.size())
        fail(node, "function '" + node->name + "' expects "
            + std::to_string(fn->params.size()) + " argument(s), got "
            + std::to_string(node->args.size()));

    // Evaluate arguments in the CALLER's environment
    std::vector<BitValue> argVals;
    for (auto& arg : node->args)
        argVals.push_back(evalExpr(arg.get()));

    for (int i = 0; i < (int)fn->params.size(); i++) {
        const ParamNode& param = fn->params[i];
        const BitValue& val = argVals[i];
        bool ok = param.isArray == val.isArray &&
                  (!param.isArray || (int)val.bits.size() == param.arraySize);
        if (!ok) {
            std::string want = param.isArray ? "bit[" + std::to_string(param.arraySize) + "]" : "bit";
            fail(node->args[i].get(), "argument " + std::to_string(i + 1) + " of '" + node->name
                + "' must be a " + want + ", got a " + typeName(val));
        }
    }

    if (callDepth >= MAX_CALL_DEPTH)
        fail(node, "stack overflow: more than " + std::to_string(MAX_CALL_DEPTH)
            + " nested calls (unbounded recursion in '" + node->name + "'?)");

    // A fresh environment whose parent is the global scope: functions can read
    // top-level variables but not the caller's locals.
    Environment callEnv(&globalEnv);
    Environment* saved = currentEnv;
    currentEnv = &callEnv;
    callDepth++;

    for (int i = 0; i < (int)fn->params.size(); i++) {
        if (!currentEnv->declare(fn->params[i].name, argVals[i])) {
            currentEnv = saved; callDepth--;
            fail(fn, "parameter '" + fn->params[i].name + "' appears twice in '" + fn->name + "'");
        }
    }

    ReturnSignal ret;
    bool didReturn = false;
    try {
        for (auto& stmt : fn->body)
            execStatement(stmt.get());
    }
    catch (ReturnSignal& sig) { ret = sig; didReturn = true; }
    catch (BreakSignal&)      { currentEnv = saved; callDepth--; fail(node, "'break' outside of a loop in '" + fn->name + "'"); }
    catch (ContinueSignal&)   { currentEnv = saved; callDepth--; fail(node, "'continue' outside of a loop in '" + fn->name + "'"); }
    catch (...) {
        currentEnv = saved;
        callDepth--;
        throw;
    }
    currentEnv = saved;
    callDepth--;

    if (fn->returnsVoid) {
        if (didReturn && ret.hasValue)
            fail(ret.at, "function '" + fn->name + "' has no return type but returns a value");
        return BitValue{};
    }

    if (!didReturn || !ret.hasValue)
        fail(didReturn ? ret.at : static_cast<ASTNode*>(node),
            "function '" + fn->name + "' must return a value");

    std::string want = fn->returnsArray ? "bit[" + std::to_string(fn->returnSize) + "]" : "bit";
    if (typeName(ret.value) != want)
        fail(ret.at, "function '" + fn->name + "' must return a " + want
            + ", but returned a " + typeName(ret.value));
    return ret.value;
}

// in() — reads from stdin, loops until a valid bit literal is entered.
BitValue Interpreter::evalIn(InNode* node) {
    std::string line;
    while (true) {
        std::cout << "> " << std::flush;
        if (!std::getline(std::cin, line))
            fail(node, "unexpected end of input in in()");

        int start = 0, end = (int)line.size() - 1;
        while (start <= end && isspace((unsigned char)line[start])) start++;
        while (end >= start && isspace((unsigned char)line[end]))   end--;
        std::string trimmed = line.substr(start, end - start + 1);

        if (trimmed == "0" || trimmed == "false") return scalar(0);
        if (trimmed == "1" || trimmed == "true")  return scalar(1);

        std::cerr << "Input must be 0, 1, true, or false. Try again.\n";
    }
}

BitValue Interpreter::evalBinaryOp(BinaryOpNode* node) {
    if (node->op == "<<" || node->op == ">>") return evalShift(node);
    BitValue left = evalExpr(node->left.get());
    BitValue right = evalExpr(node->right.get());
    return applyBinary(node, node->op, left, right);
}

// &, |, ^, ==, !=, <, > on two bits or two equal-length arrays.
// Also used by the compound assignments &=, |=, ^=.
BitValue Interpreter::applyBinary(ASTNode* at, const std::string& op,
                                  const BitValue& left, const BitValue& right) {
    if (left.isArray != right.isArray)
        fail(at, "type mismatch: cannot use '" + op + "' on a "
            + typeName(left) + " and a " + typeName(right));

    if (!left.isArray) {
        int l = left.bit, r = right.bit;
        if (op == "&")  return scalar(l & r);
        if (op == "|")  return scalar(l | r);
        if (op == "^")  return scalar(l ^ r);
        if (op == "==") return scalar(l == r);
        if (op == "!=") return scalar(l != r);
        if (op == "<")  return scalar(l < r);
        if (op == ">")  return scalar(l > r);
        fail(at, "unsupported operator '" + op + "'");
    }

    if (left.bits.size() != right.bits.size())
        fail(at, "array length mismatch in '" + op + "': "
            + typeName(left) + " and " + typeName(right));

    size_t n = left.bits.size();
    if (op == "&" || op == "|" || op == "^") {
        BitValue result;
        result.isArray = true;
        result.bits.resize(n);
        for (size_t i = 0; i < n; i++) {
            int l = left.bits[i], r = right.bits[i];
            result.bits[i] = op == "&" ? (l & r) : op == "|" ? (l | r) : (l ^ r);
        }
        return result;
    }
    if (op == "==") return scalar(left.bits == right.bits);
    if (op == "!=") return scalar(left.bits != right.bits);
    // < and > compare as unsigned binary numbers, element 0 being the MSB,
    // which is exactly lexicographic order on the bit vectors.
    if (op == "<")  return scalar(left.bits < right.bits);
    if (op == ">")  return scalar(left.bits > right.bits);

    fail(at, "unsupported operator '" + op + "'");
}

// x << n / x >> n. Element 0 is the most significant bit, so << moves bits
// toward index 0 and >> toward index N-1; vacated positions fill with 0.
// For a scalar bit, shifting by 0 keeps it and shifting by 1 or more gives 0.
BitValue Interpreter::evalShift(BinaryOpNode* node) {
    BitValue val = evalExpr(node->left.get());
    long long amount = evalIndex(node->right.get());
    if (amount < 0) fail(node->right.get(), "shift amount cannot be negative");

    if (!val.isArray) return scalar(amount == 0 ? val.bit : 0);

    long long n = (long long)val.bits.size();
    BitValue result;
    result.isArray = true;
    result.bits.assign((size_t)n, 0);
    for (long long i = 0; i < n; i++) {
        long long from = node->op == "<<" ? i + amount : i - amount;
        if (from >= 0 && from < n) result.bits[(size_t)i] = val.bits[(size_t)from];
    }
    return result;
}

BitValue Interpreter::evalUnaryOp(UnaryOpNode* node) {
    BitValue val = evalExpr(node->operand.get());

    if (node->op != "~" && node->op != "!")
        fail(node, "unsupported unary operator '" + node->op + "'");

    if (!val.isArray) return scalar(val.bit ^ 1);

    BitValue result;
    result.isArray = true;
    for (int b : val.bits)
        result.bits.push_back(b ^ 1);
    return result;
}
