# DNL Mod Loader

Cargador propio para el Dark and Light final (build 4388726). Su objetivo es reparar la integración de los mods: datos generales con cualquier ID, ramas y engramas en el árbol. El motivo está en `Docs\MOD_SYSTEM_ANALYSIS.md`.

## Versión 1.0 (versión estable, instalada el 21-nov-2026; la 0.6.5 se guardó en `Staging\DNLModLoader_versions\version_0.6.5.dll`)

Es la 0.6.5 sin los diagnósticos de investigación. La 0.6.5, con todos ellos, queda en `Staging\DNLModLoader_versions\loader_0.6.5.cpp`.

**Qué hace (solo dentro de `DNL.exe` 5DC9271D, tras comprobar los bytes esperados):**
1. Cambia en memoria los formatos `%lld` → `%d` de las carpetas de mods.
2. Corrige en `LoadPackageAsync` el nombre del paquete de datos de los mods con ID alto añadidos por el cargador.
3. En `LoadGameMods`:
   - añade los mods con ID alto de `ActiveMods` que el juego descartó;
   - carga una vez por sesión los `*GameDataPlus*` de todos los mods activos.
4. En la construcción del árbol (`0x2C28C0`):
   - añade las ramas de los mods como categorías de TechGame;
   - quita las recompensas vacías y cambia los `IndexID` repetidos;
   - tras cada construcción, enlaza las recompensas con sus engramas.

**Respecto a la 0.6.5:**
- Se quitan el cambio de `FindFiles`, el diagnóstico de la interfaz de mods, los ganchos de fin de carga, `MergeModData`, `Remap_NPC` y TechMod, y la búsqueda de la tabla de nombres.
- El registro es breve.
- **Cambio de partida en la misma sesión:**
  - en las categorías de los mods, las recompensas se vuelven a enlazar tras cada construcción del árbol, porque los datos del juego pueden ser otros;
  - si cambia el `PrimalGameDataPlus` activo, las categorías de los mods pasan al nuevo. No está probado: no hay mapas con su propio Plus.

**Resultado (21-nov-2026, 20:55): funciona todo, según el usuario.**
- Categorías de los mods visibles y `UnLockTechnicIndex 802` correcto.
- Tras volver al menú y entrar otra vez sin cerrar el juego, también funciona `804`.
- Registro: una sola carga de mods en la sesión. Al volver a entrar no se llamó a `LoadGameMods` ni se reconstruyó el árbol: los datos siguen en memoria.
- Mod 3838632724 añadido, 2 categorías añadidas (total 9), 801/802 de Arcane → 1375801/1375802, 1 recompensa vacía quitada, 10 recompensas enlazadas, resultado 1.

**Límites conocidos:**
- Lee los mods de `[ServerSettings] ActiveMods` de `GameUserSettings.ini`, es decir, la partida local o un servidor propio.
- Al unirse a un servidor con otra lista de mods, no la conoce.

## Paso 1 (0.1): solo registro

- **Cómo entra:** se instala como `version.dll` junto a `DNL.exe`. Sus 17 funciones se reenvían a `C:\Windows\System32\version.dll`, así que el juego sigue funcionando igual.
- **Qué hace en `DNL.exe`:** escribe `DNL\Saved\DNLModLoader\loader.log` con la dirección del juego y dos comprobaciones de versión. No cambia nada del juego.
- **En otros procesos:** solo reenvía las funciones de `version.dll`.
- **Para desactivarlo sin borrarlo:** crear un fichero `DNLModLoader.disable` junto a `DNL.exe`.
- **Para quitarlo:** borrar `version.dll` de `DNL\Binaries\Win64`.

**Instalado** en el juego del usuario el 21-nov-2026, con su permiso: `DNL\Binaries\Win64\version.dll`, idéntico a `build\version.dll`. **Resultado (21-nov-2026, 16:52):** el registro confirma que el cargador entra en `DNL.exe` al arrancar, que es la versión analizada (marca de tiempo `5DC9271D`, comprobación de `LoadGameMods` correcta) y que convive con el `dxgi.dll` del usuario. El juego arrancó y el usuario entró en una partida local sin problemas.

## Paso 2 (0.2): registro de la carga de mods (instalado el 21-nov-2026, resultado pendiente)

La versión 0.1 se guardó en `D:\DarkandLightEditor\Staging\DNLModLoader_versions\version_0.1.dll`.

**Resultado del 21-nov-2026, 17:09:** el juego arrancó y el usuario entró en el mundo, pero el gancho **no se instaló**. Al arrancar coincidía la comprobación de `0x4E55AA`, pero no las del prólogo de `0x4E4560` ni la de `0x690087`, aunque en el fichero esos bytes son los esperados. El cargador se detuvo por seguridad, como estaba previsto.

**Causa encontrada (21-nov-2026):** las direcciones de la 0.2 y la 0.2.1 salieron por error del `DNL.exe` antiguo que trae el DevKit (`C:\DNL_DevKit_Build\Game\Binaries\Win64\DNL.exe`, 54 MB), no del juego final (59 MB). En el juego final, `LoadGameMods` empieza en `0x4E5010` y es virtual: su entrada está en `0x2EC4E70`.

**Versión 0.2.2 (instalada el 21-nov-2026; la 0.2.1 se guardó en `Staging\DNLModLoader_versions\version_0.2.1.dll`):** cambia solo ese puntero de la tabla virtual, sin modificar el código del juego, tras comprobar el prólogo y que el puntero apunta a `LoadGameMods`. Anota los ID de la lista de mods y las listas de `PrimalGameData` (+0x28) y `PrimalGameDataOverride` (+0x30) antes y después de cada carga.

**Resultado de la 0.2.2 (21-nov-2026, 17:17), primera lectura real:**
- **Tus mods activos** eran `3838632724` (`MyMod`) y `1403344375` (Arcane Magic).
- **`LoadGameMods` se llamó una vez y recibió solo Arcane Magic.** El mod con ID alto se queda fuera **antes** de llegar a la carga.
- **La fusión de Arcane Magic sí funciona:** al terminar existe `PrimalGameDataOverride` (+0x30), que antes estaba vacío, con dos listas nuevas:
  - `0xF00`: 14 elementos, los 14 engramas de `AdditionalEngramBlueprintClasses`;
  - `0x3BA8`: 1 elemento, el banco de Arcane Magic en `AdditionalStructuresToPlace`.
- **Conclusión:** los mods con ID bajo cargan y fusionan sus datos. Sus engramas no se ven porque el árbol tecnológico solo usa `PrimalGameDataPlus` del mapa. Los mods con ID alto ni siquiera llegan a `LoadGameMods`.

## Paso 3 (0.3): mods con ID alto (instalado el 21-nov-2026; la 0.2.2 se guardó en `Staging\DNLModLoader_versions\version_0.2.2.dll`)

- **Qué hace:** en cada llamada a `LoadGameMods` lee `ActiveMods` de `GameUserSettings.ini`. Para cada ID entre 2^31 y 2^32 que no esté en la lista del juego y tenga `Content\Mods\<ID con signo>\modmeta.info`, lo añade.
- **Cómo lo añade:** pasa a la función original una lista propia con la del juego copiada y los mods añadidos. Cada elemento nuevo ocupa 0x30 bytes y lleva solo el ID, extendido con signo, de modo que `%lld` da la carpeta negativa. La lista del juego no se toca.
- **Enlace retirado:** el enlace `Mods\3838632724` de las pruebas anteriores ya no está, para que la prueba dependa solo del cargador.

**Resultado de la 0.3 (21-nov-2026, 17:25):** el mod `3838632724` se añadió a la lista (ID `-456334572`), pero `LoadGameMods` devolvió 0 y no fusionó nada suyo. Arcane Magic sí se fusionó. Motivo, según el código del juego:
- Para cada mod, la función pregunta su estado a la interfaz en línea (`vfunc +0x50`).
- Si Steam lo conoce, busca en la lista de mods instalados el nombre de sus datos generales (clave `PrimalGameData` de modmeta).
- Si no lo conoce (estado 0), solo busca un fichero `*PrimalGameData*` en la carpeta. El fichero de `MyMod` se llama `MyMod_GameData_BP`, así que no lo encuentra.

## Paso 3b (0.4): ID real y formato de carpeta (instalado el 21-nov-2026; la 0.3 se guardó en `Staging\DNLModLoader_versions\version_0.3.dll`)

- **ID:** los mods añadidos llevan su ID real, para que Steam los reconozca.
- **Carpeta:** se cambian en memoria los cuatro textos `%s/Mods/%lld` y `/Game/Mods/%lld` (RVA `0x28C53E8`, `0x28C5418`, `0x28C5438` y `0x28C5320`, que solo usa `LoadGameMods`) por `%d`. Para ID bajos el resultado es idéntico; para los altos da la carpeta negativa real.
- **Seguridad:** solo se cambian si los cuatro textos coinciden exactamente.
- **Registro compartido:** se puede leer con el juego abierto.

**Resultado de la 0.4 (21-nov-2026, 17:31):** los formatos se cambiaron y el mod se pasó con su ID real (`3838632724`), pero `LoadGameMods` volvió a devolver 0 sin fusionar nada suyo.

**Resultado de la 0.4.1 (21-nov-2026, 17:35):** se repite el resultado 0. El diagnóstico falló, aunque se capturó el error sin afectar al juego: le pasaba a `IOnlineSubsystem::Get` la dirección del FName, y el juego lo pasa por valor. **La 0.4.2 (instalada el 21-nov-2026; la 0.4.1 se guardó en `Staging\DNLModLoader_versions\version_0.4.1.dll`)** lo corrige y anota cada paso.

**Resultado de la 0.4.2 (21-nov-2026, 17:38):**
- **Respuestas de Steam:** la interfaz de mods da estado 1 tanto a `1403344375` como a `3838632724`. Los mods instalados que lista son `3838632724`, `3547820605`, `1403344375` y `1923719158`. Es decir, Steam reconoce el mod.
- **Punto del fallo:** es posterior. Según el código, `LoadGameMods` busca los datos con `IFileManager` → `vfunc +0x60` (`FindFiles`) en `%s/Mods/%d/*<nombre>*`, y si no encuentra ningún fichero rechaza el mod.

