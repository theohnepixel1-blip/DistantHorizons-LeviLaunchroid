#!/usr/bin/env python3
"""Generate the 16x16 block textures and the mod icon.

The textures are deliberately low-contrast and colour-stable: at LOD distance
they are averaged by the mip chain, so a noisy texture turns into mud.
"""
from __future__ import annotations

import math
import random
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
TEXTURES = ROOT / "resources" / "textures" / "blocks"
ICON = ROOT / "resources" / "icon.png"


def clamp(value: float) -> int:
    return max(0, min(255, int(value)))


def shade(colour: tuple[int, int, int], factor: float) -> tuple[int, int, int]:
    return tuple(clamp(channel * factor) for channel in colour)


def mix(a: tuple[int, int, int], b: tuple[int, int, int], t: float) -> tuple[int, int, int]:
    return tuple(clamp(a[i] * (1.0 - t) + b[i] * t) for i in range(3))


def noise_texture(name: str, base, accent, seed: int, style: str, alpha: int = 255) -> None:
    rng = random.Random(seed)
    image = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    pixels = image.load()

    for y in range(16):
        for x in range(16):
            colour = base
            amount = rng.random()

            if style == "grass_side":
                edge = 3 + (1 if (x * 7 + seed) % 5 == 0 else 0)
                colour = accent if y < edge else base
                if y < edge and rng.random() < 0.25:
                    colour = shade(colour, 1.12)
            elif style == "planks":
                colour = shade(base, 0.82) if y % 5 == 0 else base
                amount = 0.35 + rng.random() * 0.4
            elif style == "bark":
                amount = 0.25 + 0.7 * rng.random() if x % 4 else 0.1
            elif style == "rings":
                distance = math.hypot(x - 7.5, y - 7.5)
                ring = math.sin(distance * 2.2) * 0.5 + 0.5
                colour = mix(base, accent, ring * 0.55)
                amount = 0.45 + rng.random() * 0.2
            elif style == "leaves":
                amount = rng.random()
                if amount > 0.9:
                    colour = shade(base, 0.55)
                elif amount < 0.12:
                    colour = shade(base, 1.22)
            elif style == "water":
                wave = math.sin(x * 0.9 + y * 0.4 + seed) * 0.5 + 0.5
                colour = mix(base, accent, wave * 0.6)
                amount = 0.4 + rng.random() * 0.25
            elif style == "ice":
                streak = math.sin(x * 0.7 + y * 1.3)
                colour = mix(base, accent, max(0.0, streak) * 0.5)
                amount = 0.45 + rng.random() * 0.15
            elif style == "stone":
                amount = 0.3 + rng.random() * 0.5
                if (x + y * 3 + seed) % 13 == 0:
                    colour = shade(base, 0.72)
            elif style == "cobble":
                cell = ((x // 4) * 7 + (y // 4) * 5 + seed) % 4
                colour = mix(base, accent, 0.15 + cell * 0.12)
                amount = 0.4 + rng.random() * 0.35
                if x % 4 == 0 or y % 4 == 0:
                    colour = shade(base, 0.6)
            elif style == "gravel":
                cell = ((x // 2) * 3 + (y // 2) * 5 + seed) % 5
                colour = mix(base, accent, cell * 0.16)
                amount = 0.35 + rng.random() * 0.4

            factor = 0.88 + amount * 0.24
            if style == "snow":
                factor = 0.95 + amount * 0.07
            final = shade(colour, factor)
            pixels[x, y] = (*final, alpha)

    image.save(TEXTURES / f"{name}.png")


def build_textures() -> None:
    TEXTURES.mkdir(parents=True, exist_ok=True)
    specs = [
        ("grass_top", (104, 168, 66), (126, 190, 78), 11, "noise", 255),
        ("grass_side", (124, 98, 64), (104, 168, 66), 12, "grass_side", 255),
        ("dirt", (124, 98, 64), (96, 76, 52), 13, "noise", 255),
        ("stone", (130, 130, 134), (106, 106, 112), 14, "stone", 255),
        ("cobblestone", (114, 114, 118), (82, 82, 88), 15, "cobble", 255),
        ("sand", (224, 210, 158), (202, 186, 134), 16, "noise", 255),
        ("gravel", (136, 130, 128), (100, 96, 96), 17, "gravel", 255),
        ("snow", (242, 248, 252), (218, 230, 242), 18, "snow", 255),
        ("ice", (152, 198, 234), (124, 176, 222), 19, "ice", 235),
        ("water", (52, 102, 194), (38, 82, 166), 20, "water", 190),
        ("log_side", (96, 72, 44), (60, 44, 28), 21, "bark", 255),
        ("log_top", (170, 132, 82), (122, 92, 56), 22, "rings", 255),
        ("leaves", (64, 126, 50), (42, 94, 34), 23, "leaves", 255),
        ("planks", (164, 130, 80), (132, 102, 60), 24, "planks", 255),
        ("clay", (158, 164, 174), (132, 138, 150), 25, "noise", 255),
        ("deepslate", (74, 76, 80), (52, 54, 60), 26, "stone", 255),
    ]
    for spec in specs:
        noise_texture(*spec)


def build_icon() -> None:
    size = 64
    image = Image.new("RGB", (size, size), (110, 160, 220))
    draw = ImageDraw.Draw(image)

    for y in range(size):
        t = y / (size - 1)
        colour = (
            clamp(74 + t * 108),
            clamp(128 + t * 74),
            clamp(196 + t * 34),
        )
        draw.line([(0, y), (size, y)], fill=colour)

    draw.ellipse((44, 6, 55, 17), fill=(255, 240, 178))
    draw.ellipse((46, 8, 53, 15), fill=(255, 250, 220))

    # Far mountains with snow caps.
    draw.polygon([(0, 40), (12, 22), (22, 33), (34, 18), (48, 31), (64, 24), (64, 64), (0, 64)],
                 fill=(126, 138, 156))
    draw.polygon([(12, 22), (17, 29), (12, 29), (8, 33), (6, 30)], fill=(240, 248, 255))
    draw.polygon([(34, 18), (40, 27), (34, 27), (29, 32), (27, 28)], fill=(240, 248, 255))

    # Green hills.
    draw.polygon([(0, 46), (10, 38), (22, 44), (34, 36), (48, 45), (64, 40), (64, 64), (0, 64)],
                 fill=(92, 158, 66))
    draw.polygon([(0, 52), (16, 45), (30, 51), (44, 44), (64, 50), (64, 64), (0, 64)],
                 fill=(70, 132, 54))

    # River.
    draw.polygon([(36, 64), (42, 52), (46, 46), (50, 46), (47, 53), (44, 64)], fill=(64, 118, 206))
    draw.line([(40, 61), (47, 49)], fill=(150, 200, 240), width=1)

    # Trees.
    for x, y, scale in ((8, 40, 1), (13, 43, 1), (52, 38, 1), (57, 41, 1)):
        draw.rectangle((x, y, x + 1, y + 4), fill=(86, 62, 38))
        draw.rectangle((x - 2, y - 2, x + 3, y + 1), fill=(48, 104, 40))
        draw.rectangle((x - 1, y - 4, x + 2, y - 2), fill=(58, 118, 46))

    ICON.parent.mkdir(parents=True, exist_ok=True)
    image.resize((256, 256), Image.Resampling.NEAREST).save(ICON)


if __name__ == "__main__":
    build_textures()
    build_icon()
    print(f"textures: {len(list(TEXTURES.glob('*.png')))} in {TEXTURES}")
    print(f"icon: {ICON}")
