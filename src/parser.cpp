/// ExprAST - Base class for all expression nodes.
#include <string>
#include <vector>
#include <map>
#include "lexer.h"
#include "parser.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/PassManager.h"
#include "llvm/IR/Type.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/StandardInstrumentations.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Transforms/InstCombine/InstCombine.h"
#include "llvm/Transforms/Scalar.h"
#include "llvm/Transforms/Scalar/GVN.h"
#include "llvm/Transforms/Scalar/Reassociate.h"
#include "llvm/Transforms/Scalar/SimplifyCFG.h"
#include "../include/KaleidoscopeJIT.h"
#include "llvm/ExecutionEngine/Orc/ExecutorProcessControl.h"
#include <cassert>
#include <memory>
#include <cctype>

using namespace llvm;
using namespace llvm::orc;

class ExprAST {
    public:
        virtual ~ExprAST() = default;
        virtual Value *codegen() = 0; 
};

/// NumberExprAST - Expression class for numeric literals like "1.0".
class NumberExprAST : public ExprAST {
    double Val;

    public: 
        NumberExprAST(double val): Val(val) {} // ctor initiliser list, i.e. in this setting its equivalent to this.Val = val; 
        Value *codegen() override;
};

/// VariableExprAST - Expression class for referencing a variable, like "a".
class VariableExprAST: public ExprAST {
    std::string Name;
    public:
        VariableExprAST(const std::string &Name): Name(Name) {}
        Value *codegen() override;
};

/// BinaryExprAST - Expression class for a binary operator.
class BinaryExprAST : public ExprAST {
    char Op;
    std::unique_ptr<ExprAST> LHS, RHS;

    public:
        BinaryExprAST(char Op, std::unique_ptr<ExprAST> LHS, std::unique_ptr<ExprAST> RHS) : Op(Op), LHS(std::move(LHS)), RHS(std::move(RHS)) {}
        Value *codegen() override;
};

/// CallExprAST - Expression class for function calls.
class CallExprAST : public ExprAST {
    std::string Callee;
    std::vector<std::unique_ptr<ExprAST>> Args; 

    public: 
        CallExprAST(const std::string &Callee, std::vector<std::unique_ptr<ExprAST>> Args) : Callee(Callee), Args(std::move(Args)) {}
        Value *codegen() override;
};

/// PrototypeAST - This class represents the "prototype" for a function,
/// which captures its name, and its argument names (thus implicitly the number
/// of arguments the function takes).
// this is to handle externs
class PrototypeAST {
    std::string Name;
    std::vector<std::string> Args;

    public:
        PrototypeAST(const std::string &Name, std::vector<std::string> Args): Name(Name), Args(std::move(Args)) {}
        Function *codegen();
        bool matchingSignature(Function *f);
        std::string getName() { return Name; }
        size_t argSize() { return Args.size(); }
};


/// FunctionAST - This class represents a function definition itself.
class FunctionAST {
    std::unique_ptr<PrototypeAST> Proto;
    std::unique_ptr<ExprAST> Body;

    public:
        FunctionAST(std::unique_ptr<PrototypeAST> Proto, std::unique_ptr<ExprAST> Body): Proto(std::move(Proto)), Body(std::move(Body)) {}
        Function *codegen();
};


/// PARSER 



/// CurrentToken/getNextToken - Provide a simple token buffer.  CurrentToken is the current
/// token the parser is looking at.  getNextToken reads another token from the
/// lexer and updates CurrentToken with its results.
static int CurrentToken;
static int getNextToken() {
    return CurrentToken = lexer_next_token();
}

/// LogError* - These are little helper functions for error handling.
// These routines make it easier to handle errors in routines that have various return types: they always return null.
// there are 2 because we sometimes need to return pointer to ExprAST or PrototypeAST
std::unique_ptr<ExprAST> LogError(const char *Str) {
  fprintf(stderr, "Error: %s\n", Str);
  return nullptr;
}
std::unique_ptr<PrototypeAST> LogErrorP(const char *Str) {
  LogError(Str);
  return nullptr;
}



