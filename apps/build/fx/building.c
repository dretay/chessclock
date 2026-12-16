/* Oblique projection. A storey is 36 pixels, a structural bay 50.
   Sunlight from the top left catches the lintels and steel flange edges. */
static const Color masonry[] = {0xb85438, 0xd39a59, 0xae392a, 0xe1d6c3, 0x597486};
static void pane(int x, int y, int w, int h, int seed, int tower) {
    int on = hash2(seed, 19) % 9 < 6;
    rect(x - 2, y - 2, w + 4, h + 5, paint(0x523933));
    rect(x - 1, y - 1, w + 2, h + 2, paint(tower ? 0x1a303f : 0xf3e1c4));
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            float t = (float)j / h;
            float reflection = noise((x + i) * .016f, (y + j) * .023f);
            Color day = grad(0x265474, 0x9ad6e2, (tower ? .86f : .52f) + reflection * .32f - t * .53f);
            if (j > h - 6 + grain((x + i) / 6, 12, 3)) day = grad(day, 0x233e4b, .45f);
            if (((x + i + y + j * 2) % 91) < 10) day = grad(day, 0xeaffe9, .21f);
            Color night = on ? grad(0xffe6a3, 0xef8f38, t) : grad(0x10203a, 0x35567a, t);
            if (i < 2 || j < 3) {
                day = grad(day, 0x111e31, .46f);
                night = grad(night, 0x452116, .35f);
            }
            if (j > h - 5 && hash2((i + seed) / 5, y) % 4 == 0) night = grad(night, 0x19172d, .55f);
            pixel(x + i, y + j, env(night, day));
        }
    Color frame = paint(tower ? 0x253e50 : 0xe4d6bb);
    rect(x, y + 5, w, 1, frame);
    for (int i = w / (tower ? 3 : 2); i < w - 3; i += w / (tower ? 3 : 2)) rect(x + i, y, 1, h, frame);
    if (!tower) {
        rect(x - 3, y + h + 1, w + 6, 2, paint(0xf9e6c9));
        wash(x - 1, y + h + 3, w + 6, 2, 0x261a1a, .52f);
    }
}

static void facade(int x, int y, int kind, int bay, int f, int bays) {
    Color wall = masonry[kind];
    int tower = kind == 4;
    for (int j = 0; j < 36; j++)
        for (int i = 0; i < 50; i++) {
            int row = j / 4, col = (i + x + row % 2 * 5) / 10;
            int n = grain(i + x, j + y, 4) + grain(col, row + y, 5);
            if (kind < 3 && (j % 4 == 3 || (i + x + row % 2 * 5) % 10 == 0)) n = 25;
            if (kind > 2) n /= 2;
            if (i < 2 || j < 5) n -= 28;
            pixel(x + i, y + j, paint(tint(wall, n)));
        }
    if (kind == 2 && !f && bay != bays - 1) {
        rect(x + 4, y + 3, 42, 33, paint(0x461f19));
        rect(x + 6, y + 5, 38, 30, paint(0xb5271d));
        for (int i = 6; i < 35; i += 5) rect(x + 6, y + i, 38, 1, paint(0x7e1716));
        for (int i = 9; i <= 34; i += 9) rect(x + i, y + 12, 6, 5, env(0xffb85c, 0x263b49));
        rect(x + 2, y + 3, 46, 2, paint(0xffe7c1));
    } else if (!f && bay == bays / 2 + (kind == 2 ? 2 : 0)) {
        rect(x + 9, y + 4, 32, 32, paint(0x362824));
        pane(x + 13, y + 8, 24, 23, x + y, 1);
        rect(x + 24, y + 7, 2, 28, paint(0xab9b7a));
        rect(x + 11, y + 30, 28, 5, paint(0x373136));
        rect(x + 3, y + 2, 44, 4, paint(0xded4bc));
        rect(x + 5, y + 6, 43, 2, paint(0x442e21));
        rect(x + 22, y + 21, 6, 2, 0xe5bc63);
    } else {
        int width = tower ? 46 : kind == 1 ? 34 : kind == 3 ? 30 : 26;
        pane(x + (50 - width) / 2, y + (tower ? 3 : 7), width, tower ? 29 : 21, bay + f * 13, tower);
        if (kind == 3 && f && bay % 2 == 0) {
            rect(x + 4, y + 32, 44, 4, paint(0x74655c));
            rect(x + 3, y + 30, 44, 3, paint(0xf5e4ca));
            for (int i = 5; i < 47; i += 4) rect(x + i, y + 20, 1, 10, paint(0x2d2e34));
            rect(x + 4, y + 20, 43, 2, paint(0x292d36));
            rect(x + 6, y + 25, 8, 5, paint(0xa95332));
            disk(x + 10, y + 23, 4, paint(0x657338));
        }
    }
    if (tower || kind == 3) {
        rect(x, y, 50, 2, paint(tower ? 0x293d50 : 0xa8896e));
        rect(x, y, 1, 36, paint(0xf7eddc));
    }
    if (kind == 1 || kind == 2) {
        rect(x, y, 50, 2, paint(0xf2dac0));
        rect(x, y + 2, 50, 1, paint(0x773d2b));
        if (bay == 0 || bay == bays - 1) rect(x + (bay ? 46 : 0), y, 4, 36, paint(0xf6d7ad));
    }
}

