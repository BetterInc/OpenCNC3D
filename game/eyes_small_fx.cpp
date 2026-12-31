/* eyes_small_fx.cpp -- lasers, ants, harvester dust and screen wipes.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- gmwipe_mod.h ---------- */

/* The tile rip is kept for comparison only: OPENCNC3D_GFXWIPE=rip selects it. */
bool gmw_rip_on(void)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("OPENCNC3D_GFXWIPE"); on = (e && !strcmp(e, "rip")) ? 1 : 0; }
    return on == 1;
}

int    g_gmwState   = GMW_IDLE;
int    g_gmwQueued  = 0;
int    g_gmwTarget  = 0;
int    g_gmwFrom    = 0;
float  g_gmwT       = 0.0f;
float  g_gmwTitleT  = -1.0f;
int    g_gmwTitleMode = 0;
Uint32 g_gmwLastMs  = 0;
int    g_gmwFrozen  = 0;
unsigned g_gmwSeed  = 1;
Uint64 g_gmwSwitchAt = 0;
int    g_gmwWarmDue  = 0;
int    g_gmwWarmMode = 0;
int    g_gmwWarmBack = 0;
unsigned g_gmwWarmed = 0;
char   g_gmwWarmScen[20] = "";
GLuint g_gmwSnap = 0;
int    g_gmwSnapW = 0, g_gmwSnapH = 0;
GLuint g_gmwFontTex = 0;
int    g_gmwFontW = 0, g_gmwFontH = 0;
int    g_gmwFontTried = 0;
int    g_gmwCapH = 6;
GmwGlyph g_gmwGlyph[96];

GLuint gmw_upload_alpha(const unsigned char* px, int w, int h)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, w, h, 0, GL_ALPHA, GL_UNSIGNED_BYTE, px);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

void gmw_font_build(void)
{
    if (g_gmwFontTried) return;
    g_gmwFontTried = 1;
    const DB_Font* f = g_dbPack ? db_font(g_dbPack, "GRAD6FNT") : NULL;
    if (!f) {
        fprintf(stderr, "GFXWIPE|title unavailable: DOS pack has no GRAD6FNT\n");
        return;
    }
    /* Measure the capitals in the shipped glyph cells, excluding their shadow. */
    int capTop = f->maxh, capBottom = -1;
    for (int c = 'A'; c <= 'Z' && c < f->nchars; c++)
        for (int j = 0; j < f->maxh; j++)
            for (int i = 0; i < f->width[c] && i < f->maxw; i++)
                if ((f->cells[((size_t)c * f->maxh + j) * f->maxw + i] == 1 ||
                    f->cells[((size_t)c * f->maxh + j) * f->maxw + i] >= 4)) {
                    if (j < capTop) capTop = j;
                    if (j > capBottom) capBottom = j;
                }
    if (capBottom < capTop) return;
    g_gmwCapH = capBottom - capTop + 1;
    const int AW = 2048;
    int x = 0, y = 0, shelf = 0;
    memset(g_gmwGlyph, 0, sizeof g_gmwGlyph);
    /* Pack first, to know the height. */
    for (int c = 32; c < 127; c++) {
        if (!gmw_title_char(c)) continue;
        if (c >= f->nchars) continue;
        GmwGlyph* o = &g_gmwGlyph[c - 32];
        o->adv = (f->width[c] + DB_FONT6_XSPACING) * GMW_UP;
        o->xo = -GMW_PAD;
        o->yo = -capTop * GMW_UP - GMW_PAD;
        if (!f->width[c] || c == ' ') continue;
        const int w = f->width[c] * GMW_UP + 2 * GMW_PAD, h = f->maxh * GMW_UP + 2 * GMW_PAD;
        if (x + w > AW) { x = 0; y += shelf; shelf = 0; }
        o->x = x; o->y = y; o->w = w; o->h = h; o->have = 1;
        x += w;
        if (h > shelf) shelf = h;
    }
    int AH = 1;
    while (AH < y + shelf) AH <<= 1;
    std::vector<unsigned char> sharp((size_t)AW * AH, 0);
    /* Preserve the original pixel silhouettes, including the forked C&C lettering. */
    for (int c = 32; c < 127; c++) {
        const GmwGlyph* o = &g_gmwGlyph[c - 32];
        if (!o->have) continue;
        for (int j = 0; j < f->maxh * GMW_UP; j++)
            for (int i = 0; i < f->width[c] * GMW_UP; i++) {
                const size_t cell = ((size_t)c * f->maxh + j / GMW_UP) * f->maxw + i / GMW_UP;
                sharp[(size_t)(o->y + GMW_PAD + j) * AW + o->x + GMW_PAD + i] =
                    (f->cells[cell] == 1 || f->cells[cell] >= 4) ? 255 : 0;
            }
    }
    g_gmwFontW = AW; g_gmwFontH = AH;
    g_gmwFontTex = gmw_upload_alpha(sharp.data(), AW, AH);
    fprintf(stderr, "GFXWIPE|title font %dx%d from C&C GRAD6FNT, cap height %d\n",
            AW, AH, g_gmwCapH);
}

/* Width of a string at `scale` (1 = the grown face), with `track` extra between letters. */
float gmw_text_w(const char* s, float scale, float track)
{
    float w = 0.0f;
    int n = 0;
    for (const char* p = s; *p; p++) {
        const int c = (unsigned char)*p;
        if (c < 32 || c > 126) continue;
        w += g_gmwGlyph[c - 32].adv * scale;
        n++;
    }
    return w + (n > 1 ? (n - 1) * track : 0.0f);
}

