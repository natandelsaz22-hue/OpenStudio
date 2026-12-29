# Cómo obtener el instalador sin programar

Solo necesitas un navegador y una cuenta gratuita de GitHub. No se instala ninguna herramienta.

1. Crea la cuenta en https://github.com
2. Pulsa **+** (arriba a la derecha) > **New repository**. Nombre: `OpenStudio`.
   Elige **Public** (así la compilación es gratuita). Pulsa **Create repository**.
3. Descomprime `OpenStudio-fase1.zip` (clic derecho > Extraer todo).
4. En la página del repositorio pulsa **uploading an existing file**.
5. Abre la carpeta extraída `OpenStudio`, selecciona TODO lo de dentro (Ctrl+A) y arrástralo
   a la página. Pulsa **Commit changes**.
6. Comprueba que en la lista aparece la carpeta `.github`. Si no aparece:
   **Add file > Create new file**, escribe como nombre `.github/workflows/windows.yml`,
   abre ese archivo de tu carpeta con el Bloc de notas, copia todo, pégalo y confirma.
7. Abre la pestaña **Actions**. Verás "Instalador de Windows" en marcha. Puede tardar bastantes minutos.
8. Con la marca verde, entra en esa ejecución y, abajo, en **Artifacts**, descarga
   `OpenStudio-instalador`. Descomprime y ejecuta `OpenStudio-Setup-0.1.0.exe`.
9. Si Windows muestra "Windows protegió su PC": **Más información > Ejecutar de todas formas**.
   Ocurre porque el instalador no está firmado.

## Si sale una cruz roja
Entra en la ejecución, pulsa el paso marcado en rojo, haz una captura o copia las últimas
líneas y envíaselas a Claude. Claude te devolverá los archivos corregidos.
