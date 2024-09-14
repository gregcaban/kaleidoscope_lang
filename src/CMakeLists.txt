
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





add_library(MainLib lexer.cpp parser.cpp codegen.cpp)
# add_executable(MainApp main.cpp lexer.cpp parser.cpp codegen.cpp rtlib.cpp)
add_library(klRTLib rtlib.cpp) # declare rtlib as libarary so it can be linked with target_link_libraries

# INTERFACE, it means that the library is not directly needed by the target itself (in this case, my_executable), but the linking or usage requirements
target_link_libraries(MainLib klRTLib)
# if(APPLE)
#     # Use -force_load on macOS
#     target_link_libraries(MainLib INTERFACE -Wl,-force_load,klRTLib.a)
# elseif(UNIX)
#     # Use --whole-archive on Linux
#     target_link_libraries(MainLib INTERFACE -Wl,--whole-archive klRTLib -Wl,--no-whole-archive)
# endif()


add_executable(MainApp main.cpp rtlib.cpp) # without adding rtlib.cpp Runtime lib is not linked, not sure why?

target_link_libraries(MainApp MainLib ${LLVM_LIBS})



