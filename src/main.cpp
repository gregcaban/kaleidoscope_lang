
#include <cstdio>
#include "lexer.h"
#include "parser.h"
#include "codegen.h"

int main() {
    InitParser();

    // int tok = lexer_next_token();
    // double d = lexer_current_double();
    // std::string id = lexer_current_identifier();
    // printf("tok: %i, num: %f, identifier: %s", tok, d, id.c_str());
    MainLoop();
    return 0;
}