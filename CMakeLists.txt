cmake_minimum_required(VERSION 3.15)
project(DeBleed VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(DEBLEED_USE_JUCE "Build JUCE windowed GUI" ON)

if (DEBLEED_USE_JUCE)
    include(FetchContent)

    FetchContent_Declare(
        juce
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.6
    )

    FetchContent_MakeAvailable(juce)

    juce_add_gui_app(DeBleed
        PRODUCT_NAME "DeBleed"
        COMPANY_NAME "DeBleed"
    )

    target_sources(DeBleed PRIVATE
        JuceMain.cpp
        JuceMainComponent.cpp
        JuceMainComponent.h
        DeBleedProcessor.cpp
        DeBleedProcessor.h
        WavFile.cpp
        WavFile.h
    )

    target_compile_definitions(DeBleed PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
    )

    target_link_libraries(DeBleed PRIVATE
        juce::juce_gui_extra
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
    )

    set_target_properties(DeBleed PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )

else()

# Source files
set(SOURCES
    main.cpp
    DeBleedProcessor.cpp
    DeBleedGUI.cpp
    WavFile.cpp
    AudioPlayer.cpp
)

# Headers
set(HEADERS
    DeBleedProcessor.h
    DeBleedGUI.h
    WavFile.h
    AudioPlayer.h
)

# Create executable
add_executable(DeBleed ${SOURCES} ${HEADERS})

# Platform-specific settings
if(WIN32)
    target_link_libraries(DeBleed winmm)
    target_compile_definitions(DeBleed PRIVATE _WIN32)
    # Static linking for standalone executable
    target_link_options(DeBleed PRIVATE -static -static-libgcc -static-libstdc++)
endif()

# Compiler warnings
if(MSVC)
    target_compile_options(DeBleed PRIVATE /W4)
else()
    target_compile_options(DeBleed PRIVATE -Wall -Wextra -pedantic)
endif()

# Output directory
set_target_properties(DeBleed PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

endif()
