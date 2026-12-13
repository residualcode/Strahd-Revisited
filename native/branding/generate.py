"""Rebuild the development icons with the project SDL SDK and Apple Clang."""
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

HERE = Path(__file__).resolve().parent
SDL = HERE.parent / "vendor/sdl3"
WINDOWS = (16, 20, 24, 32, 40, 48, 64, 96, 128, 256)
# Apple's 16, 32, 128, 256 and 512 point representations at 1x and 2x.
MAC = {b"ic11":32, b"ic12":64, b"ic07":128,
       b"ic13":256, b"ic08":256, b"ic14":512, b"ic09":512, b"ic10":1024}


def check_png(data, size, color=6):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("Invalid PNG signature")
    offset = 8
    types = []
    while offset < len(data):
        length, kind = struct.unpack_from(">I4s", data, offset)
        end = offset + 8 + length
        if zlib.crc32(data[offset+4:end]) != struct.unpack_from(">I", data, end)[0]:
            raise ValueError("PNG checksum error")
        if kind == b"IHDR" and data[offset+8:end] != struct.pack(">IIBBBBB", size, size, 8, color, 0, 0, 0):
            raise ValueError("Unexpected PNG dimensions or format")
        types.append(kind)
        offset = end + 4
    if len(types) < 3 or types[:1] != [b"IHDR"] or types[-1:] != [b"IEND"] or set(types[1:-1]) != {b"IDAT"}:
        raise ValueError(f"Unexpected PNG chunks {types}")


def mac_chunk(tag, body):
    return tag + struct.pack(">I", len(body)+8) + body


def windows_icon(images):
    directory = bytearray(struct.pack("<HHH", 0, 1, len(WINDOWS)))
    payload = bytearray()
    for n in WINDOWS:
        offset = 6 + 16*len(WINDOWS) + len(payload)
        directory.extend(struct.pack("<BBBBHHII", n%256, n%256, 0, 0, 1, 32, len(images[n]), offset))
        payload.extend(images[n])
    return directory + payload


def main():
    master = HERE / "MistEngine.png"
    check_png(master.read_bytes(), 640, 2)
    build = HERE.parent / "build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as temp:
        work = Path(temp)
        env = dict(os.environ, TMPDIR=temp, CLANG_MODULE_CACHE_PATH=str(work/"modules"))
        subprocess.run([os.environ.get("CC", "clang"), "-std=c99", "-O2", "-Wall", "-Wextra",
                        "-I", SDL/"include", HERE/"sizes.c", SDL/"lib/libSDL3.0.dylib",
                        "-Wl,-rpath,"+str(SDL/"lib"), "-o", work/"sizes"], cwd=work, env=env, check=True)
        subprocess.run([work/"sizes", master], cwd=work, env=env, check=True)
        images = {n:(work/f"{n}.png").read_bytes() for n in set(WINDOWS) | set(MAC.values())}
        for size, data in images.items():
            check_png(data, size)
        body = b""
        for size, tag, mask in [(16, b"is32", b"s8mk"), (32, b"il32", b"l8mk")]:
            # ImageIO drops the last blue byte if a literal ends at the
            # chunk boundary. Pad the complete planes by one zero word.
            body += mac_chunk(tag, (work/f"{size}.rgb").read_bytes() + bytes(4))
            body += mac_chunk(mask, b"\xff" * (size*size))
        body += b"".join(mac_chunk(tag, images[n]) for tag, n in MAC.items())
        (HERE/"MistEngine.icns").write_bytes(mac_chunk(b"icns", body))
        (HERE/"MistEngine.ico").write_bytes(windows_icon(images))
        (HERE.parent/"src/branding_pixels.h").write_bytes((work/"branding_pixels.h").read_bytes())


if __name__ == "__main__":
    main()
