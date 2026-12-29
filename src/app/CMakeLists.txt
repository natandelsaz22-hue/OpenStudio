juce_add_gui_app(OpenStudio
    PRODUCT_NAME "OpenStudio"
    COMPANY_NAME "OpenStudio"
    VERSION "${PROJECT_VERSION}")

target_sources(OpenStudio PRIVATE
    Main.cpp
    MainWindow.cpp)

target_link_libraries(OpenStudio PRIVATE OpenStudioEngine)
