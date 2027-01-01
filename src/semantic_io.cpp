#include "semantic.h"
#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>
using namespace std;

static string json(const string &value) {
    string result="\"";
    const char *hex="0123456789abcdef";
    for (unsigned char ch:value) {
        if (ch=='"' || ch=='\\') { result+='\\'; result+=ch; }
        else if (ch=='\n') result+="\\n";
        else if (ch=='\r') result+="\\r";
        else if (ch=='\t') result+="\\t";
        else if (ch<32) { result+="\\u00"; result+=hex[ch>>4]; result+=hex[ch&15]; }
        else result+=ch;
    }
    return result+'"';
}

static void symbol_json(const Symbol &symbol, const vector<Token> &tokens, ostream &out) {
    const Token &token=tokens[symbol.token];
    out << "{\"name\":" << json(symbol.name) << ",\"kind\":" << json(symbol.kind)
        << ",\"type\":" << json(type_text(symbol.type)) << ",\"scope\":" << symbol.scope
        << ",\"file\":" << json(token.file) << ",\"line\":" << token.line << ",\"column\":" << token.col
        << ",\"initialized\":" << (symbol.initialized ? "true" : "false")
        << ",\"used\":" << (symbol.used ? "true" : "false") << ",\"references\":[";
    for (size_t i=0;i<symbol.references.size();i++) {
        const Token &ref=tokens[symbol.references[i]];
        if (i) out << ',';
        out << "{\"file\":" << json(ref.file) << ",\"line\":" << ref.line << ",\"column\":" << ref.col << '}';
    }
    out << "]}";
}

void print_diagnostics(const Analysis &analysis, ostream &out) {
    out << '[';
    for (size_t i=0;i<analysis.diagnostics.size();i++) {
        const Diagnostic &item=analysis.diagnostics[i];
        if (i) out << ',';
        out << "{\"severity\":" << json(item.severity) << ",\"message\":" << json(item.message)
            << ",\"file\":" << json(item.file) << ",\"line\":" << item.line << ",\"column\":" << item.column
            << ",\"length\":" << item.length << '}';
    }
    out << "]\n";
}

void print_symbols(const Analysis &analysis, const vector<Token> &tokens, ostream &out) {
    out << '[';
    for (size_t i=0;i<analysis.symbols.size();i++) {
        if (i) out << ',';
        symbol_json(analysis.symbols[i],tokens,out);
    }
    out << "]\n";
}

void print_hover(const Analysis &analysis, const vector<Token> &tokens, int line, int column, ostream &out) {
    for (size_t i=0;i<tokens.size();i++) {
        const Token &token=tokens[i];
        if (token.line==line && column>=token.col && column<token.col+int(token.end-token.start)) {
            auto found=analysis.bindings.find(i);
            if (found!=analysis.bindings.end()) { symbol_json(analysis.symbols[found->second],tokens,out); out << '\n'; return; }
        }
    }
    out << "null\n";
}

void add_frontend_errors(Analysis &analysis, const vector<string> &errors, const vector<Token> &tokens, const string &file) {
    string prefix=file+":";
    for (const string &error:errors) {
        if (error.compare(0,prefix.size(),prefix)!=0) continue;
        size_t first=error.find(':',prefix.size());
        size_t second=first==string::npos ? first : error.find(':',first+1);
        if (first==string::npos || second==string::npos) continue;
        int line=stoi(error.substr(prefix.size(),first-prefix.size()));
        int column=stoi(error.substr(first+1,second-first-1));
        size_t length=1;
        for (const Token &token:tokens) if (token.line==line && token.col==column) { length=max(size_t(1),token.end-token.start); break; }
        string message=error.substr(second+1);
        if (!message.empty() && message[0]==' ') message.erase(0,1);
        analysis.diagnostics.push_back({"error",message,file,line,column,length});
    }
}

static size_t offset_at(const string &source, int line, int column) {
    if (line<1 || column<1) return string::npos;
    size_t pos=0;
    int row=1, col=1;
    while (pos<source.size() && (row<line || (row==line && col<column))) {
        if (source[pos]=='\r') { row++; col=1; if (pos+1<source.size() && source[pos+1]=='\n') pos++; }
        else if (source[pos]=='\n') { row++; col=1; }
        else col++;
        pos++;
    }
    return row==line && col==column ? pos : string::npos;
}

