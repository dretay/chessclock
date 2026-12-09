/* Pinball uses the marble run's collision solver and dirty-region renderer. */
#include "../../marbles/fx/marblefx.c"

#define FLIPPER_LENGTH 54.0f
#define FLIPPER_RADIUS 6.5f
#define BALL_RADIUS 7.5f

typedef struct {
    float x, y, angle;
    int direction, rail, kicked;
} Flipper;

typedef struct { float x, y, lit_at; int inside, spinner, letter; } Rollover;
typedef struct { float x0, y0, cx, cy, x1, y1, height; } Ramp;
static Rollover pads[12];
static int npads, bonuses, letter_count, letters, jackpot;
static Ramp ramps[6];
static int nramps, riding, rides;
static float ramp_progress;
static Flipper flippers[2];
static float flip_until[2];
static int saves_left;
static int score, flips;
static float aim_x, aim_y, shot_at;
typedef struct { float x, y, xx, yy, hit; } Sling;
static Sling slings[2];
static int nsling;

int pfx_letters(void) { return letters; }
int pfx_jackpot(void) { return jackpot; }

/* Each theme plays one of four goals (pinball.py's GOALS, in this order). */
enum { LOCK, BANK, SHOWER, SPELL };
/* The theme's colors for what's drawn here; pinball.py sets them with pfx_color. */
enum { FLIP_BODY, FLIP_TOP, FLIP_SHINE, FLIP_PIVOT, BUMP_FLASH, BUMP_CORE, HIT_RING, PAD_FLASH,
       SPIN_BODY, SPIN_BLADE, LIT_RING, AIM_ON, AIM_OFF, FX_HEAD, FX_TAIL, GATE, BANK_DOWN, NCOLOR };
static uint32_t color[NCOLOR] = {
    0x9b4656, 0xd97868, 0xffcf9e, 0x643746, 0xf4a075, 0xffdf95, 0xffdf80, 0xacf9db,
    0x573f6e, 0xf1c6ff, 0xffda8b, 0xffe499, 0x947353, 0xffe2ab, 0xd19b85, 0xf2bc75, 0xcd965a,
};
void pfx_color(int slot, int rgb) { if (slot >= 0 && slot < NCOLOR) color[slot] = (uint32_t)rgb; }
/* The celebration after a goal: meteor streaks, confetti, bubbles, embers or snow. */
enum { STREAKS, CONFETTI, BUBBLES, EMBERS, SNOW };
static int effect;
void pfx_effect(int style) { effect = style; }
static int capturing;
static int theme, lock_stage, drops, strikes, bank_mask;
static float parked_x, parked_y, gate_at, reset_at, shower_until;
static int bank_pin[3];
static float bank_y[3];

void pfx_theme(int value) { theme = value; }
int pfx_goal(void) {
    if (theme == LOCK) return lock_stage;
    if (theme == BANK) return drops;
    if (theme == SHOWER) return strikes;
    return letters;
}

static void next_shot(float *x, float *y) {
    *x = aim_x;
    *y = aim_y;
    if (capturing) return;
    if (theme == BANK) {
        for (int k = 0; k < 3; k++) {
            if (bank_pin[k] >= 0 && !(bank_mask & (1 << k))) {
                *x = pin[bank_pin[k]].x; *y = bank_y[k]; break;
            }
        }
        return;
    }
    if (theme == SHOWER) return;
    for (int i = 0; i < npads; i++) {
        if (pads[i].letter && !(letters & pads[i].letter)) {
            *x = pads[i].x;
            *y = pads[i].y;
            return;
        }
    }
}

void pfx_aim(float x, float y) { aim_x = x; aim_y = y; }
int pfx_flips(void) { return flips; }
int pfx_shot_made(void) { return shot_at >= 0; }
static void celebrate(void) { shower_until = now_t + 3; }

static void shot_hit(float x, float y) {
    if (fabsf(x - aim_x) < 22 && fabsf(y - aim_y) < 14) {
        shot_at = now_t;
        if (theme == SPELL && letters == 15 && !jackpot) {
            jackpot = 1;
            celebrate();
            score += 5000;
        }
    }
}