/* One pass of a string with one texture; the caller sets the blend and the colour. */
void gmw_text_pass(GLuint tex, const char* s, float x, float top, float scale,
                          float track)
{
    const float us = 1.0f / (float)g_gmwFontW, vs = 1.0f / (float)g_gmwFontH;
    const float lineTop = floorf(top + 0.5f);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glBegin(GL_QUADS);
    for (const char* p = s; *p; p++) {
        const int c = (unsigned char)*p;
        if (c < 32 || c > 126) continue;
        const GmwGlyph* g = &g_gmwGlyph[c - 32];
        if (g->have) {
            const float gx = x + g->xo * scale, gy = lineTop + g->yo * scale;
            const float gw = g->w * scale, gh = g->h * scale;
            const float u0 = g->x * us, v0 = g->y * vs;
            const float u1 = (g->x + g->w) * us, v1 = (g->y + g->h) * vs;
            glTexCoord2f(u0, v0); glVertex2f(gx, gy);
            glTexCoord2f(u1, v0); glVertex2f(gx + gw, gy);
            glTexCoord2f(u1, v1); glVertex2f(gx + gw, gy + gh);
            glTexCoord2f(u0, v1); glVertex2f(gx, gy + gh);
        }
        x += g->adv * scale + track;
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

/* A string with a dark drop shadow, centred on cx, capitals starting at `top`, `caps`
   pixels tall. */
void gmw_text(const char* s, float cx, float top, float caps, float trackFrac,
                     float r, float g, float b, float a)
{
    const float scale = fmaxf(1.0f, floorf(caps / g_gmwCapH + 0.5f)) / GMW_UP;
    const float track = floorf(caps * trackFrac + 0.5f);
    const float x = floorf(cx - gmw_text_w(s, scale, track) * 0.5f + 0.5f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const int rim = (int)fmaxf(1.0f, floorf(caps * 0.06f + 0.5f));
    const int shadow = (int)fmaxf(2.0f, floorf(caps * 0.12f + 0.5f));
    glColor4f(0.0f, 0.0f, 0.0f, a);
    /* A solid surround keeps the ink readable on terrain; fill the longer drop shadow
       continuously so it stays attached to each letter. */
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy)
                gmw_text_pass(g_gmwFontTex, s, x + dx * rim, top + dy * rim, scale, track);
    for (int d = 1; d <= shadow; d++)
        gmw_text_pass(g_gmwFontTex, s, x + d, top + d, scale, track);
    glColor4f(r, g, b, a);
    gmw_text_pass(g_gmwFontTex, s, x, top, scale, track);
}

short* g_gmwRumble = NULL;
int    g_gmwRumbleN = 0;
int    g_gmwRumbleVoice = -1;

void gmw_rumble_play(void)
{
    if (!g_au) return;
    gmw_rumble_build();
    if (!g_gmwRumble) return;
    Mixer* m = cnc_audio_mixer(g_au);
    if (g_gmwRumbleVoice >= 0 && mixer_voice_active(m, g_gmwRumbleVoice))
        mixer_voice_stop(m, g_gmwRumbleVoice);
    /* priority 200: above the battle's ordinary effects, so a busy fight cannot steal
       the one sound that says the picture just changed */
    g_gmwRumbleVoice = mixer_play(m, MIX_BUS_FX, g_gmwRumble, g_gmwRumbleN, 800, gmw_rumble_pan(0.0f), 200);
    printf("GFXWIPE|rumble|%s\n", g_gmwRumbleVoice >= 0 ? "playing" : "REFUSED");
    fflush(stdout);
}

/* THE RUMBLE ON ITS OWN, rendered through a fresh copy of the game's mixer with the same
   left-to-right pan steps gmw_rumble_follow gives it at 60 frames a second, and written
   as a stereo WAV. For a gate, and for a listener who is not at the machine: the headless
   recorder only advances with engine ticks, so a switch between ticks never reaches it. */
int gmw_rumble_wav(const char* path)
{
    gmw_rumble_build();
    if (!g_gmwRumble) return 0;
    Mixer* m = mixer_create();
    WavOut* w = m ? wav_open(path, MIX_RATE, 2) : NULL;
    if (!w) { if (m) mixer_destroy(m); return 0; }
    const int v = mixer_play(m, MIX_BUS_FX, g_gmwRumble, g_gmwRumbleN, 800, gmw_rumble_pan(0.0f), 200);
    const int frame = MIX_RATE / 60;                 /* one display frame of samples */
    std::vector<short> buf((size_t)frame * 2);
    const long total = (long)g_gmwRumbleN + MIX_RATE / 4;
    for (long at = 0; at < total; at += frame) {
        const float p = (float)at / (float)MIX_RATE / GMW_RIP_S;
        if (v >= 0 && mixer_voice_active(m, v))
            mixer_voice_gain(m, v, 800, gmw_rumble_pan(p));
        mixer_render(m, &buf[0], frame);
        wav_write(w, &buf[0], (long)frame * 2);
    }
    const int pk = wav_peak(w);
    const double rms = wav_rms(w);
    wav_close(w);
    mixer_destroy(m);
    printf("GFXWIPE|rumble wav|%s|peak=%d|rms=%.0f\n", path, pk, rms);
    fflush(stdout);
    return 1;
}

float g_gmwMapRect[4] = { 0, 0, 0, 0 };
int   g_gmwMapRectOn = 0;

void gmw_tile_push(const float* x, const float* y, int fbw, int fbh, int hud, float jitter)
{
    GmwTile t;
    float minx = 1e9f, maxx = -1e9f;
    for (int i = 0; i < 4; i++) {
        t.x[i] = x[i]; t.y[i] = y[i];
        t.u[i] = x[i] / (float)fbw;
        t.v[i] = 1.0f - y[i] / (float)fbh;
        if (x[i] < minx) minx = x[i];
        if (x[i] > maxx) maxx = x[i];
    }
    t.size = maxx - minx;
    t.trig = minx + jitter * t.size;
    t.hud  = hud;
    t.id   = (unsigned)g_gmwTiles.size() * 7919u + 17u;
    g_gmwTiles.push_back(t);
}

/* A strip of the screen outside the map (the bar above a letterboxed Classic view, say),
   cut into pieces a cell wide so it tears with the ground rather than lifting whole. */
void gmw_strip_push(float x0, float y0, float x1, float y1, float step, int fbw, int fbh,
                           unsigned salt)
{
    if (y1 - y0 < 0.5f) return;
    if (step < 8.0f) step = 8.0f;
    int k = 0;
    for (float x = x0; x < x1 - 0.5f; x += step, k++)
        gmw_rect_push(x, y0, fminf(x + step, x1), y1, fbw, fbh, 1,
                      (gmw_rand(salt, (unsigned)k) - 0.5f) * 0.9f);
}

/* Called at the snapshot, while the OLD mode's camera and layout are still the ones on
   screen: every cell's corners through that camera. */
void gmw_rip_capture(int fbw, int fbh)
{
    g_gmwTiles.clear();
    g_gmwMapRectOn = 0;
    const float W = (float)fbw, H = (float)fbh;
    sb_layout(fbw, fbh);
    const bool flat = g_fx.dos_classic;
    float mx0 = 0.0f, my0 = 0.0f, mx1 = W, my1 = H;     /* the map's screen rectangle */
    float cellPx = H / 8.0f;
    float panelX = g_dbW > 0.0f ? sb_panel_x(fbw) : W;
    if (flat) {
        const float scale = g_dos2dRa ? (float)g_ra95WorldScale : (float)g_dbScale;
        const int viewW = g_dos2dRa ? g_ra95ViewW : 240;
        const int viewH = g_dos2dRa ? g_ra95ViewH : 200;
        mx0 = g_dbX0 - (float)viewW * scale; mx1 = g_dbX0;
        my0 = g_dbY0;                        my1 = g_dbY0 + (float)viewH * scale;
        cellPx = 24.0f * scale;
        panelX = g_dbX0;
    } else {
        mx1 = panelX;
    }
    if (mx0 < 0.0f) mx0 = 0.0f;
    if (my0 < 0.0f) my0 = 0.0f;
    if (mx1 > W) mx1 = W;
    if (my1 > H) my1 = H;
    g_gmwMapRect[0] = mx0; g_gmwMapRect[1] = my0; g_gmwMapRect[2] = mx1; g_gmwMapRect[3] = my1;
    g_gmwMapRectOn = 1;

    static const int OX[4] = { 0, 1, 1, 0 }, OZ[4] = { 0, 0, 1, 1 };
    int cells = 0;
    for (int cz = 0; cz < g_gridH; cz++) {
        for (int cx = 0; cx < g_gridW; cx++) {
            float x[4], y[4];
            bool ok = true;
            for (int i = 0; i < 4 && ok; i++) {
                const float wx = (float)(cx + OX[i]), wz = (float)(cz + OZ[i]);
                const float wy = flat ? 0.0f : terrain_cell_corner_y(cx,cz,cx+OX[i],cz+OZ[i]);
                ok = project_point(wx, wy, wz, fbw, fbh, &x[i], &y[i]);
            }
            if (!ok) continue;                        /* a corner behind the camera */
            float minx = x[0], maxx = x[0], miny = y[0], maxy = y[0];
            for (int i = 1; i < 4; i++) {
                if (x[i] < minx) minx = x[i]; if (x[i] > maxx) maxx = x[i];
                if (y[i] < miny) miny = y[i]; if (y[i] > maxy) maxy = y[i];
            }
            if (maxx <= mx0 || minx >= mx1 || maxy <= my0 || miny >= my1) continue;
            if (maxx - minx > W || maxy - miny > H) continue;   /* a cell on the eye's own plane */
            if (maxy - miny < 1.5f && maxx - minx < 1.5f) continue;   /* a sliver at the horizon */
            if (flat) {
                /* Classic's cells are rectangles: clip the ones at the window's edge, so the
                   piece is the part that was on screen and nothing of the sidebar. */
                for (int i = 0; i < 4; i++) {
                    x[i] = x[i] < mx0 ? mx0 : x[i] > mx1 ? mx1 : x[i];
                    y[i] = y[i] < my0 ? my0 : y[i] > my1 ? my1 : y[i];
                }
            }
            gmw_tile_push(x, y, fbw, fbh, 0, (gmw_rand((unsigned)cx, (unsigned)cz) - 0.5f) * 1.6f);
            cells++;
        }
    }
    /* What is left of the screen: strips round the map, and the sidebar in one piece. */
    gmw_strip_push(0.0f, 0.0f, panelX, my0, cellPx, fbw, fbh, 901u);
    gmw_strip_push(0.0f, my1, panelX, H, cellPx, fbw, fbh, 902u);
    gmw_strip_push(0.0f, my0, mx0, my1, cellPx, fbw, fbh, 903u);
    gmw_rect_push(panelX, 0.0f, W, H, fbw, fbh, 1, 0.0f);
    fprintf(stderr, "GFXWIPE|rip: %d cells, %d pieces, map %.0f,%.0f-%.0f,%.0f, panel at %.0f\n",
            cells, (int)g_gmwTiles.size(), mx0, my0, mx1, my1, panelX);
}

/* One tile at `q` of its own time (0 at rest, 1 gone): where its corners are in the
   overlay's space, and which way it faces. */
void gmw_tile_place(const GmwTile* t, float q, float W, float H, float D,
                           float* px, float* py, float* pz, int* front, float* shade)
{
    /* THE HINGE is through the middle of the tile's RIGHTMOST edge on the screen: the
       carpet is ripped up from the left, so each tile's left side is what comes up, and
       it turns over towards the right. Each tile's axis is tilted a little from that
       edge, its own way, so a column of tiles does not come up as one slat. */
    int ha = 1, hb = 2;
    {
        float best = -1e9f;
        for (int e = 0; e < 4; e++) {
            const int a = e, b = (e + 1) & 3;
            const float mid = 0.5f * (t->x[a] + t->x[b]);
            if (mid > best) { best = mid; ha = a; hb = b; }
        }
    }
    const float ax = 0.5f * (t->x[ha] + t->x[hb]), ay = 0.5f * (t->y[ha] + t->y[hb]);
    float dx = t->x[hb] - t->x[ha], dy = t->y[hb] - t->y[ha];
    {
        const float l = sqrtf(dx * dx + dy * dy);
        if (l > 1e-4f) { dx /= l; dy /= l; } else { dx = 0.0f; dy = 1.0f; }
        const float tilt = (gmw_rand(t->id, 3u) - 0.5f) * 0.42f;    /* about +-12 degrees */
        const float ct = cosf(tilt), st = sinf(tilt);
        const float rx = dx * ct - dy * st, ry = dx * st + dy * ct;
        dx = rx; dy = ry;
    }
    /* e: the in-plane direction from the hinge towards the tile's lifting side. */
    float ex = -dy, ey = dx;
    {
        float side = 0.0f;
        for (int i = 0; i < 4; i++) side += (t->x[i] - ax) * ex + (t->y[i] - ay) * ey;
        if (side < 0.0f) { ex = -ex; ey = -ey; }
    }
    /* THE MOTION. The turn: the left side comes up towards the eye and over to the
       right, past upright, in the first six tenths, as a carpet's edge does when it is
       pulled up and thrown over. The flight: from a third in the tile lets go, keeps
       turning, and flies to the right and a little up before it drops, fading in its
       last four tenths. Its own number gives it its own spin, reach and height. */
    const float turn  = gmw_smooth(0.0f, 0.60f, q);
    const float fly   = gmw_smooth(0.33f, 1.0f, q);
    const float theta = 2.6f * turn + (0.8f + 0.8f * gmw_rand(t->id, 5u)) * fly;
    const float hx = ax + (3.0f + 2.5f * gmw_rand(t->id, 6u)) * t->size * powf(fly, 1.5f);
    const float hy = ay - (0.8f + 0.8f * gmw_rand(t->id, 7u)) * t->size * fly
                   + 1.6f * t->size * fly * fly;
    const float hz = 0.45f * t->size * turn + 0.5f * t->size * fly;
    const float c = cosf(theta), sn = sinf(theta);
    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
    for (int i = 0; i < 4; i++) {
        const float vx = t->x[i] - ax, vy = t->y[i] - ay;
        const float along = vx * dx + vy * dy;
        const float out   = vx * ex + vy * ey;
        px[i] = hx + along * dx + out * c * ex;
        py[i] = hy + along * dy + out * c * ey;
        pz[i] = hz + out * sn;
        cx += px[i] * 0.25f; cy += py[i] * 0.25f; cz += pz[i] * 0.25f;
    }
    /* The face the eye sees: the tile's normal against the line to the eye. */
    const float nx = -sn * ex, ny = -sn * ey, nz = c;
    const float vx = W * 0.5f - cx, vy = H * 0.5f - cy, vz = D - cz;
    *front = (nx * vx + ny * vy + nz * vz) > 0.0f ? 1 : 0;
    /* Lit the same on either face: full as it lies, a little darker as it tilts, so the
       peel has a shadow side; the underside shows the same picture as the top. */
    *shade = 0.65f + 0.35f * fabsf(c);
}

void gmw_draw_swipe(int fbw, int fbh)
{
    const float W = (float)fbw, H = (float)fbh;
    const float u = H / 800.0f;
    const float front = W * gmw_ease_out(g_gmwT / GMW_SWIPE_S);

    /* the old picture, right of the line */
    if (front < W) {
        cnc_screen_viewport(fbw, fbh);
        glDisable(GL_BLEND);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_gmwSnap);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        const float u0 = front / W;
        glBegin(GL_QUADS);
        glTexCoord2f(u0, 1.0f);   glVertex2f(front, 0.0f);
        glTexCoord2f(1.0f, 1.0f); glVertex2f(W, 0.0f);
        glTexCoord2f(1.0f, 0.0f); glVertex2f(W, H);
        glTexCoord2f(u0, 0.0f);   glVertex2f(front, H);
        glEnd();
        glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
    }

    /* the line: green in Tiberian Dawn, red in Red Alert */
    const float r = g_raModule ? 0.95f : 0.24f;
    const float g = g_raModule ? 0.16f : 0.95f;
    const float b = g_raModule ? 0.12f : 0.30f;
    const float core = 2.0f * u, glow = 18.0f * u;
    glShadeModel(GL_SMOOTH);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glBegin(GL_QUADS);
    glColor4f(r, g, b, 0.0f);  glVertex2f(front - glow, 0); glVertex2f(front - glow, H);
    glColor4f(r, g, b, 0.45f); glVertex2f(front, H);        glVertex2f(front, 0);
    glColor4f(r, g, b, 0.45f); glVertex2f(front, 0);        glVertex2f(front, H);
    glColor4f(r, g, b, 0.0f);  glVertex2f(front + glow, H); glVertex2f(front + glow, 0);
    glEnd();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    glColor4f(r, g, b, 1.0f);
    glVertex2f(front - core, 0); glVertex2f(front + core, 0);
    glVertex2f(front + core, H); glVertex2f(front - core, H);
    glEnd();
}

void gmw_draw_rip(int fbw, int fbh)
{
    const float W = (float)fbw, H = (float)fbh;
    const float t = g_gmwT;
    const float p = t / GMW_RIP_S;
    const float u = H / 800.0f;
    const float front = W * gmw_ease(p);
    float r, g, b;
    gmw_mode_rgb(g_gmwTarget, &r, &g, &b);

    /* THE OVERLAY'S SPACE: a perspective whose z = 0 plane is the screen in pixels, y
       down, the eye at (W/2, H/2, D) looking straight at it. A tile at rest is drawn
       exactly where the snapshot had it; a lifted one comes towards the eye. */
    const double D = 1.5 * (double)fbh, n = D * 0.05, f = D * 8.0;
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glFrustum(-0.5 * W * n / D, 0.5 * W * n / D, 0.5 * H * n / D, -0.5 * H * n / D, n, f);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glTranslated(-0.5 * W, -0.5 * H, -D);
    {   /* The pieces jolt with the ground beneath them: the camera shake the rip holds
           (gmw_frame), turned into pixels at the look-at depth, so the old picture and
           the new one shake as one surface. */
        float sx, sz;
        shake_offset(&sx, &sz);
        const float ppc = g_fx.dos_classic ? 24.0f * (float)g_dbScale : W / 24.6f;
        glTranslatef(-sx * ppc, -sz * ppc * 0.7f, 0.0f);
    }

    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_gmwSnap);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    const int N = (int)g_gmwTiles.size();
    for (int pass = 0; pass < 2; pass++) {
        /* Pass 0: the map's pieces, held inside the map's rectangle so a lifting cell
           never shows from under the sidebar. Pass 1: the HUD's pieces, unclipped. */
        if (pass == 0 && g_gmwMapRectOn) {
            const float x0 = g_gmwMapRect[0], y0 = g_gmwMapRect[1];
            const float x1 = g_gmwMapRect[2], y1 = g_gmwMapRect[3];
            glScissor(g_vpOffX + (int)x0, g_vpOffY + (int)(H - y1), (int)(x1 - x0), (int)(y1 - y0));
            glEnable(GL_SCISSOR_TEST);
        } else {
            cnc_screen_viewport(fbw, fbh);   /* its own scissor, or none */
        }
        /* Every piece in one textured batch: both faces carry the picture. */
        glEnable(GL_TEXTURE_2D);
        glBegin(GL_QUADS);
        for (int i = 0; i < N; i++) {
            const GmwTile* tl = &g_gmwTiles[i];
            if (tl->hud != pass) continue;
            const float t0 = GMW_RIP_S * gmw_ease_inv(tl->trig / W);
            const float q = (t - t0) / GMW_TILE_S;
            if (q >= 1.0f) continue;
            if (q <= 0.0f) {
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                for (int k = 0; k < 4; k++) {
                    glTexCoord2f(tl->u[k], tl->v[k]);
                    glVertex3f(tl->x[k], tl->y[k], 0.0f);
                }
                continue;
            }
            float px[4], py[4], pz[4], shade;
            int fr;
            gmw_tile_place(tl, q, W, H, (float)D, px, py, pz, &fr, &shade);
            const float a = 1.0f - gmw_smooth(0.60f, 1.0f, q);
            (void)fr;
            /* A touch of the arriving mode's colour on the lit face as it swings, the way
               the line's wash coloured what it uncovered. */
            const float warm = 0.18f * gmw_smooth(0.0f, 0.5f, q) * (1.0f - gmw_smooth(0.5f, 1.0f, q));
            glColor4f(shade + warm * r, shade + warm * g, shade + warm * b, a);
            for (int k = 0; k < 4; k++) {
                glTexCoord2f(tl->u[k], tl->v[k]);
                glVertex3f(px[k], py[k], pz[k]);
            }
        }
        glEnd();
    }
    cnc_screen_viewport(fbw, fbh);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    /* THE FRONT ITSELF, in the flat overlay: the old picture darkens where it is about to
       be torn, as a carpet does where it is pulled, and the new picture behind the front
       carries a faint wash of the arriving mode's colour (gmw_mode_rgb). */
    if (front > -200.0f * u && front < W + 200.0f * u) {
        glShadeModel(GL_SMOOTH);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBegin(GL_QUADS);
        glColor4f(0.0f, 0.0f, 0.0f, 0.30f); glVertex2f(front, 0); glVertex2f(front, H);
        glColor4f(0.0f, 0.0f, 0.0f, 0.0f);  glVertex2f(front + 90.0f * u, H); glVertex2f(front + 90.0f * u, 0);
        glEnd();
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glBegin(GL_QUADS);
        glColor4f(r, g, b, 0.0f);   glVertex2f(front - 220.0f * u, 0); glVertex2f(front - 220.0f * u, H);
        glColor4f(r, g, b, 0.10f);  glVertex2f(front, H); glVertex2f(front, 0);
        glEnd();
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

/* ================================================================================== *
 *  THE RUMBLE
 *
 *  The rip's sound, SYNTHESISED once at boot like the rain (rain_audio.h), to
 *  the front's own motion: a low rumble, the ground coming up.
 *
 *    THE BODY    noise through a resonant low pass near 65 Hz: the weight. (A random
 *                walk was tried first and put nearly all the energy below 40 Hz, where
 *                most speakers have nothing to say.)
 *    THE ROLL    noise through a second resonance near 95 Hz: the movement in it.
 *    THE GRIND   a band in the low mids, for the pieces against each other.
 *
 *  Measured on the rendered clip: about a third of the energy below 40 Hz, two fifths
 *  between 40 and 80, a fifth between 80 and 160, centroid near 110 Hz.
 *
 *  The loudness follows the front's speed, rising quickly and letting go slowly, and it
 *  runs on past the crossing for the last pieces' flight before it fades.
 * ================================================================================== */
void gmw_rumble_build(short** out, int* outN)
{
    const float total = GMW_RIP_S + GMW_TILE_S + 0.45f;
    const int N = (int)(MIX_RATE * total);
    float* b = (float*)malloc(sizeof(float) * (size_t)N);
    short* pcm = (short*)malloc(sizeof(short) * (size_t)N);
    if (!b || !pcm) { free(b); free(pcm); return; }
    unsigned lcg = 0x13579BDFu;               /* a fixed generator: the same bytes every run */
    const float fs = (float)MIX_RATE;
    const float f1 = 2.0f * sinf(3.14159265f * 65.0f / fs);
    const float f2 = 2.0f * sinf(3.14159265f * 95.0f / fs);
    const float fg = 2.0f * sinf(3.14159265f * 230.0f / fs);
    float l1 = 0.0f, b1 = 0.0f, l2 = 0.0f, b2 = 0.0f, lg = 0.0f, bg = 0.0f;
    float env = 0.0f, peak = 0.0f;
    for (int i = 0; i < N; i++) {
        const float t = (float)i / fs;
        const float p = t / GMW_RIP_S;
        const float sp = gmw_speed(p);                        /* the front's speed, 0..1 */
        lcg = lcg * 1664525u + 1013904223u;
        const float x = (float)(int)(lcg >> 8) * (1.0f / 8388608.0f) - 1.0f;
        /* the loudness: with the front, quick to rise, slow to let go; after the crossing
           it holds for the last pieces, then goes */
        const float target = p <= 1.0f ? 0.30f + 0.70f * powf(sp, 0.6f)
                           : (t < GMW_RIP_S + GMW_TILE_S * 0.6f ? 0.30f : 0.0f);
        env += (target - env) * (target > env ? 0.0009f : 0.00010f) * (44100.0f / fs);
        l1 += f1 * b1; { const float h = x - l1 - 0.50f * b1; b1 += f1 * h; }
        l2 += f2 * b2; { const float h = x - l2 - 0.45f * b2; b2 += f2 * h; }
        lg += fg * bg; { const float h = x - lg - 0.70f * bg; bg += fg * h; }
        const float v = env * (l1 * 1.00f + l2 * 0.60f + bg * 0.30f);
        b[i] = v;
        if (fabsf(v) > peak) peak = fabsf(v);
    }
    const float sc = peak > 1e-6f ? 21000.0f / peak : 0.0f;
    const int ramp = (int)(fs * 0.010f);
    for (int i = 0; i < N; i++) {
        float v = b[i] * sc;
        if (i < ramp) v *= (float)i / ramp;
        if (i > N - 1 - ramp) v *= (float)(N - 1 - i) / ramp;
        pcm[i] = (short)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : (int)v);
    }
    free(b);
    *out = pcm;
    *outN = N;
    fprintf(stderr, "GFXWIPE|rumble built: %d samples at %d Hz\n", N, MIX_RATE);
}

/* The mode in use becomes `mode`, through the Visuals screen's own apply, so every mode
   keeps its own settings and the choice is written to the preset like a dialog click. */
void gmw_switch_quiet(int mode)
{
    DOPT_Visuals v;
    memset(&v, 0, sizeof v);
    vis_from_fx(&v);
    v.mode = g_gunGraphicsBeforeMatch >= 0 ? FX_MODE_ENHANCED : mode;
    opt_apply_visuals(NULL, &v);
    dopt_set_visuals(&g_optState, &v);
}

/* SPACE. A press while the line is crossing is kept, one deep, and taken when it lands,
   so a quick double press goes two modes on rather than being lost. */
void gmw_request(void)
{
    if (g_gunGraphicsBeforeMatch >= 0) return;
    if (g_gmwState != GMW_IDLE || g_gmwWarming) { g_gmwQueued = 1; return; }
    g_gmwFrom = fx_mode_of(&g_fx);
    g_gmwTarget = (g_gmwFrom + 1) % FX_MODE_COUNT;
    /* WHERE N64 IS NOT OFFERED (Red Alert, which has only Classic and Enhanced: the
       cartridge never had its art), SPACE steps over it, as the Visuals screen does. The
       module itself is asked as well as the dialog's flag, as the warm-up below asks it:
       the flag is set by the front end, and a mission started without it (a scripted
       run) would otherwise step into an N64 picture no player of Red Alert can reach. */
    if (g_gmwTarget == FX_MODE_N64 && (g_optState.n64_unavailable || g_raModule))
        g_gmwTarget = (g_gmwTarget + 1) % FX_MODE_COUNT;
    g_gmwState = GMW_CAPTURE;
}

void gmw_capture(int fbw, int fbh)
{
    if (!g_gmwSnap) glGenTextures(1, &g_gmwSnap);
    glBindTexture(GL_TEXTURE_2D, g_gmwSnap);
    if (g_gmwSnapW != fbw || g_gmwSnapH != fbh) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, fbw, fbh, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
        g_gmwSnapW = fbw; g_gmwSnapH = fbh;
    }
    glReadBuffer(GL_BACK);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, fbw, fbh);
    glBindTexture(GL_TEXTURE_2D, 0);
}

