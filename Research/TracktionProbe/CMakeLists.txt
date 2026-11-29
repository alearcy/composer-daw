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

# E02: optional ARA 2 probe. Needs the Celemony ARA SDK (ARA_API + ARA_Library); nothing else enables ARA.
set(ARA_SDK_DIR "" CACHE PATH "Path to a Celemony ARA_SDK checkout for the ARA probe")
if(ARA_SDK_DIR)
    if(NOT EXISTS "${ARA_SDK_DIR}/ARA_API/ARAInterface.h" OR NOT EXISTS "${ARA_SDK_DIR}/ARA_Library/Dispatch/ARAHostDispatch.h")
        message(FATAL_ERROR "ARA_SDK_DIR must point to an ARA_SDK checkout with the ARA_API and ARA_Library submodules")
    endif()
    juce_set_ara_sdk_path("${ARA_SDK_DIR}")
    juce_add_console_app(TracktionAraProbe PRODUCT_NAME "Composer ARA Probe")
    target_sources(TracktionAraProbe PRIVATE TracktionAraProbe.cpp)
    target_compile_features(TracktionAraProbe PRIVATE cxx_std_20)
    target_compile_definitions(TracktionAraProbe PRIVATE
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_ARA=1 TRACKTION_ENABLE_ARA=1)
    # Tracktion's ARA host includes VST3 interfaces by SDK-relative path; its example plugin window is reused.
    target_include_directories(TracktionAraProbe PRIVATE
        "${TRACKTION_ENGINE_SOURCE_DIR}/modules/juce/modules/juce_audio_processors_headless/format_types/VST3_SDK"
        "${TRACKTION_ENGINE_SOURCE_DIR}/examples/common")
    target_link_libraries(TracktionAraProbe PRIVATE
        tracktion::tracktion_core tracktion::tracktion_engine tracktion::tracktion_graph)
    if(BUILD_TESTING)
        add_test(NAME TracktionAra COMMAND TracktionAraProbe)
        # 77 = Melodyne not installed: reported as skipped, never as passed.
        set_tests_properties(TracktionAra PROPERTIES TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS needs-melodyne)
    endif()
endif()
