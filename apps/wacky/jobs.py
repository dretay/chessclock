"""Wacky machine's jobs: the end of the bottom row (on the left), where the last ball flicks the switch,
and what the switch does. Each job: its fixed bits (static), the wire from the switch to it (wire), its
moving bits (draw: e, the seconds since the switch, below 0 before; now, the app's clock, for what moves
anyway), and where the confetti bursts from."""
import math

from appkit import font
from parts import Item, Motion, BR, H, S2, V, BALLS, METAL, METAL_LO, WOOD, WOOD_LO, ease, mix
from PIL import Image, ImageDraw


class Job:
    title = goal = say = ""
    centre = (96, 360)
    secs = 3.2                                   # (how long it takes, after the switch)

    def __init__(self, rng): self.rng = rng
    def wire(self): return [(36, 462)]
    def static(self, d): pass
    def sprites(self, fx): pass
    def draw(self, fx, e, now): pass


class Light(Job):
    title, goal, say = "THE LIGHT", "turn on a light", "The ball flicks the switch, and… the light comes on!"
    centre = (96, 330)

    def wire(self): return [(36, 462), (36, 286), (96, 286), (96, 300)]
    def static(self, d): d.rectangle((90, 300, 102, 314), fill=(110, 110, 120))

    def draw(self, fx, e, now):
        on = e >= 0; fx.group(); fx.shade(512 if on else 256)
        if on:
            g = ease(e / 0.3); fx.alpha(int(70 * g)); fx.dot(96, 330, 60, (255, 236, 150)); fx.alpha(int(110 * g)); fx.dot(96, 330, 34, (255, 240, 170)); fx.alpha(256)
        fx.dot(96, 330, 17, (255, 238, 140) if on else (200, 206, 214)); fx.dot(91, 325, 4, (255, 255, 240) if on else (236, 240, 244))
        fx.shade(256)


class Flag(Job):
    title, goal, say = "THE FLAG", "raise a flag", "The ball flicks the switch, and up goes the flag. Hooray!"
    centre = (100, 320)

    def static(self, d):
        d.rectangle((58, 458, 82, 472), fill=(110, 110, 120)); d.line((70, 458, 70, 300), fill=(200, 200, 206), width=4)
        d.ellipse((65, 293, 75, 303), fill=(230, 190, 60))

    def draw(self, fx, e, now):
        top = 444 - 136 * ease(e / 2.4) if e >= 0 else 444
        fx.group(); pts = []
        for i in range(5): pts.append((72 + i * 11, top + 2 * math.sin(i * 1.3 - now * 6) * (i / 4)))
        for i in range(4, -1, -1): pts.append((72 + i * 11, top + 28 + 2 * math.sin(i * 1.3 - now * 6) * (i / 4)))
        for i in range(4):
            fx.poly([pts[i], pts[i + 1], pts[8 - i], pts[9 - i]], (220, 50, 50) if i % 2 == 0 else (250, 250, 250))


class Flower(Job):
    title, goal, say = "THE FLOWER", "water a flower", "The ball flicks the switch, the watering can tips, and the flower grows!"
    centre = (65, 380)

    def wire(self): return [(36, 462), (36, 300), (150, 300), (150, 318)]

    def static(self, d):
        d.polygon([(44, 438), (86, 438), (80, 470), (50, 470)], fill=(200, 110, 70)); d.rectangle((42, 434, 88, 442), fill=(180, 96, 60))
        d.ellipse((47, 432, 83, 440), fill=(110, 80, 56)); d.line((150, 300, 150, 318), fill=METAL, width=3)

    def draw(self, fx, e, now):
        on = e >= 0
        tip = math.radians(-35) * ease(e / 0.5) if on else 0.0
        fx.group(); c, s = math.cos(tip), math.sin(tip)
        rot = lambda px, py: (150 + px * c - py * s, 330 + px * s + py * c)
        fx.poly([rot(-20, -14), rot(20, -14), rot(20, 14), rot(-20, 14)], (90, 150, 210))
        fx.poly([rot(-20, -6), rot(-50, -18), rot(-50, -13), rot(-20, 2)], (90, 150, 210))
        fx.line(*rot(-14, -14), *rot(14, -14), 3, (70, 120, 180))
        if on and 0.5 < e < 2.8:
            sx, sy = rot(-50, -16); fx.group()
            for i in range(6):
                ph = ((e * 3 + i / 6) % 1); fx.dot(sx + (65 - sx) * ph * 0.95, sy + (436 - sy) * ph, 2.2, (90, 160, 240))
        g = ease((e - 0.8) / 1.6) if on else 0.0
        fx.group()
        if g > 0:
            top = 436 - 62 * g
            fx.line(65, 436, 65, top, 3, (60, 150, 60)); fx.ell(57, 436 - 26 * g, 8 * g, 3.5 * g, (70, 170, 70), -0.4)
            b = ease((e - 2.2) / 0.8)
            if b > 0:
                for i in range(6):
                    a = i * math.pi / 3; fx.dot(65 + 9 * b * math.cos(a), top + 9 * b * math.sin(a), 6 * b, (240, 110, 170))
                fx.dot(65, top, 5 * b, (250, 210, 60))


