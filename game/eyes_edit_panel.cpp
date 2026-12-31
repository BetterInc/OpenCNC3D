/* eyes_edit_panel.cpp -- map editor: the tool panel.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"
#include "edit_emblem.h"

/* ---------- edit_font.h ---------- */

GLuint ef_tex_reg[EF_N_REG];
GLuint ef_tex_bold[EF_N_BOLD];

GLuint ef_upload(const EfSize* sz)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    /* GL_ALPHA: the texture carries coverage only and glColor supplies the ink, which
       is exactly what MODULATE does with an alpha-only format on fixed function. */
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, sz->aw, sz->ah, 0,
                 GL_ALPHA, GL_UNSIGNED_BYTE, sz->atlas);
    return t;
}

/* scale (old units) -> ladder index. Both weights share the mapping through their own
   ladders, so a bold title next to a body line sits on the same optical size. */
int ef_pick(const EfSize* const* ladder, int n, float scale)
{
    const float want = 10.5f * scale;
    int best = 0;
    float bd = 1e9f;
    for (int i = 0; i < n; i++) {
        const float d = fabsf((float)ladder[i]->px - want);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

float ef_measure(const EfSize* sz, const char* s)
{
    float w = 0.0f;
    for (const char* p = s; *p; p++) {
        const unsigned char c = (unsigned char)*p;
        if (c < 32 || c > 126) { w += sz->glyph[0].adv; continue; }
        w += sz->glyph[c - 32].adv;
    }
    return w;
}

float ef_draw(const EfSize* sz, GLuint tex, float x, float y, const char* s,
                     float scale, float r, float g, float b)
{
    /* Cap-centre lands where FONT.SHP's cap-centre sat. lineTop is where PIL's draw
       origin was, so a glyph's stored offsets apply directly. */
    const float capCentre = y + 5.2f * scale;
    const float lineTop = capCentre - ((float)sz->ascent - (float)sz->caph * 0.5f);
    const float ty = floorf(lineTop + 0.5f);
    float tx = floorf(x + 0.5f);

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(r, g, b, 1.0f);
    const float us = 1.0f / (float)sz->aw, vs = 1.0f / (float)sz->ah;
    glBegin(GL_QUADS);
    for (const char* p = s; *p; p++) {
        const unsigned char c = (unsigned char)*p;
        if (c < 32 || c > 126) { tx += sz->glyph[0].adv; continue; }
        const EfGlyph* gl = &sz->glyph[c - 32];
        if (gl->w && gl->h) {
            const float gx = floorf(tx + (float)gl->xo + 0.5f);
            const float gy = ty + (float)gl->yo;
            const float u0 = (float)gl->ax * us, v0 = (float)gl->ay * vs;
            const float u1 = ((float)gl->ax + gl->w) * us;
            const float v1 = ((float)gl->ay + gl->h) * vs;
            glTexCoord2f(u0, v0); glVertex2f(gx, gy);
            glTexCoord2f(u1, v0); glVertex2f(gx + gl->w, gy);
            glTexCoord2f(u1, v1); glVertex2f(gx + gl->w, gy + gl->h);
            glTexCoord2f(u0, v1); glVertex2f(gx, gy + gl->h);
        }
        tx += gl->adv;
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    return tx;
}

/* Truncate with an ellipsis rather than let a long name run under its neighbour. */
void ef_text_fit(float x, float y, const char* s, float scale, float maxw,
                        float r, float g, float b)
{
    if (ef_text_w(s, scale) <= maxw) { ef_text(x, y, s, scale, r, g, b); return; }
    char buf[256];
    snprintf(buf, sizeof buf, "%s", s);
    size_t n = strlen(buf);
    while (n > 1) {
        buf[--n] = 0;
        char probe[260];
        snprintf(probe, sizeof probe, "%s...", buf);
        if (ef_text_w(probe, scale) <= maxw) {
            ef_text(x, y, probe, scale, r, g, b);
            return;
        }
    }
    ef_text(x, y, "...", scale, r, g, b);
}

/* ---------- edit_mod.h ---------- */

void eui_layout(int fbw, int fbh, EuiLayout* L)
{
    /* THE SCALE HAS TO FIT THE FRAME, not just suit the display.
       The panel is built top-down to the grid and bottom-up from PLAY, and when the
       window is too short for the design at this scale the two halves MEET and the
       rectangles overlap -- at which point the hit test, which returns the first match,
       starts answering with whatever is highest in its own test order. --uitest caught
       exactly that: at backing 2.0 in a 1024x640 frame the action row answered TABC and
       the palette answered SAVE.
       So the fixed furniture is measured first, and the scale comes down until it fits.
       Below 1.0 if it has to: a cramped panel is usable, an overlapping one is not. */
    float S = eui_scale(fbw, fbh);
    {
        const float fixed = EUI_TOP_H + EUI_PAD          /* title bar               */
                          + EUI_SIDE_W * 0.42f + EUI_PAD /* radar (square)          */
                          + 46 + EUI_PAD                 /* mode tabs               */
                          + (float)eui_owner_rows() * 30 /* owner chips, every row  */
                          + (float)(eui_owner_rows() - 1) * EUI_OWNER_GAP
                          + EUI_PAD
                          + 32 + EUI_PAD                 /* category tabs           */
                          + 60 + EUI_PAD                 /* the grid's own minimum  */
                          + 96 + EUI_PAD                 /* the readout             */
                          + 26 + 5                       /* the action row          */
                          + 38 + EUI_PAD                 /* SAVE                    */
                          + 34 + EUI_PAD;                /* PLAY                    */
        const float fit = (float)fbh / fixed;
        if (S > fit) S = fit;
        if (S < 0.40f) S = 0.40f;
    }
    L->s = S;
    const float pad = EUI_PAD * S;
    L->railW  = EUI_RAIL_W * S;
    L->toolSz = EUI_TOOL_SZ * S;
    L->sideW = EUI_SIDE_W * S;
    /* Never more than a third of the frame: on a narrow window the map matters more
       than the palette, and a sidebar that leaves no map is not a map editor. */
    if (L->sideW > (float)fbw * 0.34f) L->sideW = (float)fbw * 0.34f;
    L->sideX = (float)fbw - L->sideW;
    L->topH  = EUI_TOP_H * S;
    L->barH   = 44 * S;
    L->barY   = (float)fbh - L->barH;
    L->toolY0 = L->topH + 8 * S;
    L->camY   = L->barY - 8 * S - L->toolSz;

    float y = L->topH + pad;

    L->radarX = L->sideX + pad;   L->radarY = y;
    L->radarW = L->sideW * 0.42f; L->radarH = L->radarW;   /* square */
    y += L->radarH + pad;

    L->modeW = (L->sideW - pad * 2 - pad * 4) / 5.0f;
    L->modeY = y; L->modeH = 46 * S;  y += L->modeH + pad;

    /* n columns have n-1 gaps and the last one ends at the panel's right margin --
       the same arithmetic the category strip uses. With four columns this is the number
       it always was, to the bit, which is why a mission map's panel does not move. */
    L->ownerRows = eui_owner_rows();
    L->ownerGap  = EUI_OWNER_GAP * S;
    L->ownerW = (L->sideW - pad * 2 - (float)(EUI_OWNER_COLS - 1) * L->ownerGap)
              / (float)EUI_OWNER_COLS;
    L->ownerY = y; L->ownerH = 30 * S;
    /* THE WHOLE STRIP, not one row. The fixed-height budget above counts the same rows;
       if these two ever disagree the chips run into the category tabs, which is what the
       layout harness measures rather than assumes. */
    y += (float)L->ownerRows * L->ownerH
       + (float)(L->ownerRows - 1) * L->ownerGap + pad;

    /* SEVEN TABS IN EITHER MODE NOW, and the WIDTH has to follow the count: n tabs have
       n-1 gaps of 3*S between them, and the last one has to end at the panel's right
       margin. Hard-coding five while the draw emitted seven is why the terrain strip ran
       off the window -- measured at 1280x720 backing 1.0, ROCK was a 3.2 px sliver at the
       frame edge and BRIDGE started 49 px past it, so bridges could not be authored at
       all. OBJECTS was five until the SMUDGE group landed and is seven now, which is the
       count this arithmetic was fixed for, so both strips ask the same question. The
       count is still read rather than assumed: a group added later moves it again. */
    {
        int nc = eui_cat_count();
        if (nc < 1) nc = 1;
        L->catW = (L->sideW - pad * 2 - (float)(nc - 1) * 3 * S) / (float)nc;
    }
    L->catY = y; L->catH = 32 * S;     y += L->catH + pad;

    /* Everything below is pinned to the bottom and the grid takes what is left: the
       save button must never be the thing that falls off a short window. */
    L->playH = 34 * S; L->saveH = 38 * S; L->actH = 26 * S; L->lintH = 96 * S;
    L->playY = (float)fbh - pad - L->playH;
    L->saveY = L->playY - pad - L->saveH;
    L->actY  = L->saveY - 5 * S - L->actH;
    L->lintY = L->actY  - pad - L->lintH;

    L->gridX = L->sideX + pad;  L->gridY = y;
    L->gridW = L->sideW - pad * 2;
    L->gridH = L->lintY - pad - y;
    if (L->gridH < 60 * S) L->gridH = 60 * S;

    L->cols  = 4;
    L->gap   = 5 * S;
    L->tileW = (L->gridW - (L->cols - 1) * L->gap) / (float)L->cols;
    L->tileH = L->tileW * 0.86f + 12 * S;   /* cameo is 32x24, plus a name strip */
}

/* WHERE ONE OWNER CHIP SITS. The draw, the hit test and the layout harness all call this
   and none of them may work it out again. That is the whole defect this replaces: the
   strip carried three separate copies of the arithmetic and every one of them counted to
   four, so widening the roster in the data left the multiplayer houses drawn nowhere,
   clickable nowhere, and unreachable from the keyboard cycle that already offered them. */
void eui_owner_chip_rect(const EuiLayout* L, int i,
                                float* x, float* y, float* w, float* h)
{
    const float pad = EUI_PAD * L->s;
    const int col = i % EUI_OWNER_COLS, row = i / EUI_OWNER_COLS;
    *w = L->ownerW;
    *h = L->ownerH;
    *x = L->sideX + pad + (float)col * (L->ownerW + L->ownerGap);
    *y = L->ownerY + (float)row * (L->ownerH + L->ownerGap);
}

bool edit_over_chrome(float mx, float my, int fbw, int fbh)
{
    if (!g_editOn) return false;
    if (mx < 0.0f) return true;              /* pointer is off the window entirely */
    /* AND A DIALOG COUNTS AS CHROME, over the whole window rather than over its own
       rectangle. Both callers want exactly that: the hover test stops resolving a cell,
       so no cell outline and no brush footprint are painted on ground behind the dialog,
       and the engine's cursor picker stops running a ray into the world, so the pointer
       becomes the flat sprite it already is over the panels instead of the console's 3D
       cursor standing somewhere the click cannot reach. */
    if (edit_modal_up()) return true;
    EuiLayout L; eui_layout(fbw, fbh, &L);
    return (my < L.topH) || (mx < L.railW) || (mx >= L.sideX) || (my >= L.barY);
}

void eui_line(float x0, float y0, float x1, float y1, float w, unsigned c, float a)
{
    const float dx = x1 - x0, dy = y1 - y0;
    const float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.001f) return;
    const float nx = -dy / len * w * 0.5f, ny = dx / len * w * 0.5f;
    glColor4f(EUI_RGB(c), a);
    glBegin(GL_TRIANGLES);
    glVertex2f(x0 + nx, y0 + ny); glVertex2f(x1 + nx, y1 + ny); glVertex2f(x1 - nx, y1 - ny);
    glVertex2f(x0 + nx, y0 + ny); glVertex2f(x1 - nx, y1 - ny); glVertex2f(x0 - nx, y0 - ny);
    glEnd();
}

/* Each icon draws inside a box of side `d` centred on (cx,cy). */
void eui_icon(int tool, float cx, float cy, float d, unsigned col)
{
    const float r = d * 0.5f, w = d * 0.13f;
    switch (tool) {
        case TOOL_PLACE:      /* a pointer arrow */
            eui_tri(cx - r * 0.55f, cy - r * 0.85f,
                    cx + r * 0.28f, cy + r * 0.40f,
                    cx - r * 0.18f, cy + r * 0.52f, col, 1.0f);
            eui_tri(cx - r * 0.55f, cy - r * 0.85f,
                    cx - r * 0.18f, cy + r * 0.52f,
                    cx - r * 0.60f, cy + r * 0.90f, col, 1.0f);
            break;
        case TOOL_MOVE: {     /* four arrows from a centre */
            eui_line(cx - r * 0.7f, cy, cx + r * 0.7f, cy, w, col, 1.0f);
            eui_line(cx, cy - r * 0.7f, cx, cy + r * 0.7f, w, col, 1.0f);
            const float h = r * 0.26f;
            eui_tri(cx + r,  cy, cx + r * 0.62f, cy - h, cx + r * 0.62f, cy + h, col, 1.0f);
            eui_tri(cx - r,  cy, cx - r * 0.62f, cy - h, cx - r * 0.62f, cy + h, col, 1.0f);
            eui_tri(cx, cy - r, cx - h, cy - r * 0.62f, cx + h, cy - r * 0.62f, col, 1.0f);
            eui_tri(cx, cy + r, cx - h, cy + r * 0.62f, cx + h, cy + r * 0.62f, col, 1.0f);
            break;
        }
        case TOOL_PICK:       /* an eyedropper */
            eui_line(cx - r * 0.62f, cy + r * 0.62f, cx + r * 0.30f, cy - r * 0.30f,
                     w * 1.5f, col, 1.0f);
            eui_tri(cx + r * 0.22f, cy - r * 0.52f,
                    cx + r * 0.80f, cy - r * 0.86f,
                    cx + r * 0.62f, cy - r * 0.16f, col, 1.0f);
            eui_tri(cx - r * 0.66f, cy + r * 0.86f,
                    cx - r * 0.86f, cy + r * 0.86f,
                    cx - r * 0.74f, cy + r * 0.52f, col, 1.0f);
            break;
        case TOOL_ERASE:      /* an eraser block, leaning */
            eui_tri(cx - r * 0.75f, cy + r * 0.45f, cx + r * 0.10f, cy - r * 0.72f,
                    cx + r * 0.78f, cy - r * 0.10f, col, 1.0f);
            eui_tri(cx - r * 0.75f, cy + r * 0.45f, cx + r * 0.78f, cy - r * 0.10f,
                    cx - r * 0.05f, cy + r * 0.80f, col, 1.0f);
            eui_line(cx - r * 0.85f, cy + r * 0.86f, cx + r * 0.85f, cy + r * 0.86f,
                     w, col, 0.55f);
            break;
        default: {            /* the camera action: a frame with a target inside */
            eui_line(cx - r * 0.8f, cy - r * 0.8f, cx - r * 0.8f, cy - r * 0.25f, w, col, 1.0f);
            eui_line(cx - r * 0.8f, cy - r * 0.8f, cx - r * 0.25f, cy - r * 0.8f, w, col, 1.0f);
            eui_line(cx + r * 0.8f, cy - r * 0.8f, cx + r * 0.8f, cy - r * 0.25f, w, col, 1.0f);
            eui_line(cx + r * 0.8f, cy - r * 0.8f, cx + r * 0.25f, cy - r * 0.8f, w, col, 1.0f);
            eui_line(cx - r * 0.8f, cy + r * 0.8f, cx - r * 0.8f, cy + r * 0.25f, w, col, 1.0f);
            eui_line(cx - r * 0.8f, cy + r * 0.8f, cx - r * 0.25f, cy + r * 0.8f, w, col, 1.0f);
            eui_line(cx + r * 0.8f, cy + r * 0.8f, cx + r * 0.8f, cy + r * 0.25f, w, col, 1.0f);
            eui_line(cx + r * 0.8f, cy + r * 0.8f, cx + r * 0.25f, cy + r * 0.8f, w, col, 1.0f);
            eui_rect(cx - r * 0.22f, cy - r * 0.22f, r * 0.44f, r * 0.44f, col, 1.0f);
            break;
        }
    }
}

/* The rail itself. Four tools from the top, the camera action pinned to the bottom --
   the browser separates them with a flex spacer for the same reason: one is a mode you
   are in, the other is a thing that happens once. */
void eui_draw_rail(const EuiLayout* L, int fbh, float t1)
{
    const float S = L->s;
    eui_rect(0, L->topH, L->railW, (float)fbh - L->topH, 0x121822, 1.0f);
    eui_rect(L->railW - S, L->topH, S, (float)fbh - L->topH, 0x05080c, 1.0f);

    for (int i = 0; i <= TOOL_COUNT; i++) {
        const bool isCam = (i == TOOL_COUNT);
        const float y = isCam ? L->camY : L->toolY0 + i * (L->toolSz + 2 * S);
        const float x = (L->railW - L->toolSz) * 0.5f;
        const bool on  = !isCam && (i == g_editTool);
        const bool hot = (g_euiHotKind == EUI_TOOL && g_euiHotArg == i);

        if (on)       eui_rect(x, y, L->toolSz, L->toolSz, EUI_PANEL3, 1.0f);
        else if (hot) eui_rect(x, y, L->toolSz, L->toolSz, EUI_PANEL2, 1.0f);
        if (on || hot)
            eui_frame(x, y, L->toolSz, L->toolSz, on ? EUI_GOLD : EUI_LINE, 1.0f);
        /* The browser marks the active tool with a tab off the left edge. */
        if (on) eui_rect(0, y + 9 * S, 3 * S, L->toolSz - 18 * S, EUI_GOLD, 1.0f);

        eui_icon(isCam ? TOOL_COUNT : i, x + L->toolSz * 0.5f, y + L->toolSz * 0.44f,
                 L->toolSz * 0.46f, on ? EUI_GOLD : hot ? EUI_INK : EUI_DIM);

        const char* k = isCam ? "0" : TOOL_KEY[i];
        const float kw = ef_text_w(k, EUI_TS(t1));
        ef_text(x + L->toolSz - kw - 3 * S, y + L->toolSz - 10 * S, k, EUI_TS(t1),
                EUI_RGB(on ? EUI_GOLD : EUI_FAINT));
    }
}

GLuint g_euiEmblemTex = 0;

void eui_coin(float cx, float cy, float r, unsigned long frame)
{
    if (!g_euiEmblemTex) {
        glGenTextures(1, &g_euiEmblemTex);
        glBindTexture(GL_TEXTURE_2D, g_euiEmblemTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, EDIT_EMBLEM_N, EDIT_EMBLEM_N, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, EDIT_EMBLEM);
    }
    /* Degrees per sixtieth of a second of the editor's clock (g_editFrame): five seconds
       a revolution on any display. */
    const float t = (float)(frame % 300) * (1.2f * 0.0174532925f);
    const float c = cosf(t);
    const float w = r * (c < 0 ? -c : c);
    /* Edge-on: draw the rim rather than nothing, so the coin never blinks out. */
    if (w < 1.0f) {
        eui_rect(cx - 1.0f, cy - r, 2.0f, r * 2.0f, EUI_GOLD, 0.65f);
        return;
    }
    const float shade = 0.55f + 0.45f * (c < 0 ? -c : c);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_euiEmblemTex);
    glColor4f(shade, shade, shade, 1.0f);
    /* c < 0 is the back of the coin, so the texture reads mirrored -- which is what the
       back of a coin does. */
    const float u0 = (c < 0) ? 1.0f : 0.0f, u1 = (c < 0) ? 0.0f : 1.0f;
    glBegin(GL_TRIANGLES);
    glTexCoord2f(u0, 0); glVertex2f(cx - w, cy - r);
    glTexCoord2f(u1, 0); glVertex2f(cx + w, cy - r);
    glTexCoord2f(u1, 1); glVertex2f(cx + w, cy + r);
    glTexCoord2f(u0, 0); glVertex2f(cx - w, cy - r);
    glTexCoord2f(u1, 1); glVertex2f(cx + w, cy + r);
    glTexCoord2f(u0, 1); glVertex2f(cx - w, cy + r);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

/* THE SEA BEHIND A HOLE TILE.
   A water tile in the TEMPERAT and DESERT banks carries no water. The cartridge punches
   an ALPHA HOLE in the tile art and draws the sea itself underneath, in two passes
   (draw_seabed, then draw_water). The map looks right because those passes are there.
   A thumbnail has no sea under it, so its hole texels composited straight onto the panel
   fill and the WATER drawer read as empty boxes with names beneath them: DESERT's single
   water tile is alpha 0 in all 576 of its texels, and so are all five of TEMPERAT's.
   Two shore pieces went the same way, and forty more drew land with a bite out of it.

   So the thumbnail paints its own sea first, out of the pack's own textures, with the
   console's own arithmetic: the sea floor opaque, then the two water sheets multiplied
   together at alpha 170/255 over it. Same source as the map, so a swatch and the cell it
   stamps cannot show different water.

   Two things are deliberately NOT copied from the world's water. The scroll phase and
   the corner warp, which exist to animate a large moving surface and say nothing in a
   cell twenty-odd pixels across; a drawer entry is a diagram of a tile, not a view of
   the sea. And the console's 1.92 texture repeats per cell: ONE repeat per cell keeps
   every UV inside 0..1, so whatever wrap mode the last world pass left on these shared
   texture objects cannot reach the panel. */
void eui_sea_vert(float u, float v, float px, float py)
{
    /* Both units get the SAME coordinate: the two water sheets are the same size and
       the console multiplies them texel for texel. Unit 1 is fed even on the floor
       pass, where it is ignored, so the two passes emit identical geometry. */
    glMultiTexCoord2f(GL_TEXTURE0, u, v);
    glMultiTexCoord2f(GL_TEXTURE1, u, v);
    glVertex2f(px, py);
}

void eui_thumb_sea_quads(float ox, float oy, float c, int tw, int th,
                                const unsigned char* sea, float us, float vs)
{
    glBegin(GL_TRIANGLES);
    for (int dy = 0; dy < th; dy++)
        for (int dx = 0; dx < tw; dx++) {
            if (!sea[dy * tw + dx]) continue;
            const float px = ox + dx * c, py = oy + dy * c;
            eui_sea_vert(0,  0,  px,     py);
            eui_sea_vert(us, 0,  px + c, py);
            eui_sea_vert(us, vs, px + c, py + c);
            eui_sea_vert(0,  0,  px,     py);
            eui_sea_vert(us, vs, px + c, py + c);
            eui_sea_vert(0,  vs, px,     py + c);
        }
    glEnd();
}

void eui_thumb_sea(float ox, float oy, float c, int tw, int th,
                          const unsigned char* sea)
{
    const int nt = (int)g_pack.tex.size();
    const bool inRange = g_pack.seabedTex >= 0 && g_pack.seabedTex < nt &&
                         g_pack.waterTex1 >= 0 && g_pack.waterTex1 < nt &&
                         g_pack.waterTex2 >= 0 && g_pack.waterTex2 < nt;
    const bool have = inRange && g_pack.tex[g_pack.seabedTex].gl &&
                      g_pack.tex[g_pack.waterTex1].gl && g_pack.tex[g_pack.waterTex2].gl;
    if (!have) {
        /* A pack baked before the water and seabed indices existed carries no sea art
           at all, and the world's water pass falls back to a flat ripple on this same
           base colour. The drawer degrades to what the map would show rather than to a
           colour invented here, so an old pack stays self-consistent. */
        glDisable(GL_TEXTURE_2D);
        glColor4f(0.11f, 0.20f, 0.29f, 1.0f);
        eui_thumb_sea_quads(ox, oy, c, tw, th, sea, 1.0f, 1.0f);
        glColor4f(1, 1, 1, 1);
        return;
    }

    /* Pass 1: the sea floor, opaque, one tile per cell -- the console's own rate, whose
       ground ST works out to exactly 1.0 repeat. */
    const PackTex& fl = g_pack.tex[g_pack.seabedTex];
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, fl.gl);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1, 1, 1, 1);
    eui_thumb_sea_quads(ox, oy, c, tw, th, sea,
                        (float)fl.uw / (float)fl.w, (float)fl.uh / (float)fl.h);

    /* Pass 2: the surface. RGB is the two water sheets multiplied across two texture
       units, ALPHA is the console's 170/255 primary, and one ordinary src-alpha blend
       lays it over the floor. Two texture units is exactly what a Voodoo 2 has, which
       is why the world's sea is built this way too, so this adds no Tier 1 debt. */
    const PackTex& s0 = g_pack.tex[g_pack.waterTex1];
    const PackTex& s1 = g_pack.tex[g_pack.waterTex2];
    glBindTexture(GL_TEXTURE_2D, s0.gl);
    glActiveTexture(GL_TEXTURE1);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, s1.gl);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 170.0f / 255.0f);
    eui_thumb_sea_quads(ox, oy, c, tw, th, sea,
                        (float)s0.uw / (float)s0.w, (float)s0.uh / (float)s0.h);

    /* Put the fixed pipe back the way the world's tinted terrain block does: unit 1 off
       and left on MODULATE, unit 0 current and selected. A live second unit silently
       recolours the next textured quad drawn, which here would be the tile art itself,
       two calls later. */
    glActiveTexture(GL_TEXTURE1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1, 1, 1, 1);
}

