#include "common.h"
#include "semantic.h"
#include <fstream>
#include <sstream>
using namespace std;

void show_typed_tree(const Tree &node, int depth=0) {
    if (!node) return;
    cout << string(depth*2,' ') << node->kind;
    if (!node->value.empty()) cout << " " << node->value;
    if (!node->type.empty()) cout << " : " << node->type;
    cout << " (" << node->line << ":" << node->col << ")\n";
    for (const Tree &child:node->children) show_typed_tree(child,depth+1);
}

int main(int argc, char **argv) {
    if (argc<3 || argc>5) {
        cerr << "Usage: " << argv[0] << " --tokens|--ast|--ansi|--html|--check|--symbols|--typed-ast input [output.html]\n"
             << "       " << argv[0] << " --hover|--complete input line column\n"; return 2;
    }
    string mode=argv[1], file=argv[2];
    bool position=mode=="--hover" || mode=="--complete";
    bool semantic=position || mode=="--check" || mode=="--symbols" || mode=="--typed-ast";
    if (!semantic && mode!="--tokens" && mode!="--ast" && mode!="--ansi" && mode!="--html") { cerr << "Unknown mode\n"; return 2; }
    if ((position && argc!=5) || (!position && argc!=3 && !(mode=="--html" && argc==4))) { cerr << "Invalid arguments\n"; return 2; }
    int line=0, column=0;
    if (position) {
        try {
            size_t end1=0, end2=0;
            line=stoi(argv[3],&end1); column=stoi(argv[4],&end2);
            if (argv[3][end1] || argv[4][end2] || line<1 || column<1) throw invalid_argument("position");
        } catch (const exception &) { cerr << "Line and column must be positive numbers\n"; return 2; }
    }
    ifstream in(file,ios::binary);
    if (!in) { cerr << "Cannot open " << file << "\n"; return 2; }
    stringstream buffer; buffer << in.rdbuf(); string src=buffer.str();
    auto result=lex(src,file);
    Tree root;
    if (mode!="--tokens") root=parse(result.tokens,file,result.errors,result.bad);
    if (semantic) {
        Analysis analysis=analyze(root,result.tokens);
        add_frontend_errors(analysis,result.errors,result.tokens,file);
        if (mode=="--check") print_diagnostics(analysis,cout);
        else if (mode=="--symbols") print_symbols(analysis,result.tokens,cout);
        else if (mode=="--hover") print_hover(analysis,result.tokens,line,column,cout);
        else if (mode=="--complete") print_completions(analysis,result.tokens,src,line,column,cout);
        else show_typed_tree(root);
        if (mode=="--hover" || mode=="--complete" || mode=="--symbols") return 0;
        for (const Diagnostic &item:analysis.diagnostics) if (item.severity=="error") return 1;
        return 0;
    }
    if (mode=="--tokens") {
        for (auto &t:result.tokens) if (t.kind!="eof") cout << t.file << ":" << t.line << ":" << t.col << " " << t.kind << " " << t.text << "\n";
    } else if (mode=="--ast") show_tree(root);
    else if (mode=="--html" && argc==4) {
        ofstream out(argv[3],ios::binary); if (!out) { cerr << "Cannot open output\n"; return 2; }
        highlight(src,result.tokens,root,result.bad,true,out);
    } else highlight(src,result.tokens,root,result.bad,mode=="--html",cout);
    for (auto &e:result.errors) cerr << e << '\n';
    return result.errors.empty()?0:1;
}