class Toast(Job):
    title, goal, say = "THE TOASTER", "make toast", "The ball flicks the switch, and… POP! The toast is ready."
    centre = (96, 400)

    def wire(self): return [(36, 462), (36, 448), (54, 448)]

    def static(self, d):
        d.rounded_rectangle((54, 426, 140, 470), radius=10, fill=(196, 200, 210), outline=(140, 146, 160), width=2)
        for x0 in (70, 100): d.rectangle((x0, 424, x0 + 22, 429), fill=(60, 60, 66))
        d.rectangle((140, 444, 148, 452), fill=(60, 60, 66))

    def draw(self, fx, e, now):
        fx.group()
        if e >= 0: lift = 60 * math.sin(math.pi * e / 0.9) if e < 0.9 else 24 + 6 * math.exp(-(e - 0.9) * 4) * math.cos((e - 0.9) * 18)
        else: lift = 0.0
        for x0 in (72, 102):
            top = 418 - lift
            fx.poly([(x0, 428), (x0 + 18, 428), (x0 + 18, top + 6), (x0 + 14, top), (x0 + 4, top), (x0, top + 6)], (222, 170, 100))
            fx.poly([(x0 + 2, 428), (x0 + 16, 428), (x0 + 16, top + 7), (x0 + 13, top + 3), (x0 + 5, top + 3), (x0 + 2, top + 7)], (240, 208, 150))


class Cake(Job):
    title, goal, say = "THE BIRTHDAY CAKE", "blow out candles", "The ball flicks the switch, the fan blows, and… out go the candles! Happy birthday!"
    centre = (90, 370)
    CANDLES = (62, 78, 94, 110)

    def wire(self): return [(166, 462)]

    def static(self, d):
        d.line((28, 468, 140, 468), fill=(220, 220, 230), width=4)
        d.rounded_rectangle((36, 430, 132, 466), radius=4, fill=(240, 170, 190)); d.rectangle((36, 430, 132, 438), fill=(255, 240, 245))
        d.rounded_rectangle((52, 404, 116, 430), radius=4, fill=(150, 100, 70)); d.rectangle((52, 404, 116, 411), fill=(255, 240, 245))
        for i, x in enumerate(range(40, 130, 12)): d.ellipse((x, 434 + (i % 2) * 3, x + 7, 440 + (i % 2) * 3), fill=(255, 240, 245))
        for i, x in enumerate(self.CANDLES):
            c = BALLS[i % len(BALLS)]; d.rectangle((x - 3, 384, x + 3, 404), fill=c); d.line((x - 3, 390, x + 3, 386), fill=(255, 255, 255), width=2)
            d.line((x, 384, x, 380), fill=(40, 40, 40), width=1)
        d.line((166, 438, 166, 466), fill=METAL_LO, width=3); d.line((156, 466, 176, 466), fill=METAL_LO, width=3)
        d.ellipse((152, 410, 180, 438), outline=(110, 116, 130), width=2)

    def draw(self, fx, e, now):
        from parts import flame
        on = e >= 0; spin = e * 25 if on else 0.4
        fx.group(); fx.ell(166, 424, 2.6, 11, (150, 160, 176), spin); fx.ell(166, 424, 2.6, 11, (150, 160, 176), spin + math.pi / 2); fx.dot(166, 424, 2.5, (90, 96, 110))
        for i, x in enumerate(self.CANDLES):
            out_at = 0.5 + 0.35 * (len(self.CANDLES) - 1 - i)
            fx.group()
            if not on or e < out_at: flame(fx, x, 380, 6, now + i, -6 * ease(e / 0.4) if on else 0.0)
            elif e < out_at + 1.4:
                k = (e - out_at) / 1.4; fx.alpha(int(160 * (1 - k)))
                for j in range(3): fx.dot(x - 4 * k + 2 * math.sin(k * 9 + j), 376 - 30 * k - j * 6, 2 + 2 * k, (170, 170, 176))
                fx.alpha(256)
        if on and e < 2.4:
            fx.group(); fx.alpha(110)
            for j, y in enumerate((372, 382, 392)):
                q = (e * 1.6 + j * 0.33) % 1; x = 146 - 80 * q
                fx.line(x, y, x - 14, y, 1.4, (255, 255, 255))
            fx.alpha(256)


