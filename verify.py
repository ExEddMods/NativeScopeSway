"""Validate RC1 metadata and exercise F4SE registration with mock callbacks."""

import ctypes as c
import struct
from pathlib import Path

directory = Path(__file__).resolve().parent
plugin = c.WinDLL(str(directory / "NativeScopeSway.dll"))
data = bytes((c.c_ubyte * 0x45C).in_dll(plugin, "F4SEPlugin_Version"))
assert data[8:].split(b"\0")[0] == b"NativeScopeSway"
assert struct.unpack_from("<I", data, 4)[0] == 0x01000000
assert struct.unpack_from("<II", data, 0x20C) == (4, 0x010B0F00)

Pointer = c.c_void_p
UInt32 = c.c_uint32


class API(c.Structure):
    _fields_ = [
        ("se", UInt32), ("game", UInt32), ("ed", UInt32), ("flag", UInt32),
        ("query", Pointer), ("handle", Pointer),
    ]


class Bus(c.Structure):
    _fields_ = [("version", UInt32), ("listen", Pointer)]


calls = []


@c.CFUNCTYPE(c.c_bool, UInt32, c.c_char_p, Pointer)
def listen(handle_id, name, callback):
    calls.append((handle_id, name, bool(callback)))
    return True


bus = Bus(1, c.cast(listen, Pointer))


@c.CFUNCTYPE(Pointer, UInt32)
def query(interface_id):
    return c.addressof(bus) if interface_id == 1 else None


@c.CFUNCTYPE(UInt32)
def handle():
    return 31


load_plugin = plugin.F4SEPlugin_Load
load_plugin.argtypes = [c.POINTER(API)]
load_plugin.restype = c.c_bool
api = API(0, 0, 0, 0, c.cast(query, Pointer), c.cast(handle, Pointer))

for version in (0x010B0E00, 0x010A0A30, 0x010A3D80, 0x010B0F10):
    api.game = version
    assert not load_plugin(c.byref(api)) and not calls

api.game = 0x010B0F00
api.flag = 1
assert not load_plugin(c.byref(api)) and not calls
api.flag = 0
assert load_plugin(c.byref(api)) and calls == [(31, b"F4SE", True)]
print("PASS compiled DLL loader registration and runtime/editor rejection, mock only")
