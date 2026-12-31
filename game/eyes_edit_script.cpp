/* eyes_edit_script.cpp -- map editor: triggers and teams.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

void eui_draw_starts(const EuiLayout* L, float t1)
{
    const float S = L->s, pad = EUI_PAD * S;
    /* Clamped on the way IN as well as on the wheel, because the window can be resized
       and the map can be swapped between two draws, and either changes the fit. */
    eui_start_scroll_clamp(L);
    ef_text(L->sideX + pad, L->catY - 12 * S,
            g_mapIsMulti ? "PLAYER STARTS" : "WAYPOINTS", EUI_TS(t1),
            EUI_RGB(EUI_FAINT));
    for (int row = 0; row < eui_start_rows(); row++) {
        const int w = eui_start_slot(row);
        if (w < 0) continue;
        float x, y, bw, bh;
        eui_start_rect(L, row, &x, &y, &bw, &bh);
        if (y + bh > L->lintY) break;                 /* out of room: stop cleanly */
        const bool on  = (g_waypointArmed == w);
        const bool set = (g_waypoint[w] >= 0);
        const bool hot = (g_euiHotKind == EUI_START && g_euiHotArg == row);
        eui_panel(x, y, bw, bh, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL);
        if (on) eui_rect(x, y, 3 * S, bh, EUI_GOLD, 1.0f);
        ef_text(x + 10 * S, y + bh * 0.5f - 3 * S, edit_waypoint_label(w), t1,
                EUI_RGB(on ? EUI_GOLD : EUI_DIM));
        char v[32];
        if (set) snprintf(v, sizeof v, "%d,%d", g_waypoint[w] % edit_ini_w(),
                          g_waypoint[w] / edit_ini_w());
        else     snprintf(v, sizeof v, "not set");
        ef_text(x + bw - ef_text_w(v, t1) - 10 * S, y + bh * 0.5f - 3 * S, v, t1,
                EUI_RGB(set ? EUI_CYAN : EUI_FAINT));
    }
    if (g_mapIsMulti) {
        char note[96];
        snprintf(note, sizeof note, "%d of %d seats placed", edit_start_count(),
                 EDIT_MAX_PLAYERS);
        ef_text(L->sideX + pad, L->lintY - 14 * S, note, EUI_TS(t1),
                EUI_RGB(edit_start_count() >= 2 ? EUI_GREEN : EUI_DANGER));
    } else {
        /* The singleplayer arm used to build a count string and then not draw it, so
           the panel said nothing about how many cells were set. It says it now, and it
           says where in the list the window is, in the wording the script panel uses
           for the same job. */
        int placed = 0;
        for (int i = 0; i < EDIT_WAYPT_COUNT; i++) if (g_waypoint[i] >= 0) placed++;
        char note[96];
        snprintf(note, sizeof note, "%d OF %d CELLS SET", placed, EDIT_WAYPT_COUNT);
        ef_text(L->sideX + pad, L->lintY - 14 * S, note, EUI_TS(t1),
                EUI_RGB(placed ? EUI_GREEN : EUI_FAINT));
        const int fit = eui_start_fit(L);
        if (fit < eui_start_rows()) {
            char sc[64];
            snprintf(sc, sizeof sc, "ROW %d-%d OF %d, WHEEL SCROLLS",
                     g_startScroll + 1, g_startScroll + fit, eui_start_rows());
            ef_text(L->sideX + L->sideW - pad - ef_text_w(sc, EUI_TS(t1)),
                    L->lintY - 14 * S, sc, EUI_TS(t1), EUI_RGB(EUI_GOLD));
        }
    }
}

/* Every placed waypoint, drawn on the map. A start you cannot see is a start you place
   twice. */
void eui_draw_waypoints(int fbw, int fbh)
{
    if (!g_editOn) return;
    begin_overlay(fbw, fbh);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (int i = 0; i < EDIT_WAYPT_COUNT; i++) {
        if (g_waypoint[i] < 0) continue;
        const int cx = g_waypoint[i] % edit_ini_w(), cy = g_waypoint[i] / edit_ini_w();
        const unsigned c = (i == EDIT_WAYPT_HOME)  ? 0x7ee0a0
                         : (i == EDIT_WAYPT_REINF) ? 0x8fe4ff : 0xe0b070;
        glColor4f(EUI_RGB(c), (i == g_waypointArmed) ? 0.55f : 0.32f);
        glBegin(GL_TRIANGLES);
        sb_place_cell_tris(cx, cy, fbw, fbh);
        glEnd();
        float col = 0.0f, row = 0.0f;
        world_to_screen((float)cx + 0.5f, terrain_y((float)cx + 0.5f, (float)cy + 0.5f),
                        (float)cy + 0.5f, fbw, fbh, &col, &row);
        {
            const char* lbl = edit_waypoint_label(i);
            const float ts = 1.0f * g_uiBacking;
            ef_text(col - ef_text_w(lbl, ts) * 0.5f, row - 8 * ts, lbl, ts, EUI_RGB(c));
        }
    }
    glDisable(GL_BLEND);
    end_overlay();
}

char          g_toast[256] = "";
char          g_toastSub[256] = "";
unsigned long g_toastAt = 0;
unsigned      g_toastCol = 0;

void edit_toast(unsigned colour, const char* what, const char* detail)
{
    snprintf(g_toast, sizeof g_toast, "%s", what ? what : "");
    snprintf(g_toastSub, sizeof g_toastSub, "%s", detail ? detail : "");
    g_toastAt = g_editFrame;
    g_toastCol = colour;
    fprintf(stderr, "edit: %s%s%s\n", g_toast, detail && *detail ? " -- " : "",
            detail ? detail : "");
}

void eui_draw_toast(const EuiLayout* L, int fbw, float t1)
{
    if (!g_toast[0]) return;
    const unsigned long age = g_editFrame - g_toastAt;
    if (age > EUI_TOAST_FRAMES) { g_toast[0] = 0; return; }
    const float S = L->s;
    /* Fades out over the last third rather than vanishing, so the eye can follow it. */
    float a = 1.0f;
    const unsigned long fade = EUI_TOAST_FRAMES / 3;
    if (age > EUI_TOAST_FRAMES - fade)
        a = (float)(EUI_TOAST_FRAMES - age) / (float)fade;

    const bool two = (g_toastSub[0] != 0);
    const float w1 = ef_text_w(g_toast, t1), w2 = ef_text_w(g_toastSub, EUI_TS(t1));
    const float w = (w1 > w2 ? w1 : w2) + 28 * S;
    const float h = (two ? 42 : 28) * S;
    const float x = L->railW + ((L->sideX - L->railW) - w) * 0.5f;
    const float y = L->topH + 14 * S;

    eui_rect(x, y, w, h, 0x0a0e14, 0.92f * a);
    eui_frame(x, y, w, h, g_toastCol, a);
    eui_rect(x, y, 3 * S, h, g_toastCol, a);
    ef_text(x + 14 * S, y + (two ? 8 : 10) * S, g_toast, t1, EUI_RGB(g_toastCol));
    if (two)
        ef_text(x + 14 * S, y + 25 * S, g_toastSub, EUI_TS(t1), EUI_RGB(EUI_DIM));
}

/* Every painted zone, on the ground, in the colour of the rule that owns it. A zone you
   cannot see is a zone you paint twice -- and since a cell can belong to only one rule,
   painting over someone else's is a real edit and has to be visible before it happens. */
/* Every cell nothing can be built on, washed and hatched. One diagonal per cell rather
   than a texture, because the Voodoo2 target has no shaders and a flat wash alone reads
   as "shaded ground" rather than as "refused". */
void eui_draw_nogo(int fbw, int fbh)
{
    if (!g_editOn) return;
    /* OBJECTS mode only: terrain painting and elevation change what is buildable as you
       work, and a live refusal map over a tool that is editing the refusals is noise. */
    if (g_editMode != 0) return;
    const bool armed = (g_editArmed >= 0 && g_editTool == TOOL_PLACE);
    if (!armed && !g_nogoPin) return;

    /* Occupancy, built ONCE by walking the objects, rather than asked per cell.
       edit_cell_occupied is a linear scan of the document, and 4,096 cells times two
       hundred objects every frame is not a thing to do to find out what colour to paint
       the ground. This is the same answer for the cost of one walk. */
    static unsigned char busy[EDIT_GRID_MAX];
    memset(busy, 0, sizeof busy);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING && o.kind != K_TERRAIN) continue;
        const int ow = o.fw > 0 ? o.fw : 1, oh = o.fh > 0 ? o.fh : 1;
        for (int dy = 0; dy < oh; dy++)
            for (int dx = 0; dx < ow; dx++) {
                const int px = o.cx + dx, py = o.cy + dy;
                if (px >= 0 && py >= 0 && px < g_gridW && py < g_gridH)
                    busy[py * g_gridW + px] = 1;
            }
    }

    begin_overlay(fbw, fbh);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    int bad = 0;
    for (int cy = 0; cy < g_gridH; cy++)
        for (int cx = 0; cx < g_gridW; cx++) {
            if (edit_can_build(cx, cy) && !busy[cy * g_gridW + cx]) continue;
            bad++;
            /* Ground that cannot take a building reads red; ground that is merely
               OCCUPIED reads amber, because those are different problems and moving
               what is in the way is a fix while moving a lake is not. */
            if (busy[cy * g_gridW + cx] && edit_can_build(cx, cy))
                glColor4f(0.85f, 0.62f, 0.15f, 0.20f);
            else
                glColor4f(0.72f, 0.15f, 0.11f, 0.26f);
            glBegin(GL_TRIANGLES);
            sb_place_cell_tris(cx, cy, fbw, fbh);
            glEnd();
        }
    /* The hatch, as one diagonal per refused cell. Drawn in a second pass so the wash
       underneath is uniform rather than doubled where cells touch. */
    /* Two pixels at 1x and four on a Retina panel. The default one-pixel line is
       invisible on a 3000-pixel-wide framebuffer, which is how the first version of this
       looked like it was not drawing at all. */
    glLineWidth(fbh > 1400 ? 3.0f : 2.0f);
    glColor4f(0.95f, 0.42f, 0.30f, 0.45f);
    glBegin(GL_LINES);
    for (int cy = 0; cy < g_gridH; cy++)
        for (int cx = 0; cx < g_gridW; cx++) {
            if (edit_can_build(cx, cy)) continue;    /* only the LAND gets a hatch */
            /* NW to SE, over the same draped corners sb_place_cell_tris uses, so the
               line lies on the ground rather than across it. */
            const float yNW = terrain_corner_y(cx, cy);
            const float ySE = terrain_corner_y(cx + 1, cy + 1);
            float ax, ay, bx2, by2;
            world_to_screen((float)cx, yNW, (float)cy, fbw, fbh, &ax, &ay);
            world_to_screen((float)cx + 1.0f, ySE, (float)cy + 1.0f, fbw, fbh,
                            &bx2, &by2);
            glVertex2f(ax, ay);
            glVertex2f(bx2, by2);
        }
    glEnd();
    glLineWidth(1.0f);
    glDisable(GL_BLEND);
    end_overlay();
    {   /* Said once per run, not per frame: how many cells the overlay is marking. A
           silent overlay and an overlay with nothing to mark look identical. */
        static int told = -1;
        if (told != bad) {
            told = bad;
            fprintf(stderr, "edit: no-go overlay marks %d of %d cells\n", bad,
                    g_gridW * g_gridH);
        }
    }
}

void eui_draw_zones(int fbw, int fbh)
{
    if (!g_editOn || g_editMode != 4) return;
    static const unsigned ZC[6] = { 0xff9a5a, 0x8fe4ff, 0x7ee0a0, 0xe0b070,
                                    0xb98fe4, 0xff6a5a };
    begin_overlay(fbw, fbh);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    /* The native zones, in the RULES view. */
    if (g_scriptView != 2)
    for (int c = 1; c < edit_ini_cells(); c++) {
        const int t = g_cellTrig[c];
        if (t < 0 || t >= (int)g_triggers.size()) continue;
        const bool mine = (t == g_trigSel);
        glColor4f(EUI_RGB(ZC[t % 6]), mine ? 0.42f : 0.16f);
        glBegin(GL_TRIANGLES);
        sb_place_cell_tris(c % edit_ini_w(), c / edit_ini_w(), fbw, fbh);
        glEnd();
    }
    /* And the Enhanced ones, which are a separate table. Green, because that is the
       colour the Enhanced tier wears everywhere else in the panel, and because a person
       switching views has to be able to tell at a glance which regions they are
       looking at. Cell 0 is included here: the engine's own rule that cell 0 cannot
       carry a trigger is the engine's, and this table is ours. */
    if (g_scriptView == 2)
    for (int c = 0; c < edit_ini_cells(); c++) {
        const int r = g_enhCell[c];
        if (r < 0 || r >= (int)g_enh.size()) continue;
        const bool mine = (r == g_enhSel);
        glColor4f(EUI_RGB(EUI_GREEN), mine ? 0.42f : 0.14f);
        glBegin(GL_TRIANGLES);
        sb_place_cell_tris(c % edit_ini_w(), c / edit_ini_w(), fbw, fbh);
        glEnd();
    }
    /* The marquee preview: the rectangle SHIFT+drag has open right now. */
    if (g_marqOn && g_editOverMap) {
        int x0, y0, x1, y1;
        edit_marq_rect(&x0, &y0, &x1, &y1);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                if (x < 0 || y < 0 || x >= g_gridW || y >= g_gridH) continue;
                glColor4f(0.55f, 1.0f, 0.65f, 0.35f);
                glBegin(GL_TRIANGLES);
                sb_place_cell_tris(x, y, fbw, fbh);
                glEnd();
            }
    }
    if (g_enhPaint && g_editOverMap && g_enhSel >= 0) {
        for (int dy = -g_enhBrush + 1; dy <= g_enhBrush - 1; dy++)
            for (int dx = -g_enhBrush + 1; dx <= g_enhBrush - 1; dx++) {
                const int cx = g_editCellX + dx, cy = g_editCellY + dy;
                if (cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) continue;
                const int owner = g_enhCell[cy * edit_ini_w() + cx];
                const bool steal = (owner >= 0 && owner != g_enhSel);
                glColor4f(steal ? 1.0f : 0.55f, steal ? 0.7f : 1.0f,
                          steal ? 0.3f : 0.65f, 0.5f);
                glBegin(GL_TRIANGLES);
                sb_place_cell_tris(cx, cy, fbw, fbh);
                glEnd();
            }
    }
    /* The brush, so you can see what a click will claim. */
    if (g_zonePaint && g_editOverMap && g_trigSel >= 0) {
        for (int dy = -g_zoneBrush + 1; dy <= g_zoneBrush - 1; dy++)
            for (int dx = -g_zoneBrush + 1; dx <= g_zoneBrush - 1; dx++) {
                const int cx = g_editCellX + dx, cy = g_editCellY + dy;
                if (cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) continue;
                const int owner = g_cellTrig[cy * edit_ini_w() + cx];
                /* Amber where it would TAKE the cell from another rule. */
                const bool steal = (owner >= 0 && owner != g_trigSel);
                glColor4f(steal ? 1.0f : 0.55f, steal ? 0.7f : 1.0f,
                          steal ? 0.3f : 0.65f, 0.5f);
                glBegin(GL_TRIANGLES);
                sb_place_cell_tris(cx, cy, fbw, fbh);
                glEnd();
            }
    }
    glDisable(GL_BLEND);
    end_overlay();
}