/// BinopPrecedence - This holds the precedence for each binary operator that is
/// defined.
static std::map<char, int> BinopPrecedence;

/// GetTokPrecedence - Get the precedence of the pending binary operator token.
static int GetTokPrecedence() {
    if(!isascii(CurrentToken)) // not an operator
        return -1;
    
    //check if it's declared binary operator, i.e. present in the BinopPrecedence map
    // if (BinopPrecedence.find(CurrentToken) != BinopPrecedence.end()) return -1; // apparently that's how you check if std::map has a key. Compare results of find with end of iterator

    // int TokPrec = BinopPrecedence[CurrentToken];
    // return TokPrec;

    int TokPrec = BinopPrecedence[CurrentToken];
    if (TokPrec <= 0)
        return -1;
    return TokPrec;

}

void InitParser() {
    // Install standard binary operators
    // 1 is lowest precedence
    BinopPrecedence['<'] = 10;
    BinopPrecedence['+'] = 20;
    BinopPrecedence['-'] = 20;
    BinopPrecedence['*'] = 40; // highest

}


/// numberexpr ::= number
/// reads current lexer token associated numeric value and returns NumberExprAST wrapped around it 
static std::unique_ptr<ExprAST> ParseNumberExpr() {
    // TODO - getdouble is from lexer, should probably go into a namespace, so it's accessed like lexer::getdouble() ?
    double d = lexer_current_double(); // read current token Numeric value
    auto Result = std::make_unique<NumberExprAST>(d);
    getNextToken(); // consume the number token
    return std::move(Result);
}

static std::unique_ptr<ExprAST> ParsePrimary();

/// binoprhs
///   ::= ('+' primary)*
static std::unique_ptr<ExprAST> ParseBinOpRHS(int MinimalAllowedExprPrec, std::unique_ptr<ExprAST> LHS) {
    // if next is BinOp find it's precedence 
    while (true) {
        int CurrentTokPrec = GetTokPrecedence();
        // we can only consume next expression if the next BinOp has Precedence higher than MinimalAllowedExprPrec
        // Because we defined invalid tokens to have a precedence of -1, this check implicitly knows that the pair-stream ends 
        // when the token stream runs out of binary operators. 
        // fprintf(stderr, "CurrentTokPrec: %i, MinimalAllowedExprPrec: %i\n", CurrentTokPrec, MinimalAllowedExprPrec);
        if (CurrentTokPrec < MinimalAllowedExprPrec) {
            return LHS;
        }

        // Otherwise this is a binop that binds at least as tightly as the current binop, consume it
        int BinOp = CurrentToken;
        getNextToken();

        auto RHS = ParsePrimary();
        if(!RHS)
            return nullptr;

        int NextPrec = GetTokPrecedence(); // peek at next token 
        if (CurrentTokPrec  < NextPrec ) {
            // if our current BinOp prec is lower than next BinOp, then we should associate to the right
            // keep recursing down the right hand side, with increased precendece
            RHS = ParseBinOpRHS(CurrentTokPrec+1, std::move(RHS));
            if(!RHS)
                return nullptr;
        }
        // if current BinOp has higher precendence, we associate to left => merge LHS and RHS into new LHS
        LHS = std::make_unique<BinaryExprAST>(BinOp, std::move(LHS), std::move(RHS));
    }
}

/// expression
///   ::= primary binoprhs
///
static std::unique_ptr<ExprAST> ParseExpression() {
    auto LHS = ParsePrimary();
    if (!LHS)
        return nullptr;
    return ParseBinOpRHS(0, std::move(LHS));    
    // return LogError("ParseExpression is not implemented yet!");
}

