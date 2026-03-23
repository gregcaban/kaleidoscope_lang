include(FetchContent)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.14.0
  GIT_SHALLOW TRUE
)

FetchContent_MakeAvailable(googletest)

add_executable(main_tests main_tests.cpp)
target_link_libraries(main_tests PRIVATE MainLib klRTLib gtest gtest_main)

add_test(NAME main_tests COMMAND main_tests)
