#include <cstdio>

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