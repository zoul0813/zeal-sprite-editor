cmake_minimum_required(VERSION 3.19)
set(ZOS_TOOLCHAIN sdcc)
include($ENV{ZOS_PATH}/cmake/zos_init.cmake)
project(zse C)
find_program(GNU_OBJCOPY NAMES objcopy REQUIRED)
set(CMAKE_OBJCOPY ${GNU_OBJCOPY})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_SOURCE_DIR}/bin)
zos_use(zvb)
find_package(ZVB_SDK REQUIRED)
add_executable(zse src/main.c src/video.c src/document.c src/ui.c)
target_include_directories(zse PRIVATE $ENV{ZVB_SDK_PATH}/include)
target_compile_options(zse PRIVATE --opt-code-size)
target_link_libraries(zse PRIVATE zvb_gfx)
# Copy the pinned UI sources to zui/ before running the isolated ZDE build.
add_subdirectory(zui)
add_dependencies(zse zeal_ui zeal_ui_suite)
target_include_directories(zse PRIVATE zui/include)
target_link_libraries(zse PRIVATE "-k ${CMAKE_CURRENT_BINARY_DIR}/zui"
    "-l zeal_ui.lib" "-l zeal_ui_suite.lib")
set_property(TARGET zse APPEND PROPERTY LINK_DEPENDS
    "${CMAKE_CURRENT_BINARY_DIR}/zui/zeal_ui.lib"
    "${CMAKE_CURRENT_BINARY_DIR}/zui/zeal_ui_suite.lib")
zos_add_outputs(zse)
