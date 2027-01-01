"""Draws the Quantum Wing launcher icon (an original delta-wing ship over a starfield)
and writes every size the Android and PC builds use. Run from the repository root:
    python3 tools/icon/make_icon.py
"""
import math, random
from PIL import Image, ImageDraw, ImageFilter

S = 1024

def background():
    img = Image.new("RGB", (S, S))
    px = img.load()
    for y in range(S):
        for x in range(S):
            dx, dy = (x - S * 0.5) / S, (y - S * 0.42) / S
            d = math.sqrt(dx * dx + dy * dy)
            k = max(0.0, 1.0 - d * 1.6)
            px[x, y] = (int(8 + 40 * k * k), int(14 + 30 * k), int(36 + 70 * k))
    dr = ImageDraw.Draw(img)
    rnd = random.Random(7)
    for _ in range(170):
        x, y, r = rnd.uniform(0, S), rnd.uniform(0, S), rnd.choice([1.5, 2, 2.5, 3.5])
        c = rnd.randint(150, 255)
        dr.ellipse([x - r, y - r, x + r, y + r], fill=(c, c, min(255, c + 20)))
    return img

def ship(size, inset):
    """Foreground: ship only, transparent background, drawn inside the safe zone."""
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    glow = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    g = ImageDraw.Draw(glow)
    cx = S / 2
    sc = inset
    def P(x, y):
        return (cx + x * sc, S * 0.5 + y * sc)
    # engine glow
    for ex in (-0.11, 0.11):
        x, y = P(ex, 0.33)
        r = 0.09 * sc
        g.ellipse([x - r, y - r, x + r, y + r], fill=(255, 150, 50, 255))
    glow = glow.filter(ImageFilter.GaussianBlur(40 * sc / S * 2))
    img.alpha_composite(glow)
    d = ImageDraw.Draw(img)
    gold, gold_d, hull, hull_d, cyan = (247, 176, 48), (190, 118, 20), (226, 232, 242), (150, 162, 184), (90, 220, 255)
    # wings
    d.polygon([P(0, -0.05), P(-0.44, 0.27), P(-0.40, 0.32), P(-0.08, 0.24)], fill=gold)
    d.polygon([P(0, -0.05), P(0.44, 0.27), P(0.40, 0.32), P(0.08, 0.24)], fill=gold_d)
    # wing tip cannons
    for s in (-1, 1):
        d.polygon([P(s * 0.40, 0.00), P(s * 0.425, 0.00), P(s * 0.435, 0.30), P(s * 0.39, 0.30)], fill=hull_d)
    # body
    d.polygon([P(0, -0.42), P(-0.085, 0.05), P(-0.14, 0.31), P(0.14, 0.31), P(0.085, 0.05)], fill=hull)
    d.polygon([P(0, -0.42), P(0.085, 0.05), P(0.14, 0.31), P(0, 0.31)], fill=hull_d)
    # canopy
    d.polygon([P(0, -0.22), P(-0.045, -0.04), P(0, 0.02), P(0.045, -0.04)], fill=cyan)
    # engines
    for ex in (-0.11, 0.11):
        x, y = P(ex, 0.33)
        r = 0.045 * sc
        d.ellipse([x - r, y - r, x + r, y + r], fill=(255, 235, 190))
    return img

def main():
    bg = background()
    fg = ship(S, S * 0.62)          # adaptive icon: keep inside the 66% safe zone
    full = bg.convert("RGBA")
    full.alpha_composite(ship(S, S * 0.8))
    legacy = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 1, S - 1], radius=int(S * 0.2), fill=255)
    legacy.paste(full, (0, 0), mask)
    res = "android/app/src/main/res"
    for name, n in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
        a = int(n * 2.25)
        legacy.resize((n, n), Image.LANCZOS).save(f"{res}/mipmap-{name}/ic_launcher.png")
        bg.resize((a, a), Image.LANCZOS).save(f"{res}/mipmap-{name}/ic_launcher_background.png")
        fg.resize((a, a), Image.LANCZOS).save(f"{res}/mipmap-{name}/ic_launcher_foreground.png")
    legacy.resize((256, 256), Image.LANCZOS).save("platform/pc/linux/quantum-wing.png")
    legacy.save("platform/pc/windows/quantum-wing.ico", sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    legacy.resize((512, 512), Image.LANCZOS).save("docs/icon.png")

if __name__ == "__main__":
    main()