/// parenexpr ::= '(' expression ')'
static std::unique_ptr<ExprAST> ParseParenExpr() {
    getNextToken(); // eat opening paren '('
    auto V = ParseExpression();

    if (!V)
        return nullptr; //parse failed and error was already printed to stdout 

    if (CurrentToken != ')')
        return LogError("Expected ')'");
    
    getNextToken(); // eat closing paren ')'
    return V;
}



/// identifierexpr
///   ::= identifier
///   ::= identifier '(' expression* ')'
static std::unique_ptr<ExprAST> ParseIdentifierExpr() {
    std::string IdName = lexer_current_identifier();
    getNextToken(); // consume identifier token 

    if(CurrentToken != '(') // not a function call, just a simple variable reference
        return std::make_unique<VariableExprAST>(IdName);

    // Function Call 
    getNextToken(); // consume '('
    std::vector<std::unique_ptr<ExprAST>> Args;
    if (CurrentToken != ')') {
        while(true) {
            if (auto Arg = ParseExpression())
                Args.push_back(std::move(Arg));
            else 
                return nullptr;

            if (CurrentToken == ')') // end of argument list
                break;

            if (CurrentToken != ',')
                return LogError("Expected ')' or ',' in function call argument list");
            getNextToken(); // consume ','
        }
    }

    getNextToken(); //consume ')' 
    return std::make_unique<CallExprAST>(IdName, std::move(Args));

}

/// primary
///   ::= identifierexpr
///   ::= numberexpr
///   ::= parenexpr
static std::unique_ptr<ExprAST> ParsePrimary() {
    switch (CurrentToken)
    {
        default:
            // fprintf(stderr, "CurrentToken: %i, num: %f, identifier: %s \n", CurrentToken, lexer_current_double(), lexer_current_identifier().c_str());
            return    LogError("Unknown token when expecting a primary expression.");
        case tok_identifier:    
            return ParseIdentifierExpr();
        case tok_number:
            return ParseNumberExpr();
        case '(':
            return ParseParenExpr();
    }
}


/// prototype 
///  ::= id '(' id* ')'
static std::unique_ptr<PrototypeAST> ParsePrototype() {
    if (CurrentToken != tok_identifier) 
        return LogErrorP("Expected function name in function signature (prototype)");

    // parse function name
    std::string FnName = lexer_current_identifier();
    getNextToken();

    if(CurrentToken != '(') 
        return LogErrorP("Expected '(' in function signature (prototype)"); 

    //parse list of argument names (a.k.a Parameters)
    std::vector<std::string> Params;
    while(getNextToken() == tok_identifier)
        Params.push_back(lexer_current_identifier());
    if(CurrentToken != ')')
        return LogErrorP("Expected ')' in function signature (prototype)");
    
    getNextToken(); // consume ')'

    return std::make_unique<PrototypeAST>(FnName, std::move(Params));
}

/// parse function definition
/// definition :== 'def' prototype expression 
static std::unique_ptr<FunctionAST> ParseDefinition() {
    getNextToken(); // consume 'def' token
    auto Proto = ParsePrototype();
    if (!Proto) return nullptr;

    if(auto BodyExpr = ParseExpression()) 
        return std::make_unique<FunctionAST>(std::move(Proto), std::move(BodyExpr));
    return nullptr;   
}

// extern defs
/// external ::= 'extern' prototype
static std::unique_ptr<PrototypeAST> ParseExtern() {
    getNextToken(); // consume 'extern'
    return ParsePrototype();
}


/// toplevelexpr ::= expression
static std::unique_ptr<FunctionAST> ParseTopLevelExpr() {
    if (auto Expr = ParseExpression()) {
        // make anonymous, zero argument function 
        auto Proto = std::make_unique<PrototypeAST>("__anon_expr", std::vector<std::string>());
        return std::make_unique<FunctionAST>(std::move(Proto), std::move(Expr));
    }
    return nullptr;   
}



//// CODE GENERATION 

