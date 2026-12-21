"""Reads the running game's memory (only reads), for finding where things are."""
import ctypes, struct, subprocess
from ctypes import wintypes as w

k = ctypes.WinDLL('kernel32', use_last_error=True)
k.OpenProcess.restype = w.HANDLE
k.ReadProcessMemory.argtypes = [w.HANDLE, ctypes.c_uint64, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
MAIN = 0x7000000000


class Peek:
    def __init__(self, pid): self.h = k.OpenProcess(0x410, False, pid)

    def read(self, at, size):
        b = ctypes.create_string_buffer(size); n = ctypes.c_size_t()
        return b.raw[:n.value] if k.ReadProcessMemory(self.h, at, b, size, ctypes.byref(n)) else b''

    def get(self, at, form):
        b = self.read(at, struct.calcsize('<' + form))
        if not b: return None
        v = struct.unpack('<' + form, b); return v[0] if len(v) == 1 else v

    def text(self, at, most=80): return self.read(at, most).split(b'\0')[0].decode('latin-1') if at else ''