/* One template's art, composed at its true w x h, straight out of the terrain atlas.
   The same sheet the world is drawn from, so the palette cannot show a different tile
   to the one that lands -- and, where the art is punched through, over the same sea. */
void eui_template_thumb(float x, float y, float w, float h, int tid)
{
    if (tid < 0 || tid >= EDIT_TEMPLATE_COUNT) return;
    const EditTemplate* e = &EDIT_TEMPLATES[tid];
    const PackTex& at = g_pack.tex[g_pack.terrainTex];
    if (!at.gl || at.uw <= 0 || at.uh <= 0) return;
    /* Same reason the paint path refuses: a swatch cut from the wrong rectangle of a
       mismatched atlas shows the player art that no click of theirs can produce. */
    if (!tt_atlas_matches(at)) return;

    const int tw = e->w > 0 ? e->w : 1, th = e->h > 0 ? e->h : 1;
    /* Fit the whole block in the tile, square cells, centred. */
    float cw = w / (float)tw, ch = h / (float)th;
    const float c = cw < ch ? cw : ch;
    const float ox = x + (w - c * tw) * 0.5f, oy = y + (h - c * th) * 0.5f;

    /* Resolve every cell ONCE, into the table the sea pass and the art pass then SHARE.
       Two reasons, and the second is the important one. tt_slot_of is a linear scan of
       up to 994 entries, so three passes over a 48-cell template would otherwise walk it
       a hundred and forty-four times per thumbnail. And sharing the answer means the sea
       can only ever be drawn under a cell the art pass is about to draw: the two cannot
       drift into disagreeing about which cells this template even has. */
    enum { EUI_THUMB_CELLS = 256 };  /* RV20 at 6x8 = 48 is the biggest in the table */
    const int ncell = tw * th;
    if (ncell > EUI_THUMB_CELLS) return;
    int slot[EUI_THUMB_CELLS];
    unsigned char sea[EUI_THUMB_CELLS];
    int nsea = 0;
    for (int k = 0; k < ncell; k++) {
        int s = 0;
        slot[k] = tt_slot_of(g_pack.theater, tid, k, &s);
        /* A slot of -1 is NOT a hole in the art. It is a cell this theater's bank has no
           tile for at all (S20's first, eight of DESERT BRIDGE3's, thirteen of RV20's),
           and it stays empty, which is how the drawer shows a piece the bank only half
           carries. Only a cell that HAS art, and whose art is punched through, gets sea
           behind it. */
        sea[k] = (unsigned char)(slot[k] >= 0 && s ? 1 : 0);
        nsea += sea[k];
    }

    /* The sea goes UNDER the art and the art's own alpha is what lets it show, so this
       owns its blend state instead of inheriting the panel's. The panel does set exactly
       this, but a thumbnail that is only correct because of who drew last is a bug
       waiting to happen, and the failure is not subtle: with blending off, the hole
       texels paint over the sea in whatever the atlas bleed left in them, which for a
       fully transparent water tile is black. Blending is deliberately left ON at the
       end, because everything the panel draws after this expects it. */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (nsea) eui_thumb_sea(ox, oy, c, tw, th, sea);

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, at.gl);
    glColor4f(1, 1, 1, 1);
    const float us = (float)at.uw / (float)at.w, vs = (float)at.uh / (float)at.h;
    glBegin(GL_TRIANGLES);
    for (int dy = 0; dy < th; dy++)
        for (int dx = 0; dx < tw; dx++) {
            const int sl = slot[dy * tw + dx];
            if (sl < 0) continue;
            float sx, sy; tt_slot_rect(sl, &sx, &sy);
            const float u0 = sx / (float)at.uw * us, u1 = (sx + TT_TS) / (float)at.uw * us;
            const float v0 = sy / (float)at.uh * vs, v1 = (sy + TT_TS) / (float)at.uh * vs;
            const float px = ox + dx * c, py = oy + dy * c;
            glTexCoord2f(u0, v0); glVertex2f(px, py);
            glTexCoord2f(u1, v0); glVertex2f(px + c, py);
            glTexCoord2f(u1, v1); glVertex2f(px + c, py + c);
            glTexCoord2f(u0, v0); glVertex2f(px, py);
            glTexCoord2f(u1, v1); glVertex2f(px + c, py + c);
            glTexCoord2f(u0, v1); glVertex2f(px, py + c);
        }
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

