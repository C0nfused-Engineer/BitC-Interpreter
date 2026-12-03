# BitC interpreter
#   make        build ./BitC
#   make test   build and run the test suite
#   make clean

CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra

SRC = BitC\ Interpreter.cpp lexer.cpp parser.cpp interpreter.cpp
HDR = token.h ast.h lexer.h parser.h interpreter.h

BitC: $(SRC) $(HDR)
	$(CXX) $(CXXFLAGS) -o $@ "BitC Interpreter.cpp" lexer.cpp parser.cpp interpreter.cpp

test: BitC
	./tests/run_tests.sh ./BitC

clean:
	rm -f BitC BitC.exe

.PHONY: test clean