class Goldfish(Job):
    title, goal, say = "THE GOLDFISH", "feed the goldfish", "The ball flicks the switch, the food tips out, and the goldfish swims up for its dinner. Yum!"
    centre = (80, 400)
    secs = 3.8

    def wire(self): return [(150, 462), (150, 300), (130, 300)]

    def static(self, d):
        d.line((24, 470, 140, 470), fill=WOOD_LO, width=4)
        d.ellipse((40, 392, 120, 470), fill=(206, 232, 246))
        d.rectangle((40, 392, 120, 404), fill=(0, 0, 0, 0))
        d.ellipse((40, 392, 120, 470), outline=(160, 196, 214), width=2)
        d.rectangle((38, 390, 122, 403), fill=(0, 0, 0, 0)); d.ellipse((54, 398, 106, 408), outline=(160, 196, 214), width=2)
        for i in range(14): x = 54 + i * 4; d.ellipse((x, 458 - (i % 3), x + 5, 463 - (i % 3)), fill=BALLS[i % len(BALLS)])
        d.line((130, 300, 130, 312), fill=METAL, width=3)

    def draw(self, fx, e, now):
        on = e >= 0
        a = math.radians(125) * ease(e / 0.5) if on else 0.0
        c, s = math.cos(a), math.sin(a); rot = lambda px, py: (130 + px * c - py * s, 314 + px * s + py * c)
        fx.group()
        fx.poly([rot(-8, 0), rot(8, 0), rot(8, 26), rot(-8, 26)], (240, 200, 60)); fx.poly([rot(-8, 8), rot(8, 8), rot(8, 16), rot(-8, 16)], (220, 70, 50))
        mx, my = rot(0, 27)
        if on and 0.4 < e < 3.2:
            fx.group()
            for i in range(10):
                ph = (e * 1.2 + i / 10) % 1
                fx.dot(mx + (i - 5) * 1.6 * ph + 8 * math.sin(i * 3.1) * ph, my + (404 - my) * min(1.0, ph * 1.3) + (12 * (ph - 0.77) if ph > 0.77 else 0), 1.6, (200, 120, 60))
        # the fish
        eat = on and 1.0 < e < 3.4
        if eat: fxp, fyp = 94 + 5 * math.sin(now * 3), 412 + 3 * math.sin(now * 5); d = 1 if math.cos(now * 3) > 0 else -1
        else: fxp, fyp = 80 + 22 * math.sin(now * 0.8), 438 + 6 * math.sin(now * 1.3); d = 1 if math.cos(now * 0.8) > 0 else -1
        fx.group(); fx.ell(fxp, fyp, 10, 6, (250, 130, 30))
        fx.poly([(fxp - d * 8, fyp), (fxp - d * 17, fyp - 6), (fxp - d * 17, fyp + 6)], (250, 150, 50))
        fx.dot(fxp + d * 5, fyp - 2, 1.5, (20, 20, 20))
        if eat or (on and e > 3.4):
            fx.group(); fx.alpha(160)
            for i in range(3):
                q = (now * 0.9 + i / 3) % 1; fx.ring(fxp + d * 10 + 2 * math.sin(q * 9), fyp - 6 - 22 * q, 1.5 + q, 1, (240, 250, 255))
            fx.alpha(256)


