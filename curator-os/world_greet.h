/* world_greet.h: the button that says hi. A small voice is built on the spot from three resonators, so there are no recordings to store. */

typedef struct { char sound; uint8_t tenths; uint16_t f1, f2, f3; uint8_t voice, breath; } CwSound; /* tenths of 10 ms, resonances in Hz */
static const CwSound cw_sounds[] = {
    {'a', 10, 860, 1450, 2800, 255, 6}, {'e', 9, 520, 2150, 2950, 235, 6}, {'i', 9, 320, 2650, 3300, 210, 6},
    {'o', 10, 500, 900, 2750, 250, 6},  {'O', 11, 660, 1050, 2750, 255, 6}, {'u', 8, 350, 800, 2600, 215, 6},
    {'l', 6, 380, 1250, 2850, 130, 0},  {'n', 6, 290, 1350, 2500, 105, 0},  {'m', 6, 280, 1000, 2300, 100, 0},
    {'w', 5, 330, 720, 2500, 150, 0},   {'y', 5, 300, 2500, 3200, 150, 0},  {'h', 7, 560, 1800, 2900, 0, 120},
    {'p', 7, 400, 900, 2400, 0, 0},     {'k', 6, 500, 1900, 2700, 0, 0},    {'b', 5, 300, 900, 2400, 60, 0},
    {'C', 9, 2300, 3300, 4300, 0, 150}, {'.', 6, 500, 1400, 2700, 0, 0},     {'S', 8, 2500, 3500, 4600, 0, 160},
    {'s', 7, 4300, 5900, 7400, 0, 170}, {'z', 6, 300, 1700, 5800, 90, 80},   {'f', 7, 1400, 3200, 6800, 0, 90},
    {'v', 5, 280, 1100, 2500, 105, 30}, {'j', 8, 300, 2300, 3400, 90, 100},  {'t', 6, 500, 1900, 3900, 0, 0},
    {'d', 5, 300, 1750, 2800, 70, 0},   {'g', 5, 300, 1900, 2500, 65, 0},    {'r', 4, 420, 1350, 1900, 120, 0},
};
typedef struct { const char *shown, *spoken; uint8_t from, to; } CwWord; /* the hours it is said, or none for any */
/* What is said to say hi, by region: Brazil, Japan, the United States. */
static const CwWord cw_hello[3][15] = {
    {{"Oi!", "ooii"}, {"Bom dia!", "bomjiiaa", 5, 12}, {"Opa!", "OOpaa"}, {"Boa noite!", "boanoiiCi", 18, 5}, {"E aí!", "iaaii"}, {"Olá!", "olaaa"},
     {"Boa tarde!", "boataarji", 12, 18}, {"Fala aí!", "falaaii"}, {"Salve!", "saauvii"}, {"Eita!", "eeitaa"}, {"Beleza?", "belezaa"},
     {"Oi, gente!", "ooi.jeenCi"}, {"Tudo bom?", "tuudubomm"}, {"Diga aí!", "digaaii"}},
    {{"Konnichiwa!", "koniiCiwaa", 10, 18}, {"Yaa!", "yaaaa"}, {"Ohayou!", "ohayooo", 4, 11}, {"Konbanwa!", "konbanwaa", 18, 4}, {"Hai!", "haaii"},
     {"Moshi moshi!", "moSimoSii"}, {"Yahhoo!", "yahhooo"}, {"Genki?", "geenkii"}, {"Doumo!", "dooomoo"}, {"Ossu!", "ossuu"},
     {"Irasshai!", "iraSSaaii"}, {"Oii!", "oooii"}},
    {{"Hello!", "heloouu"}, {"Good morning!", "gudmoorniin", 5, 12}, {"Hi!", "haaii"}, {"Good evening!", "gudiivniin", 18, 5}, {"Hey!", "heeii"},
     {"Howdy!", "haaudii"}, {"Yo!", "yooouu"}, {"What's up?", "wOtsaap"}, {"Hiya!", "haaiyaa"}, {"Hey there!", "heeideer"}, {"Hello there!", "helouudeer"},
     {"Good afternoon!", "gudaafternuun", 12, 18}},
};
typedef struct { const CwWord *word; float pitch, size, phase, y[3][2], c[3][3], voice, breath; uint32_t at, length, wait, noise; int asks; } CwThroat;
typedef struct { CwThroat throat; const CwWord *word; int16_t slot; uint8_t show, wait; } CwHail; /* slot -1 is the player */
static struct { CwHail by[5]; int turn, abroad, rest; } cw_hail;

