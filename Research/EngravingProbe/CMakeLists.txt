# E10: engraving probe (Specs/E10-Engraving-Probe.md). Standalone; see README.md.
cmake_minimum_required(VERSION 3.22)
project(EngravingProbe VERSION 0.1.0 LANGUAGES C CXX OBJCXX)

set(repo "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(JUCE_SOURCE_DIR_PROBE "${repo}/.dependencies/tracktion_engine/modules/juce" CACHE PATH "JUCE checkout")
set(VEROVIO_SOURCE_DIR "${repo}/.dependencies/verovio" CACHE PATH "Verovio 6.4.1 checkout")
set(VEROVIO_LIBRARY "" CACHE FILEPATH "libverovio built from VEROVIO_SOURCE_DIR/cmake with BUILD_AS_LIBRARY=ON")
add_subdirectory("${JUCE_SOURCE_DIR_PROBE}" JUCE EXCLUDE_FROM_ALL)

juce_add_console_app(EngravingProbe)
target_sources(EngravingProbe PRIVATE EngravingProbe.mm "${repo}/Source/MusicXml.cpp" "${repo}/Source/ScoreTranscription.cpp")
target_compile_features(EngravingProbe PRIVATE cxx_std_20)
set_source_files_properties(EngravingProbe.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc) # not the JUCE modules
target_include_directories(EngravingProbe PRIVATE "${repo}/Source" "${VEROVIO_SOURCE_DIR}/tools")
target_compile_definitions(EngravingProbe PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(EngravingProbe PRIVATE juce::juce_gui_basics "${VEROVIO_LIBRARY}" "-framework CoreText")
