# Motor de OpenStudio: sin ventanas ni botones. La app y las pruebas lo usan igual.
add_library(OpenStudioEngine STATIC
    Effects.cpp
    EngineHost.cpp
    Instruments.cpp
    ProjectService.cpp
    SelfTest.cpp
    Session.cpp)

target_include_directories(OpenStudioEngine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Los modulos de JUCE/Tracktion se compilan una sola vez, aqui.
target_link_libraries(OpenStudioEngine
    PRIVATE
        tracktion::tracktion_engine
        tracktion::tracktion_graph
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags)

target_compile_definitions(OpenStudioEngine
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_MODAL_LOOPS_PERMITTED=1
        JUCE_STRICT_REFCOUNTEDPOINTER=1
        JUCE_ASIO=1                 # controladores ASIO (solo tiene efecto en Windows)
        OPENSTUDIO_VERSION="${PROJECT_VERSION}"
    INTERFACE
        $<TARGET_PROPERTY:OpenStudioEngine,COMPILE_DEFINITIONS>)

target_include_directories(OpenStudioEngine
    INTERFACE
        $<TARGET_PROPERTY:OpenStudioEngine,INCLUDE_DIRECTORIES>)

if(MSVC)
    target_compile_options(OpenStudioEngine PUBLIC /bigobj /utf-8)
endif()

# Solo para compilar y probar en Linux (no afecta al programa de Windows).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(OpenStudioEngine PUBLIC atomic)
endif()