GLint g_gmwQuietFb = 0, g_gmwQuietVp[4];
int g_gmwQuietActive = 0;
int g_gmwQuietWarming = 0;

int gmw_quiet_enter(void)
{
    const int back = fx_mode_of(&g_fx);
    /* (the warm-up's own flag is kept, not cleared on the way out: a quiet switch inside a
       warm-up would otherwise end that warm-up without its frame, leaving the warm-up's mode
       on screen for good) */
    g_gmwQuietWarming = g_gmwWarming;
    g_gmwWarming = 1;
    gmw_switch_quiet(FX_MODE_ENHANCED);
    /* as inside an Enhanced frame: the chain is running (the builders ask fx_unified_lighting
       and water_fx_wanted), with nothing of it bound */
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g_gmwQuietFb);
    glGetIntegerv(GL_VIEWPORT, g_gmwQuietVp);
    g_gmwQuietActive = g_fxActive;
    g_fxActive = g_fxUsable ? 1 : 0;
    return back;
}

/* One task: true when it built something (and so took this frame). */
bool gmw_prewarm_task(int task, const char** what)
{
    const int mode = fx_mode_of(&g_fx);
    const float* enh = g_fx.mode_row[FX_MODE_ENHANCED];
    const int enhTex = (int)(enh[FXR_TEXSET] + 0.5f);
    switch (task) {
    case GMW_T_CHAIN:
        /* THE CHAIN'S SHADERS, the cloud mask and the framebuffers: only Classic never
           boots them. */
        if (g_fxBooted) return false;
        fx_boot();
        *what = "post chain";
        return true;
    case GMW_T_FIELD:
        /* THE WATER FIELD FOR N64, read from the cartridge's own tiles. Only Classic never
           builds it, and Red Alert has no N64 picture to build it for: Enhanced's own,
           with its own cut, is the next task's. */
        if (mode != FX_MODE_CLASSIC || g_optState.n64_unavailable || g_raModule
            || g_fx.mode_row[FX_MODE_N64][FXR_WATER] < 0.5f)
            return false;
        water_field_sync();
        *what = "water field";
        return true;
    case GMW_T_SHEET:
        /* ENHANCED'S GROUND SHEET: 4992 x 4212 under Tiberian Dawn, interpolated from its
           pack; Red Alert's ground with its heights and its sheet */
        if (enhTex != FX_TEX_ENH) return false;
        if (!g_raModule) {
            if (g_pack.terrainTexEnh >= 0 || g_pack.enhTried) return false;
            terrain_enh_ensure();
        } else {
            const int back = gmw_quiet_enter();
            ra3d_ground_ensure();
            gmw_quiet_leave(back);
        }
        *what = "Enhanced's ground sheet";
        return true;
    case GMW_T_WATER: {
        /* ENHANCED'S WATER FIELD, through its own cut of the coast (Tiberian Dawn's sea is
           cut along the painted sheet's edge, not the cartridge tiles') */
        if (enh[FXR_WATER] < 0.5f) return false;
        const int back = gmw_quiet_enter();
        if (g_fx.water_fx) water_field_sync();
        gmw_quiet_leave(back);
        *what = "Enhanced's water field";
        return true;
    }
    case GMW_T_COAST: {
        /* ENHANCED'S SOFT COAST, the sheet its sea draws the shore through, for the atlas
           Enhanced's own settings pick. */
        if (enh[FXR_WATER] < 0.5f) return false;
        const int ai = (enhTex == FX_TEX_ENH && g_pack.terrainTexEnh >= 0) ? g_pack.terrainTexEnh
                     : (enhTex != FX_TEX_N64 && enhTex != FX_TEX_REMASTER && g_pack.terrainTexDos >= 0)
                           ? g_pack.terrainTexDos
                     : (enhTex == FX_TEX_REMASTER && g_pack.terrainTexRemaster >= 0)
                           ? g_pack.terrainTexRemaster
                     : g_pack.terrainTex;
        water_soft_prepare(ai, enh[FXR_BILINEAR] >= 0.5f ? 1 : 0);
        *what = "Enhanced's soft coast";
        return true;
    }
    case GMW_T_SURFACE: {
        /* THE RAISED GROUND'S SURFACE, read back from the sheet the water has just cut */
        const int back = gmw_quiet_enter();
        if (g_raModule) terrain_surface_prepare_scene();
        else terrain_surface_prepare_td();
        gmw_quiet_leave(back);
        *what = "Enhanced's ground surface";
        return true;
    }
    case GMW_T_CLEAR: {
        /* THE CLEAR GROUND'S THREE MATERIALS: their field, from the map's own templates */
        const int back = gmw_quiet_enter();
        g_clearBlendPrepareOnly = true;
        if (g_raModule) ra3d_draw_clear_blend();
        else draw_clear_blend_td(false);
        g_clearBlendPrepareOnly = false;
        gmw_quiet_leave(back);
        *what = "Enhanced's clear ground";
        return true;
    }
    case GMW_T_GRASS: {
        /* THE GRASS: its masks, its blades and its colour, off Enhanced's own ground */
        if (enh[FXR_GRASS] < 0.5f) return false;
        const int back = gmw_quiet_enter();
        if (g_fx.grass) grass_bake_sync(grass_bake_cfg_default());
        gmw_quiet_leave(back);
        *what = "Enhanced's grass";
        return true;
    }
    case GMW_T_LIGHT: {
        /* THE LIGHT PASS'S BUILD with the ground bounce compiled in, the one Enhanced's
           first frame asks for (fx_boot made the plain ones) */
        const int back = gmw_quiet_enter();
        if (g_fxUsable && bounce_wanted()) {
            const int gtao = (g_fx.ssao_on && g_fx.ao_mode >= 0.5f && g_fxPGtao && g_fxPLightGtao) ? 1 : 0;
            fx_light_variant(gtao, (g_fx.linear_on && fx_hdr_want()) ? 2 : 1);
        }
        gmw_quiet_leave(back);
        *what = "Enhanced's light pass";
        return true;
    }
    case GMW_T_AMBIENCE: {
        /* THE MAP'S AMBIENT BEDS (ambience_mod.h): the clips Enhanced's camera hears,
           decoded, which its first tick otherwise reads (two of them, 30 ms) */
        int w = 0, h = 0;
        SDL_Window* win = SDL_GL_GetCurrentWindow();
        if (win) SDL_GL_GetDrawableSize(win, &w, &h);
        if (w <= 0 || h <= 0) return false;
        const int back = gmw_quiet_enter();
        ambience_prepare_loading(w, h);
        gmw_quiet_leave(back);
        *what = "Enhanced's ambience";
        return true;
    }
    }
    return false;
}

char g_gmwPrewarmScen[20] = "";
unsigned g_gmwPrewarmDone = 0;
bool g_gmwVehiclesDone = false;

/* AT LOADING, in a player's run that starts a mission in Classic or N64 (enh_ahead_on):
   every task at once, before the mission's first frame, where a wait reads as loading.
   About half a second of Tiberian Dawn's loading, measured on a busy machine; the frames
   after it then only meet what is built. The frame hook below is the same list one task a
   frame, for whatever loading did not reach (a mission entered with the prewarm off, then
   allowed by a script's `gfxprebuild`, which runs this too). */
