cmake_minimum_required(VERSION 3.28)

if(CMAKE_VERSION VERSION_LESS 4.4)
    message(FATAL_ERROR "PDFKram needs CMake 4.4 or newer for import std, this is CMake ${CMAKE_VERSION}")
endif()
# import std hides behind a UUID in CMake 4.4, 4.5 has it without one
if(CMAKE_VERSION VERSION_LESS 4.5)
    set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
endif()

project(PDFKram VERSION 0.1.1 LANGUAGES C CXX)

if(NOT WIN32)
    message(FATAL_ERROR "PDFKram only builds on Windows")
endif()

# PDFium comes built against the static CRT, so everything in the process uses it
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

option(PDFKRAM_BUILD_TESTS "Build the PDFKram tests" ON)

add_compile_options("$<$<CONFIG:Release>:/Gw;/Gy>")
add_link_options("$<$<CONFIG:Release>:/OPT:REF;/OPT:ICF>")
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)
set(PDFKRAM_ICON "${CMAKE_CURRENT_SOURCE_DIR}/res/pdfkram.ico")
include(Notices)

# Only CMake 4.4 needs CXX_MODULE_STD. It goes on each target, since CMAKE_CXX_MODULE_STD also
# lands on CMake's own std module targets, which then depend on each other in a cycle
function(pdfkram_set_options target)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus /WX)
    set_property(TARGET ${target} PROPERTY CXX_MODULE_STD ON)
endfunction()

add_library(pdfkram_core STATIC
    src/core/Assembler.cpp
    src/core/Compressor.cpp
    src/core/Document.cpp
    src/core/Extractor.cpp
    src/core/ImageCodec.cpp
    src/core/ImagePage.cpp
    src/core/Jbig2.cpp
    src/core/Language.cpp
    src/core/PageRanges.cpp
    src/core/Pdfium.cpp
    src/core/Renderer.cpp
    src/core/Straighten.cpp
    src/core/Version.cpp)
target_include_directories(pdfkram_core PUBLIC src)
target_compile_features(pdfkram_core PUBLIC cxx_std_23)
target_link_libraries(pdfkram_core PUBLIC pdfium libqpdf pdfkram_jbig2enc windowscodecs propsys)
target_compile_definitions(pdfkram_core PRIVATE
    PDFKRAM_VERSION="${PROJECT_VERSION}"
    PDFKRAM_PDFIUM_VERSION="${PDFium_VERSION}")
pdfkram_set_options(pdfkram_core)

add_executable(pdfkram
    src/main.cpp
    src/Notices.cpp
    src/app/Settings.cpp
    "${CMAKE_BINARY_DIR}/pdfkram.rc"
    src/cli/Cli.cpp
    src/app/App.cpp
    src/app/LibraryText.cpp
    src/app/MainWindow.cpp
    res/pdfkram.manifest)
# rc doesn't report the files it reads, so a changed icon or notices file wouldn't rebuild it
set_source_files_properties("${CMAKE_BINARY_DIR}/pdfkram.rc" PROPERTIES OBJECT_DEPENDS "${PDFKRAM_ICON};${PDFKRAM_NOTICES_GZ}")
target_link_libraries(pdfkram PRIVATE pdfkram_core winui::main ZLIB::ZLIBSTATIC)
pdfkram_set_options(pdfkram)

# A zip with the exe and its notices: cmake --build --preset msvc-release --target package
install(TARGETS pdfkram RUNTIME DESTINATION .)
install(FILES README.md LICENSE "${PDFKRAM_NOTICES}" DESTINATION .)
set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_FILE_NAME "PDFKram-${PROJECT_VERSION}-win-x64")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
include(CPack)

if(PDFKRAM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
