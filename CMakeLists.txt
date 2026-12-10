cmake_minimum_required(VERSION 3.16)
project(Findex VERSION 0.1.0 LANGUAGES CXX)

add_executable(findex src/main.cpp)
target_compile_features(findex PRIVATE cxx_std_17)
set_target_properties(findex PROPERTIES CXX_EXTENSIONS OFF)

if(MSVC)
    target_compile_options(findex PRIVATE /W4 /permissive-)
else()
    target_compile_options(findex PRIVATE -Wall -Wextra -Wpedantic)
endif()

include(CTest)
if(BUILD_TESTING)
    add_test(NAME findex_startup COMMAND findex)
    set_tests_properties(findex_startup PROPERTIES
        PASS_REGULAR_EXPRESSION "Findex 0.1.0 - local document search engine")
endif()