**Versión 0.4.3 (instalada el 21-nov-2026; la 0.4.2 se guardó en `Staging\DNLModLoader_versions\version_0.4.2.dll`):** durante cada `LoadGameMods` cambia el puntero de `FindFiles` en la tabla virtual del gestor de ficheros por uno que anota el patrón y los resultados, y lo restaura al terminar.

**Resultado de la 0.4.3 (21-nov-2026, 17:42):** `FindFiles` sí encuentra `Mods/-456334572/*MyMod_GameData_BP*` → `MyMod_GameData_BP.uasset`, pero la función termina 5 ms después con resultado 0. Arcane tarda unos 200 ms en la misma fase. El rechazo ocurre al cargar el paquete o al buscar el objeto dentro de él.

**Versión 0.4.4 (instalada el 21-nov-2026; la 0.4.3 se guardó en `Staging\DNLModLoader_versions\version_0.4.3.dll`):** añade dos ganchos de diagnóstico que solo anotan durante `LoadGameMods`:
- el aviso de fin de carga del paquete (RVA `0x4E4E70`, 8 bytes de código y 8 de relleno, sin trampolín): nombre del paquete y si llegó cargado o vacío;
- `MergeModData` (RVA `0x2C5C80`, dos argumentos, trampolín con 16 bytes movidos): cada fusión y su resultado.

**Resultado de la 0.4.4 (21-nov-2026, 17:48):**
- Arcane: paquete `"/Game/Mods/1692394288/AncientMagic_GameData_BP"` → cargado.
- `MyMod`: `"/Game/Mods/-2123381616/MyMod_GameData_BP"` → VACÍO.
- El número de la carpeta no tiene sentido. El código forma el nombre con `Printf("/Game/Mods/%lld", <texto de la carpeta de contenido>, ID)`, así que `%lld` recibe el puntero del texto, no el ID. Es un fallo del juego original.
- Arcane carga a pesar de eso porque el juego registró sus paquetes al arrancar y los encuentra por el nombre corto. El mod añadido por el cargador no está registrado.

**Versión 0.5 (instalada el 21-nov-2026; la 0.4.4 se guardó en `Staging\DNLModLoader_versions\version_0.4.4.dll`):** durante `LoadGameMods`, un puente en `LoadPackageAsync` (RVA `0xE3F720`, 15 bytes movidos al trampolín) sustituye el nombre de los paquetes de los mods añadidos por `/Game/Mods/<ID con signo>/<datos>`, solo si existe `Content\Mods\<ID con signo>\<datos>.uasset`. Los demás mods no cambian. También anota cada nombre que pide el juego.

**Resultado de la 0.5 (21-nov-2026, 17:53): los datos generales del mod con ID alto se cargan y se fusionan.**
- El paquete se pidió como `/Game/Mods/-1264925792/MyMod_GameData_BP` y se cargó como `/Game/Mods/-456334572/MyMod_GameData_BP`.
- `MergeModData` → 1 y `LoadGameMods` → 1, la primera vez que devuelve 1.
- En `PrimalGameDataOverride` aparece `Remap_NPC` (+0x3B08) con 1 elemento. Arcane Magic sigue igual.
- **SpawnDino no sirve como prueba:** en el juego final (`0x4D7680` → `0x599410`) crea la clase tal cual, sin `Remap_NPC`. Con SpawnDino salió el sapo normal.
- **Dónde se aplica `Remap_NPC`:** al generar criaturas salvajes en las zonas del mapa (`0x1C0D98`, `NPCSpawnEntriesContainer`). Usa `PrimalGlobals` +0x30 si existe, si no +0x28. También en `0x5982C0`.

**Prueba con criaturas salvajes (21-nov-2026, 18:01):** el usuario usó `cheat DestroyWildDinos` y los sapos que reaparecieron eran normales, aunque la fusión volvió a dar 1. Las zonas del pantano (`NpcSpawn\MonsterSpawnEntries_swamp*`) usan exactamente `GiantBufo_Character_BP_C`. El buscador (`0x2C5310`) recorre pares `{De, A}` de 16 bytes y compara punteros de clase.

**Versión 0.5.1 (instalada el 21-nov-2026; la 0.5 se guardó en `Staging\DNLModLoader_versions\version_0.5.dll`):** engancha el buscador de `Remap_NPC` (`0x2C5310`, 15 bytes movidos). Cuando se consulta la lista de los datos fusionados, anota la clase consultada, el resultado y los pares de la lista, con el índice de nombre de cada clase. Límite de 400 líneas.

**Resultado de la 0.5.1 (21-nov-2026, 18:11):** la lista fusionada tiene un par: clase `0x…745000` (nombre nº 99314) → `0x…74AE00` (nº 99311). Nunca hubo sustitución. Las 400 líneas se agotaron en los 3 ms siguientes a la carga, con unas 25 clases distintas, antes de la prueba del usuario.

**PASO 3 SUPERADO (21-nov-2026, 18:13, con la 0.5.1 instalada):** tras `cheat DestroyWildDinos` (GMCmd 18:11:51, sin SpawnDino en esa partida), un sapo salvaje del pantano apareció como el sapo de prueba. Captura del usuario con el mensaje amarillo `[Sapo A - paquete aparte] … BP_AnimTest_GiantBufo_C_0`. La sustitución `Remap_NPC` de un mod con ID alto funciona en criaturas salvajes nuevas. En la prueba anterior (18:01), los sapos vistos serían probablemente anteriores al truco o aún no se habían regenerado.

**Versión 0.5.2 (compilada, sin instalar; ya no hace falta para el paso 3):**
- busca la tabla de nombres del motor en las secciones con escritura, comprobando que las dos primeras entradas sean `None` y `ByteProperty`;
- anota la lista de `Remap_NPC` con nombres (`Paquete.Clase`) al terminar `LoadGameMods`;
- anota cada clase consultada solo la primera vez, y siempre cada sustitución (máximo 600 líneas).

## Paso 4 (0.6): ramas de los mods en el árbol tecnológico (instalada el 21-nov-2026; la 0.5.1 se guardó en `Staging\DNLModLoader_versions\version_0.5.1.dll`)

**Cómo funciona el árbol en el juego final:**
- `PrimalGameDataPlus` activo: `PrimalGlobals` +0x70, o +0x68 si +0x70 está vacío.
- Dentro: `TechTreeManager` (+0x48, `TechnicManager`, 0x68 bytes). Contiene `GameTechTreeArray` y `ModTechTreeArray` (+0x48 dentro, `TechnicConfig`, 0x20 bytes) con su lista `TechTreeArray` (+0x10). Es decir, ramas oficiales en Plus +0x80 y ramas de mods en Plus +0xA0.
- Cada rama es un `TechnologyTreeAssemble` de 0x120 bytes, con `TechTreeArr` en +0x110.
- Desplazamientos sacados del código de reflexión: `Offset_Internal` de `UProperty` en +0x4C y la estructura en +0x90.
- **Construcción:** el árbol se construye una vez en `0x2C28C0` (rcx = `PrimalGameData`, marca en +0x3C68). La llama `LoadGameMods` al final, en `0x4E62A5`, con los datos fusionados. Recorre las ramas oficiales y las de mods y registra los engramas de cada entrada.
- **Por qué no salen las ramas de los mods:** cada mod guarda sus ramas en el `ModTechTreeArray` de su propio `*GameDataPlus*`, que el juego nunca carga (`modmeta.info` solo nombra el `PrimalGameData`).

**Qué hace la 0.6:**
1. Antes de `LoadGameMods`, busca `*GameDataPlus*.uasset` en la carpeta de cada mod de `ActiveMods`.
2. Carga su objeto por defecto con `StaticLoadObject` (`0xE9EC70`): `/Game/Mods/<carpeta>/<ruta>.Default__<nombre>_C`.
3. Engancha `0x2C28C0` (16 bytes movidos). Justo antes de construir el árbol, mueve las ramas de cada mod a `ModTechTreeArray` del Plus activo.
4. Para mover: amplía la lista con `FScriptArray::ResizeTo` (`0x113FD0`), copia los elementos y deja la lista del mod con 0 elementos, para que no se destruyan dos veces.

**Ramas esperadas:**
- Arcane Magic: banco arcano, StarBurst, SolarFlare, armadura Helios, cristal de Celene, SuperNova y EponasCleanse.
- MyMod: BlinkDagger, TestMagic y la silla del elefante.

**Resultado de la 0.6 (21-nov-2026, 18:31):**
- Los dos `GameDataPlus` se cargaron (`MyMod`: 1 rama; Arcane: 1 rama).
- Hubo dos construcciones del árbol:
  - la primera con los datos base, antes de `LoadGameMods`;
  - la segunda dentro de `LoadGameMods`. Justo antes se movieron 2 ramas (rama 0 de `MyMod` con 3 grupos, rama 1 de Arcane con 1) al Plus +0x68, porque +0x70 estaba vacío.
- `LoadGameMods` → 1. Aun así, la pestaña **TechMod** sale vacía.

**Cómo rellena el juego la pestaña TechMod:** la función `0x71A910` (llamada desde `0x724F5E`):
- lee el Plus activo y, si hay ramas de mods, copia con `0x71B6C0` los grupos de la **primera** rama (`TechTreeArr`) a la lista del panel (+0xB8);
- guarda +0x94 y +0x98 de `ModTechTreeArray`; +0x98 es `TechUICurrentPaneIsGameOrMod` y decide qué panel se ve.

Si el panel se prepara antes de que el cargador añada las ramas, copia una lista vacía.

**Versión 0.6.1 (instalada el 21-nov-2026; la 0.6 se guardó en `Staging\DNLModLoader_versions\version_0.6.dll`):**
- engancha `0x71A910` (14 bytes movidos);
- si las ramas aún no se han añadido, las carga y las añade antes;
- anota cuándo se prepara el panel, cuántas ramas y grupos ve, y los valores +0x94/+0x98.

