if(NOT EXISTS "${TRACKTION_ENGINE_SOURCE_DIR}/modules/tracktion_engine/tracktion_engine.h")
    message(FATAL_ERROR "TRACKTION_ENGINE_SOURCE_DIR must point to a Tracktion Engine checkout")
endif()

add_subdirectory("${TRACKTION_ENGINE_SOURCE_DIR}/modules" "${CMAKE_BINARY_DIR}/TracktionModules")
juce_add_console_app(TracktionProbe PRODUCT_NAME "Composer Engine Probe")
target_sources(TracktionProbe PRIVATE TracktionProbe.cpp)
target_compile_features(TracktionProbe PRIVATE cxx_std_20)
target_compile_definitions(TracktionProbe PRIVATE
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
    TRACKTION_LOG_ENABLED=0)
target_link_libraries(TracktionProbe PRIVATE
    tracktion::tracktion_core tracktion::tracktion_engine tracktion::tracktion_graph)
if(BUILD_TESTING)
    add_test(NAME TracktionFeasibility COMMAND TracktionProbe)
    set_tests_properties(TracktionFeasibility PROPERTIES TIMEOUT 90)
endif()