/* Objects carrying the selected rule, marked on the ground. A tag is invisible
   otherwise -- it is a field on a line in a file -- and a group of four you cannot see
   is a group you tag twice. */
void eui_draw_tags(int fbw, int fbh)
{
    if (!g_editOn || g_editMode != 4 || g_trigSel < 0) return;
    if (g_trigSel >= (int)g_triggers.size()) return;
    const char* want = g_triggers[g_trigSel].name;
    begin_overlay(fbw, fbh);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const char* tr = edit_trigger_for(g_objects[i]);
        if (!tr || strcasecmp(tr, want)) continue;
        const SimObject& o = g_objects[i];
        const int w = o.fw > 0 ? o.fw : 1, h = o.fh > 0 ? o.fh : 1;
        glColor4f(EUI_RGB(0xff9a5a), 0.40f);
        glBegin(GL_TRIANGLES);
        for (int dy = 0; dy < h; dy++)
            for (int dx = 0; dx < w; dx++) {
                if (o.cx + dx >= g_gridW || o.cy + dy >= g_gridH) continue;
                sb_place_cell_tris(o.cx + dx, o.cy + dy, fbw, fbh);
            }
        glEnd();
    }
    glDisable(GL_BLEND);
    end_overlay();
}

float g_scriptScroll = 0.0f;

void eui_script_node_rect(const EuiLayout* L, int i, float* x, float* y,
                                 float* w, float* h)
{
    const float S = L->s;
    *w = 300 * S;
    *h = 74 * S;                 /* room for the "what is missing" line */
    *x = L->railW + 24 * S;
    *y = L->topH + 20 * S + i * (*h + 10 * S) - g_scriptScroll;
}

/* THE MAP STAYS VISIBLE IN SCRIPT MODE.
 *
 * All three script canvases used to lay 82% black over the entire map, which is why
 * "how do I show the zone?" has no answer: a zone is painted on the ground, and the
 * ground was not there. You could only see it by turning zone painting ON, which is the
 * wrong way round -- you want to see the region while you decide whether to change it.
 *
 * The dim now covers only the COLUMN the cards actually occupy, and lightly. Everything
 * to the right of it is the map at full brightness, with the zones, the tags and the
 * waypoints drawn on it. */
void eui_script_dim(const EuiLayout* L)
{
    const float S = L->s;
    /* Wide enough for whichever canvas is up: RULES is one column of cards, TEAMS and
       ENHANCED add a second column for the order chain and the condition stack. */
    const float w = g_scriptView ? (232 + 46 + 250 + 40) * S
                                 : (24 + 300 + 110 + 190 + 30) * S;
    eui_rect(L->railW, L->topH, w, L->barY - L->topH, 0x080b10, 0.72f);
    /* A soft edge so it reads as a panel over the map rather than a rectangle cut in it. */
    eui_rect(L->railW + w, L->topH, 10 * S, L->barY - L->topH, 0x080b10, 0.34f);
}

void eui_team_card_rect(const EuiLayout* L, int i, float* x, float* y,
                               float* w, float* h)
{
    const float S = L->s;
    *w = 232 * S;
    *h = 42 * S;
    *x = L->railW + 24 * S;
    *y = L->topH + 20 * S + i * (*h + 6 * S) - g_scriptScroll;
}

void eui_team_order_rect(const EuiLayout* L, int i, float* x, float* y,
                                float* w, float* h)
{
    const float S = L->s;
    *w = 250 * S;
    *h = 30 * S;
    *x = L->railW + 24 * S + 232 * S + 46 * S;   /* room for the back-edge gutter */
    *y = L->topH + 20 * S + i * (*h + 8 * S);
}

/* One line describing what a team is made of, for the card. */
void eui_team_roster(const EditTeam& t, char* out, int cap)
{
    out[0] = 0;
    int n = 0;
    for (int i = 0; i < t.nclass && n < cap; i++)
        n += snprintf(out + n, cap - n, "%s%sx%d", i ? " " : "", t.cls[i].code,
                      t.cls[i].num);
    if (!t.nclass) snprintf(out, cap, "no members yet");
}

int   g_ordPress = -1;
float g_ordPressY = 0.0f;
bool  g_ordDrag = false;

void edit_order_swap_adjacent(EditTeam* T, int i)
{
    /* swap orders i and i+1, keeping every Loop pointing at the same ORDER */
    const EditTeamMission tmp = T->mis[i];
    T->mis[i] = T->mis[i + 1];
    T->mis[i + 1] = tmp;
    for (int m = 0; m < T->nmission; m++) {
        if (T->mis[m].mission != 9) continue;
        if (T->mis[m].arg == i) T->mis[m].arg = i + 1;
        else if (T->mis[m].arg == i + 1) T->mis[m].arg = i;
    }
}

int   g_wireFrom = -1;
int   g_wireKind = WIRE_TEAM;
float g_wireX = 0.0f, g_wireY = 0.0f;

/* "I pressed ADD RULE and there's not a box for it." There was -- appended at the
   bottom of a list of nineteen, off screen. A new or picked rule now scrolls its card
   into view, about a third of the way down, which is where the eye looks first. */
void edit_scroll_to_rule(int i, int fbw, int fbh)
{
    EuiLayout L;
    eui_layout(fbw, fbh, &L);
    const float step = (74 + 10) * L.s;
    float want = 20 * L.s + (float)i * step - (L.barY - L.topH) * 0.3f;
    const float span = (float)g_triggers.size() * step;
    const float room = L.barY - L.topH - 40 * L.s;
    float mx2 = span - room;
    if (mx2 < 0) mx2 = 0;
    if (want > mx2) want = mx2;
    if (want < 0) want = 0;
    g_scriptScroll = want;
}

void eui_carrier_rect(const EuiLayout* L, int i, float* x, float* y,
                             float* w, float* h)
{
    const float S = L->s;
    *w = 210 * S;
    *h = 40 * S;
    *x = L->railW + 24 * S + 232 * S + 46 * S + 300 * S + 60 * S;
    *y = L->topH + 20 * S + i * (*h + 8 * S) - g_scriptScroll;
}

void eui_draw_teams(const EuiLayout* L, int fbw, int fbh, float t1)
{
    const float S = L->s;
    eui_script_dim(L);
    if (g_teams.empty()) {
        const char* a = "THIS MISSION HAS NO TEAMS YET";
        const char* b = "ADD TEAM, in the panel on the right";
        ef_text(L->railW + 30 * S, L->topH + 40 * S, a, EUI_TL(t1), EUI_RGB(EUI_DIM));
        ef_text(L->railW + 30 * S, L->topH + 40 * S + 22 * S, b, t1, EUI_RGB(EUI_FAINT));
        return;
    }

    for (size_t i = 0; i < g_teams.size(); i++) {
        const EditTeam& t = g_teams[i];
        float x, y, w, h;
        eui_team_card_rect(L, (int)i, &x, &y, &w, &h);
        if (y + h < L->topH) continue;
        if (y > (float)fbh) break;
        const bool on  = ((int)i == g_teamSel);
        const bool hot = (g_euiHotKind == EUI_TEAMCARD && g_euiHotArg == (int)i);
        eui_rect(x, y, w, h, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL, 0.96f);
        eui_frame(x, y, w, h, on ? EUI_GOLD : EUI_LINE, 1.0f);
        /* House colour on the spine: whose team this is, is the first thing you ask. */
        const unsigned spine = !strcasecmp(t.house, "GoodGuy") ? EUI_CYAN
                             : !strcasecmp(t.house, "BadGuy")  ? EUI_DANGER
                             : EUI_FAINT;
        eui_rect(x, y, 3 * S, h, spine, 1.0f);
        if (!eui_rename_draws(1, (int)i, x + 12 * S, y + 6 * S, t1))
            ef_text_fit(x + 12 * S, y + 6 * S, t.name, t1, 110 * S, EUI_RGB(EUI_GOLD));
        char roster[96];
        eui_team_roster(t, roster, sizeof roster);
        ef_text_fit(x + 12 * S, y + 22 * S, roster, EUI_TS(t1), w - 24 * S,
                    EUI_RGB(EUI_DIM));
        char meta[48];
        snprintf(meta, sizeof meta, "%d ORDERS", t.nmission);
        ef_text(x + w - ef_text_w(meta, EUI_TS(t1)) - 10 * S, y + 6 * S, meta,
                EUI_TS(t1), EUI_RGB(EUI_FAINT));
    }

    if (g_teamSel < 0 || g_teamSel >= (int)g_teams.size()) {
        float cx, cy, cw, ch;
        eui_team_order_rect(L, 0, &cx, &cy, &cw, &ch);
        ef_text(cx, cy + 6 * S, "PICK A TEAM TO SEE ITS ORDERS", EUI_TS(t1),
                EUI_RGB(EUI_FAINT));
        return;
    }
    const EditTeam& T = g_teams[g_teamSel];
    {
        float cx, cy, cw, ch;
        eui_team_order_rect(L, 0, &cx, &cy, &cw, &ch);
        char hd[64];
        snprintf(hd, sizeof hd, "%s ORDERS", T.name);
        ef_text(cx, cy - 16 * S, hd, EUI_TS(t1), EUI_RGB(EUI_FAINT));
    }
    if (!T.nmission) {
        float cx, cy, cw, ch;
        eui_team_order_rect(L, 0, &cx, &cy, &cw, &ch);
        eui_rect(cx, cy, cw, ch, EUI_PANEL, 0.9f);
        eui_frame(cx, cy, cw, ch, EUI_LINE, 1.0f);
        ef_text(cx + 10 * S, cy + ch * 0.5f - 3 * S,
                "NO ORDERS -- THIS TEAM DISBANDS AT ONCE", EUI_TS(t1),
                EUI_RGB(EUI_DANGER));
        return;
    }

    for (int i = 0; i < T.nmission; i++) {
        float x, y, w, h;
        eui_team_order_rect(L, i, &x, &y, &w, &h);
        const bool on  = (i == g_teamOrder);
        const bool hot = (g_euiHotKind == EUI_TEAMORDER && g_euiHotArg == i);
        /* The connector down from the previous order. */
        if (i) eui_rect(x + 16 * S, y - 8 * S, 2 * S, 8 * S, EUI_LINE, 1.0f);
        eui_rect(x, y, w, h, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL, 0.96f);
        eui_frame(x, y, w, h, on ? EUI_GOLD : EUI_LINE, 1.0f);

        const int m = T.mis[i].mission;
        const int a = T.mis[i].arg;
        char step[16];
        snprintf(step, sizeof step, "%d", i);
        ef_text(x + 8 * S, y + h * 0.5f - 3 * S, step, EUI_TS(t1), EUI_RGB(EUI_FAINT));

        char lbl[96];
        switch (TEAM_MIS_ARG[m]) {
        case 1:  snprintf(lbl, sizeof lbl, "%s waypoint %d", TEAM_MIS[m], a); break;
        case 2:  snprintf(lbl, sizeof lbl, "%s %d", TEAM_MIS[m], a); break;
        case 3:  snprintf(lbl, sizeof lbl, "%s back to %d", TEAM_MIS[m], a); break;
        case 4:  snprintf(lbl, sizeof lbl, "%s (raw target %d)", TEAM_MIS[m], a); break;
        /* An argument in six-second units is the format's nastiest trap, so it is
           spelled out in seconds rather than left as a bare number. */
        default: snprintf(lbl, sizeof lbl, "%s for %ds", TEAM_MIS[m], a * 6); break;
        }
        ef_text_fit(x + 26 * S, y + h * 0.5f - 3 * S, lbl, t1, w - 36 * S,
                EUI_RGB(m == 9 ? EUI_GREEN : EUI_INK));

        /* Unload double-books its argument as a timeout as well as a waypoint
           (team.cpp:464 and :594), which no amount of staring at the INI reveals. */
        if (m == 11) {
            char note[48];
            snprintf(note, sizeof note, "also %ds", a * 6);
            ef_text(x + w - ef_text_w(note, EUI_TS(t1)) - 8 * S, y + h * 0.5f - 3 * S,
                    note, EUI_TS(t1), EUI_RGB(EUI_FAINT));
        }

        /* The back-edge: Loop draws an actual line up the gutter to its target. */
        if (m == 9 && a >= 0 && a < T.nmission) {
            float tx, ty, tw, th;
            eui_team_order_rect(L, a, &tx, &ty, &tw, &th);
            const float gx = x - 14 * S;
            eui_rect(gx, ty + th * 0.5f, 14 * S, 2 * S, EUI_GREEN, 0.85f);
            eui_rect(gx, ty + th * 0.5f, 2 * S, (y + h * 0.5f) - (ty + th * 0.5f),
                     EUI_GREEN, 0.85f);
            eui_rect(gx, y + h * 0.5f, 14 * S, 2 * S, EUI_GREEN, 0.85f);
        }
    }
    /* THE CHAIN REACHES INTO THE WORLD: every order that goes to a waypoint draws a
       wire from its chip to the waypoint's actual cell, so the route a team will walk
       is visible as a route, not as a column of numbers. An unplaced waypoint draws a
       short red stub instead -- the team is being sent to nowhere and that should look
       broken, because it is. */
    for (int i = 0; i < T.nmission; i++) {
        const int k = T.mis[i].mission;
        if (TEAM_MIS_ARG[k] != 1) continue;
        const int a = T.mis[i].arg;
        float x, y, w, h;
        eui_team_order_rect(L, i, &x, &y, &w, &h);
        if (y + h < L->topH || y > L->barY) continue;
        const bool sel = (i == g_teamOrder);
        if (a >= 0 && a < EDIT_WAYPT_COUNT && g_waypoint[a] >= 0) {
            float sx, sy;
            const int wx = g_waypoint[a] % edit_ini_w(), wy = g_waypoint[a] / edit_ini_w();
            world_to_screen((float)wx + 0.5f, terrain_corner_y(wx, wy),
                            (float)wy + 0.5f, fbw, fbh, &sx, &sy);
            if (sx >= L->railW && sx <= (float)fbw && sy >= L->topH && sy <= L->barY) {
                eui_wire(x + w, y + h * 0.5f, sx, sy, EUI_CYAN,
                         sel ? 0.9f : 0.30f, S);
                eui_pin_dot(sx, sy, EUI_CYAN, S, sel);
            }
        } else {
            eui_wire(x + w, y + h * 0.5f, x + w + 40 * S, y + h * 0.5f, 0xff6a5a,
                     0.8f, S);
            ef_text(x + w + 46 * S, y + h * 0.5f - 3 * S, "nowhere", EUI_TS(t1),
                    EUI_RGB(EUI_DANGER));
        }
    }

    /* "+ ADD ORDER", where the next order will actually appear -- on the chain itself,
       not only as a row three screens to the right. */
    if (T.nmission < TEAM_MISSION_MAX) {
        float x, y, w, h;
        eui_team_order_rect(L, T.nmission, &x, &y, &w, &h);
        const bool hot = (g_euiHotKind == EUI_TEAMORDER && g_euiHotArg == T.nmission);
        eui_rect(x, y, w, h, hot ? EUI_PANEL3 : EUI_PANEL, 0.6f);
        eui_frame(x, y, w, h, hot ? EUI_GOLD : EUI_LINE, 0.7f);
        ef_text(x + 10 * S, y + h * 0.5f - 3 * S, "+ add order", t1,
                EUI_RGB(hot ? EUI_GOLD : EUI_FAINT));
        if (T.nmission && T.mis[T.nmission - 1].mission != 9)
            ef_text(x + w + 10 * S, y + h * 0.5f - 3 * S,
                    "list ends: the team disbands", EUI_TS(t1), EUI_RGB(EUI_FAINT));
    }
}