**Resultado de la 0.6.1 (21-nov-2026, 18:41):**
- Las ramas se añadieron igual que con la 0.6.
- `0x71A910` **no se llamó nunca**: su llamador es `0x723910`, una función virtual. El botón TechMod no hace nada y la pestaña no llega a prepararse en el juego final.

**Versión 0.6.2 (instalada el 21-nov-2026; la 0.6.1 se guardó en `Staging\DNLModLoader_versions\version_0.6.1.dll`):**
- Las ramas de los mods se añaden como **categorías nuevas de TechGame** (`GameTechTreeArray.TechTreeArray`, Plus +0x80). Esa pestaña sí se muestra, con las 7 categorías oficiales.
- Se añaden ya en la **primera** construcción del árbol, la de los datos base antes de `LoadGameMods`. Ampliar la lista cambia su dirección, y así no queda ningún puntero guardado a la lista antigua.

**Resultado de la 0.6.2 (21-nov-2026, 18:47): el juego se cierra al entrar en el mundo.**
- Las ramas se cargaron y se añadieron como categorías 7 y 8 de TechGame, en la primera construcción del árbol.
- Justo después hubo un error fatal en el cargador asíncrono: pila `0xE3F444` ← `0xE3D814` ← `0xE3FF7F` ← `0xE3FD71`, llamado desde `0x2CC212` ← `0x17E83B9`.
- Causa probable: cargar paquetes con `StaticLoadObject` en la primera construcción, que ocurre durante la carga asíncrona del mapa.

**Versión 0.6.3 (instalada el 21-nov-2026; la 0.6.2 se guardó en `Staging\DNLModLoader_versions\version_0.6.2.dll`):**
- vuelve a cargar los `GameDataPlus` solo en `HookLoadMods`, como la 0.6 y la 0.6.1, que no se cerraron;
- añade las ramas como categorías de TechGame en la segunda construcción, dentro de `LoadGameMods`;
- amplía la lista con un bloque nuevo (`GMalloc->Realloc(nullptr, …)`) sin liberar el antiguo, por si la primera construcción guardó punteros a las categorías oficiales;
- la pestaña TechMod ya no carga nada.

**PASO 4 SUPERADO EN PARTE (21-nov-2026, 18:51, 0.6.3):**
- El juego entra sin cerrarse y la pestaña TechGame muestra dos categorías nuevas en la columna izquierda (8.ª y 9.ª).
- La de `MyMod` tiene sus 3 grupos: ModWeapon («Test Weapon»), ModMagic y ModSaddle. Captura del usuario.
- **Pendiente de comprobar:**
  - la casilla de recompensa del rango 1 sale vacía y el progreso marca 0,0 % con «?»;
  - falta ver si se puede desbloquear y fabricar;
  - falta revisar la categoría de Arcane;
  - falta ver qué pasa al cargar otra partida sin cerrar el juego: las ramas se mueven una sola vez por proceso.

**Resultado de `cheat UnLockTechnicIndex 800/803` con la 0.6.3 (21-nov-2026, 18:57): el juego se cierra.**
- Pila: `0x11405A` (copia de FString) ← `0x5AAAE9`, en el manejador `0x5AAA30`.
- Ese manejador busca el rango por `IndexID` (`0x638CB0`) y, para cada recompensa, lee `BluePrintInfoClasses[i] +8` → +0x60.
- Según la reflexión, la recompensa (0x20 bytes) es `EngramBlueprintClasse` (+0), `EngramTechEntrie` (+8, objeto `PrimalEngramEntry`) y `NeedOwerIndex` (+0x10).
- La construcción del árbol crea un engrama por recompensa en el `PrimalGameData` activo (+0x1068, con el `IndexID` en +0xAC), pero en las ramas añadidas `EngramTechEntrie` queda vacío. De ahí el cierre y, probablemente, los iconos de recompensa vacíos.

**Versión 0.6.4 (instalada el 21-nov-2026; la 0.6.3 se guardó en `Staging\DNLModLoader_versions\version_0.6.3.dll`):**
- después de la construcción en la que se añadieron las ramas, recorre todas las categorías;
- enlaza cada `EngramTechEntrie` vacío con el engrama creado que tenga el mismo `IndexID` y la misma clase (o solo el mismo `IndexID`, por si hay `Remap_Engrams`);
- anota cuántos ya estaban enlazados, cuántos enlaza y cuáles faltan.

**Resultado de la 0.6.4 (21-nov-2026, 20:33–20:35):**
- 672 recompensas oficiales ya estaban enlazadas; el cargador enlazó las 10 de los mods y no faltó ninguna.
- `cheat UnLockTechnicIndex 800` **funciona** (ModWeapon de `MyMod`) y el juego no se cierra.
- `803` no hace nada. Ese rango de Arcane pide nivel 35 y el jugador tiene 13; probablemente el truco respeta el nivel.
- **Problemas vistos en los datos:**
  - El rango 803 de Arcane tiene una tercera recompensa vacía (`None`). El manejador del desbloqueo (`0x5AAA30`) lee +8 → +0x60 de cada recompensa, así que al desbloquearlo el juego probablemente se cerraría.
  - **Choque de `IndexID`:** `MyMod` usa 800–802 y Arcane 801–805. La búsqueda por `IndexID` (`0x638CB0`) devuelve el primero, así que 801 y 802 desbloquearían los rangos de `MyMod` y no los de Arcane.

**Estructura de un rango (`TechnicTreeInfo`, 0x88 bytes, según la reflexión):** `SkillRequirementRank` +0x20, `BluePrintInfoClasses` +0x28, `IndexID` +0x38, `DLCID` +0x3C, `TechnicPoint` +0x44, `SourceDescriptionInfo` +0x48, `SourceDescriptionInfoNew` +0x58, `NeedOwerTech` +0x68 y `TechnicTreeStatAddValue` +0x78. La construcción copia en el engrama creado (+0xAC) el campo +0x10 del rango, no el `IndexID`; la 0.6.4 empareja por ese campo y por la clase.

**Versión 0.6.5 (instalada el 21-nov-2026; la 0.6.4 se guardó en `Staging\DNLModLoader_versions\version_0.6.4.dll`):** antes de añadir las ramas de cada mod:
- quita las recompensas con clase vacía;
- si un `IndexID` ya está ocupado, por el juego o por otro mod anterior, le da `1000000 + (ID del mod mod 1000) × 1000 + (IndexID mod 1000)`, subiendo hasta encontrar uno libre, y actualiza `NeedOwerTech` del mismo mod;
- con los mods actuales: Arcane 801 → 1375801 y 802 → 1375802; 803–805 no cambian.

**PASO 4 SUPERADO (21-nov-2026, 20:45, 0.6.5):**
- **Registro:** 376 `IndexID` del juego; Arcane 801 → 1375801 y 802 → 1375802; quitada 1 recompensa vacía; 10 de 10 recompensas enlazadas; `LoadGameMods` → 1.
- **En el juego**, según el usuario:
  - con `cheat AddExperience 500000 0 1`, más `cheat UnLockTechnicIndex 1375801` y `803`, los desbloqueos de Arcane funcionan y el juego no se cierra;
  - antes ya funcionaba `800` de `MyMod`.

**Pendiente para una versión estable:**
- quitar los diagnósticos pesados (cambio de `FindFiles`, registro de `Remap_NPC`, gancho de TechMod, fin de carga y `MergeModData`);
- comprobar qué pasa al cargar otra partida sin cerrar el juego: las ramas se mueven una sola vez por proceso;
- revisar si las casillas de recompensa ya muestran icono;
- limpiar el contenido de prueba.

**Versión 0.4.1 (instalada el 21-nov-2026; la 0.4 se guardó en `Staging\DNLModLoader_versions\version_0.4.dll`):** después de cada carga hace las mismas preguntas que `LoadGameMods` y anota las respuestas. Obtiene la interfaz de mods con `IOnlineSubsystem::Get` (RVA `0x110640`) y su función `+0x48`. Después anota el estado de cada mod (`+0x50`) y los ID de la lista de mods instalados (`+0x28`, elementos de `0xE0` bytes).

**Versión 0.2.1 (instalada el 21-nov-2026; la 0.2 se guardó en `Staging\DNLModLoader_versions\version_0.2.dll`):** anota los bytes reales que encuentra en memoria y repite las comprobaciones cada 500 ms durante 2 minutos, por si el código cambia después de cargarse. Solo instala el gancho si todas coinciden.

- **Comprobación previa:** exige la marca de tiempo `5DC9271D` y tres secuencias de bytes conocidas. Si algo no coincide, no instala nada.
- **Gancho:** sustituye los 20 primeros bytes de la función `0x4E4560` (la que busca los datos en `%s/Mods/%lld`) por un salto a su propio código. Las instrucciones originales se ejecutan después sin cambios, así que el resultado de la función no varía.
- **Qué anota en cada llamada:**
  - los cuatro parámetros y, si alguno es una lista de mods, sus ID;
  - las listas de los datos del juego (`GEngine` → `PrimalGlobals` +0x1D0 → datos +0x30 o +0x28) antes y después, para ver si se fusiona algo.

## Compilar y probar

- **Compilar:** `build.cmd` (VS2022, x64, runtime estático). Genera `src\version_exports.h` con `gen_exports.py` y produce `build\version.dll`.
- **Probar fuera del juego:** `python -I test_forwarding.py` comprueba que las funciones reenviadas responden.


## Versión 1.1 (27-nov-2026)

**Problema:** con `ActiveMods` formado solo por mods con ID alto (por ejemplo, solo Community Fixes, `3846725168`), el mod no cargaba. El registro mostraba "listo" pero ninguna "carga de mods".

