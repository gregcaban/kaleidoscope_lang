/// ExprAST - Base class for all expression nodes.
#include <string>
#include <vector>
#include <map>
#include "lexer.h"
#include "parser.h"

class ExprAST {
    public:
        virtual ~ExprAST() = default;
};

/// NumberExprAST - Expression class for numeric literals like "1.0".
class NumberExprAST : public ExprAST {
    double Val;

    public: 
        NumberExprAST(double val): Val(val) {} // ctor initiliser list, i.e. in this setting its equivalent to this.Val = val; 
};

/// VariableExprAST - Expression class for referencing a variable, like "a".
class VariableExprAST: public ExprAST {
    std::string Name;
    public:
        VariableExprAST(const std::string &Name): Name(Name) {}
};

/// BinaryExprAST - Expression class for a binary operator.
class BinaryExprAST : public ExprAST {
    char Op;
    std::unique_ptr<ExprAST> LHS, RHS;

    public:
        BinaryExprAST(char Op, std::unique_ptr<ExprAST> LHS, std::unique_ptr<ExprAST> RHS) : Op(Op), LHS(std::move(LHS)), RHS(std::move(RHS)) {}
};

/// CallExprAST - Expression class for function calls.
class CallExprAST : public ExprAST {
    std::string Callee;
    std::vector<std::unique_ptr<ExprAST>> Args; 

    public: 
        CallExprAST(const std::string &Callee, std::vector<std::unique_ptr<ExprAST>> Args) : Callee(Callee), Args(std::move(Args)) {}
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
};


/// FunctionAST - This class represents a function definition itself.
class FunctionAST {
    std::unique_ptr<PrototypeAST> Proto;
    std::unique_ptr<ExprAST> Body;

    public:
        FunctionAST(std::unique_ptr<PrototypeAST> Proto, std::unique_ptr<ExprAST> Body): Proto(std::move(Proto)), Body(std::move(Body)) {}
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
    if (BinopPrecedence.find(CurrentToken) != BinopPrecedence.end()) return -1; // apparently that's how you check if std::map has a key. Compare results of find with end of iterator

    int TokPrec = BinopPrecedence[CurrentToken];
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
            return    LogError("unknown token when expecting a primary expression.");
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
        auto Proto = std::make_unique<PrototypeAST>("", std::vector<std::string>());
        return std::make_unique<FunctionAST>(std::move(Proto), std::move(Expr));
    }
}


//===----------------------------------------------------------------------===//
// Top-Level parsing
//===----------------------------------------------------------------------===//

static void HandleDefinition() {
  if (ParseDefinition()) {
    fprintf(stderr, "Parsed a function definition.\n");
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}

static void HandleExtern() {
  if (ParseExtern()) {
    fprintf(stderr, "Parsed an extern\n");
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}

static void HandleTopLevelExpression() {
  // Evaluate a top-level expression into an anonymous function.
  if (ParseTopLevelExpr()) {
    fprintf(stderr, "Parsed a top-level expr\n");
  } else {
    // Skip token for error recovery.
    getNextToken();
  }
}

/// top ::= definition | external | expression | ';'
void MainLoop() {
// Prime the first token.
  fprintf(stderr, "ready> ");
  getNextToken();

  while (true) {
    fprintf(stderr, "ready> ");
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
      getNextToken();
  }
}