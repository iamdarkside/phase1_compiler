#include "semantic.h"
#include <algorithm>
#include <set>
using namespace std;

string type_text(const Type &type) {
    if (type.name=="array") return "array[" + type.size + "] " + type_text(*type.element);
    if (type.name=="function") {
        string text="function " + type_text(*type.element) + " (";
        for (size_t i=0;i<type.params.size();i++) {
            if (i) text+=", ";
            text+=type_text(type.params[i]);
        }
        return text+")";
    }
    return type.name;
}

static bool same(const Type &left, const Type &right) {
    if (left.name=="unknown" || right.name=="unknown") return true;
    if (left.name!=right.name) return false;
    if (left.name=="array") return (left.size.empty() || right.size.empty() || left.size==right.size) && same(*left.element,*right.element);
    if (left.name=="function") {
        if (!same(*left.element,*right.element) || left.params.size()!=right.params.size()) return false;
        for (size_t i=0;i<left.params.size();i++) if (!same(left.params[i],right.params[i])) return false;
    }
    return true;
}

class Analyzer {
    const vector<Token> &tokens;
    Analysis result;
    Type return_type{"void",nullptr,{},""};
    Type unknown{"unknown",nullptr,{},""};

    Type simple(const string &name) { return {name,nullptr,{},""}; }
    void report(const string &severity, const string &message, size_t index) {
        const Token &token=tokens[index];
        result.diagnostics.push_back({severity,message,token.file,token.line,token.col,max(size_t(1),token.end-token.start)});
    }
    Type read_type(const Tree &node) {
        if (node->kind=="Type") return simple(node->value);
        if (node->kind=="ArrayType") {
            Type type=simple("array");
            type.element=make_shared<Type>(read_type(node->children.back()));
            if (node->children.size()>1) {
                Tree size=node->children[0];
                if (size->kind=="Literal" && tokens[size->token].kind=="integer") type.size=size->value;
            }
            return type;
        }
        if (node->kind=="FunctionType") {
            Type type=simple("function");
            type.element=make_shared<Type>(read_type(node->children[0]));
            for (size_t i=1;i<node->children.size();i++) type.params.push_back(read_type(node->children[i]->children[1]));
            return type;
        }
        return unknown;
    }
    size_t block_end(size_t start) {
        int depth=0;
        for (size_t i=start;i<tokens.size();i++) {
            if (tokens[i].text=="{") depth++;
            if (tokens[i].text=="}" && --depth==0) return tokens[i].end;
        }
        return tokens.back().end+1;
    }
    int new_scope(int parent, const Tree &block) {
        int id=result.scopes.size();
        result.scopes.push_back({parent,tokens[block->token].start,block_end(block->token),{}});
        return id;
    }
    int lookup(const string &name, int scope, size_t position) {
        for (int current=scope;current>=0;current=result.scopes[current].parent) {
            for (int id:result.scopes[current].symbols) {
                const Symbol &symbol=result.symbols[id];
                if (symbol.name==name && tokens[symbol.token].start<=position) return id;
            }
        }
        return -1;
    }
    int declare(const Tree &id, const Type &type, const string &kind, int scope, bool defined, bool initialized) {
        for (int previous:result.scopes[scope].symbols) {
            Symbol &symbol=result.symbols[previous];
            if (symbol.name!=id->value) continue;
            if (kind=="function" && symbol.kind==kind && same(type,symbol.type)) {
                if (defined && symbol.defined) report("error","duplicate definition of '"+id->value+"'",id->token);
                if (defined) symbol.defined=true;
                result.bindings[id->token]=previous;
                return previous;
            }
            report("error","duplicate or incompatible declaration of '"+id->value+"'",id->token);
            return -1;
        }
        if (scope!=0 && lookup(id->value,result.scopes[scope].parent,tokens[id->token].start)>=0)
            report("warning","declaration of '"+id->value+"' shadows an outer declaration",id->token);
        int index=result.symbols.size();
        result.symbols.push_back({id->value,kind,type,scope,id->token,{},initialized,false,defined});
        result.scopes[scope].symbols.push_back(index);
        result.bindings[id->token]=index;
        return index;
    }
    int resolve(const Tree &node, int scope, bool read) {
        int id=lookup(node->value,scope,tokens[node->token].start);
        if (id<0) { report("error","undefined symbol '"+node->value+"'",node->token); return -1; }
        Symbol &symbol=result.symbols[id];
        result.bindings[node->token]=id;
        symbol.references.push_back(node->token);
        if (read) {
            symbol.used=true;
            if (!symbol.initialized && symbol.kind!="function") report("warning","'"+node->value+"' may be used before initialization",node->token);
        }
        return id;
    }
    void expect(const Type &got, const Type &wanted, const string &message, size_t token) {
        if (!same(got,wanted)) report("error",message+" (expected "+type_text(wanted)+", got "+type_text(got)+")",token);
    }
    Type expression(const Tree &node, int scope, bool read=true) {
        Type type=unknown;
        if (node->kind=="Literal") type=simple(tokens[node->token].kind);
        else if (node->kind=="Identifier") {
            int id=resolve(node,scope,read);
            if (id>=0) type=result.symbols[id].type;
        } else if (node->kind=="ArrayLiteral") {
            type=simple("array");
            Type element=unknown;
            for (const Tree &child:node->children) {
                Type next=expression(child,scope);
                if (element.name=="unknown") element=next;
                else expect(next,element,"array element type mismatch",child->token);
            }
            type.element=make_shared<Type>(element);
            type.size=to_string(node->children.size());
        } else if (node->kind=="IndexExpr") {
            Type array=expression(node->children[0],scope,read);
            Type index=expression(node->children[1],scope);
            expect(index,simple("integer"),"array index must be integer",node->children[1]->token);
            if (array.name=="array") type=*array.element;
            else if (array.name!="unknown") report("error","indexing requires an array",node->token);
        } else if (node->kind=="CallExpr") {
            Type fn=expression(node->children[0],scope);
            vector<Type> args;
            for (size_t i=1;i<node->children.size();i++) args.push_back(expression(node->children[i],scope));
            if (fn.name=="function") {
                type=*fn.element;
                if (args.size()!=fn.params.size()) report("error","wrong number of arguments",node->token);
                for (size_t i=0;i<min(args.size(),fn.params.size());i++) expect(args[i],fn.params[i],"argument type mismatch",node->children[i+1]->token);
            } else if (fn.name!="unknown") report("error","called expression is not a function",node->token);
        } else if (node->kind=="UnaryExpr" || node->kind=="PostfixExpr") {
            Type operand=expression(node->children[0],scope);
            Type wanted=simple(node->value=="!" ? "boolean" : "integer");
            expect(operand,wanted,"invalid operand for '"+node->value+"'",node->token);
            if (node->kind=="PostfixExpr" && node->children[0]->kind!="Identifier" && node->children[0]->kind!="IndexExpr") report("error","increment requires a variable",node->token);
            type=operand.name=="unknown" ? unknown : wanted;
        } else if (node->kind=="AssignExpr") {
            Tree left=node->children[0];
            Type target=expression(left,scope,false);
            Type value=expression(node->children[1],scope);
            if (left->kind!="Identifier" && left->kind!="IndexExpr") report("error","assignment requires a variable",left->token);
            if (target.name=="function" || target.name=="array") report("error","cannot assign to this type",left->token);
            expect(value,target,"assignment type mismatch",node->token);
            if (left->kind=="Identifier" && result.bindings.count(left->token)) result.symbols[result.bindings[left->token]].initialized=true;
            type=target;
        } else if (node->kind=="BinaryExpr") {
            Type left=expression(node->children[0],scope), right=expression(node->children[1],scope);
            string op=node->value;
            if (op=="==" || op=="!=") {
                if (left.name!="unknown" && right.name!="unknown" && (!same(left,right) || left.name=="array" || left.name=="function" || left.name=="void")) report("error","invalid operands for '"+op+"'",node->token);
                type=simple("boolean");
            } else {
                bool logical=op=="&&" || op=="||";
                bool comparison=op=="<" || op=="<=" || op==">" || op==">=";
                Type wanted=simple(logical ? "boolean" : "integer");
                expect(left,wanted,"invalid operand for '"+op+"'",node->children[0]->token);
                expect(right,wanted,"invalid operand for '"+op+"'",node->children[1]->token);
                type=simple(logical || comparison ? "boolean" : "integer");
            }
        }
        node->type=type_text(type);
        return type;
    }
    vector<bool> states() {
        vector<bool> values;
        for (const Symbol &symbol:result.symbols) values.push_back(symbol.initialized);
        return values;
    }
    void restore(const vector<bool> &values) {
        for (size_t i=0;i<values.size();i++) result.symbols[i].initialized=values[i];
    }
    void check_type(const Tree &node, int scope) {
        if (node->kind=="ArrayType") {
            if (node->children.size()>1) expect(expression(node->children[0],scope),simple("integer"),"array size must be integer",node->children[0]->token);
            check_type(node->children.back(),scope);
            if (read_type(node->children.back()).name=="void") report("error","array element cannot have type void",node->token);
        } else if (node->kind=="FunctionType") {
            check_type(node->children[0],scope);
            for (size_t i=1;i<node->children.size();i++) {
                Tree param=node->children[i];
                check_type(param->children[1],scope);
                if (read_type(param->children[1]).name=="void") report("error","parameter cannot have type void",param->token);
            }
        }
    }
    void variable(const Tree &node, int scope, bool global=false) {
        Tree name=node->children[0];
        Type type=read_type(node->children[1]);
        int id=global && result.bindings.count(name->token) ? result.bindings[name->token] : (global ? -1 : declare(name,type,"variable",scope,false,false));
        check_type(node->children[1],scope);
        if (type.name=="void") report("error","variable cannot have type void",name->token);
        if (node->children.size()>2) {
            Type init=expression(node->children[2],scope);
            expect(init,type,"initializer type mismatch",node->children[2]->token);
            if (id>=0) result.symbols[id].initialized=true;
        }
    }
    void block(const Tree &node, int scope) {
        for (const Tree &child:node->children) statement(child,scope);
    }
    void statement(const Tree &node, int scope) {
        if (node->kind=="Block") { int inner=new_scope(scope,node); block(node,inner); }
        else if (node->kind=="VarDecl") variable(node,scope);
        else if (node->kind=="FuncDecl") report("error","function declarations must be global",node->token);
        else if (node->kind=="IfStmt") {
            expect(expression(node->children[0],scope),simple("boolean"),"condition must be boolean",node->children[0]->token);
            vector<bool> before=states();
            statement(node->children[1],scope);
            vector<bool> yes=states();
            restore(before);
            if (node->children.size()>2) statement(node->children[2],scope);
            for (size_t i=0;i<before.size();i++) result.symbols[i].initialized=result.symbols[i].initialized && yes[i];
        } else if (node->kind=="WhileStmt" || node->kind=="ForStmt") {
            size_t condition=node->kind=="WhileStmt" ? 0 : 1;
            if (node->kind=="ForStmt" && node->children[0]->kind!="Empty") expression(node->children[0],scope);
            if (node->children[condition]->kind!="Empty") expect(expression(node->children[condition],scope),simple("boolean"),"condition must be boolean",node->children[condition]->token);
            vector<bool> before=states();
            statement(node->children.back(),scope);
            if (node->kind=="ForStmt" && node->children[2]->kind!="Empty") expression(node->children[2],scope);
            restore(before);
        } else if (node->kind=="ReturnStmt") {
            Type value=node->children.empty() ? simple("void") : expression(node->children[0],scope);
            expect(value,return_type,"return type mismatch",node->token);
        } else if (node->kind=="PrintStmt" || node->kind=="ExprStmt") {
            for (const Tree &child:node->children) expression(child,scope);
        }
    }
public:
    Analyzer(const vector<Token> &all):tokens(all) {}
    Analysis run(const Tree &root) {
        result.scopes.push_back({-1,0,tokens.back().end+1,{}});
        for (const Tree &node:root->children) {
            if (node->kind!="VarDecl" && node->kind!="FuncDecl") continue;
            bool fn=node->kind=="FuncDecl";
            declare(node->children[0],read_type(node->children[1]),fn ? "function" : "variable",0,fn && node->children.size()>2,fn);
        }
        for (const Tree &node:root->children) {
            if (node->kind=="VarDecl") variable(node,0,true);
            else if (node->kind=="FuncDecl" && node->children.size()>2 && node->children[2]->kind=="Block") {
                Tree body=node->children[2], type=node->children[1];
                check_type(type,0);
                vector<bool> before=states();
                return_type=read_type(type->children[0]);
                int scope=new_scope(0,body);
                for (size_t i=1;i<type->children.size();i++) {
                    Tree param=type->children[i];
                    declare(param->children[0],read_type(param->children[1]),"parameter",scope,false,true);
                }
                block(body,scope);
                restore(before);
            } else if (node->kind=="FuncDecl") {
                check_type(node->children[1],0);
                if (node->children.size()>2) report("error","function definition requires a block",node->token);
            }
        }
        for (const Symbol &symbol:result.symbols) {
            if (!symbol.used && symbol.kind!="function") report("info","unused "+symbol.kind+" '"+symbol.name+"'",symbol.token);
        }
        return result;
    }
};

Analysis analyze(const Tree &root, const vector<Token> &tokens) { return Analyzer(tokens).run(root); }