void pfx_sling(float x, float y, float xx, float yy) {
    if (nsling < 2) slings[nsling++] = (Sling){x, y, xx, yy, -100};
    mfx_seg(x, y, xx, yy, 3, 1.2f);
}
static float last_score[MAXPIN];
static int pin_points[MAXPIN];

void pfx_table(void) {
    npads = bonuses = score = flips = nsling = 0;
    lock_stage = drops = strikes = bank_mask = 0;
    gate_at = reset_at = shower_until = -100;
    for (int k = 0; k < 3; k++) bank_pin[k] = -1;
    letter_count = letters = jackpot = 0;
    shot_at = -100;
    nramps = rides = 0;
    riding = -1;
    flip_until[0] = flip_until[1] = 0;
    now_t = 0;
    G = 510;
    mfx_lift_on(0);
    mfx_clear();
    mfx_marbles(1);
    for (int i = 0; i < MAXPIN; i++) last_score[i] = -100;
}

void pfx_flipper(int side, float x, float y) {
    flippers[side] = (Flipper){x, y, 0.33f, side == 0 ? 1 : -1, nseg, 0};
    mfx_seg(x, y, x, y, FLIPPER_RADIUS, 0.72f);
}

void pfx_rollover(float x, float y, int spinner) {
    if (npads < (int)(sizeof pads / sizeof *pads))
        pads[npads++] = (Rollover){x, y, -100, 0, spinner, spinner ? 0 : 1 << letter_count++};
}

void pfx_pin(float x, float y, float radius, float bounce, int points) {
    int i = mfx_pin(x, y, radius, bounce);
    if (i >= 0) pin_points[i] = points;
}

void pfx_bank(float x, float y) {
    int k = 0;
    for (int i = 0; i < npin && k < 3; i++) {
        if (pin_points[i] == 200 && fabsf(pin[i].x-x) <= 19 && fabsf(pin[i].y-y) <= 8) {
            bank_pin[k] = i; bank_y[k++] = pin[i].y;
        }
    }
}

void pfx_ramp(float x0, float y0, float cx, float cy, float x1, float y1, float height) {
    if (nramps < (int)(sizeof ramps / sizeof *ramps))
        ramps[nramps++] = (Ramp){x0, y0, cx, cy, x1, y1, height};
}

void pfx_ball(float speed, int saves) {
    int active = speed > 0;
    mfx_marbles(1);
    saves_left = saves;
    riding = -1;
    mfx_marble(0, 521, 414, BALL_RADIUS, 0xecf7ff, active ? 0 : 2);
    if (active) mb[0].vy = -speed;
    for (int i = 0; i < npads; i++) pads[i].inside = 0;
}

int pfx_score(void) { return score; }
int pfx_bonuses(void) { return bonuses; }
int pfx_rides(void) { return rides; }

static void check_ramps(void) {
    Marble *ball = &mb[0];
    if (ball->state != 0 || ball->vx * ball->vx + ball->vy * ball->vy < 110 * 110) return;
    for (int i = 0; i < nramps; i++) {
        Ramp *r = &ramps[i];
        float dx = ball->x - r->x0, dy = ball->y - r->y0;
        if (dx * dx + dy * dy < 16 * 16) {
            riding = i;
            ramp_progress = 0;
            rides++;
            shot_hit(r->x0, r->y0);
            if (theme == LOCK && letters == 15) {
                if (!lock_stage && fabsf(r->x0 - aim_x) < 1) {
                    lock_stage = 1;
                    parked_x = r->x1; parked_y = r->y1 - 10;
                    gate_at = now_t;
                } else if (lock_stage == 2) {
                    lock_stage = 3; jackpot = 1; gate_at = now_t; celebrate();
                    mfx_marbles(2);
                    mfx_marble(1, parked_x, parked_y, BALL_RADIUS, 0xecf7ff, 0);
                    mb[1].vy = 125;
                }
            }
            return;
        }
    }
}

static void ride_ramp(float h) {
    Ramp *r = &ramps[riding];
    Marble *ball = &mb[0];
    /* While on the deck the ball passes above rollers and targets on the table. */
    ramp_progress = fminf(1, ramp_progress + h / 0.95f);
    float p = ramp_progress, u = 1 - p;
    ball->x = u * u * r->x0 + 2 * u * p * r->cx + p * p * r->x1;
    ball->y = u * u * r->y0 + 2 * u * p * r->cy + p * p * r->y1;
    if (ramp_progress >= 1) {
        ball->vx = copysignf(18, r->x1 - r->cx);
        ball->vy = 168;
        riding = -1;
        if (lock_stage == 1) {
            lock_stage = 2;
            pfx_ball(796, 3);
        }
    }
    now_t += h;
}

