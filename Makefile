CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pedantic -O2
SOURCES = src/main.cpp src/lexer.cpp src/parser.cpp src/highlight.cpp src/semantic.cpp src/semantic_io.cpp

bminor: $(SOURCES) src/common.h src/semantic.h
	$(CXX) $(CXXFLAGS) $(SOURCES) -o bminor

test: bminor
	bash tests/run.sh
	python3 tests/phase2.py

clean:
	rm -f bminor

.PHONY: test clean