**Causa:** en `0x1800F20` el juego lee `ActiveMods` y pide a la interfaz de mods (`IOnlineSubsystem` → `+0x48` → `+0x10`) la información de cada ID. Esa interfaz descarta los ID altos. Después, en `0x1801982` (`jle`, bytes `7E 20`), se salta tanto `0xE604D0` (copia de la lista global) como `GEngine->LoadGameMods` (`+0x210` = entrada `0x2EC4E70`) si la lista resultante está vacía. Con algún mod de ID bajo activo la lista no queda vacía, y por eso funcionaba junto a Arcane Magic o Draconic Weapons.

**Cambio:** se anula ese salto (`90 90`) tras comprobar los bytes `7E 20 48 8D 55 C0 E8`. `HookLoadMods` devuelve 0 sin llamar al original si la lista del juego viene vacía y no hay nada que añadir, como hacía el juego. El registro termina con "solo ID altos sí".

## Versión 1.2 (29-nov-2026)

**CF-017 de Community Fixes:** la piedra de revivir («Bola de Neutra») podía capturar a una mascota mientras el estanque la revivía; al soltarla, salía revivida al instante.

- **Dónde:** `AShooterCharacter::SavePetParam` (RVA `0x4B1810`) valida la criatura objetivo (en `rsi`/`rax`) y devuelve códigos de error al cliente (llamada virtual `+0x1C8`). En `0x4B197F` comprueba `+0x16F0 & 0x200` (error `0x12`).
- **Marca de reanimación:** `bIsReviveBusy` es el bit `0x2` del byte `+0x16FC` de `PrimalDinoCharacter`: lo pone `RevivePetFromRock` (`0x3D5812`, `or [rdi+16FC], 2`) y lo quita `UpdatePetShadow` (`0x3D4559`).
- **Cambio:** tras comprobar los 18 bytes de `0x4B197F`, salto a un trampolín que primero prueba `[rax+16FC] & 2` y, si está, va al error 7 del juego (`0x4B18EE`); si no, repite la comprobación original (con la carga rip-relativa convertida en absoluta, `0x323D5B8`) y vuelve a `0x4B199B`/`0x4B18F9`.
- **Dónde hace falta:** la captura se decide en el servidor: basta con el cargador en el servidor o en el anfitrión de la partida.
- Registro: «captura en el estanque bloqueada».


### Servidor dedicado (DNLServer.exe), también en la 1.2

`DNLServer.exe` (marca `5DC92A95`) es un ejecutable compilado aparte, no un lanzador de `DNL.exe`: las direcciones cambian y algunas funciones están compiladas de otra forma. El cargador elige su tabla de direcciones por el nombre del ejecutable (`kGame` / `kServer` en `src\loader.cpp`).

- **Cómo se buscaron:** `tools\map_server.py` empareja funciones enteras (`.pdata`) con los desplazamientos relativos como comodines; `map_server2.py` busca ventanas de bytes alrededor de cada punto; `map_server3/4/5.py` resuelven los difíciles (textos, llamadas a `StaticLoadObject`, prólogo de `TechInit`, salto de lista vacía, `bIsReviveBusy`). `tools\check_tables.py` repite sin ejecutar nada cada comprobación de bytes del cargador en los dos ejecutables (38 comprobaciones, 0 fallos).
- **Diferencias del servidor:** `TechInit` en `0x3293E0` con otro prólogo (19 bytes movidos al trampolín); el salto de lista vacía es `jle` en `0x167CAD1` (`7E 71`); los campos de `PrimalDinoCharacter` están `0xC0` más adelante (`+0x17B0` y `bIsReviveBusy` en `+0x17BC`); la clase `UObject` se busca desde la clase del motor (sin dirección fija).
- **Mods activos:** además de `[ServerSettings] ActiveMods` de `GameUserSettings.ini`, se leen `ActiveMods=` de la línea de comandos (`?ActiveMods=1,2` o `-ActiveMods=1,2`), sin repetir.
- **Instalador:** acepta una carpeta `DNL\Binaries\Win64` con solo `DNLServer.exe` (servidor instalado con SteamCMD, app `630230`), comprueba su marca y no instala si el juego o el servidor están abiertos. Por línea de comandos: `DNLModFixSetup.exe --install --game "<carpeta Win64 del servidor>"`.
- **Prueba con DNLServer.exe (29-nov, servidor local en el mapa principal):** se aplican todos los parches. Dos diferencias con el juego:
  - El servidor lee **`Saved\Config\WindowsServer\GameUserSettings.ini`** (no `WindowsNoEditor`): el cargador lee la carpeta de cada ejecutable (`cfg` en la tabla). Hay que poner `ActiveMods=` en `[ServerSettings]` de ese fichero o en la línea de comandos.
  - El servidor **no quita** los mods con ID alto de su lista (registro: «en la lista del juego: 3846725168»), pero forma igual mal el nombre del paquete de datos (`/Game/Mods/1373745216/CF_PrimalGameData_BP`). El cargador corrige ahora también el nombre de los mods con ID alto que ya están en la lista → `/Game/Mods/-448242128/CF_PrimalGameData_BP`.

## Versión 1.3 (1-dic-2026)

**CF-024 de Community Fixes (comerciantes):** el juego genera la tienda de cada comerciante una sola vez y no la rehace nunca (`HumanNpc_BusinessMan` no trae horario de reposición), así que las listas que el mod pone en `NpcTradeInventorySet` no se veían en partidas existentes.

- **Aviso del mod:** `CF_TraderFix_BP`, justo después de copiar la lista a un comerciante, llama a `BPGetItemOfTemplate` sobre su componente con plantilla vacía y `bOnlyInventoryItems`/`bOnlyEquippedItems` a true.
- **Enganche:** se redirige solo el `call FindItemOfTemplate` de `BPGetItemOfTemplate` (la llamada que viene de Blueprint; juego `0x2F5B21` -> `0x2E44C0`, servidor `0xC7583E` -> `0x34A420`) a un puente reservado a menos de 2 GB del ejecutable. Si `rdx` (plantilla) es nulo y `r8b`/`r9b` son 1, llama a `TradeSignal(rcx)` y devuelve nulo; si no, salta a `FindItemOfTemplate` sin cambiar nada.
- **TradeSignal:** comprueba que el objeto tiene las listas de una tienda (`+L1`, `+L1+0x10`, `+L1+0x20` con tamaños razonables; L1 = `+0x510` juego, `+0x5D8` servidor) y, una vez por tienda y sesión, llama a `UPrimalInventoryComponent_Trade::RefreshInitInventory` (juego `0x2FC890`, servidor `0x3618D0`): quita lo que tenía y la rehace con la lista actual.
- **Cómo se encontraron:** el editor (`UE4Editor-DNL.dll`) exporta los nombres. `CheckForRefreshMyStoreItems` se localiza en el juego por la disposición relativa de sus campos y desde ella `RefreshInitInventory`; `BPGetItemOfTemplate` del juego coincide entera con la del editor y en el servidor está dentro de su función de Blueprint, que hace la misma llamada.
- **Solo con Community Fixes** (`3846725168` entre los mods activos); sin él, nada cambia. Registro: «tiendas se rehacen con su lista nueva al cargar (Community Fixes)» y «tienda rehecha con su lista nueva (n en esta sesión)».
- Primer intento descartado: rehacer al abrir la tienda enganchando la apertura de inventarios remotos (`0x590D9F`); no es el camino de la tienda de un comerciante.
- `tools\check_tables.py` comprueba también estos puntos en los dos ejecutables.

## Versión 1.4 (2-dic-2026)

Dos arreglos de Community Fixes, los dos cambiando **entradas de tablas virtuales** (no código): las clases Blueprint usan la tabla de su clase nativa. Antes de tocar nada se comprueba que cada entrada apunta a la función esperada. Solo con Community Fixes (`3846725168`) entre los mods activos.

**CF-021 (esencias de espíritu y botas de llama).** Las esencias (`PrimalItemResource_FlameArmorElement_Base`: fuego, escarcha, tierra, tormenta, luz, oscuridad) recargaban las botas (`PrimalItem_FlameArmor_Base`, cuyo `ElementItem` es la esencia de fuego) con cualquier esencia y no se gastaban: `CanUseWithItemSource` no mira `ElementItem` y ni `Used` ni `UseItemOntoItem` restan la esencia.
- Entrada 110 (`CanUseWithItemSource`): además, la clase de la esencia tiene que ser `ElementItem` o derivar de ella (cadena `UClass::SuperStruct`, `+0x30` en el juego y el servidor; `+0x40` en el editor).
- Entrada 98 (`Used`): si la armadura no estaba llena, tras recargar resta una esencia con `UPrimalItem::IncrementItemQuantity(-1, true, ...)` (solo actúa con autoridad; con 0 la quita del inventario). No resta si la cantidad ya cambió.
- Campos: `ElementItem` `+0xA38` (editor `+0xA20`), carga `+0x690`, máximo `+0xA40`, cantidad `+0x738`.

**CF-016 (calidad del bastón en el hechizo).** Un hechizo (cabeza de bastón, `+0x46C` bit 0) toma la calidad del bastón equipado solo al empuñarlo (`ServerUseWeaponItem`). Si el bastón se equipaba después, el hechizo empuñado seguía con su calidad base.
- Entradas 65 y 67 de `UPrimalItem` (`EquippedItem`/`UnequippedItem`): tras la original, si el objeto es un bastón (`MyEquipmentType` `+0x1C2` = 10, 11 o 12) y el arma empuñada del dueño (`CurrentWeapon` -> `AssociatedPrimalItem`) es un hechizo de ese tipo (`+0x6C8`: 1 -> 10, 2 -> 11, si no 12), se hace lo mismo que `ServerUseWeaponItem`: al equipar, enlace en `+0x6D0`, copia de `+0x2F8`, `+0x298`, `+0x658` (16 bytes), `+0x668`, `+0x66C` y la virtual `+0x200`; al quitar, `ResetUSStaffItemQuality`. Solo con autoridad (`Role` del dueño = 3).

