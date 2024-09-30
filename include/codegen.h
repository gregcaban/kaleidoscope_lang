void InitCodegen();

void HandleDefinition(llvm::raw_ostream &out, bool isREPL);
void HandleExtern(llvm::raw_ostream &out);
void HandleTopLevelExpression(llvm::raw_ostream &out, bool isREPL);
void PrintModuleErrors(llvm::raw_ostream &out);
int EmitToFile(const char * outputFilename);