/* One clause as an English sentence. The raw form is "TYPE BadGuy HAND 1", which is
   precise and tells a person nothing. */
void enh_clause_human(const EnhClause& c, char* out, int cap)
{
    const char* not_ = c.negate ? "NOT " : "";
    /* "has 1 units or more" is the sort of thing that makes an interface feel unfinished,
       and every one of these thresholds can legitimately be 1. */
    const char* s1 = (c.num == 1) ? "" : "s";
    switch (c.kind) {
    case ENH_TIME:
        snprintf(out, cap, "%s%.1f minutes have passed", not_, c.num / 10.0f); break;
    case ENH_CREDITS:
        snprintf(out, cap, "%s%s has %d credit%s or more", not_, c.house, c.num, s1);
        break;
    case ENH_UNITS:
        snprintf(out, cap, "%s%s has %d unit%s or more", not_, c.house, c.num, s1);
        break;
    case ENH_BUILDINGS:
        snprintf(out, cap, "%s%s has %d building%s or more", not_, c.house, c.num, s1);
        break;
    case ENH_TYPE:
        snprintf(out, cap, "%s%s owns %d %s or more", not_, c.house, c.num, c.name); break;
    case ENH_ZONE:
        snprintf(out, cap, "%s%s has %d in the zone", not_, c.house, c.num); break;
    case ENH_COUNTER:
        snprintf(out, cap, "%scounter %s has reached %d", not_, c.name, c.num); break;
    case ENH_FIRED:
        snprintf(out, cap, "%srule %s has already fired", not_, c.name); break;
    default: snprintf(out, cap, "%s?", not_); break;
    }
}

void eui_draw_enh(const EuiLayout* L, int fbw, int fbh, float t1)
{
    const float S = L->s;
    eui_script_dim(L);
    if (g_enh.empty()) {
        const char* a = "NO ENHANCED RULES ON THIS MAP";
        const char* b = "ADD RULE, in the panel on the right";
        const char* c = "these are conditions the 1995 engine cannot express, so a map";
        const char* d = "that uses them is tagged and will only run in OpenCNC3D.";
        ef_text(L->railW + 30 * S, L->topH + 40 * S, a, EUI_TL(t1), EUI_RGB(EUI_DIM));
        ef_text(L->railW + 30 * S, L->topH + 40 * S + 22 * S, b, t1, EUI_RGB(EUI_FAINT));
        ef_text(L->railW + 30 * S, L->topH + 40 * S + 48 * S, c, EUI_TS(t1),
                EUI_RGB(EUI_FAINT));
        ef_text(L->railW + 30 * S, L->topH + 40 * S + 62 * S, d, EUI_TS(t1),
                EUI_RGB(EUI_FAINT));
        return;
    }

    for (size_t i = 0; i < g_enh.size(); i++) {
        const EnhRule& r = g_enh[i];
        float x, y, w, h;
        eui_enh_card_rect(L, (int)i, &x, &y, &w, &h);
        if (y + h < L->topH) continue;
        if (y > (float)fbh) break;
        const bool on  = ((int)i == g_enhSel);
        const bool hot = (g_euiHotKind == EUI_ENHCARD && g_euiHotArg == (int)i);
        eui_rect(x, y, w, h, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL, 0.96f);
        eui_frame(x, y, w, h, on ? EUI_GOLD : EUI_LINE, 1.0f);
        eui_rect(x, y, 3 * S, h, EUI_GREEN, 1.0f);
        if (!eui_rename_draws(2, (int)i, x + 12 * S, y + 6 * S, t1))
            ef_text_fit(x + 12 * S, y + 6 * S, r.name, t1, 130 * S, EUI_RGB(EUI_GOLD));
        char sub[96];
        snprintf(sub, sizeof sub, "%s of %d  ->  %s", r.all ? "ALL" : "ANY", r.nclause,
                 r.carrier[0] ? r.carrier : "no carrier");
        ef_text_fit(x + 12 * S, y + 22 * S, sub, EUI_TS(t1), w - 24 * S,
                EUI_RGB(r.carrier[0] ? EUI_DIM : EUI_DANGER));
        if (!r.repeat) {
            const char* m = "ONCE";
            ef_text(x + w - ef_text_w(m, EUI_TS(t1)) - 10 * S, y + 6 * S, m, EUI_TS(t1),
                    EUI_RGB(EUI_FAINT));
        }
        /* Enhanced needs no inference: the evaluator is ours and recorded the tick. It
           is read out of the trace's own map, because coming back to the editor re-reads
           the mission and resets every rule's runtime state. */
        if (g_traceRan) {
            std::map<std::string, int>::const_iterator ti =
                g_traceEnhFired.find(r.name);
            const int tf = (ti == g_traceEnhFired.end()) ? -1 : ti->second;
            char badge[48];
            if (tf >= 0) snprintf(badge, sizeof badge, "FIRED %.1f min", tf / 900.0f);
            else         snprintf(badge, sizeof badge, "NEVER FIRED");
            ef_text(x + w - ef_text_w(badge, EUI_TS(t1)) - 10 * S, y + h - 14 * S,
                    badge, EUI_TS(t1), EUI_RGB(tf >= 0 ? EUI_GREEN : EUI_DANGER));
        }
    }

    if (g_enhSel < 0 || g_enhSel >= (int)g_enh.size()) {
        float cx, cy, cw, ch;
        eui_enh_clause_rect(L, 0, &cx, &cy, &cw, &ch);
        ef_text(cx, cy, "PICK A RULE TO SEE ITS CONDITIONS", EUI_TS(t1),
                EUI_RGB(EUI_FAINT));
        return;
    }
    const EnhRule& R = g_enh[g_enhSel];
    {
        float cx, cy, cw, ch;
        eui_enh_clause_rect(L, 0, &cx, &cy, &cw, &ch);
        char hd[96];
        snprintf(hd, sizeof hd, "%s FIRES WHEN %s OF THESE HOLD", R.name,
                 R.all ? "ALL" : "ANY");
        ef_text_fit(cx, cy - 18 * S, hd, EUI_TS(t1), 320 * S, EUI_RGB(EUI_FAINT));
    }
    for (int i = 0; i < R.nclause; i++) {
        float x, y, w, h;
        eui_enh_clause_rect(L, i, &x, &y, &w, &h);
        const bool on  = (i == g_enhClause);
        const bool hot = (g_euiHotKind == EUI_ENHCLAUSE && g_euiHotArg == i);
        /* The spine: one continuous line down the left of the whole set, which is what
           makes ALL and ANY a shape rather than a word. */
        if (i) eui_rect(x - 12 * S, y - 6 * S, 2 * S, 6 * S + h * 0.5f,
                        R.all ? EUI_CYAN : EUI_GOLD, 0.8f);
        eui_rect(x - 12 * S, y + h * 0.5f, 12 * S, 2 * S,
                 R.all ? EUI_CYAN : EUI_GOLD, 0.8f);
        eui_rect(x, y, w, h, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL, 0.96f);
        eui_frame(x, y, w, h, on ? EUI_GOLD : EUI_LINE, 1.0f);
        if (R.clause[i].negate) eui_rect(x, y, 3 * S, h, EUI_DANGER, 1.0f);
        char human[128];
        enh_clause_human(R.clause[i], human, sizeof human);
        ef_text_fit(x + 10 * S, y + h * 0.5f - 3 * S, human, EUI_TS(t1), w - 20 * S,
                    EUI_RGB(EUI_INK));
        if (R.clause[i].kind == ENH_ZONE) {
            char z[32];
            snprintf(z, sizeof z, "%d cells", enh_zone_cells(g_enhSel));
            ef_text(x + w + 22 * S, y + h * 0.5f - 3 * S, z, EUI_TS(t1),
                    EUI_RGB(enh_zone_cells(g_enhSel) ? EUI_GREEN : EUI_DANGER));
            /* and a pin: drag it onto the ground to draw the region */
            eui_pin_dot(x + w, y + h * 0.5f, EUI_GREEN, S,
                        enh_zone_cells(g_enhSel) > 0);
        }
    }
    /* The terminal: what actually happens, and whose code runs it. */
    {
        float x, y, w, h;
        eui_enh_clause_rect(L, R.nclause > 0 ? R.nclause : 0, &x, &y, &w, &h);
        y += 10 * S;
        h = 40 * S;
        eui_rect(x, y, w, h, EUI_PANEL2, 0.96f);
        eui_frame(x, y, w, h, R.carrier[0] ? EUI_GREEN : EUI_DANGER, 1.0f);
        char l1[96], l2[128];
        const int ci = edit_trigger_by_name(R.carrier);
        if (ci >= 0) {
            snprintf(l1, sizeof l1, "THEN %s", TRIG_ACTION_HUMAN[g_triggers[ci].action]);
            snprintf(l2, sizeof l2, "the engine's own action, via carrier %s", R.carrier);
        } else if (R.carrier[0]) {
            snprintf(l1, sizeof l1, "THEN ???");
            snprintf(l2, sizeof l2, "carrier %s is not in this mission", R.carrier);
        } else {
            snprintf(l1, sizeof l1, "THEN nothing happens");
            snprintf(l2, sizeof l2, "this rule has no carrier; set one in the panel");
        }
        ef_text_fit(x + 10 * S, y + 6 * S, l1, t1, w - 20 * S, EUI_RGB(EUI_GOLD));
        const bool okAction = ci >= 0 && g_triggers[ci].action != 16 &&
                              g_triggers[ci].action != 17;
        ef_text_fit(x + 10 * S, y + 22 * S, l2, EUI_TS(t1), w - 20 * S,
                EUI_RGB(R.carrier[0] && okAction ? EUI_FAINT : EUI_DANGER));
        for (int e = 0; e < R.neffect; e++) {
            char ef[96];
            snprintf(ef, sizeof ef, "and %s counter %s to %d",
                     R.effect[e].kind == ENH_SET ? "set" : "add", R.effect[e].name,
                     R.effect[e].num);
            ef_text_fit(x + 10 * S, y + h + 6 * S + e * 14 * S, ef, EUI_TS(t1),
                        w - 20 * S, EUI_RGB(EUI_CYAN));
        }
    }

    /* ---- THE CARRIERS COLUMN --------------------------------------------------------
       The engine's own actions, one box per carrier, the same shape the RULES view
       gives its teams. A wire from each Enhanced rule to the carrier it fires; drag a
       rule's carrier pin onto a box to rewire it, onto nothing to be offered the list.
       An unclaimed carrier draws hollow -- it is a trigger nothing can ever spring. */
    {
        int carriers[64];
        const int nc = enh_carrier_list(carriers, 64);
        if (nc) {
            float hx, hy, hw, hh;
            eui_carrier_rect(L, 0, &hx, &hy, &hw, &hh);
            ef_text(hx, hy - 16 * S, "CARRIERS -- the engine's actions", EUI_TS(t1),
                    EUI_RGB(EUI_FAINT));
        }
        for (int c = 0; c < nc; c++) {
            const EditTrigger& t = g_triggers[carriers[c]];
            float bx, by, bw, bh;
            eui_carrier_rect(L, c, &bx, &by, &bw, &bh);
            if (by + bh < L->topH || by > (float)fbh) continue;
            bool claimed = false;
            for (size_t r = 0; r < g_enh.size() && !claimed; r++)
                if (!strcasecmp(g_enh[r].carrier, t.name)) claimed = true;
            const bool hot = (g_euiHotKind == EUI_CARRIERBOX && g_euiHotArg == c);
            eui_rect(bx, by, bw, bh, hot ? EUI_PANEL3 : EUI_PANEL, claimed ? 0.96f : 0.5f);
            eui_frame(bx, by, bw, bh, claimed ? EUI_LINE : EUI_DANGER, 1.0f);
            eui_rect(bx, by, 3 * S, bh, EUI_GREEN, 1.0f);
            ef_text_fit(bx + 12 * S, by + 5 * S, t.name, t1, bw - 24 * S,
                        EUI_RGB(EUI_GOLD));
            ef_text_fit(bx + 12 * S, by + 21 * S,
                        claimed ? TRIG_ACTION_HUMAN[t.action]
                                : "no rule fires this carrier",
                        EUI_TS(t1), bw - 24 * S,
                        EUI_RGB(claimed ? EUI_DIM : EUI_DANGER));
            eui_pin_dot(bx, by + bh * 0.5f, claimed ? EUI_GOLD : EUI_FAINT, S, claimed);
        }

        /* Wires and carrier pins on the rule cards. */
        for (size_t r = 0; r < g_enh.size(); r++) {
            float cx, cy, cw, ch;
            eui_enh_card_rect(L, (int)r, &cx, &cy, &cw, &ch);
            if (cy + ch < L->topH || cy > (float)fbh) continue;
            const int ci = edit_trigger_by_name(g_enh[r].carrier);
            const bool live = ci >= 0 && g_triggers[ci].event == 0;
            eui_pin_dot(cx + cw, cy + ch * 0.5f, live ? EUI_GOLD : EUI_DANGER, S, live);
            if (!live) continue;
            for (int c = 0; c < nc; c++)
                if (carriers[c] == ci) {
                    float bx, by, bw, bh;
                    eui_carrier_rect(L, c, &bx, &by, &bw, &bh);
                    const bool lit = ((int)r == g_enhSel);
                    eui_wire(cx + cw, cy + ch * 0.5f, bx, by + bh * 0.5f,
                             lit ? EUI_GOLD : EUI_CYAN, lit ? 0.95f : 0.40f, S);
                    break;
                }
        }

        /* A zone wire out of a clause card, heading for the ground. */
        if (g_wireFrom >= 0 && g_wireKind == WIRE_ENHZONE &&
            g_enhSel >= 0 && g_enhSel < (int)g_enh.size() &&
            g_wireFrom < g_enh[g_enhSel].nclause) {
            float zx2, zy2, zw2, zh2;
            eui_enh_clause_rect(L, g_wireFrom, &zx2, &zy2, &zw2, &zh2);
            eui_wire(zx2 + zw2, zy2 + zh2 * 0.5f, g_wireX, g_wireY, EUI_GREEN, 0.95f, S);
            eui_pin_dot(g_wireX, g_wireY, EUI_GREEN, S, true);
            ef_text(g_wireX + 14 * S, g_wireY - 4 * S,
                    "drop on the ground to start the region", t1, EUI_RGB(EUI_GREEN));
        }

        /* The live drag, when a carrier wire is out. */
        if (g_wireFrom >= 0 && g_wireKind == WIRE_CARRIER &&
            g_wireFrom < (int)g_enh.size()) {
            float cx, cy, cw, ch;
            eui_enh_card_rect(L, g_wireFrom, &cx, &cy, &cw, &ch);
            eui_wire(cx + cw, cy + ch * 0.5f, g_wireX, g_wireY, EUI_GOLD, 0.95f, S);
            eui_pin_dot(g_wireX, g_wireY, EUI_GOLD, S, true);
            ef_text(g_wireX + 14 * S, g_wireY - 4 * S,
                    "drop on a carrier, or on nothing to choose", t1, EUI_RGB(EUI_GOLD));
        }
    }
}

