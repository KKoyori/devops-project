cmake_minimum_required(VERSION 3.25)
project(wikimaster LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(nlohmann_json REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(HTTPLIB REQUIRED IMPORTED_TARGET cpp-httplib)

add_library(wikimaster_core STATIC
  src/wiki.cpp
)
target_include_directories(wikimaster_core PUBLIC src)
target_compile_options(wikimaster_core PUBLIC -Wall -Wextra -Wpedantic)
target_link_libraries(wikimaster_core PUBLIC
  PkgConfig::HTTPLIB
  nlohmann_json::nlohmann_json
)

include(CTest)
if(BUILD_TESTING)
  find_package(doctest REQUIRED)
  add_executable(wikimaster_tests
    tests/main.cpp
    tests/wiki_test.cpp
  )
  target_link_libraries(wikimaster_tests PRIVATE wikimaster_core doctest::doctest)
  add_test(NAME wikimaster_tests COMMAND wikimaster_tests)
endif()
