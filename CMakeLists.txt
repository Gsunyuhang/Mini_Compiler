cmake_minimum_required(VERSION 3.20)
project(mini-compiler LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(mc
  src/main.cpp
  src/token.cpp
  src/lexer.cpp
  src/ast.cpp
  src/parser.cpp
  src/type.cpp
  src/symbol.cpp
  src/sema.cpp
  src/value.cpp
  src/env.cpp
  src/interp.cpp
  src/ir.cpp
  src/irgen.cpp
  src/irinterp.cpp
  src/ssa.cpp
  src/llvmemit.cpp
  src/pass.cpp
)

target_include_directories(mc PRIVATE include)

if(MSVC)
  target_compile_options(mc PRIVATE /utf-8 /W4)
else()
  target_compile_options(mc PRIVATE -Wall -Wextra)
endif()