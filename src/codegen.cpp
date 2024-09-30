
#include <string>
#include <vector>
#include <map>
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/PassManager.h"
#include "llvm/IR/Type.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Passes/StandardInstrumentations.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/Transforms/InstCombine/InstCombine.h"
#include "llvm/Transforms/Utils/Mem2Reg.h"
#include "llvm/Transforms/Scalar.h"
#include "llvm/Transforms/Scalar/GVN.h"
#include "llvm/Transforms/Scalar/Reassociate.h"
#include "llvm/Transforms/Scalar/SimplifyCFG.h"
#include "../include/KaleidoscopeJIT.h"
#include "llvm/ExecutionEngine/Orc/ExecutorProcessControl.h"
#include "llvm/Target/TargetOptions.h"
#include "llvm/TargetParser/Host.h"
#include "lexer.h"
#include "parser.h"

using namespace llvm::orc;
using namespace llvm;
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
static std::map<std::string, AllocaInst *> NamedValues;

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

// Map of known functions,  functionName->PrototypeAST 
static std::map<std::string, std::unique_ptr<PrototypeAST>> FunctionProtos;

Function *getFunction(std::string Name) {
  // First, see if the function has already been added to the current module.
  if (auto *F = TheModule->getFunction(Name))
    return F;

  // If not, check whether we can codegen the declaration from some existing
  // prototype.
  auto FI = FunctionProtos.find(Name);
  if (FI != FunctionProtos.end())
    return FI->second->codegen(); // find returns tuple of (.first, .second) so this is result.value

  // If no existing prototype exists, return null.
  return nullptr;
}

/// CreateEntryBlockAlloca - Create an alloca instruction in the entry block of 
/// the function. This is used for mutable variables etc. 
static AllocaInst *CreateEntryBlockAlloca(Function *TheFunction, const std::string &VarName) {
    // create an IRBuilder instance pointing at the first instruction (.begin()) of TheFunction's entry block
    IRBuilder<> TmpB(&TheFunction->getEntryBlock(), 
        TheFunction->getEntryBlock().begin());
        // then creates a stack variable (alloca) with given name (VarName). All vars here are double, so no need to pass type
    return TmpB.CreateAlloca(Type::getDoubleTy(*TheContext), nullptr, VarName);
}

// ExprAST classes codegen overrides
Value *NumberExprAST::codegen() {
    // Note that in the LLVM IR that constants are all uniqued together and shared. 
    // For this reason, the API uses the “foo::get(…)” idiom instead of “new foo(..)” or “foo::Create(..)”.
    return ConstantFP::get(*TheContext, APFloat(Val));
}

Value *VariableExprAST::codegen() {
    // lookup this variable in the function's symbol table (env)

    AllocaInst *V = NamedValues[Name];
    if(!V)
        return LogErrorV("Unknown variable name");
    return Builder->CreateLoad(V->getAllocatedType(), V, Name.c_str()); // load double, double* @Name
}

Value *BinaryExprAST::codegen() {
    // Special case '=' because we don't want to emit the LHS as an expression.
    if ( Op == '=') {
            // This assume we're building without RTTI (Runtime Type Information) 
            //  because LLVM builds that way by
            // default. If you build LLVM with RTTI this can be changed to a
            // dynamic_cast for automatic error checking.
            VariableExprAST *LHSE = static_cast<VariableExprAST*>(LHS.get());
            if(!LHSE)
                return LogErrorV("destination of '=' must be a variable");

            Value *Val = RHS->codegen();
            if (!Val)
                return nullptr;
            //Look up the name
            Value *Variable = NamedValues[LHSE->getName()];
            if (!Variable)
                return LogErrorV("Unknown variable name");

            Builder->CreateStore(Val, Variable);
            return Val;
    }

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
            break;
    }
    // if it wasn't one of built in binary operators, it must be user defined one. 
    // So we should emit call to existing bin op function called "binary_"
    Function *F = getFunction(std::string("binary") + Op);
    assert(F && "binary operator not found");

    Value *Ops[2] = { L, R };
    return Builder->CreateCall(F, Ops, std::string("binop") + Op);
}