/* The team column, to the right of the rules, with the wire gutter between them. */
void eui_wire_team_rect(const EuiLayout* L, int i, float* x, float* y,
                               float* w, float* h)
{
    const float S = L->s;
    *w = 190 * S;
    *h = 40 * S;
    *x = L->railW + 24 * S + 300 * S + 110 * S;
    *y = L->topH + 20 * S + i * (*h + 8 * S) - g_scriptScroll;
}

/* A Blueprints curve: horizontal tangents at both ends, so it leaves the pin sideways
   and arrives sideways however the two boxes are stacked. Drawn as a strip because this
   renderer has no curves and the Voodoo path would not want them anyway. */
void eui_wire(float x0, float y0, float x1, float y1, unsigned col, float a,
                     float S)
{
    const float reach = 60.0f * S + fabsf(x1 - x0) * 0.35f;
    const float cx0 = x0 + reach, cx1 = x1 - reach;
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(S > 1.5f ? 3.0f : 2.0f);
    glColor4f(EUI_RGB(col), a);
    glBegin(GL_LINE_STRIP);
    for (int k = 0; k <= 24; k++) {
        const float t = (float)k / 24.0f, u = 1.0f - t;
        const float bx = u*u*u * x0 + 3*u*u*t * cx0 + 3*u*t*t * cx1 + t*t*t * x1;
        const float by = u*u*u * y0 + 3*u*u*t * y0  + 3*u*t*t * y1  + t*t*t * y1;
        glVertex2f(bx, by);
    }
    glEnd();
    glLineWidth(1.0f);
    glDisable(GL_BLEND);
}