// TheContext is an opaque object that owns a lot of core LLVM data structures, such as the type and constant value tables. 
static std::unique_ptr<LLVMContext> TheContext;
// The Builder object is a helper object that makes it easy to generate LLVM instructions. 
// Instances of the IRBuilder class template keep track of the current place to insert instructions
//  and has methods to create new instructions.
static std::unique_ptr<IRBuilder<>> Builder;
// TheModule is an LLVM construct that contains functions and global variables. In many ways,
//  it is the top-level structure that the LLVM IR uses to contain code. It will own the memory 
// for all of the IR that we generate, which is why the codegen() method returns a raw Value*, 
// rather than a unique_ptr<Value>.
static std::unique_ptr<Module> TheModule; 
// The NamedValues map keeps track of which values are defined in the current scope and what 
// their LLVM representation is. (In other words, it is a symbol table for the code).
// Right now - 
// the only things that can be referenced are function parameters. As such, function 
// parameters will be in this map when generating code for their function body.
static std::map<std::string, Value *> NamedValues;

// Optimisation Managers
static std::unique_ptr<FunctionPassManager> TheFPM;
static std::unique_ptr<LoopAnalysisManager> TheLAM;
static std::unique_ptr<FunctionAnalysisManager> TheFAM;
static std::unique_ptr<CGSCCAnalysisManager> TheCGAM;
static std::unique_ptr<ModuleAnalysisManager> TheMAM;
static std::unique_ptr<PassInstrumentationCallbacks> ThePIC;
static std::unique_ptr<StandardInstrumentations> TheSI;

Value *LogErrorV(const char *Str) {
  LogError(Str);
  return nullptr;
}

static std::map<std::string, std::unique_ptr<PrototypeAST>> FunctionProtos;

Function *getFunction(std::string Name) {
  // First, see if the function has already been added to the current module.
  if (auto *F = TheModule->getFunction(Name))
    return F;

  // If not, check whether we can codegen the declaration from some existing
  // prototype.
  auto FI = FunctionProtos.find(Name);
  if (FI != FunctionProtos.end())
    return FI->second->codegen();

  // If no existing prototype exists, return null.
  return nullptr;
}


// ExprAST classes codegen overrides
Value *NumberExprAST::codegen() {
    // Note that in the LLVM IR that constants are all uniqued together and shared. 
    // For this reason, the API uses the “foo::get(…)” idiom instead of “new foo(..)” or “foo::Create(..)”.
    return ConstantFP::get(*TheContext, APFloat(Val));
}

Value *VariableExprAST::codegen() {
    // lookup this variable in the function's symbol table (env)
    Value *V = NamedValues[Name];
    if(!V)
        return LogErrorV("Unknown variable name");
    return V;
}

Value *BinaryExprAST::codegen() {
    Value *L = LHS->codegen();
    Value *R = RHS->codegen();
    if(!L || !R)
        return nullptr;

    switch (Op)
    {
    case '+':
        return Builder->CreateFAdd(L, R, "addtmp");
    case '-':
        return Builder->CreateFSub(L, R, "subtmp");
    case '*':
        return Builder->CreateFMul(L, R, "multmp");
    case '<':
        L = Builder->CreateFCmpULT(L, R, "cmptmp"); //  fcmp instruction always returns an ‘i1’ value (a one bit integer). 
        // Convert bool 0/1 to double 0.0 or 1.0 using [uitofp](https://llvm.org/docs/LangRef.html#uitofp-to-instruction)
        return Builder->CreateUIToFP(L, Type::getDoubleTy(*TheContext), "booltmp");

    default:
        fprintf(stderr, "BinOp: %c\n", Op);
        return LogErrorV("invalid binary operator");
    }
}