| | Juego (`DNL.exe`) | Servidor (`DNLServer.exe`) |
|---|---|---|
| Tabla de `UPrimalItem` | `0x2E852F8` | `0x2A2AB18` |
| Tabla de la esencia | `0x2E85A68` | `0x2A2A3A8` |
| `Used` / `CanUseWithItemSource` de la esencia | `0x338310` / `0x338350` | `0x39C780` / `0x39C7C0` |
| `EquippedItem` / `UnequippedItem` | `0x311D70` / `0x312580` | `0x3767A0` / `0x377070` |
| IsA armadura de llamas | `0x153210` | `0x1B7BB0` |
| `IncrementItemQuantity` | `0x31DD60` | `0x382220` |
| `ResetUSStaffItemQuality` | `0x3313D0` | `0x395950` |
| `GetOwnerActor` / Cast a personaje | `0x3149E0` / `0x1479C0` | `0x379570` / `0x1AC230` |
| `Role` / `CurrentWeapon` / `AssociatedPrimalItem` | `+0x140` / `+0x1068` / `+0x558` | `+0x200` / `+0x1128` / `+0x618` |

**Cómo se encontraron:** el código del juego no coincide byte a byte con el del editor en estas funciones. `tools\find_class_vtable.py` sigue el nombre de la clase hasta su `GetPrivateStaticClass`, su `InternalConstructor` y la tabla que este escribe; comparando la tabla de cada clase con la de `UPrimalItem` salen las entradas sobrescritas (el editor tiene 12 virtuales más en `UObject`: `Used` 110 -> 98, `CanUseWithItemSource` 122 -> 110, `EquippedItem` 77 -> 65). `ElementItem` sale del registro de la propiedad (`Offset_Internal` `+0x4C`), `IncrementItemQuantity` de su función `exec` y los campos del personaje y el arma de la reflexión del juego final (`Docs\native_specs\final_2019_reflection.tsv`; en el servidor los actores están `0xC0` más adelante, comprobado con las 48 parejas `CurrentWeapon` -> `AssociatedPrimalItem` de cada ejecutable).

Registro: «esencias de las armaduras de llamas sí; calidad del bastón en el hechizo empuñado sí», y al usarlos «CF-021: esencia gastada…» / «CF-016: bastón equipado…» (las 20 primeras veces).

**Instalada** en el juego del usuario el 2-dic-2026, con su permiso y con el juego cerrado: `DNL\Binaries\Win64\version.dll`, idéntico a `build\version.dll`. La 1.3 que había se guardó en `Staging\DNLModLoader_versions\version_1.3_installed_before_1.4.dll`. Resultado en el juego: CF-021 y CF-016 funcionan (probado por el autor el 2-dic-2026).

## Versión 1.5 (2-dic-2026)

Tres peticiones de los jugadores, solo con Community Fixes (`3846725168`) entre los mods activos. Antes de tocar cada sitio se comprueban sus bytes.

**Alianzas (juego y servidor).** El juego tiene `PreventTribeAlliances` (`[ServerSettings]` de `GameUserSettings.ini`; `bPreventTribeAlliances` del GameState, que `AreTribesAllied` mira en `+0x658`/`+0x718`) pero nunca la aplica. Con la opción en `True`:
- la llamada `call [rax+0x890]` (`ServerTribeRequestNewAlliance_Implementation`) del exec de `ServerTribeRequestNewAlliance` va a un puente que no hace nada (y lo anota);
- `AShooterGameMode::AreTribesAllied(int, int)` responde que no: la usan `PrimalCharacter::IsAlliedWithOtherTeam` (en el servidor) y el resto de comprobaciones, así que las alianzas que ya había dejan de contar.
Con la opción en `False` (o sin ella) todo sigue como antes. El mismo `AreTribesAllied` es el punto donde enganchar los equipos.

**Música de combate (juego).** `UPrimalGameData::GetCombatMusic(UObject*)` elige `CombatMusicDay` (`+0x1198`) o `CombatMusicNight` (`+0x11A0`) según la hora (función `0x2CD2D0`); si devuelve nada, quien la llama sigue con la música normal de la zona. Se sustituye por una copia que devuelve nada salvo que el jugador la active (`CombatMusic=1` en `Saved\DNLModLoader\settings.ini`). Por defecto, sin música de combate.

**Guía de tareas (juego).** La mujer con el cartel «pulsa O» es el panel `TaskPermanentTxt` de `InfoWindowHUD` (imagen `task_npc_right_airus_o`, imagen `Info_win_openTaskTotagetTask` y texto). El juego lo oculta al crearlo (`+0x840`) y lo muestra en tres sitios (`1AF971`, `1B04B4`, `565A67`, visibilidad 0/3/0); esos tres pasan a 2 (oculto). El resto de la ventana sigue igual.

**Órdenes del menú (juego).** `UKismetSystemLibrary::ExecuteConsoleCommand` se engancha: las órdenes `CF.<Opción> <valor>` las atiende el cargador (hoy `CF.CombatMusic 0|1`, que se guarda en `settings.ini`); el resto sigue su camino. Así el menú del mod (Blueprint) cambia las opciones nativas.

| | Juego | Servidor |
|---|---|---|
| `AreTribesAllied` | `0x52C9A0` | `0x5934A0` |
| `call [rax+0x890]` en el exec de crear alianza | `0xBDDC5D` | `0xC3A02D` |
| `GetCombatMusic` / ciclo de día | `0x2C4C90` / `0x2CD2D0` | — |
| `ExecuteConsoleCommand` | `0x16334A0` | — |
| Guía (`TaskPermanentTxt`) | `0x1AF971`, `0x1B04B4`, `0x565A67` | — |

Herramientas nuevas: `tools\strxref.py` (quién usa un texto: registros de funciones nativas y nombres de widgets), `tools\map15.py` (comprobación de bytes) y `C:\DNL_CommunityFixes\tools\re\widget_dump.py` (árbol de un widget cocinado).

**Instalada** en el juego del usuario el 2-dic-2026, con su permiso y con el juego cerrado (md5 `760b89b721fb3b0840760d74943964b6`). La 1.4 que había se guardó en `Staging\DNLModLoader_versions\version_1.4_installed_before_1.5.dll`. Resultado en el juego: guía oculta, sin música de combate y alianzas bloqueadas, todo correcto (probado por el autor el 2-dic-2026).

## Versión 1.6 (3-dic-2026)

**Orden CF.OpenMenu (juego).** Abre el menú de pausa igual que ESC llamando a AShooterPlayerController::OnToggleInGameMenu (0x58CD20, comprueba el prólogo 40534883ec20488bd9). La usa la tecla N de Teams (Community Fixes v0.15). En el servidor no aplica.

Publicada en GitHub junto con la 1.5 como DNL Mod Fix 1.6. Instalada en el juego del usuario el 3-dic-2026 (con su permiso y el juego cerrado); Teams con la tecla N probado por el autor: correcto.

## Versión 1.7 (3-dic-2026)

**Teams de Community Fixes (juego y servidor dedicado, solo con Community Fixes activo).** El gestor de equipos del mod manda cada segundo `CF.TeamMap tt:equipo:daño,...` (en el servidor con los datos guardados y en cada cliente con los replicados). Entre tribus o jugadores sueltos del mismo equipo:

- `AShooterGameMode::AreTribesAllied` (juego 0x52C9A0, servidor 0x5934A0) responde que son aliados, aunque `PreventTribeAlliances` esté activo (los equipos no son alianzas de tribu).
- Las funciones hoja «¿es de este equipo?» dan acceso como en una tribu: estructuras (juego 0x4424F0, servidor 0x4AD3E0, `cmp [rcx-0x234], edx`) y personajes/criaturas (juego 0x212310, servidor 0x276F00, `cmp [rcx-0x414], edx`). Se sustituyen por un salto de 14 bytes (caben en su relleno int3).
- Si el equipo tiene el daño entre miembros desactivado, `AShooterGameMode::AdjustDamage` (juego 0x529140, servidor 0x58FF80; la llama `APrimalCharacter::AdjustDamage` para jugadores y criaturas) deja el daño a 0. La función es corta y sin direcciones relativas a RIP: se copia entera (0x57 bytes) y la copia hace de original. Equipo de la víctima y del instigador (o del causante): `AActor::TargetingTeam` (juego +0x21C, servidor +0x2DC).
- Servidor dedicado: su `execExecuteConsoleCommand` (0x19592D0) lleva la función dentro. En 0x1959486 (`test r11, r11; jne`) un salto de 5 bytes lleva a un puente que llama a la misma rutina de órdenes `CF.` y, si era una, sigue en la limpieza de la cadena (0x19594E4).

Cómo se encontró: en el DevKit, `ACustomGameMode::AdjustDamage` (llama al evento OnAdjustDamage) y su padre `AShooterGameMode::AdjustDamage` (ranura 0xC38 de la tabla del modo de juego), llamada solo desde `APrimalCharacter::AdjustDamage`; en el juego y el servidor, por su patrón de bytes (único en cada uno). El daño a estructuras no pasa por ahí (no cambia).

**Torres elementales apilables (juego y servidor, con Community Fixes).** Tras cargar los mods, `UPrimalItem::MaxItemQuantity` (+0x73C; mismo desplazamiento en el DevKit, el juego y el servidor, visto en GetMaxItemQuantity y CanStackWithItem) pasa de 1 a 100 en la torre elemental pequeña (`DAL_PrimalItemStructure_ElementTower_SmallAuto`) y de 3 a 100 en la forja elemental (`DAL_PrimalItemStructure_ElementStove`). Se cambia el objeto por defecto de la clase original (cargado con StaticLoadObject, como los GameDataPlus), solo si tiene el valor esperado; así se apilan también las que ya tienen los jugadores. La durabilidad no impide apilar (CanStackWithItem solo rechaza objetos rotos).

CORRECTO en partida (GiveItem, 3-dic-2026). Los cambios de equipos de esta versión siguen pendientes de prueba en partida.