void gmw_prewarm_loading(void)
{
    if (!enh_ahead_on() || g_gmwWarming || g_gmwWarmDue) return;
    /* (a mission loaded again under the same name, a restart, starts the list over: what
       its last run built may have gone with its pack, and a builder whose work is still
       there answers at once) */
    snprintf(g_gmwPrewarmScen, sizeof g_gmwPrewarmScen, "%s", g_pack.scen);
    g_gmwPrewarmDone = 0;
    g_gmwVehiclesDone = false;
    g_gmwWarmed = 0;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    int built = 0;
    for (int task = 0; task < GMW_T_COUNT; task++) {
        if (g_gmwPrewarmDone & (1u << task)) continue;
        g_gmwPrewarmDone |= 1u << task;
        const char* what = NULL;
        const Uint64 a = SDL_GetPerformanceCounter();
        if (!gmw_prewarm_task(task, &what) || !what) continue;
        built++;
        fprintf(stderr, "GFXWIPE|%s built at loading in %.1f ms\n", what,
                (double)(SDL_GetPerformanceCounter() - a) * 1000.0
                    / (double)SDL_GetPerformanceFrequency());
    }
    while (!g_gmwVehiclesDone) {
        if (evhc_ahead_step()) built++;
        else g_gmwVehiclesDone = true;
    }
    if (built)
        fprintf(stderr, "GFXWIPE|Enhanced's inputs built at loading: %d in %.1f ms\n", built,
                (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                    / (double)SDL_GetPerformanceFrequency());
}

void gmw_prewarm(void)
{
    if (g_rtpAllow != 1) return;
    gmw_prewarm_scen();
    const int mode = fx_mode_of(&g_fx);
    const int f = g_rtpFrames;
    Uint64 t0;
    const char* what = NULL;

    t0 = SDL_GetPerformanceCounter();
    /* ONE TASK A FRAME from the second frame, while another mode is on screen: the mode
       on screen does not need any of it, and Enhanced, if it is on screen, builds its own
       as it always has. A task with nothing to do takes no frame. None runs while the
       hidden warm-up below holds the screen: the mode on screen then is the warm-up's,
       not the player's. */
    if (f >= 2 && mode != FX_MODE_ENHANCED && !g_gmwWarming && !g_gmwWarmDue) {
        for (int task = 0; task < GMW_T_COUNT && !what; task++) {
            if (g_gmwPrewarmDone & (1u << task)) continue;
            g_gmwPrewarmDone |= 1u << task;
            gmw_prewarm_task(task, &what);
        }
        /* THEN THE REMASTERED VEHICLES on the map, a type a frame: their standing
           textures on the card (evhc_mod.h) */
        if (!what && !g_gmwVehiclesDone) {
            if (evhc_ahead_step()) what = "a remastered vehicle";
            else g_gmwVehiclesDone = true;
        }
    }
    /* THEN THE REST, whatever it is: each mode not yet drawn this mission is drawn once,
       for one frame, under a snapshot of the frame before (gmw_frame), which is the only
       way to be sure every shader, target and upload it will ask for exists before a
       player asks for it. By now Enhanced's frame meets what the tasks above built. */
    if (!what && f >= 8 && g_gmwState == GMW_IDLE && !g_gmwWarmDue && !g_gmwWarming) {
        g_gmwWarmed |= 1u << mode;
        for (int m = 0; m < FX_MODE_COUNT; m++) {
            if (g_gmwWarmed & (1u << m)) continue;
            /* (never shown: Red Alert has no N64 picture, whether or not the options
               dialog has been opened to say so) */
            if (m == FX_MODE_N64 && (g_optState.n64_unavailable || g_raModule)) continue;
            g_gmwWarmDue = 1;
            g_gmwWarmMode = m;
            break;
        }
    }
    if (what)
        fprintf(stderr, "GFXWIPE|%s ready ahead of time in %.1f ms\n", what,
                (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                    / (double)SDL_GetPerformanceFrequency());
}

/* Called once a frame, after fx_present. */
void gmw_frame(int fbw, int fbh)
{
    gmw_font_build();   /* once, on the first frame, so the first press has no build in it */
    if (g_au) gmw_rumble_build();
    /* A scripted still's settle frames (fx_taa_settle_begin) are not frames of play: the
       ground build, the other modes' warm-up and the wipe's clock all wait, so the frame
       the still keeps is the first one they see, as it is without the blend. The settle
       frames are never shown, so nothing drawn below is missed. */
    if (g_fxTaaSettling) return;
    /* And everything the other two modes build the first time they are drawn. */
    terrain_remaster_prebuild_tick();
    gmw_prewarm();

    {
        const Uint32 now = SDL_GetTicks();
        float dt = g_gmwLastMs ? (float)(now - g_gmwLastMs) / 1000.0f : 0.0f;
        g_gmwLastMs = now;
        if (dt > 1.0f / 30.0f) dt = 1.0f / 30.0f;
        if (g_gmwFrozen) dt = 0.0f;
        if (g_gmwState == GMW_WIPE) g_gmwT += dt;
        if (g_gmwTitleT >= 0.0f) g_gmwTitleT += dt;
    }

    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    cnc_screen_viewport(fbw, fbh);

    /* THE HIDDEN WARM-UP. First frame: this finished picture is kept and the other mode
       switched in, quietly. Second frame: that mode has just drawn everything it needs,
       under a snapshot that covers the whole screen, and the player's own mode comes
       straight back. Nothing is written to the preset on the way (g_gmwWarming). */
    if (g_gmwWarming) {
        const Uint64 a = SDL_GetPerformanceCounter();
        begin_overlay(fbw, fbh);
        glDisable(GL_BLEND);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_gmwSnap);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, 0.0f);
        glTexCoord2f(1.0f, 1.0f); glVertex2f((float)fbw, 0.0f);
        glTexCoord2f(1.0f, 0.0f); glVertex2f((float)fbw, (float)fbh);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, (float)fbh);
        glEnd();
        glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D);
        end_overlay();
        /* (and the harvester's crystal shards, cut from the Tiberium the frame just loaded,
           which Enhanced's first tick would otherwise cut) */
        if (g_gmwWarmMode == FX_MODE_ENHANCED && !g_tib3dClump.empty()) harvestfx_shards();
        gmw_switch_quiet(g_gmwWarmBack);
        g_gmwWarming = 0;
        fprintf(stderr, "GFXWIPE|%s drawn once, hidden, to warm it up (%.1f ms since the switch)\n",
                FX_MODE_NAME[g_gmwWarmMode],
                (double)(SDL_GetPerformanceCounter() - g_gmwSwitchAt) * 1000.0
                    / (double)SDL_GetPerformanceFrequency());
        g_gmwSwitchAt = 0;
        (void)a;
    } else if (g_gmwWarmDue && g_gmwState == GMW_IDLE) {
        g_gmwWarmDue = 0;
        g_gmwWarmBack = fx_mode_of(&g_fx);
        if (g_gmwWarmMode != g_gmwWarmBack) {
            gmw_capture(fbw, fbh);
            g_gmwWarming = 1;
            g_gmwWarmed |= 1u << g_gmwWarmMode;
            gmw_switch_quiet(g_gmwWarmMode);
            g_gmwSwitchAt = SDL_GetPerformanceCounter();
        }
    }

    if (g_gmwState == GMW_CAPTURE) {
        /* This frame is the old mode's last, already on the glass: keep it, switch, and
           the line sets off on the next one. */
        gmw_capture(fbw, fbh);
        if (gmw_rip_on()) gmw_rip_capture(fbw, fbh);
        {
            const Uint64 a = SDL_GetPerformanceCounter();
            gmw_switch(g_gmwTarget);
            g_gmwSwitchAt = SDL_GetPerformanceCounter();
            fprintf(stderr, "GFXWIPE|switch took %.1f ms\n",
                    (double)(g_gmwSwitchAt - a) * 1000.0 / (double)SDL_GetPerformanceFrequency());
        }
        g_gmwState = GMW_WIPE;
        g_gmwT = 0.0f;
        /* The mode's name is shown over the tile rip only; the swipe carries no title. */
        g_gmwTitleT = gmw_rip_on() ? 0.0f : -1.0f;
        if (gmw_rip_on()) {
            gmw_rumble_play();
            printf("GFXWIPE|rip|pieces=%d|shake=%.3f|shake_on=%d\n", (int)g_gmwTiles.size(),
                   GMW_RIP_SHAKE, g_fx.shake_on ? 1 : 0);
        } else {
            printf("GFXWIPE|swipe|seconds=%.2f|line=%s\n", GMW_SWIPE_S, g_raModule ? "red" : "green");
        }
        g_gmwTitleMode = g_gmwTarget;
        g_gmwSeed = g_gmwSeed * 1664525u + 1013904223u;
    } else if (g_gmwState == GMW_WIPE && g_gmwT >= gmw_wipe_total() && !g_gmwFrozen) {
        g_gmwState = GMW_IDLE;
        if (g_gmwQueued) { g_gmwQueued = 0; gmw_request(); }
    }

    /* THE FIRST FRAME OF THE NEW MODE, timed from the switch to here: the cost a player
       would feel as a hitch, and the reason the clock is capped. */
    if (g_gmwSwitchAt && g_gmwState == GMW_WIPE && g_gmwT > 0.0f) {
        fprintf(stderr, "GFXWIPE|first frame of %s took %.1f ms\n", FX_MODE_NAME[g_gmwTarget],
                (double)(SDL_GetPerformanceCounter() - g_gmwSwitchAt) * 1000.0
                    / (double)SDL_GetPerformanceFrequency());
        g_gmwSwitchAt = 0;
    }
    const bool wiping = (g_gmwState == GMW_WIPE);
    if (wiping && gmw_rip_on()) gmw_rumble_follow(g_gmwT / GMW_RIP_S);
    /* THE SHAKE: held at one strength for as long as the rip runs (a note of equal
       strength restarts the jolt every frame, so its decay never gets going), then it
       dies away by the game's own decay once the last piece is gone. Engine-tick driven
       like every other shake, so a scripted shot is the same picture every run. */
    if (wiping && gmw_rip_on()) shake_note(GMW_RIP_SHAKE);
    const bool title = g_gmwTitleT >= 0.0f && g_gmwTitleT < GMW_TITLE_HOLD + GMW_TITLE_FADE;
    if (!wiping && !title) {
        if (g_gmwTitleT >= GMW_TITLE_HOLD + GMW_TITLE_FADE) g_gmwTitleT = -1.0f;
        glViewport(vp[0], vp[1], vp[2], vp[3]);
        return;
    }

    begin_overlay(fbw, fbh);
    glDisable(GL_CULL_FACE);
    if (wiping) { if (gmw_rip_on()) gmw_draw_rip(fbw, fbh); else gmw_draw_swipe(fbw, fbh); }
    if (title && g_gmwFontTex) {
        const float tt = g_gmwTitleT;
        const float a = gmw_smooth(0.0f, GMW_TITLE_IN, tt)
                      * (1.0f - gmw_smooth(GMW_TITLE_HOLD, GMW_TITLE_HOLD + GMW_TITLE_FADE, tt));
        /* It settles into place: a touch large and a touch low as it arrives. */
        const float settle = 1.0f - gmw_ease(gmw_smooth(0.0f, 0.35f, tt));
        const float caps = (float)fbh * 0.036f * (1.0f + 0.06f * settle);
        const float top = (float)fbh * 0.085f + caps * 0.25f * settle;
        const float cx = (float)fbw * 0.5f;
        const unsigned char* green = g_dbPack->pal8 + DB_GREEN * 3;
        const float r = green[0] / 255.0f, g = green[1] / 255.0f, b = green[2] / 255.0f;
        gmw_text("GRAPHICS MODE", cx, top - caps * 0.70f, caps * 0.40f, 0.45f,
                 r, g, b, a * 0.75f);
        gmw_text(gmw_mode_title(g_gmwTitleMode), cx, top, caps, 0.12f, r, g, b, a);
        /* A rule under it that draws itself out from the centre. */
        {
            const float scale = fmaxf(1.0f, floorf(caps / g_gmwCapH + 0.5f)) / GMW_UP;
            const float full = gmw_text_w(gmw_mode_title(g_gmwTitleMode), scale, floorf(caps * 0.12f + 0.5f));
            const float half = 0.5f * full * gmw_ease(gmw_smooth(0.05f, 0.45f, tt)) + caps * 0.4f;
            const float ry = top + caps * 1.28f, th = (float)fbh / 400.0f + 0.5f;
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glBegin(GL_QUADS);
            glColor4f(r, g, b, 0.0f);    glVertex2f(cx - half, ry);      glVertex2f(cx - half, ry + th);
            glColor4f(r, g, b, 0.9f * a); glVertex2f(cx, ry + th);        glVertex2f(cx, ry);
            glColor4f(r, g, b, 0.9f * a); glVertex2f(cx, ry);             glVertex2f(cx, ry + th);
            glColor4f(r, g, b, 0.0f);    glVertex2f(cx + half, ry + th); glVertex2f(cx + half, ry);
            glEnd();
        }
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    end_overlay();
    glViewport(vp[0], vp[1], vp[2], vp[3]);
}

/* ---------- effects_lab.h ---------- */

int g_effectsLabOn=0,g_effectsLabStart=-1;

void effects_lab_read(const char* path) {
    g_effectsLabOn=0;g_effectsLabStart=-1;g_effectsLabCells.clear();
    bool privateInstall=false;
    const char* records[]={"opencnc3d-install.txt","../opencnc3d-install.txt",0};
    char line[512];
    for(int i=0;records[i];i++)if(FILE* f=fopen(records[i],"r")) {
        while(fgets(line,sizeof line,f))if(!strncmp(line,"private_developer 1",19))privateInstall=true;
        fclose(f);
    }
    FILE* f=fopen(path,"r");if(!f)return;bool section=false,enabled=false;
    while(fgets(line,sizeof line,f)) {
        if(line[0]=='[')section=!strncasecmp(line,"[EffectsLab]",12);
        else if(section && !strncasecmp(line,"Enabled=1",9))enabled=true;
    }
    fclose(f);if(!privateInstall||!enabled)return;
    bool used[66]={false};
    for(int type=0;type<EFX_ANIM2RECIPE_N;type++) {
        const int rec=efx_recipe_index(type);if(rec<0||rec>=66||used[rec])continue;
        const EfxRecipe& recipe=EFX_RECIPE[rec];
        if(!recipe.nslot && strcmp(recipe.name,"MUZZLE_FLASH") && strcmp(recipe.name,"ATOM_BLAST") && strcmp(recipe.name,"ION_CANNON"))continue;
        used[rec]=true;int n=(int)g_effectsLabCells.size();
        EffectsLabCell cell={type,recipe.name,11.0f+(n%7)*6.0f,11.0f+(n/7)*6.0f};
        g_effectsLabCells.push_back(cell);
    }
    g_effectsLabOn=1;
    printf("EFFECTSLAB|private=1|cells=%d|production-recipes|loop=180-ticks\n",(int)g_effectsLabCells.size());
}

void effects_lab_step(int frame) {
    if(!g_effectsLabOn)return;
    if(g_effectsLabStart<0||frame<g_effectsLabStart)g_effectsLabStart=frame;
    /* The dump refreshes the list, but repeated steps without a dump must be bounded. */
    for(size_t i=0;i<g_efxAnims.size();) {
        if(g_efxAnims[i].id<=-20000 && g_efxAnims[i].id>-21000)g_efxAnims.erase(g_efxAnims.begin()+i);else i++;
    }
    for(size_t i=0;i<g_effectsLabCells.size();i++) {
        const EffectsLabCell& c=g_effectsLabCells[i];
        const int age=(frame-g_effectsLabStart+(int)i*3)%180;
        if(age>=60)continue;
        EfxAnim a={};a.id=-20000-(int)i;a.type=a.etype=c.type;a.stage=age;a.stages=60;
        a.attref=a.attkind=a.owner=-1;a.chunkHouse=-1;a.ground=1;a.size=24;
        snprintf(a.name,sizeof a.name,"%s",c.name);a.wx=c.x;a.wz=c.z;
        g_efxAnims.push_back(a);
    }
}

void effects_lab_draw(int fbw,int fbh,int labelsOnly) {
    if(!g_effectsLabOn)return;
    /* Grid follows each station's ground; all effects render through the battle path. */
    if(!labelsOnly) {
    glDisable(GL_TEXTURE_2D);glDisable(GL_ALPHA_TEST);glColor3f(.36f,.48f,.39f);
    glBegin(GL_LINES);
    for(size_t i=0;i<g_effectsLabCells.size();i++) {
        const EffectsLabCell& c=g_effectsLabCells[i];
        for(int edge=0;edge<4;edge++) {
            static const float q[4][2]={{-2.8f,-2.8f},{2.8f,-2.8f},{2.8f,2.8f},{-2.8f,2.8f}};
            for(int end=0;end<2;end++) {int k=(edge+end)%4;float x=c.x+q[k][0],z=c.z+q[k][1];glVertex3f(x,terrain_y(x,z)+.025f,z);}
        }
    }
    glEnd();glColor3f(1,1,1);return;
    }
    fxp_font_init();
    struct Label {float x,y;const char* name;};std::vector<Label> labels;
    for(size_t i=0;i<g_effectsLabCells.size();i++) {
        const EffectsLabCell& c=g_effectsLabCells[i];Label l;
        world_to_screen(c.x,terrain_y(c.x,c.z)+.05f,c.z+2.5f,fbw,fbh,&l.x,&l.y);
        l.name=c.name;if(l.x>0&&l.x<fbw&&l.y>0&&l.y<fbh)labels.push_back(l);
    }
    begin_overlay(fbw,fbh);glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,g_fxpFont);
    for(size_t i=0;i<labels.size();i++) {
        const Label& l=labels[i];int x=(int)l.x-(int)strlen(l.name)*3;
        fxp_text(x+1,(int)l.y+1,l.name,1,0,0,0,1);fxp_text(x,(int)l.y,l.name,1,.9f,1,.9f,1);
    }
    glDisable(GL_TEXTURE_2D);end_overlay();
}

/* ---------- vehicle_mg_fx.h ---------- */

unsigned g_vehicleMgShots = 0;