int eui_cliff_list(int* out, int nmax)
{
    int n = 0;
    for (int t = 0; t < EDIT_TEMPLATE_COUNT && n < nmax; t++) {
        if (!eui_is_slope(t)) continue;
        /* ANY icon with art admits the piece: a template's cell 0 can be a real
           hole in the art (S20's is), and keying on it alone dropped the piece. */
        for (int i = 0; i < 4; i++) {
            int sea = 0;
            if (tt_slot_of(g_pack.theater, t, i, &sea) >= 0) { out[n++] = t; break; }
        }
    }
    return n;
}

char g_elevImg[ELEV_IMG_MAX][ELEV_IMG_NAME];
char g_elevImgFor[32] = "";
int  g_elevImgN     = 0;
int  g_elevImgSel   = 0;
bool g_elevImgBuilt = false;

void elev_scan_images(void)
{
    g_elevImgN = 0;
    g_elevImgBuilt = true;
    snprintf(g_elevImgFor, sizeof g_elevImgFor, "%s", g_editScen);
    char dir[1024];
    edit_userdir(dir, sizeof dir);
    DIR* d = opendir(dir);
    if (d) {
        struct dirent* e;
        while ((e = readdir(d)) != NULL && g_elevImgN < ELEV_IMG_MAX) {
            const char* nm = e->d_name;
            const size_t L = strlen(nm);
            if (L < 5 || L >= ELEV_IMG_NAME) continue;
            if (strcasecmp(nm + L - 4, ".png") && strcasecmp(nm + L - 4, ".pcx"))
                continue;
            snprintf(g_elevImg[g_elevImgN++], ELEV_IMG_NAME, "%s", nm);
        }
        closedir(d);
    }
    /* Alphabetical, for the same reason the map list is: this list is read, not
       scrolled past, and readdir hands them over in whatever order the filesystem
       happens to hold them, which is not an order twice running. */
    for (int i = 0; i + 1 < g_elevImgN; i++)
        for (int j = i + 1; j < g_elevImgN; j++)
            if (strcasecmp(g_elevImg[j], g_elevImg[i]) < 0) {
                char t[ELEV_IMG_NAME];
                snprintf(t, sizeof t, "%s", g_elevImg[i]);
                snprintf(g_elevImg[i], ELEV_IMG_NAME, "%s", g_elevImg[j]);
                snprintf(g_elevImg[j], ELEV_IMG_NAME, "%s", t);
            }
    /* THE MAP'S OWN NAME WINS THE FIRST SELECTION, so the convention the importer
       already documents -- put the picture beside the map, under the map's name -- is
       what the button offers before anybody touches the chip. */
    g_elevImgSel = 0;
    const size_t sl = strlen(g_editScen);
    for (int i = 0; sl && i < g_elevImgN; i++) {
        const size_t L = strlen(g_elevImg[i]);
        if (L == sl + 4 && !strncasecmp(g_elevImg[i], g_editScen, sl)) {
            g_elevImgSel = i;
            break;
        }
    }
}

/* which: 0 the import button, 1 the chip beside it. The chip is ABSENT when the folder
   holds nothing -- there is no list to step through, so the whole row becomes the one
   control that looks again -- and returning false is how both the draw and the hit test
   are told so. The list is built here rather than in the draw because the hit test can
   run first, on the frame the pointer arrives, and a hit test that thought the folder
   was empty while the draw knew better is a chip that cannot be clicked.

   FALSE ALSO MEANS TOO SHORT A WINDOW, and that guard is not optional. L->lintY is the
   panel's usable bottom; below it are the status card and then UNDO / REDO / REVERT, and
   the elevation branch of the hit test is tested BEFORE that row. Measured with the
   layout prober: at a 640x360-point window on a 2x display this row lands at 571..606
   and the action row is at 583..613, so an unguarded row swallowed all three actions at
   four of the sixteen sizes the prober walks. The rectangle is still filled in when it
   does not fit, the way the cliff cells' is, so a probe can aim at it and require that
   NOTHING answers there. */
bool eui_elev_import_rect(const EuiLayout* L, int which,
                                 float* x, float* y, float* w, float* h)
{
    if (!elev_imglist_current()) elev_scan_images();
    const float S = L->s, pad = EUI_PAD * S;
    const float full = L->sideW - pad * 2;
    *y = eui_elev_import_top(L);
    *h = ELEV_IMPORT_H * S;
    const bool fits = (*y + *h <= L->lintY - 4 * S);
    if (g_elevImgN <= 0) {
        if (which != 0) return false;
        *x = L->sideX + pad;
        *w = full;
        return fits;
    }
    const float chip = full * 0.30f;
    if (which == 0) { *x = L->sideX + pad;               *w = full - chip - 4 * S; }
    else            { *x = L->sideX + pad + full - chip; *w = chip; }
    return fits;
}

/* Same guard as the import row's, and not optional for the same reason: below L->lintY
   are the status card and UNDO / REDO / REVERT, and the elevation branch of the hit test
   runs BEFORE that row, so a row that does not fit must not answer. The rectangle is
   still filled in when it does not fit, the way the cliff cells' is, so a probe can aim
   at it and require that NOTHING answers there. */
bool eui_elev_auto_rect(const EuiLayout* L, float* x, float* y, float* w, float* h)
{
    const float S = L->s, pad = EUI_PAD * S;
    if (!elev_ready()) {
        *x = L->sideX + pad * 2;
        *y = L->catY + ELEV_AUTO_GATEY * S;
        *w = L->sideW - pad * 4;
        *h = ELEV_AUTO_GATEH * S;
    } else {
        *x = L->sideX + pad;
        *y = eui_elev_auto_top(L);
        *w = L->sideW - pad * 2;
        *h = ELEV_AUTO_H * S;
    }
    return (*y + *h <= L->lintY - 4 * S);
}

/* THE CHIP. It rescans before it steps, then lands back on whatever was showing so a
   rescan that finds the same files does not shuffle the selection under the pointer. */
void elev_import_cycle(void)
{
    char had[ELEV_IMG_NAME] = "";
    const int before = elev_imglist_current() ? g_elevImgN : -1;
    if (elev_imglist_current() && g_elevImgN > 0)
        snprintf(had, sizeof had, "%s", g_elevImg[g_elevImgSel]);
    elev_scan_images();
    if (g_elevImgN <= 0) {
        snprintf(g_elevWhy, sizeof g_elevWhy, "%s", ELEV_IMG_NONE);
        edit_toast(EUI_GOLD, "NO HEIGHTMAP IMAGE", ELEV_IMG_NONE);
        return;
    }
    int at = 0;
    for (int i = 0; i < g_elevImgN; i++)
        if (!strcasecmp(g_elevImg[i], had)) { at = i; break; }
    g_elevImgSel = (at + (had[0] ? 1 : 0)) % g_elevImgN;
    g_elevWhy[0] = 0;
    if (before != g_elevImgN) {
        char sub[160];
        snprintf(sub, sizeof sub, "%d in user_maps -- showing %s", g_elevImgN,
                 g_elevImg[g_elevImgSel]);
        edit_toast(EUI_CYAN, "HEIGHTMAP IMAGES", sub);
    }
}

/* THE BUTTON. The importer states every refusal it makes and, until this existed, every
   one of them went to the log and nowhere else. So the refusal is toasted AND kept in
   the status card's own line, which is what a player looking at the panel reads. */
void elev_import_selected(void)
{
    if (!elev_imglist_current()) elev_scan_images();
    if (g_elevImgN <= 0) {
        /* The empty row IS the look-again control. If the look finds something, SAY so
           and stop: importing a file the player has not yet seen named would be the one
           surprise this whole row exists to avoid. */
        elev_scan_images();
        if (g_elevImgN <= 0) {
            snprintf(g_elevWhy, sizeof g_elevWhy, "%s", ELEV_IMG_NONE);
            edit_toast(EUI_GOLD, "NO HEIGHTMAP IMAGE", ELEV_IMG_NONE);
        } else {
            char sub[160];
            snprintf(sub, sizeof sub, "%d in user_maps -- %s is armed, click again to "
                     "import it", g_elevImgN, g_elevImg[g_elevImgSel]);
            g_elevWhy[0] = 0;
            edit_toast(EUI_CYAN, "HEIGHTMAP IMAGES", sub);
        }
        return;
    }
    /* BEHIND THE SAME GATE THE BRUSH IS. An import writes corners only where the image
       disagrees with the ground, so on a map that is off the ladder it would legalise
       the part it drew and leave the rest off it -- a half-converted map, and the panel
       would still be showing the gate. The gate first, then the import. */
    if (!elev_ready()) {
        const char* w = "this map is not on the ladder -- CONVERT THIS MAP first";
        snprintf(g_elevWhy, sizeof g_elevWhy, "%s", w);
        edit_toast(EUI_GOLD, "HEIGHTMAP NOT IMPORTED", w);
        return;
    }
    if (g_elevImgSel < 0 || g_elevImgSel >= g_elevImgN) g_elevImgSel = 0;
    char dir[1024], path[1200], why[220] = { 0 };
    edit_userdir(dir, sizeof dir);
    snprintf(path, sizeof path, "%s/%s", dir, g_elevImg[g_elevImgSel]);
    if (elev_import_image(path, why, sizeof why) > 0) {
        g_elevWhy[0] = 0;               /* the importer toasts its own numbers */
        return;
    }
    snprintf(g_elevWhy, sizeof g_elevWhy, "%s",
             why[0] ? why : "the import did nothing and did not say why");
    edit_toast(EUI_DANGER, "HEIGHTMAP NOT IMPORTED", g_elevWhy);
}

bool eui_cliff_cell_rect(const EuiLayout* L, int k,
                                float* x, float* y, float* w, float* h)
{
    const float S = L->s, pad = EUI_PAD * S;
    const int cols = 5;
    const float gap = 3 * S;
    *w = (L->sideW - pad * 2 - (cols - 1) * gap) / (float)cols;
    *h = *w + 10 * S;                                   /* thumb + name strip */
    *x = L->sideX + pad + (k % cols) * (*w + gap);
    *y = eui_cliff_top(L) + (k / cols) * (*h + gap);
    /* L->lintY is the panel's usable bottom -- the status card sits between it and
       the action row and takes its own hits, which --uitest duly proved. */
    return *y + *h <= L->lintY - 4 * S;
}

