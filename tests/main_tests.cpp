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
            HandleDefinition(out);
            break;
        case tok_extern:
            HandleExtern(out);
            break;
        default:
            HandleTopLevelExpression(out);
        break;
    }

    getNextToken();
   }
//   PrintModuleErrors();

}


void run_test_case(std::string input_string, std::string expected_output) {
        // fprintf(stdout, "STARTING\n");
    std::istringstream input(input_string);
    std::string output_string;

    // Create a raw_string_ostream that writes to the 'output' string
    llvm::raw_string_ostream output(output_string);

    InitLexer(&input);
    EvalOneTopLevelExpr(output);

  // Explicitly flush the output stream
    output.flush();

    ASSERT_EQ(output_string, expected_output);
}


TEST(main, basic_expr) {

    run_test_case("41+1;","Evaluated to 4.200000e+01\n" );
    run_test_case("11*2;","Evaluated to 2.200000e+01\n" );
    run_test_case("101-1;","Evaluated to 1.000000e+02\n" );
    run_test_case("2<1;","Evaluated to 0.000000e+00\n" );
    run_test_case("0<10;","Evaluated to 1.000000e+00\n" );

    // TODO - not ideal that all tests share the same static Env, so redifinign a function will throw error
    // run_test_case("def f(x) x + 1;", "Read function definition:define double @f(double %x) {\nentry:\n  %addtmp = fadd double %x, 1.000000e+00\n  ret double %addtmp\n}\n\n" );
    run_test_case("def f(x) x + 1;", "Read function definition:define double @f(double %x) {\nentry:\n  %addtmp = fadd double %x, 1.000000e+00\n  ret double %addtmp\n}\n\n" );
    run_test_case("extern sin(x);", "Read extern: declare double @sin(double)\n\n" );

}

TEST(main, functionstest) {
    run_test_case("def inc(x) x + 1;", "Read function definition:define double @inc(double %x) {\nentry:\n  %addtmp = fadd double %x, 1.000000e+00\n  ret double %addtmp\n}\n\n" );
    run_test_case("def dec(x) x -1;dec(43);", "Evaluated to 4.200000e+01\n");

}


// TEST(main, externs) {

//     run_test_case("extern sin(x);", "Read extern: declare double @sin(double)\n\n" );

// }


int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    InitParser();
    InitCodegen();
    return RUN_ALL_TESTS();
}