Value *CallExprAST::codegen() {
    // //Lookup up the name in the global llvm::Module table, using this expr `Callee` fields
    // Function *CalleeF = TheModule->getFunction(Callee);

    // Look up the name in the global module table.
    Function *CalleeF = getFunction(Callee);
    if (!CalleeF)
        return LogErrorV("Unknown function referenced");

    // check if Parameter count matches args 
    if (CalleeF->arg_size() != Args.size())    
        return LogErrorV("Incorrect number of arguments passed");

     std::vector<Value*> ArgsV;
     for(unsigned i = 0, e = Args.size(); i != e; ++i)    {
        ArgsV.push_back(Args[i]->codegen());
        if(!ArgsV.back())             // if last codegen failed, i.e. call generated nullptr
            return nullptr;
     }
     return Builder->CreateCall(CalleeF, ArgsV, "calltpm");
}


Function *PrototypeAST::codegen() {
    // Make vector of types for the function type, here (double, double) since everything is a double
    std::vector<Type*> ArgTypes(Args.size(), Type::getDoubleTy(*TheContext));

    //function type double(double, double, ..)
    FunctionType *FT = FunctionType::get(Type::getDoubleTy(*TheContext), ArgTypes, /* not vararg function */ false); // Types in LLVM are uniqued just like Constants are, so you don’t “new” a type, you “get” it.
    // create function IR 
    // Function::Create(FT, << Type
    //  Function::ExternalLinkage,  <<  “external linkage” means that the function may be defined outside the current module and/or that it is callable by functions outside the module.
    //   Name,  << function name 
    //   TheModule.get());  << parent module 
    Function *F = Function::Create(FT, Function::ExternalLinkage, Name, TheModule.get()); //  unique_ptr.get() == *unique_ptr

    // Set names of all arguments 
    unsigned Idx = 0;
    for(auto &Arg : F->args()) 
        Arg.setName(Args[Idx++]); // keeping the names consistent makes the IR more readable, and allows subsequent code to refer directly to the arguments for their names, 

    return F;
}


bool PrototypeAST::matchingSignature(Function *f) {
    if(!(f->arg_size() == Args.size()))
            return false;
    
    unsigned Idx = 0;
    for(auto &Arg : f->args()) 
        if(Arg.getName() != Args[Idx++])
         // if names dont' match, fail 
         return false; 

    //otherwise all is fine
    return true;
}

Function *FunctionAST::codegen() {
    //First, check for an existing function from a previous 'extern' declaration 
    // Function *TheFunction = TheModule->getFunction(Proto->getName()); 


    // Transfer ownership of the prototype to the FunctionProtos map, but keep a
    // reference to it for use below.
    auto &P = *Proto;
    FunctionProtos[Proto->getName()] = std::move(Proto);
    Function *TheFunction = getFunction(P.getName());

    // check if the existing function signature matches
    // bool SignatureMatches = true;
    // if(TheFunction) {
    //     SignatureMatches = P.matchingSignature(TheFunction);
    // }

    // if(!TheFunction || !SignatureMatches ) // if not found or existing function has different signature, generate IR for it 
    //     TheFunction = Proto->codegen();

    if(!TheFunction)
        return nullptr;

    // Function body needs to be empty
    if(!TheFunction->empty())  
        return (Function*)LogErrorV("Function cannot be redefined.");

    BasicBlock *BB = BasicBlock::Create(*TheContext, "entry", TheFunction); // create entry BasicBlock in TheFunction parent 
    Builder->SetInsertPoint(BB); // set the insert point, i.e. where the Instructions created from now on should be appended to 

    // Record the function arguments in the NamedValues map
    NamedValues.clear(); // we clear the global NamedValues .. because we use a shared global variable for each function?!? :raised_eyebrow
    for(auto &Arg: TheFunction->args())
        NamedValues[std::string(Arg.getName())] = &Arg;

    // our functions only have single expr body, so we code gen Body  
    if (Value *RetVal = Body->codegen()) {
        // and set it as TheFunction return Value
        Builder->CreateRet(RetVal); 

        // Validate the generated code, checking for constistency 
        // This function does a variety of consistency checks on the generated code, to determine if our compiler is doing everything right. 
        // from #include "llvm/IR/Verifier.h"
        verifyFunction(*TheFunction); 

        // Optimize the function
        TheFPM->run(*TheFunction, *TheFAM);

        return TheFunction;
    }
    // make sure to remove function if we failed to generate body
    // This allows the user to redefine a function that they incorrectly typed in before: if we didn’t delete it, it would live in the symbol table, with a body, preventing future redefinition.
    TheFunction->eraseFromParent();
    return nullptr;
}


