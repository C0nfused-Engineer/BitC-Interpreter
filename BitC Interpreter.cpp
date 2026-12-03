// BitC Interpreter.cpp : entry point. Reads a .bc file (splicing in any
// includes), then runs it through lex -> parse -> interpret.

#include <iostream>
#include "lexer.h"
#include "parser.h"
#include "interpreter.h"

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: BitC <file.bc>" << std::endl;
        return 1;
    }

    try {
        auto tokens = tokenizeFile(argv[1]);

        Parser parser(tokens);
        auto tree = parser.parse();

        Interpreter interpreter;
        interpreter.runProgram(tree);
    }
    catch (std::exception& e) {
        std::cout.flush();
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