static void watch_ball(int side) {
    Marble *ball = &mb[0];
    Flipper *f = &flippers[side];
    float approach = (ball->x - f->x) * f->direction;
    if (saves_left > 0 && ball->state == 0 && ball->vy > -15 && approach > 5 && approach < 62
            && ball->y > f->y - 33 && ball->y < f->y + 5
            && f->angle >= 0.30f && now_t >= flip_until[side]) {
        flip_until[side] = now_t + 0.12f;
        f->kicked = 0;
    }
}

static void check_pads(int index) {
    Marble *ball = &mb[index];
    if (ball->state != 0) return;
    for (int i = 0; i < npads; i++) {
        Rollover *pad = &pads[i];
        float x = ball->x - pad->x, y = ball->y - pad->y;
        float radius = pad->spinner ? 19 : 23;
        int inside = x * x + y * y < radius * radius;
        if (inside && !(pad->inside & (1 << index)) && now_t - pad->lit_at >= 0.6f) {
            pad->lit_at = now_t;
            shot_hit(pad->x, pad->y);
            if (!pad->spinner) { bonuses++; letters |= pad->letter; }
            score += pad->spinner ? 300 : 500;
        }
        pad->inside = (pad->inside & ~(1 << index)) | (inside << index);
    }
}

static void set_flipper(Flipper *f, int up, float h) {
    float target = up ? -0.68f : 0.33f;
    float previous = f->angle;
    float speed = up ? 24 : 14;
    f->angle += fmaxf(-speed * h, fminf(speed * h, target - f->angle));
    Seg *rail = &seg[f->rail];
    rail->x1 = f->x + f->direction * FLIPPER_LENGTH * cosf(f->angle);
    rail->y1 = f->y + FLIPPER_LENGTH * sinf(f->angle);

    Marble *ball = &mb[0];
    if (saves_left <= 0 || f->kicked || ball->state != 0 || f->angle >= previous) return;
    float dx = rail->x1 - f->x, dy = rail->y1 - f->y;
    float along = ((ball->x - f->x) * dx + (ball->y - f->y) * dy)
                  / (FLIPPER_LENGTH * FLIPPER_LENGTH);
    if (along < 0 || along > 1.12f) return;
    float contact_y = f->y + along * dy;
    float reach = BALL_RADIUS + FLIPPER_RADIUS + 6;
    if (ball->y > contact_y + 2 || ball->y < contact_y - reach) return;
    ball->y = contact_y - reach;
    /* Aim a ballistic arc at the lit shot. Contact nearer the tip adds spread. */
    float flight = 0.65f + 0.18f * along;
    float target_x, target_y;
    next_shot(&target_x, &target_y);
    ball->vx = (target_x - ball->x) / flight + 32 * (along - 0.55f);
    ball->vy = (target_y - ball->y) / flight - 0.5f * G * flight;
    flips++;
    f->kicked = 1;
    saves_left--;
}

