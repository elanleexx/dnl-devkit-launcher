# DNL Mod Fix (instalador para jugadores)

`build\DNLModFixSetup.exe`: un solo programa que instala, actualiza, desactiva o quita el cargador de mods (`version.dll`) en **Dark and Light** (versión final de Steam, build 4388726). Lleva el cargador incrustado.

**Idioma (español / inglés):**
- `--lang es|en` o la variable `DNL_LANG`. El DevKit Launcher le pasa su idioma con `--lang`.
- Sin eso, usa el idioma de Windows.
- El botón de abajo a la derecha («English» / «Español») cambia el idioma de la ventana en el momento.
- Al reiniciarse como administrador conserva el idioma.
- `DNLModFixSetup.exe --snapshot <carpeta>` dibuja la ventana en los dos idiomas fuera de la vista (solo lee; no instala nada).

## Qué hace

- **Busca el juego:** lee la carpeta de Steam en el registro, luego todas las bibliotecas de `libraryfolders.vdf`, y busca `appmanifest_529180.acf`. Si no lo encuentra, deja elegir la carpeta a mano.
- **Comprueba la versión:** exige el `DNL.exe` final (marca de tiempo `5DC9271D`) o, en un servidor dedicado sin `DNL.exe`, el `DNLServer.exe` final (`5DC92A95`). Con otra versión no instala nada.
- **Respeta otros programas:** si ya hay un `version.dll` que no es suyo, no lo toca.
  - Reconoce el suyo por la información de versión («DNL Mod Loader»).
  - Las versiones de prueba anteriores a la 1.0 las reconoce por el texto de su registro.
- **Necesita el juego cerrado** para instalar o quitar.
- **Desactivar** crea `DNLModLoader.disable` junto a `DNL.exe`; **Activar** lo borra.
- **Permisos:** arranca sin permisos de administrador. Si Windows no deja escribir en la carpeta del juego, ofrece reiniciarse como administrador.
- **Requisitos:** usa .NET Framework 4, que ya viene con Windows 10 y 11.

## Servidor dedicado (1.2)

- **Dónde:** también instala en la carpeta `DNL\Binaries\Win64` de un servidor dedicado que solo tiene `DNLServer.exe` (marca `5DC92A95`), por ejemplo el instalado con SteamCMD (app `630230`, que también busca solo).
- **Por línea de comandos:** `DNLModFixSetup.exe --install --game "<carpeta Win64 del servidor>"` (y `--status`, `--uninstall`).
- **Mods activos del servidor:** `ActiveMods=` en `[ServerSettings]` de `DNL\Saved\Config\WindowsServer\GameUserSettings.ini` (no el de `WindowsNoEditor`), o `?ActiveMods=` en la línea de arranque.
- **Necesita el servidor cerrado** para instalar o quitar.

## Compilar

1. `Tools\DNLModLoader\build.cmd` (el cargador, con su información de versión).
2. `Tools\DNLModFixSetup\build.cmd` (este instalador; incrusta `..\DNLModLoader\build\version.dll`).

## Probar sin ventana

```
DNLModFixSetup.exe --game "<carpeta DNL\Binaries\Win64>" --status|--install|--uninstall|--disable|--enable --out resultado.txt
```

Sin `--game`, usa el juego que encuentre en Steam.

**Pruebas del 21-nov-2026**, con una carpeta falsa en el scratchpad que contenía una copia del `DNL.exe` final. Todas correctas:
- instalar (fichero idéntico al cargador), desactivar, activar y quitar;
- `version.dll` ajeno: ni lo instala ni lo quita, y el fichero queda intacto;
- `DNL.exe` antiguo del DevKit (marca `5B3A8350`): no instala;
- carpeta sin juego;
- cargador 0.6.5 sin información de versión: lo detecta como versión anterior y lo actualiza.

Contra el juego real solo se probó `--status`, que no escribe nada: detecta la versión de prueba instalada como «versión anterior».

## Antes de publicarlo

- **Aviso de Windows:** el programa no está firmado, así que Windows SmartScreen puede avisar al abrirlo.
- **Qué publicar:** el `.exe` y unas instrucciones breves. Que lo publique el autor del proyecto en el sitio que elija.
- **Aviso en la descripción:** es un arreglo de la comunidad, no oficial y sin relación con Snail Games.

## Versión 1.4 (2-dic-2026)

- Lleva el cargador 1.4 (arreglos CF-021 y CF-016 de Community Fixes, probados por el autor en el juego). El número de la ventana sale del cargador incrustado.
- Texto de la ventana: menciona que, con el mod Community Fixes, también corrige fallos del juego.
- Comprobado: `--status` contra el juego real (solo lectura: «Installed 1.4») y `--snapshot` en los dos idiomas (el texto cabe).
- `build\DNLModFixSetup.exe`, md5 `719864ed9817112e4b3b697bc7c4f571`. El anterior quedó en `C:\DNL_CommunityFixes\backups\DNLModFixSetup_1.3_before_1.4.exe`.
- Sin publicar: ni en GitHub ni en otro sitio.

## Versión 1.6 (3-dic-2026)

- Lleva el cargador 1.6 (incluye la 1.5: alianzas, música de combate, guía de tareas y órdenes del menú; y la orden CF.OpenMenu de la tecla N de Teams). Probado por el autor en el juego.
- Comprobado: `--status` contra el juego real (solo lectura: «Installed 1.6»).
- `build\DNLModFixSetup.exe`, md5 `344a1c5bc150fea910668b3c44d7dbeb`. El anterior quedó en `C:\DNL_CommunityFixes\backups\DNLModFixSetup_1.4_before_1.6.exe`.
