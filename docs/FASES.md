# Estado de las fases

## Fase 1: arquitectura y base (TERMINADA)
- [x] Arquitectura, motor base e instalador
- [x] Compilado, instalado y comprobado en Windows y en el PC del usuario

## Fase 2: interfaz principal y audio básico (TERMINADA)
- [x] Reproducir, pausar, parar y mover el cursor
- [x] Tempo, metrónomo, volumen general y medidor
- [x] Elegir dispositivo de salida
- [x] Nuevo, abrir, guardar y aviso de cambios sin guardar
- [x] Importar un audio y ver su forma de onda
- [x] Probado en el PC del usuario

## Fase 3: pistas, grabación y línea de tiempo (TERMINADA)
- [x] Varias pistas: nombre, silenciar, solo, volumen, añadir y quitar
- [x] Varios clips: mover, recortar, dividir, duplicar, borrar, deshacer y rehacer
- [x] Línea de tiempo con compases, zoom y ajuste al pulso
- [x] Grabar en la pista armada, con elección de entrada y monitorización
- [x] Al guardar, los audios se copian junto al proyecto
- [x] Probada en el PC del usuario

Límites de esta fase: se graba en una sola pista y una sola entrada a la vez; no hay
fundidos ni bucle; cambiar el tempo no estira el audio; la grabación arranca un cuarto de
segundo después de pulsar el botón; la latencia del micrófono depende de la tarjeta de sonido.

## Fase 4: Piano Roll, MIDI e instrumentos (TERMINADA)
- [x] Pistas de instrumento: piano eléctrico, bajo, sinte solista, colchón y batería
- [x] Clips de notas en la línea de tiempo: crear, mover, recortar, dividir y duplicar
- [x] Piano Roll: poner, mover, alargar y borrar notas; fuerza; rejilla 1/4, 1/8 y 1/16
- [x] Tocar y grabar notas con el teclado del ordenador
- [x] Probado en el PC del usuario
- [ ] Probado con un teclado MIDI físico (el código está, sin comprobar)

Límites de esta fase: los instrumentos son sintetizados (no hay sonidos grabados reales ni
biblioteca de samples o loops); se elige una nota cada vez; las notas grabadas no se ajustan
solas a la rejilla ni compensan el retardo de la tarjeta de sonido; no se importan archivos .mid.

## Fase 5: mezclador, efectos y voz (EN CURSO)
- [x] Mezclador con volumen, panorama, medidor, silenciar y solo
- [x] Efectos por pista y en la salida general: ecualizador, compresor, puerta de ruido,
      cortar graves, reverb y eco
- [x] Afinador de voz con tonalidad, escala y suavidad
- [x] Tres preajustes de voz
- [ ] Probado en el PC del usuario con su voz

Límites de esta fase: el afinador es para una sola voz (no acordes) y no suena igual que
Auto-Tune comercial; añade unos 18 ms de retardo; no se puede cambiar el orden de los
efectos; máximo 8 por canal.

## Fases 6 a 8 (sin empezar)
6. Automatización, mastering y exportación
7. VST3, optimización y pruebas
8. Instalador final (hay uno básico desde la Fase 1)