void vehicle_mg_fx_draw_step()
{
    for (const EfxFire& f:g_vehicleMgPending) {
        const SimObject* by=NULL;
        for (const SimObject& o:g_objects)
            if(o.kind==K_UNIT && o.id==f.id && !strcmp(o.type,f.type) && !o.limbo && !o.dying) {by=&o;break;}
        if(!by || !visible(*by)) continue;
        const SimObject& o=*by;const int model=evhc_for(o);
        if(model<0 || !evhc_resident(g_evhc[model],false))continue;
        const EvhcModel& V=g_evhc[model];const EbldSet& S=V.m.set[EBS_INTACT];
        int gun=-1;float maxz=-1e9f,minz=1e9f;
        for(size_t p=0;p<V.part.size();++p) if(V.part[p].kind==EVP_TURRET) {
            float z=-1e9f;
            for(size_t k=0;k<S.piece.size();++k)if(V.partOf[k]==(int)p)
                for(int t=S.piece[k].tri0;t<S.piece[k].tri0+S.piece[k].ntri;++t)
                    for(const EbldVert& v:S.tri[t].v)z=std::max(z,v.z);
            if(z>maxz){maxz=z;gun=(int)p;}
        }
        if(gun<0)continue;
        float muzzle[3]={0,0,0};int count=0;
        for(size_t k=0;k<S.piece.size();++k)if(V.partOf[k]==gun)
            for(int t=S.piece[k].tri0;t<S.piece[k].tri0+S.piece[k].ntri;++t)
                for(const EbldVert& v:S.tri[t].v){minz=std::min(minz,v.z);if(v.z>=maxz-3){muzzle[0]+=v.x;muzzle[1]+=v.y;muzzle[2]+=v.z;++count;}}
        if(!count)continue;for(float& v:muzzle)v/=count;
        auto it=g_evhcUnit.find(smooth_key(o));const EvhcUnit* U=it!=g_evhcUnit.end()&&it->second.model==model?&it->second:NULL;
        EvhcPose P;evhc_pose_of(V,o,U,P);std::vector<float> mats;evhc_pose_all(V,P,U,mats);
        const float* transform=&mats[gun*12];float mw[3],we[3],right[3];
        evhc_lamp_world(o,transform,muzzle,true,mw);
        float port[3]={muzzle[0]+30,muzzle[1],(minz+maxz)*.5f};evhc_lamp_world(o,transform,port,true,we);
        const float axis[3]={1,0,0};evhc_lamp_world(o,transform,axis,false,right);ir_norm3(right);
        const unsigned seed=ir_hash((unsigned)o.id*31u+(unsigned)f.bullet,(unsigned)g_engineFrame);
        if(g_efxEnhOn && g_fx.einf_flash){efx_emit(EFX_ENH_EXTRA[0].src,mw[0],mw[1],mw[2],1,seed,g_engineFrame,0x72,0);++g_irFlashes;}
        if(g_fx.einf_casings){
            IrCasing c;memcpy(c.p,we,sizeof we);
            for(int k=0;k<3;++k){c.v[k]=right[k]*(.9f+.4f*ir_r01(seed));c.a[k]=ir_r01(seed>>(k*5+1))*6.28f;c.w[k]=(ir_r01(seed>>(k*3+16))-.5f)*40;}
            c.v[1]+=.65f;c.born=g_engineFrame;c.rest=0;
            if(g_irCasings.size()>=IR_CASING_MAX)g_irCasings.erase(g_irCasings.begin());g_irCasings.push_back(c);++g_irCasingsMade;
        }
        ++g_vehicleMgShots;printf("VEHMGFX|type=%s|id=%d|frame=%d|muzzle=%.5f,%.5f,%.5f|eject=%.5f,%.5f,%.5f|casings=%d|shots=%u\n",o.type,o.id,g_engineFrame,mw[0],mw[1],mw[2],we[0],we[1],we[2],g_irCasingsMade,g_vehicleMgShots);
    }
    g_vehicleMgPending.clear();
}

namespace ant3d {

/* ---------- ant3d_mod.h ---------- */

Leg legs[6];
int parents[32];
float rest[256];
int model=-1,fluid=-1,lastTick=-1;
float cycle=.2f,stance=.6f,lift=.055f,turnRate=1.9098593f;

/* Fit the exact source rig's two links to a world-space foot anchor. The hip,
   receiver, knee pole and lengths all come from the approved native mesh. */
void solve(float* pose,const SimObject& o,float a,const Foot* feet){
    Q body=quat(pose+8),rb=quat(rest+8),D=mul(body,inv(rb));V bp=pos(pose+8),rp=pos(rest+8);
    for(int j=0;j<6;j++){
        const Leg& l=legs[j];V h=bp+rot(D,point(l,0)-rp),b=bp+rot(D,point(l,1)-rp),pole=bp+rot(D,point(l,2)-rp);
        V toe=local(feet[j].anchor,o,a),ankle=toe+(point(l,3)-point(l,4));V diff=ankle-b;float dist=length(diff);
        V axis=norm(diff);float reach=std::max(.001f,std::min(dist,l.l1+l.l2-.001f));float along=(l.l1*l.l1-l.l2*l.l2+reach*reach)/(2*reach);
        V bend=norm(pole-b-axis*dot(pole-b,axis));V knee=b+axis*along+bend*sqrtf(std::max(0.f,l.l1*l.l1-along*along));
        V starts[4]={h,b,knee,ankle},ends[4]={b,knee,ankle,toe};
        for(int k=0;k<4;k++){
            unsigned bi=l.bone[k];V old=rot(D,point(l,k+1)-point(l,k));Q q=mul(between(old,ends[k]-starts[k]),mul(D,quat(rest+bi*8)));
            put(pose+bi*8,q,starts[k]);
        }
    }
}

void tick(int frame){
    if(frame==lastTick)return;
    if(frame<lastTick){live.clear();dead.clear();}lastTick=frame;
    if(!enabled()){live.clear();dead.clear();return;}
    /* Read native Ant body frames only. Fire/Tesla subobjects remain native. */
    std::map<int,int> firing;
    static std::vector<unsigned char> bytes(4*1024*1024);
    memset(&bytes[0],0,16);
    BrainGetState(GAME_STATE_LAYERS,0,&bytes[0],(unsigned)bytes.size());
    CNCObjectListStruct* list=(CNCObjectListStruct*)&bytes[0];
    if(list->Count>=0 && list->Count<50000)for(int i=0;i<list->Count;i++){const CNCObjectStruct& s=list->Objects[i];if(type(s.AssetName)&&!s.SubObject&&s.ShapeIndex>=72&&s.ShapeIndex<104)firing[s.ID]=1;}
    std::set<int> seen;
    for(size_t i=0;i<g_objects.size();i++){
        const SimObject& o=g_objects[i];if(o.kind!=K_UNIT||!type(o.type)||o.limbo||o.str<=0)continue;seen.insert(o.id);
        Actor& a=live[o.id];if(a.tick<0||strcmp(a.o.type,o.type)||hypotf(a.o.wx-o.wx,a.o.wz-o.wz)>2){init(a,o,frame);continue;}
        memcpy(a.previous,a.pose,sizeof a.pose);for(int j=0;j<6;j++)a.previousFeet[j]=a.feet[j];
        float ny=tickAngle(o),dx=o.wx-a.o.wx,dz=o.wz-a.o.wz,dist=hypotf(dx,dz),dy=delta(ny,a.yaw);float advance=dist/cycle+fabsf(dy)*turnRate;
        bool moving=dist>1e-6f||fabsf(dy)>1e-5f;
        bool unsettled=false;for(int j=0;j<6;j++){V target=ground(world(point(legs[j],4),o,ny));if(length(a.feet[j].anchor-target)>.005f)unsettled=true;}
        /* Finish planted-to-swing settling with the same approved tripod sequence. */
        if(!moving&&unsettled)advance=1.f/16.f;
        a.combat=firing.count(o.id)!=0;
        /* Subdivide an actual engine move/turn, never the gameplay tick. A native
           pivot can traverse an entire swing interval in one tick; testing only its
           endpoint skipped that step and left the old anchor beyond the leg's reach. */
        const int steps=std::max(1,(int)ceilf(advance/.04f));
        const float da=advance/steps;
        for(int step=1;step<=steps;step++){
            float u=step/(float)steps;SimObject at=o;at.wx=a.o.wx+dx*u;at.wz=a.o.wz+dz*u;float ay=a.yaw+dy*u;
            a.phase+=da;
            for(int j=0;j<6;j++){
                Foot& f=a.feet[j];float old=f.phase;f.phase=fmodf(a.phase+legs[j].offset,1.f);bool sw=f.phase>=stance;
                if(sw&&!f.swing){
                    f.from=f.anchor;float remain=(1-f.phase)/std::max(advance,1e-5f);remain=std::min(remain,10.f);
                    SimObject predicted=at;predicted.wx+=dx*remain;predicted.wz+=dz*remain;
                    V toe=point(legs[j],4);if(dist>1e-6f)toe.z+=.06f*1024;
                    f.target=ground(world(toe,predicted,ay+dy*remain));
                }
                if(sw){float t=(f.phase-stance)/(1-stance);float v=t*t*(3-2*t);f.anchor=f.from*(1-v)+f.target*v;f.anchor.y+=sinf(t*M_PI)*lift;}
                else if(f.swing||f.phase<old)f.anchor=f.target;
                f.swing=sw;
            }
        }
        sample(a,a.combat?"combat":moving?"walk":"idle",a.combat?(frame%16)*4.f:moving?a.phase*64.f:(frame%32)*4.f);
        a.o=o;a.yaw=ny;a.tick=frame;solve(a.pose,o,ny,a.feet);
    }
    std::set<int> anims;
    for(size_t i=0;i<g_efxAnims.size();i++){
        const EfxAnim& e=g_efxAnims[i];if(strncmp(e.name,"ANTDIE",6))continue;anims.insert(e.id);
        if(!dead.count(e.id)){
            std::map<int,Actor>::iterator best=live.end();float nearest=.36f;
            for(std::map<int,Actor>::iterator p=live.begin();p!=live.end();++p)if(!seen.count(p->first)){float d=hypotf(p->second.o.wx-e.wx,p->second.o.wz-e.wz);if(d<nearest){nearest=d;best=p;}}
            if(best!=live.end()){Dead d;d.actor=best->second;d.actor.o.blush=0;d.anim=e.id;d.stage=e.stage;d.stages=std::max(1,e.stages);d.stageTick=frame;d.delay=4;d.phase=0;dead[e.id]=d;live.erase(best);}
        }
        if(dead.count(e.id)){Dead& d=dead[e.id];if(d.stage!=e.stage){int step=std::max(1,e.stage-d.stage);d.delay=std::max(1,(frame-d.stageTick)/step);d.stage=e.stage;d.stageTick=frame;}d.phase=std::min(1.f,(e.stage+std::min(.999f,(frame-d.stageTick)/(float)d.delay))/std::max(1,e.stages));}
    }
    for(std::map<int,Actor>::iterator i=live.begin();i!=live.end();)if(!seen.count(i->first))live.erase(i++);else ++i;
    for(std::map<int,Dead>::iterator i=dead.begin();i!=dead.end();)if(!anims.count(i->first))dead.erase(i++);else ++i;
}

/* Parent-local interpolation preserves fitted receivers during a captured-pose death. */
void deathPose(const Dead& d,float* out){
    float target[256];m3_sample(g_m3[model],clip("death"),d.phase*128,target);float t=std::min(1.f,d.phase*8);t=t*t*(3-2*t);
    for(int b=0;b<32;b++){
        int p=parents[b];Q qa=quat(d.actor.pose+b*8),qb=quat(target+b*8);V va=pos(d.actor.pose+b*8),vb=pos(target+b*8);
        if(p>=0){Q ia=inv(quat(d.actor.pose+p*8)),ib=inv(quat(target+p*8));va=rot(ia,va-pos(d.actor.pose+p*8));vb=rot(ib,vb-pos(target+p*8));qa=mul(ia,qa);qb=mul(ib,qb);}
        Q q=blend(qa,qb,t);V v=va*(1-t)+vb*t;if(p>=0){v=pos(out+p*8)+rot(quat(out+p*8),v);q=mul(quat(out+p*8),q);}put(out+b*8,q,v);
    }
}

void draw(const Actor& a,const SimObject& o,const float* pose){
    M3Model& m=g_m3[model];if(!m3_skin_gpu(m,pose))m3_skin(m,pose);
    M3Draw d;memset(&d,0,sizeof d);d.cx=o.wx;d.cz=o.wz;d.ground=terrain_y(o.wx,o.wz);d.yaw=angle(o)*180/M_PI;d.vehicle=1;
    house_colour(o,&d.pr,&d.pg,&d.pb);
    if(o.remap>=0&&o.remap<LIVERY_COUNT){int c=o.remap==5?6:o.remap==6?5:o.remap;d.pr=LIVERY_BAND[c][2][0]/255.f;d.pg=LIVERY_BAND[c][2][1]/255.f;d.pb=LIVERY_BAND[c][2][2]/255.f;}
    // The original gold remap uses the approved sprite-derived Ant tint.
    d.cr=d.pr; d.cg=d.pg; d.cb=d.pb;
    if (o.remap == 0) {
        d.cr = 0.75037006f; d.cg = 0.61170012f; d.cb = 0.14931935f;
    }
    d.camt=1; d.normalizeCloth=1;
    d.tintR=g_meshTintR/255.f;d.tintG=g_meshTintG/255.f;d.tintB=g_meshTintB/255.f;d.alpha=g_meshAlphaScale/255.f;d.flash=g_flashOn&&o.blush;
    d.shroud=(g_objShroud&&!g_meshNoShroud)?shroud_env_at(o.wx,o.wz):0;m3_draw(model,d);
}

bool object(const SimObject& o,int pass){if(!enabled()||o.kind!=K_UNIT||!type(o.type))return false;if(pass!=MODE_OPAQUE||!g_vShowUnits)return true;
    std::map<int,Actor>::iterator it=live.find(o.id);if(it==live.end())return false;Actor& a=it->second;float pose[256];Foot feet[6];float t=g_smoothMove?g_tickAlpha:1.f;
    for(int b=0;b<32;b++)put(pose+b*8,blend(quat(a.previous+b*8),quat(a.pose+b*8),t),pos(a.previous+b*8)*(1-t)+pos(a.pose+b*8)*t);
    for(int j=0;j<6;j++){feet[j]=a.feet[j];feet[j].anchor=a.previousFeet[j].anchor*(1-t)+a.feet[j].anchor*t;}
    solve(pose,o,angle(o),feet);draw(a,o,pose);return true;}

void fluids(){if(!enabled()||dead.empty()||!g_vShowUnits)return;GLboolean blendOn=glIsEnabled(GL_BLEND),alphaOn=glIsEnabled(GL_ALPHA_TEST),depth;GLint src,dst;glGetBooleanv(GL_DEPTH_WRITEMASK,&depth);glGetIntegerv(GL_BLEND_SRC,&src);glGetIntegerv(GL_BLEND_DST,&dst);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glDisable(GL_ALPHA_TEST);glDepthMask(GL_FALSE);
    for(std::map<int,Dead>::const_iterator i=dead.begin();i!=dead.end();++i){const Dead& d=i->second;if(!visible(d.actor.o))continue;float p[32];M3Model& m=g_m3[fluid];m3_sample(m,0,0,p);
        SimObject o=d.actor.o;V off=yaw(V(.08f,0,-.08f),d.actor.yaw);o.wx+=off.x;o.wz+=off.z;
        for(int b=0;b<4;b++){V corner=pos(p+b*8);V w=world(corner,o,d.actor.yaw);corner.y+=(terrain_y(w.x,w.z)-terrain_y(o.wx,o.wz))*1024;put(p+b*8,quat(p+b*8),corner);}
        if(!m3_skin_gpu(m,p))m3_skin(m,p);M3Draw v;memset(&v,0,sizeof v);v.cx=o.wx;v.cz=o.wz;v.ground=terrain_y(o.wx,o.wz);v.yaw=d.actor.yaw*180/M_PI;v.tintR=v.tintG=v.tintB=v.alpha=1;v.fluidGrowth=std::min(1.f,.25f+d.phase*2);v.shroud=(g_objShroud&&!g_meshNoShroud)?shroud_env_at(o.wx,o.wz):0;m3_draw(fluid,v);
    }
    glDepthMask(depth);glBlendFunc(src,dst);if(!blendOn)glDisable(GL_BLEND);if(alphaOn)glEnable(GL_ALPHA_TEST);
}

}  /* namespace */

