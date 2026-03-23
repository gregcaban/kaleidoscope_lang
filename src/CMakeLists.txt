add_library(MainLib lexer.cpp parser.cpp codegen.cpp)
target_include_directories(MainLib PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_include_directories(MainLib PUBLIC ${LLVM_INCLUDE_DIRS})
target_compile_definitions(MainLib PUBLIC ${LLVM_DEFINITIONS})
target_link_libraries(MainLib PUBLIC ${LLVM_LIBS})

add_library(klRTLib rtlib.cpp)

add_executable(MainApp main.cpp rtlib.cpp)
target_link_libraries(MainApp PRIVATE MainLib)
