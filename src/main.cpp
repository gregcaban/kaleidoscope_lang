
#include <cstdio>
#include "lexer.h"
#include "parser.h"
#include "codegen.h"
#include <iostream>
#include "llvm/Support/raw_ostream.h"

using namespace llvm;
/// top ::= definition | external | expression | ';'
void MainLoop() {

// Prime the first token.
  fprintf(stderr, "ready> ");
  getNextToken();

  llvm::raw_ostream &out = llvm::errs();
  while (true) {
    
    switch (peekCurrentToken()) {
        case tok_eof:
            return;
        case ';': // ignore top-level semicolons.
            getNextToken();
            break;
        case tok_def:
            HandleDefinition(out);
            break;
        case tok_extern:
            HandleExtern(out);
            break;
        default:
            out << "Evaluated to ";
            HandleTopLevelExpression(out);
            out << "\n";
        break;
    }

    fprintf(stderr, "ready> ");
    getNextToken();
  }
  PrintModuleErrors(out);

}


int main() {
    InitLexer(&std::cin);
    InitParser();
    InitCodegen();
    MainLoop();
    return 0;
}