void print_completions(const Analysis &analysis, const vector<Token> &tokens, const string &source, int line, int column, ostream &out) {
    size_t offset=offset_at(source,line,column);
    if (offset==string::npos) { out << "[]\n"; return; }
    size_t begin=offset;
    while (begin>0 && (isalnum((unsigned char)source[begin-1]) || source[begin-1]=='_')) begin--;
    string prefix=source.substr(begin,offset-begin);
    int scope=0;
    for (size_t i=1;i<analysis.scopes.size();i++) {
        const Scope &item=analysis.scopes[i];
        if (item.start<=offset && offset<item.end && item.start>=analysis.scopes[scope].start && item.end<=analysis.scopes[scope].end) scope=i;
    }
    vector<size_t> before;
    for (size_t i=0;i<tokens.size();i++) if (tokens[i].end<=begin && tokens[i].kind!="comment" && tokens[i].kind!="invalid" && tokens[i].kind!="eof") before.push_back(i);
    bool type_context=!before.empty() && (tokens[before.back()].text==":" || tokens[before.back()].text=="function");
    if (!before.empty() && tokens[before.back()].text=="]") {
        int depth=0;
        for (size_t i=before.size();i>0;i--) {
            string text=tokens[before[i-1]].text;
            if (text=="]") depth++;
            else if (text=="[" && --depth==0) { if (i>=2 && tokens[before[i-2]].text=="array") type_context=true; break; }
        }
    }
    if (type_context) {
        vector<string> types={"array","boolean","char","function","integer","string","void"};
        out << '['; bool first=true;
        for (const string &type:types) if (type.compare(0,prefix.size(),prefix)==0) {
            if (!first) out << ',';
            first=false; out << "{\"name\":" << json(type) << ",\"kind\":\"type\"}";
        }
        out << "]\n"; return;
    }
    string expected;
    int depth=0, argument=0;
    for (size_t i=before.size();i>0;i--) {
        string text=tokens[before[i-1]].text;
        if (text==")") depth++;
        else if (text=="(") {
            if (depth>0) { depth--; continue; }
            if (i>=2 && tokens[before[i-2]].kind=="identifier") {
                string name=tokens[before[i-2]].text;
                for (int current=scope;current>=0 && expected.empty();current=analysis.scopes[current].parent) {
                    for (int id:analysis.scopes[current].symbols) {
                        const Symbol &symbol=analysis.symbols[id];
                        if (symbol.name==name && tokens[symbol.token].start<offset) {
                            if (symbol.type.name=="function" && size_t(argument)<symbol.type.params.size()) expected=type_text(symbol.type.params[argument]);
                            current=-1; break;
                        }
                    }
                    if (current<0) break;
                }
            }
            break;
        } else if (text=="," && depth==0) argument++;
        else if ((text==";" || text=="{" || text=="}") && depth==0) break;
    }
    struct Candidate { int id, distance; bool match; };
    vector<Candidate> candidates;
    set<string> seen;
    int distance=0;
    for (int current=scope;current>=0;current=analysis.scopes[current].parent,distance++) {
        for (int id:analysis.scopes[current].symbols) {
            const Symbol &symbol=analysis.symbols[id];
            if (tokens[symbol.token].start>=begin || !seen.insert(symbol.name).second) continue;
            if (symbol.name.compare(0,prefix.size(),prefix)==0) candidates.push_back({id,distance,!expected.empty() && type_text(symbol.type)==expected});
        }
    }
    sort(candidates.begin(),candidates.end(),[&](const Candidate &left, const Candidate &right) {
        if (left.match!=right.match) return left.match>right.match;
        if (left.distance!=right.distance) return left.distance<right.distance;
        return analysis.symbols[left.id].name<analysis.symbols[right.id].name;
    });
    out << '[';
    for (size_t i=0;i<candidates.size();i++) {
        if (i) out << ',';
        symbol_json(analysis.symbols[candidates[i].id],tokens,out);
    }
    out << "]\n";
}
