# BitC

[![test](https://github.com/C0nfused-Engineer/BitC-Interpreter/actions/workflows/test.yml/badge.svg)](https://github.com/C0nfused-Engineer/BitC-Interpreter/actions/workflows/test.yml)

BitC is a small systems-flavoured language with C-like syntax where the **only** data types are a single `bit` and a fixed-width `bit[N]` array. There are no built-in integers, floats or strings. Anything wider than a bit is written out in terms of bits, and richer types are meant to be built on top of the core language in a standard library.

This repository holds the **reference tree-walk interpreter**, written in C++, and the language specification for the current standard, **BC26** ([`LanguageSpec.txt`](LanguageSpec.txt)).

```c
// A ripple-carry adder, built from single bits.
fn full_add(bit x, bit y, bit cin) -> bit[2] {
    return {(x & y) | (cin & (x ^ y)), x ^ y ^ cin};   // {carry, sum}
}

fn add4(bit[4] a, bit[4] b) -> bit[4] {
    bit[4] out = {0, 0, 0, 0};
    bit carry = 0;
    bit[2] i = {1, 1};                                 // start at the LSB
    for (bit[4] m = {0, 0, 0, 1}; m != {0, 0, 0, 0}; m = m << 1) {
        bit[2] r = full_add(a[i], b[i], carry);
        out[i] = r[1];
        carry = r[0];
        i ^= {~i[1], 1};                               // i = i - 1
    }
    return out;
}

print(add4({0, 1, 1, 1}, {0, 0, 1, 1}));   // 7 + 3 = [1, 0, 1, 0]
```

More programs are in [`examples/`](examples).

---

## Building

### Visual Studio (Windows)
Open `BitC Interpreter.sln` and build. The output binary is the interpreter.

### g++ / clang (Linux, macOS, MinGW)
The sources are plain C++17 with no dependencies:

```sh
make            # builds ./BitC
make test       # builds, then runs the test suite
```

or by hand:

```sh
g++ -std=c++17 -O2 -o BitC "BitC Interpreter.cpp" lexer.cpp parser.cpp interpreter.cpp
```

## Running

```sh
BitC program.bc
```

Errors follow the spec's format and the interpreter exits with status 1:

```
Error: array index 8 out of bounds for bit[8] 'a' at line 3 col 9
Error: type mismatch: cannot assign a bit[4] to 'a' of type bit[8] at line 4 col 1
Error: circular include of 'a.bc' at line 2 col 9 in lib/b.bc
```

---

## The language at a glance

| Feature | Syntax |
|---|---|
| Scalar bit | `bit x = 1;` / `bit x = true;` |
| Bit array | `bit[8] f = {1, 0, 1, 0, 1, 0, 1, 0};` (index 0 is the MSB) |
| Indexing | `f[0]`, `f[7] = 1;`, `f[i]` where `i` is a number, a `bit` or a `bit[N]` read as unsigned |
| Bitwise ops | `&` `\|` `^` `~` `!` (element-wise on arrays) |
| Shifts | `f << 1`, `f >> n` (toward / away from the MSB, zero-filled) |
| Compound assignment | `x &= y;` `x \|= y;` `x ^= y;` `f[i] ^= 1;` |
| Comparison | `==` `!=` `<` `>` (always produce a single `bit`; arrays compare as unsigned numbers) |
| Control flow | `if (c) { } else if (c) { } else { }`, `while (c) { }`, `for (init; c; step) { }`, `break;`, `continue;` |
| Functions | `fn name(bit a, bit[4] b) -> bit[4] { return ...; }` (no `->` means void) |
| Output | `print(expr);` |
| Input | `bit x = in();` reads `0`, `1`, `true` or `false` from stdin |
| Includes | `include "lib/gates.bc";` (relative to the including file) |
| Comments | `// line comment` |

`&&` and `||` were removed in BC26; use `&` and `|` on scalar bits. `NULL`, `ptr`, `alias` and `overload` are reserved keywords for future features.

The full rules are in [`LanguageSpec.txt`](LanguageSpec.txt).

---

## Current state

The **BC26 core is complete**: every feature in the spec runs, apart from the `MemoryModel` and `import` items that the spec itself schedules for later phases. The pipeline is lexer → include splicing → recursive-descent parser → AST → tree-walk interpreter.

### Working

- **Lexer** with line/column tracking, the full BC26 keyword and operator set, multi-digit sizes (`bit[16]`), `//` comments, and a clear error for `&&` / `||`.
- **Includes:** `include "file.bc";` splices in another file, with paths relative to the including file. Circular and missing includes are reported with the file and position.
- **Parser** with the BC26 precedence table. Errors report line and column, and include the file name when the error is inside an included file. Reserved keywords (`NULL`, `ptr`, `alias`, `overload`) get their own error wherever they appear.
- **Types:** `bit` and `bit[N]`. Declarations, assignments, arguments and return values are all checked for scalar/array and width mismatches (§3.3). Redeclaring a name in the same scope is an error.
- **Indexing:** `a[i]` reads and `a[i] = v;` writes, with bounds checks. An index can be a number literal, a bit, or a `bit[N]` read as an unsigned number, so loops can index with a bit-array counter.
- **Operators:** every operator on scalars and arrays, including shifts on `bit[N]` and unsigned `<` / `>` on arrays. Compound `&=`, `|=`, `^=` work on bits, arrays and single elements.
- **Control flow:** `if` / `else if` / `else`, `while`, `for` (any of its three parts can be empty), `break`, `continue`.
- **Scoping:** a parent-chained `Environment`. Every block, and every `for` initializer, gets its own scope.
- **Functions:** `fn` declarations, scalar and array parameters and returns, argument type and width checking, recursion with a stack-overflow limit, and pass-by-value. Functions can be called before they are defined.
- **Return checking:** missing returns, returning the wrong type, and returning a value from a void function are all errors.
- **Runtime errors** use the spec's `Error: <description> at line L col C` format (§9.3).
- **I/O:** `print(expr)` for scalars and arrays (`[1, 0, ...]`), and `in()` with a re-prompt loop on invalid input.

### Tests

`make test` runs:
- [`tests/regression.bc`](tests/regression.bc), which covers every feature and is compared line for line against [`tests/regression.expected`](tests/regression.expected);
- 20 programs in [`tests/errors/`](tests/errors) that must each fail with a specific message;
- every non-interactive program in [`examples/`](examples).

### Not yet implemented

- A static checking pass. The §9.1 errors (type mismatches, undeclared names and so on) are found when the offending statement runs, not before the program starts. This is Phase B.
- The `MemoryModel` abstraction (§4.1). Values are stored as `int` and `std::vector<int>`.
- `import stdlib.*` (Phase D).

---

## Roadmap

### Phase A: Finish the BC26 core — *done*
Bring the interpreter up to the full spec.

- [x] Array indexing `a[i]` (read and write) with bounds checks
- [x] `else if` chains
- [x] Compound assignment `&=`, `|=`, `^=`
- [x] Shifts on `bit[N]`
- [x] Type and width checking on assignment; errors on redeclaration in the same scope
- [x] `for` loops
- [x] `include` with relative paths and circular-include detection
- [x] Runtime errors with line and column in the §9.3 format
- [x] Fix `test.bc` and check in the full regression test program with verified expected output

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
BitC Interpreter.cpp   entry point: loads the .bc file, runs lex → parse → interpret
token.h                TokenType enum and Token struct
lexer.h / lexer.cpp    source text → tokens; tokenizeFile() resolves includes
ast.h                  AST node definitions
parser.h / parser.cpp  recursive-descent parser → AST
interpreter.h / .cpp   Environment (scope chain) and tree-walk evaluator
LanguageSpec.txt       BC26 language specification
Makefile               build and test on Linux / macOS / MinGW
BitC Interpreter.sln   Visual Studio solution
test.bc                the smallest sample program
examples/              arith.bc (8-bit add/subtract), gray_code.bc, parity.bc (reads input)
tests/                 regression.bc + expected output, error cases, run_tests.sh
```

### Adding a language feature
1. Add the token to `TokenType` in `token.h`.
2. Teach the lexer about it (the keyword map or the symbol switch in `lexer.cpp`).
3. Add an AST node in `ast.h` if one is needed.
4. Add a parser method and hook it into `parseStatement` or the expression chain.
5. Add the dispatch case and implementation in `interpreter.cpp`.
6. Add lines to `tests/regression.bc` (and `regression.expected`), plus an error case in `tests/errors/` if the feature can fail.
7. Update `LanguageSpec.txt`. The spec is the source of truth, and any deviation is recorded as errata.
