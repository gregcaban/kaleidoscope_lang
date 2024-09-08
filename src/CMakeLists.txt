add_executable(MainApp main.cpp lexer.cpp parser.cpp codegen.cpp rtlib.cpp)

# Link against the necessary LLVM libraries
llvm_map_components_to_libnames(LLVM_LIBS
    Core
    Support
    ExecutionEngine
    Interpreter
    native
    orcjit
    passes
)


target_link_libraries(MainApp ${LLVM_LIBS})