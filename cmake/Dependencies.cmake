include(FetchContent)

# Third-party code builds without our warnings and doesn't take part in "all" unless something links it
set(FETCHCONTENT_QUIET ON)

# ---------------------------------------------------------------------------
# PDFium: the static builds from eXpl0it3r/pdfium-static, /MT for release configurations and
# /MTd with iterator debugging for Debug
# ---------------------------------------------------------------------------
set(PDFKRAM_PDFIUM_RELEASE "https://github.com/eXpl0it3r/pdfium-static/releases/download/chromium%2F8125")
set(PDFKRAM_PDFIUM_URL "${PDFKRAM_PDFIUM_RELEASE}/pdfium-win-x64-static-mt.zip" CACHE STRING "URL of the release package")
set(PDFKRAM_PDFIUM_SHA256 513e47350b0819a359528ffb98ac8c907b46f86745736fb1bc74aaa47e3c6e7b CACHE STRING "SHA256 of the release package")
set(PDFKRAM_PDFIUM_DEBUG_URL "${PDFKRAM_PDFIUM_RELEASE}/pdfium-win-x64-static-mtd.zip" CACHE STRING "URL of the debug package")
set(PDFKRAM_PDFIUM_DEBUG_SHA256 7ccae3c84a529dc1f2066fafdd735dfc42f23b95801a58dcf367e9f01f33059d CACHE STRING "SHA256 of the debug package")
set(PDFKRAM_PDFIUM_ARCHIVE "" CACHE PATH "A local release package (zip or folder), used instead of the download")
set(PDFKRAM_PDFIUM_DEBUG_ARCHIVE "" CACHE PATH "A local debug package (zip or folder), used instead of the download")