static void frame(int x, int y, int bays) {
    int w = bays * 50;
    for (int i = 0; i <= w; i += 50) {
        rect(x + i + 26, y - 9, 4, 37, paint(0x66322b));
        rect(x + i + 27, y - 9, 1, 37, paint(0xb45832));
        stroke(x + i, y + 35, x + i + 28, y + 26, 3, paint(0x392a26));
        stroke(x + i, y + 1, x + i + 28, y - 8, 3, paint(0x934829));
        if (i < w) {
            stroke(x + i + 28, y - 7, x + i + 78, y + 25, 1.7f, paint(0x693829));
            stroke(x + i + 78, y - 7, x + i + 28, y + 25, 1.7f, paint(0x693829));
        }
    }
    rect(x + 26, y - 9, w + 4, 5, paint(0x89442a));
    rect(x + 26, y - 9, w + 4, 1, paint(0xf4ab68));
    for (int j = 0; j < 9; j++) rect(x + 3 * j, y + 34 - j, w, 2, paint(tint(0x837365, -j * 3)));
    for (int i = 0; i <= w; i += 50) {
        rect(x + i - 2, y, 5, 36, paint(0x5f291e));
        rect(x + i - 2, y, 3, 36, paint(0xc35027));
        rect(x + i - 2, y, 1, 36, paint(0xffaf65));
        rect(x + i - 4, y + 33, 9, 3, paint(0x622c20));
        rect(x + i - 3, y + 3, 7, 5, paint(0x883322));
        pixel(x + i, y + 6, paint(0xfed399));
    }
    rect(x - 2, y, w + 5, 6, paint(0x50231c));
    rect(x - 2, y + 1, w + 5, 3, paint(0xb44323));
    rect(x - 2, y, w + 5, 1, paint(0xffae65));
    rect(x - 2, y + 4, w + 5, 1, paint(0xe4753c));
}

