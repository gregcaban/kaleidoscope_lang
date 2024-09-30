#include "lexer.h"
#include "parser.h"
#include "codegen.h"

#include <iomanip>
#include <gtest/gtest.h>
#include <cstdio>
#include <fstream>
#include <string>
#include <unistd.h>
#include "llvm/Support/raw_ostream.h"


void EvalOneTopLevelExpr(llvm::raw_ostream &out) {

    bool isREPL = true; // without REPL mode, we can't re-define functions which causes test failures
// Prime the first token.
  getNextToken();

   while (true) {
    // fprintf(stderr, "Got Token: %i\n", peekCurrentToken());
    switch (peekCurrentToken()) {
        case tok_eof:
            getNextToken();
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
            HandleTopLevelExpression(out, isREPL);
        break;
    }

    getNextToken();
   }
//   PrintModuleErrors();

}



std::string last_result(const std::string &input) {
        // Trim the trailing newline character, if it exists
    std::string trimmed_input = input;
    if (!trimmed_input.empty() && trimmed_input.back() == '\n') {
        trimmed_input.pop_back();  // Remove the last character if it's '\n'
    }

    // Find the last occurrence of '\n'
    std::size_t pos = trimmed_input.find_last_of('\n');

    // If a newline is found, return everything after it
    if (pos != std::string::npos) {
        return input.substr(pos + 1);  // Return everything after the last '\n'
    }

    // If no newline is found, return the entire input string (single-line input)
    return input;
}


std::string eval_expr(std::string input_string) {
        // fprintf(stdout, "STARTING\n");
    std::istringstream input(input_string);
    std::string output_string;

    // Create a raw_string_ostream that writes to the 'output' string
    llvm::raw_string_ostream output(output_string);

    InitLexer(&input);
    EvalOneTopLevelExpr(output);

  // Explicitly flush the output stream
    output.flush();

    return output_string; 
}


std::string eval_script(std::string script) {
    return last_result(eval_expr(script));
}

TEST(main, simple_expr) {

    ASSERT_EQ(eval_expr("41+1;"),"4.200000e+01" );
    ASSERT_EQ(eval_expr("11*2;"),"2.200000e+01" );
    ASSERT_EQ(eval_expr("101-1;"),"1.000000e+02" );
    ASSERT_EQ(eval_expr("2<1;"),"0.000000e+00" );
    ASSERT_EQ(eval_expr("0<10;"),"1.000000e+00" );
    ASSERT_EQ(eval_expr("var a = 32 in a;"),"3.200000e+01" );

}

TEST(main, function_defs) {
    ASSERT_EQ(eval_expr("def inc(x) x + 1;"), "Read function definition:define double @inc(double %x) {\nentry:\n  %addtmp = fadd double %x, 1.000000e+00\n  ret double %addtmp\n}\n\n" );
    // TODO - not ideal that all tests share the same static Env, so redifinign a function will throw error
    // run_test_case("def f(x) x + 1;", "Read function definition:define double @f(double %x) {\nentry:\n  %addtmp = fadd double %x, 1.000000e+00\n  ret double %addtmp\n}\n\n" );
    ASSERT_EQ(eval_expr("def f(x) x + 1;"), "Read function definition:define double @f(double %x) {\nentry:\n  %addtmp = fadd double %x, 1.000000e+00\n  ret double %addtmp\n}\n\n" );
    ASSERT_EQ(eval_expr("extern sin(x);"), "Read extern: declare double @sin(double)\n\n" );

    // rtlib.cpp is not being linked properly, so they're not available in tests 
    // ASSERT_EQ(eval_script("extern putchard(char); putchard(42);"), "*");
}


TEST(main, scripts) {
    ASSERT_EQ(eval_script("def dec(x) x -1;dec(43);"), "4.200000e+01");
    ASSERT_EQ(eval_script("extern sin(x);extern cos(x);def foo(x) sin(x)*sin(x) + cos(x)*cos(x);foo(4.0);"), "1.000000e+00");
    ASSERT_EQ(eval_script("def fact(x)  if x < 2 then 1 else x * fact(x-1);fact(6.0);"), "7.200000e+02");
    ASSERT_EQ(eval_script("def fib(x)  if x < 3 then 1 else fib(x-1)+fib(x-2);fib(10);"),  "5.500000e+01");
    // silly test to chekc if we can parse and run a for loop, but since we can't return from it, or mutate or print anything, 
    // then we can't really assert on result
    ASSERT_EQ(eval_script("def dummyloop(n) for i = 1, i < n, 1.0 in    2+2; dummyloop(5);"), "0.000000e+00");


    // ASSERT_EQ(eval_script("def binary : 1 (x y) y; def runthis(x) x = 4 : x; runthis(555);"), "4.000000e+00");

    // iterative fibonacci
//     def fibi(x)
//   var a = 1, b = 1, c in
//   (for i = 3, i < x in
//      c = a + b :
//      a = b :
//      b = c) :
//   b;
    ASSERT_EQ(eval_script(
        "def binary : 1 (x y) y; def fibi(x)  var a = 1, b = 1, c in  (for i = 3, i < x in c = a + b : a = b : b = c) :  b; fibi(10);"), 
        "5.500000e+01");

    // rtlib.cpp is not being linked properly, so they're not available in tests 
    // ASSERT_EQ(eval_script("extern putchard(char); def printstar(n) for i = 1, i < n, 1.0 in    putchard(42); printstar(5);"), "*****");
}

TEST(main, user_defined_operators) {
       ASSERT_EQ(eval_script("def binary> 10 (LHS RHS)  RHS < LHS; 54 > 1;"), "1.000000e+00");
       ASSERT_EQ(eval_script("def binary| 5 (LHS RHS) if LHS then 1 else if RHS then 1 else 0; 0 | 1;"), "1.000000e+00");
    
    //Logical unary not.
        ASSERT_EQ(eval_script("def unary!(v) if v then 0 else 1; !42;"),  "0.000000e+00");
}


int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    InitParser();
    InitCodegen();
    return RUN_ALL_TESTS();
}


// def printdensity(d) if d > 8 then  putchard(32)  else if d > 4 then  putchard(46)    else if d > 2 then    putchard(43)    else    putchard(42);