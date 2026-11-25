"""Rutas comunes de la cadena de TheShard.

Cada ruta se puede cambiar con una variable de entorno (el launcher las pone al lanzar cada paso). Sin variables se usan las
rutas del equipo donde se desarrolló el proyecto, así que los scripts siguen funcionando igual que antes.

  DNL_GAME_ROOT  carpeta DNL del juego final (la que contiene Content y Binaries)
  DNL_DEVKIT     raíz del DevKit que se actualiza (contiene Engine y Game)
  DNL_WORK       carpeta de trabajo: Extracted\\ y Staging\\ (unos 30 GB)
  DNL_TOOLS      carpeta de herramientas: ShardImport\\, umodel\\, BlueprintGuard\\...
  DNL_BLENDER    blender.exe
  DNL_PROTECTED_OUT  fichero ProtectedBlueprints.txt que genera protected_bps.py
"""
import os

def _env(name, default):
    v = os.environ.get(name, '').strip().strip('"')
    return os.path.normpath(v) if v else default

GAME_ROOT = _env('DNL_GAME_ROOT', r'C:\Program Files (x86)\Steam\steamapps\common\Dark and Light\DNL')
DEVKIT = _env('DNL_DEVKIT', r'C:\DNL_DevKit_Build')
WORK = _env('DNL_WORK', r'D:\DarkandLightEditor')
TOOLS = _env('DNL_TOOLS', os.path.join(WORK, 'Tools'))
BLENDER = _env('DNL_BLENDER', r'D:\blender.exe')

GAME = os.path.join(GAME_ROOT, 'Content')                      # paquetes cocinados del juego
DEV = os.path.join(DEVKIT, 'Game', 'Content')                  # contenido del DevKit
EXT = os.path.join(WORK, 'Extracted')                          # exportación de UModel
STG = os.path.join(WORK, 'Staging')
ST = os.path.join(STG, 'ShardPipeline')                        # listas de trabajos, inventarios, especificaciones
UMODEL = os.path.join(TOOLS, 'umodel', 'umodel_64.exe')
SHARD_TOOLS = os.path.join(TOOLS, 'ShardImport')
PROTECTED_OUT = _env('DNL_PROTECTED_OUT', os.path.join(TOOLS, 'BlueprintGuard', 'plugin', 'Config', 'ProtectedBlueprints.txt'))

if __name__ == '__main__':
    for k in ('GAME_ROOT', 'DEVKIT', 'WORK', 'TOOLS', 'BLENDER', 'GAME', 'DEV', 'EXT', 'STG', 'ST', 'UMODEL', 'PROTECTED_OUT'):
        print('%-14s %s' % (k, globals()[k]))
