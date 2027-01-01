# Downloads the PDFs the corpus tests run on into CORPUS_DIR, unless they are there already.
# Run as a ctest fixture: cmake -DCORPUS_DIR=<folder> -P FetchCorpus.cmake
#
# All three are NASA documents from the NASA Technical Reports Server (ntrs.nasa.gov), marked there
# as public use permitted and without third-party material. They aren't checked in but
# attached to the v0.1.0 release. NTRS is the fallback, it can be down for days.

if(NOT CORPUS_DIR)
    message(FATAL_ERROR "FetchCorpus.cmake needs -DCORPUS_DIR=<folder>")
endif()

# name, NTRS id, SHA-256
set(corpus
    # Apollo 11 lunar landing mission press kit, 1969: 254 typewritten pages scanned black and
    # white (CCITT G4) at 300 DPI, a few photos and diagrams in grayscale, some pages skewed
    "apollo-11-press-kit.pdf" 19690022248 3cce3b01294e90bedf9af742124ef657ffdf27536921ef50464cc34836526898
    # Spinoff 1999: 93 pages typeset, with nested bookmarks, links between pages and color photos
    "spinoff-1999.pdf" 20000018973 428d4fb73e3aeb296cbda4031b5f9b807ab7d109d825613524f246d08a74f088
    # Spinoff 1993: 146 pages scanned in color (JPEG) at 150 DPI, two of them empty, some skewed
    "spinoff-1993.pdf" 19940020536 c8cd7b649e75c1afcb59d229478a563b63cdcfe850e0c5cba8c549b1a66a1ef1
)

file(MAKE_DIRECTORY "${CORPUS_DIR}")
list(LENGTH corpus count)
math(EXPR last "${count} - 1")
foreach(i RANGE 0 ${last} 3)
    math(EXPR id_at "${i} + 1")
    math(EXPR hash_at "${i} + 2")
    list(GET corpus ${i} name)
    list(GET corpus ${id_at} id)
    list(GET corpus ${hash_at} hash)
    set(file "${CORPUS_DIR}/${name}")

    if(EXISTS "${file}")
        file(SHA256 "${file}" actual)
        if(actual STREQUAL hash)
            continue()
        endif()
        message(STATUS "${name} doesn't match its hash, downloading it again")
    endif()

    set(errors "")
    foreach(url IN ITEMS
            "https://github.com/eXpl0it3r/pdfkram/releases/download/v0.1.0/${name}"
            "https://ntrs.nasa.gov/api/citations/${id}/downloads/${id}.pdf")
        message(STATUS "Downloading ${url}")
        file(DOWNLOAD "${url}" "${file}.part" TLS_VERIFY ON INACTIVITY_TIMEOUT 60 STATUS status)
        list(GET status 0 code)
        list(GET status 1 error)
        if(code EQUAL 0)
            file(SHA256 "${file}.part" actual)
            if(actual STREQUAL hash)
                break()
            endif()
            set(error "the file doesn't match its hash")
        endif()
        file(REMOVE "${file}.part")
        string(APPEND errors "\n  ${url}: ${error}")
    endforeach()
    if(NOT EXISTS "${file}.part")
        message(FATAL_ERROR "Downloading ${name} failed:${errors}")
    endif()
    file(RENAME "${file}.part" "${file}")
endforeach()