void eui_draw_script(const EuiLayout* L, int fbw, int fbh, float t1)
{
    const float S = L->s;
    /* The map is still behind -- you are editing THIS mission's rules and seeing it is
       useful -- but it is dropped well back so the rules are what you read. */
    eui_script_dim(L);
    if (g_triggers.empty()) {
        const char* a = "THIS MISSION HAS NO TRIGGERS YET";
        const char* b = "ADD RULE, in the panel on the right";
        ef_text(L->railW + 30 * S, L->topH + 40 * S, a, EUI_TL(t1), EUI_RGB(EUI_DIM));
        ef_text(L->railW + 30 * S, L->topH + 40 * S + 22 * S, b, t1, EUI_RGB(EUI_FAINT));
        return;
    }
    for (size_t i = 0; i < g_triggers.size(); i++) {
        const EditTrigger& t = g_triggers[i];
        float x, y, w, h;
        eui_script_node_rect(L, (int)i, &x, &y, &w, &h);
        if (y + h < L->topH) continue;
        if (y > (float)fbh) break;

        const bool on  = ((int)i == g_trigSel);
        const bool hot = (g_euiHotKind == EUI_SCRIPTNODE && g_euiHotArg == (int)i);
        eui_rect(x, y, w, h, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL, 0.96f);
        eui_frame(x, y, w, h, on ? EUI_GOLD : EUI_LINE, 1.0f);
        /* A coloured spine per action family, so a wall of rules is scannable. */
        const unsigned spine = (t.action == 1) ? EUI_GREEN            /* win     */
                             : (t.action == 2) ? EUI_DANGER           /* lose    */
                             : (t.action == 4 || t.action == 7) ? EUI_GOLD
                             : EUI_CYAN;
        eui_rect(x, y, 3 * S, h, spine, 1.0f);

        if (!eui_rename_draws(0, (int)i, x + 12 * S, y + 6 * S, t1))
            ef_text_fit(x + 12 * S, y + 6 * S, t.name, t1, 60 * S, EUI_RGB(EUI_GOLD));

        char when[160];
        if (t.event == 11)      /* Time is in tenths of a minute */
            snprintf(when, sizeof when, "WHEN %s %.1f min",
                     TRIG_EVENT_HUMAN[t.event], t.data / 10.0f);
        else if (trig_event_has_data(t.event))
            snprintf(when, sizeof when, "WHEN %s %d", TRIG_EVENT_HUMAN[t.event], t.data);
        else
            snprintf(when, sizeof when, "WHEN %s", TRIG_EVENT_HUMAN[t.event]);
        ef_text_fit(x + 12 * S, y + 22 * S, when, t1, w - 24 * S, EUI_RGB(EUI_INK));

        char then[160];
        if (trig_action_has_team(t.action) && t.team[0] && strcasecmp(t.team, "None"))
            snprintf(then, sizeof then, "THEN %s  %s", TRIG_ACTION_HUMAN[t.action], t.team);
        else
            snprintf(then, sizeof then, "THEN %s", TRIG_ACTION_HUMAN[t.action]);
        ef_text_fit(x + 12 * S, y + 38 * S, then, t1, w - 24 * S, EUI_RGB(EUI_DIM));

        /* House and persistence, right-aligned: both change what the rule means and
           neither is visible from the sentence. */
        char meta[64];
        static const char* PER[3] = { "once", "all-tagged", "always" };
        snprintf(meta, sizeof meta, "%s  %s",
                 t.house[0] ? t.house : "None",
                 PER[t.persist < 0 || t.persist > 2 ? 0 : t.persist]);
        ef_text(x + w - ef_text_w(meta, EUI_TS(t1)) - 10 * S, y + 6 * S, meta,
                EUI_TS(t1), EUI_RGB(EUI_FAINT));

        /* WHAT THIS RULE IS STILL MISSING, on the card itself.
         *
         * A Player Enters rule needs a REGION and a house to enter it; an object-routed
         * one needs something TAGGED. Both lived only on rows that scroll off the bottom
         * of a short panel, so a rule could sit here looking finished while being unable
         * to fire -- which is exactly what happened: "I created a rule, when something
         * enters a zone. But how do I drag and show the zone?" */
        {
            const int zc = edit_zone_cells((int)i);
            const int tc = edit_tagged_count((int)i);
            const bool housed = t.house[0] && strcasecmp(t.house, "None");
            char need[96];
            unsigned ncol = EUI_FAINT;
            need[0] = 0;
            if (t.event == 1) {
                if (!zc && !tc) { snprintf(need, sizeof need,
                                  "NEEDS A REGION -- turn on WHERE and drag on the map");
                                  ncol = EUI_DANGER; }
                else if (!housed) { snprintf(need, sizeof need,
                                    "%d cells, but NOBODY enters them -- set WHO ENTERS",
                                    zc); ncol = EUI_DANGER; }
                else { snprintf(need, sizeof need, "%d cells, entered by %s", zc, t.house);
                       ncol = EUI_GREEN; }
            } else if (trig_event_reads_tag(t.event)) {
                if (!tc && !(t.event == 3 && housed)) {
                    snprintf(need, sizeof need, "NEEDS AN OBJECT -- tag what it watches");
                    ncol = EUI_DANGER;
                } else if (tc) {
                    snprintf(need, sizeof need, "watching %d object%s", tc,
                             tc == 1 ? "" : "s");
                    ncol = EUI_GREEN;
                }
            } else if (zc) {
                snprintf(need, sizeof need, "%d zone cells this event ignores", zc);
                ncol = EUI_DANGER;
            }
            if (need[0])
                ef_text_fit(x + 12 * S, y + 54 * S, need, EUI_TS(t1), w - 24 * S,
                            EUI_RGB(ncol));
        }

        /* The trace verdict, if one has been run. A persistent trigger never leaves the
           game, so there is no signal for it and it gets no badge rather than a wrong
           one. */
        const int tf = edit_trace_of(t.name);
        if (tf != -2 && t.persist != 2) {
            char badge[48];
            if (tf >= 0) snprintf(badge, sizeof badge, "FIRED %.1f min", tf / 900.0f);
            else         snprintf(badge, sizeof badge, "NEVER FIRED");
            ef_text(x + w - ef_text_w(badge, EUI_TS(t1)) - 10 * S, y + h - 14 * S,
                    badge, EUI_TS(t1), EUI_RGB(tf >= 0 ? EUI_GREEN : EUI_DANGER));
        }
    }
    /* ---- THE TEAM COLUMN, and the wires into it -------------------------------------
       Drawn after the rule cards so the wires lie over the gutter rather than under the
       boxes they join. */
    for (size_t k = 0; k < g_teams.size(); k++) {
        float tx, ty, tw, th;
        eui_wire_team_rect(L, (int)k, &tx, &ty, &tw, &th);
        if (ty + th < L->topH) continue;
        if (ty > (float)fbh) break;
        const bool on  = ((int)k == g_teamSel);
        const bool hot = (g_euiHotKind == EUI_WIRETEAM && g_euiHotArg == (int)k);
        /* A team nothing names is drawn hollow: it exists in the file and no rule calls
           it up, which is a thing you want to see at a glance in a graph. */
        /* "Nothing calls this team" is only alarming if nothing CAN. The AI raises a
           team on its own whenever its cap is positive, and an autocreate team is meant
           to arrive without any rule naming it -- SCG09EA's eight AUTOn teams are all
           like that. Flagging those red would paint most of the campaign's teams as
           broken, which is the same false alarm the mission check had to have taken out
           of it. */
        int users = 0;
        for (size_t r = 0; r < g_triggers.size(); r++)
            if (trig_action_has_team(g_triggers[r].action) &&
                !strcasecmp(g_triggers[r].team, g_teams[k].name)) users++;
        const bool reachable = users || g_teams[k].autocreate || g_teams[k].maxallowed > 0;
        eui_rect(tx, ty, tw, th, on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL,
                 reachable ? 0.96f : 0.55f);
        eui_frame(tx, ty, tw, th, on ? EUI_GOLD : reachable ? EUI_LINE : EUI_DANGER,
                  1.0f);
        const unsigned spine = !strcasecmp(g_teams[k].house, "GoodGuy") ? EUI_CYAN
                             : !strcasecmp(g_teams[k].house, "BadGuy")  ? EUI_DANGER
                             : EUI_FAINT;
        eui_rect(tx, ty, 3 * S, th, spine, 1.0f);
        ef_text_fit(tx + 12 * S, ty + 5 * S, g_teams[k].name, t1, tw - 24 * S,
                    EUI_RGB(EUI_GOLD));
        char roster[96];
        eui_team_roster(g_teams[k], roster, sizeof roster);
        ef_text_fit(tx + 12 * S, ty + 21 * S,
                    reachable ? roster : "no rule calls this, and the AI cannot either",
                    EUI_TS(t1), tw - 24 * S, EUI_RGB(reachable ? EUI_DIM : EUI_DANGER));
        float px, py;
        eui_team_pin(L, (int)k, &px, &py);
        eui_pin_dot(px, py, users ? EUI_GOLD : EUI_FAINT, S, users != 0);
    }

    /* World pins on the right edge, under the team pin: WATCH (what objects it is
       attached to) and ZONE (where its region is). Drag one onto the map. */
    for (size_t i = 0; i < g_triggers.size(); i++) {
        const EditTrigger& t = g_triggers[i];
        float px, py;
        if (t.event == 1) {
            eui_zone_pin(L, (int)i, &px, &py);
            if (py >= L->topH && py <= L->barY)
                eui_pin_dot(px, py, EUI_GREEN, S, edit_zone_cells((int)i) > 0);
        }
        if (trig_event_reads_tag(t.event)) {
            eui_watch_pin(L, (int)i, &px, &py);
            if (py >= L->topH && py <= L->barY)
                eui_pin_dot(px, py, 0xff6a5a, S, edit_tagged_count((int)i) > 0);
        }
    }

    /* THE SCRIPT REACHES INTO THE WORLD, visibly. For the selected rule, a wire runs
       from its card to every object it watches and to the middle of its region --
       projected with the same world_to_screen the objects were drawn with, so the line
       ends exactly on the thing. This is the answer to "how do I pick WHICH guard
       tower": the wires show which ones are picked, and dragging the pin picks more. */
    if (g_trigSel >= 0 && g_trigSel < (int)g_triggers.size()) {
        const EditTrigger& t = g_triggers[g_trigSel];
        if (trig_event_reads_tag(t.event)) {
            float px, py;
            eui_watch_pin(L, g_trigSel, &px, &py);
            for (size_t o = 0; o < g_objects.size(); o++) {
                const char* tr = edit_trigger_for(g_objects[o]);
                if (!tr || strcasecmp(tr, t.name)) continue;
                float sx, sy;
                world_to_screen(g_objects[o].wx, terrain_corner_y(g_objects[o].cx,
                                g_objects[o].cy), g_objects[o].wz, fbw, fbh, &sx, &sy);
                if (sx < L->railW || sx > (float)fbw || sy < L->topH || sy > L->barY)
                    continue;
                eui_wire(px, py, sx, sy, 0xff6a5a, 0.75f, S);
                eui_pin_dot(sx, sy, 0xff6a5a, S, true);
            }
        }
        if (t.event == 1 && edit_zone_cells(g_trigSel) > 0) {
            double zx = 0, zy = 0;
            int zn = 0;
            for (int c = 0; c < edit_ini_cells(); c++)
                if (g_cellTrig[c] == g_trigSel) { zx += c % edit_ini_w();
                                                  zy += c / edit_ini_w(); zn++; }
            if (zn) {
                float px, py, sx, sy;
                eui_zone_pin(L, g_trigSel, &px, &py);
                const float wx = (float)(zx / zn) + 0.5f, wz = (float)(zy / zn) + 0.5f;
                world_to_screen(wx, terrain_corner_y((int)wx, (int)wz), wz,
                                fbw, fbh, &sx, &sy);
                if (sx >= L->railW && sx <= (float)fbw && sy >= L->topH && sy <= L->barY) {
                    eui_wire(px, py, sx, sy, EUI_GREEN, 0.75f, S);
                    eui_pin_dot(sx, sy, EUI_GREEN, S, true);
                }
            }
        }
    }

    /* The wires themselves, plus an output pin on every rule that can carry a team. */
    for (size_t i = 0; i < g_triggers.size(); i++) {
        const EditTrigger& t = g_triggers[i];
        if (!trig_action_has_team(t.action)) continue;   /* no pin: no link possible */
        float px, py;
        eui_rule_pin(L, (int)i, &px, &py);
        if (py < L->topH - 40 * S || py > L->barY + 40 * S) continue;
        const int tk = edit_team_by_name(t.team);
        const bool live = (tk >= 0);
        eui_pin_dot(px, py, live ? EUI_GOLD : EUI_DANGER, S, live);
        if (!live) continue;
        float qx, qy;
        eui_team_pin(L, tk, &qx, &qy);
        const bool lit = ((int)i == g_trigSel) || (tk == g_teamSel);
        eui_wire(px, py, qx, qy, lit ? EUI_GOLD : EUI_CYAN, lit ? 0.95f : 0.40f, S);
    }

    /* The legend, once, where the eye already is: what each pin colour is FOR. */
    if (g_wireFrom < 0) {
        float lx = L->railW + 24 * S + 310 * S;
        const float ly = L->topH + 4 * S;
        eui_pin_dot(lx, ly + 5 * S, EUI_GOLD, S * 0.7f, true);
        lx = ef_text(lx + 10 * S, ly, "team", EUI_TS(t1), EUI_RGB(EUI_FAINT)) + 14 * S;
        eui_pin_dot(lx, ly + 5 * S, 0xff6a5a, S * 0.7f, true);
        lx = ef_text(lx + 10 * S, ly, "watch an object", EUI_TS(t1),
                     EUI_RGB(EUI_FAINT)) + 14 * S;
        eui_pin_dot(lx, ly + 5 * S, EUI_GREEN, S * 0.7f, true);
        ef_text(lx + 10 * S, ly, "region on the map -- drag a pin", EUI_TS(t1),
                EUI_RGB(EUI_FAINT));
    }

    /* And the one being dragged, following the pointer, in its own colour so what it
       will do on release is never a mystery: gold plugs a team, red picks objects,
       green marks ground. */
    if (g_wireFrom >= 0 && g_wireFrom < (int)g_triggers.size()) {
        float px, py;
        unsigned col = EUI_GOLD;
        if (g_wireKind == WIRE_WATCH) { eui_watch_pin(L, g_wireFrom, &px, &py); col = 0xff6a5a; }
        else if (g_wireKind == WIRE_ZONE) { eui_zone_pin(L, g_wireFrom, &px, &py); col = EUI_GREEN; }
        else eui_rule_pin(L, g_wireFrom, &px, &py);
        eui_wire(px, py, g_wireX, g_wireY, col, 0.95f, S);
        eui_pin_dot(g_wireX, g_wireY, col, S, true);
        const char* hint = g_wireKind == WIRE_WATCH ? "drop on an object to watch it"
                         : g_wireKind == WIRE_ZONE  ? "drop on the ground to start the region"
                         : "drop on a team, or on nothing to choose";
        ef_text(g_wireX + 14 * S, g_wireY - 4 * S, hint, t1, EUI_RGB(col));
    }

}

float eui_script_row_h(const EuiLayout* L, int rows)
{
    const float S = L->s;
    const float avail = eui_script_rows_bottom(L) - 8 * S - L->catY;
    if (rows < 1) rows = 1;
    float h = avail / rows - 4 * S;
    if (h > 26 * S) h = 26 * S;
    if (h < 17 * S) h = 17 * S;
    return h;
}

int eui_script_rows_fit(const EuiLayout* L)
{
    const float S = L->s;
    const int want = eui_script_rows_want();
    const float h = eui_script_row_h(L, want), step = h + 4 * S;
    int n = (int)((eui_script_rows_bottom(L) - 8 * S - L->catY) / step);
    if (n > want) n = want;
    if (n < 2) n = 2;                 /* ADD and DELETE are never dropped */
    return n;
}

int g_scriptRowOff = 0;

/* Absolute row index in, screen rectangle out. A row above the window or below it
   simply lands outside catY..lintY, which the draw and the hit test both check. */
void eui_script_row_rect(const EuiLayout* L, int row, float* x, float* y,
                                float* w, float* h)
{
    const float S = L->s, pad = EUI_PAD * S;
    *x = L->sideX + pad;
    *w = L->sideW - pad * 2;
    *h = eui_script_row_h(L, eui_script_rows_want());
    *y = L->catY + (row - g_scriptRowOff) * (*h + 4 * S);
}

const EuiTeamFlag EUI_TEAM_FLAGS[5] = {
    { "AUTO",  &EditTeam::autocreate,
      "only builds and spawns once the house is alerted" },
    { "PRE",   &EditTeam::prebuilt,
      "stockpile its members even with no team active" },
    { "REINF", &EditTeam::reinforcable,
      "off: fights to the death, never tops up" },
    { "ROUND", &EditTeam::roundabout,
      "route around danger rather than through it" },
    { "SUIC",  &EditTeam::suicide,
      "ignore incoming fire, never retarget" },
};

void eui_team_flag_rect(const EuiLayout* L, float rx, float ry, float rw,
                               float rh, int i, float* x, float* y, float* w, float* h)
{
    const float S = L->s;
    /* Right margin, and a wider label gutter: the labels are full size now, and the
       last chip used to sit exactly on the panel's edge with its text clipped. */
    const float pad = 10 * S;
    const float cw = (rw - 74 * S - pad - 4 * S * 4) / 5.0f;
    *w = cw; *h = rh - 8 * S;
    *x = rx + 74 * S + i * (cw + 4 * S);
    *y = ry + 4 * S;
    (void)S;
}

/* The member slots, as chips on their own row: click one to work on it, click the
   trailing + to add another. A team may hold five distinct classes and no more
   (MAX_TEAM_CLASSCOUNT); the engine silently drops the sixth rather than complaining,
   which is exactly the kind of quiet loss an editor should make impossible. */
/* The condition chips: eight slots, so they are narrower than the team's five. */
void eui_enh_chip_rect(const EuiLayout* L, float rx, float ry, float rw,
                              float rh, int i, float* x, float* y, float* w, float* h)
{
    const float S = L->s;
    const float pad = 10 * S;
    const float cw = (rw - 118 * S - pad - 3 * S * (ENH_CLAUSE_MAX - 1))
                   / (float)ENH_CLAUSE_MAX;
    *w = cw; *h = rh - 8 * S;
    *x = rx + 118 * S + i * (cw + 3 * S);
    *y = ry + 4 * S;
}

void eui_team_slot_rect(const EuiLayout* L, float rx, float ry, float rw,
                               float rh, int i, float* x, float* y, float* w, float* h)
{
    const float S = L->s;
    const float pad = 10 * S;
    const float cw = (rw - 96 * S - pad - 4 * S * 4) / 5.0f;
    *w = cw; *h = rh - 8 * S;
    *x = rx + 96 * S + i * (cw + 4 * S);
    *y = ry + 4 * S;
}