bool eui_sbr_tab_rect(const EuiLayout* L, int i,
                             float* x, float* y, float* w, float* h)
{
    const float S = L->s, pad = EUI_PAD * S;
    *w = (L->sideW - pad * 2 - 4 * S) * 0.5f;
    *x = L->sideX + pad + (float)i * (*w + 4 * S);
    *y = L->ownerY;
    *h = L->catY - 14 * S - L->ownerY;
    /* A tab too short to aim at is not drawn and must not answer. The band is fixed
       furniture in the layout's height budget, so this is true at every size the
       harness walks -- but it is asked rather than assumed, the way the import row
       and the cliff cells ask. */
    return *h >= 8 * S;
}

bool eui_sbr_tool_rect(const EuiLayout* L, int i,
                              float* x, float* y, float* w, float* h)
{
    const float S = L->s, pad = EUI_PAD * S;
    const float full = L->sideW - pad * 2;
    *w = (full - 2 * 4 * S) / 3.0f;
    *x = L->sideX + pad + (float)i * (*w + 4 * S);
    *y = eui_sbr_tools_top(L);
    *h = SBR_TOOLH * S;
    return eui_sbr_fits(L, *y, *h);
}

bool eui_sbr_slider_rect(const EuiLayout* L, int i,
                                float* x, float* y, float* w, float* h)
{
    const float S = L->s, pad = EUI_PAD * S;
    *x = L->sideX + pad;
    *w = L->sideW - pad * 2;
    *y = eui_sbr_sliders_top(L) + (float)i * (SBR_SLIDH + SBR_SLIDG) * S;
    *h = SBR_SLIDH * S;
    return eui_sbr_fits(L, *y, *h);
}

/* THE TRACK IS NOT THE WHOLE ROW, and this is the second half of "the knob cannot be
   drawn somewhere the click does not mean".
 *
 * A slider row carries three things: its NAME on the left, its READOUT on the right, and
 * the knob between them. While the fill and the knob spanned the whole row the knob was
 * drawn straight through the name at the page's own defaults -- MEASURED at 1600x1000
 * backing 1.0 with size 2.0, falloff 3.0, strength 0.60: CENTRE SIZE put its knob at
 * x=1285.5 while the glyphs of "CENTRE SIZE" run to x=1311.3, and FALLOFF put its knob
 * at x=1295.4 against a label ending at 1286.3. Two of the three rows, at the values the
 * page opens with.
 *
 * THE RESERVE IS MEASURED, NOT ASSUMED. The panel font is picked from a discrete set of
 * sizes, so a label that is 72.4 px wide at scale 0.625 is still 72.4 px wide at 1.1125
 * and 85.5 px at 1.3375: a fixed number of design units is wrong at eleven of the sixteen
 * window sizes. ef_text_w is asked instead, on both sides.
 *
 * THE READOUT IS RESERVED AT ITS WIDEST, not at the value showing. A right edge that
 * moved as the number changed would put the knob under the digits at some values and not
 * at others, which is a layout that is only correct while somebody is looking at it.
 *
 * ONE FUNCTION, because the draw, the hit test and the uitest all have to agree about
 * this rectangle or the tool lies about where it is. */
void eui_sbr_track(const EuiLayout* L, int i, float x, float w,
                          float* tx, float* tw)
{
    const float S = L->s, t1 = 1.0f * S;
    char v[32];
    if (SBR_SLIDERS[i].unit[0])
        snprintf(v, sizeof v, "%.1f %s", SBR_SLIDERS[i].hi, SBR_SLIDERS[i].unit);
    else
        snprintf(v, sizeof v, "%.2f", SBR_SLIDERS[i].hi);
    const float lw = 8 * S + ef_text_w(SBR_SLIDERS[i].name, t1) + SBR_TRACK_GAP * S;
    const float rw = 8 * S + ef_text_w(v, t1) + SBR_TRACK_GAP * S;
    float a = x + lw, b = x + w - rw;
    /* A PANEL TOO NARROW FOR BOTH COLUMNS still has to be draggable. The floor takes the
       space back from the READOUT side first, because the readout is the half a player
       can reconstruct from where the knob is standing. */
    if (b - a < SBR_TRACK_MIN * S) b = a + SBR_TRACK_MIN * S;
    if (b > x + w) b = x + w;
    if (b < a)     b = a;
    *tx = a;
    *tw = b - a;
}

void eui_sbr_slider_drag(const EuiLayout* L, int i, float px)
{
    float x, y, w, h;
    if (i < 0 || i >= SBR_SLIDER_N) return;
    eui_sbr_slider_rect(L, i, &x, &y, &w, &h);
    /* THE ROW IS THE HIT AREA AND THE TRACK IS THE MAPPING. Pressing anywhere on the row
       takes the slider -- which is what makes it easy to grab -- and the value comes from
       the track, clamped, so a press on the name means the low end and a press on the
       readout means the high end rather than a value the knob cannot be drawn at. */
    float tx, tw;
    eui_sbr_track(L, i, x, w, &tx, &tw);
    if (tw <= 0.0f) return;
    float t = (px - tx) / tw;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    g_sbrVal[i] = SBR_SLIDERS[i].lo + t * (SBR_SLIDERS[i].hi - SBR_SLIDERS[i].lo);
}

/* The page tabs. Drawn on BOTH pages and on the conversion gate as well: the gate is
   exactly the state a player has to be able to leave, because a smooth stroke is what
   unlocks the rung tool on a map that is off the ladder. */
void eui_draw_elev_tabs(const EuiLayout* L, float t1)
{
    const float S = L->s;
    for (int i = 0; i < 2; i++) {
        float x, y, w, h;
        if (!eui_sbr_tab_rect(L, i, &x, &y, &w, &h)) return;
        const bool on  = (i == g_sbrPage);
        const bool hot = (g_euiHotKind == EUI_SBRPAGE && g_euiHotArg == i);
        eui_panel(x, y, w, h, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL);
        eui_rect(x, y, w, 3 * S, on ? EUI_CYAN : EUI_LINE, on ? 1.0f : 0.3f);
        const float tw = ef_text_w(SBR_PAGE_NAME[i], t1);
        ef_text(x + (w - tw) * 0.5f, y + h * 0.5f - 3 * S, SBR_PAGE_NAME[i], t1,
                EUI_RGB(on ? EUI_CYAN : EUI_FAINT));
    }
}

/* The smooth page. No ladder, no rungs, no cliff art: three tools, three sliders and a
   sentence about what the brush will not do. */
void eui_draw_sbr(const EuiLayout* L, float t1)
{
    const float S = L->s, pad = EUI_PAD * S;
    ef_text(L->sideX + pad, eui_elev_top(L) - 12 * S,
            "SMOOTH BRUSH   WRITES CORNERS, DRESSES NOTHING",
            EUI_TS(t1), EUI_RGB(EUI_FAINT));

    for (int i = 0; i < 3; i++) {
        float x, y, w, h;
        if (!eui_sbr_tool_rect(L, i, &x, &y, &w, &h)) break;
        const bool on  = (i == g_sbrTool);
        const bool hot = (g_euiHotKind == EUI_SBRTOOL && g_euiHotArg == i);
        eui_panel(x, y, w, h, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL);
        if (on) eui_rect(x, y, w, 3 * S, EUI_CYAN, 1.0f);
        const float tw = ef_text_w(SBR_TOOL_NAME[i], t1);
        ef_text(x + (w - tw) * 0.5f, y + h * 0.5f - 3 * S, SBR_TOOL_NAME[i], t1,
                EUI_RGB(on ? EUI_CYAN : EUI_DIM));
    }

    for (int i = 0; i < SBR_SLIDER_N; i++) {
        float x, y, w, h;
        if (!eui_sbr_slider_rect(L, i, &x, &y, &w, &h)) break;
        const bool hot = (g_euiHotKind == EUI_SBRSLIDER && g_euiHotArg == i);
        const float t = eui_sbr_slider_t(i);
        float tx, tw;
        eui_sbr_track(L, i, x, w, &tx, &tw);
        eui_panel(x, y, w, h, hot ? EUI_PANEL2 : EUI_PANEL);
        eui_rect(tx, y, tw * t, h, EUI_CYAN, 0.30f);
        eui_rect(tx + tw * t - 1.5f * S, y, 3 * S, h, EUI_CYAN, 1.0f);
        ef_text(x + 8 * S, y + h * 0.5f - 3 * S, SBR_SLIDERS[i].name, EUI_TS(t1),
                EUI_RGB(EUI_DIM));
        char v[32];
        if (SBR_SLIDERS[i].unit[0])
            snprintf(v, sizeof v, "%.1f %s", g_sbrVal[i], SBR_SLIDERS[i].unit);
        else
            snprintf(v, sizeof v, "%.2f", g_sbrVal[i]);
        ef_text(x + w - ef_text_w(v, EUI_TS(t1)) - 8 * S, y + h * 0.5f - 3 * S, v,
                EUI_TS(t1), EUI_RGB(EUI_CYAN));
    }

    {
        /* FOUR LINES, and the count is a layout constant: SBR_HELP_N decides whether
           the block fits above the status card at the four shortest window sizes. */
        static const char* HELP[SBR_HELP_N] = {
            "Hold the button and the ground keeps moving; the",
            "rate is per SECOND, not per frame. ERASE eases the",
            "ground back to THIS MAP's own level. Water is",
            "refused: the sea reuses the ground's own corners.",
        };
        const float hy = eui_sbr_help_top(L);
        if (eui_sbr_fits(L, hy, (float)SBR_HELP_N * SBR_HELPLN * S))
            for (int i = 0; i < SBR_HELP_N; i++)
                ef_text(L->sideX + pad, hy + (float)i * SBR_HELPLN * S, HELP[i],
                        EUI_TS(t1), EUI_RGB(EUI_FAINT));
    }
}

/* The elevation panel: the ladder, the three tools, the brush, and -- until the map is
   on the ladder -- the conversion gate instead of all of it. */
