# Versiones fijadas (commit + huella SHA256): todas las compilaciones usan el mismo codigo.
# El commit de JUCE es el que Tracktion Engine declara como submodulo.
include(FetchContent)

FetchContent_Declare(juce
    URL      https://github.com/juce-framework/JUCE/archive/f01dd340875e9858201327f703ea0ecea26a1623.tar.gz
    URL_HASH SHA256=7c3df50d0d227775f0dbe9ce3eae1ac75360e878640db2c2ff2b23995934ea82)
FetchContent_MakeAvailable(juce)

# Solo interesan los modulos de Tracktion, no sus ejemplos ni su copia de JUCE.
# SOURCE_SUBDIR apunta a "modules" para saltar el CMakeLists raiz del repositorio.
FetchContent_Declare(tracktion_engine
    URL      https://github.com/Tracktion/tracktion_engine/archive/f222a3b23ccf4d3ffd4abe1c5eea9ae5e75b76d2.tar.gz
    URL_HASH SHA256=4b0ebc959945a42c0b362f460e45e9cbf75f9150b9b626c4aa5839589f88ba10
    SOURCE_SUBDIR modules)
FetchContent_MakeAvailable(tracktion_engine)
