cmake_minimum_required(VERSION 3.16)
project(onekvm_container LANGUAGES CXX)

set(ONEKVM_EXTENSION_VERSION "0.0.0-dev" CACHE STRING "Extension version")
set(ONEKVM_EXTENSION_ARCH "unknown" CACHE STRING "Target architecture")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(onekvm-container src/main.cpp src/term.cpp)
target_compile_options(onekvm-container PRIVATE -Wall -Wextra -Wpedantic)

set(VERSION "${ONEKVM_EXTENSION_VERSION}")
set(ARCH "${ONEKVM_EXTENSION_ARCH}")
configure_file(manifest.json.in manifest.json @ONLY)

install(TARGETS onekvm-container RUNTIME DESTINATION bin)
install(FILES web/page.js DESTINATION web)
install(FILES web/page.js DESTINATION web RENAME manager.js)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/manifest.json" DESTINATION .)