static std::unique_ptr<KaleidoscopeJIT> TheJIT;

static void InitializeModule() {
  // Open a new context and module.
  TheContext = std::make_unique<LLVMContext>();
  TheModule = std::make_unique<Module>("my cool jit", *TheContext);
  TheModule->setDataLayout(TheJIT->getDataLayout());

  // Create a new builder for the module.
  Builder = std::make_unique<IRBuilder<>>(*TheContext);

  TheFPM = std::make_unique<FunctionPassManager>(); // Function level
  TheLAM = std::make_unique<LoopAnalysisManager>();  // Loop level
  TheFAM = std::make_unique<FunctionAnalysisManager>();  // Function level
  TheCGAM = std::make_unique<CGSCCAnalysisManager>();
  TheMAM = std::make_unique<ModuleAnalysisManager>();  // Module level opt
  ThePIC = std::make_unique<PassInstrumentationCallbacks>();
  TheSI = std::make_unique<StandardInstrumentations>(*TheContext,
                                                    /*DebugLogging*/ true);
  TheSI->registerCallbacks(*ThePIC, TheMAM.get());


  // Add transfrom passes
  // simple "peephole" optimizations and bit-twiddling 
  TheFPM->addPass(InstCombinePass());
  // Reassociate expressions. (b+a) => (a+b)
  TheFPM->addPass(ReassociatePass());
  // Common Subexpression Elimination with Global Value Numbering
  TheFPM->addPass(GVNPass());
  // Simply the control flow graph (delete unreachable blocks, etc).
  TheFPM->addPass(SimplifyCFGPass());

  //Register nalysis passes used in theses transfrom passes. 
  PassBuilder PB;
  PB.registerModuleAnalyses(*TheMAM);
  PB.registerFunctionAnalyses(*TheFAM);
  PB.crossRegisterProxies(*TheLAM, *TheFAM, *TheCGAM, *TheMAM);
}

void InitCodeGen() {
    InitializeModule();
}


//===----------------------------------------------------------------------===//
// Top-Level parsing and IR generation
//===----------------------------------------------------------------------===//

static ExitOnError ExitOnErr;

