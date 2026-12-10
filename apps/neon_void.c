/*
 * Neon Void — 60 FPS Vector Space Shooter built natively for R36HD
 * Controls:
 *   D-Pad : Fly ship
 *   A / Y : Fire plasma cannon (hold)
 *   B     : Dash burst (brief invulnerability)
 *   START : Restart / Pause
 */
#define R36_APP_NAME "Neon Void"
#define R36_APP_VERSION "1.0"
#define R36_WIDTH 320
#define R36_HEIGHT 240

#include <stdio.h>
#include "r36hd_app.h"

#define MAX_BULLETS 32
#define MAX_ENEMIES 24
#define MAX_PARTS   64
#define NUM_STARS   48

typedef struct { float x, y, vx, vy; bool active; } Bullet;
typedef struct { float x, y, vx, vy; int hp, kind; bool active; } Enemy;
typedef struct { float x, y, vx, vy; int life; uint16_t col; } Particle;
typedef struct { float x, y, spd; } Star;

static float px, py;
static int lives, score, hi_score, combo, fire_cd, dash_cd, invuln, shake, wave;
static bool game_over;
static Bullet bullets[MAX_BULLETS];
static Enemy enemies[MAX_ENEMIES];
static Particle parts[MAX_PARTS];
static Star stars[NUM_STARS];
static uint32_t rng = 0xCAFEBABE;

/* Synth SFX */
static float sfx_laser_env = 0, sfx_laser_ph = 0;
static float sfx_boom_env = 0;

static inline uint32_t xrand(void) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return rng;
}
static inline float frand(void) { return (float)(xrand() & 0xFFFF) / 65535.0f; }

static void spawn_parts(float x, float y, int count, uint16_t col) {
    int n = 0;
    for (int i = 0; i < MAX_PARTS && n < count; i++) {
        if (parts[i].life <= 0) {
            float ang = frand() * 6.283185f;
            float sp = 0.8f + frand() * 3.0f;
            parts[i].x = x; parts[i].y = y;
            parts[i].vx = cosf(ang) * sp;
            parts[i].vy = sinf(ang) * sp;
            parts[i].life = 14 + (int)(xrand() % 18);
            parts[i].col = col;
            n++;
        }
    }
}

static void reset_game(void) {
    px = 160; py = 195;
    lives = 3; score = 0; combo = 1; wave = 1;
    fire_cd = 0; dash_cd = 0; invuln = 60; shake = 0;
    game_over = false;
    memset(bullets, 0, sizeof(bullets));
    memset(enemies, 0, sizeof(enemies));
    memset(parts, 0, sizeof(parts));
}

static void app_init(void) {
    hi_score = 0;
    for (int i = 0; i < NUM_STARS; i++) {
        stars[i].x = frand() * R36_WIDTH;
        stars[i].y = frand() * R36_HEIGHT;
        stars[i].spd = 0.4f + frand() * 2.0f;
    }
    reset_game();
}

