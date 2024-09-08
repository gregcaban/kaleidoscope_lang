
#include <cstdio>
#include "lexer.h"
#include "parser.h"
#include "codegen.h"


/// top ::= definition | external | expression | ';'
void MainLoop() {

// Prime the first token.
  fprintf(stderr, "ready> ");
  getNextToken();

  while (true) {
    
    switch (peekCurrentToken()) {
        case tok_eof:
            return;
        case ';': // ignore top-level semicolons.
            getNextToken();
            break;
        case tok_def:
            HandleDefinition();
            break;
        case tok_extern:
            HandleExtern();
            break;
        default:
            HandleTopLevelExpression();
        break;
    }

    fprintf(stderr, "ready> ");
    getNextToken();
  }
  PrintModuleErrors();

}


int main() {
    InitParser();
    InitCodegen();
    MainLoop();
    return 0;
}