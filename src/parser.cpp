/// ExprAST - Base class for all expression nodes.
#include <string>
#include <vector>
#include <map>
#include "lexer.h"
#include "parser.h"


#include <cassert>
#include <memory>
#include <cctype>

using namespace llvm;


/// PARSER 

/// CurrentToken/getNextToken - Provide a simple token buffer.  CurrentToken is the current
/// token the parser is looking at.  getNextToken reads another token from the
/// lexer and updates CurrentToken with its results.
static int CurrentToken;

int peekCurrentToken() {
    return CurrentToken;
}
int getNextToken() {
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
    if(BinopPrecedence.empty())
        LogError("Empty Operator Precendence Map, perhaps you need to run InitParser()?");

    int TokPrec = BinopPrecedence[CurrentToken];
    if (TokPrec <= 0)
        return -1;
    return TokPrec;

}

void InstallBinOp(char op, int precedence) {
    BinopPrecedence[op] = precedence;
}

void InitParser() {
    // Install standard binary operators
    // 1 is lowest precedence
    BinopPrecedence['='] = 2; // assignment operator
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

/// unary
///  ::= primary
///  ::= `!` unary
static std::unique_ptr<ExprAST> ParseUnary() {
    // If the current token is not an operator, it must be a primary expr.
    if(!isascii(CurrentToken) || CurrentToken == '(' || CurrentToken == ',')
        return ParsePrimary();

    // if this is a unary operator, parse it
    int Op = CurrentToken;
    getNextToken();
    if (auto Operand = ParseUnary()) // I guess they could be nested
        return std::make_unique<UnaryExprAST>(Op, std::move(Operand));

    return nullptr;
}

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

        auto RHS = ParseUnary();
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
    auto LHS = ParseUnary();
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


static std::unique_ptr<ExprAST> ParseIfExpr() {
    getNextToken(); // consume "if"
    auto Cond = ParseExpression();
    if (!Cond)
        return nullptr;
    getNextToken(); // consume "then"


    auto Then = ParseExpression();
    if (!Then)
        return nullptr;

    getNextToken(); // consume "else"
    auto Else = ParseExpression();
    if ( !Else)
        return nullptr;
    return std::make_unique<IfExprAST>(std::move(Cond), std::move(Then), std::move(Else));
}

/// forexpr ::= 'for' identifier '=' expr ',' expr (',' expr)? 'in' expression
std::unique_ptr<ExprAST> ParseForExpr() {
    getNextToken(); // consume "for"
    if(CurrentToken != tok_identifier)
        return LogError("expected identifier after `for`");

    std::string IdName = lexer_current_identifier();
    getNextToken(); // consume identifier token

           
    if(CurrentToken != '=')
        return LogError("expected `=` after identifier in for");
    getNextToken(); //consume '='

    auto Start = ParseExpression();
    if (!Start)
        return nullptr;

    if (CurrentToken != ',')
        return LogError("expected `,` after Start expression");
    getNextToken(); // consume `,`

    auto End = ParseExpression();
    if (!End)
        return nullptr;

    std::unique_ptr<ExprAST> Step = std::make_unique<NumberExprAST>(1.0);
    if(CurrentToken == ',') {
        // non-default step
        getNextToken(); // eat `,`
        Step = ParseExpression();
        if (!Step)
            return nullptr;
    }

    if (CurrentToken != tok_in)
        return LogError("expected `in` before for loop body");

    getNextToken(); //consume `in`
    auto Body = ParseExpression();
    if (!Body)
        return nullptr;
    
    return std::make_unique<ForExprAST>(IdName, std::move(Start), std::move(End), std::move(Step), std::move(Body));


}

/// varexpr ::= 'var' identifier ('=' expression )?
//                  (',' identifier ('=' expression )?)*  'in' expression
static std::unique_ptr<ExprAST> ParseVarExpr() {
    getNextToken(); // consume `var` 
    // vector to collect (name, expr) pairs
    std::vector<std::pair<std::string, std::unique_ptr<ExprAST>>> VarNames; 
    // at least one variable name is needed
    if (CurrentToken != tok_identifier)
        return LogError("expected identifier after var");
    while (true ) {
        std::string Name = lexer_current_identifier();
        getNextToken(); // consume identifier

        // read the optional initializer 
        std::unique_ptr<ExprAST> Init;
        if (CurrentToken == '=') {
            getNextToken(); // consume '='
            Init = ParseExpression();
            if (!Init) return nullptr;        
        }
        // add this var and initial value to VarNames
        VarNames.push_back(std::make_pair(Name, std::move(Init)));

        // next variable will be separated by `,`
        // otherwise it was the last one, break out of the loop
        if (CurrentToken != ',') break; 
        getNextToken(); // consume ','

        if (CurrentToken != tok_identifier)
            return LogError("expected identifier after var");
    }

    // we expect `in` to separate variables from body
    if (CurrentToken != tok_in)
        return LogError("expected 'in' keyword after var list and body");

    getNextToken(); // consume 'in'
    auto BodyExpr = ParseExpression();
    if (!BodyExpr)
        return nullptr;


    return std::make_unique<VarExprAST>(std::move(VarNames), std::move(BodyExpr));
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
        case tok_if:
            return ParseIfExpr();
        case tok_for:
            return ParseForExpr();
        case tok_var:
            return ParseVarExpr();

    }
}