void eui_draw_elev(const EuiLayout* L, float t1)
{
    /* THE PAGE TABS FIRST, and in the band above the page, so nothing below this line
       moves. The tier page's body is unchanged from here down. */
    eui_draw_elev_tabs(L, t1);
    if (g_sbrPage == 1) { eui_draw_sbr(L, t1); return; }

    const float S = L->s, pad = EUI_PAD * S;
    static const char* RUNGN[5] = { "LOW", "GROUND", "+1", "+2", "+3" };
    static const char* TOOLN[3] = { "RAISE / LOWER", "GRADED PASS", "RAMP" };
    static const char* TOOLD[3] = { "paint the armed rung",
                                    "leave a block undressed so the ground just slopes",
                                    "make the clicked cliff face climbable" };
    static const char* BRUSHN[3] = { "2x2", "4x4", "6x6" };

    float y = L->catY;

    if (!elev_ready()) {
        /* THE GATE. State the cost before doing it, and do not do it by accident. */
        eui_panel(L->sideX + pad, y, L->sideW - pad * 2, L->gridY + L->gridH - y,
                  EUI_PANEL);
        const float tx = L->sideX + pad + 10 * S;
        ef_text(tx, y + 10 * S, "THIS MAP IS NOT ON THE LADDER", t1, EUI_RGB(EUI_GOLD));
        char l[128];
        snprintf(l, sizeof l, "%d of %d playable corners sit off it",
                 g_elevOffLadder, g_elevTotal);
        ef_text(tx, y + 28 * S, l, t1, EUI_RGB(EUI_DIM));
        ef_text(tx, y + 50 * S, "The tier tool cannot express smooth ground, so",
                EUI_TS(t1), EUI_RGB(EUI_FAINT));
        ef_text(tx, y + 64 * S, "every edit would be refused. Converting snaps",
                EUI_TS(t1), EUI_RGB(EUI_FAINT));
        ef_text(tx, y + 78 * S, "every corner to the ladder and redraws every",
                EUI_TS(t1), EUI_RGB(EUI_FAINT));
        ef_text(tx, y + 92 * S, "cliff from the compass.", EUI_TS(t1), EUI_RGB(EUI_FAINT));
        ef_text(tx, y + 114 * S, "IT CANNOT BE UNDONE.", t1, EUI_RGB(EUI_DANGER));
        /* SAY WHAT ELSE IS BEHIND THE GATE, AND WHAT IS NOT. Importing a painted
           heightmap is refused on an unconverted map for the reason set out where that
           button lives. The fit below is NOT refused and never was meant to be: it reads
           cliff art out of the .BIN and writes corner bytes, and neither of those needs
           the ladder. A control that is simply absent teaches nobody why; a control
           behind a gate it does not need is worse, because the gate it was put behind
           REPAINTS every level block as plain ground and would erase the very art the
           fit reads. */
        {
            float ax, ay, aw, ahh;
            const bool afits = eui_elev_auto_rect(L, &ax, &ay, &aw, &ahh);
            ef_text(tx, y + ELEV_GATE_CAPY * S,
                    "Importing a painted heightmap waits on this.",
                    EUI_TS(t1), EUI_RGB(EUI_FAINT));
            if (afits) {
                const bool ahot = (g_euiHotKind == EUI_ELEVAUTO);
                eui_panel(ax, ay, aw, ahh, ahot ? EUI_PANEL3 : EUI_PANEL2);
                eui_rect(ax, ay, 3 * S, ahh, EUI_CYAN, 1.0f);
                ef_text_fit(ax + 10 * S, ay + ahh * 0.5f - 3 * S,
                            "FIT THE GROUND TO THE CLIFF ART", EUI_TS(t1), aw - 20 * S,
                            EUI_RGB(EUI_CYAN));
                /* SHORT ENOUGH THAT THE LAST WORD SURVIVES. ef_text_fit ellipsises
                   from the right, and the longer wording lost "Undoable." at the
                   panel's own default width -- which is the one word on this line that
                   answers the question the card's own IT CANNOT BE UNDONE raises about
                   the button above it. */
                ef_text_fit(tx, ay + ahh + 6 * S,
                            "Reads the slope pieces on this map. Undoable.",
                            EUI_TS(t1), L->sideW - pad * 2 - 20 * S, EUI_RGB(EUI_FAINT));
            }
        }

        const float bh = 34 * S, bw = L->sideW - pad * 4;
        const float bx = L->sideX + pad * 2, byy = y + 140 * S;
        const bool hot = (g_euiHotKind == EUI_ELEVGATE);
        eui_rect(bx, byy, bw, bh, EUI_CYAN, hot ? 1.0f : 0.9f);
        const char* c = "CONVERT THIS MAP";
        ef_text(bx + (bw - ef_text_w(c, t1)) * 0.5f, byy + bh * 0.5f - 3 * S, c, t1,
                0.05f, 0.07f, 0.09f);
        return;
    }

    /* ---- the ladder ---- */
    ef_text(L->sideX + pad, y - 12 * S, "RUNG", EUI_TS(t1), EUI_RGB(EUI_FAINT));
    {
        const float w = (L->sideW - pad * 2 - 4 * 3 * S) / 5.0f;
        for (int i = 0; i < 5; i++) {
            const float x = L->sideX + pad + i * (w + 3 * S);
            const bool on = (i == g_elevTierSel);
            const bool hot = (g_euiHotKind == EUI_ELEVRUNG && g_euiHotArg == i);
            eui_panel(x, y, w, 32 * S, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL);
            if (on) eui_rect(x, y, w, 3 * S, EUI_CYAN, 1.0f);
            char lbl[8]; snprintf(lbl, sizeof lbl, "%.4s", RUNGN[i]);
            ef_text(x + (w - ef_text_w(lbl, EUI_TS(t1))) * 0.5f, y + 11 * S, lbl,
                    EUI_TS(t1), EUI_RGB(on ? EUI_CYAN : EUI_DIM));
        }
    }
    y += 32 * S + pad;

    /* ---- the three tools ---- */
    for (int i = 0; i < 3; i++) {
        const float h = 34 * S;
        const bool on = (i == g_elevTool);
        const bool hot = (g_euiHotKind == EUI_ELEVTOOL && g_euiHotArg == i);
        eui_panel(L->sideX + pad, y, L->sideW - pad * 2, h,
                  on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL);
        if (on) eui_rect(L->sideX + pad, y, 3 * S, h, EUI_CYAN, 1.0f);
        ef_text(L->sideX + pad + 10 * S, y + 6 * S, TOOLN[i], t1,
                EUI_RGB(on ? EUI_CYAN : EUI_DIM));
        ef_text(L->sideX + pad + 10 * S, y + 20 * S, TOOLD[i], EUI_TS(t1),
                EUI_RGB(EUI_FAINT));
        y += h + 4 * S;
    }
    y += pad;

    /* ---- brush size ---- */
    ef_text(L->sideX + pad, y - 12 * S, "BRUSH", EUI_TS(t1), EUI_RGB(EUI_FAINT));
    {
        const float w = (L->sideW - pad * 2 - 2 * 4 * S) / 3.0f;
        for (int i = 0; i < 3; i++) {
            const float x = L->sideX + pad + i * (w + 4 * S);
            const bool on = (i + 1 == g_elevBrush);
            const bool hot = (g_euiHotKind == EUI_ELEVBRUSH && g_euiHotArg == i);
            eui_panel(x, y, w, 30 * S, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL);
            ef_text(x + (w - ef_text_w(BRUSHN[i], t1)) * 0.5f, y + 10 * S, BRUSHN[i], t1,
                    EUI_RGB(on ? EUI_CYAN : EUI_DIM));
        }
    }

    /* ---- the way in to the heightmap importer ---- */
    {
        float bx, by, bw, bh;
        if (eui_elev_import_rect(L, 0, &bx, &by, &bw, &bh)) {
            const bool have = (g_elevImgN > 0);
            const bool hot  = (g_euiHotKind == EUI_ELEVIMPORT);
            eui_panel(bx, by, bw, bh, hot ? EUI_PANEL3 : EUI_PANEL2);
            eui_rect(bx, by, 3 * S, bh, have ? EUI_CYAN : EUI_GOLD, 1.0f);
            ef_text(bx + 10 * S, by + 5 * S,
                    have ? "IMPORT HEIGHTMAP" : "NO HEIGHTMAP IMAGE", t1,
                    EUI_RGB(have ? EUI_CYAN : EUI_GOLD));
            char sub[128];
            if (have)
                snprintf(sub, sizeof sub, "%s  ->  %d x %d blocks",
                         g_elevImg[g_elevImgSel], elev_bw(), elev_bh());
            else
                snprintf(sub, sizeof sub, "put a PNG or PCX in user_maps, then click");
            ef_text_fit(bx + 10 * S, by + 17 * S, sub, EUI_TS(t1), bw - 20 * S,
                        EUI_RGB(EUI_FAINT));
            float cx, cy, cw, ch;
            if (eui_elev_import_rect(L, 1, &cx, &cy, &cw, &ch)) {
                const bool chot = (g_euiHotKind == EUI_ELEVNEXT);
                eui_panel(cx, cy, cw, ch, chot ? EUI_PANEL3 : EUI_PANEL2);
                ef_text(cx + (cw - ef_text_w("NEXT", t1)) * 0.5f, cy + 5 * S, "NEXT",
                        t1, EUI_RGB(EUI_DIM));
                char cnt[24];
                snprintf(cnt, sizeof cnt, "%d / %d", g_elevImgSel + 1, g_elevImgN);
                ef_text(cx + (cw - ef_text_w(cnt, EUI_TS(t1))) * 0.5f, cy + 17 * S,
                        cnt, EUI_TS(t1), EUI_RGB(EUI_FAINT));
            }
        }
    }

    /* ---- fit a heightmap to the cliff art this map already carries ---- */
    {
        float bx, by, bw, bh;
        if (eui_elev_auto_rect(L, &bx, &by, &bw, &bh)) {
            const bool hot   = (g_euiHotKind == EUI_ELEVAUTO);
            const bool armed = g_ahArmed && (g_editFrame - g_ahArmedAt) < AH_ARM_FRAMES;
            eui_panel(bx, by, bw, bh, hot ? EUI_PANEL3 : EUI_PANEL2);
            eui_rect(bx, by, 3 * S, bh, armed ? EUI_GOLD : EUI_CYAN, 1.0f);
            ef_text(bx + 10 * S, by + 5 * S,
                    armed ? "REPLACE THE RELIEF?" : "AUTO HEIGHTMAP", t1,
                    EUI_RGB(armed ? EUI_GOLD : EUI_CYAN));
            char sub[128];
            if (armed)
                snprintf(sub, sizeof sub, "click again -- this rewrites the ground");
            else if (g_ah.valid)
                snprintf(sub, sizeof sub, "%d placements read, %d cells marked",
                         g_ah.places, g_ah.marked);
            else
                snprintf(sub, sizeof sub, "read the ground off the slope pieces on the map");
            ef_text_fit(bx + 10 * S, by + 17 * S, sub, EUI_TS(t1), bw - 20 * S,
                        EUI_RGB(EUI_FAINT));
        }
    }

    /* ---- the cliff drawer: stamp any slope piece by hand ---- */
    {
        int list[64];
        const int n = eui_cliff_list(list, 64);
        int shown = 0;
        /* THE CAPTION IS NOT A CONTROL, so --uitest cannot see it by clicking, and it
           was drawn unconditionally: at 1280x480 backing 1.0, with the auto heightmap
           row above it, it landed inside the status card and printed text over text.
           It is drawn only when the drawer it names has a cell to show, which is the
           same question the drawer itself asks one line further down, so the caption
           cannot outlive the thing it captions. The ELEVCAP line is how a gate reads
           that decision off a DRAWN frame rather than off a hit rectangle -- this
           caption has none, which is exactly why --uitest was blind to it. */
        float c0x, c0y, c0w, c0h;
        const bool capfit = (n > 0) && eui_cliff_cell_rect(L, 0, &c0x, &c0y, &c0w, &c0h);
        /* SET WHERE THE TEXT IS ACTUALLY PAINTED, not where the decision is made. A
           diagnostic that reports the guard's own condition reports what the code MEANT
           to do, and a gate reading it stays green while the paint happens anyway --
           which is exactly what a mutation of the guard proved. This is set by the same
           block that calls ef_text, so the line below says what was drawn. */
        int capdrawn = 0;
        if (capfit) {
            ef_text(L->sideX + pad, eui_cliff_top(L) - 12 * S,
                    "CLIFF PIECES   CLICK TO ARM, CLICK THE MAP TO STAMP",
                    EUI_TS(t1), EUI_RGB(EUI_FAINT));
            capdrawn = 1;
        }
        {   /* Said when it changes, not per frame -- the same rule the overlay keeps. */
            static int told = -1;
            if (told != capdrawn) {
                told = capdrawn;
                fprintf(stderr, "ELEVCAP|drawn=%d|capY=%.2f|lintY=%.2f|cells=%d\n",
                        capdrawn, eui_cliff_top(L) - 12 * S, L->lintY, n);
            }
        }
        for (int k = 0; k < n; k++) {
            float x, cy, w, h;
            if (!eui_cliff_cell_rect(L, k, &x, &cy, &w, &h)) break;
            shown++;
            const int tid = list[k];
            const bool on  = (g_terrArmed == tid);
            const bool hot = (g_euiHotKind == EUI_CLIFFITEM && g_euiHotArg == tid);
            eui_rect(x, cy, w, h, on ? EUI_PANEL3 : EUI_PANEL2, (on || hot) ? 1.0f : 0.75f);
            eui_frame(x, cy, w, h, on ? EUI_CYAN : hot ? EUI_CYAN : EUI_LINE, 1.0f);
            eui_template_thumb(x + 2 * S, cy + 2 * S, w - 4 * S, h - 12 * S, tid);
            char lbl[16];
            snprintf(lbl, sizeof lbl, "%.4s", EDIT_TEMPLATES[tid].name);
            ef_text(x + (w - ef_text_w(lbl, EUI_TS(t1))) * 0.5f, cy + h - 9 * S, lbl,
                    EUI_TS(t1), EUI_RGB(on ? EUI_INK : EUI_DIM));
        }
        if (shown < n) {
            char more[48];
            snprintf(more, sizeof more, "+%d MORE BELOW -- taller window shows them",
                     n - shown);
            ef_text(L->sideX + pad, L->actY - 5 * S - 10 * S, more, EUI_TS(t1),
                    EUI_RGB(EUI_FAINT));
        }
    }
}

int g_checkErrors = 0, g_checkWarns = 0;
bool g_checkRan = false;

void chk_add(int level, const char* what, const char* why)
{
    CheckRow r;
    r.level = (unsigned char)level;
    snprintf(r.what, sizeof r.what, "%s", what);
    snprintf(r.why,  sizeof r.why,  "%s", why ? why : "");
    g_check.push_back(r);
    if (level == CHK_ERROR) g_checkErrors++;
    else if (level == CHK_WARN) g_checkWarns++;
}

int  g_euiModal   = MODAL_NONE;
int  g_checkScroll = 0;
bool g_euiMenuOpen = false;
char g_saveasSlot[32] = "";

const EuiSize EUI_SIZES[EUI_SIZE_N] = {
    { "SMALL   32 x 32",  32, 32,  64 },
    { "MEDIUM  44 x 44",  44, 44,  64 },
    { "LARGE   54 x 54",  54, 54,  64 },
    { "HUGE    62 x 62",  62, 62,  64 },
    { "120 x 120  (BIG MAP)", 120, 120, 128 },
    /* THE SIXTH IS TYPED, and its w/h/grid are zero because it has none of its own:
       g_newW and g_newH carry the answer and eui_new_grid picks the grid from them.
       Five presets were never the range, they were five points inside a range the
       engine has always allowed, and this is the space between them. */
    { "CUSTOM",                 0,   0,   0 },
};

int g_newW = 62, g_newH = 62;
const char* const EUI_THEATERS[5] = { "TEMPERATE", "DESERT", "WINTER",
                                             "SNOW", "SAND" };

int eui_theater_index(const char* t)
{
    if (t && (t[0] == 'D' || t[0] == 'd')) return 1;
    if (t && (t[0] == 'W' || t[0] == 'w')) return 2;
    /* Two letters here: SNOW and SAND share an initial. */
    if (t && (t[0] == 'S' || t[0] == 's') && (t[1] == 'N' || t[1] == 'n')) return 3;
    if (t && (t[0] == 'S' || t[0] == 's') && (t[1] == 'A' || t[1] == 'a')) return 4;
    return 0;
}

