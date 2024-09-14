#include "ast.h"

void InitParser();
void InstallBinOp(char op, int precedence);

int getNextToken();
int peekCurrentToken();

std::unique_ptr<PrototypeAST> ParsePrototype();
std::unique_ptr<FunctionAST> ParseDefinition();
std::unique_ptr<FunctionAST> ParseTopLevelExpr();
std::unique_ptr<PrototypeAST> ParseExtern();


std::unique_ptr<ExprAST> LogError(const char *Str);