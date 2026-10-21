# Leptonica and jbig2enc, for storing black and white images as JBIG2

# Leptonica only works on pixels in memory here, so none of its file format libraries are needed
set(SW_BUILD OFF CACHE BOOL "" FORCE)
set(BUILD_PROG OFF CACHE BOOL "" FORCE)
foreach(format ZLIB PNG GIF JPEG TIFF WEBP OPENJPEG)
    set(ENABLE_${format} OFF CACHE BOOL "" FORCE)
endforeach()
FetchContent_Declare(leptonica
    URL https://github.com/DanBloomberg/leptonica/releases/download/1.87.0/leptonica-1.87.0.tar.gz
    URL_HASH SHA256=c73363397f96eb1295602bf44d708a994ad42046c791bf03ea0505d829bdb6a7
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    EXCLUDE_FROM_ALL
    SYSTEM)
FetchContent_MakeAvailable(leptonica)

# jbig2enc includes <leptonica/allheaders.h>, the layout of an installed Leptonica
set(PDFKRAM_LEPTONICA_INCLUDE "${CMAKE_BINARY_DIR}/leptonica-include")
file(GLOB _leptonica_headers "${leptonica_SOURCE_DIR}/src/*.h")
file(GLOB_RECURSE _leptonica_generated "${CMAKE_BINARY_DIR}/src/endianness.h" "${leptonica_BINARY_DIR}/src/endianness.h")
file(COPY ${_leptonica_headers} ${_leptonica_generated} DESTINATION "${PDFKRAM_LEPTONICA_INCLUDE}/leptonica")

# jbig2enc's own build looks for an installed Leptonica, so its sources get a target of their own
FetchContent_Declare(jbig2enc
    URL https://github.com/agl/jbig2enc/archive/refs/tags/0.32.tar.gz
    URL_HASH SHA256=5b3b1c48617e5b1608f916a78038ea867a2c9eb20c2ff34a78a48a243f655c2a
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR "no-cmake")
FetchContent_MakeAvailable(jbig2enc)

add_library(pdfkram_jbig2enc STATIC
    "${jbig2enc_SOURCE_DIR}/src/jbig2arith.cc"
    "${jbig2enc_SOURCE_DIR}/src/jbig2comparator.cc"
    "${jbig2enc_SOURCE_DIR}/src/jbig2enc.cc"
    "${jbig2enc_SOURCE_DIR}/src/jbig2sym.cc")
target_include_directories(pdfkram_jbig2enc SYSTEM PUBLIC "${jbig2enc_SOURCE_DIR}/src" "${PDFKRAM_LEPTONICA_INCLUDE}")
target_link_libraries(pdfkram_jbig2enc PUBLIC leptonica ws2_32)
target_compile_definitions(pdfkram_jbig2enc PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX VERSION="0.32")
target_compile_options(pdfkram_jbig2enc PRIVATE /W0)

# Leptonica's own warnings aren't ours to fix
target_compile_options(leptonica PRIVATE /W0)
