"""Finish the Staunton renders and bake the static materials at panel resolution.

One little-endian file shared by the C clock and Pillow preview. Each square
has 16 colours, the case and models each have 256. All palettes are BGRX.
Keep full 8-bit coverage for the kit's layer blitter.
"""
import os
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
INPUT = Path(os.getenv("CHESS_OUTPUT", "/tmp/chess-set"))
rng = np.random.default_rng(1858)


def grid(width, height, scale=2):
    y, x = np.indices((height * scale, width * scale), dtype=np.float32)
    return (x + .5) / scale, (y + .5) / scale


def photo(rgb, scale=2):
    h, w = rgb.shape[:2]
    return Image.fromarray(np.clip(rgb + .5, 0, 255).astype('uint8')).resize(
        (w // scale, h // scale), Image.Resampling.LANCZOS)


def noise(x, y):
    """Continuous value noise. The two coordinates can be warped independently."""
    field = rng.normal(size=(256, 256)).astype('f')
    i, j = np.floor(x).astype(int), np.floor(y).astype(int)
    u, v = x - i, y - j
    u, v = u*u*(3-2*u), v*v*(3-2*v)
    def row(k):
        return field[k % 256, i % 256]*(1-u) + field[k % 256, (i+1) % 256]*u
    return row(j)*(1-v) + row(j+1)*v


def grain(u, v):
    # Wavy annual rings, veins along the grain and short, dark open pores.
    v = v + 4*noise(u/97, v/71) + 1.4*noise(u/42, v/23) + .23*noise(u/7, v/6)
    rings = v*.76 + 1.85*noise(u/83, v/11)
    pores = np.maximum(0, noise(u/3.5, v/.55)-.56)
    return (7*noise(u/75, v/17) + 4*noise(u/39, v/3.6) + 5*noise(u/12, v/1.1)
            + 4*np.sin(rings) - 14*np.maximum(0, np.sin(rings)-.55)**.5 - 10*pores + 4)


def bell(d, radius):
    return np.exp(-(d/radius)**2)


def board():
    x, y = grid(480, 480)
    i, j = (x//60).astype(int), (y//60).astype(int)
    maple = (i+j) % 2 == 0
    # Cut each square from a different part of the same two boards.
    u = np.where(maple, x, y) + rng.uniform(0, 1300, (8, 8))[j, i]
    v = np.where(maple, y, x) + rng.uniform(0, 490, (8, 8))[j, i]
    g = grain(u, v) + rng.normal(0, 3.7, (8, 8))[j, i]
    g *= np.where(maple, .82, 1.35)
    color = np.where(maple[..., None], [207, 159, 105], [115, 64, 39]) + g[..., None]*[1, .86, .69]
    light = 1.04 - .18*((x-205)**2+(y-170)**2)/152000
    color *= light[..., None]
    color += bell(x*.85 + y - 205, 152)[..., None]*[13, 16, 19]
    # Chamfered seams, a narrow shadow from the case and burnished edges.
    bevel = 1 - .19*((x % 60 > 59.5) | (y % 60 > 59.5)) + .086*((x % 60 < .5) | (y % 60 < .5))
    return photo(color * (bevel*(1-.31*np.exp((x-480)/4)))[..., None])


def inside(x, y, cx, cy, w, h, radius):
    """Signed distance in pixels, positive inside a rounded milling cut."""
    u, v = abs(x-cx)-w/2+radius, abs(y-cy)-h/2+radius
    return radius - np.hypot(np.maximum(0,u), np.maximum(0,v)) - np.minimum(0, np.maximum(u,v))


def brass(value):
    v = value[..., None]
    return [43, 21, 9] + v*[224, 163, 84] + np.maximum(0, v-.81)*[36, 131, 211]


def cabinet():
    x, y = grid(320, 480)
    surface = grain(y*.8, x*.66 + y*.024 + 4*np.sin(y/105+x/25))
    img = [89, 43, 24] + surface[..., None]*[1.24, .86, .53]
    img *= (1.02 - .27*y/480 + .15*bell(x+y/3-110, 105))[..., None]
    img += (12*bell(x+y*.3-78, 25))[..., None]
    def paint(mask, color):
        img[mask] = color if np.ndim(color) < 3 else color[mask]

    # Rolled case edges and a pair of fine inlaid fillets.
    d = inside(x, y, 160, 240, 318, 479, 9)
    edge = np.where((x < 12) | (y < 12), 1, -.6)
    img += (40*edge*bell(d-3, 1.7))[..., None]
    img *= (1 - .83*bell(np.maximum(d, .6)-.6, 1.45))[..., None]
    glint = .67+.42*np.sin(x*.052+y*.027)
    paint(abs(d-8) < 1.35, [48, 22, 11])
    paint(abs(d-8.4) < .51, brass(glint))
    paint(abs(d-10.5) < .4, brass(glint*.64))

    for cy in (123, 295, 427.5):
        tray = cy > 375
        dy = y - cy
        d = inside(x, y, 160, cy, 272, 77 if tray else 160, 9 if tray else 23)
        # Lighting along the bevel follows the surface normal.
        ny, nx = np.gradient(d, .5)
        sun = .68*ny + .43*nx
        img *= (1-.63*bell(d+sun*3, 4.4))[..., None]
        paint((d > -2.5) & (d < -1), brass(.36-.3*sun))
        paint(d >= -1, [32, 15, 7])
        spec = .78+.20*np.sin(.056*x+.038*y)+.36*bell(x-.52*dy-104, 19)
        paint(d >= .45, brass(spec+.41*sun))
        if tray:
            paint(d > 1.55, [36, 20, 11])
            fibres = rng.normal(size=x.shape)*17 + 4*noise(x/4, y/3)
            felt = [32, 93, 74] + fibres[..., None]*[.78, 1, .88]
            shadow = 1-.69*bell(d-3, 5)-.22*bell(dy+30, 15)-.14*abs(x-160)/136
            paint(d > 3, felt*shadow[..., None])
            continue
        paint(d > 1.65, brass(.38*spec+.22*sun))
        paint(d > 3, brass(.75*spec-.27*sun))
        paint(d > 4.35, [41, 28, 21])
        paint(d > 5, brass(.38-.31*sun))
        paint(d > 6.5, [24, 19, 16])
        # Two satin ivory cards, shaded by the lip of the aperture.
        light = 1-.34*bell(d-8, 6.8)-.057*bell(d-8, 21)
        light += .026*bell(x+dy*.44-84, 40) - .065*(dy >= 0) - .024*dy/80
        card = light[..., None]*[243, 231, 204] + rng.normal(0, 1.55, x.shape)[..., None]
        paint(d > 8.5, card)
        paint((d > 8) & (abs(dy) < 1), [55, 39, 27])
        # Pair of brass pivot barrels with narrow dark end caps.
        for cx in (37, 283):
            dx = x-cx
            paint((abs(dx)<6) & (abs(dy)<9), [37, 25, 17])
            paint((abs(dx)<5) & (abs(dy)<8),
                  brass(.38+.73*bell(dy+4, 2.4)+.36*bell(dy-6, 1.4)+.12*np.cos(dx)))
            paint((abs(dx)>3) & (abs(dx)<4) & (abs(dy)<8), [66, 39, 18])

    for cx, cy, angle in [(24,23,.5), (296,23,-.73), (16,381,1.2), (304,381,.81)]:
        dx, dy = x-cx, y-cy
        r = np.hypot(dx,dy)
        paint(r<6.5, [39, 19, 10])
        paint(r<5.4, brass(.66-.065*(dx+dy)+.57*bell(r-4.7,.52)))
        paint((r<4.5) & (abs(dx*np.cos(angle)+dy*np.sin(angle))<.85), [50, 26, 12])
    return photo(img)


def plunger():
    x,y = grid(90,28,4)
    dx = x-45
    d = inside(x, y, 45, 7, 78, 14, 4)
    stem = (abs(dx)<10) & (y>7)
    value = .22+.92*bell(dx+5, 2.9)+.64*bell(dx-7, 1.4)+.29*bell(dx, 2)
    top = (.6+.54*bell(dx+23, 9)+.34*bell(dx-30, 5)+.2*np.sin(x/6)
           + .22*np.sin(x*3.14)*(abs(y-7)<3) + .54*bell(y-2, 1) - .44*bell(y-12, 1))
    color = brass(np.where(d>0, top, value))
    alpha = np.where((d>0) | stem, 255, 129*bell(np.minimum(0,d+2), 2)*(y>6))
    color[(d<=0) & ~stem] = [21, 9, 3]
    return photo(np.dstack((color,alpha)), 4)


def model(side, piece):
    img = Image.open(INPUT / (side+piece+'.png')).convert('RGBA')
    n = img.width
    x,y = grid(60,60,n//60)
    # A tight contact shadow and the broad penumbra of the window. Fade the
    # outer edge to zero before the next square (dirty rectangles end here).
    if piece == 'F':
        # After checkmate the foot and the collar rest on the board.
        contact = .75*bell(x-11, 6)*bell(y-50, 2.7) + .61*bell(x-42, 7)*bell(y-51, 2.4)
        shadow = Image.new('RGBA', img.size, (24,9,3))
        opacity = contact + (1-contact)*.57*bell(x-30, 25)*bell(y-49, 5)
        fade = np.clip((30-abs(x-30))/4, 0, 1)
        shadow.putalpha(Image.fromarray((opacity*fade*255).astype('uint8')))
        shadow.alpha_composite(img)
        return shadow
    radius = dict(K=18.5, Q=18, R=17.5, B=16.7, N=17.5, P=14)[piece]
    dy = y-50.6
    r = np.hypot(x-30, dy*2.95)
    shade = .84*bell(np.maximum(0, r-radius+1), 3.7)
    cast = .5*bell(x-38, radius*1.18)*bell(dy-1, 6.6)
    fade = np.clip(np.minimum(30-abs(x-30), 60-y)/3, 0, 1)
    shadow = Image.new('RGBA', img.size, (24,9,3))
    shadow.putalpha(Image.fromarray(((shade+cast*(1-shade))*fade*255).astype('uint8')))
    # Occlusion near the silhouette helps boxwood read against maple.
    if side == 'light':
        edge = img.getchannel('A').filter(ImageFilter.GaussianBlur(n/38))
        rgb = np.array(img)
        rgb[:,:,:3] = rgb[:,:,:3]*(.31+.74*np.asarray(edge)[:,:,None]/255)
        img = Image.fromarray(rgb)
    shadow.alpha_composite(img)
    return shadow


def indexed(img, colors=256):
    p = img.convert('RGB').quantize(colors)
    palette = bytes(p.getpalette()).ljust(3*colors, b'\0')
    return Image.frombytes('RGB', (colors,1), palette).tobytes('raw','BGRX'), p.tobytes()


def veneer(img):
    # Store adjacent pixels in one byte. Local palettes allow the soft falloff
    # of the window light to vary across the board without losing fine grain.
    out = bytearray()
    for y in range(0,480,60):
        for x in range(0,480,60):
            palette, raw = indexed(img.crop((x,y,x+60,y+60)),16)
            indices = np.frombuffer(raw, 'uint8')
            out += palette + (indices[::2] | indices[1::2] << 4).tobytes()
    return out


if __name__ == '__main__':
    art = veneer(board())
    palette, data = indexed(cabinet())
    # The minute aperture reuses the centre of the hour aperture.
    keep = np.ones((480,320), dtype=bool)
    keep[235:355,40:280] = False
    art += palette + np.frombuffer(data, 'uint8')[keep.ravel()].tobytes()
    surfaces = [plunger()]
    for side in ('light','dark'):
        for kind in 'KQRBNP':
            piece = model(side, kind)
            if side == 'light' and kind == 'N':
                piece.save(ROOT/'tools'/'knight.png')
            surfaces.append(piece.resize((60,60), Image.Resampling.LANCZOS))
    for side in ('light', 'dark'):
        surfaces.append(model(side, 'F').resize((60,60), Image.Resampling.LANCZOS))
    # All layers have a multiple of 60 pixels, so flatten them into one atlas.
    atlas = Image.frombytes('RGBA', (60,882), b''.join(s.tobytes() for s in surfaces))
    palette, pixels = indexed(atlas)
    art += palette + pixels + atlas.getchannel('A').tobytes()
    (ROOT/'c'/'chess.bin').write_bytes(art)
