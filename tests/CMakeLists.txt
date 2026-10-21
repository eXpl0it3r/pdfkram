add_executable(pdfkram_tests
    AssemblerTests.cpp
    CompressorTests.cpp
    DocumentTests.cpp
    ImageTests.cpp
    LanguageTests.cpp
    StraightenTests.cpp
    PageRangesTests.cpp
    PdfiumTests.cpp
    QpdfTests.cpp
    RendererTests.cpp)
target_link_libraries(pdfkram_tests PRIVATE pdfkram_core Catch2::Catch2WithMain)
pdfkram_set_warnings(pdfkram_tests)

include(Catch)
# The labels tell PDFKram's tests from the ones qpdf registers, which need Perl: pdfkram for
# these, corpus for the ones below that need the downloaded PDFs
catch_discover_tests(pdfkram_tests PROPERTIES LABELS pdfkram)

set(PDFKRAM_CORPUS_DIR "${CMAKE_BINARY_DIR}/corpus" CACHE PATH "Where the corpus tests keep the PDFs they download")

add_executable(pdfkram_corpus_tests CorpusTests.cpp)
target_link_libraries(pdfkram_corpus_tests PRIVATE pdfkram_core Catch2::Catch2WithMain)
target_compile_definitions(pdfkram_corpus_tests PRIVATE
    PDFKRAM_EXE="$<TARGET_FILE:pdfkram>"
    PDFKRAM_CORPUS_DIR="${PDFKRAM_CORPUS_DIR}")
add_dependencies(pdfkram_corpus_tests pdfkram)
pdfkram_set_warnings(pdfkram_corpus_tests)

add_test(NAME fetch_corpus COMMAND "${CMAKE_COMMAND}" "-DCORPUS_DIR=${PDFKRAM_CORPUS_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/corpus/FetchCorpus.cmake")
set_tests_properties(fetch_corpus PROPERTIES FIXTURES_SETUP corpus LABELS corpus)
catch_discover_tests(pdfkram_corpus_tests PROPERTIES FIXTURES_REQUIRED corpus LABELS corpus)