static void HandleDefinition() {
  if (auto FnAST = ParseDefinition()) {
    if(auto *FnIR = FnAST->codegen()){
        fprintf(stderr, "Read function definition:");
        FnIR->print(errs());
        fprintf(stderr, "\n");
        ExitOnErr(TheJIT->addModule(
            ThreadSafeModule(std::move(TheModule), std::move(TheContext))));
        InitializeModule();
    }
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}

static void HandleExtern() {
  if (auto ProtoAST = ParseExtern()) {
    if (auto *FnIR = ProtoAST->codegen()) {
      fprintf(stderr, "Read extern: ");
      FnIR->print(errs());
      fprintf(stderr, "\n");
      FunctionProtos[ProtoAST->getName()] = std::move(ProtoAST);
    }
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}


static void HandleTopLevelExpression() {
 // Evaluate a top-level expression into an anonymous function.
  if (auto FnAST = ParseTopLevelExpr()) {
    if (FnAST->codegen()) {
        // create ResourceTracker to track JIT'd memoery allocated to our 
        // anonymous expression - that way we can free it when finished excuting 
        auto RT = TheJIT->getMainJITDylib().createResourceTracker();

        // add the module containing the top-level expression to the JIT. 
        auto TSM = ThreadSafeModule(std::move(TheModule), std::move(TheContext));
        //addModule, which triggers code generation for all the functions in the module, 
        // and accepts a ResourceTracker which can be used to remove the module from the JIT later. 
        // Once the module has been added to the JIT it can no longer be modified,
        ExitOnErr(TheJIT->addModule(std::move(TSM), RT));
        // we need to re-create TheModule
        InitializeModule();

        // find the just created __anon_expr symbol in JIT
        auto ExprSymbol = ExitOnErr(TheJIT->lookup("__anon_expr"));
        // TODO figure out how to make this assert work 
        // assert(ExprSymbol && "JIT'ed Function not found");


        // Get the symbol's address and cast it to the right type (takes no
        // arguments, returns a double) so we can call it as a native function.   
        double (*FP)() = ExprSymbol.getAddress().toPtr<double(*)()>(); // `double(*)()` is this a function pointer to a zero param function returning double?
        fprintf(stderr, "Evaluated to %f\n", FP());
        // clean up - delete the anonymous expression module from the JIT
        ExitOnErr(RT->remove());

    //   fprintf(stderr, "Read top-level expression:");
    //   FnIR->print(errs());
    //   fprintf(stderr, "\n");

    //   // Remove the anonymous expression.
    //   FnIR->eraseFromParent();
    }
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}

/// top ::= definition | external | expression | ';'
void MainLoop() {
  InitializeNativeTarget();
  InitializeNativeTargetAsmPrinter();
  InitializeNativeTargetAsmParser();


// Prime the first token.
  fprintf(stderr, "ready> ");
  getNextToken();

   // Create an ExecutorProcessControl for the current host process
    // auto EPC = llvm::orc::SelfExecutorProcessControl::Create();
    // if (!EPC) {
    //     llvm::errs() << "Failed to create ExecutorProcessControl: " 
    //                  << toString(EPC.takeError()) << "\n";
    //     return;
    // }

//    // Create an ExecutionSession
//     auto ES = std::make_unique<llvm::orc::ExecutionSession>(std::move(*EPC));


//     // Create Target Machine Builder
//     auto JTMB = llvm::orc::JITTargetMachineBuilder::detectHost();
//     // and DataLayout
//     auto DL = JTMB->getDefaultDataLayoutForTarget();

    // TheJIT = std::make_unique<KaleidoscopeJIT>(std::move(ES) ,  *JTMB, *DL);
    TheJIT = ExitOnErr(KaleidoscopeJIT::Create());
    InitCodeGen();

  while (true) {
    
    switch (CurrentToken) {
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
    // Print out all of the generated code.
  TheModule->print(errs(), nullptr);
}


//===----------------------------------------------------------------------===//
// "Library" functions that can be "extern'd" from user code.
//===----------------------------------------------------------------------===//


//Note, that for Windows we need to actually export the functions because the dynamic symbol loader will use GetProcAddress to find the symbols.
#ifdef _WIN32
#define DLLEXPORT __declspec(dllexport)
#else
#define DLLEXPORT
#endif


// : The KaleidoscopeJIT has a straightforward symbol resolution rule that it uses to find symbols 
// that aren’t available in any given module: First it searches all the modules that have already 
// been added to the JIT, from the most recent to the oldest, to find the newest definition. 
// If no definition is found inside the JIT, it falls back to calling “dlsym("sin")” on 
// the Kaleidoscope process itself.
//  Since “sin” is defined within the JIT’s address space, it simply patches up calls in the module to call the libm version of sin directly. 
// But in some cases this even goes further: as sin and cos are names of standard math functions, the constant folder will directly evaluate 
// the function calls to the correct result when called with constants like in the “sin(1.0)” above.

/// putchard - putchar that takes a double and returns 0.
extern "C" DLLEXPORT double putchard(double X) {
  fputc((char)X, stderr);
  return 0;
}

/// printd - printf that takes a double prints it as "%f\n", returning 0.
extern "C" DLLEXPORT double printd(double X) {
  fprintf(stderr, "%f\n", X);
  return 0;
}