class LaunchRocket(Job):
    title, goal, say = "THE ROCKET", "launch a rocket", "The ball flicks the switch: 3, 2, 1… blast off! Up goes the rocket!"
    centre = (90, 440)

    def wire(self): return [(60, 462)]

    def static(self, d):
        d.rectangle((56, 460, 124, 470), fill=(110, 110, 120))
        for y in range(380, 460, 12): d.line((132, y, 140, y + 12), fill=(196, 90, 70), width=2); d.line((140, y, 132, y + 12), fill=(196, 90, 70), width=2)
        d.line((132, 376, 132, 460), fill=(196, 90, 70), width=2); d.line((140, 376, 140, 460), fill=(196, 90, 70), width=2)

    def draw(self, fx, e, now):
        on = e >= 0
        rise = 0.0 if not on or e < 0.9 else 260 * (e - 0.9) ** 2
        shake = 1.2 * math.sin(now * 60) if on and 0.2 < e < 0.9 else 0.0
        if on and e > 0.1:
            fx.group(); fx.alpha(150)
            for i in range(8):
                q = ((e * 1.1 + i / 8) % 1); side = 1 if i % 2 else -1
                fx.dot(90 + side * (6 + 34 * q), 458 - 10 * q, 4 + 9 * q, (226, 226, 230))
            fx.alpha(256)
        y = 380 - rise
        if y < -80: return
        x = 90 + shake
        fx.group()
        if on and e > 0.5:
            fx.shade(512); fl = 12 + 6 * math.sin(now * 40) + min(20, rise * 0.1)
            fx.ell(x, y + 82 + fl / 2, 6, fl, (255, 180, 50)); fx.ell(x, y + 80 + fl / 3, 3, fl * 0.6, (255, 250, 200)); fx.shade(256)
        fx.poly([(x - 10, y + 16), (x + 10, y + 16), (x + 10, y + 74), (x - 10, y + 74)], (240, 240, 246))
        fx.poly([(x - 10, y + 16), (x + 10, y + 16), (x, y - 4)], (220, 50, 50))
        fx.poly([(x - 10, y + 54), (x - 10, y + 76), (x - 20, y + 80), (x - 20, y + 66)], (220, 50, 50))
        fx.poly([(x + 10, y + 54), (x + 10, y + 76), (x + 20, y + 80), (x + 20, y + 66)], (220, 50, 50))
        fx.poly([(x - 6, y + 74), (x + 6, y + 74), (x + 4, y + 80), (x - 4, y + 80)], (90, 90, 100))
        fx.dot(x, y + 34, 5, (90, 150, 220)); fx.dot(x - 1.5, y + 32.5, 1.8, (220, 240, 255))