static void rooftop(int x, int y, int w, int kind, int roof) {
    int cx = x + w / 2;
    if (!kind) {
        if (roof == 2) {
            rect(cx + 71, y - 40, 13, 32, paint(0x813323));
            rect(cx + 70, y - 42, 16, 4, paint(0x57352b));
            for (int i = 0; i < 28; i++) {
                stroke(cx + i, y - 34 - i * .33f, cx + 108 + i, y - i * .33f, 2,
                       paint(tint(0x4b3940, i % 4 == 0 ? -14 : 2)));
            }
        }
        for (int s = -1; s < roof; s += 2) {
            for (int i = 0; i < 100; i++) {
                int h = 32 - i * 32 / 100;
                rect(cx + i * s, y - h, 1, h, paint(0xe1c7a4));
            }
            stroke(cx, y - 32, cx + s * 107, y + 2, 7, paint(0x533435));
            stroke(cx, y - 35, cx + s * 107, y - 1, 4, paint(0x983822));
            stroke(cx, y - 37, cx + s * 107, y - 3, 1.5f, paint(0xf29351));
            stroke(cx, y - 29, cx + s * 104, y + 4, 2, paint(0xffe9c5));
        }
        return;
    }
    for (int j = 0; j < 10; j++) rect(x - 4 + j * 3, y - 8 - j, w + 8, 2, paint(tint(0x787677, -j)));
    for (int j = 0; j < 29; j++) rect(x + w + 4 + j, y - 8 - j / 3, 1, 8, paint(0x50484a));
    rect(x - 4, y - 8, w + 8, 8, paint(0xada397));
    rect(x - 4, y - 8, w + 8, 2, paint(0xffedcf));
    rect(x - 4, y - 3, w + 8, 3, paint(0x594d46));
    wash(x + 1, y, w, 4, 0x170f16, .32f);
    if (roof < 2) return;
    y -= 10;
    if (kind == 3) {
        for (int i = -16; i <= 16; i += 8) rect(cx + i, y - 18, 2, 17, paint(0x432421));
        stroke(cx - 16, y - 1, cx + 16, y - 16, 2, paint(0x422820));
        for (int i = -18; i <= 18; i++) {
            rect(cx + i, y - 39, 1, 28, paint(tint(0x965130, grain(i, 1, 4) - i * 2)));
            stroke(cx + i, y - 39, cx, y - 48, 1.7, paint(0x353841));
        }
        for (int j = 16; j < 40; j += 9) rect(cx - 18, y - j, 37, 2, paint(0x393536));
    } else if (kind == 4) {
        rect(cx - 23, y - 22, 52, 22, paint(0x64707b));
        rect(cx - 23, y - 22, 42, 22, paint(0xc1c0b7));
        for (int i = 0; i < 6; i++) rect(cx - 16, y - 18 + 2 * i, 25, 1, paint(0x333e48));
        rect(cx, y - 51, 2, 29, paint(0x282f40));
        rect(cx + 8, y - 39, 2, 17, paint(0x3c424f));
        disk(cx + 1, y - 52, 2, 0xff4f25);
        spot(cx, y - 52, 11, 11, 0xff4420, 1 - daylight_k);
    } else {
        rect(cx - 20, y - 31, 40, 33, paint(masonry[kind]));
        for (int i = -23; i <= 23; i++) rect(cx + i, y - 44 + abs(i) / 2, 1, 14 - abs(i) / 2, paint(0x3c4145));
        rect(cx - 22, y - 32, 44, 2, paint(0xffefca));
        if (kind == 1) {
            disk(cx, y - 15, 14, paint(0x3d3536));
            disk(cx, y - 15, 11, 0xffefc4);
            for (int i = 0; i < 12; i++)
                disk(cx + roundf(9 * cosf(i * .5236f)), y - 15 + roundf(9 * sinf(i * .5236f)), 1, 0x55423c);
            stroke(cx - 4, y - 18, cx, y - 15, 2, 0x332423);
            stroke(cx, y - 15, cx + 4, y - 21, 1.4f, 0x332423);
        } else {
            rect(cx - 13, y - 28, 26, 24, paint(0x412425));
            disk(cx, y - 6, 4, paint(0xc68027));
            disk(cx, y - 17, 7, paint(0xffbc3c));
            rect(cx - 7, y - 17, 14, 9, paint(0xe89432));
            rect(cx - 10, y - 11, 20, 3, paint(0xffd749));
            rect(cx - 4, y - 19, 2, 8, 0xffe9a1);
        }
    }
}
static void structure(int kind, int bays, int floors, const int *walls, int roof, int sign) {
    int x = 256, w = bays * 50, y = 410 - 36 * floors;
    spot(x + w / 2 + 18, 411, w / 2 + 76, 10, 0x1d1820, .88f);
    for (int f = 0; f < floors; f++) {
        int top = 374 - 36 * f, count = walls ? walls[f] : bays;
        if (count < bays)
            frame(x, top, bays);
        else
            for (int i = 0; i < 29; i++) {
                int t = top - i / 3;
                rect(x + w + i, t, 1, 36, paint(grad(masonry[kind], 0x112138, .56f)));
                if ((i % 13 > 3 || kind == 4) && i % 13 != 0)
                    rect(x + w + i, t + 5, 1, 24, env(hash2(f, i / 13) % 2 ? 0xe4a65d : 0x16233c, 0x233c50));
                pixel(x + w + i, t, paint(0x52464a));
            }
        for (int b = 0; b < count; b++) facade(x + 50 * b, top, kind, b, f, bays);
    }
    if (roof) rooftop(x, y, w, kind, roof);
    if (sign) {
        int half = kind ? 61 : 33, sy = kind ? y - 4 : y - 13, cx = x + w / 2;
        rect(cx - half + 2, sy - 6, half * 2, 18, paint(0x382624));
        rect(cx - half, sy - 9, half * 2, 18, paint(0xffdfa3));
        rect(cx - half + 1, sy - 8, half * 2 - 2, 16, kind == 2 ? 0x8b1d17 : 0x163247);
        for (int s = -1; s <= 1; s += 2) disk(cx + s * (half - 5), sy, 1, 0xffd377);
    }
}

static void cone(int x, int y) {
    spot(x + 6, y, 19, 4, 0x311b16, .85f);
    rect(x - 10, y - 3, 21, 4, paint(0x332d30));
    for (int j = 0; j < 20; j++) {
        int w = 2 + j / 4;
        for (int i = -w; i <= w; i++)
            pixel(x + i, y - 22 + j, paint(tint(j >= 6 && j < 11 ? 0xfff5d9 : 0xf45311, -i * 10 - 8)));
    }
}