static void app_frame(const R36Input *in, uint16_t *fb, int16_t *audio, int frames) {
    /* Update starfield */
    for (int i = 0; i < NUM_STARS; i++) {
        stars[i].y += stars[i].spd;
        if (stars[i].y >= R36_HEIGHT) {
            stars[i].y = 0;
            stars[i].x = frand() * R36_WIDTH;
        }
    }

    if (game_over) {
        if (in->p_start || in->p_a) reset_game();
    } else {
        float spd = (dash_cd > 16) ? 6.0f : 3.0f;
        if (in->left)  px -= spd;
        if (in->right) px += spd;
        if (in->up)    py -= spd;
        if (in->down)  py += spd;
        if (px < 12) px = 12;
        if (px > R36_WIDTH - 12) px = R36_WIDTH - 12;
        if (py < 28) py = 28;
        if (py > R36_HEIGHT - 14) py = R36_HEIGHT - 14;

        if (in->p_b && dash_cd == 0) {
            dash_cd = 28;
            invuln = 16;
            spawn_parts(px, py + 6, 8, r36_rgb(160, 90, 255));
        }
        if (dash_cd > 0) dash_cd--;
        if (invuln > 0) invuln--;
        if (fire_cd > 0) fire_cd--;
        if (shake > 0) shake--;

        if ((in->a || in->y) && fire_cd == 0) {
            fire_cd = 7;
            for (int side = -1; side <= 1; side += 2) {
                for (int i = 0; i < MAX_BULLETS; i++) {
                    if (!bullets[i].active) {
                        bullets[i].active = true;
                        bullets[i].x = px + side * 5;
                        bullets[i].y = py - 8;
                        bullets[i].vx = 0;
                        bullets[i].vy = -6.8f;
                        break;
                    }
                }
            }
            sfx_laser_env = 0.7f;
        }

        /* Spawn enemies */
        wave = 1 + score / 500;
        int spawn_rate = 34 - wave * 3;
        if (spawn_rate < 12) spawn_rate = 12;
        if ((int)(in->frame % spawn_rate) == 0) {
            for (int i = 0; i < MAX_ENEMIES; i++) {
                if (!enemies[i].active) {
                    enemies[i].active = true;
                    enemies[i].kind = (xrand() % 5 == 0) ? 1 : 0;
                    enemies[i].x = 20 + frand() * (R36_WIDTH - 40);
                    enemies[i].y = -10;
                    enemies[i].vx = (frand() - 0.5f) * (1.2f + wave * 0.15f);
                    enemies[i].vy = 1.0f + frand() * 1.1f + wave * 0.12f;
                    enemies[i].hp = enemies[i].kind ? 4 : 1;
                    break;
                }
            }
        }

        /* Update bullets */
        for (int i = 0; i < MAX_BULLETS; i++) {
            if (!bullets[i].active) continue;
            bullets[i].x += bullets[i].vx;
            bullets[i].y += bullets[i].vy;
            if (bullets[i].y < -8) bullets[i].active = false;
        }

        /* Update enemies & collisions */
        for (int i = 0; i < MAX_ENEMIES; i++) {
            if (!enemies[i].active) continue;
            enemies[i].x += enemies[i].vx;
            enemies[i].y += enemies[i].vy;
            if (enemies[i].x < 10 || enemies[i].x > R36_WIDTH - 10) enemies[i].vx = -enemies[i].vx;
            if (enemies[i].y > R36_HEIGHT + 16) {
                enemies[i].active = false;
                combo = 1;
                continue;
            }
            float rad = enemies[i].kind ? 12.0f : 8.0f;
            for (int b = 0; b < MAX_BULLETS; b++) {
                if (!bullets[b].active) continue;
                float dx = bullets[b].x - enemies[i].x;
                float dy = bullets[b].y - enemies[i].y;
                if (dx * dx + dy * dy < rad * rad) {
                    bullets[b].active = false;
                    enemies[i].hp--;
                    if (enemies[i].hp <= 0) {
                        enemies[i].active = false;
                        score += (enemies[i].kind ? 100 : 25) * combo;
                        if (score > hi_score) hi_score = score;
                        if (combo < 8) combo++;
                        sfx_boom_env = 1.0f;
                        shake = enemies[i].kind ? 7 : 3;
                        spawn_parts(enemies[i].x, enemies[i].y, enemies[i].kind ? 18 : 10,
                                    enemies[i].kind ? r36_rgb(255, 190, 50) : r36_rgb(255, 75, 140));
                    } else {
                        spawn_parts(bullets[b].x, bullets[b].y, 3, r36_rgb(255, 255, 255));
                    }
                    break;
                }
            }
            if (enemies[i].active && invuln == 0) {
                float dx = px - enemies[i].x, dy = py - enemies[i].y;
                if (dx * dx + dy * dy < (rad + 6.0f) * (rad + 6.0f)) {
                    enemies[i].active = false;
                    lives--;
                    combo = 1;
                    invuln = 75;
                    shake = 10;
                    sfx_boom_env = 1.0f;
                    spawn_parts(px, py, 20, r36_rgb(255, 80, 80));
                    if (lives <= 0) game_over = true;
                }
            }
        }
    }

    /* Update particles */
    for (int i = 0; i < MAX_PARTS; i++) {
        if (parts[i].life > 0) {
            parts[i].x += parts[i].vx;
            parts[i].y += parts[i].vy;
            parts[i].life--;
        }
    }

    /* Audio SFX */
    const float inv_sr = 1.0f / (float)R36_SAMPLE_RATE;
    for (int i = 0; i < frames; i++) {
        float mix = 0.0f;
        if (sfx_laser_env > 0.002f) {
            float f = 220.0f + 880.0f * sfx_laser_env;
            sfx_laser_ph += f * inv_sr;
            if (sfx_laser_ph >= 1.0f) sfx_laser_ph -= 1.0f;
            mix += (sfx_laser_ph < 0.5f ? 1.0f : -1.0f) * sfx_laser_env * 0.22f;
            sfx_laser_env *= 0.9988f;
        }
        if (sfx_boom_env > 0.002f) {
            float n = ((int32_t)xrand() / 2147483648.0f);
            mix += n * sfx_boom_env * 0.35f;
            sfx_boom_env *= 0.9992f;
        }
        int16_t s = (int16_t)(mix * 26000.0f);
        audio[i * 2] = s;
        audio[i * 2 + 1] = s;
    }

    /* Render */
    int ox = shake ? ((int)(xrand() % 5) - 2) : 0;
    int oy = shake ? ((int)(xrand() % 5) - 2) : 0;

    r36_clear(fb, r36_rgb(8, 8, 16));
    for (int i = 0; i < NUM_STARS; i++) {
        int b = (int)(60 + stars[i].spd * 85);
        r36_px(fb, (int)stars[i].x + ox, (int)stars[i].y + oy, r36_rgb(b, b, b + 35));
    }

    /* Bullets */
    uint16_t cyan = r36_rgb(50, 235, 255);
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (bullets[i].active) {
            r36_rect(fb, (int)bullets[i].x - 1 + ox, (int)bullets[i].y - 4 + oy, 2, 8, cyan);
        }
    }

    /* Enemies */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].active) continue;
        int ex = (int)enemies[i].x + ox, ey = (int)enemies[i].y + oy;
        if (enemies[i].kind) {
            uint16_t c = r36_rgb(255, 175, 40);
            r36_box(fb, ex - 10, ey - 8, 20, 16, c);
            r36_rect(fb, ex - 6, ey - 4, 12, 8, r36_rgb(180, 60, 40));
        } else {
            uint16_t c = r36_rgb(255, 65, 145);
            r36_line(fb, ex, ey + 8, ex - 7, ey - 6, c);
            r36_line(fb, ex, ey + 8, ex + 7, ey - 6, c);
            r36_line(fb, ex - 7, ey - 6, ex + 7, ey - 6, c);
        }
    }

    /* Player Ship */
    if (!game_over && ((invuln / 4) % 2 == 0)) {
        int sx = (int)px + ox, sy = (int)py + oy;
        uint16_t ship = r36_rgb(185, 120, 255);
        r36_line(fb, sx, sy - 10, sx - 9, sy + 8, ship);
        r36_line(fb, sx, sy - 10, sx + 9, sy + 8, ship);
        r36_line(fb, sx - 9, sy + 8, sx, sy + 4, cyan);
        r36_line(fb, sx + 9, sy + 8, sx, sy + 4, cyan);
        r36_rect(fb, sx - 1, sy - 2, 3, 5, r36_rgb(255, 255, 255));
    }

    /* Particles */
    for (int i = 0; i < MAX_PARTS; i++) {
        if (parts[i].life > 0) {
            r36_rect(fb, (int)parts[i].x + ox, (int)parts[i].y + oy, 2, 2, parts[i].col);
        }
    }

    /* HUD */
    r36_rect(fb, 0, 0, 320, 18, r36_rgb(16, 17, 28));
    char hud[64];
    snprintf(hud, sizeof(hud), "SCORE:%d  X%d  W:%d", score, combo, wave);
    r36_text(fb, 8, 5, hud, r36_rgb(240, 244, 255), 1);
    for (int l = 0; l < lives; l++) {
        r36_rect(fb, 278 + l * 12, 5, 8, 8, r36_rgb(255, 75, 130));
    }

    if (game_over) {
        r36_rect(fb, 66, 86, 188, 68, r36_rgb(18, 18, 30));
        r36_box(fb, 66, 86, 188, 68, r36_rgb(160, 90, 255));
        r36_text(fb, 106, 98, "GAME OVER", r36_rgb(255, 80, 130), 2);
        char msg[48];
        snprintf(msg, sizeof(msg), "BEST: %d", hi_score);
        r36_text(fb, 126, 122, msg, cyan, 1);
        r36_text(fb, 94, 138, "PRESS A OR START", r36_rgb(210, 215, 230), 1);
    }
}
