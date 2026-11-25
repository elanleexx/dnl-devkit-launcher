# DNL DevKit Launcher

**Creado por elanleexx.**

`dist\DNLDevKitLauncher.exe` es un **único fichero** (unos 12 MB). Hace dos cosas:
- actualiza el DevKit original de Dark and Light con los arreglos de la comunidad;
- genera el contenido de Shard of Faith a partir de la copia del juego de cada usuario.

El diseño completo está en `Docs\DEVKIT_LAUNCHER_DESIGN.md`.

## Interfaz (0.2)

**Estilo:**
- Ventana propia sin marco, dibujada por código: azul noche, oro, esquinas doradas y títulos con letra Palatino.
- Se adapta a los ppp de la pantalla. Si no cabe, se reduce.

**Imagen de fondo:**
- Se toma de la copia del juego del propio usuario: `DNL\Content\Splash\Splash.bmp`, solo la franja de arriba, sin los logotipos de abajo.
- El programa no lleva ninguna imagen del juego.
- Sin esa imagen, dibuja un paisaje de montañas.

**Pantallas:**
1. **Idioma**, al abrirlo siempre: Español o English.
   - Con las flechas se cambia y con Intro se entra.
   - Queda elegido el último idioma usado.
   - Muestra «Creado por elanleexx».
2. **Principal**:
   - rutas, con una marca verde o roja según sean válidas;
   - botones;
   - progreso;
   - pestañas *Pasos* y *Registro*.
   - El botón *Idioma* de la barra de título vuelve a la pantalla de idioma.
3. **Créditos** (botón): elanleexx, herramientas de terceros y aviso legal.
4. **Guía paso a paso** (botón), en español e inglés, con dos pestañas:
   - *Conseguir el DevKit*: Epic Games Launcher → «Dark and Light Editor» (gratis) → instalar → juego y Blender → Comprobar y Empezar → abrirlo desde Epic sin usar «Verificar». Botón «Abrir la tienda de Epic».
   - *Parche para jugadores*: cerrar el juego → DNLModFixSetup.exe → carpeta `DNL\Binaries\Win64` → Instalar → jugar; quitarlo con «Quitar». Botón que abre el instalador.
   - Se abre sola tras elegir idioma si no se detecta el DevKit.

**Progreso:**
- Barra dorada con las fases A–F marcadas y un brillo que avanza mientras trabaja.
- Muestra:
  - el porcentaje;
  - «Paso N de 33»;
  - el tiempo transcurrido;
  - el tiempo restante;
  - la hora aproximada de fin.
- La estimación usa los minutos de cada paso de la receta. Se ajusta a la velocidad real del equipo con los pasos ya hechos; el ejecutor guarda su duración en `state.json`.
- Mientras un paso trabaja, su parte de la barra avanza con el tiempo (como mucho hasta el 95 % del paso).

**Idioma del resto del programa:**
- El ejecutor (`devkit_update.py`) escribe en el idioma elegido, que recibe por la variable `DNL_LANG`.
- Los pasos tienen `titulo_en` en `recipe.json`.
- La salida de los scripts de la cadena sigue en español.

## Qué lleva dentro

Lleva incrustado un `toolkit.zip` (`make_toolkit.py`).

Al abrirse por primera vez lo extrae en `%LOCALAPPDATA%\DNLDevKitLauncher\toolkit-<huella>`, una carpeta por versión, y borra las carpetas de versiones anteriores.

Contenido:
- scripts de la cadena (`ShardImport\*.py`, `*.ps1`) y el plugin temporal del importador (`DNLShardImport`);
- plugins que se instalan en el DevKit: `DNLReflectionPatch` y `DNLBlueprintGuard`;
- la receta (`recipe.json`), el ejecutor (`devkit_update.py`) y las listas con tokens (`lists\`);
- Python 3.13.14 embeddable (licencia PSF) y UModel 64 bits (con su licencia);
- `DNLModFixSetup.exe`, el parche para jugadores;
- `NOTICE.txt`: autor, aviso de que el proyecto no es oficial y licencias de terceros.

No contiene nada de Snail Games.

**Requisitos del usuario:**
- el DevKit original (Epic Games Launcher);
- Dark and Light final (Steam);
- Blender;
- unos 30 GB de espacio de trabajo.

## Uso

1. Abre `DNLDevKitLauncher.exe` y elige el idioma.
2. El programa detecta el juego (Steam), el DevKit (Epic), Blender y la carpeta de trabajo (el disco con más espacio). Se pueden cambiar.
3. **Comprobar** revisa los requisitos.
4. **Empezar** ejecuta la receta.
   - Guarda el progreso tras cada paso.
   - Si se detiene o se cierra, **Continuar desde …** sigue donde se quedó.
   - Dentro de un paso, lo ya hecho no se repite.
5. **Deshacer todo** devuelve el DevKit a como estaba (instantánea y copias en `<DevKit>\DNLUpdate`).

## Compilar

```
build_release.cmd 0.2
```

Este comando:
1. dibuja el icono con `make_icon.py` (`build\launcher.ico`);
2. genera `build\toolkit.zip` y `build\Version.cs` con `make_toolkit.py`;
3. compila `dist\DNLDevKitLauncher.exe`, que lleva:
   - el zip incrustado;
   - el icono;
   - la versión, y elanleexx como autor en las propiedades del fichero.

`build.cmd` compila la versión de desarrollo, que usa directamente las carpetas de este repositorio.

**Pruebas sin abrir la ventana:**
- `DNLDevKitLauncher.exe --snapshot <carpeta>` dibuja las pantallas fuera de la vista y las guarda como PNG.
- Con la variable `DNL_LAUNCHER_CONFIG=<config.json>` usa otra configuración en vez de la de `%APPDATA%`.

## Estado (24-nov-2026)

- **Ejecutable 0.2:** interfaz nueva, con idioma, créditos, barra de progreso y estimación.
  - Probado con `--snapshot` en español e inglés, con datos reales de la prueba de aceptación.
  - El ejecutor extraído pasa la comprobación de requisitos en inglés.
- **Prueba de aceptación:** parada a petición del usuario durante B3, la importación del arte.
  - Hechos y guardados: A1–A4, B1 y B2.
- **Sin firma digital:** Windows SmartScreen avisará al abrirlo.
- **Faltan:**
  - terminar la prueba de aceptación;
  - publicar el `.exe` y un `versions.json` para las actualizaciones (lo hace el autor).
