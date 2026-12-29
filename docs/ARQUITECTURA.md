# Arquitectura de OpenStudio

## Decisiones

| Pieza | Elección | Motivo |
|---|---|---|
| Lenguaje | C++20 | Audio en tiempo real sin pausas y acceso directo a VST3 |
| Interfaz y audio | JUCE 9 (AGPLv3) | Ventanas nativas, WASAPI/ASIO, MIDI, anfitrión VST3 |
| Motor de DAW | Tracktion Engine 3.5 (GPLv3) | Ya resuelve pistas, clips, MIDI, automatización, plugins, exportación y deshacer |
| Compilación | CMake | Estándar, sin proyectos mantenidos a mano |
| Instalador | Inno Setup | Gratuito, genera un único .exe |
| Compilar sin instalar nada | GitHub Actions | Un Windows en la nube genera el instalador |

Usar Tracktion Engine evita escribir desde cero el núcleo más delicado de un DAW.
A cambio, OpenStudio depende de su forma de organizar un proyecto.

**Licencia:** por usar JUCE y Tracktion gratis, OpenStudio se publica como código abierto
bajo AGPLv3. Puede distribuirse gratis; quien lo reciba tiene derecho al código fuente.

## Capas

    Interfaz (src/app)          ventanas y controles; no procesa audio
            |
    Motor (src/engine)          proyectos, pistas, reproducción, exportación
            |
    Tracktion Engine + JUCE     audio, MIDI, plugins, controladores

Regla: el motor no conoce la interfaz. Así se prueba sin pantalla ni tarjeta de sonido.

## Archivos actuales

    CMakeLists.txt                 proyecto principal y versión
    cmake/Dependencies.cmake       descargas fijadas y verificadas
    src/engine/EngineHost.*        arranque del motor de audio
    src/engine/ProjectService.*    crear, guardar y abrir proyectos
    src/engine/SelfTest.*          autocomprobación de extremo a extremo
    src/engine/Session.*           proyecto abierto y transporte
    src/app/shell/                 ventana, diseño, colores y diálogos
    src/app/transport/             barra de reproducción
    src/app/playlist/              vista del audio
    src/app/Main.cpp               arranque del programa y modo --self-test
    tests/EngineTests.cpp          pruebas automáticas
    installer/OpenStudio.iss       instalador
    .github/workflows/windows.yml  compilación automática

## Dónde irá cada función (todavía NO existe)

| Fase | Carpeta | Contenido | Base que se aprovecha |
|---|---|---|---|
| 3 | src/app/playlist, src/engine/recording | Pistas, grabación, edición de clips | Clips y entradas de Tracktion |
| 4 | src/app/pianoroll, src/engine/instruments | Notas MIDI, instrumentos, biblioteca | 4OSC y Sampler de Tracktion |
| 5 | src/app/mixer, src/engine/effects, src/dsp | Mixer, efectos, afinación vocal | Efectos de Tracktion; la afinación es trabajo propio |
| 6 | src/app/automation, src/engine/export | Automatización, mastering, WAV y MP3 | Curvas de Tracktion, LAME (LGPL) para MP3 |
| 7 | src/engine/plugins | Escaneo y carga de VST3 | Anfitrión de JUCE |

## Riesgos conocidos

- **Afinación vocal:** es lo más difícil. No sonará como Auto-Tune comercial desde el primer intento.
- **Latencia al grabar:** depende de la tarjeta de sonido. Se activará ASIO además de WASAPI.
- **VST3 de terceros:** un plugin defectuoso puede cerrar el programa; habrá que escanear en un proceso aparte.
- **Sonidos incluidos:** solo material con licencia libre (CC0 o propio).
- **Aviso de Windows:** el instalador no estará firmado, así que SmartScreen avisará.
