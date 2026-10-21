# Collects the licenses of everything compiled into pdfkram.exe into one text file, which the
# exe carries as a resource (shown by "pdfkram licenses" and the About dialog)

set(PDFKRAM_NOTICES "${CMAKE_BINARY_DIR}/THIRD-PARTY-NOTICES.txt")

set(_notices "Third-party notices\n===================\n\nPDFKram contains the following software, each under its own license.\n")

function(pdfkram_add_notice title)
    set(_text "")
    foreach(file IN LISTS ARGN)
        if(NOT EXISTS "${file}")
            message(FATAL_ERROR "License file ${file} is missing")
        endif()
        file(READ "${file}" _content)
        string(APPEND _text "\n${_content}\n")
    endforeach()
    set(_notices "${_notices}\n\n${title}\n------------------------------------------------------------\n${_text}" PARENT_SCOPE)
endfunction()

file(GLOB _pdfium_licenses "${PDFium_DIR}/licenses/*")
list(SORT _pdfium_licenses)
pdfkram_add_notice("PDFium ${PDFium_VERSION} (with the libraries it bundles)" ${_pdfium_licenses})
pdfkram_add_notice("qpdf" "${qpdf_SOURCE_DIR}/LICENSE.txt" "${qpdf_SOURCE_DIR}/NOTICE.md")
pdfkram_add_notice("zlib" "${zlib_SOURCE_DIR}/LICENSE")
pdfkram_add_notice("libjpeg-turbo" "${libjpeg_turbo_SOURCE_DIR}/LICENSE.md" "${libjpeg_turbo_SOURCE_DIR}/README.ijg")
pdfkram_add_notice("Leptonica" "${leptonica_SOURCE_DIR}/leptonica-license.txt")
pdfkram_add_notice("jbig2enc" "${jbig2enc_SOURCE_DIR}/COPYING")
if(LIBWINUI_DIR)
    set(_libwinui_dir "${LIBWINUI_DIR}")
else()
    set(_libwinui_dir "${libwinui_SOURCE_DIR}")
endif()
pdfkram_add_notice("libwinui" "${_libwinui_dir}/LICENSE" "${_libwinui_dir}/THIRD-PARTY-NOTICES.md")

file(WRITE "${PDFKRAM_NOTICES}.new" "${_notices}")
file(COPY_FILE "${PDFKRAM_NOTICES}.new" "${PDFKRAM_NOTICES}" ONLY_IF_DIFFERENT)
file(REMOVE "${PDFKRAM_NOTICES}.new")

# The exe holds them gzipped, about a quarter of the size
set(PDFKRAM_NOTICES_GZ "${PDFKRAM_NOTICES}.gz")
if(NOT EXISTS "${PDFKRAM_NOTICES_GZ}" OR "${PDFKRAM_NOTICES}" IS_NEWER_THAN "${PDFKRAM_NOTICES_GZ}")
    file(ARCHIVE_CREATE OUTPUT "${PDFKRAM_NOTICES_GZ}" PATHS "${PDFKRAM_NOTICES}" FORMAT raw COMPRESSION GZip COMPRESSION_LEVEL 9)
endif()

configure_file("${CMAKE_CURRENT_LIST_DIR}/../res/pdfkram.rc.in" "${CMAKE_BINARY_DIR}/pdfkram.rc" @ONLY)