static void pitwork(float pit, float found) {
    int y = 410, d = roundf(35 * pit), h = d - roundf(d * found);
    for (int j = 0; j < d; j++)
        for (int i = 0; i < 330; i++) {
            int n = grain(i, j, 5) + grain(i / 5, j / 3, 4);
            Color p = tint(0x724328, n - j);
            if (i < 18 - j / 2) p = tint(0x462c24, n);
            if (j < h && j >= d - 6) p = tint(0x352325, n);
            if (j >= h) {
                p = tint(0x958f83, n / 2 + (j - h < 7 ? 53 : 0) - (i % 55 == 0 ? 32 : 0));
                if (j - h == 7) p = 0x564c45;
            }
            pixel(i + 242, y + j, paint(p));
        }
    for (int i = 0; i < 330; i += 33) {
        if (found < 1) {
            rect(246 + i, y - 3, 2, h + 3, paint(0x422823));
            rect(246 + i, y - 3, 1, h + 3, paint(0xc68b59));
        }
        if (h > 7) rect(242 + i, y + h - 6, 33, 2, paint(0x532e21));
    }
    if (found > 0) rect(242, 410 + h, 330, 2, paint(0xe4dbca));
    rect(240, y + d, 335, 2, paint(0x553d2e));
}

void bfx_site(Color *pixels, float day, int kind, int bays, int floors, const int *walls, int roof, int sign,
              float rubble, float pit, float found) {
    canvas = pixels;
    daylight_k = day;
    if (pit > 0) pitwork(pit * (1 - .68f * found * found), found);
    if (sign) {
        int door = 256 + (kind == 2 ? 4 : bays / 2) * 50 + 25;
        for (int j = 0; j < 32; j++) {
            for (int i = -22 - j / 4; i <= 22 + j / 4; i++)
                pixel(door + i, 423 + j, paint(tint(0xb7aa96, grain(i, j, 4) - (j % 10 == 0 ? 30 : 0))));
        }
        for (int i = 249; i < 566; i += 4) {
            if (abs(i - door) < 31) continue;
            spot(i, 423, 13, 5, 0x342621, .43f);
            int y = 418 + grain(i, 1, 3);
            disk(i, y, 6, paint(0x324225));
            disk(i - 1, y - 2, 5, paint(tint(0x6c7a30, grain(i, 3, 5))));
            for (int j = 0; j < 16; j++)
                disk(i + grain(i, j, 3), y + grain(j, i, 3) - 4, 1,
                     paint(tint(j ? 0x959c3e : 0xff9536, grain(i, j, 6))));
        }
    }
    if (floors) structure(kind, bays, floors, walls, roof, sign);
    if (rubble > 0) {
        spot(400, 412, 195, 11, 0x281818, .8f);
        for (int j = (int)(35 * rubble); j >= 0; j--)
            for (int i = 0; i < 306; i += 3) {
                if (j > rubble * (32 - abs(i - 155) * .13f + 9 * noise(i * .046f, 13) + grain(i, 13, 3))) continue;
                int x = 244 + i + grain(i, j, 3), y = 413 - j + grain(j, i, 3);
                int w = 3 + hash2(i, j) % 8, b = grain(x, y, 3);
                Color c = paint(tint(hash2(i, j) % 4 ? 0x89705d : 0xb85332, grain(x, y, 6)));
                stroke(x, y + 2, x + w, y + b + 2, 4, paint(0x382622));
                stroke(x, y, x + w, y + b, 4, c);
                stroke(x, y - 2, x + w - 1, y + b - 2, 1, tint(c, 42));
            }
    }
    if (day < 1) {
        spot(397, 402, 199, 74, 0xffb455, .14f * (1 - day));
        spot(413, 444, 166, 22, 0xffc888, .17f * (1 - day));
    }
    cone(224, 442);
    cone(586, 444);
    cone(761, 423);
    for (int s = 0; s < 2; s++) {
        int x = 24 + s * 632, y = 438;
        spot(x + 49, y + 14, 68, 6, 0x261b1b, .8f);
        for (int m = 0; m < 2; m++) {
            rect(x + 6 + m * 63, y - 17, 4, 31, paint(0x4b3d31));
            rect(x + m * 63, y + 11, 17, 4, paint(0x2f2925));
        }
        for (int j = 0; j < 13; j++)
            for (int i = 0; i < 82; i++)
                pixel(x + i, y - 14 + j, paint(tint((i + j / 2) % 21 < 11 ? 0xf65814 : 0xfff7e2, grain(i, j, 4))));
        rect(x, y - 1, 82, 2, paint(0x5b3726));
        rect(x + 5, y - 21, 6, 7, paint(0x5b4632));
        disk(x + 8, y - 22, 4, 0xff870a);
        disk(x + 7, y - 23, 2, 0xffdd66);
        spot(x + 8, y - 22, 20, 20, 0xff9812, .6f * (1 - day));
    }
}
