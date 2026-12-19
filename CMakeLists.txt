cmake_minimum_required(VERSION 3.20)
project(lang CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_compile_options(-Wall -Wextra -Wpedantic)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
  add_compile_options(-fsanitize=address,undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(langcore src/lexer/lexer.cpp src/parser/parser.cpp)
target_include_directories(langcore PUBLIC src include)

add_executable(lang src/main.cpp)
target_link_libraries(lang PRIVATE langcore)

enable_testing()
add_subdirectory(tests)