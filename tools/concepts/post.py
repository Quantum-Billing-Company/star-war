# Bloom + vignette for the raw renders. python3 post.py in.png out.png
import sys, numpy as np
from PIL import Image, ImageFilter
im = Image.open(sys.argv[1]).convert('RGB')
a = np.asarray(im).astype(np.float32) / 255
lum = a.max(axis=2, keepdims=True)
bright = np.clip((lum - 0.6) / 0.4, 0, 1) * a
b = Image.fromarray((bright * 255).astype(np.uint8))
w = im.width
glow = np.zeros_like(a)
for r, k in [(w / 300, 0.6), (w / 100, 0.5), (w / 35, 0.45)]:
    glow += np.asarray(b.filter(ImageFilter.GaussianBlur(r))).astype(np.float32) / 255 * k
out = 1 - (1 - a) * (1 - np.clip(glow, 0, 1))
h = im.height
yy, xx = np.mgrid[0:h, 0:w]
d = np.sqrt(((xx - w / 2) / (w / 2)) ** 2 + ((yy - h / 2) / (h / 2)) ** 2)
out *= (1 - 0.28 * np.clip(d - 0.55, 0, 1) ** 1.5)[..., None]
Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8)).save(sys.argv[2])