void pfx_step(float dt) {
    /* Keep travel per substep below the ball radius, including at launch speed. */
    const int substeps = 10;
    float h = dt / substeps;
    for (int k = 0; k < substeps; k++) {
        for (int i = 0; i < 2; i++) {
            if (riding < 0) watch_ball(i);
            set_flipper(&flippers[i], now_t < flip_until[i], h);
        }
        if (nm == 2 && riding < 0 && mb[1].state == 0 && mb[1].y > mb[0].y + 30) {
            Marble swap = mb[0]; mb[0] = mb[1]; mb[1] = swap;
        }
        if (reset_at > 0 && now_t >= reset_at) {
            for (int j = 0; j < 3; j++) pin[bank_pin[j]].y = bank_y[j];
            reset_at = -1; bank_mask = drops = 0;
        }
        if (riding >= 0) {
            if (nm == 2) {
                mb[0].state = 2;
                step(h);
                mb[0].state = 0;
                now_t -= h;
                if (mb[1].y > 456) mb[1].state = 2;
            }
            ride_ramp(h);
            continue;
        }
        float old_vx = mb[0].vx;
        step(h);
        for (int i = 0; i < nsling && mb[0].state == 0; i++) {
            Sling *s = &slings[i];
            float dx = s->xx - s->x, dy = s->yy - s->y;
            float t = ((mb[0].x - s->x) * dx + (mb[0].y - s->y) * dy) / (dx * dx + dy * dy);
            if (t < 0 || t > 1 || now_t - s->hit < 0.2f) continue;
            float nx = mb[0].x - s->x - t * dx, ny = mb[0].y - s->y - t * dy;
            if (nx * nx + ny * ny < 125 && fabsf(mb[0].vx - old_vx) > 20) {
                mb[0].vx += nx * 12;
                mb[0].vy += ny * 12;
                s->hit = now_t;
            }
        }
        if (mb[0].state == 0 && mb[0].y > 456) mb[0].state = 2;
        if (nm == 2) {
            if (mb[1].y > 456) mb[1].state = 2;
            if (mb[0].state != 0 && mb[1].state == 0) {
                mb[0] = mb[1]; mb[1].state = 2;
            }
            if (mb[1].state != 0) mfx_marbles(1);
        }
        check_pads(0);
        if (nm == 2) check_pads(1);
        check_ramps();
        for (int i = 0; i < npin; i++) {
            if (pin[i].hit == now_t && now_t - last_score[i] >= 0.14f) {
                last_score[i] = now_t;
                shot_hit(pin[i].x, pin[i].y);
                if (theme == BANK) {
                    for (int j = 0; j < 3; j++) if (bank_pin[j] == i && !(bank_mask & (1 << j))) {
                        bank_mask |= 1 << j; pin[i].y = -1000; drops++;
                        if (drops == 3) { jackpot = 1; reset_at = now_t + 1.0f; celebrate(); }
                    }
                }
                if (pin_points[i] == 100) {
                    if (theme == SHOWER && ++strikes % 5 == 0) {
                        jackpot = 1; celebrate();
                    }
                    for (int b = 0; b < nm; b++) {
                        float dx = mb[b].x - pin[i].x, dy = mb[b].y - pin[i].y;
                        float range = BALL_RADIUS + pin[i].r + 2;
                        if (mb[b].state == 0 && dx*dx + dy*dy <= range*range) {
                            mb[b].vx += 5 * dx; mb[b].vy += 5 * dy;
                        }
                    }
                }
                score += pin_points[i];
            }
        }
    }
}

int pfx_test_ball(float speed, int saves, int fps, int seconds) {
    pfx_ball(speed, saves);
    int slow_frames = 0;
    for (int i = 0; i < fps * seconds; i++) {
        pfx_step(1.0f / fps);
        if (mb[0].state != 0) return 1;
        slow_frames = mfx_get(0, 3) < 23 ? slow_frames + 1 : 0;
        if (slow_frames >= fps * 1.5f) break;
    }
    return 0;
}

static void chrome_ball(float x, float y, float lift) {
    kfx_group();
    kfx_alpha(145);
    kfx_ell(x + 3, y + lift + 4, 9, 6, 0, 0x101923);
    kfx_alpha(256);
    kfx_ell(x, y, BALL_RADIUS, BALL_RADIUS, 0, 0x405a69);
    kfx_ell(x, y - 1, 6.5f, 6.1f, 0, 0x9ebbc3);
    kfx_ell(x - 1, y - 2, 5, 3.7f, -0.4f, 0xc8dce0);
    kfx_ell(x - 2, y - 3, 2.6f, 1.4f, -0.4f, 0xffffff);
}

