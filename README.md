# Kaleidoscope Lang

An implementation of the [LLVM Kaleidoscope tutorial](https://llvm.org/docs/tutorial/MyFirstLanguageFrontend/index.html) language, covering chapters 1-7. Kaleidoscope is a simple functional language with JIT compilation and ahead-of-time (AOT) compilation to object files.

## Language Features

- Floating-point arithmetic (`+`, `-`, `*`, `<`)
- Variables and assignment (`var x = 1 in ...`)
- Functions and recursion (`def fib(x) ...`)
- Control flow (`if/then/else`, `for/in` loops)
- Extern declarations for calling C functions (`extern sin(x)`)
- User-defined binary and unary operators with custom precedence

### Example

```
def fib(x)
  if x < 3 then
    1
  else
    fib(x-1)+fib(x-2);

fib(10)
```

## Project Structure

```
.
├── CMakeLists.txt          # Root build configuration
├── include/
│   ├── ast.h               # AST node classes (ExprAST, FunctionAST, etc.)
│   ├── lexer.h             # Lexer interface and token definitions
│   ├── parser.h            # Parser interface
│   ├── codegen.h           # Code generation interface
│   └── KaleidoscopeJIT.h   # LLVM ORC JIT wrapper
├── src/
│   ├── CMakeLists.txt      # Builds MainLib (static library) and MainApp (executable)
│   ├── lexer.cpp           # Tokenizer
│   ├── parser.cpp          # Recursive descent parser, operator precedence parsing
│   ├── codegen.cpp         # LLVM IR generation, optimization passes, object file emission
│   ├── rtlib.cpp           # Runtime library (putchard, printd)
│   └── main.cpp            # Entry point, REPL loop, CLI argument handling
├── tests/
│   ├── CMakeLists.txt      # Test configuration, fetches GoogleTest
│   └── main_tests.cpp      # Unit tests
└── examples/               # Example Kaleidoscope programs (.kl files)
```

## Building

### Prerequisites

- CMake 3.20+
- A C++17 compiler
- LLVM (installed and discoverable by CMake)

On macOS with Homebrew: `brew install llvm cmake`

### Build

```sh
mkdir build && cd build
cmake ..
make -j$(sysctl -n hw.ncpu)   # macOS
make -j$(nproc)                # Linux
```

This produces:
- `build/src/MainApp` — the Kaleidoscope compiler/REPL

### Run Tests

```sh
cd build
ctest --output-on-failure
```

## Usage

### REPL (JIT mode)

Run without arguments to start an interactive REPL. Expressions must end with `;`:

```
$ ./build/src/MainApp
ready> 2+2;
Evaluated to 4.000000e+00
ready> def square(x) x * x;
ready> square(7);
Evaluated to 4.900000e+01
ready> extern cos(x);
ready> cos(0);
Evaluated to 1.000000e+00
```

Press `Ctrl+D` to exit.

### AOT Compilation

Use `-o` to compile stdin to a native object file instead of running the JIT:

```sh
echo "def fib(x) if x < 3 then 1 else fib(x-1)+fib(x-2); fib(10)" | ./build/src/MainApp -o output.o
```

## Architecture

The compiler pipeline follows the classic frontend structure:

```
Source → Lexer → Parser → AST → LLVM IR → JIT / Object File
```

- **Lexer** (`lexer.cpp`) — Produces tokens from an input stream
- **Parser** (`parser.cpp`) — Recursive descent with operator precedence climbing for binary expressions
- **Codegen** (`codegen.cpp`) — Walks the AST to emit LLVM IR, runs optimization passes (mem2reg, instcombine, reassociate, GVN, simplifycfg)
- **JIT** (`KaleidoscopeJIT.h`) — Uses LLVM ORC to JIT-compile and execute functions on the fly
- **Runtime Library** (`rtlib.cpp`) — Provides `putchard` and `printd` as extern-callable functions
