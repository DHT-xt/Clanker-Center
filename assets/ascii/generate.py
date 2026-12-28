"""Draws the application icon from characters, with the shape of native/logo.inc. Needs Pillow and Noto Sans Mono Bold.
"""
import math
import os

from PIL import Image, ImageDraw, ImageFont

STEPS = ".:-=+*%#@"
FONT = "/usr/share/fonts/noto/NotoSansMono-Bold.ttf"
BLUE = (92, 208, 255)


def mark(x, y):
    """Light and whether it is the blue pointer, or None outside. The tips of the teeth lie at distance 1."""
    d = math.hypot(x, y)
    if d > 1.02:
        return None
    lit = (-x - y) / d * .7071 if d else 0
    if d > .64:
        off = abs(math.remainder(math.atan2(y, x), math.pi / 6))
        if d > .79 and off > .172 - .055 * min(1, max(0, (d - .8) / .2)):
            return None
        return min(1, max(.5, .80 + .22 * lit)), False
    if .16 < x < .57 and abs(y) < (x - .16) * .42:
        return 1, True
    if .25 < d < .55 and not (x > 0 and abs(y) < x * .60):
        return min(1, max(.6, .92 + .14 * lit)), False
    return None


def icon(columns, size=1024):
    out = Image.new("RGBA", (size, size))
    draw = ImageDraw.Draw(out)
    # A small black terminal behind it, so it shows on light and dark desktops.
    draw.rounded_rectangle((0, 0, size - 1, size - 1), size * .2, (9, 9, 12, 255), (74, 76, 88, 255), round(size * .012))
    w, rows = size / columns, round(columns * .68)
    h = size / rows
    font = ImageFont.truetype(FONT, round(w / .6))
    radius, mid, letters = size * .435, size / 2, []
    for row in range(rows):
        for col in range(columns):
            cx, cy = (col + .5) * w, (row + .5) * h
            looks = [mark((cx + u * w - mid) / radius, (cy + v * h - mid) / radius) for v in (-.33, 0, .33) for u in (-.3, 0, .3)]
            full = [m for m in looks if m]
            if len(full) < 5:
                continue
            light = sum(m[0] for m in full) / len(full)
            blue = sum(m[1] for m in full) * 2 >= len(full)
            color = tuple(round(c * (.42 + .58 * light)) for c in (BLUE if blue else (246, 247, 252)))
            # A dim block behind each character keeps the silhouette when the icon is tiny.
            draw.rectangle((round(col * w), round(row * h), round((col + 1) * w) - 1, round((row + 1) * h) - 1), tuple(round(c * .30 + b * .70) for c, b in zip(color, (9, 9, 12))) + (255,))
            letters.append((cx, cy, STEPS[min(8, int(light * 9))], color))
    for x, y, char, color in letters:
        draw.text((x, y), char, font=font, fill=color + (255,), anchor="mm")
    return out


if __name__ == "__main__":
    here = os.path.dirname(os.path.abspath(__file__))
    fine, bold = icon(50), icon(42)
    for size in (512, 256, 128, 48):
        (fine if size > 256 else bold).resize((size, size), Image.LANCZOS).save(os.path.join(here, f"clanker-{size}.png"))