class Cat(Job):
    title, goal, say = "THE SLEEPING CAT", "wake up the cat", "The ball flicks the switch, the alarm clock rings… and the cat jumps up! Good morning, cat!"
    centre = (92, 420)
    FUR, DARK = (236, 150, 70), (200, 110, 40)

    def wire(self): return [(154, 462)]

    def static(self, d):
        d.ellipse((36, 452, 148, 474), fill=(150, 100, 190)); d.ellipse((44, 452, 140, 466), fill=(176, 130, 210))
        d.line((146, 458, 142, 466), fill=(60, 60, 66), width=3); d.line((162, 458, 166, 466), fill=(60, 60, 66), width=3)

    def sprites(self, fx):
        img = Image.new("RGBA", (16, 18), (0, 0, 0, 0)); ImageDraw.Draw(img).text((2, 0), "z", font=font(15, True), fill=(90, 100, 150, 255))
        fx.sprite(101, img)

    def draw(self, fx, e, now):
        ring = e >= 0 and e < 2.6
        sx = 154 + (2 * math.sin(now * 60) if ring else 0)
        fx.group()
        fx.dot(sx - 9, 432, 5, (220, 180, 60)); fx.dot(sx + 9, 432, 5, (220, 180, 60))
        fx.dot(sx, 446, 13, (220, 50, 50)); fx.dot(sx, 446, 10, (250, 250, 246))
        fx.line(sx, 446, sx, 439, 1.6, (30, 30, 30)); fx.line(sx, 446, sx + 5, 446, 1.6, (30, 30, 30))
        if ring:
            fx.group(); fx.shade(512)
            for i in range(2):
                q = (e * 2 + i / 2) % 1; fx.alpha(int(200 * (1 - q))); fx.ring(sx, 440, 16 + 18 * q, 1.6, (250, 200, 60))
            fx.alpha(256); fx.shade(256)
        fx.group()
        if e < 0.25:                                                          # asleep, curled up
            fx.ell(118, 452, 14, 4, self.DARK, -0.2)
            fx.ell(94, 446, 30, 13, self.FUR); fx.ell(98, 442, 12, 5, self.DARK)
            fx.dot(66, 447, 11, self.FUR)
            fx.poly([(57, 440), (60, 430), (66, 438)], self.FUR); fx.poly([(66, 437), (72, 428), (74, 439)], self.FUR)
            fx.line(60, 447, 64, 448, 1.3, (60, 40, 30)); fx.line(68, 448, 72, 447, 1.3, (60, 40, 30))
            q = (now * 0.4) % 1
            fx.group(); fx.spr(101, 74 + 12 * q, 412 - 26 * q); fx.spr(101, 80 + 12 * ((q + 0.5) % 1), 412 - 26 * ((q + 0.5) % 1))
            return
        j = min(1.0, (e - 0.25) / 0.6); up = 58 * math.sin(math.pi * j) if j < 1 else 0.0
        if j < 1:                                                             # jumping: stretched out, eyes wide
            y = 440 - up
            fx.ell(94, y, 32, 10, self.FUR); fx.line(124, y - 2, 140, y - 14, 4, self.FUR)
            fx.dot(64, y - 4, 11, self.FUR)
            fx.poly([(55, y - 11), (57, y - 24), (64, y - 13)], self.FUR); fx.poly([(64, y - 13), (71, y - 24), (73, y - 11)], self.FUR)
            for x in (60, 68): fx.dot(x, y - 6, 3, (255, 255, 255)); fx.dot(x, y - 6, 1.6, (20, 20, 20))
            for x in (74, 106): fx.line(x, y + 6, x - 4, y + 16, 3, self.FUR); fx.line(x + 8, y + 6, x + 12, y + 16, 3, self.FUR)
            if e < 1.4: fx.line(64, y - 40, 64, y - 30, 3, (220, 50, 50)); fx.dot(64, y - 25, 2, (220, 50, 50))
            return
        fx.line(108, 452, 126, 424 + 3 * math.sin(now * 2), 4, self.FUR)        # awake, sitting up
        fx.ell(96, 440, 20, 16, self.FUR); fx.ell(96, 446, 10, 8, (250, 220, 180))
        fx.dot(84, 418, 12, self.FUR)
        fx.poly([(75, 411), (77, 398), (84, 408)], self.FUR); fx.poly([(84, 408), (91, 398), (93, 411)], self.FUR)
        for x in (80, 88): fx.dot(x, 416, 3, (255, 255, 255)); fx.dot(x, 416, 1.6, (20, 20, 20))
        fx.dot(84, 422, 1.6, (220, 110, 120))
        for dy in (-1, 2): fx.line(70, 421 + dy, 78, 421, 0.8, (90, 70, 60)); fx.line(90, 421, 98, 421 + dy, 0.8, (90, 70, 60))


class Bell(Job):
    title, goal, say = "THE SCHOOL BELL", "ring the school bell", "The ball flicks the switch, and… DING-A-LING! School's out!"
    centre = (96, 340)

    def wire(self): return [(36, 462), (36, 300), (86, 300)]

    def static(self, d):
        d.rectangle((86, 296, 106, 310), fill=METAL_LO)
        d.rounded_rectangle((28, 398, 162, 458), radius=3, fill=(52, 96, 70), outline=WOOD, width=4)
        d.text((40, 406), "ABC", font=font(18, True), fill=(236, 240, 236)); d.text((40, 430), "1 2 3", font=font(16, True), fill=(236, 240, 236))
        d.text((112, 412), "☺", font=font(22), fill=(236, 240, 236))

    def draw(self, fx, e, now):
        on = e >= 0 and e < 3.0
        a = 0.35 * math.sin(e * 16) * (1 - e / 3.0) if on else 0.0
        c, s = math.cos(a), math.sin(a); rot = lambda px, py: (96 + px * c - py * s, 312 + px * s + py * c)
        fx.group()
        fx.poly([rot(-6, 2), rot(6, 2), rot(12, 20), rot(20, 34), rot(-20, 34), rot(-12, 20)], (220, 170, 60))
        fx.poly([rot(-20, 32), rot(20, 32), rot(20, 36), rot(-20, 36)], (190, 140, 40)); fx.poly([rot(-4, 6), rot(0, 6), rot(-8, 26), rot(-11, 26)], (250, 214, 120))
        cl = -a * 1.6; fx.line(*rot(0, 6), 96 + 30 * math.sin(cl), 312 + 30 * math.cos(cl), 1.6, (90, 80, 60)); fx.dot(96 + 32 * math.sin(cl), 312 + 32 * math.cos(cl), 4, (90, 80, 60))
        if on:
            fx.group(); fx.shade(512)
            for i in range(3):
                q = (e * 1.6 + i / 3) % 1; fx.alpha(int(200 * (1 - q))); fx.ring(96, 326, 26 + 40 * q, 2, (250, 210, 90))
            fx.alpha(256); fx.shade(256)


