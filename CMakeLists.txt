cmake_minimum_required(VERSION 3.20)
project(torjoman LANGUAGES C CXX ASM)

set(TORJOMAN_MODEL "${CMAKE_SOURCE_DIR}/models/Hy-MT3-1.8B-Q4_K_M.gguf"
    CACHE FILEPATH "GGUF model to embed")
if(NOT EXISTS "${TORJOMAN_MODEL}")
  message(FATAL_ERROR "Model not found: ${TORJOMAN_MODEL}")
endif()

set(BUILD_SHARED_LIBS OFF)          # link llama.cpp into the executable
set(LLAMA_BUILD_COMMON OFF)
set(LLAMA_BUILD_TESTS OFF)
set(LLAMA_BUILD_TOOLS OFF)
set(LLAMA_BUILD_EXAMPLES OFF)
set(LLAMA_BUILD_SERVER OFF)
set(LLAMA_CURL OFF)
add_subdirectory(llama.cpp EXCLUDE_FROM_ALL)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk4 pango glib-2.0)

configure_file(src/model_blob.S.in model_blob.S @ONLY)
set_source_files_properties(${CMAKE_BINARY_DIR}/model_blob.S
    PROPERTIES OBJECT_DEPENDS "${TORJOMAN_MODEL}")

add_executable(torjoman src/main.c src/translator.c
    ${CMAKE_BINARY_DIR}/model_blob.S)
set_target_properties(torjoman PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED ON)
target_compile_options(torjoman PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wall -Wextra>)
target_link_libraries(torjoman PRIVATE llama PkgConfig::GTK)
