# For more information about using CMake with Android Studio, read the
# documentation: https://d.android.com/studio/projects/add-native-code.html

# Sets the minimum version of CMake required to build the native library.

cmake_minimum_required(VERSION 3.4.1)
set (CMAKE_CXX_STANDARD 14)

# Cover every packaged shared library, including lazy grammars. Older Android
# linkers can align LOAD segments to 16 KiB yet end RELRO on a 4 KiB boundary.
if(ANDROID AND (CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a" OR
                CMAKE_ANDROID_ARCH_ABI STREQUAL "x86_64"))
    set(CMAKE_SHARED_LINKER_FLAGS
        "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-z,max-page-size=16384 -Wl,-z,common-page-size=16384")
endif()

set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN YES)
option(MARKLINE_ENABLE_TREE_SITTER "Enable Tree-sitter code highlighting" ON)
option(MARKLINE_LAZY_GRAMMARS "Package Android grammars as on-demand shared libraries" ON)
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -ffunction-sections -fdata-sections")
set(CMAKE_CXX_FLAGS "${CMAKE_C_FLAGS}")

# Creates and names a library, sets it as either STATIC
# or SHARED, and provides the relative paths to its source code.
# You can define multiple libraries, and CMake builds them for you.
# Gradle automatically packages shared libraries with your APK.
#添加非标准的库文件搜索路径
get_filename_component(PROJECT_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../../../../.." ABSOLUTE)
set(BASE_DIR "${PROJECT_DIR}/src/base")

INCLUDE_DIRECTORIES(${BASE_DIR})

set(ROOT_DIR ${CMAKE_SOURCE_DIR})
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${GCC_COVERAGE_COMPILE_FLAGS} -Wno-c++11-narrowing -Wunknown-escape-sequence")

set(MARKLINE_PRODUCTION_MANIFEST ${PROJECT_DIR}/config/markline_production_files.txt)
configure_file(
    ${MARKLINE_PRODUCTION_MANIFEST}
    ${CMAKE_CURRENT_BINARY_DIR}/markline_production_files.txt
    COPYONLY)
file(STRINGS ${MARKLINE_PRODUCTION_MANIFEST} MARKLINE_PRODUCTION_FILES)
set(BASE_SOURCES "")
set(BASE_INCLUDES "")
set(MARKLINE_INCLUDE_DIRS ${BASE_DIR})
foreach(RELATIVE_FILE ${MARKLINE_PRODUCTION_FILES})
    set(ABSOLUTE_FILE ${PROJECT_DIR}/${RELATIVE_FILE})
    get_filename_component(FILE_DIR ${ABSOLUTE_FILE} DIRECTORY)
    list(APPEND MARKLINE_INCLUDE_DIRS ${FILE_DIR})
    if(RELATIVE_FILE MATCHES "core/text/TreeSitter")
        # Optional syntax bridges are added with their parser runtimes below.
    elseif(RELATIVE_FILE MATCHES "\\.(c|cc|cpp)$")
        list(APPEND BASE_SOURCES ${ABSOLUTE_FILE})
    elseif(RELATIVE_FILE MATCHES "\\.(h|hpp)$")
        list(APPEND BASE_INCLUDES ${ABSOLUTE_FILE})
    endif()
endforeach()
list(REMOVE_DUPLICATES MARKLINE_INCLUDE_DIRS)
include_directories(${MARKLINE_INCLUDE_DIRS})

set(HARFBUZZ_VENDOR_DIR ${BASE_DIR}/thirdparty/harfbuzz)
if(NOT EXISTS ${HARFBUZZ_VENDOR_DIR}/src/hb.h OR NOT EXISTS ${HARFBUZZ_VENDOR_DIR}/src/harfbuzz.cc)
    message(FATAL_ERROR "Markline requires the vendored HarfBuzz sources")
endif()
include_directories(${HARFBUZZ_VENDOR_DIR}/src)
list(APPEND BASE_SOURCES ${HARFBUZZ_VENDOR_DIR}/src/harfbuzz.cc)

set(FRIBIDI_VENDOR_DIR ${BASE_DIR}/thirdparty/fribidi)
if(NOT EXISTS ${FRIBIDI_VENDOR_DIR}/lib/fribidi.h OR NOT EXISTS ${FRIBIDI_VENDOR_DIR}/lib/fribidi-bidi.c)
    message(FATAL_ERROR "Markline requires the vendored FriBidi sources")
endif()
include_directories(${FRIBIDI_VENDOR_DIR}/lib)
set(MARKLINE_FRIBIDI_MANIFEST ${PROJECT_DIR}/config/markline_fribidi_files.txt)
configure_file(
    ${MARKLINE_FRIBIDI_MANIFEST}
    ${CMAKE_CURRENT_BINARY_DIR}/markline_fribidi_files.txt
    COPYONLY)
file(STRINGS ${MARKLINE_FRIBIDI_MANIFEST} FRIBIDI_FILES)
set(FRIBIDI_SOURCES "")
foreach(RELATIVE_FILE ${FRIBIDI_FILES})
    if(RELATIVE_FILE MATCHES "\\.c$")
        list(APPEND FRIBIDI_SOURCES ${PROJECT_DIR}/${RELATIVE_FILE})
    endif()
endforeach()
add_library(markline_fribidi SHARED ${FRIBIDI_SOURCES})
target_include_directories(markline_fribidi PRIVATE ${FRIBIDI_VENDOR_DIR}/lib)

set(TREE_SITTER_VENDOR_DIR ${BASE_DIR}/thirdparty/treesitter)
if(MARKLINE_ENABLE_TREE_SITTER AND EXISTS ${TREE_SITTER_VENDOR_DIR}/runtime/include/tree_sitter/api.h AND EXISTS ${TREE_SITTER_VENDOR_DIR}/json/src/parser.c)
    add_definitions(-DMARKLINE_HAS_TREE_SITTER=1)
    include_directories(${TREE_SITTER_VENDOR_DIR}/runtime/src)
    include_directories(${TREE_SITTER_VENDOR_DIR}/runtime/include)
    include_directories(${TREE_SITTER_VENDOR_DIR}/json/include)
    include_directories(${TREE_SITTER_VENDOR_DIR}/json/src)
    # lib.c includes the runtime implementation units; adding every .c again
    # would create duplicate symbols.
    list(APPEND BASE_SOURCES ${TREE_SITTER_VENDOR_DIR}/runtime/src/lib.c)
    include_directories(${TREE_SITTER_VENDOR_DIR}/c/include/tree-sitter)
    include_directories(${TREE_SITTER_VENDOR_DIR}/c/src)
    include_directories(${TREE_SITTER_VENDOR_DIR}/cpp/include/tree-sitter)
    include_directories(${TREE_SITTER_VENDOR_DIR}/cpp/src)
    include_directories(${TREE_SITTER_VENDOR_DIR}/python/include/tree-sitter)
    include_directories(${TREE_SITTER_VENDOR_DIR}/python/src)
    include_directories(${TREE_SITTER_VENDOR_DIR}/javascript/include/tree-sitter)
    include_directories(${TREE_SITTER_VENDOR_DIR}/javascript/src)
    include_directories(${TREE_SITTER_VENDOR_DIR}/typescript/include/tree-sitter)
    include_directories(${TREE_SITTER_VENDOR_DIR}/typescript/src)
    # Keep the runtime and queries in Markline. The generated parser tables are
    # independent, so plain text need not map any of the language libraries.
    foreach(LANGUAGE json javascript typescript python c cpp)
        set(GRAMMAR_DIR ${TREE_SITTER_VENDOR_DIR}/${LANGUAGE}/src)
        set(GRAMMAR_SOURCES ${GRAMMAR_DIR}/parser.c)
        if(EXISTS "${GRAMMAR_DIR}/scanner.c")
            list(APPEND GRAMMAR_SOURCES ${GRAMMAR_DIR}/scanner.c)
        endif()
        if(MARKLINE_LAZY_GRAMMARS)
            add_library(markline_ts_${LANGUAGE} SHARED ${GRAMMAR_SOURCES})
            list(APPEND MARKLINE_GRAMMAR_TARGETS markline_ts_${LANGUAGE})
        else()
            list(APPEND BASE_SOURCES ${GRAMMAR_SOURCES})
        endif()
    endforeach()
    list(APPEND BASE_SOURCES ${BASE_DIR}/core/text/TreeSitterJsonCodeBlockProvider.cpp)
    list(APPEND BASE_SOURCES ${BASE_DIR}/core/text/TreeSitterScriptCodeBlockProvider.cpp)
    list(APPEND BASE_SOURCES ${BASE_DIR}/core/text/TreeSitterPythonCodeBlockProvider.cpp)
    list(APPEND BASE_SOURCES ${BASE_DIR}/core/text/TreeSitterCCodeBlockProvider.cpp)
endif()

set(MARKLINE_ANDROID_MANIFEST ${PROJECT_DIR}/config/markline_android_native_files.txt)
configure_file(
    ${MARKLINE_ANDROID_MANIFEST}
    ${CMAKE_CURRENT_BINARY_DIR}/markline_android_native_files.txt
    COPYONLY)
file(STRINGS ${MARKLINE_ANDROID_MANIFEST} MARKLINE_ANDROID_FILES)
set(NATIVE_SOURCES "")
set(NATIVE_INCLUDES "")
set(MARKLINE_NATIVE_INCLUDE_DIRS "")
foreach(RELATIVE_FILE ${MARKLINE_ANDROID_FILES})
    set(ABSOLUTE_FILE ${PROJECT_DIR}/${RELATIVE_FILE})
    get_filename_component(FILE_DIR ${ABSOLUTE_FILE} DIRECTORY)
    list(APPEND MARKLINE_NATIVE_INCLUDE_DIRS ${FILE_DIR})
    if(RELATIVE_FILE MATCHES "\\.(c|cc|cpp)$")
        list(APPEND NATIVE_SOURCES ${ABSOLUTE_FILE})
    elseif(RELATIVE_FILE MATCHES "\\.h$")
        list(APPEND NATIVE_INCLUDES ${ABSOLUTE_FILE})
    endif()
endforeach()
list(REMOVE_DUPLICATES MARKLINE_NATIVE_INCLUDE_DIRS)
include_directories(${MARKLINE_NATIVE_INCLUDE_DIRS})

set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -g -O3 -ffunction-sections -fdata-sections")

add_library( # Sets the name of the library.
        markline

        # Sets the library as a shared library.
        SHARED

        # Provides a relative path to your source file(s).
        ${BASE_INCLUDES} ${BASE_SOURCES}
        ${NATIVE_INCLUDES} ${NATIVE_SOURCES})
target_compile_definitions(markline PRIVATE $<$<CONFIG:Debug>:DEBUG=1>)
#        ${JNI_INCLUDES} ${JNI_SOURCES})

# Searches for a specified prebuilt library and stores the path as a
# variable. Because CMake includes system libraries in the search path by
# default, you only need to specify the name of the public NDK library
# you want to add. CMake verifies that the library exists before
# completing its build.

find_library(
        jnigraphics-lib
        jnigraphics)

find_library( # Sets the name of the path variable.
        log-lib

        # Specifies the name of the NDK library that
        # you want CMake to locate.
        log)

# Specifies libraries CMake should link to your target library. You
# can link multiple libraries, such as libraries you define in this
# build script, prebuilt third-party libraries, or system libraries.

if(MARKLINE_GRAMMAR_TARGETS)
    # Build and package every grammar without an eager DT_NEEDED dependency.
    add_dependencies(markline ${MARKLINE_GRAMMAR_TARGETS})
    target_compile_definitions(markline PRIVATE MARKLINE_LAZY_GRAMMARS=1)
    target_link_libraries(markline dl)
endif()

target_link_libraries(markline markline_fribidi)

target_link_libraries(markline ${log-lib})

# The Android library is entered through JNI. Keep the separately dlopened
# grammar libraries outside this export filter.
if(ANDROID)
    set(markline_exports "${CMAKE_CURRENT_SOURCE_DIR}/markline.exports.map")
    set_property(TARGET markline APPEND PROPERTY LINK_DEPENDS "${markline_exports}")
    set_property(TARGET markline APPEND_STRING PROPERTY LINK_FLAGS
        " -Wl,--gc-sections -Wl,--version-script=\"${markline_exports}\"")
endif()
