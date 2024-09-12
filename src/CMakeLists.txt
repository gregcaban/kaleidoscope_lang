
# Include the 'include' directory for header files
include_directories(../include)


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





add_library(MainLib lexer.cpp parser.cpp codegen.cpp rtlib.cpp)
# add_executable(MainApp main.cpp lexer.cpp parser.cpp codegen.cpp rtlib.cpp)

add_executable(MainApp main.cpp)

target_link_libraries(MainApp MainLib ${LLVM_LIBS})



