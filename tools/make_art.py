# make_art.py <folder with the artwork> : launcher/art/page.jpg and launcher/game.ico from the user's pictures
import sys, io, struct, numpy as np
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
A = Path(sys.argv[1]); R = Path(__file__).resolve().parent.parent / 'launcher'; P = 'dead_to_rights_retribution_'
W, H = 1920, 1080
ban = Image.open(A / (P + 'main_banner.png')).convert('RGB')
def ramp(size, x0, x1):   # 0 left of x0, 255 right of x1
    v = np.clip((np.arange(size[0]) - x0) / max(1, x1 - x0), 0, 1); v = v * v * (3 - 2 * v)
    return np.tile(v, (size[1], 1))
K = H / ban.height
page = ban.crop((0, 0, int(W / K) + 1, ban.height)).resize((W, H), Image.LANCZOS)
# the right side: dark, scratched paper where the banner has its logo, its torn edges kept
rng = np.random.default_rng(3)
grain = rng.normal(0, 1, (H, W)).astype('f4')
scratch = np.asarray(Image.fromarray(rng.normal(0, 40, (12, W)).clip(-127, 127).astype('f4')).resize((W, H), Image.BICUBIC))
dark = 24 + grain * 5 + scratch * 0.10
dark = np.stack([dark * 1.03, dark, dark * 0.99], -1).clip(0, 255)
m = ramp((W, H), 1235, 1390)
edge = np.zeros(H); edge[62:H - 78] = 1; edge = np.convolve(np.pad(edge, 20, 'edge'), np.ones(41) / 41, 'valid')
m = m * edge[:, None]
base = np.asarray(page).astype('f4'); base = base * (1 - m[..., None]) + dark * m[..., None]
page = Image.fromarray(base.astype('u1'))
# the logo with the picture round it, top right
S = 1.13; box = (738, 150, 1524, 488); logo = ban.crop(box); logo = logo.resize((round(logo.width * S), round(logo.height * S)), Image.LANCZOS)
lw, lh = logo.size
# the bullet hole makes room for the version's line
l = np.asarray(logo).astype('f4'); yy, xx = np.mgrid[0:lh, 0:lw]; cx, cy = (1450 - box[0]) * S, (438 - box[1]) * S
hole = np.clip(1.9 - np.hypot((xx - cx) / 78, (yy - cy) / 62), 0, 1) * np.clip((yy - (cy - 84) + (xx - cx) * .16) / 16, 0, 1)
l = l * (1 - hole[..., None]) + np.clip(26 + rng.normal(0, 4, (lh, lw, 1)), 0, 255) * hole[..., None]; logo = Image.fromarray(l.clip(0, 255).astype('u1'))
fx = ramp((lw, lh), 0, 130)
fy = np.clip(np.minimum(np.arange(lh) / 40, (lh - 1 - np.arange(lh)) / 46), 0, 1)[:, None]
fr = np.clip((lw - 1 - np.arange(lw)) / 14, 0, 1)[None]
page.paste(logo, (W - lw - 16, 14), Image.fromarray((fx * fy * fr * 255).astype('u1')))
# its right edge, torn as on the banner
strip = ban.crop((1512, 0, 1536, 590)).resize((44, H), Image.LANCZOS); page.paste(strip, (W - 44, 0), Image.fromarray((ramp((44, H), 0, 26) * 255).astype('u1')))
# darker behind the section list and along the bottom, where the text sits
a = np.asarray(page).astype('f4'); x = np.arange(W)[None]; y = np.arange(H)[:, None]
lst = np.clip(1 - np.abs(x - 210) / 390, 0, 1) ** .6 * np.clip((y - 380) / 110, 0, 1) * np.clip((1060 - y) / 60, 0, 1)
bot = np.clip((y - 880) / 40, 0, 1) * np.clip((1062 - y) / 30, 0, 1)
a *= 1 - np.maximum(lst * .84, bot * .76)[..., None]
Image.fromarray(a.clip(0, 255).astype('u1')).save(R / 'art/page.jpg', quality=90, subsampling=0)

# the icon: Jack at the sizes that show him, the DTR badge at the small ones
def cut(name, round_):
    i = Image.open(A / (P + name)).convert('RGB'); g = np.asarray(i.convert('L')); ys, xs = np.where(g > 90)
    i = i.crop((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)); n = 4; mask = Image.new('L', (i.width * n, i.height * n)); d = ImageDraw.Draw(mask)
    b = (2, 2, mask.width - 3, mask.height - 3)
    d.ellipse(b, fill=255) if round_ else d.rounded_rectangle(b, radius=26 * n, fill=255)
    i.putalpha(mask.resize(i.size, Image.LANCZOS)); s = max(i.size); o = Image.new('RGBA', (s, s)); o.paste(i, ((s - i.width) // 2, (s - i.height) // 2)); return o
big, small = cut('square_character_icon.png', False), cut('round_dtr_logo_icon.png', True); out = []
for s in (16, 20, 24, 32, 40, 48, 64, 128, 256):
    b = io.BytesIO(); (small if s <= 40 else big).resize((s, s), Image.LANCZOS).save(b, 'PNG'); out.append((s, b.getvalue()))
at = 6 + 16 * len(out); head = struct.pack('<HHH', 0, 1, len(out)); data = b''
for s, b in out: head += struct.pack('<BBBBHHII', s % 256, s % 256, 0, 0, 1, 32, len(b), at + len(data)); data += b
(R / 'game.ico').write_bytes(head + data)
