#ifndef SEMANTIC_H
#define SEMANTIC_H
#include "common.h"
#include <map>

struct Type {
    std::string name;
    std::shared_ptr<Type> element;
    std::vector<Type> params;
    std::string size;
};

struct Diagnostic {
    std::string severity, message, file;
    int line, column;
    size_t length;
};

struct Symbol {
    std::string name, kind;
    Type type;
    int scope;
    size_t token;
    std::vector<size_t> references;
    bool initialized, used, defined;
};

struct Scope {
    int parent;
    size_t start, end;
    std::vector<int> symbols;
};

struct Analysis {
    std::vector<Diagnostic> diagnostics;
    std::vector<Symbol> symbols;
    std::vector<Scope> scopes;
    std::map<size_t, int> bindings;
};

std::string type_text(const Type &type);
Analysis analyze(const Tree &root, const std::vector<Token> &tokens);
void print_diagnostics(const Analysis &analysis, std::ostream &out);
void print_symbols(const Analysis &analysis, const std::vector<Token> &tokens, std::ostream &out);
void print_hover(const Analysis &analysis, const std::vector<Token> &tokens, int line, int column, std::ostream &out);
void print_completions(const Analysis &analysis, const std::vector<Token> &tokens, const std::string &source, int line, int column, std::ostream &out);
void add_frontend_errors(Analysis &analysis, const std::vector<std::string> &errors, const std::vector<Token> &tokens, const std::string &file);
#endif
