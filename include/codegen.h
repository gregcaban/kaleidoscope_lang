void InitCodegen();

void HandleDefinition(llvm::raw_ostream &out);
void HandleExtern(llvm::raw_ostream &out);
void HandleTopLevelExpression(llvm::raw_ostream &out);
void PrintModuleErrors(llvm::raw_ostream &out);