/* Three seconds of the theme's effect over the playfield, fading out at the end. */
static void celebration(void) {
    float left = shower_until - now_t;
    if (left <= 0) return;
    float elapsed = 3 - left;
    int fade = (int)(256 * fminf(1, left / 0.6f));
    for (int j = 0; j < 14; j++) {
        float t = fmodf(elapsed * (effect == STREAKS ? 0.9f : 0.45f) + j * 0.29f, 1);
        float x0 = 62 + (j * 73) % 400, sway = sinf(t * 9 + j * 1.7f);
        uint32_t c = color[j % 2 ? FX_TAIL : FX_HEAD];
        kfx_group();
        kfx_alpha(fade);
        if (effect == STREAKS) {
            float x = x0 + 14 - 35 * t, y = 45 + 200 * t;
            kfx_line(x + 8, y - 12, x, y, 2, color[FX_TAIL]);
            kfx_ell(x, y, 2, 2, 0, color[FX_HEAD]);
        } else if (effect == CONFETTI) {
            uint32_t pick[3] = {color[FX_HEAD], color[FX_TAIL], color[HIT_RING]};
            kfx_ell(x0 + 10 * sway, 30 + 280 * t, 4.5f, 2.2f, t * 14 + j, pick[j % 3]);
        } else if (effect == BUBBLES) {
            kfx_ring(x0 + 5 * sway, 330 - 290 * t, 2 + 3 * t, 1.2f, c);
        } else if (effect == EMBERS) {
            kfx_alpha((int)(fade * (1 - 0.7f * t)));
            kfx_ell(x0 + 12 * sway, 330 - 260 * t, 2.8f, 2.8f, 0, c);
        } else {
            kfx_ell(x0 + 9 * sway, 30 + 280 * t, 2.3f, 2.3f, 0, c);
        }
        kfx_alpha(256);
    }
}

void pfx_draw(int ready) {
    if (lock_stage && lock_stage <= 3) {
        float a = fminf(1, (now_t-gate_at)*4);
        float swing = lock_stage == 3 ? 1-a : a;
        kfx_group();
        kfx_line(parked_x-10, parked_y+8, parked_x+9-12*swing, parked_y+8-12*swing, 3, color[GATE]);
        if (lock_stage == 2) chrome_ball(parked_x, parked_y, 0);
    }
    if (nm == 2 && mb[1].state == 0) chrome_ball(mb[1].x, mb[1].y, 0);
    if (theme == BANK) for (int j=0; j<3; j++) if (bank_mask & (1<<j)) {
        float x=pin[bank_pin[j]].x, y=bank_y[j];
        kfx_group();
        kfx_line(x-2,y,x+2,y,18,0x28373a);
        kfx_line(x-6,y+5,x+6,y+5,3,color[BANK_DOWN]);
    }
    celebration();
    if (mb[0].state == 0) {
        float target_x, target_y;
        next_shot(&target_x, &target_y);
        float start = target_x < 284 ? 335 : 233;
        float age = now_t - shot_at;
        for (int i = 1; i <= 6; i++) {
            float t = i / 7.0f;
            int lit = age < 0.85f ? (6 - i == (int)(age * 7)) : (i == 1 + (int)(now_t * 5) % 6);
            float x = start + t * (target_x - start), y = 385 + t * (target_y - 385);
            kfx_group();
            kfx_ell(x, y, 3, 2, 0, color[lit ? AIM_ON : AIM_OFF]);
        }
        kfx_group();
        kfx_ring(target_x, target_y, 21, 1.5f, age < 0.85f ? 0xffffff : 0xe4b663);
    }
    for (int i = 0; i < nsling; i++) {
        Sling *s = &slings[i];
        float age = now_t - s->hit;
        if (age < 0.18f) {
            float mx = (s->x + s->xx) / 2 + (i ? -5 : 5) * (1 - age / 0.18f);
            float my = (s->y + s->yy) / 2;
            kfx_group();
            kfx_line(s->x, s->y, mx, my, 3, color[BUMP_CORE]);
            kfx_line(mx, my, s->xx, s->yy, 3, color[BUMP_CORE]);
        }
    }
    for (int i = 0; i < 2; i++) {
        Seg *rail = &seg[flippers[i].rail];
        kfx_group();
        kfx_line(rail->x0, rail->y0 + 3, rail->x1, rail->y1 + 3, 16, 0x100f24);
        kfx_line(rail->x0, rail->y0, rail->x1, rail->y1, 13, color[FLIP_BODY]);
        kfx_line(rail->x0, rail->y0 - 2, rail->x1, rail->y1 - 2, 9, color[FLIP_TOP]);
        kfx_line(rail->x0, rail->y0 - 4, rail->x1, rail->y1 - 4, 2, color[FLIP_SHINE]);
        kfx_ell(rail->x0, rail->y0, 5, 5, 0, color[FLIP_PIVOT]);
        kfx_ell(rail->x0, rail->y0 - 1, 3.3f, 3.3f, 0, 0xeac08d);
        kfx_line(rail->x0 - 2, rail->y0, rail->x0 + 2, rail->y0 - 2, 1, 0x80514e);
    }
    for (int i = 0; i < npin; i++) {
        float age = now_t - last_score[i];
        if (age < 0.25f) {
            kfx_group();
            kfx_alpha((int)(220 * (1 - age / 0.25f)));
            if (pin_points[i] == 100) {
                float dip = 3 * (1 - age / 0.25f);
                kfx_ell(pin[i].x, pin[i].y + dip, 13, 11, 0, color[BUMP_FLASH]);
                kfx_ell(pin[i].x, pin[i].y + dip, 7, 5, 0, color[BUMP_CORE]);
            }
            kfx_ring(pin[i].x, pin[i].y, pin[i].r + 3 + age * 24, 3, color[HIT_RING]);
            kfx_alpha(256);
        }
    }
    for (int i = 0; i < npads; i++) {
        float age = now_t - pads[i].lit_at;
        if (pads[i].letter & letters) {
            kfx_group();
            kfx_ring(pads[i].x, pads[i].y, 17, 2, color[LIT_RING]);
        }
        if (age < 0.55f && pads[i].spinner) {
            float x = pads[i].x, y = pads[i].y;
            float dx = 12 * cosf(age * 34), dy = 12 * sinf(age * 34);
            kfx_group();
            kfx_ell(x, y, 13, 13, 0, color[SPIN_BODY]);
            kfx_line(x - dx, y - dy, x + dx, y + dy, 4, color[SPIN_BLADE]);
            kfx_ell(x, y, 3, 3, 0, 0xfff5df);
        } else if (age < 0.55f) {
            kfx_group();
            kfx_alpha((int)(255 * (1 - age / 0.55f)));
            kfx_ell(pads[i].x, pads[i].y, 15, 15, 0, color[PAD_FLASH]);
            kfx_ring(pads[i].x, pads[i].y, 18 + 27 * age, 2.5f, color[PAD_FLASH]);
            kfx_alpha(256);
        }
    }
    if (ready) chrome_ball(521, 414, 0);
    else if (mb[0].state == 0) {
        float p = ramp_progress;
        float lift = riding < 0 ? 0 : 4 * ramps[riding].height * p * (1 - p);
        chrome_ball(mb[0].x, mb[0].y - lift, lift);
    }
}