int  g_newSize    = 1;
int  g_newTheater = 0;
const char* const NEWKIND_LABEL[NEWKIND_N] = { "GDI MISSION", "NOD MISSION",
                                                      "SKIRMISH" };
int  g_newMulti   = NEWKIND_GDI;
int  g_mapPlayer  = EUI_HOUSE_GDI;
int  g_mapIsMulti = 0;

const EuiMenuRow EUI_MENU[] = {
    { "NEW MAP...",                 EMENU_NEW    },
    { "OPEN MAP...",                EMENU_OPEN   },
    { "-",                          EMENU_SEP    },
    { "SAVE",                       EMENU_SAVE   },
    { "SAVE AS...",                 EMENU_SAVEAS },
    { "PLAY IN THIS WINDOW",        EMENU_PLAY   },
    { "CHECK MISSION...",           EMENU_CHECK  },
    { "-",                          EMENU_SEP    },
    { "SINGLEPLAYER / MULTIPLAYER", EMENU_KIND   },
    { "-",                          EMENU_SEP    },
    { "REVERT TO SAVED",            EMENU_REVERT },
};

/* The button that opens it, in the title bar. */
void eui_menu_rect(const EuiLayout* L, float* x, float* y, float* w, float* h)
{
    const float S = L->s;
    *x = L->topH * 1.20f + ef_text_w("OpenCNC3D", 2.0f * S) + 10 * S
       + ef_text_w("MISSION EDITOR", 1.0f * S) + 20 * S;
    *y = (L->topH - 26 * S) * 0.5f;
    *w = 96 * S;
    *h = 26 * S;
}

void eui_menu_item_rect(const EuiLayout* L, int i, float* x, float* y,
                               float* w, float* h)
{
    float mx, my, mw, mh;
    eui_menu_rect(L, &mx, &my, &mw, &mh);
    const float S = L->s;
    *x = mx; *w = 230 * S; *h = 24 * S;
    float yy = my + mh + 2 * S;
    for (int k = 0; k < i; k++)
        yy += (EUI_MENU[k].id == EMENU_SEP) ? 7 * S : 24 * S;
    *y = yy;
}

void eui_draw_menu(const EuiLayout* L, float t1)
{
    const float S = L->s;
    float x, y, w, h;
    eui_menu_rect(L, &x, &y, &w, &h);
    const bool hot = (g_euiHotKind == EUI_MENUBTN) || g_euiMenuOpen;
    eui_rect(x, y, w, h, g_euiMenuOpen ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL, 1.0f);
    eui_frame(x, y, w, h, g_euiMenuOpen ? EUI_GOLD : EUI_LINE, 1.0f);
    ef_text(x + 10 * S, y + h * 0.5f - 3 * S, "MAP", t1, EUI_RGB(EUI_INK));
    /* a caret, so it reads as a menu rather than a button */
    {
        const float cx = x + w - 14 * S, cy = y + h * 0.5f;
        eui_tri(cx - 4 * S, cy - 2 * S, cx + 4 * S, cy - 2 * S, cx, cy + 3 * S,
                EUI_DIM, 1.0f);
    }
    if (!g_euiMenuOpen) return;

    for (int i = 0; i < EUI_MENU_N; i++) {
        float ix, iy, iw, ih;
        eui_menu_item_rect(L, i, &ix, &iy, &iw, &ih);
        if (EUI_MENU[i].id == EMENU_SEP) {
            eui_rect(ix, iy + 3 * S, iw, S, EUI_LINE, 1.0f);
            continue;
        }
        const bool ih2 = (g_euiHotKind == EUI_MENUITEM && g_euiHotArg == i);
        eui_rect(ix, iy, iw, ih, ih2 ? EUI_PANEL3 : 0x101822, 1.0f);
        ef_text(ix + 12 * S, iy + ih * 0.5f - 3 * S, EUI_MENU[i].label, t1,
                EUI_RGB(ih2 ? EUI_INK : EUI_DIM));
        /* The kind row shows what it currently is, because it is a toggle. Keyed by the
           row's ID: this said "if (i == 6)", the row moved to 7, and the value quietly
           stopped being drawn -- the exact failure the ids exist to prevent. */
        if (EUI_MENU[i].id == EMENU_KIND) {
            const char* v = g_mapIsMulti ? "MULTIPLAYER" : "SINGLEPLAYER";
            ef_text(ix + iw - ef_text_w(v, t1) - 12 * S, iy + ih * 0.5f - 3 * S, v, t1,
                    EUI_RGB(EUI_GOLD));
        }
    }
    /* The frame last, over the items. */
    {
        float lx, ly, lw, lh;
        eui_menu_item_rect(L, EUI_MENU_N - 1, &lx, &ly, &lw, &lh);
        float fx, fy, fw, fh;
        eui_menu_item_rect(L, 0, &fx, &fy, &fw, &fh);
        eui_frame(fx, fy, fw, ly + lh - fy, EUI_LINE, 1.0f);
    }
}

int  g_mapListTab = 0;
int  g_mapListSel = -1;
int  g_mapListScroll = 0;
bool g_mapListBuilt = false;

/* THE MISSIONS ROOT, which is NOT always g_editDir.
 *
 * g_editDir is where the map that is open was loaded from, and after a Play or a Trace
 * that is user_maps/ -- because the editor saves there and then boots the copy. Every
 * place that wanted "the missions folder" was deriving it by appending "user_maps/" to
 * g_editDir, so the second Play of a session wrote to missions/user_maps/user_maps/,
 * the third to missions/user_maps/user_maps/user_maps/, and so on without bound. The
 * maps were still saved -- into a folder the game's User Maps menu never looks in.
 *
 * app/opencnc3d.cpp hit the same thing and solved it with base_dir(); this is the editor's
 * half. Stripping rather than remembering, so it is idempotent no matter which of the
 * two folders the editor was launched pointing at. */
void edit_maps_root(char* out, int n)
{
    snprintf(out, n, "%s", g_editDir);
    size_t L = strlen(out);
    while (L && out[L - 1] == '/') out[--L] = 0;      /* one trailing slash at a time */
    const size_t U = strlen("user_maps");
    if (L >= U && !strcasecmp(out + L - U, "user_maps")) {
        out[L - U] = 0;
        L -= U;
    }
    if (L && out[L - 1] != '/') { out[L] = '/'; out[L + 1] = 0; }
}

void edit_scan_dir(const char* dir, char kind)
{
    DIR* d = opendir(dir);
    if (!d) return;
    struct dirent* e;
    while ((e = readdir(d)) != NULL) {
        const char* nm = e->d_name;
        const size_t L = strlen(nm);
        if (L < 5 || L > 15) continue;
        if (strcmp(nm + L - 4, ".INI") && strcmp(nm + L - 4, ".ini")) continue;
        MapEntry m;
        memset(&m, 0, sizeof m);
        snprintf(m.scen, sizeof m.scen, "%.*s", (int)(L - 4), nm);
        m.kind = kind;
        /* Recorded at the one point in the program where the answer is known for
           certain: this scan is looking at that folder right now. */
        snprintf(m.dir, sizeof m.dir, "%s", dir ? dir : "");
        /* The map's own name, out of [Basic]. A list of scenario codes tells you nothing
           about which of them is the one you were working on yesterday. Read here rather
           than at draw time: opening the dialog would otherwise re-read a hundred files
           every frame. */
        {
            char path[1200];
            snprintf(path, sizeof path, "%s%s%s", dir,
                     (dir[0] && dir[strlen(dir) - 1] != '/') ? "/" : "", nm);
            FILE* f = fopen(path, "rb");
            if (f) {
                char line[512];
                bool inBasic = false;
                while (fgets(line, sizeof line, f)) {
                    char* q = line;
                    while (*q == ' ' || *q == '\t') q++;
                    if (*q == '[') { inBasic = !strncasecmp(q, "[Basic]", 7); continue; }
                    if (!inBasic) continue;
                    if (!strncasecmp(q, "Name=", 5)) {
                        snprintf(m.name, sizeof m.name, "%s", q + 5);
                        for (char* e2 = m.name + strlen(m.name);
                             e2 > m.name && (e2[-1] == '\r' || e2[-1] == '\n' ||
                                             e2[-1] == ' '); ) *--e2 = 0;
                    } else if (!strncasecmp(q, "Enhanced=", 9)) {
                        m.enhanced = (unsigned char)(atoi(q + 9) != 0);
                    }
                }
                fclose(f);
            }
        }
        bool dup = false;
        for (size_t i = 0; i < g_mapList.size(); i++)
            if (!strcmp(g_mapList[i].scen, m.scen)) { dup = true; break; }
        if (!dup) g_mapList.push_back(m);
    }
    closedir(d);
}

void edit_build_maplist(void)
{
    g_mapList.clear();
    char ud[1024];
    edit_userdir(ud, sizeof ud);
    edit_scan_dir(ud, 'U');
    {   /* The OFFICIAL maps live in the missions root, not wherever the open map came
           from -- otherwise, one Play later, this scanned user_maps/ and the Official
           tab listed the user's own maps and none of the cartridge's. */
        char root[1024];
        edit_maps_root(root, sizeof root);
        edit_scan_dir(root[0] ? root : ".", 'O');
    }
    /* Alphabetical inside each kind: the list is read, not scrolled past. */
    for (size_t i = 0; i + 1 < g_mapList.size(); i++)
        for (size_t j = i + 1; j < g_mapList.size(); j++)
            if (g_mapList[j].kind < g_mapList[i].kind ||
                (g_mapList[j].kind == g_mapList[i].kind &&
                 strcmp(g_mapList[j].scen, g_mapList[i].scen) < 0)) {
                const MapEntry t = g_mapList[i]; g_mapList[i] = g_mapList[j];
                g_mapList[j] = t;
            }
    g_mapListBuilt = true;
    int nu = 0;
    for (size_t i = 0; i < g_mapList.size(); i++) if (g_mapList[i].kind == 'U') nu++;
    fprintf(stderr, "edit: %d maps -- %d user, %d official\n",
            (int)g_mapList.size(), nu, (int)g_mapList.size() - nu);
}

void eui_draw_openlist(const EuiLayout* L, float lx, float ly, float lw, float lh,
                              float t1)
{
    const float S = L->s;
    if (!g_mapListBuilt) edit_build_maplist();

    /* The two tabs the requirement asked for, here and in the game's own map lists. */
    {
        static const char* TB[2] = { "USER MAPS", "OFFICIAL MAPS" };
        const float tw = (lw - 6 * S) * 0.5f;
        for (int i = 0; i < 2; i++) {
            const float x = lx + i * (tw + 6 * S);
            const bool on = (i == g_mapListTab);
            const bool hot = (g_euiHotKind == EUI_MODALOPT && g_euiHotArg == 30 + i);
            eui_rect(x, ly, tw, 28 * S, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL2,
                     on || hot ? 1.0f : 0.7f);
            if (on) eui_rect(x, ly + 28 * S - 3 * S, tw, 3 * S, EUI_GOLD, 1.0f);
            char lbl[40];
            snprintf(lbl, sizeof lbl, "%s  %d", TB[i], edit_maplist_count(i ? 'O' : 'U'));
            ef_text(x + (tw - ef_text_w(lbl, t1)) * 0.5f, ly + 9 * S, lbl, t1,
                    EUI_RGB(on ? EUI_GOLD : EUI_DIM));
        }
    }

    const int shown = edit_maplist_count(g_mapListTab ? 'O' : 'U');
    const int rows = (int)((lh - 40 * S) / (24 * S));
    if (!shown) {
        ef_text(lx + 8 * S, ly + 48 * S,
                g_mapListTab ? "no maps in this folder"
                             : "no user maps yet -- make one with NEW MAP",
                t1, EUI_RGB(EUI_FAINT));
        return;
    }
    for (int r = 0; r < rows; r++) {
        const int n = g_mapListScroll + r;
        if (n >= shown) break;
        const int idx = edit_maplist_at(n);
        if (idx < 0) break;
        float x, y, w, h;
        eui_openlist_row_rect(lx, ly, lw, S, r, &x, &y, &w, &h);
        const bool on = (idx == g_mapListSel);
        const bool hot = (g_euiHotKind == EUI_MODALOPT && g_euiHotArg == 40 + r);
        if (on || hot) eui_rect(x, y, w, h, on ? EUI_PANEL3 : EUI_PANEL2, 1.0f);
        const MapEntry& me = g_mapList[idx];
        ef_text(x + 8 * S, y + h * 0.5f - 3 * S, me.scen, t1,
                EUI_RGB(on ? EUI_GOLD : EUI_DIM));
        /* The map's own name after its code, and a mark on the ones that need OpenCNC3D.
           A column of scenario codes does not tell you which is the one you were
           working on yesterday. */
        const float nx = x + 8 * S + 78 * S;
        float room = w - (nx - x) - 12 * S;
        if (me.enhanced) {
            const char* tag = "ENHANCED";
            const float tw = ef_text_w(tag, EUI_TS(t1));
            ef_text(x + w - tw - 10 * S, y + h * 0.5f - 3 * S, tag, EUI_TS(t1),
                    EUI_RGB(EUI_GREEN));
            room -= tw + 10 * S;
        }
        if (me.name[0] && room > 40 * S)
            ef_text_fit(nx, y + h * 0.5f - 3 * S, me.name, EUI_TS(t1), room,
                        EUI_RGB(on ? EUI_INK : EUI_FAINT));
    }
    if (shown > rows) {
        char nav[64];
        snprintf(nav, sizeof nav, "%d-%d OF %d   WHEEL SCROLLS",
                 g_mapListScroll + 1,
                 (g_mapListScroll + rows > shown ? shown : g_mapListScroll + rows), shown);
        ef_text(lx, ly + lh - 12 * S, nav, EUI_TS(t1), EUI_RGB(EUI_FAINT));
    }
}