class Curtains(Job):
    title, goal, say = "THE CURTAINS", "open the curtains", "The ball flicks the switch, the curtains open, and… good morning, sun!"
    centre = (95, 360)
    secs = 3.6
    NIGHT, DAWN, DAY = (24, 34, 80), (250, 170, 130), (150, 204, 244)

    def wire(self): return [(170, 462), (170, 292), (164, 292)]

    def static(self, d):
        d.rectangle((30, 300, 160, 440), fill=self.NIGHT)
        for x, y in ((50, 316), (92, 330), (130, 312), (70, 350), (146, 352), (112, 300 + 44)): d.ellipse((x - 1, y - 1, x + 1, y + 1), fill=(240, 240, 220))
        d.rectangle((26, 296, 164, 444), outline=WOOD, width=5); d.rectangle((20, 440, 170, 448), fill=WOOD_LO)
        d.line((22, 292, 168, 292), fill=(120, 90, 60), width=3); d.ellipse((18, 288, 26, 296), fill=(120, 90, 60)); d.ellipse((164, 288, 172, 296), fill=(120, 90, 60))

    def draw(self, fx, e, now):
        on = e >= 0
        o = ease(e / 0.9) if on else 0.0
        if on and e > 0.3:
            k = ease((e - 0.3) / 2.8)
            sky = mix(self.NIGHT, self.DAWN, min(1.0, k * 2)) if k < 0.5 else mix(self.DAWN, self.DAY, (k - 0.5) * 2)
            fx.group(); fx.poly([(31, 301), (159, 301), (159, 439), (31, 439)], sky)
            sy = 420 - 80 * k; fx.shade(512); fx.alpha(int(90 * min(1.0, k * 3))); fx.dot(116, sy, min(26.0, 14 + 60 * k), (255, 230, 150)); fx.alpha(256); fx.dot(116, sy, 15, mix((250, 120, 60), (255, 220, 90), k)); fx.shade(256)
            fx.poly([(31, 439), (31, 414), (90, 402), (159, 412), (159, 439)], mix((20, 40, 30), (80, 150, 80), k))
        fx.group()
        for side in (0, 1):
            x0, x1 = (30, 96 - 52 * o) if side == 0 else (94 + 52 * o, 160)
            w = (x1 - x0) / 4
            for i in range(4):
                fx.poly([(x0 + i * w, 296), (x0 + (i + 1) * w, 296), (x0 + (i + 1) * w, 442), (x0 + i * w, 442)], (180, 40, 60) if i % 2 == 0 else (150, 30, 50))
            fx.dot((x0 if side == 0 else x1), 296, 3, (220, 180, 60))


