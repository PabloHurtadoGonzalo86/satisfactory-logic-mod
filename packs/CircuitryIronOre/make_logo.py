#!/usr/bin/env python3
"""Draw the CircuitryIronOre logo (original artwork: an iron-ore chunk wired into circuit traces).

Usage: python3 -I packs/CircuitryIronOre/make_logo.py [--out packs/CircuitryIronOre/logo.png]
Needs Pillow. Draws at 4x and downsamples for smooth edges; output is a 512x512 PNG.
"""
import argparse
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
SIZE = 512
SCALE = 4
BG = (24, 30, 38, 255)
BORDER = (58, 70, 84, 255)
TRACE = (214, 132, 58, 255)      # copper
PAD = (240, 170, 90, 255)
ORE_FACES = [(92, 98, 108, 255), (120, 126, 136, 255), (70, 74, 82, 255), (150, 156, 164, 255)]
RUST = (166, 84, 52, 255)


def s(points):
    return [(x * SCALE, y * SCALE) for x, y in points]


def draw():
    big = SIZE * SCALE
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle([8 * SCALE, 8 * SCALE, (SIZE - 8) * SCALE, (SIZE - 8) * SCALE],
                        radius=72 * SCALE, fill=BG, outline=BORDER, width=8 * SCALE)

    # Circuit traces running out of the ore, each ending in a solder pad.
    traces = [
        [(256, 256), (256, 70), (330, 70)],
        [(256, 256), (100, 256), (100, 150)],
        [(256, 256), (430, 256), (430, 380)],
        [(256, 256), (256, 440), (170, 440)],
        [(256, 256), (150, 360), (90, 360)],
        [(256, 256), (370, 150), (440, 150)],
    ]
    for path in traces:
        d.line(s(path), fill=TRACE, width=14 * SCALE, joint="curve")
        x, y = path[-1]
        r = 20
        d.ellipse(s([(x - r, y - r), (x + r, y + r)]), fill=PAD)
        r = 8
        d.ellipse(s([(x - r, y - r), (x + r, y + r)]), fill=BG)

    # Faceted ore chunk in the middle.
    outline = [(256, 150), (340, 190), (360, 280), (300, 350), (205, 352), (150, 285), (170, 195)]
    centre = (262, 262)
    for i in range(len(outline)):
        a, b = outline[i], outline[(i + 1) % len(outline)]
        d.polygon(s([centre, a, b]), fill=ORE_FACES[i % len(ORE_FACES)])
    d.polygon(s(outline), outline=(40, 44, 50, 255), width=6 * SCALE)
    # Rust specks (iron oxide).
    for x, y, r in [(225, 220, 12), (300, 300, 10), (230, 310, 8), (310, 215, 7)]:
        d.ellipse(s([(x - r, y - r), (x + r, y + r)]), fill=RUST)
    return img.resize((SIZE, SIZE), Image.LANCZOS)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--out", default=str(HERE / "logo.png"))
    args = parser.parse_args()
    draw().save(args.out, optimize=True)
    print(args.out)


if __name__ == "__main__":
    main()
