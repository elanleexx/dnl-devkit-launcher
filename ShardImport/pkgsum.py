"""Lectura común del principio del resumen de paquete (UE 4.5): Tag, LegacyFileVersion, LegacyUE3Version, FileVersionUE4,
FileVersionLicenseeUE4 y la lista de versiones personalizadas, cuyas entradas son (FGuid, int32, FString nombre): los paquetes
cocinados no traen ninguna, pero los guardados por el editor pueden traerlas (p. ej. «FoliageVer» en los mapas)."""
import struct

def after_custom_versions(b):
    """Desplazamiento justo después de la lista de versiones personalizadas (donde empieza TotalHeaderSize)."""
    o = 20; cnt, = struct.unpack_from('<i', b, o); o += 4
    for _ in range(cnt):
        o += 20
        sl, = struct.unpack_from('<i', b, o); o += 4
        o += sl if sl >= 0 else -2 * sl
    return o