void ant3d_load(const char*){
    if(!g_raModule||ant3d::model>=0)return;
    // Module packages use a path accepted by existing launchers.
    const char* prefix = "ant";
    if (dir_exists("ra3d/3d/ant")) prefix = "ra3d/3d/ant";
    else if (dir_exists("3d/ant")) prefix = "3d/ant";
    else if (dir_exists("ra3d/ant")) prefix = "ra3d/ant";
    char path[256];snprintf(path,sizeof path,"%s/ANT.rig",prefix);
    FILE* f=fopen(path,"rb");if(!f)return;char magic[8];unsigned h[6];float cfg[4];bool ok=fread(magic,1,8,f)==8&&!memcmp(magic,"ANTRIG1\0",8)&&fread(h,4,6,f)==6&&h[0]==1&&h[1]==32&&h[2]==6&&fread(cfg,4,4,f)==4&&fread(ant3d::parents,4,32,f)==32&&fread(ant3d::rest,4,256,f)==256&&fread(ant3d::legs,sizeof(ant3d::Leg),6,f)==6;fclose(f);if(!ok)return;
    char bodyPath[256],fluidPath[256];snprintf(bodyPath,sizeof bodyPath,"%s/ANT.c3m",prefix);snprintf(fluidPath,sizeof fluidPath,"%s/ANTFX.c3m",prefix);
    M3Model a,b;if(!m3_read_one(bodyPath,a)||!m3_read_one(fluidPath,b)||a.bone.size()!=32||b.bone.size()!=4||a.idx.size()!=956*3||b.idx.size()!=6)return;
    if(a.clip.size()!=10 || b.clip.size()!=1 || cfg[0]<=0 || cfg[1]<=0 || cfg[1]>=1)return;
    for(int j=0;j<32;j++)if(ant3d::parents[j]>=j||ant3d::parents[j]<-1)return;
    for(int j=0;j<6;j++)for(int k=0;k<4;k++)if(ant3d::legs[j].bone[k]>=32)return;
    a.enh=b.enh=true;for(size_t i=0;i<a.mat.size();i++)if(a.mat[i].flags&M3_MAT_CLOTH)a.mat[i].clothRef=.4f;
    ant3d::cycle=cfg[0];ant3d::stance=cfg[1];ant3d::lift=cfg[2];ant3d::turnRate=cfg[3];ant3d::model=g_m3.size();g_m3.push_back(a);ant3d::fluid=g_m3.size();g_m3.push_back(b);
    printf("ANT3D|loaded|body=956|fluid=2|bones=32|variants=ANT1,ANT2,ANT3\n");
}

void ant3d_probe(){printf("ANT3D|probe|enabled=%d|model=%d|fluid=%d|live=%zu|dead=%zu|tris=958\n",ant3d::enabled(),ant3d::model,ant3d::fluid,ant3d::live.size(),ant3d::dead.size());for(std::map<int,ant3d::Actor>::const_iterator i=ant3d::live.begin();i!=ant3d::live.end();++i){const ant3d::Actor& a=i->second;float error=0,footError=0,linkError=0;
        for(int j=0;j<6;j++){
            const ant3d::Leg& l=ant3d::legs[j];unsigned b=l.bone[3];
            ant3d::V toe=ant3d::pos(a.pose+b*8)+ant3d::rot(ant3d::mul(ant3d::quat(a.pose+b*8),ant3d::inv(ant3d::quat(ant3d::rest+b*8))),ant3d::point(l,4)-ant3d::pos(ant3d::rest+b*8));
            toe=ant3d::world(toe,a.o,a.yaw);footError=std::max(footError,ant3d::length(toe-a.feet[j].anchor));
            if(!a.feet[j].swing)error=std::max(error,fabsf(toe.y-terrain_y(toe.x,toe.z)));
            for(int k=1;k<3;k++){float actual=ant3d::length(ant3d::pos(a.pose+l.bone[k+1]*8)-ant3d::pos(a.pose+l.bone[k]*8))/1024;float expected=(k==1?l.l1:l.l2)/1024;linkError=std::max(linkError,fabsf(actual-expected));}
        }
        printf("ANT3D|rigcheck|id=%d|foot_error=%.8f|link_error=%.8f\n",i->first,footError,linkError);
        printf("ANT3D|actor|id=%d|type=%s|phase=%.6f|combat=%d|contact_error=%.8f\n",i->first,a.o.type,a.phase,a.combat,error);}for(std::map<int,ant3d::Dead>::const_iterator i=ant3d::dead.begin();i!=ant3d::dead.end();++i)printf("ANT3D|corpse|anim=%d|stage=%d|stages=%d|phase=%.5f\n",i->first,i->second.stage,i->second.stages,i->second.phase);fflush(stdout);}

/* ---------- laser_mod.h ---------- */

bool g_laserOn = true;
long g_laserNoted = 0;
long g_laserDrawn = 0;
int  g_laserDrawnMode = -1;
int  g_laserClassicRGB[3][3] = { { -1, -1, -1 }, { -1, -1, -1 }, { -1, -1, -1 } };

/* Called from refresh_objects on every dump, with the frame the dump ended on. A beam is
   born on the first dump that carried it; a frame that runs backwards (a new mission, a
   load) clears the list, because a beam from another timeline must never show. */
void laser_stamp(int frameno)
{
    for (size_t i = g_lasers.size(); i-- > 0; ) {
        LaserBeam& b = g_lasers[i];
        if (b.born < 0) b.born = frameno;
        const int keep = b.l.frames > LASER_N64_FRAMES ? b.l.frames : LASER_N64_FRAMES;
        if (b.born > frameno || frameno - b.born >= keep)
            g_lasers.erase(g_lasers.begin() + (long)i);
    }
}

/* Is this beam on the picture now, and how far through its life (0 at the shot's first
   picture, up to 1 at the end). The integer age is the engine's; the fraction between two
   ticks is g_tickAlpha, which is 0 on every scripted shot. */
bool laser_live(const LaserBeam& b, float* life)
{
    const int frames = laser_frames(b);
    if (!g_laserOn || b.born < 0 || frames <= 0) return false;
    const int age = g_engineFrame - b.born;
    if (age < 0 || age >= frames) return false;
    if (life) {
        float t = ((float)age + g_tickAlpha) / (float)frames;
        *life = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    }
    return true;
}

ObjKind laser_kind_of_rtti(int rtti)
{
    switch (rtti) {
    case 1: return K_INFANTRY;     /* RTTI_INFANTRY */
    case 3: return K_UNIT;         /* RTTI_UNIT     */
    case 5: return K_AIRCRAFT;     /* RTTI_AIRCRAFT */
    case 7: return K_BUILDING;     /* RTTI_BUILDING */
    case 9: return K_TERRAIN;      /* RTTI_TERRAIN  */
    default: return K_OTHER;
    }
}

const SimObject* laser_object(int rtti, int id)
{
    if (id < 0) return NULL;
    const ObjKind k = laser_kind_of_rtti(rtti);
    if (k == K_OTHER) return NULL;
    for (size_t i = 0; i < g_objects.size(); i++)
        if (g_objects[i].kind == k && g_objects[i].id == id) return &g_objects[i];
    return NULL;
}

/* THE HIGHEST POINT OF A MESH, in its own units: the spire's tip on the Obelisk. Shadow and
   translucent faces are not the body. Read afresh for every beam drawn, a few hundred
   corners at most a frame, so a pack reloaded for the next mission can never answer with
   the last one's mesh. */
bool laser_mesh_tip(int mi, float out[3])
{
    if (mi < 0 || mi >= (int)g_pack.mesh.size()) return false;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    bool any = false;
    for (size_t i = 0; i < tris.size(); i++) {
        if (tris[i].mode == MODE_SHADOW || tris[i].mode == MODE_XLU) continue;
        for (int v = 0; v < 3; v++)
            if (!any || tris[i].v[v].y > out[1]) {
                out[0] = tris[i].v[v].x; out[1] = tris[i].v[v].y; out[2] = tris[i].v[v].z;
                any = true;
            }
    }
    return any;
}

/* WHERE THE BEAM LEAVES, in world cells (y up). The firer's drawn model's tip when the
   firer is on the list and has one; otherwise the engine's own Fire_Coord on the ground
   with a lift, so a beam whose firer has just died still has somewhere to start. Writes
   which rule answered into *how, for the dump. */
void laser_source(const LaserBeam& b, bool enhanced, float out[3], const char** how)
{
    const SimObject* o = laser_object(b.l.kind, b.l.id);
    if (o) {
        float tip[3];
        const int rmi = enhanced ? laser_ebld_mesh(*o) : -1;
        const bool remaster = rmi >= 0 && laser_mesh_tip(rmi, tip);
        if (remaster || laser_mesh_tip(mesh_for(*o), tip)) {
            out[0] = o->wx + tip[0] * MODEL_SCALE;
            out[1] = terrain_y(o->wx, o->wz) + alt_lift(*o) + tip[1] * MODEL_SCALE;
            out[2] = o->wz + tip[2] * MODEL_SCALE;
            if (how) *how = remaster ? "remaster-tip" : "mesh-tip";
            return;
        }
    }
    out[0] = b.l.sx;
    out[2] = b.l.sz;
    out[1] = terrain_y(b.l.sx, b.l.sz) + 0.5f;
    if (how) *how = "engine";
}

/* WHERE IT LANDS: the engine's As_Coord(target), which is the target's centre on the
   ground, raised to about the middle of what stands there. A cell target is the ground. */
void laser_target(const LaserBeam& b, float out[3])
{
    out[0] = b.l.tx;
    out[2] = b.l.tz;
    float lift = 0.0f;
    const SimObject* t = laser_object(b.l.tkind, b.l.tid);
    if (t) {
        switch (t->kind) {
        case K_INFANTRY: lift = 0.09f; break;
        case K_UNIT:     lift = 0.12f; break;
        case K_AIRCRAFT: lift = alt_lift(*t) + 0.08f; break;
        case K_BUILDING: lift = 0.20f; break;
        default:         lift = 0.05f; break;
        }
    }
    out[1] = terrain_y(b.l.tx, b.l.tz) + lift;
}

/* A quad along a->b that faces the camera, half-width h, written as four corners in the
   order a-left, b-left, b-right, a-right. The camera's axes are the billboard pair set for
   the effects pass this frame. */
void laser_ribbon(const float* a, const float* b, float h, float q[4][3])
{
    float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
    float f[3] = { g_bbRight[1] * g_bbUp[2] - g_bbRight[2] * g_bbUp[1],
                   g_bbRight[2] * g_bbUp[0] - g_bbRight[0] * g_bbUp[2],
                   g_bbRight[0] * g_bbUp[1] - g_bbRight[1] * g_bbUp[0] };
    float s[3] = { d[1] * f[2] - d[2] * f[1], d[2] * f[0] - d[0] * f[2], d[0] * f[1] - d[1] * f[0] };
    float sl = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    if (sl < 1e-6f) { s[0] = g_bbRight[0]; s[1] = g_bbRight[1]; s[2] = g_bbRight[2]; sl = 1.0f; }
    for (int k = 0; k < 3; k++) {
        s[k] *= h / sl;
        q[0][k] = a[k] - s[k]; q[1][k] = b[k] - s[k];
        q[2][k] = b[k] + s[k]; q[3][k] = a[k] + s[k];
    }
}

const char* LASER_VS =
    "#version 120\n"
    "varying vec2 vUV;\n"
    "void main() {\n"
    "    vUV = gl_MultiTexCoord0.xy;\n"
    "    gl_Position = ftransform();\n"
    "}\n";

/* uRadial 0: the beam, vUV.y across it in -1..1 and vUV.x along it in 0..1. uRadial 1: a
   flare, vUV a disc in -1..1. A narrow white-hot core inside a wide red glow, both scene
   referred so the core sits well over the bloom's threshold. uClass: when set, the pass
   writes only the class (the normal target's alpha) where the core is, nothing else. */
const char* LASER_FS =
    "#version 120\n"
    "varying vec2 vUV;\n"
    "uniform int   uRadial;\n"
    "uniform float uI;\n"
    "uniform vec3  uCore, uGlow;\n"
    "uniform float uClass;\n"
    FX_OBJECT_GRADE_GLSL
    "void main() {\n"
    "    float r = uRadial == 1 ? length(vUV) : abs(vUV.y);\n"
    "    float core = exp(-r * r * (uRadial == 1 ? 9.0 : 30.0));\n"
    "    float glow = exp(-r * r * (uRadial == 1 ? 2.5 : 4.0)) * (1.0 - min(r, 1.0));\n"
    "    if (uClass > 0.0) {\n"
    "        if (core < 0.25) discard;\n"
    "        gl_FragColor = vec4(0.5, 0.5, 1.0, uClass);\n"
    "        return;\n"
    "    }\n"
    "    vec3 c = uCore * core + uGlow * glow;\n"
    "    gl_FragColor = vec4(objectGrade(c * uI), 1.0);\n"
    "}\n";

GLuint g_laserProg = 0;
bool g_laserProgTried = false;

GLuint laser_prog(void)
{
    if (g_laserProg || g_laserProgTried) return g_laserProg;
    g_laserProgTried = true;
    if (!fx_gl_ready) return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, LASER_VS, "laser");
    if (!vs) return 0;
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, LASER_FS, "laser");
    if (!fs) { fx_glDeleteShader(vs); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs);
    fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint ok = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        fprintf(stderr, "laser: the beam's program FAILED TO LINK\n");
        fx_glDeleteProgram(p);
        p = 0;
    }
    fx_glDeleteShader(vs);
    fx_glDeleteShader(fs);
    g_laserProg = p;
    return p;
}

