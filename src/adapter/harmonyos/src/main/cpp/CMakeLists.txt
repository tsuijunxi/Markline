cmake_minimum_required(VERSION 3.10)
project(markline_harmony LANGUAGES C CXX)
option(MARKLINE_NODE_HOST_TEST "Verify the shared Native API subset using Node" OFF)
# The bridge uses private C++ ownership transfers in host regressions as well
# as the target runtime. Keep it linked with the same portable implementation.
set(MARKLINE_FFI_STATIC ON CACHE BOOL "Native HarmonyOS runtime" FORCE)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../../../common" "${CMAKE_CURRENT_BINARY_DIR}/common")
add_library(markline SHARED MarklineNapi.cpp CustomElementNapi.cpp)
set_target_properties(markline PROPERTIES CXX_STANDARD 14 CXX_STANDARD_REQUIRED YES
    CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN YES)
target_link_libraries(markline PRIVATE markline_ffi markline_portable)
# Older external CMake distributions have no OHOS platform module and omit ELF
# SONAMEs. Keep device dependencies independent of the build-directory layout.
if(CMAKE_SYSTEM_NAME STREQUAL "OHOS")
    set_property(TARGET markline APPEND_STRING PROPERTY LINK_FLAGS " -Wl,-soname,libmarkline.so")
endif()

if(MARKLINE_NODE_HOST_TEST)
    if(NOT MARKLINE_NODE_INCLUDE)
        message(FATAL_ERROR "Set MARKLINE_NODE_INCLUDE to the directory containing node_api.h")
    endif()
    target_include_directories(markline PRIVATE "${MARKLINE_NODE_INCLUDE}")
    target_compile_definitions(markline PRIVATE MARKLINE_NODE_HOST_TEST=1)
    set_target_properties(markline PROPERTIES PREFIX "" SUFFIX ".node")
    if(APPLE)
        target_link_libraries(markline PRIVATE "-undefined dynamic_lookup")
    endif()
else()
    target_sources(markline PRIVATE HarmonyGraphics.cpp HarmonyRenderNode.cpp)
    target_link_libraries(markline PRIVATE libace_napi.z.so libnative_drawing.so libace_ndk.z.so libimage_source.so libpixelmap.so)
endif()
