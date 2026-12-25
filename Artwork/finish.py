"""Post-processes the raw renders into the images the plugin embeds. python finish.py <renders> <assets>"""
import sys
from PIL import Image, ImageFilter, ImageChops, ImageEnhance
src, dst = sys.argv[1], sys.argv[2]
def bloom(im, r, k):
    hot = im.convert('RGB').point(lambda v: max(0, v - 190) * 3)
    return ImageChops.screen(im, ImageEnhance.Brightness(ImageChops.add(hot.filter(ImageFilter.GaussianBlur(r)), hot.filter(ImageFilter.GaussianBlur(r * 4)))).enhance(k))
hero = Image.open(f'{src}/hero.png').convert('RGB'); hero = bloom(hero, hero.width / 160, .55)
ImageEnhance.Contrast(hero).enhance(1.12).save(f'{dst}/hero.jpg', quality=88)
bloom(Image.open(f'{src}/hub.png').convert('RGB'), 5, .25).save(f'{dst}/hub.jpg', quality=92)
logo = Image.open(f'{src}/logo.png').convert('RGBA'); pad = 20                    # white keyline, cobalt outer keyline, soft glow
L = Image.new('RGBA', (logo.width + pad * 2, logo.height + pad * 2)); L.paste(logo, (pad, pad)); a = L.split()[3]
grow = lambda m, n: m.filter(ImageFilter.MaxFilter(n)).filter(ImageFilter.GaussianBlur(.8))
def layer(mask, col): i = Image.new('RGBA', L.size, col + (255,)); i.putalpha(mask); return i
o = layer(grow(a, 17).filter(ImageFilter.GaussianBlur(9)).point(lambda v: int(v * .8)), (10, 70, 255))
for n, c in ((15, (4, 10, 34)), (9, (28, 84, 240)), (5, (240, 248, 255))): o = Image.alpha_composite(o, layer(grow(a, n), c))
o = Image.alpha_composite(o, L); o.crop(o.getbbox()).save(f'{dst}/logo.png')
import os
for n in ('knob', 'bigknob', 'blades', 'jack'):
    if not os.path.exists(f'{src}/{n}.png'): continue
    i = Image.open(f'{src}/{n}.png').convert('RGBA'); (i.crop(i.getbbox()) if n == 'blades' else i).save(f'{dst}/{n}.png')
