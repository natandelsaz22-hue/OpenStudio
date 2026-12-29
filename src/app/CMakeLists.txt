juce_add_gui_app(OpenStudio
    PRODUCT_NAME "OpenStudio"
    COMPANY_NAME "OpenStudio"
    VERSION "${PROJECT_VERSION}")

target_sources(OpenStudio PRIVATE
    Main.cpp
    shell/MainComponent.cpp
    shell/MainWindow.cpp
    transport/TransportBar.cpp
    playlist/AudioView.cpp)

target_link_libraries(OpenStudio PRIVATE OpenStudioEngine)
