# Fetch GoogleTest using FetchContent
include(FetchContent)

FetchContent_Declare(
  googletest
  URL https://github.com/google/googletest/archive/release-1.12.1.zip  # Use a stable release
)

# Download and build gtest
FetchContent_MakeAvailable(googletest)

# Add the test executable
add_executable(main_tests main_tests.cpp)

# Link Google Test libraries to the test executable
#target_link_libraries(main_tests gtest gtest_main)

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


# Link MainApp source to the tests
target_link_libraries(main_tests MainLib klRTLib ${LLVM_LIBS}  gtest gtest_main)
# Add the tests
add_test(NAME main_tests COMMAND main_tests)
