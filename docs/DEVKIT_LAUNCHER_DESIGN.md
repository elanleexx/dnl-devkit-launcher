# Diseño del launcher del DevKit (21-nov-2026)

**Objetivo:** que quien tenga el DevKit original de Dark and Light (Epic Games Launcher) y el juego final (Steam) pueda actualizar su DevKit con nuestros arreglos y con el contenido de Shard of Faith (TheShard), **generado en su propio ordenador a partir de su propia copia del juego**.

**Regla legal:** el launcher solo descarga código y datos nuestros. Nunca descarga ni reparte contenido de Snail Games: el contenido de TheShard se construye en cada equipo desde el juego del usuario. Los documentos de Snail revisados el 21-nov-2026 no permiten redistribuir sus ficheros.

## 1. Piezas

| Pieza | Qué es | Tamaño aproximado |
|---|---|---|
| `DNLDevKitLauncher.exe` | Programa con ventana (C#, .NET Framework 4, como `DNLModFixSetup.exe`). Comprueba requisitos, ejecuta la receta paso a paso, muestra el progreso, reanuda tras un fallo y deshace los cambios. | < 1 MB |
| Paquete de herramientas (`toolkit-<versión>.zip`) | Plugins compilados (`DNLReflectionPatch`, `DNLBlueprintGuard`, `DNLShardImport`), scripts de la cadena (`Tools\ShardImport`), la receta (`recipe.json`), UModel con su licencia y `DNLModFixSetup.exe`. | Unos MB |
| Manifiesto de versiones (`versions.json`) | Versión actual del paquete, dirección de descarga y SHA-256. El launcher lo consulta para actualizarse. | < 1 KB |

**Publicación:** el `versions.json` y los paquetes los publica el autor del proyecto donde decida (por ejemplo, GitHub Releases). La dirección se configura en el launcher.

## 2. Requisitos del usuario (el launcher los comprueba antes de empezar)

- Windows 10/11 de 64 bits.
- **DevKit original** de Epic: carpeta con `Engine`, `Game` y `DNLDevKit.bat`. Se comprueba que es la versión de 2018 que conocemos.
- **Dark and Light final** de Steam (build 4388726, `DNL.exe` con marca `5DC9271D`), con la carpeta `DNL\Content\TheShard` (6,3 GB).
- **Python:** no hace falta instalarlo; va incluido en el paquete (apartado 6).
- **Blender** (probado con 5.2): convierte las mallas y las animaciones con `psk2fbx.py`, y también los sonidos de OGG a WAV.
- **Espacio:** unos 30 GB de trabajo temporal y unos 7 GB que se añaden al DevKit.
- **Tiempo:** varias horas en total.
  - El grueso de la importación tardó 85 minutos aquí.
  - El blanqueo de Blueprints y mapas, los grafos y las comprobaciones llevan bastante más.

## 3. Modo de trabajo

- **Actualización en el sitio:** se modifica el DevKit del usuario.
  - Antes de cambiar o sustituir un fichero original, se copia a `<DevKit>\DNLUpdate\backup\` y se anota en un manifiesto.
  - **Deshacer** restaura esas copias y borra lo añadido.
  - Lo añadido es casi todo carpetas nuevas (`Game\Content\TheShard`, los plugins), así que deshacerlo es seguro.
- **Reanudable:** cada paso deja una marca de terminado en `<trabajo>\state.json`. Si el editor se cae o el usuario cierra el launcher, se continúa donde se quedó. Los scripts actuales ya son reanudables.
- **Registro:** un fichero por paso en `<trabajo>\logs\`, más un resumen visible en el launcher.
- **Ventanas del editor:** algunos pasos abren el editor gráfico; por ejemplo, la reconstrucción de los Blueprints de animación no funciona en modo comando. El launcher avisa de que no hay que tocar esas ventanas.

## 4. Receta (orden de los pasos)

| Fase | Pasos | Herramientas actuales |
|---|---|---|
| A. Arreglos | Cambiar `DefaultEngine.ini` (mapa de inicio) y `DefaultEditor.ini` (`SkipByteCodeSerialization=false`); instalar los plugins `DNLReflectionPatch` y `DNLBlueprintGuard`. | Copias y cambios de texto |
| B. Arte | Exportar de TheShard: texturas en PNG, PSK/PSA y sonidos OGG (UModel). Convertir a FBX (Blender + `psk2fbx.py`) y a WAV (ffmpeg). Generar la lista de trabajos. Importar en el editor con `DNLShardImport`. Corregir las mallas esqueléticas en `.pskx`. | `shard_pipeline.py`, `find_skeletal_pskx.py`, `run_import.ps1` |
| C. Materiales y efectos | Blanquear materiales; asignarlos a las mallas; partículas, cubemaps y vector fields; ajustes de las texturas; sustituir `Flare_tex_001_Mat2`. | `material_inventory.py`, `psk_slot_names.py`, `mesh_materials.py`, `make_material_jobs.py`, `particle_inventory.py`, `make_particle_jobs.py`, `make_cubemaps.py`, `texture_props.py` |
| D. Blueprints y mapas | Blanquear Blueprints, montajes, cues y los 83 mapas; segunda pasada; assets no blanqueables; precargas de los mapas; terreno de `landscape_TheShard`. | `bp_map_inventory.py`, `bp_deps.py`, `launder_set.py`, `fix_dropped.py`, `extra_assets.py`, `spawn_preloads.py`, `landscape_info.py`, `landscape_prep.py` |
| E. Grafos | Convertir los 1098 Blueprints sin lógica; reconstruir los 18 con lógica desde el bytecode; reconstruir los 36 Blueprints de animación; generar la lista protegida del plugin. | `kismet_graph.py`, `kismet_anim.py`, `kismet_animgraph.py`, `protected_bps.py` |
| F. Comprobación | Cargar todo; verificar referencias y bytecode. | `verify_all.ps1`, `check_dropped_refs.py`, `check_broken_imports.py`, `bp_bytecode_check.py`, `bp_verify_converted.py`, `kismet_animgraph_verify.py` |
| G. Opcional | Instalar el parche para jugadores. | `DNLModFixSetup.exe` |

## 5. Trabajo necesario (en orden)

1. **Rutas configurables. HECHO (21-nov-2026).**
   - **`Tools\ShardImport\dnlpaths.py`:** reúne las rutas. Se cambian con variables de entorno (`DNL_GAME_ROOT`, `DNL_DEVKIT`, `DNL_WORK`, `DNL_TOOLS`, `DNL_BLENDER`, `DNL_PROTECTED_OUT`). Sin variables usa las del equipo de desarrollo.
   - **Scripts de Python:** 34 cambiados con un conversor automático. `run_import.ps1` y `verify_all.ps1` leen `DNL_DEVKIT`, `DNL_WORK` y `DNL_TOOLS`.
   - **Copia previa** de los 44 scripts: `Staging\ShardImport_before_paths_2026-11-21`.
   - **Sin ffmpeg:**
     - los sonidos pasan por `ogg2wav_blender.py` (`shard_pipeline.ogg_to_wav`, también en `extra_assets.py`). Probado: la duración coincide exactamente con ffmpeg;
     - los PNG del terreno y los cubemaps los lee `pngread.py`, en Python puro. Probado con 37 PNG (terreno, cubemaps y texturas RGB y RGBA): bytes idénticos a ffmpeg.
   - **Comprobación:** todos compilan. `find_skeletal_pskx.py`, `bp_compare.py` y `kismet_pseudo.py` dan la misma salida antes y después; con `bp_compare`, fijando `PYTHONHASHSEED`, porque el orden de un conjunto cambia en cada ejecución.
   - **Variables de entorno:** probado que cambian todas las rutas.
2. **Receta exacta. BORRADOR HECHO (21-nov-2026):** `Tools\DNLDevKitLauncher\recipe.json`.
   - **Fuentes:** la documentación, el historial de pasadas del editor (`import_progress.txt`, unas 250 ejecuciones del 14 al 18-nov) y las 120 listas de trabajos de `Staging\ShardPipeline`.
   - **Contenido:** 34 pasos en 7 fases. 13 comprobados; 20 a revisar, porque el 14 y el 17-nov hubo repeticiones y correcciones que, con las herramientas actuales, deberían sobrar; 1 por escribir (B1, la exportación inicial con UModel, de la que solo queda el manifiesto `Extracted\_manifest\results.jsonl`).
   - **Listas:** las que no se pueden regenerar con un script (raíces de Blueprints y mapas, listas de assets extra, lotes de correcciones) se incluirán en el paquete (`{LISTS}`). Solo contienen nombres de paquetes y rutas con tokens, no contenido de Snail.
   - **`validate_recipe.py`** lo comprueba sin ejecutar nada: los scripts existen y las 15.541 filas de las 38 listas solo usan rutas que se pueden sustituir por tokens.
   - **Pendiente:** confirmarlo con la prueba de aceptación (punto 4) y escribir `extract_game.py`.
3. **Launcher. PRIMERA VERSIÓN HECHA (21-nov-2026).**
   - **`Tools\ShardImport\extract_game.py`:** exportación inicial con UModel, reanudable, con la lista `DNLDevKitLauncher\lists\extract_list.tsv` (6142 paquetes). Opciones deducidas de los ficheros del 12-nov: texturas y materiales `-dds`, mallas y animaciones `-notex`, sonidos `-sounds`. Probado con 18 paquetes: los mismos 46 ficheros y tamaños.
   - **`DNLDevKitLauncher\devkit_update.py`** (ejecutor, Python incluido): órdenes `check`, `plan`, `run [--until/--only]` y `undo`.
     - Instantánea de `Game\Config`, `Game\Plugins` y `Game\Content` antes del primer cambio.
     - Copia previa de los originales que cada paso puede tocar: `.ini`, plugins y paquetes `/Game/` de sus listas.
     - Aviso si cambia otro original. Estado reanudable y registro por paso.
     - Las listas con tokens se copian a `Staging` con las rutas del usuario.
     - Para en los pasos que aún tienen marcadores (`<…>`): E4, E5 y E7.
     - Probado en un DevKit falso: requisitos, A1–A4 y deshacer, que deja el DevKit idéntico byte a byte.
   - **`DNLDevKitLauncher\make_lists.py`:** copia a `lists\` las 30 listas de `{LISTS}` con tokens; ninguna conserva rutas absolutas.
   - **`DNLDevKitLauncher\build\DNLDevKitLauncher.exe`** (C#, .NET Framework 4): ventana con las rutas, botones Comprobar, Empezar/continuar, Detener, Deshacer, Registros y Parche para jugadores, la lista de pasos y el registro en directo.
     - Detecta el juego (Steam), el DevKit (manifiestos de Epic: encontró `D:\DarkandLightEditor`), la carpeta de trabajo (el disco con más espacio) y Blender (Program Files).
     - Guarda la configuración en `%APPDATA%\DNLDevKitLauncher\config.json`.
     - Probado: abre, detecta y lee el plan sin errores.
   - **Paquete:** `Tools\plugins\` tiene las copias de `DNLReflectionPatch` y `DNLBlueprintGuard`; el `.pdb` no hará falta.
   - **E4–E7 y F2 concretados (22-nov-2026).**
     - **Listas:** `lists\logic_bps.txt` (los 18 con lógica) y `lists\animgraph_bps.txt` (los 5 de animación con grafo propio).
     - **`kismet_graph.py`:** acepta `@lista` y tiene un modo nuevo, `specs`, que escribe la especificación de cada paquete en la ruta que espera `jobs_bpgraph_all18.tsv`.
       - Probado en una carpeta de trabajo aparte: los 18 specs salen **idénticos byte a byte** a los del 18-nov, sin firmas pendientes.
       - `sigs @logic @animgraph` da 522 firmas.
     - **E4:** vuelca todas las firmas (`jobs_funcsig_all`, 4388) y después las de los 23 Blueprints. El importador añade a `funcsig.tsv`, no lo sobrescribe.
     - **E6:** usa la lista completa de 31 hijos que escribe `kismet_anim.py`.
     - **E7:** nombra las 5 listas y borra antes `crashed.txt` (opción nueva del ejecutor, `borrar_antes`).
     - **Resultado:** el validador da 34 pasos, todos ejecutables, con 26.106 filas en 47 listas, todas con rutas sustituibles. El plan ya no tiene pasos sin definir; G1 se lanza desde la ventana.
   - **Falta:** el empaquetado (`toolkit.zip` y `versions.json`) y la prueba de aceptación.
4. **Prueba de aceptación:** copiar el DevKit original de `D:\DarkandLightEditor` a una carpeta de prueba (unos 88 GB; en C: hay 758 GB libres), ejecutar la receta completa y comparar con `C:\DNL_DevKit_Build`:
   - lista de ficheros;
   - carga de todos los assets;
   - bytecode de los Blueprints;
   - una cocción de `MyMod`.

   El DevKit original de `D:\DarkandLightEditor` no se toca nunca.
5. **Paquete y publicación:** generar `toolkit-<versión>.zip` y `versions.json`. La publicación la hace el autor.

## 6. Decisiones tomadas (21-nov-2026)

- **Python incluido en el paquete:** `python-3.13.14-embed-amd64.zip` de python.org, la misma versión que se usó en el proyecto.
  - Descargado con permiso del usuario en `Tools\third_party\python\` (10.964.839 bytes). SHA-256 `90b4e5b9898b72d744650524bff92377c367f44bd5fbd09e3148656c080ad907`, igual que el publicado en python.org. Licencia PSF incluida (`LICENSE.txt`).
  - Los scripts solo usan la biblioteca estándar.
  - El `._pth` del embeddable no añade la carpeta del script a `sys.path`. El launcher los ejecuta con `runpy` tras añadirla (comprobado con `find_skeletal_pskx.py`: mismo resultado que con el Python del sistema).
- **Sin ffmpeg:** los sonidos se convierten con el módulo `aud` de Blender (`aud.Sound(ogg).write(wav, …, FORMAT_S16, CONTAINER_WAV, CODEC_PCM)`).
  - Probado con 3 sonidos de TheShard: mismos canales y frecuencia que ffmpeg, diferencia máxima de 2 por muestra (redondeo).
  - Blender añade unos milisegundos de silencio al final; se recortan a `Sound.length` muestras.

## 7. Decisiones pendientes
- **Dónde se publican** `versions.json` y los paquetes.
- **Nombre** del launcher y del proyecto público.
- **Texto de reconocimiento:** «Dark and Light y Shard of Faith son propiedad de Snail Games USA; proyecto de la comunidad, no oficial».
