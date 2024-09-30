
#include <cstdio>
#include "lexer.h"
#include "parser.h"
#include "codegen.h"
#include <iostream>
#include "llvm/Support/raw_ostream.h"

using namespace llvm;
/// top ::= definition | external | expression | ';'
void MainLoop(bool isREPL) {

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
            HandleDefinition(out, isREPL);
            break;
        case tok_extern:
            HandleExtern(out);
            break;
        default:
            out << "Evaluated to ";
            HandleTopLevelExpression(out, isREPL);
            out << "\n";
        break;
    }
    if (!isREPL) {
        break;
    }
    fprintf(stderr, "ready> ");
    getNextToken();
  }
  PrintModuleErrors(out);

}


int main(int argc, char* argv[]) {
    const char* outputFilename = nullptr;

    // Loop through the command line arguments
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 < argc) {
                outputFilename = argv[++i];  // Get the next argument as the output filename
            } else {
                std::cerr << "Error: -o flag requires an argument.\n";
                return 1;
            }
        }
    }

    bool isREPL = outputFilename == nullptr;

    if (outputFilename != nullptr) {
        std::cout << "Output filename specified: " << outputFilename << "\n";
    } else {
        std::cout << "No output filename specified.\n";
    }
    InitLexer(&std::cin);
    InitParser();
    InitCodegen();


    MainLoop(isREPL);
    if (!isREPL) {
        EmitToFile(outputFilename);
    }
    return 0;
}