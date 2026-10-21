# Builds libjpeg-turbo's libjpeg API as pdfkram_jpeg from the fetched sources, without SIMD.
#
# PDFium bundles its own libjpeg-turbo. Its API is renamed (chromium_jpeg_*), but a few internal
# tables aren't, and two copies of those would get mixed up at link time, so ours get renamed.

set(_jpeg_dir "${libjpeg_turbo_SOURCE_DIR}")
set(PDFKRAM_JPEG_CONFIG_DIR "${CMAKE_BINARY_DIR}/libjpeg-turbo")

# Take the source list and version from libjpeg-turbo's own CMakeLists.txt, so an update only
# needs a new URL
file(READ "${_jpeg_dir}/CMakeLists.txt" _jpeg_cmake)
string(REGEX MATCH "set\\(JPEG_SOURCES ([^)]*)\\)" _ "${_jpeg_cmake}")
string(REGEX REPLACE "[ \t\r\n]+" ";" _jpeg_sources "${CMAKE_MATCH_1}")
list(FILTER _jpeg_sources EXCLUDE REGEX "^$")
list(TRANSFORM _jpeg_sources PREPEND "${_jpeg_dir}/")
list(APPEND _jpeg_sources "${_jpeg_dir}/src/jaricom.c" "${_jpeg_dir}/src/jcarith.c" "${_jpeg_dir}/src/jdarith.c")

string(REGEX MATCH "set\\(VERSION ([0-9]+)\\.([0-9]+)\\.([0-9]+)\\)" _ "${_jpeg_cmake}")
set(VERSION "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")
math(EXPR LIBJPEG_TURBO_VERSION_NUMBER "${CMAKE_MATCH_1} * 1000000 + ${CMAKE_MATCH_2} * 1000 + ${CMAKE_MATCH_3}")

# The values libjpeg-turbo's configure step finds for MSVC on x64
set(JPEG_LIB_VERSION 62)
set(C_ARITH_CODING_SUPPORTED 1)
set(D_ARITH_CODING_SUPPORTED 1)
set(WITH_SIMD 0)
set(SIMD_ARCHITECTURE NONE)
set(BUILD "pdfkram")
set(HIDDEN "")
set(INLINE "__forceinline")
set(THREAD_LOCAL "__declspec(thread)")
set(CMAKE_PROJECT_NAME_SAVED "${CMAKE_PROJECT_NAME}")
set(CMAKE_PROJECT_NAME "libjpeg-turbo")
set(SIZE_T 8)
set(HAVE_INTRIN_H 1)
set(COPYRIGHT_YEAR "1991-2026")
configure_file("${_jpeg_dir}/src/jconfig.h.in" "${PDFKRAM_JPEG_CONFIG_DIR}/jconfig.h")
configure_file("${_jpeg_dir}/src/jconfigint.h.in" "${PDFKRAM_JPEG_CONFIG_DIR}/jconfigint.h")
configure_file("${_jpeg_dir}/src/jversion.h.in" "${PDFKRAM_JPEG_CONFIG_DIR}/jversion.h")
set(CMAKE_PROJECT_NAME "${CMAKE_PROJECT_NAME_SAVED}")

add_library(pdfkram_jpeg STATIC ${_jpeg_sources})
target_include_directories(pdfkram_jpeg SYSTEM PUBLIC "${_jpeg_dir}/src" "${PDFKRAM_JPEG_CONFIG_DIR}")
target_compile_definitions(pdfkram_jpeg PRIVATE
    _CRT_SECURE_NO_WARNINGS
    jpeg_natural_order=pdfkram_jpeg_natural_order
    jpeg_nbits_table=pdfkram_jpeg_nbits_table)
target_compile_options(pdfkram_jpeg PRIVATE /W0)
