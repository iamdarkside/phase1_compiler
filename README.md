
This program reads B-Minor code, creates tokens and an AST, and displays the code in color. The project is written in C++.

 Run

```sh
make
./bminor --tokens tests/valid.bminor
./bminor --ast tests/valid.bminor
./bminor --ansi tests/valid.bminor
./bminor --html tests/valid.bminor result.html
make test
```

 Files

- `src/lexer.cpp`: Creates tokens
- `src/parser.cpp`: Parses tokens and creates the AST
- `src/highlight.cpp`: Highlights code using the AST
- `GRAMMAR.md`: Token rules and grammar
- `tests`: Tests and sample inputs

 Phase 2

```sh
./bminor --check tests/valid.bminor
./bminor --symbols tests/valid.bminor
./bminor --typed-ast tests/valid.bminor
./bminor --hover tests/valid.bminor 4 20
./bminor --complete tests/valid.bminor 5 24
```

`--check` prints errors and warnings as JSON. `--symbols` shows declarations and their references. `--typed-ast` shows expression types. `--hover` shows the symbol at a line and column. `--complete` suggests visible names at the cursor position, using the text before the cursor as the prefix. Line and column numbers start at 1 and columns count bytes.

The checker uses nested scopes and requires a declaration before use. A function can be used before its body if its signature was declared first. Matching declarations and a definition share one symbol. Conditions, assignments, calls, returns and array accesses are checked without implicit conversions.

Initialization warnings track assignments through branches and loops conservatively. Completion also uses declarations recovered from unfinished blocks. Array sizes are compared when they are integer literals; other size expressions are checked for integer type but are not evaluated. The checker does not prove that every path in a function returns a value.

Run both phases' tests with `make test`.

