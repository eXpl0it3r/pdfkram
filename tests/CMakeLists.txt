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
catch_discover_tests(pdfkram_tests)