/// prototype 
///  ::= id '(' id* ')'
///  ::= binary LETTER number? (id, id)
std::unique_ptr<PrototypeAST> ParsePrototype() {
    std::string FnName;
    unsigned Kind = 0; // 0=identifier, 1 = unary, 2 = binary.
    unsigned BinaryPrecedence = 30;

    switch (CurrentToken)
    {
        default:
            return LogErrorP("Expected function name in function signature (prototype)");
            break;
    
        case tok_identifier:
            FnName = lexer_current_identifier();
            Kind = 0;
            getNextToken();
            break;
        case tok_binary: 
            getNextToken(); // consume 'binary'
            if(!isascii(CurrentToken))
                return LogErrorP("Expected binary operator");
            FnName = "binary";
            FnName += (char)CurrentToken;
            Kind = 2;
            getNextToken(); // consume operator char
            // read the precedence if present 
            if (CurrentToken == tok_number) {
                if (lexer_current_double() < 1 || lexer_current_double() > 100)
                    return LogErrorP("Invalid precedence: must by be 1..100");
                BinaryPrecedence = lexer_current_double();
                getNextToken(); // consume precedence number
            }
            break;
        case tok_unary:
            getNextToken(); // consume 'unary'
            if(!isascii(CurrentToken))
                return LogErrorP("Expected unary operator");
            FnName = "unary";
            FnName += (char)CurrentToken;
            Kind = 1;
            getNextToken(); // consume operator char
            break;
    }



    if(CurrentToken != '(') 
        return LogErrorP("Expected '(' in function signature (prototype)"); 

    //parse list of argument names (a.k.a Parameters)
    std::vector<std::string> Params;
    while(getNextToken() == tok_identifier)
        Params.push_back(lexer_current_identifier());
    if(CurrentToken != ')')
        return LogErrorP("Expected ')' in function signature (prototype)");
    
    getNextToken(); // consume ')'

    return std::make_unique<PrototypeAST>(FnName, std::move(Params), Kind != 0, BinaryPrecedence);
}

/// parse function definition
/// definition :== 'def' prototype expression 
std::unique_ptr<FunctionAST> ParseDefinition() {
    getNextToken(); // consume 'def' token
    auto Proto = ParsePrototype();
    if (!Proto) return nullptr;

    if(auto BodyExpr = ParseExpression()) 
        return std::make_unique<FunctionAST>(std::move(Proto), std::move(BodyExpr));
    return nullptr;   
}

// extern defs
/// external ::= 'extern' prototype
std::unique_ptr<PrototypeAST> ParseExtern() {
    getNextToken(); // consume 'extern'
    return ParsePrototype();
}


/// toplevelexpr ::= expression
std::unique_ptr<FunctionAST> ParseTopLevelExpr() {
    if (auto Expr = ParseExpression()) {
        // make anonymous, zero argument function 
        auto Proto = std::make_unique<PrototypeAST>("__anon_expr", std::vector<std::string>());
        return std::make_unique<FunctionAST>(std::move(Proto), std::move(Expr));
    }
    return nullptr;   
}


