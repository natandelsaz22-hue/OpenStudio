juce_add_console_app(OpenStudioTests PRODUCT_NAME "OpenStudioTests")

target_sources(OpenStudioTests PRIVATE EngineTests.cpp)
target_link_libraries(OpenStudioTests PRIVATE OpenStudioEngine)

add_test(NAME engine COMMAND OpenStudioTests)