**Luces de las torres elementales (rendimiento, 4-dic-2026).** Cada efecto de elemento de la torre
(`DAL_Special_ElementalTower_<Wind|Fire|Earth|Water|Dark|Light>`) tiene un emisor con `ParticleModuleLight` en todos sus LOD:
cada partícula es una luz dinámica (5 por segundo, unas 7 vivas por elemento, 2 elementos por torre: ~14 luces por torre a menos
de 100 m, 2 entre 100 y 200 m). Con muchas torres son cientos de luces. Tras cargar los mods, el cargador (solo en el cliente)
pone `SpawnFraction` de `ParticleModuleLight_1` a 0 en los seis sistemas (float en +0x34 de `UParticleModuleLight`; offset leído
del registro de la propiedad, igual en juego y servidor). Las partículas se ven igual; solo desaparecen las luces dinámicas.
Si el valor no es el de fábrica (1,0) no se toca. CORRECTO en partida (4-dic-2026): 70-80 FPS con unas 20 torres.

**Torres por grupos (5-dic-2026).** Con Community Fixes activo, el menú radial de una torre elemental (si el jugador ya ve su
interruptor, es decir, es de su equipo y su rango le deja activar estructuras) gana seis opciones: «Turn ON/OFF towers within
30/60/100 m». En el servidor (o anfitrión) enciende o apaga las torres del mismo equipo a esa distancia en las que el jugador tiene
ese permiso, usando el interruptor propio de cada torre (opción 0x1775 de TryMultiUse: invierte bIsActivate y llama a
ActivateParticles, que es NetMulticast). Además el interruptor individual pasa a comprobar el permiso en el servidor (antes solo lo
ocultaba el menú). Se enganchan las entradas de la tabla virtual de APrimalStructure_ElementTower: GetMultiUseEntries (juego
0x4207D0 / servidor 0x48B080) y TryMultiUse (0x4216C0 / 0x48BDC0). Permiso: AShooterPlayerState::AllowTribeGroupPermission(PS,
STRUCTUREACTIVATE, torre) (0x5D5300 / 0x639250; dueño y administradores siempre pueden). Las torres se buscan en la lista de actores
del nivel de la torre (offset hallado en la primera llamada). CORRECTO en partida (5-dic-2026).

**Efectos por golpe y diagnóstico de eventos (5-dic-2026).** Se engancha AActor::ProcessEvent (juego 0x1475580, servidor
0x138C330; prólogo de 20 bytes). Con Community Fixes activo limita `ShooterPlayerController.ClientAddFloatingDamageText` a 20 por
segundo y `PrimalCharacter.PlayHitEffectPoint` a uno cada 0,1 s por personaje: las torres de rayo golpean ~180 veces por segundo y
cada golpe creaba un número y un efecto (FPS de ~130 a ~40, medido). Las funciones se reconocen por nombre (GNames: juego 0x3330830,
servidor 0x2E99078; FNameEntry con el texto en +0x10). Si existe `DNLModLoader.profile` junto al ejecutable, cada 2 s se escriben
en el registro las funciones y clases con más eventos (diagnóstico; borrar el fichero para quitarlo).

**Partículas de torre (5-dic-2026).** Solo en el cliente se engancha `UGameplayStatics::SpawnEmitterAtLocation` (juego 0x155FD80,
prólogo de 23 bytes; es la que enlaza OnSystemFinished con WorldSettings.PooledParticleSystemFinished). Para el fogonazo del disparo
(`DAL_Special_ElementalTower_EnergyBall_attack_cast`) y la chispa de impacto (`dnl_material_bullet02`) devuelve nulo si ya se creó
otra igual a menos de 2,5 m hace menos de 0,15 s, o si van más de 30 en el último segundo. El llamador 0x74785B, que no comprueba el
nulo, nunca se limita. Con criatura atacando a las torres: ~60 -> ~69 FPS de media (sin ataque ~87). CORRECTO en partida.

## Versiones 1.8 a 1.13 (10 y 11-dic-2026): PURE PvP

Todo lo de esta sección solo se activa con **PURE PvP** (Workshop `3853879694`, carpeta `-441087602`) entre los mods activos (`gPvPActive`). Sin él, el cargador se comporta como la 1.7. PURE PvP es un mod aparte de Community Fixes; si están los dos, mandan las reglas de PURE PvP.

- **1.8, torres:** las luces y el encendido por zona de las torres de CF también con PURE PvP. Apilado: Spell Tower 10 y Spell Generator 3 (manda sobre los 100 de CF). `PatchPvPStations` da al Magic Ammo Hub y al Spell Generator recogida, bolsa de inventario al destruirse y cierre con llave (desplazamientos leídos de la reflexión del ejecutable).
- **1.9.1, recoger estructuras:** la opción de recoger (203 de `TryMultiUse`) vale para todas las estructuras que devuelven su objeto. Tras recibir daño hay una espera de `StructurePickupDamageCooldown` segundos (180 por defecto) en la que no se pueden recoger. El daño a estructuras no pasa por `AShooterGameMode::AdjustDamage`: se anota en `APrimalStructure::TakeDamage` (juego 0x37A730, servidor 0x3DE770; entrada +0x618 de 57 tablas virtuales).
- **1.10, casas:** se quita del menú del personaje la fusión de casas (opción 0x355 de `AShooterCharacter::GetMultiUseEntries`, juego 0x4A5800 / servidor 0x5114E0) y se rechaza en `TryMultiUse` (0x4A7430 / 0x512C50). La guía de tareas de CF (asistente oculta) se aplica también con PURE PvP.
- **1.11.3, astillero y Heavy Cannon:** con `EnableAirships=False` (por defecto) el astillero solo se fabrica dentro de otro astillero, así que no se pueden hacer astilleros ni aeronaves. El Heavy Cannon se fabrica en el WorkBench (`PrimalInventoryBP_AnvilBench`) en lugar del astillero. Se cambia `CraftingRequiresInventoryComponent` (+0x760) de los dos objetos, también en el gancho del árbol, porque la lista de la estación se arma antes de cargar los mods. En ese gancho solo se usa `StaticFindObject` (juego 0xE9CB70, servidor 0xEE6EA0): cargar paquetes ahí o quitar recompensas del árbol cerraba el juego al entrar en la partida (1.11 y 1.11.2).
- **1.12, protección al conectarse:** `PreventOfflinePvPConnectionInvincibleInterval` (5 s por defecto). En `AdjustDamage`, si la víctima es un jugador que se conectó hace menos de ese tiempo (`AShooterPlayerState::CurrentLoginTime`, juego +0x3CF8), el daño es 0. Sin probar con dos jugadores.
- **1.12.3, un piso en las plataformas:** con `bAllowPlatformSaddleMultiFloors=False` (por defecto), ninguna pieza puede quedar a `PlatformSaddleFloorHeight` (760 por defecto) o más sobre la montura. Se pasa por la comparación con `APrimalDinoCharacter::MaxSaddleStructuresHeight` (juego 0x36E532 / servidor 0x3D24D2; +0x1AC0 / +0x1B80). Medido en la aeronave: techo del primer piso 647-664, pared del segundo piso 847-864. El bloqueo nativo `bPreventPlatformSaddleMultiFloors` no actúa en la aeronave. CORRECTO en partida (11-dic-2026).
- **1.13, resto de ajustes del PDF** (valores por defecto = los de su lista de referencia):
  - `MaxNumberOfPlayersInTribe` (0 = sin límite): `AShooterPlayerState::AddToTribe` (juego 0x5C5A00 / servidor 0x62AD00) rechaza el ingreso si la casa (+0x30 = miembros) ya está llena; no limita las órdenes con `bForce`.
  - `bPvPDinoDecay` (True): se anulan los dos saltos «si no es PvE» del decaimiento de criaturas (juego 0x279D43 y 0x28B8F7 / servidor 0x2E0673 y 0x2F238D).
  - `OnlyDecayUnsnappedCoreStructures` (True) y `FastDecayInterval` (43200, ajuste propio): gancho de la hora de abandono en PvP (juego 0x381050 / servidor 0x3E5660). Un cimiento o pilar sin nada enganchado ni encima queda abandonado a los `FastDecayInterval` segundos.
  - `bDisableStructurePlacementCollision` (False): con True el inmediato de `test byte [r14+bUsePlacementCollisionCheck], 4` (juego 0x3779A2 / servidor 0x3DB806) pasa a 0.
  - `OverrideStructurePlatformPrevention` (False): en el puente de alturas de plataforma se pasa también la estructura (r13); torretas y pinchos (nombre con ElementTower, Spike, PikeWall o Turret) no se pueden poner sobre una montura. CORRECTO en partida (11-dic-2026).
  - `bForceCanRideFliers` (True): con False, `APrimalDinoCharacter::CanRide` (juego 0x2663D0 / servidor 0x2CBE00) dice que no a `bIsFlyerDino`.
  - `ClampItemSpoilingTimes` (False): con True, un puente con `minss` en los tres puntos donde se guarda la caducidad (juego 0x30E2E0, 0x31B44E, 0x2F8679 / servidor 0x372BA0, 0x3801CE, 0x35D7D9).
  - `EnableExtraStructurePreventionVolumes` (True): las zonas de no construcción con `bOnlyPreventInPvE` (mazmorras Air Temple, Lava Cave, Ice Cave y FKD) cuentan también en PvP. En la comprobación de zonas (juego 0x62EFD0 / servidor 0x693700) se redirigen los dos `je` que llevan a la prueba de esa marca.
  - `bClampHomeServerXP`: se acepta y no hace nada (DnL no tiene clústeres).

**Dónde se leen los ajustes:** todos valen en `GameUserSettings.ini`, sección `[ServerSettings]` (carpeta `WindowsNoEditor` en el juego y `WindowsServer` en el servidor dedicado). Los de la 1.12 también se aceptan en `Game.ini`, sección `[/script/dnl.shootergamemode]`, que tiene prioridad.

**Estado:** probado en partida local (el juego hace de servidor). En servidor dedicado está sin probar; las direcciones del servidor se sacaron del mismo patrón de bytes.

## Versión 1.18 (17-dic-2026): informe del probador de PURE PvP (comprobada sin jugar; sin probar en juego)