static const CwSound *cw_sound_of(char k) {
    for (size_t i = 0; i < sizeof(cw_sounds) / sizeof(cw_sounds[0]); i++) if (cw_sounds[i].sound == k) return &cw_sounds[i];
    return NULL;
}
static uint32_t cw_word_length(const char *w) {
    uint32_t n = 0;
    for (; *w; w++) n += cw_sound_of(*w)->tenths * 441u;
    return n;
}
/* Every 64 samples the mouth moves a little further towards the sound it is making. */
static void cw_throat_move(CwThroat *t) {
    uint32_t from = 0;
    const char *w = t->word->spoken;
    const CwSound *s = cw_sound_of(*w);
    while (w[1] && t->at >= from + s->tenths * 441u) { from += s->tenths * 441u; s = cw_sound_of(*++w); }
    const uint16_t want[3] = {s->f1, s->f2, s->f3};
    static const float wide[3] = {90, 120, 190}, loud[3] = {1.0f, .62f, .34f};
    int stop = s->sound == 'p' || s->sound == 'k' || s->sound == 't', burst = stop && t->at - from > s->tenths * 441u - 900u;
    for (int i = 0; i < 3; i++) {
        float f = want[i] * t->size;
        t->c[i][2] += (f - t->c[i][2]) * (t->at < 64 ? 1.0f : .11f);
        float r = 1.0f - 3.14159f * wide[i] / 44100.0f;
        uint32_t turn = (uint32_t)(t->c[i][2] * 97391.549f);
        float cosine = cs_sin(turn + 0x40000000u) / 32767.0f, sine = cs_sin(turn) / 32767.0f;
        t->c[i][0] = 2.0f * r * cosine;
        t->c[i][1] = 2.0f * (1.0f - r) * (sine > .04f ? sine : .04f) * loud[i];
    }
    float end = t->length - t->at < 2600 ? (t->length - t->at) / 2600.0f : 1.0f;
    t->voice += (s->voice / 255.0f * end - t->voice) * .18f;
    t->breath += ((burst ? .7f : s->breath / 255.0f) * end - t->breath) * .35f;
}
static void cw_hail_sample(int32_t *l, int32_t *r) {
    static const float fade[3] = {.987219f, .982977f, .973113f}; /* the width of each resonance, squared */
    float out = 0;
    int busy = 0;
    for (int k = 0; k < 5; k++) {
        CwThroat *t = &cw_hail.by[k].throat;
        if (!t->word) continue;
        busy = 1;
        if (t->wait) { t->wait--; continue; }
        if (t->at >= t->length) { t->word = NULL; continue; }
        if (!(t->at & 63)) cw_throat_move(t);
        float x = (float)t->at / t->length; /* The tone rises and then falls, as a greeting does. */
        t->phase += t->pitch * (t->asks ? .92f + .42f * x * x : 1.0f + .9f * x * (1.0f - x) - .16f * x) / 44100.0f; /* A question ends high. */
        if (t->phase >= 1.0f) t->phase -= 1.0f;
        t->noise = t->noise * 1664525u + 1013904223u;
        float p = t->phase, open = p < .62f ? p * (.62f - p) * 10.4f : 0; /* The throat opens and shuts. */
        float in = (open - .43f) * 3.2f * t->voice + ((int32_t)t->noise / 2147483648.0f) * t->breath;
        for (int i = 0; i < 3; i++) {
            float y = t->c[i][1] * in + t->c[i][0] * t->y[i][0] - fade[i] * t->y[i][1];
            t->y[i][1] = t->y[i][0];
            t->y[i][0] = y;
            out += y;
        }
        t->at++;
    }
    *l += (int32_t)(out * 9000.0f);
    *r += (int32_t)(out * 9000.0f);
    if (!busy) cs_voice_sample = NULL;
}
static void cw_hail_say(int k, int slot, const CwWord *word, float pitch, float size, int wait) {
    CwHail *h = &cw_hail.by[k];
    memset(h, 0, sizeof(*h));
    h->word = word;
    h->slot = slot;
    h->wait = wait;
    h->show = 50;
    if (!g_prefs.ui_sounds) return;
    h->throat.pitch = pitch;
    h->throat.size = size;
    h->throat.noise = 1 + k * 7919u + cw.anim_frame;
    h->throat.wait = wait * 735u;
    h->throat.length = cw_word_length(word->spoken);
    h->throat.asks = strchr(word->shown, '?') != NULL;
    h->throat.word = word;
    cs_voice_sample = cw_hail_sample;
}
static const CwWord *cw_hail_word(int language, uint32_t roll) {
    const CwWord *fits[15];
    int n = 0, hour = cw.minute / 60 % 24;
    for (const CwWord *w = cw_hello[language]; w->shown; w++)
        if (w->from == w->to || (w->from < w->to ? hour >= w->from && hour < w->to : hour >= w->from || hour < w->to)) fits[n++] = w;
    return fits[roll % (unsigned)n];
}
/* Say hi, in the language of the place or in one of the other two. Whoever is near turns round and says it back, and the closest has a word for you. */
static void cw_greet(int foreign) {
    if (cw_hail.rest) return;
    cw_hail.rest = 24;
    uint32_t roll = cw_mix(cw.anim_frame);
    int language = foreign ? (cw_region() + 1 + (cw_hail.abroad & 1)) % 3 : cw_region(), turn = foreign ? cw_hail.abroad++ >> 1 : cw_hail.turn++;
    cw.tongue = foreign ? language + 1 : 0;
    cw_hail_say(0, -1, cw_hail_word(language, turn), 270 + roll % 32, 1.12f, 0);
    if (cw.hailed < 900) cw.hailed += 240;
    int near[4], n = 0;
    for (int far = 1; far <= 5; far++)
        for (int i = 0; i < CW_SPOTS && n < 4; i++) {
            CwSpot *s = &cw_map()->spots[i];
            if (!s->sprite_base || cw_animal(s) || !cw_spot_active_now(s) || cw.npc[i].away || (s->sprite_base != CW_FOLK && !cw_human(s))) continue;
            if (abs(cw.npc[i].x - cw.pos.x) + abs(cw.npc[i].y - cw.pos.y) == far) near[n++] = i;
        }
    for (int k = 0; k < n; k++) {
        int i = near[k];
        CwCitizen c;
        int known = cw.passer[i] && cw_citizen(cw.citizen[i], &c), who = known ? c.who : i & 1;
        int kid = known && c.role == CW_CHILD, old = known && c.role >= CW_GRANDMA;
        float pitch = kid ? 300 : who & 1 ? 215 : 125, size = kid ? 1.12f : who & 1 ? 1.0f : .87f;
        cw_hail_say(k + 1, i, cw_hail_word(foreign && (i + roll) & 1 ? language : cw_region(), cw_mix(cw.anim_frame + i * 31u)), pitch * (old ? .9f : 1) * (1 + (i % 5 - 2) * .04f), size, 26 + k * 11);
        if (!cw.npc[i].step) {
            int dx = cw.pos.x - cw.npc[i].x, dy = cw.pos.y - cw.npc[i].y;
            cw.npc[i].dir = abs(dx) > abs(dy) ? dx > 0 ? 2 : 3 : dy > 0 ? 0 : 1;
        }
        if (cw.npc[i].wait < 90) cw.npc[i].wait = 90; /* Whoever is in the middle of a step stops after it. */
    }
    for (int k = 0; k < n && !cw.say.asked; k++) {
        CwCitizen c;
        unsigned id = cw.passer[near[k]] ? cw.citizen[near[k]] : 0;
        if (!cw_citizen(id, &c)) continue;
        int v = foreign ? cw_saying_pick(CW_HELLO, near[k], id, 0, CW_BIT(CW_V_SAID_PT + language)) : cw.hailed > 700 ? cw_saying_pick(CW_HELLO, near[k], id, 0, CW_BIT(CW_V_AGAIN)) : -1;
        if (v < 0) v = cw_saying_pick(CW_HELLO, near[k], id, 0, 0);
        if (v < 0) break;
        cw_saying_heard(v);
        cw_tell(cw_label((CwLabel *)&cw.folk->saying[v].text), &c, cw_saying_kin(&cw.folk->saying[v], id), cw.say.text, sizeof(cw.say.text));
        cw.say.slot = near[k];
        cw.say.asked = 0;
        cw.say.time = 100 + 4 * (int)strlen(cw.say.text);
        break;
    }
}
static void cw_greet_tick(void) {
    if (cw_hail.rest) cw_hail.rest--;
    if (cw.hailed) cw.hailed--;
    for (int k = 0; k < 5; k++) {
        if (cw_hail.by[k].wait) cw_hail.by[k].wait--;
        else if (cw_hail.by[k].show) cw_hail.by[k].show--;
    }
}
/* The word over the head, small enough to hide nothing. */
static void cw_draw_hail(const CwMap *m, int ox, int oy) {
    int left[5], top[5], right[5], n = 0;
    for (int k = 0; k < 5; k++) {
        CwHail *h = &cw_hail.by[k];
        if (!h->show || h->wait || (h->slot >= 0 && !m->spots[h->slot].w)) continue;
        int mx = (h->slot < 0 ? cw.pos.x : cw.npc[h->slot].x) * 32 + 16, my = (h->slot < 0 ? cw.pos.y : cw.npc[h->slot].y) * 32 + 30;
        int wide = typo_measure(TYPE_META, h->word->shown) + 12, x = cw_px(mx, my) - ox - wide / 2, y = cw_py(mx, my) - oy - 84 - (h->show > 44 ? (50 - h->show) / 2 : 3);
        for (int i = 0; i < n; i++) if (x < right[i] + 2 && x + wide + 2 > left[i] && abs(y - top[i]) < 22) { y = top[i] - 22; i = -1; } /* Never one on top of the other. */
        left[n] = x; top[n] = y; right[n++] = x + wide;
        if (x < 2 || x + wide > C_W - 2 || y < 2 || y > C_H - 24) continue;
        fill_rect_alpha(g_fb, x, y, wide, 20, RGB565(14, 18, 30), 196);
        draw_role_text(g_fb, x + 6, y + 1, wide, h->word->shown, h->slot < 0 ? RGB565(255, 214, 92) : RGB565(250, 246, 232), TYPE_META);
    }
}
