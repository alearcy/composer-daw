# D120: Verovio (LGPL-3.0), the engraving engine of the printed score, from cmake/fetch-dependencies.sh. Built as a
# dynamic library, so it can be replaced as its licence asks, and shipped with its licence and the data it loads.
set(VEROVIO_DIR "${CMAKE_SOURCE_DIR}/.dependencies/verovio" CACHE PATH "Verovio checkout (cmake/fetch-dependencies.sh)")
if(NOT EXISTS "${VEROVIO_DIR}/tools/c_wrapper.h")
    message(FATAL_ERROR "Run cmake/fetch-dependencies.sh, or set VEROVIO_DIR to a Verovio checkout.")
endif()

function(clef_add_verovio)
    # Verovio's options, local to this scope. Only MusicXML input is used; NO_EDIT_SUPPORT does not compile in 6.4.1.
    set(BUILD_AS_LIBRARY ON)
    foreach(format HUMDRUM ABC PAE GABC MXL)
        set(NO_${format}_SUPPORT ON)
    endforeach()
    add_subdirectory("${VEROVIO_DIR}/cmake" "${CMAKE_BINARY_DIR}/verovio" EXCLUDE_FROM_ALL)
    # Optimised in every configuration (a Debug layout is too slow to preview), without its own warnings.
    target_compile_options(verovio PRIVATE -O2 -w)
    target_include_directories(verovio INTERFACE "${VEROVIO_DIR}/tools") # c_wrapper.h, the C interface
endfunction()
clef_add_verovio()

# What the engine loads at run time (Bravura is its glyph table, Leipzig its music font) and the licences.
set(VEROVIO_RESOURCES "${CMAKE_BINARY_DIR}/verovio-resources")
file(REMOVE_RECURSE "${VEROVIO_RESOURCES}")
file(COPY "${VEROVIO_DIR}/data/Bravura" "${VEROVIO_DIR}/data/Bravura.xml" "${VEROVIO_DIR}/data/Leipzig"
    "${VEROVIO_DIR}/data/Leipzig.xml" "${VEROVIO_DIR}/data/Leipzig.css" "${VEROVIO_DIR}/data/text"
    # The tempo's note sits in running text, which names the font by family: the app registers this file.
    "${VEROVIO_DIR}/fonts/Leipzig/Leipzig.ttf"
    "${VEROVIO_DIR}/COPYING" "${VEROVIO_DIR}/COPYING.LESSER" "${CMAKE_SOURCE_DIR}/.dependencies/bravura/redist/OFL.txt"
    DESTINATION "${VEROVIO_RESOURCES}")

# Puts the library in the bundle's Frameworks and its data in Resources/verovio.
function(clef_bundle_verovio target)
    target_link_libraries(${target} PRIVATE verovio)
    set_property(TARGET ${target} APPEND PROPERTY BUILD_RPATH "@executable_path/../Frameworks")
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_BUNDLE_CONTENT_DIR:${target}>/Frameworks"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:verovio>" "$<TARGET_BUNDLE_CONTENT_DIR:${target}>/Frameworks"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${VEROVIO_RESOURCES}" "$<TARGET_BUNDLE_CONTENT_DIR:${target}>/Resources/verovio"
        VERBATIM)
endfunction()
