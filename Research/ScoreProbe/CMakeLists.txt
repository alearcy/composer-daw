# E06: display quantisation and score rendering probe (Specs/E06-Display-Quantisation-Probe.md).
set(BRAVURA_DIR "${CMAKE_SOURCE_DIR}/.dependencies/bravura" CACHE PATH "Bravura checkout (cmake/fetch-dependencies.sh)")
if(NOT EXISTS "${BRAVURA_DIR}/redist/Bravura.json" OR NOT EXISTS "${BRAVURA_DIR}/redist/otf/Bravura.otf")
    message(FATAL_ERROR "Run cmake/fetch-dependencies.sh, or set BRAVURA_DIR to a Bravura checkout.")
endif()

add_library(ScoreProbeCore STATIC ../../Source/ScoreTranscription.cpp ../../Source/ScoreLayout.cpp ScoreFixtures.cpp)
target_compile_features(ScoreProbeCore PUBLIC cxx_std_20)
target_include_directories(ScoreProbeCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/Source")
target_compile_definitions(ScoreProbeCore PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    BRAVURA_JSON="${BRAVURA_DIR}/redist/Bravura.json" BRAVURA_OTF="${BRAVURA_DIR}/redist/otf/Bravura.otf"
    FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
target_link_libraries(ScoreProbeCore PUBLIC juce::juce_audio_basics)

juce_add_gui_app(ScoreProbe PRODUCT_NAME "Clef Score Probe")
target_sources(ScoreProbe PRIVATE ScoreProbe.cpp)
target_compile_definitions(ScoreProbe PRIVATE JUCE_APPLICATION_NAME_STRING="Clef Score Probe"
    JUCE_APPLICATION_VERSION_STRING="0.1.0")
target_link_libraries(ScoreProbe PRIVATE ScoreProbeCore Composer::Style juce::juce_gui_basics)

if(BUILD_TESTING)
    add_executable(ScoreProbeTests ScoreProbeTests.cpp)
    target_link_libraries(ScoreProbeTests PRIVATE ScoreProbeCore)
    add_test(NAME ScoreProbe COMMAND ScoreProbeTests)
endif()
