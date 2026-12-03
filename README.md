# BitC

BitC is a small systems-flavoured language with C-like syntax where the **only** data types are a single `bit` and a fixed-width `bit[N]` array. There are no built-in integers, floats or strings. Anything wider than a bit is written out in terms of bits, and richer types are meant to be built on top of the core language in a standard library.

This repository holds the **reference tree-walk interpreter**, written in C++, and the language specification for the current standard, **BC26** ([`LanguageSpec.txt`](LanguageSpec.txt)).

```c
// mask.bc
fn mask(bit[4] value, bit[4] m) -> bit[4] {
    return value & m;
}

bit[4] nibble = {1, 0, 1, 1};
bit[4] result = mask(nibble, {1, 1, 0, 0});
print(result);          // [1, 0, 0, 0]

bit a = true;
bit b = 0;
print(a ^ b);           // 1
```

---

## Building

### Visual Studio (Windows)
Open `BitC Interpreter.sln` and build. The output binary is the interpreter.

### g++ / clang (Linux, macOS, MinGW)
The sources are plain C++17 with no dependencies:

```sh
g++ -std=c++17 -O2 -o BitC "BitC Interpreter.cpp" lexer.cpp parser.cpp interpreter.cpp
```

## Running

```sh
BitC program.bc
```

Errors are printed as `Error: <description>` and the interpreter exits with status 1.

---

## The language at a glance

| Feature | Syntax |
|---|---|
| Scalar bit | `bit x = 1;` / `bit x = true;` |
| Bit array | `bit[8] f = {1, 0, 1, 0, 1, 0, 1, 0};` (index 0 is the MSB) |
| Bitwise ops | `&` `\|` `^` `~` `!` `<<` `>>` (`&`, `\|`, `^` are element-wise on arrays) |
| Comparison | `==` `!=` `<` `>` (always produce a single `bit`) |
| Control flow | `if (c) { } else { }`, `while (c) { }`, `break;`, `continue;` |
| Functions | `fn name(bit a, bit[4] b) -> bit[4] { return ...; }` (no `->` means void) |
| Output | `print(expr);` |
| Input | `bit x = in();` reads `0`, `1`, `true` or `false` from stdin |
| Comments | `// line comment` |

`&&` and `||` were removed in BC26; use `&` and `|` on scalar bits. `NULL`, `ptr`, `alias` and `overload` are reserved keywords for future features.

The full rules are in [`LanguageSpec.txt`](LanguageSpec.txt).

---

## Current state

The full pipeline (lexer → recursive-descent parser → AST → tree-walk interpreter) is in place and runs real programs.

### Working

- **Lexer** with line/column tracking, the full BC26 keyword and operator set, `//` comments, and a clear error for `&&` / `||`.
- **Parser** with the BC26 precedence table and errors that report line and column, including dedicated errors for reserved keywords and for `for`.
- **Declarations** of `bit` and `bit[N]`, with array-literal size checked against the declared `N`.
- **Operators:** all bitwise operators on scalars; `&`, `|`, `^`, `~`/`!`, `==`, `!=` on arrays, with length-mismatch and scalar/array-mixing errors.
- **Control flow:** `if`/`else`, `while`, `break`, `continue`.
- **Lexical scoping:** a parent-chained `Environment` with separate declare (`set`) and assign (`assign`) paths. `if` and `while` bodies get their own child scope.
- **Functions:** `fn` declarations, scalar and array parameters and returns, argument type and width checking, recursion, and pass-by-value semantics. Execution makes two passes, so functions can be called before they are defined.
- **Missing-return detection** for non-void functions.
- **I/O:** `print(expr)` for scalars and arrays (`[1, 0, ...]`), and `in()` with a re-prompt loop on invalid input.

### Partially implemented

