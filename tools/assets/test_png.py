import base64
import struct
import tempfile
import unittest
import zlib
from pathlib import Path

from sprites import (
    PNG_SIGNATURE,
    SHADOW_INDICES,
    Problem,
    SpriteError,
    png_indices,
    read_palette,
    read_png,
)
from test_palette import PALETTE, WEST_INDEX

MASTER = read_palette(PALETTE).master()
SIZE = (8, 4)
LEVELS = 4
LEVEL_STEP = 13
BIT_DEPTH = 8
INDEXED = 3
HEADER = struct.Struct(">IIBBBBB")
IHDR_FIELDS = 5
SHADOW_INDEX = 1
BYTE = 0xFF
HALF_ALPHA = 0x80
GAMMA_2_2 = 45455
CHROMATICITIES = 32
FILTERS = range(5)
OFF_PALETTE = len(MASTER)
ROW = bytes([WEST_INDEX]) * SIZE[0]

type Chunks = list[tuple[bytes, bytes]]


def png_chunk(kind: bytes, body: bytes) -> bytes:
    crc = zlib.crc32(kind + body)
    return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", crc)


def guess(kind: int, left: int, up: int, corner: int) -> int:
    estimate = left + up - corner
    far_left, far_up, far_corner = abs(estimate - left), abs(estimate - up), abs(estimate - corner)
    paeth = corner
    if far_up <= far_corner:
        paeth = up
    if far_left <= far_up and far_left <= far_corner:
        paeth = left
    return [0, left, up, (left + up) // 2, paeth][kind]


def filtered(pixels: list[bytes], kind: int) -> bytes:
    out = bytearray()
    above = bytes(len(pixels[0]))
    for row in pixels:
        out.append(kind)
        for x, value in enumerate(row):
            left, corner = (row[x - 1], above[x - 1]) if x else (0, 0)
            out.append((value - guess(kind, left, above[x], corner)) & BYTE)
        above = row
    return bytes(out)


def chunks(pixels: list[bytes], kind: int = 0, colors: list[str] = MASTER) -> Chunks:
    header = HEADER.pack(len(pixels[0]), len(pixels), BIT_DEPTH, INDEXED, 0, 0, 0)
    return [
        (b"IHDR", header),
        (b"PLTE", bytes.fromhex("".join(colors))),
        (b"tRNS", b"\x00"),
        (b"IDAT", zlib.compress(filtered(pixels, kind))),
        (b"IEND", b""),
    ]


def png(size: tuple[int, int], index: int, colors: list[str] = MASTER) -> bytes:
    width, height = size
    return encode(chunks([bytes([index]) * width] * height, colors=colors))


def encode(parts: Chunks) -> bytes:
    return PNG_SIGNATURE + b"".join(png_chunk(kind, body) for kind, body in parts)


def solid() -> Chunks:
    width, height = SIZE
    return chunks([bytes([WEST_INDEX]) * width] * height)


def replaced(kind: bytes, body: bytes) -> bytes:
    return encode([(k, body if k == kind else b) for k, b in solid()])


def added(kind: bytes, body: bytes) -> bytes:
    parts = solid()
    return encode([*parts[:-2], (kind, body), *parts[-2:]])


def header(field: int, value: int) -> bytes:
    fields = [*SIZE, BIT_DEPTH, INDEXED, 0, 0, 0]
    fields[len(SIZE) + field] = value
    return replaced(b"IHDR", HEADER.pack(*fields))


def levels(last: int) -> list[bytes]:
    width, height = SIZE
    rows = [bytes((2 * x + y) % LEVELS * LEVEL_STEP for x in range(width)) for y in range(height)]
    rows[-1] = rows[-1][:-1] + bytes([last])
    return rows


GOOD = encode(solid())
BAD_CRC = GOOD[:-1] + bytes([GOOD[-1] ^ 1])
WRONG = [
    (Problem.PNG, b"GIF89a"),
    (Problem.PNG, bytes(len(PNG_SIGNATURE)) + GOOD[len(PNG_SIGNATURE) :]),
    (Problem.PNG, PNG_SIGNATURE),
    (Problem.PNG, GOOD[: GOOD.index(b"IDAT") + len(b"IDAT")]),
    (Problem.PNG, BAD_CRC),
    (Problem.PNG, GOOD + png_chunk(b"tEXt", b"after IEND")),
    (Problem.PNG, GOOD + png_chunk(b"IEND", b"")),
    (Problem.PNG, added(b"IHDR", solid()[0][1])),
    (Problem.PNG, encode([part for part in solid() if part[0] != b"IEND"])),
    (Problem.PNG, replaced(b"IDAT", b"not zlib")),
    (Problem.PNG, replaced(b"IDAT", zlib.compress(bytes(SIZE[0] + 1)))),
    (Problem.PNG, replaced(b"IDAT", zlib.compress(bytes([len(FILTERS), *ROW]) * SIZE[1]))),
    (Problem.PNG_FORMAT, png((SIZE[0], SIZE[1] + 1), WEST_INDEX)),
    *((Problem.PNG_FORMAT, header(field, 1)) for field in range(IHDR_FIELDS)),
    (
        Problem.PNG_FORMAT,
        replaced(b"IHDR", HEADER.pack(*SIZE, BIT_DEPTH, INDEXED, 0, 0, 0) + b"\0"),
    ),
    (Problem.PNG_COLORS, png(SIZE, WEST_INDEX, list(reversed(MASTER)))),
    (Problem.PNG_COLORS, png(SIZE, WEST_INDEX, [*MASTER, "123456"])),
    (Problem.PNG_COLORS, encode([part for part in solid() if part[0] != b"tRNS"])),
    (Problem.PNG_COLORS, replaced(b"tRNS", bytes([0, HALF_ALPHA]))),
    (Problem.PNG_COLORS, replaced(b"tRNS", bytes([BYTE]))),
    (Problem.PNG_COLORS, replaced(b"tRNS", bytes([0, *[BYTE] * len(MASTER)]))),
    (Problem.PNG_COLORS, added(b"gAMA", struct.pack(">I", GAMMA_2_2))),
    (Problem.PNG_COLORS, added(b"sRGB", b"\x00")),
    (Problem.PNG_COLORS, added(b"iCCP", b"icc\x00\x00" + zlib.compress(b""))),
    (Problem.PNG_COLORS, added(b"cHRM", bytes(CHROMATICITIES))),
    (Problem.PNG_INDEX, png(SIZE, OFF_PALETTE)),
    *((Problem.PNG_INDEX, encode(chunks(levels(OFF_PALETTE), kind))) for kind in FILTERS),
]


class PngTest(unittest.TestCase):
    def setUp(self) -> None:
        self.palette = read_palette(PALETTE)
        self.path = Path(self.enterContext(tempfile.TemporaryDirectory())) / "sheet.png"

    def read(self, data: bytes, indices: int = len(MASTER)) -> str:
        self.path.write_bytes(data)
        return read_png(self.path, SIZE, self.palette, indices)

    def test_embeds_a_good_png_as_a_data_uri(self) -> None:
        for data in (GOOD, replaced(b"tRNS", bytes([0, *[BYTE] * (len(MASTER) - 1)]))):
            uri = self.read(data)
            self.assertEqual(uri, "data:image/png;base64," + base64.b64encode(data).decode())

    def test_unfilters_every_filter_type(self) -> None:
        pixels = levels(OFF_PALETTE - 1)
        for kind in FILTERS:
            with self.subTest(kind=kind):
                data = zlib.compress(filtered(pixels, kind))
                self.assertEqual(png_indices(data, *SIZE, self.path), b"".join(pixels))
                self.read(encode(chunks(pixels, kind)))

    def test_fails_on_each_bad_png(self) -> None:
        for problem, data in WRONG:
            with self.subTest(problem=problem.name, data=data[-12:]):
                with self.assertRaises(SpriteError) as caught:
                    self.read(data)
                self.assertEqual(caught.exception.problem, problem)

    def test_shadow_sheet_uses_only_transparent_and_shadow(self) -> None:
        self.read(png(SIZE, SHADOW_INDEX), SHADOW_INDICES)
        with self.assertRaises(SpriteError) as caught:
            self.read(png(SIZE, SHADOW_INDEX + 1), SHADOW_INDICES)
        self.assertEqual(caught.exception.problem, Problem.PNG_INDEX)


if __name__ == "__main__":
    unittest.main()