void laser_enh_quads(const LaserBeam& b, float I, bool classPass)
{
    float S[3], T[3], q[4][3];
    laser_source(b, true, S, NULL);
    laser_target(b, T);
    const GLuint prog = g_laserProg;
    fx_set1i(prog, "uRadial", 0);
    fx_set1f(prog, "uI", I);
    const bool tesla = laser_tesla(b);
    const int segments = tesla ? 7 : 1;
    float prev[3] = {S[0], S[1], S[2]};
    for (int segment = 1; segment <= segments; ++segment) {
        const float t = (float)segment / segments;
        const float jag = segment < segments ? ((segment & 1) ? 0.14f : -0.14f) : 0.0f;
        float next[3];
        for (int k = 0; k < 3; ++k) next[k] = S[k] + (T[k] - S[k]) * t + g_bbUp[k] * jag;
        laser_ribbon(prev, next, tesla ? 0.10f : LASER_ENH_HALF, q);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, -1.0f); glVertex3fv(q[0]);
        glTexCoord2f(1.0f, -1.0f); glVertex3fv(q[1]);
        glTexCoord2f(1.0f,  1.0f); glVertex3fv(q[2]);
        glTexCoord2f(0.0f,  1.0f); glVertex3fv(q[3]);
        glEnd();
        for (int k = 0; k < 3; ++k) prev[k] = next[k];
    }
    fx_set1i(prog, "uRadial", 1);
    for (int e = 0; e < 2; e++) {
        const float* c = e ? T : S;
        const float h = e ? LASER_ENH_FLARE_T : LASER_ENH_FLARE_S;
        if (classPass && e == 0) continue;     /* the lens is the building's own self-lit */
        glBegin(GL_QUADS);
        glTexCoord2f(-1.0f, -1.0f);
        glVertex3f(c[0] + (-g_bbRight[0] - g_bbUp[0]) * h, c[1] + (-g_bbRight[1] - g_bbUp[1]) * h,
                   c[2] + (-g_bbRight[2] - g_bbUp[2]) * h);
        glTexCoord2f(1.0f, -1.0f);
        glVertex3f(c[0] + (g_bbRight[0] - g_bbUp[0]) * h, c[1] + (g_bbRight[1] - g_bbUp[1]) * h,
                   c[2] + (g_bbRight[2] - g_bbUp[2]) * h);
        glTexCoord2f(1.0f, 1.0f);
        glVertex3f(c[0] + (g_bbRight[0] + g_bbUp[0]) * h, c[1] + (g_bbRight[1] + g_bbUp[1]) * h,
                   c[2] + (g_bbRight[2] + g_bbUp[2]) * h);
        glTexCoord2f(-1.0f, 1.0f);
        glVertex3f(c[0] + (-g_bbRight[0] + g_bbUp[0]) * h, c[1] + (-g_bbRight[1] + g_bbUp[1]) * h,
                   c[2] + (-g_bbRight[2] + g_bbUp[2]) * h);
        glEnd();
    }
}

void laser_draw_enhanced(void)
{
    if (!laser_prog()) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    fx_glUseProgram(g_laserProg);
    fx_set1f(g_laserProg, "uClass", 0.0f);
    efx_grade_uniforms(g_laserProg);
    for (size_t i = 0; i < g_lasers.size(); i++) {
        float life;
        if (!laser_live(g_lasers[i], &life)) continue;
        const bool tesla = laser_tesla(g_lasers[i]);
        fx_set3f(g_laserProg, "uCore", tesla ? 0.82f : 1.0f, 0.86f, tesla ? 1.0f : 0.80f);
        fx_set3f(g_laserProg, "uGlow", tesla ? 0.14f : 1.0f, tesla ? 0.45f : 0.10f, tesla ? 1.0f : 0.04f);
        laser_enh_quads(g_lasers[i], LASER_ENH_I * laser_enh_strength(life), false);
        g_laserDrawn++;
    }
    fx_glUseProgram((GLuint)was);
    glPopAttrib();
}

/* THE SELF-LIT CLASS under the beam's core, in the normal target's alpha, so the light pass
   leaves it without sun, shadow, cloud, relight or occlusion (the 0.15 band ebld_mod.h's
   lit lenses use). Only the core: the glow over the ground keeps the ground's class and is
   lit with it. Against the scene's depth, as everything in that pass is. */
void laser_draw_normals(void)
{
    if (!g_laserOn || g_lasers.empty() || fx_mode_of(&g_fx) != FX_MODE_ENHANCED) return;
    if (!laser_live_count() || !laser_prog()) return;
    GLint was = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &was);
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    fx_glUseProgram(g_laserProg);
    fx_set1f(g_laserProg, "uClass", EBLD_SELFLIT_CLASS);
    for (size_t i = 0; i < g_lasers.size(); i++) {
        float life;
        if (!laser_live(g_lasers[i], &life)) continue;
        laser_enh_quads(g_lasers[i], 1.0f, true);
    }
    fx_glUseProgram((GLuint)was);
    glPopAttrib();
}

/* The triangle's three corners in world cells, A, B, C as above. The centre is the firer's
   when it fired; a brain that does not export it falls back to the engine's Fire_Coord,
   which is the right place on the ground give or take the 1995 sprite lift. */
void laser_n64_tri(const LaserBeam& b, float A[3], float B[3], float C[3])
{
    float sx = b.l.sx, sz = b.l.sz;
    if (b.l.cx == b.l.cx && b.l.cz == b.l.cz) {
        sx = b.l.cx - LASER_N64_WEST / 256.0f;
        sz = b.l.cz + LASER_N64_SOUTH / 256.0f;
    }
    const float dx = (b.l.tx - sx) * 256.0f, dz = (b.l.tz - sz) * 256.0f;
    const float d2 = dx * dx + dz * dz;
    const float w = LASER_N64_WIDTH * (1.0f + LASER_N64_HEIGHT
                                      / sqrtf(d2 + LASER_N64_HEIGHT * LASER_N64_HEIGHT));
    A[0] = sx; A[2] = sz;
    A[1] = terrain_y(sx, sz) + LASER_N64_HEIGHT / 256.0f;
    C[0] = sx; C[2] = sz;
    C[1] = A[1] - w / 256.0f;
    B[0] = b.l.tx; B[2] = b.l.tz;
    B[1] = terrain_y(b.l.tx, b.l.tz);
}

void laser_draw_n64(void)
{
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glColor3ub(255, 10, 10);
    glBegin(GL_TRIANGLES);
    int n = 0;
    for (size_t i = 0; i < g_lasers.size() && n < LASER_N64_MAX; i++) {
        if (!laser_live(g_lasers[i], NULL)) continue;
        float A[3], B[3], C[3];
        laser_n64_tri(g_lasers[i], A, B, C);
        glVertex3fv(A); glVertex3fv(B); glVertex3fv(C);
        n++;
    }
    glEnd();
    glColor4f(1, 1, 1, 1);
    glPopAttrib();
    g_laserDrawn += n;
}

/* The 3D modes' entry, from the effects pass (6b in draw_frame). */
void laser_draw_3d(void)
{
    g_laserDrawn = 0;
    if (!g_laserOn || g_lasers.empty() || g_fx.dos_classic) return;
    if (fx_mode_of(&g_fx) == FX_MODE_ENHANCED && fx_gl_ready) {
        laser_draw_enhanced();
        g_laserDrawnMode = FX_MODE_ENHANCED;
    } else {
        laser_draw_n64();
        g_laserDrawnMode = FX_MODE_N64;
    }
}

bool laser_light(int n, float* x, float* y, float* z, float* power)
{
    int k = 0;
    for (size_t i = 0; i < g_lasers.size(); i++) {
        float life;
        if (!laser_live(g_lasers[i], &life)) continue;
        if (k++ != n) continue;
        float T[3];
        laser_target(g_lasers[i], T);
        *x = T[0]; *y = T[1] + 0.20f; *z = T[2];
        *power = laser_enh_strength(life);
        return true;
    }
    return false;
}

void laser_dump(void)
{
    printf("LASER|frame=%d|on=%d|noted=%ld|listed=%zu|live=%d|drawn=%ld|mode=%s"
           "|classicrgb=%d,%d,%d;%d,%d,%d;%d,%d,%d\n",
           g_engineFrame, g_laserOn ? 1 : 0, g_laserNoted, g_lasers.size(), laser_live_count(),
           g_laserDrawn, FX_MODE_NAME[fx_mode_of(&g_fx)],
           g_laserClassicRGB[0][0], g_laserClassicRGB[0][1], g_laserClassicRGB[0][2],
           g_laserClassicRGB[1][0], g_laserClassicRGB[1][1], g_laserClassicRGB[1][2],
           g_laserClassicRGB[2][0], g_laserClassicRGB[2][1], g_laserClassicRGB[2][2]);
    for (size_t i = 0; i < g_lasers.size(); i++) {
        const LaserBeam& b = g_lasers[i];
        float life = 0.0f, S[3], T[3], ssx = -1, ssy = -1, tsx = -1, tsy = -1;
        const char* how = "?";
        const bool live = laser_live(b, &life);
        laser_source(b, fx_mode_of(&g_fx) == FX_MODE_ENHANCED, S, &how);
        laser_target(b, T);
        if (!g_fx.dos_classic && fx_mode_of(&g_fx) == FX_MODE_N64) {
            float C[3];
            laser_n64_tri(b, S, T, C);
            how = "cartridge";
        }
        if (g_fx.dos_classic) {
            /* Classic draws the engine's own two coordinates, flat */
            S[0] = b.l.sx; S[1] = 0.0f; S[2] = b.l.sz;
            T[0] = b.l.tx; T[1] = 0.0f; T[2] = b.l.tz;
            how = "engine";
        }
        laser_project(S, &ssx, &ssy);
        laser_project(T, &tsx, &tsy);
        printf("LASER|beam|type=%s|id=%d|kind=%d|born=%d|age=%d|frames=%d|live=%d|life=%.3f"
               "|src=%.3f,%.3f|tgt=%.3f,%.3f|tkind=%d|tid=%d|colour=%d,%d,%d|off=%d,%d,%d"
               "|from=%s|S=%.3f,%.3f,%.3f|T=%.3f,%.3f,%.3f|Spx=%.1f,%.1f|Tpx=%.1f,%.1f\n",
               b.l.type, b.l.id, b.l.kind, b.born, b.born >= 0 ? g_engineFrame - b.born : -1,
               b.l.frames, live ? 1 : 0, life, b.l.sx, b.l.sz, b.l.tx, b.l.tz, b.l.tkind,
               b.l.tid, b.l.colour[0], b.l.colour[1], b.l.colour[2], b.l.off[0], b.l.off[1],
               b.l.off[2], how, S[0], S[1], S[2], T[0], T[1], T[2], ssx, ssy, tsx, tsy);
    }
    fflush(stdout);
}

/* ---------- harvester_fx_mod.h ---------- */

int g_hfxFrame = -1, g_hfxEmitters = 0;
unsigned g_hfxBirths[HFX_KINDS] = {0,0,0,0,0};
bool g_hfxOn = true;
unsigned g_hfxDrawMask = (1u<<HFX_KINDS)-1u;
GLuint g_hfxDustTex = 0, g_hfxSourceTex = 0;
const Tib3dClump* g_hfxSourceClumps = NULL;

void harvestfx_shards(void)
{
    const Tib3dClump* source=g_tib3dClump.empty()?NULL:&g_tib3dClump[0];
    if (!g_hfxShards.empty() && g_hfxSourceTex==g_tib3dTex && g_hfxSourceClumps==source) return;
    g_hfxShards.clear(); g_hfxParticles.clear();
    g_hfxSourceTex=g_tib3dTex; g_hfxSourceClumps=source;
    for (size_t ci=0;ci<g_tib3dClump.size();ci++) {
        const Tib3dClump& c=g_tib3dClump[ci];
        if (c.stage<=0 || c.vert.empty()) continue;  /* never throw the soil pod */
        std::vector<int> parent(c.vert.size());
        std::map<HarvestFxPoint,int> weld;
        for (size_t j=0;j<c.vert.size();j++) {
            parent[j]=(int)j;
            const Tib3dVert& v=c.vert[j];
            HarvestFxPoint k={(int)floorf(v.x*100000.0f+0.5f),
                              (int)floorf(v.y*100000.0f+0.5f),
                              (int)floorf(v.z*100000.0f+0.5f)};
            std::map<HarvestFxPoint,int>::iterator it=weld.find(k);
            if (it==weld.end()) weld[k]=(int)j;
            else parent[j]=hfx_root(parent,it->second);
        }
        for (size_t j=0;j+2<c.idx.size();j+=3) {
            int a=hfx_root(parent,(int)c.idx[j]);
            for (int q=1;q<3;q++) parent[hfx_root(parent,(int)c.idx[j+q])]=a;
        }
        std::map<int,std::vector<Tib3dVert> > pieces;
        for (size_t j=0;j<c.idx.size();j++)
            pieces[hfx_root(parent,(int)c.idx[j])].push_back(c.vert[c.idx[j]]);
        for (std::map<int,std::vector<Tib3dVert> >::iterator it=pieces.begin();it!=pieces.end();++it) {
            if (it->second.size()<12) continue;
            HarvestFxShard s; s.v.swap(it->second);
            float lo[3]={1e9f,1e9f,1e9f}, hi[3]={-1e9f,-1e9f,-1e9f};
            for (size_t j=0;j<s.v.size();j++) {
                const float p[3]={s.v[j].x,s.v[j].y,s.v[j].z};
                for (int q=0;q<3;q++) { if(p[q]<lo[q])lo[q]=p[q]; if(p[q]>hi[q])hi[q]=p[q]; }
            }
            s.extent=0;
            for (int q=0;q<3;q++) if(hi[q]-lo[q]>s.extent)s.extent=hi[q]-lo[q];
            if (s.extent<0.00001f) continue;
            for (size_t j=0;j<s.v.size();j++) {
                s.v[j].x-=(lo[0]+hi[0])*0.5f;
                s.v[j].y-=(lo[1]+hi[1])*0.5f;
                s.v[j].z-=(lo[2]+hi[2])*0.5f;
            }
            g_hfxShards.push_back(s);
        }
    }
    fprintf(stderr,"HARVESTFXART|shards=%zu|source=current-tib3d-pack|texture=current-tib3d-atlas\n",g_hfxShards.size());
}

void hfx_spawn(int kind,float x,float z,float dx,float dz,float side,unsigned seed)
{
    if (g_hfxParticles.size()>=HFX_LIMIT || (kind==HFX_CRYSTAL && g_hfxShards.empty())) return;
    const float a=hfx_random(efx_hash(seed,11u,37u,1u));
    const float b=hfx_random(efx_hash(seed,19u,53u,2u));
    const float c=hfx_random(efx_hash(seed,31u,71u,3u));
    HarvestFxParticle p={};
    p.kind=kind; p.seed=seed; p.x=x; p.z=z; p.y=terrain_y(x,z)+0.045f;
    p.vx=dz*side*(0.24f+0.28f*a)-dx*(0.22f+0.33f*b);
    p.vz=-dx*side*(0.24f+0.28f*a)-dz*(0.22f+0.33f*b);
    p.vy=0.55f+0.65f*c;
    p.angle=a*6.2831853f; p.spin=(b-0.5f)*18.0f;
    p.life=0.55f+0.30f*b; p.size=0.04875f+0.05625f*a;
    if (kind==HFX_CRYSTAL) p.shard=(int)(seed%g_hfxShards.size());
    if (kind==HFX_DUST || kind==HFX_SNOW) {
        p.size=(kind==HFX_DUST?0.085f:0.060f)+0.040f*a;
        p.y=terrain_y(x,z)+0.075f; p.vy=0.14f+0.16f*c;
        p.vx*=0.45f; p.vz*=0.45f; p.life=0.65f+0.35f*b;
    }
    if (kind==HFX_GRASS) { p.size=0.032f+0.028f*a; p.life=0.45f+0.35f*b; }
    if (kind==HFX_DIRT) {
        const bool dry=!strcmp(g_pack.theater,"DESERT") || !strcmp(g_pack.theater,"SAND");
        p.size=(dry?0.018f:0.026f)+(dry?0.018f:0.022f)*a;
        p.vy=0.35f+0.45f*c; p.life=0.45f+0.25f*b;
    }
    g_hfxParticles.push_back(p); g_hfxBirths[kind]++;
}

