# HUD, menu text and the gesture sheet for the concept screenshots.
import sys, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter

B = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
R = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
GOLD = (255, 176, 46)
CYAN = (90, 200, 255)
PINK = (255, 60, 150)
NAVY = (10, 16, 34)
WHITE = (235, 240, 250)


def F(sz, bold=True):
    return ImageFont.truetype(B if bold else R, sz)


def panel(d, box, fill=(8, 14, 30, 170), outline=(90, 200, 255, 120), r=14):
    d.rounded_rectangle(box, r, fill=fill, outline=outline, width=2)


def bar(d, x, y, w, h, frac, col, label):
    d.rounded_rectangle((x, y, x + w, y + h), h // 2, fill=(20, 30, 50, 200), outline=(*col, 160), width=2)
    d.rounded_rectangle((x + 3, y + 3, x + 3 + (w - 6) * frac, y + h - 3), (h - 6) // 2, fill=(*col, 230))
    d.text((x, y - 26), label, font=F(18), fill=WHITE)


BASE = dict(head=(0.5, 0.15), neck=(0.5, 0.26), ls=(0.40, 0.29), rs=(0.60, 0.29), le=(0.35, 0.44), re=(0.65, 0.44),
            lw=(0.34, 0.58), rw=(0.66, 0.58), lh=(0.44, 0.58), rh=(0.56, 0.58), lk=(0.43, 0.76), rk=(0.57, 0.76),
            la=(0.43, 0.94), ra=(0.57, 0.94))
BONES = [("neck", "ls"), ("neck", "rs"), ("ls", "le"), ("le", "lw"), ("rs", "re"), ("re", "rw"), ("ls", "lh"), ("rs", "rh"),
         ("lh", "rh"), ("lh", "lk"), ("lk", "la"), ("rh", "rk"), ("rk", "ra")]


def pose(**kw):
    p = dict(BASE)
    p.update(kw)
    return p


def shift(p, dx=0, dy=0):
    return {k: (v[0] + dx, v[1] + dy) for k, v in p.items()}


def figure(d, p, box, col=CYAN, w=7, alpha=255):
    x0, y0, x1, y1 = box
    s = min(x1 - x0, y1 - y0)
    ox = x0 + (x1 - x0 - s) / 2
    P = {k: (ox + v[0] * s, y0 + v[1] * s) for k, v in p.items()}
    for a, b in BONES:
        d.line([P[a], P[b]], fill=(*col, alpha), width=w)
    hx, hy = P["head"]
    r = s * 0.065
    d.ellipse((hx - r, hy - r, hx + r, hy + r), outline=(*col, alpha), width=w)
    for k in ("lw", "rw"):
        x, y = P[k]
        d.ellipse((x - w, y - w, x + w, y + w), fill=(*GOLD, alpha))
    return P


def arrow(d, a, b, col=GOLD, w=5, head=14):
    d.line([a, b], fill=col, width=w)
    ang = math.atan2(b[1] - a[1], b[0] - a[0])
    for s in (-1, 1):
        d.line([b, (b[0] - head * math.cos(ang + s * 0.5), b[1] - head * math.sin(ang + s * 0.5))], fill=col, width=w)


def burst(d, c, r, col=GOLD):
    for i in range(10):
        a = i * math.pi / 5
        d.line([(c[0] + math.cos(a) * r * 0.5, c[1] + math.sin(a) * r * 0.5), (c[0] + math.cos(a) * r, c[1] + math.sin(a) * r)],
               fill=col, width=3)


def gesture_sheet(out, bg_path):
    W, H = 1600, 900
    bg = Image.open(bg_path).convert("RGB").resize((W, H)).filter(ImageFilter.GaussianBlur(10))
    bg = Image.blend(bg, Image.new("RGB", (W, H), NAVY), 0.55).convert("RGBA")
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    d.text((60, 34), "QUANTUM WING", font=F(40), fill=GOLD)
    d.text((440, 46), "Your body is the controller: fly with your body, fire with your arms", font=F(24, False), fill=WHITE)
    cards = [
        ("Fly", "Lean or step left and right. Crouch to dive, stand tall to climb.",
         shift(pose(), 0.08), [("arrowx",)]),
        ("Bank", "Hold your arms out like wings and tilt them to turn hard.",
         pose(le=(0.27, 0.24), lw=(0.14, 0.19), re=(0.73, 0.34), rw=(0.86, 0.39)), [("tilt",)]),
        ("Boost", "Run in place. The faster you run, the faster you fly.",
         pose(lk=(0.40, 0.66), la=(0.43, 0.80), le=(0.33, 0.38), lw=(0.40, 0.30), re=(0.67, 0.40), rw=(0.62, 0.52)), [("up", "lk")]),
        ("Barrel roll", "Hop quickly to one side to dodge enemy fire.",
         shift(pose(lk=(0.40, 0.72), rk=(0.60, 0.72), la=(0.38, 0.86), ra=(0.62, 0.86)), -0.06, -0.05), [("hop",)]),
        ("Lasers", "Punch forward with either hand. Swap hands for rapid fire.",
         pose(re=(0.58, 0.38), rw=(0.53, 0.34)), [("burst", "rw")]),
        ("Ion sweep", "Swipe one arm across your body to cut a whole row of enemies.",
         pose(re=(0.72, 0.26), rw=(0.84, 0.18)), [("swipe",)]),
        ("Missiles", "Push both hands forward together. Up to four homing missiles.",
         pose(le=(0.43, 0.38), lw=(0.46, 0.33), re=(0.57, 0.38), rw=(0.54, 0.33)), [("burst", "lw"), ("burst", "rw")]),
        ("Shield", "Cross your forearms in front of your chest and hold.",
         pose(le=(0.36, 0.42), lw=(0.60, 0.30), re=(0.64, 0.42), rw=(0.40, 0.30)), [("ring",)]),
        ("Nova", "Raise both hands high, then pull them down hard. Clears the screen.",
         pose(le=(0.36, 0.14), lw=(0.38, 0.0), re=(0.64, 0.14), rw=(0.62, 0.0)), [("down",)]),
    ]
    cw, ch, gx, gy = 470, 226, 35, 18
    x0 = (W - (3 * cw + 2 * gx)) // 2
    y0 = 106
    for i, (title, text, p, marks) in enumerate(cards):
        cx = x0 + (i % 3) * (cw + gx)
        cy = y0 + (i // 3) * (ch + gy)
        weapon = i >= 4
        panel(d, (cx, cy, cx + cw, cy + ch), outline=(*(GOLD if weapon else CYAN), 150))
        fb = (cx + 10, cy + 14, cx + 210, cy + ch - 10)
        P = figure(d, p, fb, w=6)
        s = min(fb[2] - fb[0], fb[3] - fb[1])
        for m in marks:
            k = m[0]
            if k == "arrowx":
                y = P["neck"][1]
                arrow(d, (P["neck"][0] - 30, y - 22), (P["neck"][0] - 85, y - 22))
                arrow(d, (P["neck"][0] + 30, y - 22), (P["neck"][0] + 85, y - 22))
                arrow(d, (P["rh"][0] + 40, P["rh"][1] - 30), (P["rh"][0] + 40, P["rh"][1] + 30))
            elif k == "tilt":
                arrow(d, (P["lw"][0], P["lw"][1] - 12), (P["lw"][0] + 10, P["lw"][1] - 40))
                arrow(d, (P["rw"][0], P["rw"][1] + 12), (P["rw"][0] - 10, P["rw"][1] + 40))
            elif k == "up":
                arrow(d, (P["lk"][0] - 30, P["lk"][1] + 30), (P["lk"][0] - 30, P["lk"][1] - 20))
                arrow(d, (P["rk"][0] + 30, P["rk"][1] - 20), (P["rk"][0] + 30, P["rk"][1] + 30))
            elif k == "hop":
                arrow(d, (P["rh"][0] + 10, P["rh"][1] + 10), (P["rh"][0] + 75, P["rh"][1] - 20))
            elif k == "burst":
                burst(d, P[m[1]], 26)
            elif k == "swipe":
                d.arc((P["neck"][0] - 90, P["neck"][1] - 60, P["neck"][0] + 90, P["neck"][1] + 90), 200, 330, fill=GOLD, width=5)
                arrow(d, (P["neck"][0] - 70, P["neck"][1] - 20), (P["neck"][0] - 85, P["neck"][1] + 10))
            elif k == "ring":
                c = P["neck"]
                d.ellipse((c[0] - 70, c[1] - 55, c[0] + 70, c[1] + 85), outline=(90, 200, 255, 180), width=3)
            elif k == "down":
                arrow(d, (P["lw"][0] - 26, P["lw"][1] + 5), (P["lw"][0] - 26, P["lw"][1] + 80))
                arrow(d, (P["rw"][0] + 26, P["rw"][1] + 5), (P["rw"][0] + 26, P["rw"][1] + 80))
        tx = cx + 222
        d.text((tx, cy + 22), title, font=F(30), fill=GOLD if weapon else CYAN)
        d.text((tx, cy + 62), "WEAPON" if weapon else "FLIGHT", font=F(14), fill=(160, 175, 200))
        words, line, yy = text.split(), "", cy + 92
        for wd in words:
            t = (line + " " + wd).strip()
            if d.textlength(t, font=F(19, False)) > cw - 240:
                d.text((tx, yy), line, font=F(19, False), fill=WHITE); yy += 26; line = wd
            else:
                line = t
        d.text((tx, yy), line, font=F(19, False), fill=WHITE)
    d.text((60, H - 46), "Menus: hold your hand over a button for a second, as in Quantum Slice. Keyboard and mouse also work.",
           font=F(19, False), fill=(170, 185, 210))
    Image.alpha_composite(bg, ov).convert("RGB").save(out)


def hud(img_path, out, mode, inset_pose=None, locks=()):
    im = Image.open(img_path).convert("RGBA")
    W, H = im.size
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    # score and wave
    panel(d, (30, 26, 330, 112))
    d.text((52, 36), "SCORE", font=F(16), fill=(160, 180, 210))
    d.text((52, 56), "48,250", font=F(38), fill=WHITE)
    d.text((228, 40), "WAVE 6", font=F(18), fill=GOLD)
    d.text((228, 70), "x4 combo", font=F(18), fill=CYAN)
    # bars
    bar(d, W - 380, 58, 340, 26, 0.72 if mode != 'missiles' else 0.45, CYAN, "SHIELD")
    bar(d, W - 380, 120, 340, 26, 0.88, (120, 230, 140), "HULL")
    bar(d, W - 380, 182, 340, 26, 1.0 if mode == 'nova' else 0.6, GOLD, "NOVA CHARGE")
    # weapon strip
    names = [("Lasers", "punch"), ("Ion sweep", "swipe"), ("Missiles", "push both"), ("Shield", "cross arms"), ("Nova", "hands up, down")]
    act = {"battle": 0, "missiles": 2, "nova": 4}.get(mode, 0)
    bw, bx = 190, (W - 5 * 190 - 4 * 14) // 2
    for i, (n, g) in enumerate(names):
        x = bx + i * (bw + 14)
        on = i == act or (mode == 'missiles' and i == 3)
        panel(d, (x, H - 104, x + bw, H - 30), fill=(8, 14, 30, 200 if on else 140),
              outline=(*(GOLD if on else (90, 120, 160)), 230 if on else 120))
        d.text((x + 16, H - 96), n, font=F(22), fill=GOLD if on else WHITE)
        d.text((x + 16, H - 64), g, font=F(16, False), fill=(170, 190, 215))
    # crosshair
    cx, cy = W * 0.52, H * 0.40
    d.ellipse((cx - 26, cy - 26, cx + 26, cy + 26), outline=(*GOLD, 200), width=3)
    for a, b in [((cx - 40, cy), (cx - 30, cy)), ((cx + 30, cy), (cx + 40, cy)), ((cx, cy - 40), (cx, cy - 30)), ((cx, cy + 30), (cx, cy + 40))]:
        d.line([a, b], fill=(*GOLD, 200), width=3)
    for (lx, ly) in locks:
        x, y = lx * W, ly * H
        d.rectangle((x - 40, y - 40, x + 40, y + 40), outline=(*PINK, 230), width=3)
        d.text((x - 36, y + 44), "LOCK", font=F(16), fill=PINK)
    # camera inset with the player's tracked body
    iw, ih = 260, 195
    ix, iy = 30, H - 104 - ih - 20
    panel(d, (ix, iy, ix + iw, iy + ih), fill=(5, 10, 22, 210))
    if inset_pose:
        figure(d, inset_pose, (ix + 20, iy + 10, ix + iw - 20, iy + ih - 6), w=4)
    d.text((ix + 12, iy + 8), "YOU", font=F(14), fill=(160, 180, 210))
    if mode == 'missiles':
        d.text((W * 0.40, H * 0.13), "MISSILES x4", font=F(30), fill=PINK)
    if mode == 'nova':
        d.text((W * 0.43, H * 0.12), "NOVA!", font=F(46), fill=GOLD)
    Image.alpha_composite(im, ov).convert("RGB").save(out)


def menu(img_path, out):
    im = Image.open(img_path).convert("RGBA")
    W, H = im.size
    ov = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(ov)
    t = "QUANTUM WING"
    f = F(78)
    tw = d.textlength(t, font=f)
    d.text(((W - tw) / 2, 40), t, font=f, fill=GOLD)
    a = "كوانتم وينج"
    fa = ImageFont.truetype(B, 40)
    aw = d.textlength(a, font=fa, direction="rtl", language="ar")
    d.text(((W - aw) / 2, 140), a, font=fa, fill=WHITE, direction="rtl", language="ar")
    d.text(((W - d.textlength("Choose your ship", font=F(28, False))) / 2, 200), "Choose your ship", font=F(28, False), fill=(190, 205, 225))
    ships = [("NOOR", "Scout", "Fast, light shield", 0.20), ("SAQR", "Interceptor", "Balanced, twin lasers", 0.5),
             ("RAAD", "Gunship", "Slow, heavy shield, 6 missiles", 0.80)]
    for i, (n, k, desc, x) in enumerate(ships):
        on = n == "SAQR"
        bw = 330
        bx = x * W - bw / 2
        by = H - 200
        panel(d, (bx, by, bx + bw, by + 140), fill=(8, 14, 30, 200), outline=(*(GOLD if on else CYAN), 220 if on else 120))
        d.text((bx + 22, by + 14), n, font=F(34), fill=GOLD if on else WHITE)
        d.text((bx + 22 + d.textlength(n + "  ", font=F(34)), by + 26), k, font=F(20, False), fill=(170, 190, 215))
        d.text((bx + 22, by + 62), desc, font=F(19, False), fill=WHITE)
        if on:
            d.rounded_rectangle((bx + 22, by + 104, bx + 22 + (bw - 44) * 0.65, by + 114), 5, fill=GOLD)
            d.text((bx + 22, by + 118), "hold your hand here to pick", font=F(14, False), fill=(190, 200, 220))
    # hand cursor
    hx, hy = 0.5 * W + 120, H - 108
    d.ellipse((hx - 22, hy - 22, hx + 22, hy + 22), outline=(*GOLD, 255), width=4)
    d.ellipse((hx - 8, hy - 8, hx + 8, hy + 8), fill=(*GOLD, 255))
    Image.alpha_composite(im, ov).convert("RGB").save(out)


if __name__ == "__main__":
    src, dst = sys.argv[1], sys.argv[2]
    run_pose = pose(lk=(0.40, 0.66), la=(0.43, 0.80), re=(0.58, 0.38), rw=(0.53, 0.34))
    push = pose(le=(0.43, 0.38), lw=(0.46, 0.33), re=(0.57, 0.38), rw=(0.54, 0.33))
    nova = pose(le=(0.36, 0.14), lw=(0.38, 0.02), re=(0.64, 0.14), rw=(0.62, 0.02))
    if "gestures" in dst:
        gesture_sheet(dst, src)
    elif "battle" in src:
        hud(src, dst, "battle", run_pose)
    elif "missiles" in src:
        hud(src, dst, "missiles", push, locks=[(0.30, 0.31), (0.38, 0.49), (0.49, 0.30), (0.665, 0.47)])
    elif "nova" in src:
        hud(src, dst, "nova", nova)
    elif "hangar" in src:
        menu(src, dst)
    elif "gestures" in dst:
        gesture_sheet(dst, src)