| Area | Status |
|---|---|
| Shifts | `<<` / `>>` work on scalar bits only. On arrays they raise "not supported for arrays". |
| `<` / `>` | Scalars only. |
| Assignment type checking | Declarations check array width, but plain assignment (`a = b;`) does not yet reject width or scalar/array mismatches, which the spec requires (§3.3). |
| Error reporting | Parse errors carry `line`/`col`; runtime errors do not yet use the spec's format (§9.3). |
| Redeclaration | Redeclaring a name in the same scope silently overwrites it instead of raising an error. |

### Not yet implemented (in the spec, not in the interpreter)

- Array indexing: `a[i]`, both reading and writing.
- `else if` chains. Today `else` must be followed by `{`.
- Compound assignment: `&=`, `|=`, `^=`. The tokens exist but the parser rejects them.
- `for` loops (reserved; produces a parse error).
- `include "file.bc";` (string paths aren't lexed yet).
- A pre-execution checking pass. Everything in spec §9.1 is currently caught at run time, if it is caught at all.
- The `MemoryModel` abstraction (§4.1). Values are stored as `int` and `std::vector<int>`.

### Housekeeping

- `test.bc` uses an older `print x;` syntax and doesn't run against the current parser.
- `LanguageSpec.txt` contains a few mis-encoded characters (`�`) where em dashes were saved in a non-UTF-8 code page.

---

## Roadmap

### Phase A: Finish the BC26 core
Bring the interpreter up to the full spec.

- [ ] Array indexing `a[i]` (read and write) with bounds checks
- [ ] `else if` chains
- [ ] Compound assignment `&=`, `|=`, `^=`
- [ ] Shifts on `bit[N]`
- [ ] Type and width checking on assignment; errors on redeclaration in the same scope
- [ ] `for` loops
- [ ] `include` with relative paths and circular-include detection
- [ ] Runtime errors with line and column in the §9.3 format
- [ ] Fix `test.bc` and check in the full regression test program with verified expected output

### Phase B: Static checking
- [ ] A type-checking pass between parsing and execution, so the §9.1 errors (type mismatches, undeclared identifiers, reserved-word misuse, static out-of-bounds indexes) are reported before anything runs
- [ ] Consistent error handling and messages across all stages

### Phase C: Memory model and pointers
- [ ] `MemoryModel` interface with a `ByteAddressedMemory` implementation (byte address + bit offset)
- [ ] `ptr` primitive: typed pointers such as `ptr<bit>` and `ptr<bit[8]>` that carry width information

### Phase D: Standard library
- [ ] `import stdlib.*` resolution
- [ ] Parameterized library types written in BitC itself: `bint<N>`, `ubint<N>`, `bfloat<E,M>`, `bptr`, `bmem`
- [ ] Tooling to support library development

### Phase E: Backends
- [ ] **C++ transpiler** sharing the existing lexer, parser and AST: the first compiled backend
- [ ] **Bytecode VM** as a possible stage between the interpreter and native code
- [ ] **Bit-addressed VM** (`BitAddressedMemory`), where every bit has its own address, to remove the remaining byte-architecture concessions

### Long term
- [ ] Use BitC for OS and systems development

---

## Repository layout

```
BitC Interpreter.cpp   entry point: reads the .bc file, runs lex → parse → interpret
token.h                TokenType enum and Token struct
lexer.h / lexer.cpp    source text → tokens
ast.h                  AST node definitions
parser.h / parser.cpp  recursive-descent parser → AST
interpreter.h / .cpp   Environment (scope chain) and tree-walk evaluator
LanguageSpec.txt       BC26 language specification
test.bc                sample program
```

### Adding a language feature
1. Add the token to `TokenType` in `token.h`.
2. Teach the lexer about it (the keyword map or the symbol switch in `lexer.cpp`).
3. Add an AST node in `ast.h` if one is needed.
4. Add a parser method and hook it into `parseStatement` or the expression chain.
5. Add the dispatch case and implementation in `interpreter.cpp`.
6. Update `LanguageSpec.txt`. The spec is the source of truth, and any deviation is recorded as errata.
