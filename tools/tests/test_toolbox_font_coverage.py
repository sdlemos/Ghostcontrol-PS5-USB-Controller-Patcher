#!/usr/bin/env python3
"""Check Portuguese glyphs in the four atlases loaded by the Toolbox."""
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
FONT_NAMES = (
    "inter-regular.huifont",
    "inter-semibold.huifont",
    "montserrat-medium.huifont",
    "dejavu-sans-mono.huifont",
)
HEADER = struct.Struct("<IIHH5fII")
GLYPH = struct.Struct("<IHHHHfff")
KERN = struct.Struct("<IIf")
PORTUGUESE = set(
    "ÁÀÂÃÉÊÍÓÔÕÚÜÇáàâãéêíóôõúüç"
    "Etapas da conexão · Verificação na abertura — Diagnóstico"
)


def check_font(path):
    data = path.read_bytes()
    magic, version, width, height, *rest = HEADER.unpack_from(data)
    count, pairs = rest[-2:]
    assert (magic, version) == (0x46505A50, 1), f"{path.name}: invalid huifont"
    assert len(data) == HEADER.size + count * GLYPH.size + pairs * KERN.size + width * height
    glyphs = {}
    for index in range(count):
        codepoint, x, y, w, h, *_ = GLYPH.unpack_from(data, HEADER.size + index * GLYPH.size)
        assert x + w <= width and y + h <= height, f"{path.name}: glyph outside atlas"
        glyphs[chr(codepoint)] = w > 0 and h > 0
    missing = sorted(char for char in PORTUGUESE if not char.isspace() and not glyphs.get(char))
    assert not missing, f"{path.name}: missing Portuguese glyphs {ascii(''.join(missing))}"
    print(f"PASS {path.name}: {count} glyphs, atlas {width}x{height}")


if __name__ == "__main__":
    directory = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "ui/assets/fonts"
    for name in FONT_NAMES:
        check_font(directory / name)