Value *UnaryExprAST::codegen() {
    Value *OperandV = Operand->codegen();
    Function *F = getFunction(std::string("unary")+ Op);
    assert(F && "unary operator not found");

    return Builder->CreateCall(F, OperandV, std::string("unary") + Op);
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


Value *IfExprAST::codegen() {
    Value *CondV = Cond->codegen();
    if(!CondV)
        return nullptr;

    // Convert condition to a bool by comparing non-equal to 0.0 (Kaleidoscope boolean semantics)
    // using fcmp float compare
    CondV = Builder->CreateFCmpONE(CondV, ConstantFP::get(*TheContext, APFloat(0.0)), "ifcond");

    // get Parent Function of current expr
    Function *TheFunction = Builder->GetInsertBlock()->getParent();

    //Create blocks for the `then` and `else` cases. Insert the `then` block at the end of the function 
    BasicBlock *ThenBB = BasicBlock::Create(*TheContext, "then", /* Parent */ TheFunction); // If the Parent parameter is specified, the basic block is automatically inserted at either the end of the function (if InsertBefore is 0), or before the specified basic block.
    BasicBlock *ElseBB = BasicBlock::Create(*TheContext, "else");
    BasicBlock *MergeBB = BasicBlock::Create(*TheContext, "ifcont");

    // create a BR (conditional branch instr)
    Builder->CreateCondBr(CondV, ThenBB, ElseBB);

    // Emit then expr value
    Builder->SetInsertPoint(ThenBB);
    Value *ThenV = Then->codegen();
    if(!ThenV)
        return nullptr;
    //insert unconditional jump to MergeBB, ifcont block
    Builder->CreateBr(MergeBB);

    // Codegen of 'Then' can change the current block, update ThenBB for the PHI.
    // “Then” expression may actually itself change the block that the Builder is emitting into if, for example, it contains a nested “if/then/else” expression. Because calling codegen() recursively could arbitrarily change the notion of the current block, we are required to get an up-to-date value for code that will set up the Phi node.
    // TL, DR - Then->codegen(); could have changed the current BB, and `ThenBB` stored above might not be up to date
    ThenBB = Builder->GetInsertBlock();

    // emit `else` Block
    TheFunction->insert(TheFunction->end(), ElseBB); // explictly add to the end of the function, which we couldn't do before `then` was emited. (We didn't know where end will be)
    Builder->SetInsertPoint(ElseBB);

    Value *ElseV = Else->codegen();
    if(!ElseV)
        return nullptr;
    Builder->CreateBr(MergeBB);
    // codegen of 'Else' can change the current block, update ElseBB for the PHI.
    ElseBB = Builder->GetInsertBlock();

    // finally emit the merge block, ifcont
    TheFunction->insert(TheFunction->end(), MergeBB);
    Builder->SetInsertPoint(MergeBB); // write new IR to MergeBB
    // create the PHI node
    PHINode *PN = Builder->CreatePHI(Type::getDoubleTy(*TheContext), 2, "iftmp");
    PN->addIncoming(ThenV, ThenBB);
    PN->addIncoming(ElseV, ElseBB); // add which value to use depending on which block the control comes from

    // returning PHI value which will be the computed value of the IfExpr 
    return PN; 
}


Value *ForExprAST::codegen() {
    Function *TheFunction = Builder->GetInsertBlock()->getParent();

    // Create an alloca for the variable in the entry block.
    AllocaInst *Alloca = CreateEntryBlockAlloca(TheFunction, VarName);

    // emit the start code first, without `variable` in scope.
    Value *StartVal = Start->codegen();
    if (!StartVal)
        return nullptr;

    // Store the value into the alloca
    Builder->CreateStore(StartVal, Alloca); //   store i32 %X.1, i32* %X
    // create loop body BB at the end of the function
    BasicBlock *LoopBB = BasicBlock::Create(*TheContext, "loop", TheFunction);

    //Insert an explicit fall through from current block to LoopBB from PreheaderBB
    Builder->CreateBr(LoopBB);
    
    //Start inserting IR into LoopBB
    Builder->SetInsertPoint(LoopBB);

    // Within the loop, the variable is defined equal to the PHI node.  If it
    // shadows an existing variable, we have to restore it, so save it now.
    AllocaInst *OldVal = NamedValues[VarName];
    NamedValues[VarName] = Alloca;

    //Emit the body of the loop. This, like any other expr, can change the current BB!
    // Note that we ignore the value computed by the body, but don't allow an error.
    if(!Body->codegen())
        return nullptr;

    // Emit the step value
    Value *StepVal = nullptr;
    if (Step) { // yeah, I know I defaulted it to 1.0 on parser already 
        StepVal = Step->codegen();
        if (!StepVal)
            return nullptr;
    } else {
        // if not specified, use 1.0
        StepVal = ConstantFP::get(*TheContext, APFloat(1.0));
    }
    // Compute the end condition
    Value *EndCond = End->codegen();
    if (!EndCond)
        return nullptr;

    // Reload, increment, and restore the alloca.  This handles the case where
    // the body of the loop mutates the variable.
    Value *CurVar = Builder->CreateLoad(Alloca->getAllocatedType(), Alloca, VarName.c_str());
    Value *NextVar = Builder->CreateFAdd(CurVar, StepVal, "nextvar");
    Builder->CreateStore(NextVar, Alloca);

    // convert condition to bool by comparing non-equal to 0.0
    EndCond = Builder->CreateFCmpONE(EndCond,
        ConstantFP::get(*TheContext, APFloat(0.0)), "loopcond");

    // create the "after loop" block and insert it
    BasicBlock *AfterBB = BasicBlock::Create(*TheContext, "afterloop", TheFunction);

    //Insert conditiona branch instruction at the end of LoopEndBB
    Builder->CreateCondBr(EndCond, LoopBB, AfterBB);
    //Any code after this needs to go into AfterBB
    Builder->SetInsertPoint(AfterBB);

    // restore the shadowed variable if needed
    if (OldVal)
        NamedValues[VarName] = OldVal;
    else
        NamedValues.erase(VarName); // or remove the loop variable

    // for expr always return 0.0
    return Constant::getNullValue(Type::getDoubleTy(*TheContext));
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

    if(P.isBinaryOp())
        InstallBinOp(P.getOperatorName(), P.getBinaryPrecedence());

    BasicBlock *BB = BasicBlock::Create(*TheContext, "entry", TheFunction); // create entry BasicBlock in TheFunction parent
    Builder->SetInsertPoint(BB); // set the insert point, i.e. where the Instructions created from now on should be appended to

    // Record the function arguments in the NamedValues map
    NamedValues.clear(); // we clear the global NamedValues .. because we use a shared global variable for each function?!? :raised_eyebrow
    for(auto &Arg: TheFunction->args()) {
        // create an alloca for this variable
        AllocaInst *Alloca = CreateEntryBlockAlloca(TheFunction, Arg.getName().str());

        //Store the initial value
        Builder->CreateStore(&Arg, Alloca);
        NamedValues[std::string(Arg.getName())] = Alloca; // update the function env
    }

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

Value *VarExprAST::codegen() {
    // this is to keep previous value of Var, if we happen to shadow something
    std::vector<AllocaInst*> OldBindings; 

    Function *TheFunction = Builder->GetInsertBlock()->getParent();

    //register all variables and emit their initialization expr
    for(unsigned i = 0; i < VarNames.size(); ++i) {
        const std::string &VarName = VarNames[i].first;
        ExprAST *Init = VarNames[i].second.get(); // gets the value behind the smart pointer

        // Emit the initializer before adding the variable to scope, this prevents
        // the initializer from referencing the variable itself, and permits stuff
        // like this:
        //  var a = 1 in
        //    var a = a in ...   # refers to outer 'a'.
        Value *InitVal;
        if(Init) {
            // if init expr not null, emit code for it
            InitVal = Init->codegen();
            if (!InitVal)
                return nullptr;
        } else {
            //otherwise init with 0.0 (all vars here are float)
            InitVal = ConstantFP::get(*TheContext, APFloat(0.0)); 
        }

        // create stack variable for VarName
        AllocaInst *Alloca = CreateEntryBlockAlloca(TheFunction, VarName);
        Builder->CreateStore(InitVal, Alloca);

        // remember the old variable, so that it can be restored later
        OldBindings.push_back(NamedValues[VarName]);

        // store this binding in "env"
        NamedValues[VarName] = Alloca;
    }

    // now ready to Codegen the body 
    Value *BodyVal = Body->codegen();
    if (!BodyVal)
        return nullptr;
    // restore the previous variable bindings:
    for (unsigned i = 0; i < VarNames.size(); ++i)
        NamedValues[VarNames[i].first] = OldBindings[i];

    //  finally return the resulting block
    return BodyVal;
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
  // mem2reg pass to promote Allocas -> registers where possible
  TheFPM->addPass(PromotePass());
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




//===----------------------------------------------------------------------===//
// Top-Level parsing and IR generation
//===----------------------------------------------------------------------===//

static ExitOnError ExitOnErr;

void InitCodegen() {
    // should be called before InitJIT
      InitializeNativeTarget();
      InitializeNativeTargetAsmPrinter();
      InitializeNativeTargetAsmParser();
      
      TheJIT = ExitOnErr(KaleidoscopeJIT::Create());
      InitializeModule();
}

int EmitToFile(const char * outputFilename);

void HandleDefinition(llvm::raw_ostream &out, bool isREPL) {
  if (auto FnAST = ParseDefinition()) {
    if(auto *FnIR = FnAST->codegen()){
        out << "Read function definition:";
        FnIR->print(out);
        out << "\n";
        // out << " isREPL: " << isREPL << "\n";

        // TheModule->print(llvm::outs(), nullptr);

        if (isREPL)
        {
            ExitOnErr(TheJIT->addModule(
                ThreadSafeModule(std::move(TheModule), std::move(TheContext))));
            InitializeModule();
        }

    }
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}

void HandleExtern(llvm::raw_ostream &out) {
  if (auto ProtoAST = ParseExtern()) {
    if (auto *FnIR = ProtoAST->codegen()) {
    //   fprintf(stderr, "Read extern: ");
      FnIR->print(errs());
    //   fprintf(stderr, "\n");
    out <<  "Read extern: ";
    FnIR->print(out);
    out <<  "\n";
      FunctionProtos[ProtoAST->getName()] = std::move(ProtoAST);
    }
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}

void HandleTopLevelExpression(llvm::raw_ostream &out, bool isREPL) {
 // Evaluate a top-level expression into an anonymous function.
  if (auto FnAST = ParseTopLevelExpr()) {
    if (FnAST->codegen()) {
        if (isREPL) {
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
            // fprintf(stdout, "Evaluated to %f\n", FP());
            // fprintf(stderr, "Evaluated to %f\n", FP());
            out << FP();
            // clean up - delete the anonymous expression module from the JIT
            ExitOnErr(RT->remove());
        } else {
            // fprintf(stderr, "Read function definition:");
            // FnIR->print(errs());
            // fprintf(stderr, "\n");
        }

    }
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}


void PrintModuleErrors(llvm::raw_ostream &out) {
    // Print out all of the generated code.
    TheModule->print(out, nullptr);
}

/// This only works if the JIT code is removed, i.e. specifically the parts where we add whole 
/// module (TheModule) to the JIT and re-InitializeModule var with an empty var
/// this means that by the time we call EmitToFile, TheModule is empty
// to make it work, you want to comment this line in HandleDefinition | HandleTopLevelExpression 
//         ExitOnErr(TheJIT->addModule(
//             ThreadSafeModule(std::move(TheModule), std::move(TheContext))));
// un-comment (or call it at the end from Main)
// EmitToFile("output.o");
// comment  
//         InitializeModule();
/// really, we'd want a command line arg to decide if we start a JIT'ed REPL or AOT that takes a file in a write a file out
int EmitToFile(const char * outputFilename) {
     outs() << "About To Emit Code " << outputFilename << "\n";
 
    auto TargetTriple = sys::getDefaultTargetTriple(); // getting current machine target architecture

    // Initialize the target registry etc.
    InitializeAllTargetInfos();
    InitializeAllTargets();
    InitializeAllTargetMCs();
    InitializeAllAsmParsers();
    InitializeAllAsmPrinters();
    std::string Error;
    auto Target = TargetRegistry::lookupTarget(TargetTriple, Error);

    // Print an error and exit if we couldn't find the requested target.
    // This generally occurs if we've forgotten to initialise the
    // TargetRegistry or we have a bogus target triple.
    if (!Target) {
    errs() << Error;
        return 1;
    }

    auto CPU = "generic";
    auto Features = ""; // no additional CPU features targeted 


    TargetOptions opt;
    auto TargetMachine = Target->createTargetMachine(TargetTriple, CPU, Features, opt, Reloc::PIC_); // llvm::Reloc is  Relocation model types.

    TheModule->setDataLayout(TargetMachine->createDataLayout());
    TheModule->setTargetTriple(TargetTriple);

    TheModule->print(llvm::outs(), nullptr);

    std::error_code EC;
    raw_fd_ostream dest(outputFilename, EC, sys::fs::OF_None);
    if (EC) {
        errs() << "Could not open file: " << EC.message();
        return 1;
    }

    legacy::PassManager pass;
    auto FileType = CodeGenFileType::ObjectFile;
    if (TargetMachine->addPassesToEmitFile(pass, dest, nullptr, FileType)) {
        errs() << "TargetMachine can't emit a file of thise type";
        return 1;
    }

    pass.run(*TheModule);
    dest.flush();




    outs() << "Wrote " << outputFilename << "\n";

    return 0;

}