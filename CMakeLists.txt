cmake_minimum_required(VERSION 3.20)
project(KaleidoscopeLang LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(LLVM REQUIRED CONFIG)

llvm_map_components_to_libnames(LLVM_LIBS
    Core
    Support
    ExecutionEngine
    Interpreter
    native
    orcjit
    passes
    Target
)

enable_testing()

add_subdirectory(src)
add_subdirectory(tests)
