#!/usr/bin/env python3
"""Generate WebP/AVIF regression fixtures for add-webp-avif-image-support.

Produces (relative to the repo root, committed):
  examples/modern-still.webp     - odd-sized RGB still
  examples/modern-alpha.webp     - RGBA still with a translucent area
  examples/modern-animated.webp  - three-frame animation
  examples/modern-still.avif     - odd-sized RGB still
  examples/modern-alpha.avif     - RGBA still with a translucent area
  examples/modern-animated.avif  - three-frame animation

Regenerate with: python tools/generate_sample_modern_images.py
Requires Pillow with WebP and AVIF support.
"""

import os

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXAMPLES = os.path.join(ROOT, "examples")


def pattern(size, background, accent):
    image = Image.new("RGBA", size, background)
    draw = ImageDraw.Draw(image)
    draw.rectangle([0, 0, size[0] // 2, size[1] // 2], fill=accent)
    draw.rectangle([size[0] // 2, size[1] // 2, size[0] - 1, size[1] - 1],
                   fill=(0, 0, 0, 255))
    return image


def save_stills(name, size):
    rgb = pattern(size, (220, 40, 40, 255), (255, 255, 255, 255)).convert("RGB")
    rgb.save(os.path.join(EXAMPLES, f"modern-still.{name}"), quality=90)
    rgba = pattern(size, (40, 160, 60, 160), (255, 255, 0, 96))
    rgba.save(os.path.join(EXAMPLES, f"modern-alpha.{name}"), quality=90)


def save_animation(name, size):
    frames = []
    for color in [(255, 0, 0, 255), (0, 255, 0, 160), (0, 0, 255, 96)]:
        image = Image.new("RGBA", size, color)
        ImageDraw.Draw(image).rectangle(
            [2, 2, size[0] - 3, size[1] - 3], outline=(255, 255, 255, 255))
        frames.append(image)
    frames[0].save(os.path.join(EXAMPLES, f"modern-animated.{name}"),
                   save_all=True, append_images=frames[1:], duration=120, loop=0)


def main():
    os.makedirs(EXAMPLES, exist_ok=True)
    save_stills("webp", (37, 23))
    save_stills("avif", (35, 21))
    save_animation("webp", (24, 20))
    save_animation("avif", (26, 22))
    for name in ("modern-still.webp", "modern-alpha.webp", "modern-animated.webp",
                 "modern-still.avif", "modern-alpha.avif", "modern-animated.avif"):
        print("wrote", os.path.join(EXAMPLES, name))


if __name__ == "__main__":
    main()