/* Capture positions at 30 Hz. Even a full 35-second rally fits in 50 KB. */
typedef struct {
    float x, y, lift, tip_x[2], tip_y[2], second_x, second_y;
    int second;
} ReplayFrame;
static ReplayFrame replay[1050];
static int replay_count;

int pfx_capture(float speed, int saves) {
    capturing = 1;
    replay_count = 0;
    pfx_ball(speed, saves);
    int start_flips = flips;
    for (int i = 0; i < 1050; i++) {
        pfx_step(1.0f/30);
        if (mb[0].state != 0) break;
        ReplayFrame *r = &replay[replay_count++];
        r->x = mb[0].x; r->y = mb[0].y;
        r->lift = riding < 0 ? 0 : 4*ramps[riding].height*ramp_progress*(1-ramp_progress);
        r->second = nm == 2 || lock_stage == 2;
        r->second_x = nm == 2 ? mb[1].x : parked_x;
        r->second_y = nm == 2 ? mb[1].y : parked_y;
        for (int j=0; j<2; j++) {
            r->tip_x[j] = seg[flippers[j].rail].x1;
            r->tip_y[j] = seg[flippers[j].rail].y1;
        }
        if (flips > start_flips && mb[0].y > 378 && mb[0].vy > 80) break;
    }
    capturing = 0;
    return replay_count;
}

void pfx_replay(int frame) {
    if (frame < 0 || frame >= replay_count) return;
    ReplayFrame *r = &replay[frame];
    for (int j=0; j<2; j++) {
        kfx_group();
        kfx_line(flippers[j].x,flippers[j].y,r->tip_x[j],r->tip_y[j],13,color[FLIP_TOP]);
    }
    chrome_ball(r->x,r->y-r->lift,r->lift);
    if (r->second) chrome_ball(r->second_x,r->second_y,0);
}