- **Claves del ini con o sin «b».** `PvPSetting` busca la clave tal cual y, si no está en ninguno de los dos ficheros, la otra forma (`bPvPDinoDecay` / `PvPDinoDecay`).
- **`AllowSandwormShapeshift` y `AllowSlaughShapeshift` (True).** Las runas de forma `Rune_Shapeshift_Worm` y `Rune_Shapeshift_LanternPriest` funcionan como la del búho: con False se fabrican y se compran, pero no dan su buff ni se gastan.
- **Vendedores del juego con PURE PvP.** El aviso de Community Fixes para rehacer tiendas (`BPGetItemOfTemplate(nada, true, true)`) se ignora. El de PURE PvP (`PvP_TraderReset_BP`, `(nada, true, false)`, a 1 s) rehace una vez cada tienda con la lista del mapa; `Saved\PurePvP_VanillaShops.txt` marca que ya se hizo y Community Fixes sin PURE PvP lo borra.
- **Spell Towers.** No se pueden colocar sobre otra torre (`PreventPlacingOnFloorClasses` del objeto por defecto de `DAL_ElementTower` y `_SmallAuto`). El menú lleva un solo rango de 50 m (0xCF36/0xCF37) y «Copy this damage type to towers within 50 m» (0xCF38), que aplica el índice de esta torre a las de la casa con `CanApplyIndex` y `ServerRequestApplyIndex_Implementation` del juego (juego 0x42D960 / 0x42D690, servidor 0x497EE0 / 0x497C80; índice aplicado +0x9F8 / +0xAB8).
- **`StationCraftingSpeedMultiplier` (2.0).** `CraftingItemSpeed` de los inventarios de Forge, Finery y Mortar and Pestle (normal y de nivel alto), en su objeto por defecto y en la plantilla `MyInventoryComponent` de la estructura.

## Versión 1.17 (15-dic-2026): runa del búho y Bola de Neutra con PURE PvP (comprobada sin jugar; sin probar en juego)

- **`AllowOwlShapeshift` (True).** Con False, la runa del búho (`DAL_ShardItemConsumable_Rune_Shapeshift_Owl`) se sigue fabricando y comprando, pero al usarla no da `Buff_Shapeshift_Owl` ni se gasta: se dejan vacíos `BuffToGiveOwnerCharacter` y `bConsumeItemOnUse` en su objeto por defecto (desplazamientos por reflexión, comprobados con su valor).
- **`AllowNeutraBolaInDungeons` (False).** La Bola de Neutra (`DetentionSphere`) no captura ni suelta dentro de las zonas de no construcción de las mazmorras (las de `bOnlyPreventInPvE`). Captura: el Cast de `SavePetParam` (juego 0x4B1962, servidor 0x51D252) devuelve nada y el juego da su error 2. Suelta: la colocación de la criatura al impactar (juego 0x5E6E83 -> 0x33FA50, servidor 0x64ACA3 -> 0x3A4020) devuelve false y el juego sigue su camino de «no se pudo soltar». Mazmorra = la comprobación de zonas rechaza con esas zonas y acepta sin ellas.
- **`TurretsIgnorePetrifiedCreatures` (True).** `FindTarget` de la Spell Tower pregunta a `bIsIgnoreActor` (juego 0x429E45 -> 0x42A460, servidor 0x494385 -> 0x4949A0): una criatura con `bIsPetrifaction` (por reflexión) se ignora.
- La captura en el estanque de revivir sigue bloqueada desde la 1.2.

## Versión 1.16 (14-dic-2026): comentarios del servidor de prueba de PURE PvP (en partida local arranca y recoge piezas; lo demás sin confirmar)

- **Reglas del servidor en los jugadores.** Colocar una pieza lo valida antes el PC del jugador, con su propio .ini. El servidor envía ahora sus valores con `ClientMessage` (servidor 0x19770C0, juego 0x1B39F00) al ejecutarse `ServerAcknowledgePossession` (servidor 0x1D35190, juego 0x1F06500); el cliente los lee en el exec de `ClientMessage` (juego 0x1F0CC50), los acota y los usa hasta volver a una partida propia.
- **Tecla E.** La pulsación corta (juego 0x585CB0) ya no envía la opción 203 (Pickup), y «[Hold for Options]» (0xC8) se pone delante de Pickup.
- **`AlwaysAllowStructurePickup` (True) y `StructurePickupTimeAfterPlacement` (30).** Como en ARK. La edad es `UWorld::TimeSeconds` (+0x9F8) menos `OriginalCreationTime` (juego +0x238, servidor +0x2F8; la escribe 0x147B0D9).
- **`bAllowPlatformSaddleMultiFloors=True`** sube la altura máxima a 2000. `PlatformSaddleFloorHeight` es 0 por defecto (la aeronave queda como en el juego).
- **`bDisableStructurePlacementCollision`** quita también la comprobación que da «Is Obstructed» (juego 0x36C780, servidor 0x3D0536). En el servidor la otra estaba mal situada: es 0x3DB805.
- **`EnemyStructureBuildDistanceMultiplier` (2.0).** Multiplica `EnemyFoundationPreventionRadius` (5000) en juego 0x36D441 y 0x36D5B0, servidor 0x3D13BC y 0x3D1520; con más de 1, los pilares sueltos también la respetan en PvP (juego 0x36D3D3, servidor 0x3D1316).

## Versión 1.15 (13-dic-2026): Heavy Cannon en la lista del WorkBench con PURE PvP (visto en partida local el 13-dic; servidor dedicado sin probar)

Cada estación crea sus planos desde una lista fija de su plantilla (`DefaultInventoryItems` y `DefaultEngrams`), no desde las recetas. El cargador añade el Heavy Cannon a la del WorkBench (`DAL_StorageBox_AnvilBench`), en juego y servidor, después de cargar los mods. Si la partida no lleva PURE PvP lo quita y devuelve las recetas originales.

## Versión 1.14 (12-dic-2026): fallos de los probadores de PURE PvP

- **Cierre del servidor con los Soul Bind Scrolls (fallo del juego, se corrige siempre).** Al morir o viajar entre nodos se guardan dos listas por jugador; al guardar la segunda (servidor 0x583A80) el juego la vacía con el número de elementos de la primera. Con botín completo la segunda está vacía y el `memmove` sale con tamaño negativo. Un byte: servidor 0x583B98+3, juego 0x51C2D6+3 (0x20 -> 0x30).
- **Mods del servidor al unirse (juego 0x17FFD5B y 0x17FFE64).** El cliente recibe del servidor la lista de mods (`UPendingNetGame`+0xE0), pero con ID altos no encontraba sus datos y se saltaba `LoadGameMods`; el cargador, además, solo miraba el `ActiveMods` del jugador. Ahora se usa la lista del servidor: recogida, Heavy Cannon, candado, música de combate y árbol existen también en el cliente. `gCFActive`/`gPvPActive` se recalculan en cada carga y al unirse (`ApplySessionMods`); los cambios de bytes de PURE PvP se quitan y se reponen (`ToggleGroup`).
- **Spell Generator y Magic Ammo Hub:** `bSupportsLocking` a 1 (sin él no salía «Lock»), y encender/apagar (0x258) y alcance (0x1773 / 0x138C) solo para la casa, con el mismo permiso que las torres.
- **Zonas de no construcción:** el comedero de domar (`DAL_FeedingTrough_BP_Tame`) se permite en las mazmorras. Función del servidor: 0x6936B0 (antes anotada como 0x693700).
- Comprobado cargando los dos ejecutables en memoria sin ejecutarlos: todos los sitios coinciden. Sin probar en el juego.

## Versión 1.19 (18-dic-2026): segundo informe del probador de PURE PvP (comprobada sin jugar; sin probar en juego)

- **`StationCraftingSpeedMultiplier` funciona.** En la 1.18 no hacía nada; ahora el gancho está en `GetCraftingSpeed` de las estaciones (forjas, refinerías, morteros).
- **Spell Generator y Magic Ammo Hub** siguen la misma regla de recogida que las demás estructuras (`AlwaysAllowStructurePickup`, 30 s). Las Spell Towers se pueden recoger siempre.
- **Torres y criaturas petrificadas:** el gancho virtual de petrificación (+0xBD0) marca la criatura y las torres no la atacan mientras dura.
- **Bola de Neutra en mazmorras:** la 1.17 enganchaba `SavePetParam`, que es de la ReviveRock, y la captura no se bloqueaba. Ahora se engancha la pregunta nativa del arma de la Bola (`AShooterWeaponDetentionSphere`) «¿se puede capturar?» (juego 0x600F12 → 0x6011C0, servidor 0x6655F2 → 0x6658A0): dentro de una mazmorra responde que no y el juego cancela con su propio aviso. La suelta (impacto del proyectil) ya era correcta.
- **Retirados:** el decaimiento rápido de cimientos y pilares sueltos (`OnlyDecayUnsnappedCoreStructures`, `FastDecayInterval`) y la protección al conectarse (`PreventOfflinePvPConnectionInvincibleInterval`). Si siguen en el `.ini`, se ignoran.

## Versión 1.20 (19-dic-2026): ralentización que no se quitaba (telaraña + gancho) (comprobada sin jugar; sin probar en juego)
- **Causa.** `AddStatusValueModifier` (juego 0x22DF50, servidor 0x2930A0), con `bResetExistingModifierDescriptionIndex`, sobrescribe el primer modificador de la lista con el mismo `StatusValueModifierDescriptionIndex`, sin mirar el estado ni el modo. La telaraña (`Buff_Spideweb`: SpeedMultiplier, `bSetValue` + `bSetAdditionalValue`, −0.6, índice 0) baja el valor *adicional* de la velocidad, que el tick vuelve a 0 al acabar. El gancho (`Buff_Hook_SlowDown`: solo `bSetValue`, −0.3, índice 0, con reset) sobrescribe el modificador de la telaraña: ese final no llega nunca y la criatura queda a −60 % para siempre, también domada, hasta que acaba otra ralentización con adicional (telaraña, espada de hielo…).
- **Arreglo** (siempre activo, en juego y servidor): antes de sobrescribir (juego 0x22E155, servidor 0x293237), si el modificador viejo era `bSetValue` + `bSetAdditionalValue`, su valor adicional (juego +0xC9C, servidor +0xD64) vuelve a 0, como hace el tick al terminar.
- **Prueba** (`C:\DNL_PurePvP\tools\test_loader`, `t120.inc`): llama a la función real de los dos ejecutables. Sin el parche reproduce el fallo (queda −0.60); con él queda 0 y el gancho ocupa su sitio. Los casos sin adicional, sin `bSetValue` o de otro estado se comportan como se espera.


