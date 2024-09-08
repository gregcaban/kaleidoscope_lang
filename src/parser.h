#include "ast.h"

void InitParser();
void InitCodeGen();
void MainLoop();

int getNextToken();
int peekCurrentToken();

std::unique_ptr<PrototypeAST> ParsePrototype();
std::unique_ptr<FunctionAST> ParseDefinition();
std::unique_ptr<FunctionAST> ParseTopLevelExpr();
std::unique_ptr<PrototypeAST> ParseExtern();


std::unique_ptr<ExprAST> LogError(const char *Str);