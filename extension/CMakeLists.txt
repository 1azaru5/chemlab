# Thin Godot wrapper around chemlab_core. No chemistry belongs in here (ADR-0002).
set(CHEMLAB_GODOT_CPP_DIR "${CMAKE_SOURCE_DIR}/.tools/godot-cpp" CACHE PATH "Path to a godot-cpp checkout")
set(GODOTCPP_TARGET "template_release" CACHE STRING "" FORCE)
set(GODOTCPP_API_VERSION "4.8" CACHE STRING "" FORCE)
set(GODOTCPP_BUILD_PROFILE "${CMAKE_CURRENT_SOURCE_DIR}/build_profile.json" CACHE PATH "" FORCE)
# Windows has no C++ library of its own to use, so there it goes into the extension.
if(WIN32)
  set(GODOTCPP_USE_STATIC_CPP ON CACHE BOOL "" FORCE)
else()
  set(GODOTCPP_USE_STATIC_CPP OFF CACHE BOOL "" FORCE)
endif()
set(GODOTCPP_SYSTEM_HEADERS ON CACHE BOOL "" FORCE)
add_subdirectory(${CHEMLAB_GODOT_CPP_DIR} ${CMAKE_BINARY_DIR}/godot-cpp EXCLUDE_FROM_ALL)

file(GLOB CHEMLAB_EXTENSION_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_library(chemlab_extension SHARED ${CHEMLAB_EXTENSION_SOURCES})
set(CHEMLAB_GAME_DIR "${CMAKE_SOURCE_DIR}/game" CACHE PATH "Godot project that gets the extension and the data")
target_link_libraries(chemlab_extension PRIVATE chemlab_core godot::cpp)
set_target_properties(chemlab_extension PROPERTIES
  OUTPUT_NAME chemlab
  LIBRARY_OUTPUT_DIRECTORY ${CHEMLAB_GAME_DIR}/bin
  RUNTIME_OUTPUT_DIRECTORY ${CHEMLAB_GAME_DIR}/bin)

if(MINGW)
  # chemlab.gdextension names the file chemlab.dll, without "lib".
  set_target_properties(chemlab_extension PROPERTIES PREFIX "")
  target_link_options(chemlab_extension PRIVATE -s)
endif()

# For releases on Linux: needs nothing newer than glibc 2.29, and no C++ library from the system.
option(CHEMLAB_PORTABLE "Build an extension that also runs on older Linux systems" OFF)
if(CHEMLAB_PORTABLE)
  set(CHEMLAB_STATIC_CXX_DIR "${CMAKE_SOURCE_DIR}/.tools/libstdcxx-static" CACHE PATH
    "Folder with libstdc++.a, where the compiler has none of its own")
  foreach(part chemlab_core chemlab_extension)
    target_compile_options(${part} PRIVATE -ffunction-sections -fdata-sections
      -include ${CMAKE_CURRENT_SOURCE_DIR}/older_glibc.h)
  endforeach()
  target_sources(chemlab_extension PRIVATE older_glibc.c)
  set_source_files_properties(older_glibc.c PROPERTIES COMPILE_OPTIONS "-std=c17")
  target_link_directories(chemlab_extension PRIVATE ${CHEMLAB_STATIC_CXX_DIR})
  target_link_options(chemlab_extension PRIVATE -static-libstdc++ -s -Wl,--gc-sections
    -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
  set_target_properties(chemlab_extension PROPERTIES SKIP_BUILD_RPATH ON LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
endif()

# /data is the one place chemistry data is edited; the game reads a copy inside its own project.
add_custom_target(chemlab_game_data ALL
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CHEMLAB_GAME_DIR}/data
  COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different ${CMAKE_SOURCE_DIR}/data ${CHEMLAB_GAME_DIR}/data)