# Gives the folder of a package: a local folder as it is, a local zip or the download extracted
function(pdfkram_fetch_pdfium name archive url hash out_dir)
    if(archive AND IS_DIRECTORY "${archive}")
        set(${out_dir} "${archive}" PARENT_SCOPE)
        return()
    endif()
    if(archive)
        FetchContent_Declare(${name} URL "${archive}" DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    else()
        FetchContent_Declare(${name} URL "${url}" URL_HASH SHA256=${hash} DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    endif()
    FetchContent_MakeAvailable(${name})
    set(${out_dir} "${${name}_SOURCE_DIR}" PARENT_SCOPE)
endfunction()

pdfkram_fetch_pdfium(pdfium "${PDFKRAM_PDFIUM_ARCHIVE}" "${PDFKRAM_PDFIUM_URL}" "${PDFKRAM_PDFIUM_SHA256}" PDFium_DIR)
pdfkram_fetch_pdfium(pdfium_debug "${PDFKRAM_PDFIUM_DEBUG_ARCHIVE}" "${PDFKRAM_PDFIUM_DEBUG_URL}" "${PDFKRAM_PDFIUM_DEBUG_SHA256}"
                     PDFKRAM_PDFIUM_DEBUG_DIR)

foreach(dir IN ITEMS "${PDFium_DIR}" "${PDFKRAM_PDFIUM_DEBUG_DIR}")
    if(NOT EXISTS "${dir}/lib/pdfium.lib" OR NOT EXISTS "${dir}/include/fpdfview.h")
        message(FATAL_ERROR "${dir} isn't a pdfium-static package")
    endif()
endforeach()

file(STRINGS "${PDFium_DIR}/VERSION" _pdfium_version)
string(REGEX REPLACE "[A-Z]+=" "" _pdfium_version "${_pdfium_version}")
string(REPLACE ";" "." PDFium_VERSION "${_pdfium_version}")

add_library(pdfium STATIC IMPORTED)
set_target_properties(pdfium PROPERTIES
    IMPORTED_CONFIGURATIONS "DEBUG;RELEASE"
    IMPORTED_LOCATION_RELEASE "${PDFium_DIR}/lib/pdfium.lib"
    IMPORTED_LOCATION_DEBUG "${PDFKRAM_PDFIUM_DEBUG_DIR}/lib/pdfium.lib"
    MAP_IMPORTED_CONFIG_RELWITHDEBINFO Release
    MAP_IMPORTED_CONFIG_MINSIZEREL Release
    INTERFACE_INCLUDE_DIRECTORIES "${PDFium_DIR}/include;${PDFium_DIR}/include/cpp"
    IMPORTED_LINK_INTERFACE_LANGUAGES CXX)

set(ZLIB_BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZLIB_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(ZLIB_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(zlib
    URL https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz
    URL_HASH SHA256=bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    EXCLUDE_FROM_ALL
    SYSTEM)
FetchContent_MakeAvailable(zlib)

# libjpeg-turbo refuses add_subdirectory(), so Jpeg.cmake builds it
FetchContent_Declare(libjpeg_turbo
    URL https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.2.0/libjpeg-turbo-3.2.0.tar.gz
    URL_HASH SHA256=6f30092cef9fb839779646608f4ee14ae3cbac989c47fa05e841b0841f09878e
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR "no-cmake")
FetchContent_MakeAvailable(libjpeg_turbo)
include(Jpeg)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_STATIC_LIBS ON CACHE BOOL "" FORCE)
set(BUILD_DOC OFF CACHE BOOL "" FORCE)
set(REQUIRE_CRYPTO_NATIVE ON CACHE BOOL "" FORCE)
set(USE_IMPLICIT_CRYPTO OFF CACHE BOOL "" FORCE)
set(INSTALL_CMAKE_PACKAGE OFF CACHE BOOL "" FORCE)
set(INSTALL_PKGCONFIG OFF CACHE BOOL "" FORCE)
set(INSTALL_EXAMPLES OFF CACHE BOOL "" FORCE)
# qpdf looks for zlib and libjpeg with find_path()/find_library(); filled in, it takes these as they are
set(ZLIB_H_PATH "${zlib_SOURCE_DIR};${zlib_BINARY_DIR}" CACHE STRING "" FORCE)
set(ZLIB_LIB_PATH zlibstatic CACHE STRING "" FORCE)
set(LIBJPEG_H_PATH "${libjpeg_turbo_SOURCE_DIR}/src;${PDFKRAM_JPEG_CONFIG_DIR}" CACHE STRING "" FORCE)
set(LIBJPEG_LIB_PATH pdfkram_jpeg CACHE STRING "" FORCE)
FetchContent_Declare(qpdf
    URL https://github.com/qpdf/qpdf/releases/download/v12.4.2/qpdf-12.4.2.tar.gz
    URL_HASH SHA256=8a58af5b6141319287c1883bec8bd1bd545b7567b7fc5e6ce5d25a1c85f36397
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    EXCLUDE_FROM_ALL
    SYSTEM)
FetchContent_MakeAvailable(qpdf)

include(Jbig2)

# A pinned commit of the libwinui repository, so work in progress there doesn't leak into PDFKram.
# LIBWINUI_DIR uses a checkout as it is instead.
set(LIBWINUI_REPOSITORY "https://github.com/libwinui/libwinui.git" CACHE STRING "libwinui git repository")
set(LIBWINUI_COMMIT 77bb28f4deb61c289e0299e232083ed5656d6355 CACHE STRING "libwinui commit to build")
set(LIBWINUI_DIR "" CACHE PATH "A libwinui source folder to use as it is, instead of the pinned commit")
set(LIBWINUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(LIBWINUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LIBWINUI_BUILD_MODULES ON CACHE BOOL "" FORCE)
# PDFKram imports std itself, so the winui module does the same
set(LIBWINUI_MODULE_IMPORT_STD ON CACHE STRING "" FORCE)
if(LIBWINUI_DIR)
    add_subdirectory("${LIBWINUI_DIR}" libwinui EXCLUDE_FROM_ALL SYSTEM)
else()
    FetchContent_Declare(libwinui
        GIT_REPOSITORY "${LIBWINUI_REPOSITORY}"
        GIT_TAG ${LIBWINUI_COMMIT}
        EXCLUDE_FROM_ALL
        SYSTEM)
    FetchContent_MakeAvailable(libwinui)
endif()

if(PDFKRAM_BUILD_TESTS)
    FetchContent_Declare(Catch2
        URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz
        URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        EXCLUDE_FROM_ALL
        SYSTEM)
    FetchContent_MakeAvailable(Catch2)
endif()