int  g_numKind = NUM_NONE;
int  g_numRow = -1;
char g_numBuf[48];
char g_renOld[16];
bool g_numPristine = false;

/* WHICH CHARACTERS THE OPEN FIELD TAKES, in one place, so the keyboard and the gate
   verb that types for it cannot disagree. The engine's names are format-constrained and
   stay alphanumeric; a map's name additionally takes the space, hyphen, apostrophe and
   full stop that map names are actually made of. */
bool eui_num_accepts(char c)
{
    const bool alnum = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                       (c >= 'A' && c <= 'Z');
    if (g_numKind == NAME_MAP)
        return alnum || c == ' ' || c == '-' || c == '\'' || c == '.';
    /* A map SIZE is two numbers in one field, so it is the only numeric field here that
       takes the x between them. It takes no sign and no point: a side is a whole
       positive count of cells. */
    if (g_numKind == NUM_NEWSIZE)
        return (c >= '0' && c <= '9') || c == 'x' || c == 'X' || c == ' ';
    if (eui_num_is_name()) return alnum;
    return (c >= '0' && c <= '9') || c == '.' || c == '-';
}

/* Append what was typed, filtered and capped. */
void eui_num_type(const char* s)
{
    /* A FIELD CANNOT OUTLIVE ITS DIALOG. New Map's size field is armed by a click
       inside that dialog, and the CANCEL button closes the dialog without knowing the
       field is there -- so the field would keep the keyboard afterwards and the
       editor's own letter keys would stop answering. The check sits here rather than in
       the hit test or the drawer because this is the field's own entry point, and it is
       the first thing a stranded field is ever asked to do. */
    if (g_numKind == NUM_NEWSIZE && g_euiModal != MODAL_NEW) { eui_num_close(); return; }
    for (; s && *s; s++) {
        if (!eui_num_accepts(*s)) continue;
        if (g_numPristine) { g_numBuf[0] = 0; g_numPristine = false; }
        const size_t bl = strlen(g_numBuf);
        size_t cap = eui_num_is_name() ? (size_t)eui_name_cap() : sizeof g_numBuf - 1;
        if (cap > sizeof g_numBuf - 1) cap = sizeof g_numBuf - 1;
        if (bl < cap) { g_numBuf[bl] = *s; g_numBuf[bl + 1] = 0; }
    }
}

void eui_modal_rect(const EuiLayout* L, int fbw, int fbh,
                           float* x, float* y, float* w, float* h)
{
    const float S = L->s;
    *w = 460 * S;
    *h = (g_euiModal == MODAL_NEW) ? eui_modal_new_height(L) : 420 * S;
    if (g_euiModal == MODAL_CHECK) { *w = 620 * S; *h = 460 * S; }
    /* SAVE AS is one field and two buttons: a 420-tall dialog around it would be mostly
       empty panel. */
    if (g_euiModal == MODAL_SAVEAS) *h = 214 * S;
    *x = ((float)fbw - *w) * 0.5f;
    *y = ((float)fbh - *h) * 0.5f;
}

int   g_popKind = POP_NONE;
int   g_popCtx  = -1;
int   g_popCur  = -1;
int   g_popScroll = 0;
float g_popAX, g_popAY, g_popAW;

/* The popup's own geometry: below the anchor if there is room, above it otherwise,
   never wider than the panel, never taller than the frame. */
void eui_pop_rect(const EuiLayout* L, int fbh, float* x, float* y,
                         float* w, float* h, int* rows)
{
    const float S = L->s;
    const float rowH = 26 * S;
    const int n = (int)g_popItems.size();
    int fit = (int)(((float)fbh * 0.55f) / rowH);
    if (fit > n) fit = n;
    if (fit < 3 && n >= 3) fit = 3;
    if (fit < 1) fit = 1;
    *rows = fit;
    *w = g_popAW;
    if (*w < 260 * S) *w = 260 * S;
    *h = fit * rowH + 8 * S;
    *x = g_popAX;
    if (*x + *w > L->sideX + L->sideW - 6 * S) *x = L->sideX + L->sideW - 6 * S - *w;
    if (*x < 6 * S) *x = 6 * S;
    *y = g_popAY;
    if (*y + *h > (float)fbh - 6 * S) *y = g_popAY - *h - 30 * S;
    if (*y < 6 * S) *y = 6 * S;
}

void eui_draw_popup(const EuiLayout* L, int fbw, int fbh, float t1)
{
    if (g_popKind == POP_NONE) return;
    const float S = L->s;
    float x, y, w, h;
    int rows;
    eui_pop_rect(L, fbh, &x, &y, &w, &h, &rows);
    /* Dim everything behind, lightly: this is a menu, not a modal, but while it is up
       it owns the pointer and the panel should read that way. */
    eui_rect(0, 0, (float)fbw, (float)fbh, 0x000000, 0.25f);
    eui_rect(x, y, w, h, EUI_PANEL, 1.0f);
    eui_frame(x, y, w, h, EUI_GOLD, 1.0f);
    const float rowH = 26 * S;
    for (int r = 0; r < rows; r++) {
        const int i = g_popScroll + r;
        if (i >= (int)g_popItems.size()) break;
        const float ry = y + 4 * S + r * rowH;
        const bool cur = (g_popItems[i].value == g_popCur);
        const bool hot = (g_euiHotKind == EUI_POPITEM && g_euiHotArg == i);
        if (hot) eui_rect(x + 3 * S, ry, w - 6 * S, rowH, EUI_PANEL3, 1.0f);
        if (cur) eui_rect(x + 3 * S, ry, 3 * S, rowH, EUI_GOLD, 1.0f);
        ef_text_fit(x + 14 * S, ry + rowH * 0.5f - 3 * S, g_popItems[i].label, t1,
                    w - 28 * S - (g_popItems[i].detail[0] ? 90 * S : 0),
                    EUI_RGB(cur ? EUI_GOLD : hot ? EUI_INK : EUI_DIM));
        if (g_popItems[i].detail[0])
            ef_text(x + w - ef_text_w(g_popItems[i].detail, t1) - 12 * S,
                    ry + rowH * 0.5f - 3 * S, g_popItems[i].detail, t1,
                    EUI_RGB(EUI_FAINT));
    }
    if ((int)g_popItems.size() > rows) {
        char sc[48];
        snprintf(sc, sizeof sc, "%d-%d of %d  --  wheel scrolls", g_popScroll + 1,
                 g_popScroll + rows, (int)g_popItems.size());
        ef_text(x + 14 * S, y + h - 2 * S, sc, t1, EUI_RGB(EUI_FAINT));
    }
}

/* NEW MAP's vertical flow, computed in ONE place.
 *
 * The old version was a table of three hand-tuned row positions, and the moment the
 * text grew, the THEATER header landed on top of the LARGE size row and the buttons on
 * top of the KIND row -- exactly the screenshot the project owner sent. A flow cannot collide with
 * itself: each group starts where the previous one ended.
 *
 * Group ids: 0 = size rows (4, stacked), 1 = theater (2 across), 2 = kind (2 across).
 * eui_modal_flow_y answers where a group's LABEL sits and where its OPTIONS start, and
 * everything -- draw, labels, hit test, modal height -- reads it. */
void eui_modal_flow_y(const EuiLayout* L, int group, float* labelY, float* optY)
{
    const float S = L->s;
    float y = 44 * S;                              /* below the title            */
    /* group 0: label + EUI_SIZE_N stacked rows */
    if (group == 0) { *labelY = y; *optY = y + 18 * S; return; }
    y += 18 * S + EUI_SIZE_N * (30 * S + 5 * S) + 10 * S;
    if (group == 1) { *labelY = y; *optY = y + 18 * S; return; }
    /* the theater grid is TWO rows of 34 now */
    y += 18 * S + (34 * 2 + 6) * S + 10 * S;
    *labelY = y; *optY = y + 18 * S;
}

void eui_modal_opt_rect(const EuiLayout* L, int fbw, int fbh, int group, int i,
                               float* x, float* y, float* w, float* h)
{
    float mx, my, mw, mh;
    eui_modal_rect(L, fbw, fbh, &mx, &my, &mw, &mh);
    const float S = L->s, pad = 18 * S;
    float labelY, optY;
    eui_modal_flow_y(L, group, &labelY, &optY);
    if (group == 0) {
        *h = 30 * S;
        *w = mw - pad * 2;
        *x = mx + pad;
        *y = my + optY + i * (*h + 5 * S);
        return;
    }
    *h = 34 * S;
    if (group == 1) {
        /* Five theaters sit as a 3 + 2 grid: five across squeezes TEMPERATE into
           an unreadable sliver at small frames. */
        const int cols = 3, row = i / cols, col = i % cols;
        *w = (mw - pad * 2 - 6 * S * (cols - 1)) / (float)cols;
        *x = mx + pad + col * (*w + 6 * S);
        *y = my + optY + row * (*h + 6 * S);
        return;
    }
    /* THE KIND ROW IS THREE ACROSS, not two: a singleplayer map also has to say which
       side it is for. n cells have n-1 gaps of 6*S and the last one has to end at the
       margin, which is the arithmetic the theater grid above already uses. */
    *w = (mw - pad * 2 - 6 * S * (NEWKIND_N - 1)) / (float)NEWKIND_N;
    *x = mx + pad + i * (*w + 6 * S);
    *y = my + optY;
}

void eui_modal_btn_rect(const EuiLayout* L, int fbw, int fbh, int i,
                               float* x, float* y, float* w, float* h)
{
    float mx, my, mw, mh;
    eui_modal_rect(L, fbw, fbh, &mx, &my, &mw, &mh);
    const float S = L->s, pad = 18 * S;
    *w = (mw - pad * 2 - 8 * S) / 2.0f;
    *h = 34 * S;
    *x = mx + pad + i * (*w + 8 * S);
    *y = my + mh - pad - *h;
}

/* The check badge, tucked into the right of the readout block. */
void eui_check_badge_rect(const EuiLayout* L, float* x, float* y,
                                 float* w, float* h)
{
    const float S = L->s, pad = EUI_PAD * S;
    *w = 118 * S;
    *h = 20 * S;
    *x = L->sideX + L->sideW - pad - *w;
    /* Top-right of the readout block. The bottom row is the key hints, which run right
       under it; the top row is the armed item's name, which is left-aligned and short.
       In ELEVATN the panel's own hit rectangles reach into this block, which is why the
       badge is claimed BEFORE the per-mode panels in eui_hit rather than after. */
    *y = L->lintY + 5 * S;
}