## Versión 1.21 (19-dic-2026): informe de los probadores en servidor dedicado (comprobada sin jugar; sin probar en juego)
- **Telaraña + gancho, el otro sentido.** La 1.20 solo cubría que el gancho pisara a la telaraña. Si la telaraña vuelve a ponerse por la vía de refresco del buff (reinicio forzado) mientras corre el gancho, sobrescribe el modificador del gancho (`bSetValue` sin adicional). Al acabar un modificador así, el tick devuelve el estado a su máximo si `StatusValueDefinitions[estado]` lo pide (la velocidad sí; juego 0x22ED75, servidor 0x293D5D); al sobrescribirlo, ese paso se perdía. Ahora el puente de 0x22E155 / 0x293237 guarda los registros y llama a `StatusOverwriteFinish` (C), que hace lo mismo que el final del tick: con adicional, adicional a 0; sin adicional, valor al máximo (estado 7 con su fórmula propia). `Bridge` reserva ya el tamaño que necesite el puente (antes 64 bytes fijos).
- **Ventana de recogida de 30 s en el cliente.** El cliente usaba `CreationTime`, que se renueva cada vez que la pieza vuelve a cargarse: el menú ofrecía «Pick up» otra vez. (**Falso, corregido en la 1.25:** `OriginalCreationTime` no se replica.) `OriginalCreationTime` está en la lista de `AActor` (juego 0x1BF2817, +0x238); la hora del servidor en el cliente es `ShooterGameState.NetworkTime` (offset por reflexión; GameState con juego 0x12BE40 / servidor 0x1916E0) más lo que haya pasado desde que cambió. Si no se encuentra `NetworkTime`, se usa lo de antes. El servidor ya decidía con `OriginalCreationTime`.
- **Prueba** (`t121.inc`): con la función Add real, gancho pisado por la telaraña → velocidad al máximo; telaraña pisada → adicional a 0; estado cuya definición no lo pide y modificador sin `bSetValue` → sin tocar. 0 fallos en juego y servidor (y las pruebas anteriores también). La recogida en el cliente no se puede probar sin un servidor y un jugador.
## Versión 1.22 (19-dic-2026): Enhanced Graphics
- **`EG.Apply`** (orden de consola que manda el singleton del mod Enhanced Graphics en cada jugador; en el servidor no hace nada). Lee `[EnhancedGraphics] Profile` (`Performance`, `Quality`, `Ultra` u `Off`; si falta, escribe `Quality`) y `KeepEngineIni` (por defecto 1) de `settings.ini`, y aplica las variables del perfil (sombras, distancia de visión, LOD de vegetación y mallas, anisotropía, nitidez, streaming, HBAO+ en Ultra). Con `KeepEngineIni=1` se salta las que el jugador ya fija en `[SystemSettings]` de su `Engine.ini`.

## Versión 1.23 (20-dic-2026): duración de la telaraña (comprobada sin jugar; sin probar en juego)
- **La telaraña duraba muy poco** (criaturas salvajes; 2 s con la ballesta). `AddStatusValueModifier` con `bResetExistingModifierDescriptionIndex` sobrescribe el primer modificador con el mismo `StatusValueModifierDescriptionIndex` (casi todos usan el 0) sin mirar el estado ni el modo. Cualquier efecto con «reiniciar» (gancho, daño con aguante o sopor...) pisaba la telaraña: en el juego la velocidad se quedaba a -60 % para siempre; la 1.20/1.21 la terminaba en el acto.
- **Arreglo:** la búsqueda (juego 0x22E020, servidor 0x293164) solo acepta un modificador del mismo estado y con los mismos `bSetValue`/`bSetAdditionalValue` que el nuevo; si no, el nuevo se añade aparte (el juego ordena la lista después) y cada uno termina por su cuenta. Sustituye a los puentes de la 1.20/1.21 (`StatusOverwriteFinish` retirado): al sobrescribir uno igual, el nuevo termina igual que el viejo.
- **Prueba** (`t123.inc`): con la función Add real, gancho, otro estado y otro índice se añaden aparte sin tocar la telaraña; telaraña sobre telaraña se renueva. Juego y servidor, 0 fallos.

## Versión 1.24 (20-dic-2026): Bola de Neutra en servidor dedicado (comprobada sin jugar; ganchos activos en el servidor local)
- **En el servidor dedicado la Bola seguía capturando en las mazmorras.** La captura no pasa por la comprobación local que enganchó la 1.19: el cliente comprueba y manda las RPC `ServerInitEffect` y `ServerSaveMonster` de `AShooterWeaponDetentionSphere`, y el servidor guardaba la criatura sin preguntar.
- **Arreglo:** ganchos en la tabla virtual de la clase (+0xB40 `ServerInitEffect`, +0xB38 `ServerSaveMonster`; tabla juego 0x2ED2940 / servidor 0x2A775E0). Si la criatura o el jugador están en una mazmorra (y no `AllowNeutraBolaInDungeons=True`), no se hace nada. Registro: «Bola de Neutra (servidor): ServerSaveMonster y ServerInitEffect enganchados 2 de 2».
- **Suelta:** se rechaza también si el jugador (no solo el punto del impacto) está en una mazmorra; se registran los 10 primeros intentos.
- **Prueba** (`t124.inc`): entradas de la tabla, 2 de 2 enganchadas, sin doble gancho, paso al original sin PURE PvP. Juego y servidor, 0 fallos.

## Versión 1.25 (21-dic-2026): informe final de PURE PvP (comprobada sin jugar; sin probar en juego)
- **Recogida rota en servidores con `AlwaysAllowStructurePickup=False`.** La 1.21 calculaba la edad en el cliente con `OriginalCreationTime`, que no se replica (vale 0): ninguna pieza se podía recoger. El cliente vuelve a usar `CreationTime` (+0x230); si otras 3 piezas de la misma casa aparecieron a menos de 0,5 s, la pieza se da por cargada y no por recién colocada. El servidor sigue decidiendo con `OriginalCreationTime`.
- **«Siempre» solo para las Spell Tower** (`/Script/DNL.PrimalStructure_ElementTower`). El Heavy Cannon y las estructuras de Enchanted Garden traen `PickupGivesItem` en su clase y se libraban de la regla.
- **Bola en mazmorras.** Las zonas de los 4 mapas llevan `bOnlyPreventInPvE = False`, así que la segunda consulta de `InDungeon` siempre decía que no. Basta la primera.
- **Criatura petrificada.** `ServerPetrifactionActor` está en 24 tablas virtuales y la 1.19 enganchaba 3. Ahora se lee la marca de `APrimalCharacter` (juego +0x1050, servidor +0x1110).
- **Copiar el tipo de daño en plataformas.** Cada torre rehace su lista de estufas (juego 0x425E80, servidor 0x490710) antes de copiar.
- **`PvPDinoDecayPeriodMultiplier` (1.0).** Gancho en juego 0x28C340 / servidor 0x2F2B10. El periodo del juego ya incluye `PvEDinoDecayPeriodMultiplier`, también en PvP.
- **Enchanted Garden.** `EnchantedGardenTimer` se sustituye en quien manda por un reparto Small → Medium → Large → Huge (hasta 10 unidades en el cubo siguiente) y el resto a parcelas al azar de la casa a 100 m (topes 5/3/2/1). Solo se resta lo que el destino recibe. «Pull All Items» en la rueda del Gardener (índice 0xCF40).
- **Prueba** (`t125.inc`, y `rules.inc` y `t119.inc` adaptadas): juego y servidor, 0 fallos.

## Versión 1.26 (22-dic-2026): recogida y jardín de PURE PvP (comprobada sin jugar; sin probar en juego)

- **Recogida con `AlwaysAllowStructurePickup=False`.** El cliente ya no adivina la edad de cada pieza. El servidor manda a los jugadores de la casa, por el mismo canal que las reglas, la lista `DNLPVPK;<1 = lista nueva>;StructureID,segundos;...`, y el cliente solo ofrece «Pickup» en esas piezas. Un golpe la retira. Con un servidor anterior sigue el método de la 1.25.
- **Enchanted Garden.** La fabricación nativa de los cubos solo avanza con el inventario abierto o jugadores cerca. Con PURE PvP v2.1 (`bCheckForAutoCraftBlueprints=False` en los cuatro inventarios) la hace el cargador en el servidor: comprueba la receta, espera su tiempo, quita los materiales y añade el abono. El abono sube al cubo siguiente; solo el último de la cadena alimenta parcelas. Nada desaparece sin destino.

## Versión 1.27 (22-dic-2026): jardín de PURE PvP (comprobada sin motor; sin probar en juego)

- **El jardín no arrancaba.** `BPIncrementItemTemplateQuantity` tiene `UseSpecificItem` (+24) y `bDontExceedMaxItems` (+32), y `ReturnValue` está en +36, no en +20. La comprobación fallaba y todo el sistema del jardín se quedaba apagado. Ahora se comprueban siete desplazamientos por nombre.
- **Fabricación.** Vuelve la del juego, con su barra: el cargador activa `bCheckForAutoCraftBlueprints` en cada cubo. Solo fabrica él si el juego se para (cola vacía, o vencida hace más de 15 s).
- **Barra de los cubos en servidor.** `GetCraftingPercent` divide entre `CraftingItemSpeed`, que el mod solo cambia en el servidor. Las reglas del servidor llevan un décimo valor (`FertilizerCraftingSpeed`), que se aplica en `GetCraftingSpeed`. Es compatible con cargadores anteriores.
