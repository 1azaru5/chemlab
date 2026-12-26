# Engine-free chemistry library (ADR-0002). Nothing in here may depend on Godot.
file(GLOB CHEMLAB_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)

add_library(chemlab_core STATIC ${CHEMLAB_CORE_SOURCES} third_party/yyjson/yyjson.c)
target_include_directories(chemlab_core
  PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/third_party/yyjson)
target_compile_options(chemlab_core PRIVATE $<$<COMPILE_LANG_AND_ID:CXX,GNU,Clang,AppleClang>:-Wall -Wextra -Wpedantic -Wshadow>)

if(CHEMLAB_BUILD_TESTS)
  # One executable per test file, so one broken test file never blocks the others.
  add_library(chemlab_test_main OBJECT tests/doctest_main.cpp)
  target_include_directories(chemlab_test_main PUBLIC third_party/doctest)
  file(GLOB CHEMLAB_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.cpp)
  foreach(test_source IN LISTS CHEMLAB_TESTS)
    get_filename_component(test_name ${test_source} NAME_WE)
    add_executable(${test_name} ${test_source} $<TARGET_OBJECTS:chemlab_test_main>)
    target_include_directories(${test_name} PRIVATE third_party/doctest src tests)
    target_link_libraries(${test_name} PRIVATE chemlab_core)
    target_compile_definitions(${test_name} PRIVATE CHEMLAB_DATA_DIR="${CMAKE_SOURCE_DIR}/data")
    add_test(NAME ${test_name} COMMAND ${test_name})
  endforeach()
endif()