class Cereal(Job):
    title, goal, say = "THE CEREAL", "pour the cereal", "The ball flicks the switch, the box tips, and… crunch! Breakfast is served."
    centre = (80, 420)
    secs = 3.8

    def __init__(self, rng):
        super().__init__(rng)
        self.spots = [(rng.uniform(56, 104), rng.uniform(430, 446) - max(0.0, 8 - abs(80 - x) * 0.3)) for x in [rng.uniform(56, 104) for _ in range(34)]]

    def wire(self): return [(170, 462), (170, 384), (152, 384)]

    def static(self, d):
        d.line((24, 470, 150, 470), fill=WOOD_LO, width=4)
        d.line((118, 380, 160, 380), fill=WOOD_LO, width=4); d.line((156, 382, 168, 394), fill=METAL_LO, width=3)
        d.line((112, 446, 130, 420), fill=(200, 200, 210), width=3); d.ellipse((126, 414, 136, 424), fill=(200, 200, 210))

    def draw(self, fx, e, now):
        on = e >= 0
        a = -1.75 * ease(e / 0.5) if on else 0.0
        if on and 0.5 < e < 2.8: a += 0.05 * math.sin(now * 30)
        c, s = math.cos(a), math.sin(a); rot = lambda px, py: (122 + px * c - py * s, 378 + px * s + py * c)
        fx.group()
        fx.poly([rot(0, 0), rot(30, 0), rot(30, -44), rot(0, -44)], (220, 60, 50)); fx.poly([rot(0, -30), rot(30, -30), rot(30, -22), rot(0, -22)], (250, 210, 60))
        mx, my = rot(15, -10); fx.dot(mx, my, 6, (250, 240, 220)); fx.dot(mx, my, 3, (230, 160, 70))
        ox, oy = rot(15, -44)
        n = len(self.spots); fx.group()
        for i, (px, py) in enumerate(self.spots):
            s0 = 0.55 + i * 0.06
            if not on or e < s0: continue
            k = min(1.0, (e - s0) / 0.35)
            x, y = ox + (px - ox) * k, oy + (py - oy) * k * k
            fx.dot(x, y, 3.4, (226, 170, 80)); fx.dot(x, y, 1.2, (170, 110, 40))
        fx.group()
        fx.poly([(44, 440), (116, 440), (108, 456), (94, 466), (66, 466), (52, 456)], (246, 246, 252))
        fx.poly([(47, 446), (113, 446), (111, 450), (49, 450)], (90, 140, 220))


JOBS = {"light": Light, "flag": Flag, "flower": Flower, "toast": Toast, "cake": Cake, "goldfish": Goldfish, "rocket": LaunchRocket,
        "cat": Cat, "bell": Bell, "curtains": Curtains, "cereal": Cereal}


class Ending(Item):
    """The bottom row's end, on the left: the switch, and the job."""
    SWU = 84

    def __init__(self, x0, d, S, rng, kind):
        super().__init__(x0, d, S, rng); self.kind = kind; self.job = JOBS[kind](rng)
        self.title, self.goal, self.say = self.job.title, self.job.goal, self.job.say
        self.build_title = "THE SWITCH AND " + self.title
        self.build_say = "And at the end, a switch. The machine's job: to %s!" % self.goal
        self.confetti = [(rng.uniform(-1, 1), rng.uniform(-1.2, -0.4), rng.choice(BALLS)) for _ in range(26)]

    def box(self): return (0, S2 - 120, self.x0 + 4, H)

    def static(self, d):
        S = self.S; self.plank(d, 0, S, 96, S)
        x = self.X(self.SWU)
        d.line([(x - 5, S + BR + 1), (x - 5, 462)] + self.job.wire(), fill=(60, 60, 70), width=2, joint="curve")
        d.rounded_rectangle((x - 16, S - 18, x + 6, S + BR + 1), radius=3, fill=(240, 240, 236), outline=(150, 150, 150), width=2)
        self.job.static(d)

    def sprites(self, fx): self.job.sprites(fx)

    def plan(self, t, colour):
        self.t_in, self.c_in = t, colour; S = self.S
        self.inb = Motion(t, 0, S).roll(self.SWU - BR - 17, S, V)
        self.t_on = self.inb.t + 0.25
        self.t_done = self.t_on + self.job.secs
        return self.t_done, None

    def draw(self, fx, t):
        S = self.S; x = self.X(self.SWU)
        on = t is not None and t >= self.t_on
        k = 0.0 if t is None else ease((t - self.t_on + 0.25) / 0.2)
        fx.group(); fx.line(x - 5, S - 10, x - 5 + self.d * (-9 + 18 * k), S - 24, 3, (200, 60, 50))
        if t is not None and t >= self.t_in: self.ball(fx, self.inb.at(t), self.c_in)
        e = (t - self.t_on) if on else -1.0
        self.job.draw(fx, e, self.now)
        if on:
            q = e - 0.4
            if 0 < q < 2.6:
                fx.group(); cx, cy = self.job.centre
                for vx, vy, col in self.confetti:
                    px, py = cx + vx * 160 * q, cy + vy * 260 * q + 140 * q * q
                    if 0 < px < 290 and 284 < py < H: fx.poly([(px - 2.5, py - 1.5), (px + 2.5, py - 1.5), (px + 2.5, py + 1.5), (px - 2.5, py + 1.5)], col)
