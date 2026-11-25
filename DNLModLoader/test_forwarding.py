"""Prueba fuera del juego: carga build\\version.dll y llama a sus funciones reenviadas. En este proceso (no es DNL.exe) no debe escribir registro."""
import ctypes, os, sys
from ctypes import wintypes
HERE = os.path.dirname(os.path.abspath(__file__))
dll = ctypes.WinDLL(os.path.join(HERE, 'build', 'version.dll'))
target = os.path.join(os.environ['SystemRoot'], 'System32', 'notepad.exe')
f = dll.GetFileVersionInfoSizeW; f.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(wintypes.DWORD)]; f.restype = wintypes.DWORD
size = f(target, None)
buf = ctypes.create_string_buffer(size)
g = dll.GetFileVersionInfoW; g.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p]; g.restype = wintypes.BOOL
ok = g(target, 0, size, buf)
q = dll.VerQueryValueW; q.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR, ctypes.POINTER(ctypes.c_void_p), ctypes.POINTER(wintypes.UINT)]; q.restype = wintypes.BOOL
p = ctypes.c_void_p(); n = wintypes.UINT()
ok2 = q(buf, '\\', ctypes.byref(p), ctypes.byref(n))
print('GetFileVersionInfoSizeW:', size, '| GetFileVersionInfoW:', bool(ok), '| VerQueryValueW:', bool(ok2), n.value, 'bytes')
sys.exit(0 if size and ok and ok2 else 1)
