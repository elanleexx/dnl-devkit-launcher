# DNL DevKit Launcher

**Creado por / Created by: elanleexx**

Proyecto de la comunidad, **no oficial** y sin relación con Snail Games USA. *Dark and Light* y *Dark and Light: Shard of Faith* son propiedad de Snail Games USA.
Community project, **not official** and not affiliated with Snail Games USA.

[Español](#español) · [English](#english)

---

## Español

### Qué es

`DNLDevKitLauncher.exe` es un único programa para Windows que:

1. **Actualiza el DevKit original de Dark and Light** (el editor de mods de Epic Games, Unreal Engine 4.5) para que funcione con la versión final del juego de Steam (build 4388726).
2. **Genera el contenido de Shard of Faith** dentro del DevKit **a partir de la copia del juego de cada usuario**. El programa no lleva ni descarga nada del contenido de Snail Games.
3. Incluye el **parche para jugadores** (*DNL Mod Fix* / *DNL Mod Loader*), que hace que funcionen los mods de Steam Workshop con ID alto y que sus ramas salgan en el árbol tecnológico.

Interfaz en español e inglés, con progreso guardado tras cada paso, estimación de tiempo, botón **Deshacer todo** y una **guía paso a paso** dentro del programa.

### Uso

1. Descarga el ZIP (`DNLDevKitLauncher-<versión>.zip`) de la página de *Releases* y extráelo: dentro está `DNLDevKitLauncher.exe`, listo para ejecutar.
2. Necesitas:
   - el DevKit: **Dark and Light Editor**, gratis en la tienda de Epic Games;
   - Dark and Light (versión final de Steam);
   - [Blender](https://www.blender.org/);
   - unos 30 GB libres.
3. Ábrelo, elige idioma y pulsa **Guía** si es tu primera vez. Después **Comprobar** y **Empezar**. Tarda varias horas; se puede detener y continuar.

El ejecutable no está firmado: Windows SmartScreen avisará la primera vez.

### Compilar

Requisitos:
- Windows 10/11;
- Visual Studio 2022 **Community** con «Desarrollo para el escritorio con C++» (las rutas de los scripts suponen esa edición);
- Python 3 en el `PATH` (solo para los scripts de compilación);
- el DevKit instalado (solo se lee).

Pasos:

```
powershell -ExecutionPolicy Bypass -File get_third_party.ps1
build_all.cmd "<carpeta del DevKit>" 0.2
```

- `get_third_party.ps1` descarga Python embeddable de python.org y comprueba su SHA-256. UModel hay que bajarlo a mano de [gildor.org](https://www.gildor.org/en/projects/umodel) (`umodel_win32.zip` en `third_party\downloads\`); el script también lo comprueba.
- `build_all.cmd` genera las bibliotecas de importación desde los DLL del DevKit, compila el cargador, el instalador del parche, los tres plugins del editor y, por último, el launcher con todo incrustado.
- Resultado: `DNLDevKitLauncher\dist\DNLDevKitLauncher.exe`.

### Estructura

| Carpeta | Contenido |
|---|---|
| `DNLDevKitLauncher/` | Launcher (C# WinForms), receta de pasos `recipe.json`, ejecutor `devkit_update.py`, listas con tokens `lists/` |
| `ShardImport/` | Cadena de importación de Shard of Faith (Python + plugin del editor `DNLShardImport`) |
| `ReflectionPatch/` | Plugin `DNLReflectionPatch`: añade al editor las clases, propiedades, structs, enums y funciones de 2019 |
| `BlueprintGuard/` | Plugin `DNLBlueprintGuard`: evita que el editor recompile y vacíe los Blueprints sin grafos |
| `plugins/` | Descriptores y datos de los plugins tal como se instalan en el DevKit (los DLL se generan al compilar) |
| `DNLModLoader/` | Cargador de mods para el juego (`version.dll`) |
| `DNLModFixSetup/` | Instalador del parche para jugadores |
| `docs/` | Diseño del launcher |

Cada carpeta tiene su propio `README.md` con detalles. En esos documentos, `Tools\` es la raíz de este repositorio.

---

## English

### What it is

`DNLDevKitLauncher.exe` is a single Windows program that:

1. **Updates the original Dark and Light DevKit** (the Epic Games mod editor, Unreal Engine 4.5) so it works with the final Steam version of the game (build 4388726).
2. **Builds the Shard of Faith content** inside the DevKit **from each user's own copy of the game**. It ships and downloads no Snail Games content.
3. Includes the **player patch** (*DNL Mod Fix* / *DNL Mod Loader*), which makes high-ID Steam Workshop mods load and their branches show up in the tech tree.

Spanish and English interface, progress saved after every step, time estimate, **Undo all** button and a built-in **step-by-step guide**.

### Usage

1. Download the ZIP (`DNLDevKitLauncher-<version>.zip`) from the *Releases* page and extract it: `DNLDevKitLauncher.exe` is inside, ready to run.
2. You need:
   - the DevKit: **Dark and Light Editor**, free on the Epic Games store;
   - Dark and Light (final Steam version);
   - [Blender](https://www.blender.org/);
   - about 30 GB of free space.
3. Open it, choose your language and press **Guide** if it is your first time. Then **Check** and **Start**. It takes several hours; you can stop and resume.

The executable is not signed: Windows SmartScreen will warn the first time.

### Building

Requirements:
- Windows 10/11;
- Visual Studio 2022 **Community** with "Desktop development with C++" (the scripts assume that edition's paths);
- Python 3 on `PATH` (build scripts only);
- the DevKit installed (it is only read).

Steps:

```
powershell -ExecutionPolicy Bypass -File get_third_party.ps1
build_all.cmd "<DevKit folder>" 0.2
```

- `get_third_party.ps1` downloads the Python embeddable package from python.org and checks its SHA-256. UModel must be downloaded by hand from [gildor.org](https://www.gildor.org/en/projects/umodel) (`umodel_win32.zip` into `third_party\downloads\`); the script checks it too.
- `build_all.cmd` generates the import libraries from the DevKit DLLs, builds the loader, the patch installer, the three editor plugins and finally the launcher with everything embedded.
- Output: `DNLDevKitLauncher\dist\DNLDevKitLauncher.exe`.

The per-folder `README.md` files and the design document are written in Spanish.

---

## Third-party software / Software de terceros

Not stored in this repository; the release executable bundles them:
- **Python 3.13.14 embeddable** — Python Software Foundation License.
- **UE Viewer (UModel)** — Konstantin Nosov, [gildor.org](https://www.gildor.org/en/projects/umodel), license in `umodel/LICENSE.txt`.
- **Blender** is required but each user installs it.

See [NOTICE.md](NOTICE.md).

## Licencia / License

Código bajo licencia [MIT](LICENSE) © 2026 elanleexx. La licencia cubre solo el código de este repositorio, no el juego ni el DevKit, que son de sus propietarios.
Code released under the [MIT License](LICENSE) © 2026 elanleexx. It covers only the code in this repository, not the game or the DevKit, which belong to their owners.