/* Once per ENGINE frame, never per rendered frame. Actual distance rather than
   Harvest mission/IsHarvesting: collecting while stationary must not kick wheels.
   Each wheel contact must be on TIB| engine truth, including along diagonal moves. */
void harvestfx_step(int frame)
{
    if (frame==g_hfxFrame) return;
    if (frame<g_hfxFrame || (g_hfxFrame>=0 && frame-g_hfxFrame>5)) harvestfx_reset();
    const float dt=(g_hfxFrame>=0 ? frame-g_hfxFrame : 1)*(1.0f/15.0f);
    g_hfxFrame=frame; g_hfxEmitters=0;
    const bool on=g_hfxOn && harvestfx_enhanced();
    if (!on) g_hfxParticles.clear();
    size_t w=0;
    for (size_t i=0;i<g_hfxParticles.size();i++) {
        HarvestFxParticle p=g_hfxParticles[i]; p.age+=dt;
        if (p.age>=p.life) continue;
        p.x+=p.vx*dt; p.y+=p.vy*dt; p.z+=p.vz*dt; p.angle+=p.spin*dt;
        if (p.kind==HFX_DUST || p.kind==HFX_SNOW) {
            p.vx*=0.94f; p.vz*=0.94f; p.vy*=0.97f;
        } else {
            p.vy-=3.8f*dt;
            const float ground=terrain_y(p.x,p.z)+0.015f;
            if (p.y<ground) {
                p.y=ground; p.vy=fabsf(p.vy)*0.26f;
                p.vx*=0.48f; p.vz*=0.48f; p.spin*=0.5f;
            }
        }
        g_hfxParticles[w++]=p;
    }
    g_hfxParticles.resize(w);
    std::map<int,HarvestFxTrack> now;
    std::vector<unsigned char> field;
    if (on) {
        harvestfx_shards();
        field.assign((size_t)g_gridW*g_gridH,0);
        for (size_t i=0;i<g_tib.size();i++) {
            const TibCell& t=g_tib[i];
            if(t.x>=0 && t.y>=0 && t.x<g_gridW && t.y<g_gridH) field[(size_t)t.y*g_gridW+t.x]=1;
        }
    }
    const bool snow=!strcmp(g_pack.theater,"SNOW");
    const bool desert=!strcmp(g_pack.theater,"DESERT") || !strcmp(g_pack.theater,"SAND");
    for (size_t i=0;i<g_objects.size();i++) {
        const SimObject& o=g_objects[i];
        if(o.kind!=K_UNIT || strcmp(o.type,"HARV") || o.id<0 || o.limbo) continue;
        HarvestFxTrack n={o.ex,o.ez,0,frame,0};
        std::map<int,HarvestFxTrack>::iterator it=g_hfxTracks.find(o.id);
        if(it!=g_hfxTracks.end() && frame-it->second.frame<=2) {
            const HarvestFxTrack& old=it->second;
            const float dx=o.ex-old.x, dz=o.ez-old.z, dist=sqrtf(dx*dx+dz*dz);
            n.axle=old.axle;
            if(on && dist>0.0005f && dist<0.5f && visible(o)) {
                const float fx=dx/dist,fz=dz/dist;
                n.travel=old.travel+dist;
                const size_t before=g_hfxParticles.size();
                int samples=0;
                while(n.travel>=HFX_TRAVEL_STEP && samples++<8) {
                    n.travel-=HFX_TRAVEL_STEP;
                    float back=n.travel; if(back>dist)back=dist;
                    /* Measured rear axle Z -.295: seat the spray .045 cells
                       behind it, at the outer belts. No front-wheel emitter. */
                    const float axle=HFX_REAR_CONTACT_Z;
                    n.axle++;
                    float sn,cs;facing_rot(evhc_face(o),&sn,&cs);
                    for(int s=-1;s<=1;s+=2) {
                        const float x=o.ex-fx*back+s*0.29f*cs+axle*sn;
                        const float z=o.ez-fz*back-s*0.29f*sn+axle*cs;
                        const int cx=(int)floorf(x),cy=(int)floorf(z);
                        if(cx<0 || cy<0 || cx>=g_gridW || cy>=g_gridH || !field[(size_t)cy*g_gridW+cx])continue;
                        const unsigned seed=efx_hash((unsigned)o.id,(unsigned)frame,(unsigned)n.axle,(unsigned)(s+2));
                        hfx_spawn(HFX_CRYSTAL,x,z,fx,fz,(float)s,seed);
                        hfx_spawn(snow?HFX_SNOW:HFX_DUST,x,z,fx,fz,(float)s,seed^0x5123u);
                        if(!desert && !snow) {
                            hfx_spawn(HFX_GRASS,x,z,fx,fz,(float)s,seed^0x8241u);
                        }
                        /* Swap the second grass speck for earthy clods. Dry
                           theaters add only an occasional loose sand grain. */
                        if(!snow && (!desert || (n.axle&1)))
                            hfx_spawn(HFX_DIRT,x,z,fx,fz,(float)s,seed^0x1937u);
                    }
                }
                if(g_hfxParticles.size()!=before) g_hfxEmitters++;
            }
        }
        now[o.id]=n;
    }
    g_hfxTracks.swap(now);
}

void hfx_dust_texture(void)
{
    if(g_hfxDustTex)return;
    unsigned char px[32*32*4];
    for(int y=0;y<32;y++)for(int x=0;x<32;x++) {
        const float dx=(x-15.5f)/15.5f,dy=(y-15.5f)/15.5f;
        float a=1.0f-dx*dx-dy*dy;if(a<0)a=0;
        const int j=(y*32+x)*4;px[j]=px[j+1]=px[j+2]=255;
        px[j+3]=(unsigned char)(a*a*210);
    }
    glGenTextures(1,&g_hfxDustTex);glBindTexture(GL_TEXTURE_2D,g_hfxDustTex);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,32,32,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}

void harvestfx_draw(const float* R,const float* U)
{
    if(!g_hfxOn || !harvestfx_enhanced() || g_hfxParticles.empty())return;
    if(g_hfxSourceTex!=g_tib3dTex) { g_hfxParticles.clear(); return; }
    /* World pass, before rain/shroud/post fog and before the HUD. Restore the
       caller's complete fixed-function state; use no private lighting shader. */
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT|GL_CURRENT_BIT);
    glEnable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_ALPHA_TEST);glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,g_tib3dTex);
    /* Atlas alpha is emissive, NOT coverage. Primary alpha carries the life fade. */
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV,GL_COMBINE_RGB,GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE0_RGB,GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE1_RGB,GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV,GL_OPERAND0_RGB,GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV,GL_OPERAND1_RGB,GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV,GL_COMBINE_ALPHA,GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV,GL_SOURCE0_ALPHA,GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV,GL_OPERAND0_ALPHA,GL_SRC_ALPHA);
    GLint gradeWas=0;
    if(fx_gl_ready)glGetIntegerv(GL_CURRENT_PROGRAM,&gradeWas);
    const bool graded=efx_grade_begin(true);
    /* This atlas stores emissive in alpha; life fade owns coverage for shards. */
    if(graded)efx_grade_alpha(false);
    fx_sun_dir();
    const float ahead=g_tickAlpha*(1.0f/15.0f);
    glBegin(GL_TRIANGLES);
    for(size_t i=0;i<g_hfxParticles.size();i++) {
        const HarvestFxParticle& p=g_hfxParticles[i];
        if(p.kind!=HFX_CRYSTAL || !(g_hfxDrawMask&(1u<<p.kind)))continue;
        const float x=p.x+p.vx*ahead,z=p.z+p.vz*ahead;
        const float vis=hfx_visibility(x,z);if(vis<=0)continue;
        const float fade=fminf(1.0f,(p.life-p.age-ahead)*6.0f);if(fade<=0)continue;
        const HarvestFxShard& s=g_hfxShards[p.shard];
        const float scale=p.size/s.extent;
        const float a=p.angle+p.spin*ahead,b=(p.seed&255)*0.0246f+a*0.63f;
        float m[9];hfx_rotation(a,b,m);
        for(size_t j=0;j<s.v.size();j++) {
            const Tib3dVert& v=s.v[j];float vx,vy,vz,nx,ny,nz;
            hfx_transform(v.x,v.y,v.z,m,vx,vy,vz);
            hfx_transform(v.nx,v.ny,v.nz,m,nx,ny,nz);
            const float nd=fmaxf(0.0f,-nx*g_fxSunDir[0]-ny*g_fxSunDir[1]-nz*g_fxSunDir[2]);
            const float light=(0.60f+0.40f*nd)*vis;
            glColor4f(light,light,light,fade);
            glTexCoord2f(v.u,v.v);
            glVertex3f(x+vx*scale,p.y+p.vy*ahead+vy*scale,z+vz*scale);
        }
    }
    glEnd();
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
    hfx_dust_texture();glBindTexture(GL_TEXTURE_2D,g_hfxDustTex);
    if(graded)efx_grade_alpha(true);
    glBegin(GL_QUADS);
    for(size_t i=0;i<g_hfxParticles.size();i++) {
        const HarvestFxParticle& p=g_hfxParticles[i];
        if((p.kind!=HFX_DUST && p.kind!=HFX_SNOW) || !(g_hfxDrawMask&(1u<<p.kind)))continue;
        const float x=p.x+p.vx*ahead,z=p.z+p.vz*ahead;
        const float vis=hfx_visibility(x,z);if(vis<=0)continue;
        const float u=fminf(1.0f,(p.age+ahead)/p.life);
        const bool dry=!strcmp(g_pack.theater,"DESERT") || !strcmp(g_pack.theater,"SAND");
        const float alpha=sinf(u*3.14159265f)*(p.kind==HFX_SNOW?0.22f:(dry?0.28f:0.24f))*vis;
        const float r=p.size*(1.0f+1.35f*u),y=p.y+p.vy*ahead;
        if(p.kind==HFX_SNOW)glColor4f(0.76f*vis,0.83f*vis,0.88f*vis,alpha);
        else {
            glColor4f((dry?0.68f:0.34f)*vis,(dry?0.53f:0.28f)*vis,(dry?0.34f:0.18f)*vis,alpha);
        }
        const float q[4][2]={{-1,-1},{1,-1},{1,1},{-1,1}};
        for(int j=0;j<4;j++) {
            glTexCoord2f((q[j][0]+1)*0.5f,(q[j][1]+1)*0.5f);
            glVertex3f(x+r*(R[0]*q[j][0]+U[0]*q[j][1]),y+r*(R[1]*q[j][0]+U[1]*q[j][1]),z+r*(R[2]*q[j][0]+U[2]*q[j][1]));
        }
    }
    glEnd();glDisable(GL_TEXTURE_2D);
    if(graded)efx_grade_textured(false);
    glBegin(GL_TRIANGLES);
    for(size_t i=0;i<g_hfxParticles.size();i++) {
        const HarvestFxParticle& p=g_hfxParticles[i];
        if((p.kind!=HFX_GRASS && p.kind!=HFX_DIRT) || !(g_hfxDrawMask&(1u<<p.kind)))continue;
        const float x=p.x+p.vx*ahead,z=p.z+p.vz*ahead,vis=hfx_visibility(x,z);if(vis<=0)continue;
        const float fade=fminf(1.0f,(p.life-p.age-ahead)*5.0f);if(fade<=0)continue;
        const bool winter=!strcmp(g_pack.theater,"WINTER");
        const bool dry=!strcmp(g_pack.theater,"DESERT") || !strcmp(g_pack.theater,"SAND");
        const float tone=0.75f+0.25f*hfx_random(p.seed);
        float m[9];hfx_rotation(p.angle+p.spin*ahead,p.angle*0.7f,m);
        if(p.kind==HFX_GRASS) {
            glColor4f((winter?0.34f:0.22f)*tone*vis,(winter?0.31f:0.34f)*tone*vis,0.10f*tone*vis,fade);
            const float q[3][2]={{-0.36f,-0.5f},{0.36f,-0.5f},{0,1.0f}};
            /* Crossed blades keep a small tuft legible as it tumbles edge-on. */
            for(int blade=0;blade<2;blade++)for(int j=0;j<3;j++) {
                const float side=q[j][0]*p.size;
                float vx,vy,vz;hfx_transform(blade?0:side,q[j][1]*p.size,blade?side:0,m,vx,vy,vz);
                glVertex3f(x+vx,p.y+p.vy*ahead+vy,z+vz);
            }
        } else {
            glColor4f((dry?0.55f:0.25f)*tone*vis,(dry?0.37f:0.17f)*tone*vis,(dry?0.16f:0.08f)*tone*vis,fade);
            const float q[4][2]={{-0.48f,-0.25f},{0.22f,-0.46f},{0.54f,0.18f},{-0.18f,0.48f}};
            const int idx[6]={0,1,2,0,2,3};
            for(int j=0;j<6;j++) {
                float vx,vy,vz;hfx_transform(q[idx[j]][0]*p.size,q[idx[j]][1]*p.size,0,m,vx,vy,vz);
                glVertex3f(x+vx,p.y+p.vy*ahead+vy,z+vz);
            }
        }
    }
    glEnd();
    if(graded)fx_glUseProgram((GLuint)gradeWas);
    glPopAttrib();
}

void harvestfx_dump(void)
{
    unsigned hash=2166136261u;
    unsigned live[HFX_KINDS]={0,0,0,0,0},births=0;
    for(int i=0;i<HFX_KINDS;i++)births+=g_hfxBirths[i];
    for(size_t i=0;i<g_hfxParticles.size();i++) {
        const HarvestFxParticle& p=g_hfxParticles[i];
        live[p.kind]++;
        const float v[5]={p.x,p.y,p.z,p.age,p.angle};
        for(int j=0;j<5;j++) { unsigned b=0;memcpy(&b,&v[j],4);hash=(hash^b)*16777619u; }
        hash=(hash^p.seed)*16777619u;
    }
    printf("HARVESTFX|enabled=%d|enhanced=%d|active=%zu|emitters=%d|births=%u|crystal=%u|dust=%u|grass=%u|snow=%u|dirt=%u|statehash=%08x|drawmask=%u|live_crystal=%u|live_dust=%u|live_grass=%u|live_snow=%u|live_dirt=%u\n",
        g_hfxOn?1:0,harvestfx_enhanced()?1:0,g_hfxParticles.size(),g_hfxEmitters,
        births,g_hfxBirths[0],g_hfxBirths[1],g_hfxBirths[2],g_hfxBirths[3],g_hfxBirths[4],hash,
        g_hfxDrawMask,live[0],live[1],live[2],live[3],live[4]);
}