void eui_draw_script_panel(const EuiLayout* L, float t1)
{
    const float S = L->s, pad = EUI_PAD * S;
    static const char* RULE_ROW[EUI_RULE_ROWS] = {
        "ADD RULE", "DELETE RULE", "EVENT", "ACTION", "PARAMETER", "HOUSE",
        "TEAM", "REPEATS", "PAINT ZONE", "BRUSH", "TAG OBJECTS"
    };
    static const char* ENH_ROW[EUI_ENH_ROWS] = {
        "ADD RULE", "DELETE RULE", "CARRIER", "COMBINE", "CONDITIONS", "CONDITION",
        "INVERT", "HOUSE", "NAME", "NUMBER", "DROP CONDITION", "COUNTER EFFECT",
        "PAINT ZONE", "REPEATS"
    };
    static const char* TEAM_ROW[EUI_TEAM_ROWS] = {
        "ADD TEAM", "DELETE TEAM", "HOUSE", "MEMBERS", "TYPE", "HOW MANY",
        "DROP MEMBER", "ADD ORDER", "ORDER", "ARGUMENT", "DROP ORDER",
        "PRIORITY", "MAX AT ONCE", "FLAGS"
    };

    /* The view switch, in the strip the house chips use in OBJECTS mode. */
    {
        static const char* V[3] = { "RULES", "TEAMS", "ENHANCED" };
        const float w = (L->sideW - pad * 2 - 4 * S * 2) / 3.0f;
        for (int i = 0; i < 3; i++) {
            const float x = L->sideX + pad + i * (w + 4 * S);
            const bool on  = (i == g_scriptView);
            const bool hot = (g_euiHotKind == EUI_SCRIPTVIEW && g_euiHotArg == i);
            eui_panel(x, L->ownerY, w, L->ownerH,
                      on ? EUI_PANEL3 : hot ? EUI_PANEL2 : EUI_PANEL);
            eui_rect(x, L->ownerY, w, 3 * S, on ? EUI_GOLD : EUI_LINE, on ? 1.0f : 0.3f);
            const float tw = ef_text_w(V[i], t1);
            ef_text(x + (w - tw) * 0.5f, L->ownerY + L->ownerH * 0.5f - 3 * S, V[i], t1,
                    EUI_RGB(on ? EUI_GOLD : EUI_FAINT));
        }
    }

    const bool teams = (g_scriptView == 1);
    const bool enh   = (g_scriptView == 2);
    const bool have  = enh   ? (g_enhSel >= 0 && g_enhSel < (int)g_enh.size())
                     : teams ? (g_teamSel >= 0 && g_teamSel < (int)g_teams.size())
                             : (g_trigSel >= 0);

    eui_script_row_clamp(L);
    const int first = g_scriptRowOff, last = first + eui_script_rows_fit(L);
    for (int row = first; row < last; row++) {
        float x, y, w, h;
        eui_script_row_rect(L, row, &x, &y, &w, &h);
        const bool live = (row < 2) || have;
        const bool hot  = (g_euiHotKind == EUI_SCRIPTROW && g_euiHotArg == row);
        eui_panel(x, y, w, h, hot && live ? EUI_PANEL3 : EUI_PANEL);
        const char* label = enh ? ENH_ROW[row] : teams ? TEAM_ROW[row] : RULE_ROW[row];
        /* THE ROWS SAY WHAT THEY MEAN FOR THIS EVENT. "HOUSE" is the field's name in the
           file; it is not the question the author is asking. On Player Enters the house
           is WHOSE UNITS TRIP IT, which is exactly what the project owner could not find, and on the
           object-routed events it does nothing at all. Same for the parameter, which
           counts a different thing per event and said "PARAMETER" for all of them. */
        if (!enh && !teams && have) {
            const EditTrigger& tl = g_triggers[g_trigSel];
            if (row == 5) {
                label = (tl.event == 1)                  ? "WHO ENTERS"
                      : trig_event_reads_house(tl.event) ? "WHOSE"
                                                         : "HOUSE (unused)";
            } else if (row == 4) {
                label = (tl.event == 11) ? "AFTER"
                      : (tl.event == 10) ? "CREDITS REACH"
                      : (tl.event == 12) ? "BUILDINGS LOST"
                      : (tl.event == 13) ? "UNITS LOST"
                      : (tl.event == 16) ? "WHICH BUILDING"
                      : "PARAMETER";
            } else if (row == 8) {
                label = (tl.event == 1) ? "WHERE (paint it)" : "PAINT ZONE";
            } else if (row == 10) {
                label = trig_event_reads_tag(tl.event) ? "WHAT IT WATCHES"
                                                       : "TAG OBJECTS";
            }
        }
        ef_text(x + 10 * S, y + h * 0.5f - 3 * S, label, t1, EUI_RGB(live ? EUI_DIM : EUI_FAINT));
        if (row < 2 || !have) continue;

        char v[96];
        v[0] = 0;
        unsigned col = EUI_CYAN;

        if (enh) {
            EnhRule& R = g_enh[g_enhSel];
            const int cs = (g_enhClause >= 0 && g_enhClause < R.nclause)
                         ? g_enhClause : -1;
            const EnhClauseShape* sh = cs >= 0 ? &ENH_SHAPE[R.clause[cs].kind] : 0;
            if (row == 2) {
                snprintf(v, sizeof v, "%s", R.carrier[0] ? R.carrier : "none");
                if (!R.carrier[0] || edit_trigger_by_name(R.carrier) < 0) col = EUI_DANGER;
            }
            else if (row == 3) { snprintf(v, sizeof v, "%s", R.all ? "ALL" : "ANY");
                                 col = R.all ? EUI_CYAN : EUI_GOLD; }
            else if (row == 4) {
                /* Chips, one per condition plus a + to add another. */
                for (int i = 0; i < ENH_CLAUSE_MAX; i++) {
                    float cx, cy, cw, ch;
                    eui_enh_chip_rect(L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                    const bool used = (i < R.nclause);
                    const bool on   = used && (i == g_enhClause);
                    const bool chot = (g_euiHotKind == EUI_ENHCHIP && g_euiHotArg == i);
                    eui_rect(cx, cy, cw, ch,
                             on ? EUI_GOLD : chot ? EUI_PANEL3 : EUI_PANEL2,
                             used || i == R.nclause ? 0.95f : 0.3f);
                    char c[8];
                    if (used) snprintf(c, sizeof c, "%d", i + 1);
                    else if (i == R.nclause) snprintf(c, sizeof c, "+");
                    else c[0] = 0;
                    if (c[0])
                        ef_text(cx + cw * 0.5f - ef_text_w(c, EUI_TS(t1)) * 0.5f,
                                cy + ch * 0.5f - 3 * S, c, EUI_TS(t1),
                                on ? 0.05f : 0.72f, on ? 0.05f : 0.78f,
                                on ? 0.06f : 0.86f);
                }
                continue;
            }
            else if (row == 5) { if (cs < 0) { snprintf(v, sizeof v, "--"); col = EUI_FAINT; }
                                 else snprintf(v, sizeof v, "%s",
                                               ENH_CLAUSE[R.clause[cs].kind]); }
            else if (row == 6) { if (cs < 0) { snprintf(v, sizeof v, "--"); col = EUI_FAINT; }
                                 else { snprintf(v, sizeof v, "%s",
                                                 R.clause[cs].negate ? "NOT" : "as written");
                                        col = R.clause[cs].negate ? EUI_DANGER : EUI_CYAN; } }
            else if (row == 7) { if (cs < 0 || !sh->house) { snprintf(v, sizeof v, "--");
                                                             col = EUI_FAINT; }
                                 else snprintf(v, sizeof v, "%s", R.clause[cs].house); }
            else if (row == 8) { if (cs < 0 || !sh->name) { snprintf(v, sizeof v, "--");
                                                            col = EUI_FAINT; }
                                 else snprintf(v, sizeof v, "%s", R.clause[cs].name); }
            else if (row == 9) {
                if (cs < 0 || !sh->num) { snprintf(v, sizeof v, "--"); col = EUI_FAINT; }
                else if (R.clause[cs].kind == ENH_TIME)
                    snprintf(v, sizeof v, "%.1f min", R.clause[cs].num / 10.0f);
                else snprintf(v, sizeof v, "%d", R.clause[cs].num);
            }
            else if (row == 10) { snprintf(v, sizeof v, "%d of %d", R.nclause,
                                           ENH_CLAUSE_MAX); col = EUI_FAINT; }
            else if (row == 11) {
                if (!R.neffect) { snprintf(v, sizeof v, "none"); col = EUI_FAINT; }
                else snprintf(v, sizeof v, "%s %s %d", ENH_EFFECT[R.effect[0].kind],
                              R.effect[0].name, R.effect[0].num);
            }
            else if (row == 12) { const int zc = enh_zone_cells(g_enhSel);
                                  snprintf(v, sizeof v, "%s  %d cells",
                                           g_enhPaint ? "ON" : "off", zc);
                                  col = g_enhPaint ? EUI_GREEN : EUI_CYAN; }
            else { snprintf(v, sizeof v, "%s", R.repeat ? "every time" : "once only"); }
        } else if (!teams) {
            const EditTrigger& t = g_triggers[g_trigSel];
            /* PERSISTENCE 1 IS NOT ONCE PER OBJECT, IT IS THE OPPOSITE. The engine
               detaches the rule from the object that sprang it, decrements the attach
               count, and springs only when that count reaches zero -- one firing for
               the whole tagged set. This row is labelled REPEATS, so the old wording
               told the author the mission would do the reverse of what it does. */
            static const char* PER[3] = { "once only", "when all tagged", "every time" };
            if (row == 2)      snprintf(v, sizeof v, "%s", TRIG_EVENT[t.event]);
            else if (row == 3) snprintf(v, sizeof v, "%s", TRIG_ACTION[t.action]);
            else if (row == 4) {
                if (t.event == 11) snprintf(v, sizeof v, "%.1f min", t.data / 10.0f);
                else if (t.event == 16)
                    snprintf(v, sizeof v, "%s", trig_struct_name(t.data));
                else if (trig_event_has_data(t.event)) snprintf(v, sizeof v, "%d", t.data);
                else { snprintf(v, sizeof v, "--"); col = EUI_FAINT; }
            }
            else if (row == 5) {
                snprintf(v, sizeof v, "%s", t.house);
                if (!trig_event_reads_house(t.event)) col = EUI_FAINT;
            }
            else if (row == 6) {
                /* Only three actions name a team; on the rest the field is inert and
                   saying so beats showing a value that does nothing. */
                if (!trig_action_has_team(t.action)) {
                    snprintf(v, sizeof v, "--");
                    col = EUI_FAINT;
                } else {
                    snprintf(v, sizeof v, "%s", t.team[0] ? t.team : "None");
                    if (edit_team_by_name(t.team) < 0) col = EUI_DANGER;  /* dangling */
                }
            }
            else if (row == 7) snprintf(v, sizeof v, "%s",
                                        PER[t.persist < 0 || t.persist > 2 ? 0 : t.persist]);
            else if (row == 8) { const int zc = edit_zone_cells(g_trigSel);
                                 snprintf(v, sizeof v, "%s  %d cells",
                                          g_zonePaint ? "ON" : "off", zc);
                                 col = !trig_event_reads_zone(t.event)
                                     ? (zc ? EUI_DANGER : EUI_FAINT)
                                     : g_zonePaint ? EUI_GREEN : EUI_CYAN; }
            else if (row == 9) snprintf(v, sizeof v, "%dx%d",
                                        g_zoneBrush * 2 - 1, g_zoneBrush * 2 - 1);
            else { const int tc = edit_tagged_count(g_trigSel);
                   snprintf(v, sizeof v, "%s  %d objects", g_tagMode ? "ON" : "off", tc);
                   col = !trig_event_reads_tag(t.event)
                       ? (tc ? EUI_DANGER : EUI_FAINT)
                       : g_tagMode ? EUI_GREEN : EUI_CYAN; }
        } else {
            EditTeam& T = g_teams[g_teamSel];
            const int ms = (g_teamMember < T.nclass) ? g_teamMember : -1;
            const int os = (g_teamOrder >= 0 && g_teamOrder < T.nmission)
                         ? g_teamOrder : -1;
            if (row == 2) snprintf(v, sizeof v, "%s", T.house);
            else if (row == 3) {
                /* Chips, drawn over the row rather than a value on it. */
                for (int i = 0; i < TEAM_CLASS_MAX; i++) {
                    float cx, cy, cw, ch;
                    eui_team_slot_rect(L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                    const bool used = (i < T.nclass);
                    const bool on   = used && (i == g_teamMember);
                    const bool chot = (g_euiHotKind == EUI_TEAMSLOT && g_euiHotArg == i);
                    eui_rect(cx, cy, cw, ch,
                             on ? EUI_GOLD : chot ? EUI_PANEL3 : EUI_PANEL2,
                             used || i == T.nclass ? 0.95f : 0.35f);
                    char c[24];
                    if (used) snprintf(c, sizeof c, "%s", T.cls[i].code);
                    else if (i == T.nclass) snprintf(c, sizeof c, "+");
                    else c[0] = 0;
                    if (c[0])
                        ef_text_fit(cx + 4 * S, cy + ch * 0.5f - 3 * S, c, EUI_TS(t1),
                                    cw - 8 * S,
                                    on ? 0.05f : 0.72f, on ? 0.05f : 0.78f,
                                    on ? 0.06f : 0.86f);
                }
                continue;
            }
            else if (row == 4) { if (ms < 0) { snprintf(v, sizeof v, "--"); col = EUI_FAINT; }
                                 else snprintf(v, sizeof v, "%s", T.cls[ms].code); }
            else if (row == 5) { if (ms < 0) { snprintf(v, sizeof v, "--"); col = EUI_FAINT; }
                                 else snprintf(v, sizeof v, "%d", T.cls[ms].num); }
            else if (row == 6) { snprintf(v, sizeof v, "%d of %d", T.nclass,
                                          TEAM_CLASS_MAX); col = EUI_FAINT; }
            else if (row == 7) { snprintf(v, sizeof v, "%d of %d", T.nmission,
                                          TEAM_MISSION_MAX); col = EUI_FAINT; }
            else if (row == 8) { if (os < 0) { snprintf(v, sizeof v, "--"); col = EUI_FAINT; }
                                 else snprintf(v, sizeof v, "%s",
                                               TEAM_MIS[T.mis[os].mission]); }
            else if (row == 9) {
                if (os < 0) { snprintf(v, sizeof v, "--"); col = EUI_FAINT; }
                else {
                    const int m = T.mis[os].mission, a = T.mis[os].arg;
                    switch (TEAM_MIS_ARG[m]) {
                    case 1: snprintf(v, sizeof v, "waypoint %d", a); break;
                    case 2: snprintf(v, sizeof v, "cell %d", a); break;
                    case 3: snprintf(v, sizeof v, "order %d", a); break;
                    case 4: snprintf(v, sizeof v, "target %d", a); break;
                    default: snprintf(v, sizeof v, "%d = %ds", a, a * 6); break;
                    }
                }
            }
            else if (row == 10) { snprintf(v, sizeof v, "%d orders", T.nmission);
                                  col = EUI_FAINT; }
            else if (row == 11) snprintf(v, sizeof v, "%d", T.priority);
            else if (row == 12) snprintf(v, sizeof v, "%d", T.maxallowed);
            else {
                for (int i = 0; i < 5; i++) {
                    float cx, cy, cw, ch;
                    eui_team_flag_rect(L, x, y, w, h, i, &cx, &cy, &cw, &ch);
                    const bool on = (T.*(EUI_TEAM_FLAGS[i].field)) != 0;
                    const bool chot = (g_euiHotKind == EUI_TEAMFLAG && g_euiHotArg == i);
                    eui_rect(cx, cy, cw, ch,
                             on ? EUI_GREEN : chot ? EUI_PANEL3 : EUI_PANEL2, 0.95f);
                    ef_text_fit(cx + 3 * S, cy + ch * 0.5f - 3 * S,
                                EUI_TEAM_FLAGS[i].label, EUI_TS(t1), cw - 6 * S,
                                on ? 0.04f : 0.62f, on ? 0.06f : 0.68f,
                                on ? 0.04f : 0.74f);
                }
                continue;
            }
        }
        if (g_numKind != NUM_NONE && row == g_numRow) {
            /* The field being typed: the buffer with a caret, over everything else the
               row would have shown, so what will be committed is what is on screen. */
            char ed[56];
            snprintf(ed, sizeof ed, "%s_", g_numBuf);
            const float tw2 = ef_text_w(ed, t1) + 16 * S;
            eui_rect(x + w - tw2 - 6 * S, y + 3 * S, tw2 + 2 * S, h - 6 * S,
                     EUI_PANEL3, 1.0f);
            eui_frame(x + w - tw2 - 6 * S, y + 3 * S, tw2 + 2 * S, h - 6 * S,
                      EUI_GOLD, 1.0f);
            ef_text(x + w - tw2 + 2 * S, y + h * 0.5f - 3 * S, ed, t1, EUI_RGB(EUI_GOLD));
        } else if (v[0])
            ef_text(x + w - ef_text_w(v, EUI_TS(t1)) - 10 * S, y + h * 0.5f - 3 * S, v,
                    EUI_TS(t1), EUI_RGB(col));
    }
    {
        /* The status line: what is in this view, whether it has been touched, and --
           when the panel is too short for every row -- where in the list you are. The
           view already names itself on the switch above, so it is not repeated here. */
        char n[96];
        if (enh)
            snprintf(n, sizeof n, "%d ENHANCED   %s", (int)g_enh.size(),
                     g_enh.empty() ? "MAP RUNS ANYWHERE" : "MAP NEEDS OpenCNC3D");
        else if (teams)
            snprintf(n, sizeof n, "%d TEAMS   %s", (int)g_teams.size(),
                     g_teamDirty ? "EDITED" : "AS SHIPPED");
        else
            snprintf(n, sizeof n, "%d RULES   %s", (int)g_triggers.size(),
                     g_trigDirty ? "EDITED" : "AS SHIPPED");
        ef_text(L->sideX + pad, L->lintY - 15 * S, n, EUI_TS(t1), EUI_RGB(EUI_FAINT));
        const int mo = eui_script_row_max_off(L);
        if (mo) {
            char sc[64];
            snprintf(sc, sizeof sc, "ROW %d-%d OF %d, WHEEL SCROLLS",
                     g_scriptRowOff + 1, g_scriptRowOff + eui_script_rows_fit(L),
                     eui_script_rows_want());
            ef_text(L->sideX + L->sideW - pad - ef_text_w(sc, EUI_TS(t1)),
                    L->lintY - 15 * S, sc, EUI_TS(t1), EUI_RGB(EUI_GOLD));
        }
    }
}

void edit_team_row(int row, bool back)
{
    if (row == 0) {
        EditTeam t;
        edit_team_defaults(&t);
        edit_new_team_name(t.name, sizeof t.name);
        /* A team of nothing, going nowhere, is not a useful starting point. One
           minigunner with an order to guard is a team that runs. */
        snprintf(t.cls[0].code, sizeof t.cls[0].code, "E1");
        t.cls[0].num = 1;
        t.nclass = 1;
        t.mis[0].mission = 8;      /* Guard */
        t.mis[0].arg = 10;         /* a minute */
        t.nmission = 1;
        t.maxallowed = 1;
        g_teams.push_back(t);
        g_teamSel = (int)g_teams.size() - 1;
        g_teamOrder = 0;
        g_teamMember = 0;
        g_teamDirty = true;
        edit_toast(EUI_GOLD, "TEAM ADDED", t.name);
        return;
    }
    if (row == 1) {
        if (g_teamSel < 0 || g_teamSel >= (int)g_teams.size()) {
            edit_toast(EUI_FAINT, "PICK A TEAM FIRST", "");
            return;
        }
        char nm[16];
        snprintf(nm, sizeof nm, "%s", g_teams[g_teamSel].name);
        /* A rule that names a team which no longer exists never fires, and nothing in
           the game says so. Say it here instead of leaving it to be discovered. */
        int orphans = 0;
        for (size_t i = 0; i < g_triggers.size(); i++)
            if (!strcasecmp(g_triggers[i].team, nm)) orphans++;
        g_teams.erase(g_teams.begin() + g_teamSel);
        g_teamSel = -1;
        g_teamOrder = -1;
        g_teamDirty = true;
        if (orphans) {
            char sub[96];
            snprintf(sub, sizeof sub, "%d rule%s still name%s it and will never fire",
                     orphans, orphans == 1 ? "" : "s", orphans == 1 ? "s" : "");
            edit_toast(EUI_DANGER, "TEAM DELETED", sub);
        } else {
            edit_toast(EUI_DANGER, "TEAM DELETED", nm);
        }
        return;
    }
    if (g_teamSel < 0 || g_teamSel >= (int)g_teams.size()) {
        edit_toast(EUI_FAINT, "PICK A TEAM FIRST", "click one on the left");
        return;
    }
    EditTeam& T = g_teams[g_teamSel];
    const int ms = (g_teamMember >= 0 && g_teamMember < T.nclass) ? g_teamMember : -1;
    const int os = (g_teamOrder >= 0 && g_teamOrder < T.nmission) ? g_teamOrder : -1;

    switch (row) {
    case 2: {
        /* The nine houses a team may belong to. Multi1..6 are how a multiplayer map's
           AI gets teams at all, so they are offered even though no campaign uses them. */
        static const char* H[9] = { "GoodGuy", "BadGuy", "Neutral", "Special",
                                    "Multi1", "Multi2", "Multi3", "Multi4" };
        const int n = 8;
        int cur = 0;
        for (int k = 0; k < n; k++) if (!strcasecmp(T.house, H[k])) cur = k;
        cur = (cur + (back ? n - 1 : 1)) % n;
        snprintf(T.house, sizeof T.house, "%s", H[cur]);
        break;
    }
    case 4:
        if (ms < 0) { edit_toast(EUI_FAINT, "NO MEMBER SLOT", "add one above"); return; }
        else {
            const int n = edit_team_type_n();
            int cur = edit_team_type_index(T.cls[ms].code);
            cur = (cur + (back ? n - 1 : 1)) % n;
            snprintf(T.cls[ms].code, sizeof T.cls[0].code, "%s",
                     edit_team_type_at(cur));
        }
        break;
    case 5:
        if (ms < 0) { edit_toast(EUI_FAINT, "NO MEMBER SLOT", "add one above"); return; }
        T.cls[ms].num += back ? -1 : 1;
        if (T.cls[ms].num < 1)   T.cls[ms].num = 1;
        if (T.cls[ms].num > 255) T.cls[ms].num = 255;   /* the field is a byte */
        break;
    case 6:
        if (ms < 0) { edit_toast(EUI_FAINT, "NO MEMBER SLOT", ""); return; }
        for (int i = ms; i < T.nclass - 1; i++) T.cls[i] = T.cls[i + 1];
        T.nclass--;
        if (g_teamMember >= T.nclass) g_teamMember = T.nclass ? T.nclass - 1 : 0;
        break;
    case 7:
        if (T.nmission >= TEAM_MISSION_MAX) {
            edit_toast(EUI_FAINT, "TWENTY ORDERS IS THE LIMIT",
                       "past that the engine writes off the end of the list");
            return;
        }
        /* Inserted after the selected order, so building a chain is one click per step
           rather than adding at the end and reordering. */
        {
            const int at = (os >= 0) ? os + 1 : T.nmission;
            for (int i = T.nmission; i > at; i--) T.mis[i] = T.mis[i - 1];
            T.mis[at].mission = 5;      /* Move -- 2,974 of the 3,184 shipped orders */
            T.mis[at].arg = 0;
            T.nmission++;
            /* A Loop pointing past the insertion has to move with it, or the chain
               silently retargets. */
            for (int i = 0; i < T.nmission; i++)
                if (T.mis[i].mission == 9 && T.mis[i].arg >= at && i != at)
                    T.mis[i].arg++;
            g_teamOrder = at;
        }
        break;
    case 8:
        if (os < 0) { edit_toast(EUI_FAINT, "NO ORDER PICKED",
                                 "click one in the chain"); return; }
        T.mis[os].mission = (T.mis[os].mission + (back ? TEAM_MIS_N - 1 : 1)) % TEAM_MIS_N;
        break;
    case 9:
        if (os < 0) { edit_toast(EUI_FAINT, "NO ORDER PICKED", ""); return; }
        T.mis[os].arg += back ? -1 : 1;
        if (T.mis[os].arg < 0) T.mis[os].arg = 0;
        /* Clamp to what the argument actually means, so the chain cannot be pointed at
           a waypoint or an order that does not exist. */
        if (TEAM_MIS_ARG[T.mis[os].mission] == 1 && T.mis[os].arg >= EDIT_WAYPT_COUNT)
            T.mis[os].arg = EDIT_WAYPT_COUNT - 1;
        if (TEAM_MIS_ARG[T.mis[os].mission] == 3 && T.mis[os].arg >= T.nmission)
            T.mis[os].arg = T.nmission - 1;
        break;
    case 10:
        if (os < 0) { edit_toast(EUI_FAINT, "NO ORDER PICKED", ""); return; }
        for (int i = os; i < T.nmission - 1; i++) T.mis[i] = T.mis[i + 1];
        T.nmission--;
        for (int i = 0; i < T.nmission; i++)
            if (T.mis[i].mission == 9) {
                if (T.mis[i].arg > os) T.mis[i].arg--;
                if (T.mis[i].arg >= T.nmission)
                    T.mis[i].arg = T.nmission ? T.nmission - 1 : 0;
            }
        g_teamOrder = (T.nmission && os >= T.nmission) ? T.nmission - 1
                    : (T.nmission ? os : -1);
        break;
    case 11:
        T.priority += back ? -1 : 1;
        if (T.priority < 0)  T.priority = 0;
        if (T.priority > 30) T.priority = 30;
        break;
    case 12:
        T.maxallowed += back ? -1 : 1;
        if (T.maxallowed < 0)   T.maxallowed = 0;
        if (T.maxallowed > 255) T.maxallowed = 255;
        break;
    default: return;
    }
    g_teamDirty = true;

    /* The one hard limit that is a crash rather than a rejection: warn the moment the
       line grows past it, not at save time when the edit that caused it is forgotten. */
    {
        char probe[512];
        const int n = edit_team_line(T, probe, sizeof probe);
        if (n >= TEAM_LINE_MAX)
            edit_toast(EUI_DANGER, "THIS TEAM IS TOO LONG TO SAVE",
                       "shorten the order list -- the engine's buffer is 255 bytes");
    }
}

/* Fill the marquee into whichever zone table is live. One undo-visible action. */
void edit_marq_fill(void)
{
    int x0, y0, x1, y1;
    edit_marq_rect(&x0, &y0, &x1, &y1);
    int n = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            if (x < 0 || y < 0 || x >= g_gridW || y >= g_gridH) continue;
            const int c = y * edit_ini_w() + x;
            if (g_enhPaint && g_enhSel >= 0) { g_enhCell[c] = (short)g_enhSel; n++; }
            else if (g_zonePaint && g_trigSel >= 0) { g_cellTrig[c] = (short)g_trigSel; n++; }
        }
    if (n) {
        if (g_enhPaint) g_enhDirty = true; else g_zoneDirty = true;
        edit_trace_invalidate();
        char sub[64];
        snprintf(sub, sizeof sub, "%d cells in one stroke", n);
        edit_toast(EUI_GREEN, "REGION DRAWN", sub);
    }
    g_marqOn = false;
}

/* Painting an Enhanced rule's zone. Unlike [CellTriggers], where a cell may carry ONE
   trigger and the first entry in the file wins, this table is ours and the limit is ours
   too -- but one cell to one rule is still the right model, because "which region" is a
   question with one answer and two overlapping regions would be two rules. */
void enh_paint_zone(int cx, int cy, bool erase)
{
    if (g_enhSel < 0 || g_enhSel >= (int)g_enh.size()) return;
    const int r = g_enhBrush;
    for (int dy = -(r - 1); dy <= r - 1; dy++)
        for (int dx = -(r - 1); dx <= r - 1; dx++) {
            const int x = cx + dx, y = cy + dy;
            if (x < 0 || y < 0 || x >= g_gridW || y >= g_gridH) continue;
            const int c = y * edit_ini_w() + x;
            if (erase && g_enhCell[c] != g_enhSel) continue;   /* only take back ours */
            g_enhCell[c] = erase ? -1 : (short)g_enhSel;
        }
    g_enhDirty = true;
}

/* A free carrier name, in the editor's own style so it cannot collide with a shipped
   one. Carriers are ordinary triggers and share the four-character namespace. */
void enh_new_carrier(char* out, int n)
{
    for (int i = 0; i < 1000; i++) {
        char cand[8];
        snprintf(cand, sizeof cand, "x%03d", i);
        if (edit_trigger_by_name(cand) < 0) { snprintf(out, n, "%s", cand); return; }
    }
    snprintf(out, n, "x999");
}

/* What a click on an Enhanced row does. */
void edit_enh_row(int row, bool back)
{
    edit_trace_invalidate();
    if (row == 0) {
        EnhRule r;
        memset(&r, 0, sizeof r);
        /* A FREE name, not one derived from the count: add three rules, delete the
           second, add another, and the count-based name collided with a rule that was
           still there -- and two Enhanced rules with the same name are one rule as far
           as the reader and the trace are concerned. Same scan the carrier and the team
           namers already use. */
        for (int k = 1; k < 1000; k++) {
            char cand[16];
            snprintf(cand, sizeof cand, "rule%d", k);
            if (enh_rule_by_name(cand) < 0) {
                snprintf(r.name, sizeof r.name, "%s", cand);
                break;
            }
        }
        if (!r.name[0]) snprintf(r.name, sizeof r.name, "rule999");
        r.all = 1;
        r.firedAt = -1;
        /* One clause to start with, because a rule with none never fires and an editor
           that hands you a thing that cannot work is not helping. */
        r.clause[0].kind = ENH_TIME;
        r.clause[0].num = 50;              /* five minutes */
        r.nclause = 1;

        /* And its carrier, created here as an ordinary trigger with event None. The two
           halves are made together on purpose: a rule whose carrier a person has to
           remember to add by hand is a rule that silently does nothing. */
        EditTrigger t;
        memset(&t, 0, sizeof t);
        enh_new_carrier(t.name, sizeof t.name);
        t.event  = 0;                      /* None -- nothing in the engine springs it */
        t.action = 4;                      /* Create Team, the commonest by far        */
        snprintf(t.house, sizeof t.house, "BadGuy");
        snprintf(t.team,  sizeof t.team,  "None");
        g_triggers.push_back(t);
        g_trigDirty = true;
        snprintf(r.carrier, sizeof r.carrier, "%s", t.name);

        g_enh.push_back(r);
        g_enhSel = (int)g_enh.size() - 1;
        g_enhClause = 0;
        g_enhDirty = true;
        edit_toast(EUI_GREEN, "ENHANCED RULE ADDED",
                   "carrier trigger created too; this map now needs OpenCNC3D");
        return;
    }
    if (row == 1) {
        if (g_enhSel < 0 || g_enhSel >= (int)g_enh.size()) {
            edit_toast(EUI_FAINT, "PICK A RULE FIRST", "");
            return;
        }
        char nm[16], cr[8];
        snprintf(nm, sizeof nm, "%s", g_enh[g_enhSel].name);
        snprintf(cr, sizeof cr, "%s", g_enh[g_enhSel].carrier);
        /* The carrier goes with it. It is inert on its own -- event None -- so leaving
           it behind would be a trigger that can never fire, cluttering the native view
           and confusing anyone reading the file. */
        const int ci = edit_trigger_by_name(cr);
        if (ci >= 0 && g_triggers[ci].event == 0) {
            g_triggers.erase(g_triggers.begin() + ci);
            if (g_trigSel == ci) g_trigSel = -1;
            else if (g_trigSel > ci) g_trigSel--;
            g_trigDirty = true;
        }
        /* Its zone too, and the indices of every rule after it shift down. */
        for (int c = 0; c < EDIT_GRID_MAX; c++) {
            if (g_enhCell[c] == g_enhSel) g_enhCell[c] = -1;
            else if (g_enhCell[c] > g_enhSel) g_enhCell[c]--;
        }
        g_enh.erase(g_enh.begin() + g_enhSel);
        g_enhSel = -1;
        g_enhClause = -1;
        g_enhPaint = false;
        g_enhDirty = true;
        edit_toast(EUI_DANGER, "ENHANCED RULE DELETED",
                   g_enh.empty() ? "this map runs on any engine again" : nm);
        return;
    }
    if (g_enhSel < 0 || g_enhSel >= (int)g_enh.size()) {
        edit_toast(EUI_FAINT, "PICK A RULE FIRST", "click one on the left");
        return;
    }
    EnhRule& R = g_enh[g_enhSel];
    const int cs = (g_enhClause >= 0 && g_enhClause < R.nclause) ? g_enhClause : -1;
    EnhClause* C = cs >= 0 ? &R.clause[cs] : 0;

    switch (row) {
    case 2: {
        /* Cycle through the triggers this mission has whose event is None -- the ones
           that are carriers, or could be. A carrier with a real event would fire twice:
           once by the engine and once by this rule. */
        std::vector<int> cand;
        for (size_t i = 0; i < g_triggers.size(); i++)
            if (g_triggers[i].event == 0) cand.push_back((int)i);
        if (cand.empty()) {
            edit_toast(EUI_FAINT, "NO CARRIERS IN THIS MISSION",
                       "a carrier is a rule whose event is None");
            return;
        }
        int cur = -1;
        for (size_t k = 0; k < cand.size(); k++)
            if (!strcasecmp(g_triggers[cand[k]].name, R.carrier)) cur = (int)k;
        const int n = (int)cand.size();
        cur = (cur < 0) ? (back ? n - 1 : 0) : (cur + (back ? n - 1 : 1)) % n;
        snprintf(R.carrier, sizeof R.carrier, "%s", g_triggers[cand[cur]].name);
        break;
    }
    case 3: R.all = !R.all; break;
    case 5:
        if (!C) { edit_toast(EUI_FAINT, "NO CONDITION PICKED", "add one above"); return; }
        C->kind = (unsigned char)((C->kind + (back ? ENH_CLAUSE_N - 1 : 1)) % ENH_CLAUSE_N);
        /* Seed the fields the new kind needs, so it is never left half-filled. */
        if (ENH_SHAPE[C->kind].house && !C->house[0])
            snprintf(C->house, sizeof C->house, "BadGuy");
        if (ENH_SHAPE[C->kind].name && !C->name[0])
            snprintf(C->name, sizeof C->name,
                     C->kind == ENH_TYPE ? "HAND" : C->kind == ENH_FIRED ? "none" : "n");
        break;
    case 6: if (!C) return; C->negate = !C->negate; break;
    case 7: {
        if (!C || !ENH_SHAPE[C->kind].house) {
            edit_toast(EUI_FAINT, "THIS CONDITION HAS NO HOUSE", "");
            return;
        }
        static const char* H[4] = { "GoodGuy", "BadGuy", "Neutral", "Special" };
        int cur = 0;
        for (int k = 0; k < 4; k++) if (!strcasecmp(C->house, H[k])) cur = k;
        cur = (cur + (back ? 3 : 1)) % 4;
        snprintf(C->house, sizeof C->house, "%s", H[cur]);
        break;
    }
    case 8: {
        if (!C || !ENH_SHAPE[C->kind].name) {
            edit_toast(EUI_FAINT, "THIS CONDITION HAS NO NAME FIELD", "");
            return;
        }
        if (C->kind == ENH_TYPE) {
            /* Any placeable type, plus the buildings -- "owns three Hands of Nod" is
               the whole reason this clause exists. */
            int cur = 0;
            for (int i = 0; i < EDIT_ITEM_N; i++)
                if (!strcasecmp(EDIT_ITEMS[i].code, C->name)) cur = i;
            cur = (cur + (back ? EDIT_ITEM_N - 1 : 1)) % EDIT_ITEM_N;
            snprintf(C->name, sizeof C->name, "%s", EDIT_ITEMS[cur].code);
        } else if (C->kind == ENH_FIRED) {
            if (g_triggers.empty()) {
                edit_toast(EUI_FAINT, "THIS MISSION HAS NO RULES", "");
                return;
            }
            int cur = edit_trigger_by_name(C->name);
            const int n = (int)g_triggers.size();
            cur = (cur < 0) ? 0 : (cur + (back ? n - 1 : 1)) % n;
            snprintf(C->name, sizeof C->name, "%s", g_triggers[cur].name);
            /* A persistent trigger never leaves the game, so "has already fired" can
               never become true for it. Say so once, here, rather than never. */
            /* Only FULLY persistent (2) never leaves. A semi-persistent one (1) keeps
               an attach count and removes itself once every object it is attached to has
               sprung it, so FIRED does eventually become true for it -- saying otherwise
               was telling the author their working rule was broken. */
            if (g_triggers[cur].persist == 2)
                edit_toast(EUI_DANGER, "THAT RULE IS PERSISTENT",
                           "it never leaves the game, so this can never become true");
            else if (g_triggers[cur].persist == 1)
                edit_toast(EUI_GOLD, "THAT RULE IS SEMI-PERSISTENT",
                           "this turns true only once EVERY object it is attached to "
                           "has sprung it");
        } else {
            /* A counter name. Cycled through the ones already in use, plus a fresh one,
               because typing has no place in this panel. */
            char fresh[16];
            snprintf(fresh, sizeof fresh, "c%d", (int)g_enh.size());
            std::vector<std::string> names;
            for (size_t i = 0; i < g_enh.size(); i++)
                for (int e = 0; e < g_enh[i].neffect; e++) {
                    bool got = false;
                    for (size_t k = 0; k < names.size(); k++)
                        if (!strcasecmp(names[k].c_str(), g_enh[i].effect[e].name))
                            got = true;
                    if (!got) names.push_back(g_enh[i].effect[e].name);
                }
            names.push_back(fresh);
            int cur = 0;
            for (size_t k = 0; k < names.size(); k++)
                if (!strcasecmp(names[k].c_str(), C->name)) cur = (int)k;
            const int n = (int)names.size();
            cur = (cur + (back ? n - 1 : 1)) % n;
            snprintf(C->name, sizeof C->name, "%s", names[cur].c_str());
        }
        break;
    }
    case 9: {
        if (!C || !ENH_SHAPE[C->kind].num) {
            edit_toast(EUI_FAINT, "THIS CONDITION HAS NO NUMBER", "");
            return;
        }
        /* Time is in tenths of a minute, as a native Time trigger is, so the step is
           half a minute rather than six seconds. Credits move in useful amounts. */
        const int step = (C->kind == ENH_TIME) ? 5 : (C->kind == ENH_CREDITS) ? 100 : 1;
        C->num += back ? -step : step;
        if (C->num < 0) C->num = 0;
        break;
    }
    case 10:
        if (!C) { edit_toast(EUI_FAINT, "NO CONDITION PICKED", ""); return; }
        for (int i = cs; i < R.nclause - 1; i++) R.clause[i] = R.clause[i + 1];
        R.nclause--;
        g_enhClause = R.nclause ? (cs >= R.nclause ? R.nclause - 1 : cs) : -1;
        break;
    case 11:
        /* One counter effect per rule is enough for the composition this tier is for:
           a rule sets a counter, another reads it. Off, then SET, then ADD. */
        if (!R.neffect) {
            R.neffect = 1;
            R.effect[0].kind = ENH_ADD;
            R.effect[0].num = 1;
            snprintf(R.effect[0].name, sizeof R.effect[0].name, "done");
        } else if (R.effect[0].kind == ENH_ADD) {
            R.effect[0].kind = ENH_SET;
        } else {
            R.neffect = 0;
        }
        break;
    case 12:
        g_enhPaint = !g_enhPaint;
        if (g_enhPaint) { g_zonePaint = false; g_tagMode = false; }
        {
            bool uses = false;
            for (int i = 0; i < R.nclause; i++)
                if (R.clause[i].kind == ENH_ZONE) uses = true;
            if (g_enhPaint && !uses)
                edit_toast(EUI_DANGER, "NO CONDITION READS THE ZONE",
                           "add a ZONE condition or the painting does nothing");
            else
                edit_toast(EUI_GREEN, g_enhPaint ? "PAINTING ZONE" : "ZONE PAINTING OFF",
                           g_enhPaint ? "click the map; right-click erases" : "");
        }
        break;
    case 13: R.repeat = !R.repeat; break;
    default: return;
    }
    g_enhDirty = true;

    {
        char probe[512];
        const int n = enh_rule_line(R, probe, sizeof probe);
        if (n >= ENH_LINE_MAX)
            edit_toast(EUI_DANGER, "THIS RULE IS TOO LONG TO SAVE",
                       "split it in two and join them with a counter");
    }
}