void eui_draw_modal(const EuiLayout* L, int fbw, int fbh, float t1)
{
    if (!g_euiModal) return;
    const float S = L->s;
    /* Everything behind goes dim: a modal that does not look modal is a modal people
       click through. */
    eui_rect(0, 0, (float)fbw, (float)fbh, 0x000000, 0.55f);

    float x, y, w, h;
    eui_modal_rect(L, fbw, fbh, &x, &y, &w, &h);
    eui_rect(x, y, w, h, EUI_PANEL, 1.0f);
    eui_frame(x, y, w, h, EUI_GOLD, 1.0f);
    eui_rect(x, y, w, 3 * S, EUI_GOLD, 1.0f);

    const float pad = 18 * S;
    if (g_euiModal == MODAL_NEW) {
        ef_text(x + pad, y + 18 * S, "NEW MAP", EUI_TL(t1), EUI_RGB(EUI_GOLD));
        {
            float ly, oy2;
            eui_modal_flow_y(L, 0, &ly, &oy2);
            ef_text(x + pad, y + ly, "PLAYABLE AREA", EUI_TS(t1), EUI_RGB(EUI_FAINT));
        }
        for (int i = 0; i < EUI_SIZE_N; i++) {
            float ox, oy, ow, oh;
            eui_modal_opt_rect(L, fbw, fbh, 0, i, &ox, &oy, &ow, &oh);
            const bool on   = (i == g_newSize);
            const bool cust = (i == EUI_SIZE_CUSTOM);
            /* The custom row answers EUI_RENAME rather than EUI_MODALOPT, so its hover
               is read from that kind or the row would never light up. */
            const bool hot = cust ? (g_euiHotKind == EUI_RENAME)
                                  : (g_euiHotKind == EUI_MODALOPT && g_euiHotArg == i);
            eui_rect(ox, oy, ow, oh, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL2,
                     on || hot ? 1.0f : 0.7f);
            eui_frame(ox, oy, ow, oh, on ? EUI_GOLD : EUI_LINE, 1.0f);
            ef_text(ox + 12 * S, oy + oh * 0.5f - 3 * S, EUI_SIZES[i].name, t1,
                    EUI_RGB(on ? EUI_INK : EUI_DIM));
            if (!cust) continue;
            /* THE TYPED ROW, IN THE FIELD THIS DIALOG SET ALREADY HAS.
             *
             * There was no text-field look in NEW MAP, but there is one in SAVE AS: an
             * inset almost-black box, a gold frame while it is live, and a trailing
             * underscore for the caret. It is the same widget doing the same job, so it
             * is drawn the same way rather than invented twice; a second look for a
             * typed number would be a second thing to learn.
             *
             * The box sits at the RIGHT of the row so the word CUSTOM keeps reading as
             * the row's label, exactly as the other five rows read. */
            const bool live = (g_numKind == NUM_NEWSIZE);
            /* 176 rather than something narrower: the panel's face does not shrink past
               the smallest rung of its own ladder, so at the layout's floor scale the
               text stays the size it is while the box around it does not. Measured, the
               widest thing this box ever holds is "126 x 126_" at 61 points, and
               176 * S leaves 64 inside it even at the floor. */
            const float bw = 176 * S, bh = oh - 8 * S;
            const float bx = ox + ow - bw - 6 * S, by = oy + 4 * S;
            eui_rect(bx, by, bw, bh, 0x080b10, 1.0f);
            eui_frame(bx, by, bw, bh, live ? EUI_GOLD : EUI_LINE, 1.0f);
            {
                char ed[48];
                if (live) snprintf(ed, sizeof ed, "%s_", g_numBuf);
                else      snprintf(ed, sizeof ed, "%d x %d", g_newW, g_newH);
                ef_text_fit(bx + 8 * S, by + bh * 0.5f - 3 * S, ed, t1, bw - 16 * S,
                            EUI_RGB(live ? EUI_GOLD : on ? EUI_INK : EUI_DIM));
            }
            /* WHAT THE FIELD TAKES, said between the label and the box rather than left
               to be discovered by being refused. Composed from the two bounds so the
               number on screen cannot drift from the number that clamps. */
            if (!live) {
                char lim[48];
                const float lw = ef_text_w(EUI_SIZES[i].name, t1);
                snprintf(lim, sizeof lim, "W x H  %d..%d",
                         EUI_SIZE_MIN, EUI_SIZE_MAX_BIG);
                ef_text_fit(ox + 24 * S + lw, oy + oh * 0.5f - 3 * S, lim, EUI_TS(t1),
                            bx - (ox + 36 * S + lw), EUI_RGB(EUI_FAINT));
            }
        }
        {
            float ly, oy2;
            eui_modal_flow_y(L, 1, &ly, &oy2);
            ef_text(x + pad, y + ly, "THEATER", EUI_TS(t1), EUI_RGB(EUI_FAINT));
        }
        {
            const char* const* TH = EUI_THEATERS;
            for (int i = 0; i < EUI_THEATER_N; i++) {
                float ox, oy, ow, oh;
                eui_modal_opt_rect(L, fbw, fbh, 1, i, &ox, &oy, &ow, &oh);
                const bool on = (i == g_newTheater);
                const bool hot = (g_euiHotKind == EUI_MODALOPT && g_euiHotArg == 10 + i);
                eui_rect(ox, oy, ow, oh, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL2,
                         on || hot ? 1.0f : 0.7f);
                eui_frame(ox, oy, ow, oh, on ? EUI_GREEN : EUI_LINE, 1.0f);
                {
                    /* Four across leaves TEMPERATE little room at small frames. */
                    float tw = ef_text_w(TH[i], t1);
                    if (tw > ow - 8 * S) tw = ow - 8 * S;
                    ef_text_fit(ox + (ow - tw) * 0.5f, oy + oh * 0.5f - 3 * S,
                                TH[i], t1, ow - 8 * S,
                                EUI_RGB(on ? EUI_GREEN : EUI_DIM));
                }
            }
        }
        {
            float ly, oy2;
            eui_modal_flow_y(L, 2, &ly, &oy2);
            ef_text(x + pad, y + ly, "KIND", EUI_TS(t1), EUI_RGB(EUI_FAINT));
        }
        {
            /* A row is a POSITION and the kind behind it is a VALUE; the two orders are
               not the same, so every test here goes through the value. */
            for (int i = 0; i < NEWKIND_N; i++) {
                const int v = NEWKIND_ROW[i];
                float ox, oy, ow, oh;
                eui_modal_opt_rect(L, fbw, fbh, 2, i, &ox, &oy, &ow, &oh);
                const bool on = (v == g_newMulti);
                const bool hot = (g_euiHotKind == EUI_MODALOPT && g_euiHotArg == 20 + v);
                eui_rect(ox, oy, ow, oh, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL2,
                         on || hot ? 1.0f : 0.7f);
                eui_frame(ox, oy, ow, oh, on ? EUI_CYAN : EUI_LINE, 1.0f);
                {
                    /* Three across leaves a mission label little room at small frames. */
                    float tw = ef_text_w(NEWKIND_LABEL[i], t1);
                    if (tw > ow - 8 * S) tw = ow - 8 * S;
                    ef_text_fit(ox + (ow - tw) * 0.5f, oy + oh * 0.5f - 3 * S,
                                NEWKIND_LABEL[i], t1, ow - 8 * S,
                                EUI_RGB(on ? EUI_CYAN : EUI_DIM));
                }
            }
        }
    } else if (g_euiModal == MODAL_OPEN) {
        ef_text(x + pad, y + 18 * S, "OPEN MAP", EUI_TL(t1), EUI_RGB(EUI_GOLD));
        ef_text(x + pad, y + 50 * S, "USER MAPS FIRST, THEN THE CARTRIDGE'S OWN",
                EUI_TS(t1), EUI_RGB(EUI_FAINT));
        eui_draw_openlist(L, x + pad, y + 74 * S, w - pad * 2, h - 74 * S - 60 * S, t1);
    } else if (g_euiModal == MODAL_SAVEAS) {
        /* SAVE AS. One field, and a plain statement of what the two halves of a map's
           identity are: the NAME is what the project owner types and what every list shows; the SLOT
           is USERnn and is the filename the game probes for, so the dialog says which
           one this copy will take rather than leaving it to be discovered. */
        ef_text(x + pad, y + 18 * S, "SAVE MAP AS", EUI_TL(t1), EUI_RGB(EUI_GOLD));
        ef_text(x + pad, y + 46 * S, "WHAT THIS MAP IS CALLED", EUI_TS(t1),
                EUI_RGB(EUI_FAINT));

        const float fx = x + pad, fy = y + 62 * S;
        const float fw = w - pad * 2, fh = 34 * S;
        eui_rect(fx, fy, fw, fh, 0x080b10, 1.0f);
        eui_frame(fx, fy, fw, fh, EUI_GOLD, 1.0f);
        {
            char ed[56];
            snprintf(ed, sizeof ed, "%s_", g_numBuf);
            ef_text_fit(fx + 10 * S, fy + fh * 0.5f - 3 * S, ed, t1, fw - 20 * S,
                        EUI_RGB(EUI_GOLD));
        }
        {
            char slot[64];
            snprintf(slot, sizeof slot, "IT IS FILED AS %s.INI, IN user_maps/",
                     g_saveasSlot);
            ef_text(x + pad, y + 106 * S, slot, EUI_TS(t1), EUI_RGB(EUI_DIM));
            ef_text(x + pad, y + 122 * S,
                    "THE GAME LOOKS FOR USER MAPS BY SLOT AND SHOWS THEM BY NAME",
                    EUI_TS(t1), EUI_RGB(EUI_FAINT));
            ef_text(x + pad, y + 142 * S,
                    "THE MAP YOU CAME FROM IS LEFT AS IT WAS",
                    EUI_TS(t1), EUI_RGB(EUI_FAINT));
        }
    }

    if (g_euiModal == MODAL_CHECK) {
        char hd[96];
        snprintf(hd, sizeof hd, "MISSION CHECK");
        ef_text(x + pad, y + 18 * S, hd, EUI_TL(t1), EUI_RGB(EUI_GOLD));
        char tally[128];
        if (g_checkErrors)
            snprintf(tally, sizeof tally, "%d THING%s CANNOT WORK, %d WORTH A LOOK",
                     g_checkErrors, g_checkErrors == 1 ? "" : "S", g_checkWarns);
        else if (g_checkWarns)
            snprintf(tally, sizeof tally, "NOTHING BROKEN, %d WORTH A LOOK",
                     g_checkWarns);
        else
            snprintf(tally, sizeof tally, "NOTHING BROKEN");
        ef_text(x + pad, y + 44 * S, tally, EUI_TS(t1),
                EUI_RGB(g_checkErrors ? EUI_DANGER
                                      : g_checkWarns ? EUI_GOLD : EUI_GREEN));

        const float lx = x + pad, ly = y + 64 * S;
        const float lw = w - pad * 2;
        const float lh = h - (ly - y) - pad - 34 * S - 8 * S;
        eui_rect(lx, ly, lw, lh, 0x080b10, 1.0f);
        eui_frame(lx, ly, lw, lh, EUI_LINE, 1.0f);
        const float rowH = 34 * S;
        const int rows = (int)((lh - 8 * S) / rowH);
        int shown = 0;
        for (int i = g_checkScroll; i < (int)g_check.size() && shown < rows; i++, shown++) {
            const CheckRow& r = g_check[i];
            const float ry = ly + 4 * S + shown * rowH;
            const unsigned col = r.level == CHK_ERROR ? EUI_DANGER
                               : r.level == CHK_WARN  ? EUI_GOLD : EUI_GREEN;
            eui_rect(lx + 4 * S, ry + 2 * S, 3 * S, rowH - 8 * S, col, 1.0f);
            ef_text_fit(lx + 14 * S, ry + 3 * S, r.what, EUI_TS(t1), lw - 24 * S,
                        EUI_RGB(col));
            ef_text_fit(lx + 14 * S, ry + 17 * S, r.why, EUI_TS(t1), lw - 24 * S,
                        EUI_RGB(EUI_FAINT));
        }
        if ((int)g_check.size() > rows) {
            char nav[64];
            snprintf(nav, sizeof nav, "%d-%d OF %d   WHEEL SCROLLS", g_checkScroll + 1,
                     g_checkScroll + shown, (int)g_check.size());
            ef_text(lx, ly + lh + 6 * S, nav, EUI_TS(t1), EUI_RGB(EUI_FAINT));
        }
        float bx, by, bw, bh;
        eui_modal_btn_rect(L, fbw, fbh, 1, &bx, &by, &bw, &bh);
        const bool hot = (g_euiHotKind == EUI_MODALBTN && g_euiHotArg == 1);
        eui_rect(bx, by, bw, bh, EUI_GOLD, hot ? 1.0f : 0.9f);
        ef_text(bx + (bw - ef_text_w("CLOSE", t1)) * 0.5f, by + bh * 0.5f - 3 * S,
                "CLOSE", t1, 0.08f, 0.07f, 0.05f);
        return;
    }

    /* Two buttons, always in the same place and the same order. */
    {
        static const char* B[2] = { "CANCEL", "CREATE" };
        for (int i = 0; i < 2; i++) {
            float bx, by, bw, bh;
            eui_modal_btn_rect(L, fbw, fbh, i, &bx, &by, &bw, &bh);
            const bool hot = (g_euiHotKind == EUI_MODALBTN && g_euiHotArg == i);
            const char* lbl = i != 1 ? B[i]
                            : g_euiModal == MODAL_OPEN   ? "OPEN"
                            : g_euiModal == MODAL_SAVEAS ? "SAVE" : B[i];
            if (i == 1) {
                eui_rect(bx, by, bw, bh, EUI_GOLD, hot ? 1.0f : 0.9f);
                ef_text(bx + (bw - ef_text_w(lbl, t1)) * 0.5f, by + bh * 0.5f - 3 * S,
                        lbl, t1, 0.08f, 0.07f, 0.05f);
            } else {
                eui_rect(bx, by, bw, bh, hot ? EUI_PANEL3 : EUI_PANEL2, 1.0f);
                eui_frame(bx, by, bw, bh, EUI_LINE, 1.0f);
                ef_text(bx + (bw - ef_text_w(lbl, t1)) * 0.5f, by + bh * 0.5f - 3 * S,
                        lbl, t1, EUI_RGB(EUI_DIM));
            }
        }
    }
}

int g_startScroll = 0;

void eui_start_rect(const EuiLayout* L, int row, float* x, float* y,
                           float* w, float* h)
{
    const float S = L->s, pad = EUI_PAD * S;
    *x = L->sideX + pad;
    *w = L->sideW - pad * 2;
    *h = 26 * S;
    *y = L->catY + row * (*h + 3 * S);
}

/* How many rows the panel has room for right now. Measured by asking eui_start_rect
   for each row and stopping at the bound the draw and the hit test both break on,
   rather than by repeating the row pitch here: a clamp that disagreed with the draw
   about where the list ends would let the scroll run past the last visible row. */
int eui_start_fit(const EuiLayout* L)
{
    int fit = 0;
    for (int row = 0; row < EDIT_WAYPT_COUNT; row++) {
        float x, y, w, h;
        eui_start_rect(L, row, &x, &y, &w, &h);
        if (y + h > L->lintY) break;
        fit++;
    }
    return fit < 1 ? 1 : fit;
}
