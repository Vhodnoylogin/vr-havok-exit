"""Package the two release DLLs without any Nexus mod, SDK, symbol file or game asset."""
from __future__ import annotations
import argparse
from hashlib import sha256
from pathlib import Path
import struct
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED

PROJECT = Path(__file__).resolve().parents[2]
PRIMARY = "SKSE/Plugins/VRHavokExit.dll"
SECONDARY = "SKSE/Plugins/VRHavokExit/VRHavokExitFinalizer.dll"
README = "docs/VR-Havok-Exit/README.ru.md"


def validate(payload):
    if set(payload) != {PRIMARY, SECONDARY, README}:
        raise ValueError("Unexpected archive contents")
    for name, exports in ((PRIMARY, (b"SKSEPlugin_Query", b"SKSEPlugin_Load")),
                          (SECONDARY, (b"VRHavokExit_ArmV1",))):
        raw = payload[name]
        if len(raw) < 256 or raw[:2] != b"MZ":
            raise ValueError("Missing Windows executable header")
        pe, = struct.unpack_from("<I", raw, 60)
        if (pe > len(raw) - 26 or raw[pe:pe + 6] != b"PE\0\0\x64\x86" or
                not all(symbol + b"\0" in raw for symbol in exports) or
                not struct.unpack_from("<H", raw, pe + 22)[0] & 0x2000 or
                struct.unpack_from("<H", raw, pe + 24)[0] != 0x20b):
            raise ValueError("Unexpected x64 module: " + name)
    identity = sha256(payload[SECONDARY]).hexdigest().encode("ascii") + b"\0"
    if identity not in payload[PRIMARY]:
        raise ValueError("Finalizer does not match the primary plugin")
    if "Skyrim VR" not in payload[README].decode("utf-8"):
        raise ValueError("Missing user instructions")


def package(build: Path, archive: Path):
    payload = {name: (build / Path(name).name).read_bytes() for name in (PRIMARY, SECONDARY)}
    payload[README] = (PROJECT / "development/docs/installation.ru.md").read_text(
        encoding="utf-8").encode("utf-8")
    validate(payload)
    archive.parent.mkdir(parents=True, exist_ok=True)
    with ZipFile(archive, "x") as z:
        for name, raw in sorted(payload.items()):
            info = ZipInfo(name, (2026, 12, 28, 0, 0, 0))
            info.create_system = 0
            info.external_attr = 32
            z.writestr(info, raw, compress_type=ZIP_DEFLATED, compresslevel=9)
    with ZipFile(archive) as z:
        if len(z.namelist()) != len(payload) or z.testzip() or {n: z.read(n) for n in z.namelist()} != payload:
            raise ValueError("Archive verification failed")
    return sha256(archive.read_bytes()).hexdigest()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    print(package(args.build, args.output), args.output.name)
