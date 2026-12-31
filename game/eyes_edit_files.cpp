/* eyes_edit_files.cpp -- map editor: saving and opening.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- enhanced_mod.h ---------- */

const char* const ENH_CLAUSE[ENH_CLAUSE_N] = {
    "TIME", "CREDITS", "UNITS", "BUILDINGS", "TYPE", "ZONE", "COUNTER", "FIRED"
};

const EnhClauseShape ENH_SHAPE[ENH_CLAUSE_N] = {
    { 0, 0, 1, "minutes into the mission" },
    { 1, 0, 1, "has at least this many credits" },
    { 1, 0, 1, "owns at least this many units" },
    { 1, 0, 1, "owns at least this many buildings" },
    { 1, 1, 1, "owns at least this many of a type" },
    { 1, 0, 1, "has this many things inside the zone" },
    { 0, 1, 1, "counter has reached this value" },
    { 0, 1, 0, "a native rule has already fired" },
};

int  g_enhSel = -1;
int  g_enhClause = -1;
bool g_enhPaint = false;
int  g_enhBrush = 1;
bool g_enhDirty = false;
bool g_enhTagged = false;
short g_enhCell[C3D_MAP_MAX * C3D_MAP_MAX];

int enh_counter_index(const char* nm, bool make)
{
    for (size_t i = 0; i < g_enhCounter.size(); i++)
        if (!strcasecmp(g_enhCounter[i].name, nm)) return (int)i;
    if (!make) return -1;
    EnhCounter c;
    memset(&c, 0, sizeof c);
    snprintf(c.name, sizeof c.name, "%s", nm);
    g_enhCounter.push_back(c);
    return (int)g_enhCounter.size() - 1;
}

void enh_clear(void)
{
    g_enh.clear();
    g_enhCounter.clear();
    g_enhDirty = false;
    g_enhTagged = false;
    g_enhSel = -1;
    g_enhClause = -1;
    g_enhPaint = false;
    for (int i = 0; i < C3D_MAP_MAX * C3D_MAP_MAX; i++) g_enhCell[i] = -1;
}

/* "TYPE BadGuy HAND 1" -> a clause. Returns false on anything it does not understand,
   because a clause silently read as something else is a rule that silently means
   something else. */
bool enh_parse_clause(const char* text, EnhClause* out)
{
    memset(out, 0, sizeof *out);
    while (*text == ' ') text++;
    if (*text == '!') { out->negate = 1; text++; while (*text == ' ') text++; }

    char buf[160];
    snprintf(buf, sizeof buf, "%s", text);
    char* save = 0;
    char* tk = strtok_r(buf, " \t", &save);
    if (!tk) return false;
    const int k = enh_name_index(tk, ENH_CLAUSE, ENH_CLAUSE_N);
    if (k < 0) return false;
    out->kind = (unsigned char)k;
    const EnhClauseShape& sh = ENH_SHAPE[k];
    if (sh.house) {
        tk = strtok_r(0, " \t", &save);
        if (!tk) return false;
        snprintf(out->house, sizeof out->house, "%s", tk);
    }
    if (sh.name) {
        tk = strtok_r(0, " \t", &save);
        if (!tk) return false;
        snprintf(out->name, sizeof out->name, "%s", tk);
    }
    if (sh.num) {
        tk = strtok_r(0, " \t", &save);
        if (!tk) return false;
        out->num = atoi(tk);
    }
    return true;
}

bool enh_parse_effect(const char* text, EnhEffect* out)
{
    memset(out, 0, sizeof *out);
    char buf[160];
    snprintf(buf, sizeof buf, "%s", text);
    char* save = 0;
    char* tk = strtok_r(buf, " \t", &save);
    if (!tk) return false;
    const int k = enh_name_index(tk, ENH_EFFECT, ENH_EFFECT_N);
    if (k < 0) return false;
    out->kind = (unsigned char)k;
    tk = strtok_r(0, " \t", &save);
    if (!tk) return false;
    snprintf(out->name, sizeof out->name, "%s", tk);
    tk = strtok_r(0, " \t", &save);
    out->num = tk ? atoi(tk) : 0;
    return true;
}

void enh_read(const char* path)
{
    enh_clear();
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[1024];
    int sec = 0;                    /* 0 none, 1 Basic, 2 EnhancedScript, 3 zones */
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') {
            sec = !strncasecmp(p, "[Basic]", 7)          ? 1
                : !strncasecmp(p, "[EnhancedScript]", 16) ? 2
                : !strncasecmp(p, "[EnhancedZones]", 15)  ? 3 : 0;
            continue;
        }
        if (!sec || *p == ';' || *p == '\r' || *p == '\n' || !*p) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        char* val = eq + 1;
        for (char* e = val + strlen(val); e > val && (e[-1] == '\r' || e[-1] == '\n'); )
            *--e = 0;

        if (sec == 1) {
            if (!strcasecmp(p, "Enhanced")) g_enhTagged = (atoi(val) != 0);
            continue;
        }
        /* Zones are resolved in a second pass: a cell may name a rule defined further
           down the file, and the two sections may be in either order. */
        if (sec == 3) continue;

        EnhRule r;
        memset(&r, 0, sizeof r);
        snprintf(r.name, sizeof r.name, "%s", p);
        r.all = 1;
        r.firedAt = -1;
        char buf[1024];
        snprintf(buf, sizeof buf, "%s", val);
        char* save = 0;
        for (char* tk = strtok_r(buf, "|", &save); tk; tk = strtok_r(0, "|", &save)) {
            while (*tk == ' ') tk++;
            char* colon = strchr(tk, ':');
            if (!colon) continue;
            *colon = 0;
            const char* key = tk;
            const char* v = colon + 1;
            if (!strcasecmp(key, "fire")) {
                snprintf(r.carrier, sizeof r.carrier, "%.4s", v);
            } else if (!strcasecmp(key, "when")) {
                r.all = (unsigned char)(strcasecmp(v, "ANY") != 0);
            } else if (!strcasecmp(key, "repeat")) {
                r.repeat = (unsigned char)(atoi(v) != 0);
            } else if (!strcasecmp(key, "if")) {
                if (r.nclause < ENH_CLAUSE_MAX &&
                    enh_parse_clause(v, &r.clause[r.nclause])) r.nclause++;
            } else if (!strcasecmp(key, "do")) {
                if (r.neffect < ENH_EFFECT_MAX &&
                    enh_parse_effect(v, &r.effect[r.neffect])) r.neffect++;
            }
        }
        g_enh.push_back(r);
    }

    /* Second pass for the zones: a cell may name a rule defined later in the file, and
       the sections may be in either order. Cheap enough to just re-read. */
    rewind(f);
    sec = 0;
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') {
            sec = !strncasecmp(p, "[EnhancedZones]", 15) ? 3 : 0;
            continue;
        }
        if (sec != 3 || *p == ';' || !*p) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        char* val = eq + 1;
        for (char* e = val + strlen(val); e > val && (e[-1] == '\r' || e[-1] == '\n'); )
            *--e = 0;
        const int cell = atoi(p);
        const int r = enh_rule_by_name(val);
        if (cell >= 0 && cell < C3D_MAP_MAX * C3D_MAP_MAX) g_enhCell[cell] = (short)r;
    }
    fclose(f);
    if (!g_enh.empty() || g_enhTagged)
        fprintf(stderr, "enhanced: %d rules, tagged=%d\n", (int)g_enh.size(),
                g_enhTagged ? 1 : 0);
}

int enh_clause_text(const EnhClause& c, char* out, int cap)
{
    const EnhClauseShape& sh = ENH_SHAPE[c.kind];
    int n = snprintf(out, cap, "%s%s", c.negate ? "!" : "", ENH_CLAUSE[c.kind]);
    if (sh.house && n < cap) n += snprintf(out + n, cap - n, " %s", c.house);
    if (sh.name  && n < cap) n += snprintf(out + n, cap - n, " %s", c.name);
    if (sh.num   && n < cap) n += snprintf(out + n, cap - n, " %d", c.num);
    return n;
}

/* Append, and NEVER walk off the end.
 *
 * snprintf returns what it WOULD have written, so accumulating its return value walks
 * `n` past `cap` the moment anything truncates -- and then `out + n` is past the buffer
 * and `cap - n` is negative, which snprintf takes as a size_t and reads as about four
 * billion. Both line writers were built that way and the last call in each was not even
 * guarded. The return value still reports the length the line WANTS, because both
 * callers use it to refuse a line the engine's own 255-byte buffer cannot take. */
int enh_append(char* out, int cap, int n, const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char piece[256];
    const int want = vsnprintf(piece, sizeof piece, fmt, ap);
    va_end(ap);
    if (n < cap - 1) {
        const int room = cap - 1 - n;
        int k = 0;
        while (k < room && piece[k]) { out[n + k] = piece[k]; k++; }
        out[n + k] = 0;
    } else if (cap > 0) {
        out[cap - 1] = 0;
    }
    return n + (want < 0 ? 0 : want);
}

int enh_rule_line(const EnhRule& r, char* out, int cap)
{
    int n = 0;
    if (cap > 0) out[0] = 0;
    if (r.carrier[0]) n = enh_append(out, cap, n, "fire:%s|", r.carrier);
    n = enh_append(out, cap, n, "when:%s", r.all ? "ALL" : "ANY");
    for (int i = 0; i < r.nclause; i++) {
        char c[160];
        enh_clause_text(r.clause[i], c, sizeof c);
        n = enh_append(out, cap, n, "|if:%s", c);
    }
    for (int i = 0; i < r.neffect; i++)
        n = enh_append(out, cap, n, "|do:%s %s %d", ENH_EFFECT[r.effect[i].kind],
                       r.effect[i].name, r.effect[i].num);
    n = enh_append(out, cap, n, "|repeat:%d", r.repeat ? 1 : 0);
    return n;
}

void enh_emit(FILE* out)
{
    fputs("\r\n[EnhancedScript]\r\n", out);
    for (size_t i = 0; i < g_enh.size(); i++) {
        char line[1024];
        const int n = enh_rule_line(g_enh[i], line, sizeof line);
        if (n >= ENH_LINE_MAX) {
            fprintf(stderr, "enhanced: rule %s is %d characters and the limit is %d; "
                            "NOT written. Split it across two rules with a counter.\n",
                    g_enh[i].name, n, ENH_LINE_MAX);
            continue;
        }
        fprintf(out, "%s=%s\r\n", g_enh[i].name, line);
    }
    int zones = 0;
    for (int c = 0; c < C3D_MAP_MAX * C3D_MAP_MAX; c++) if (g_enhCell[c] >= 0) zones++;
    if (zones) {
        fputs("\r\n[EnhancedZones]\r\n", out);
        for (int c = 0; c < C3D_MAP_MAX * C3D_MAP_MAX; c++) {
            const int r = g_enhCell[c];
            if (r >= 0 && r < (int)g_enh.size())
                fprintf(out, "%d=%s\r\n", c, g_enh[r].name);
        }
    }
}

bool enh_clause_true(const EnhClause& c, const EnhWorld& w)
{
    bool v = false;
    switch (c.kind) {
    /* Time is in tenths of a minute, exactly as a native Time trigger is, so the two
       tiers say the same thing when they say 300. TICKS_PER_MINUTE / 10 == 90. */
    case ENH_TIME:      v = (w.tick >= c.num * 90); break;
    case ENH_CREDITS:   v = w.credits   ? (w.credits(c.house)   >= c.num) : false; break;
    case ENH_UNITS:     v = w.units     ? (w.units(c.house)     >= c.num) : false; break;
    case ENH_BUILDINGS: v = w.buildings ? (w.buildings(c.house) >= c.num) : false; break;
    case ENH_TYPE:      v = w.typecount ? (w.typecount(c.house, c.name) >= c.num) : false;
                        break;
    case ENH_ZONE:      v = false; break;    /* filled in by the caller: needs the rule */
    case ENH_COUNTER: {
        const int i = enh_counter_index(c.name, false);
        v = (i >= 0 && g_enhCounter[i].value >= c.num);
        break;
    }
    case ENH_FIRED:     v = w.fired ? w.fired(c.name) : false; break;
    default: v = false; break;
    }
    return c.negate ? !v : v;
}

bool enh_rule_true(const EnhRule& r, const EnhWorld& w, int ruleIndex)
{
    /* A rule with no clauses is never true. The alternative -- vacuously true, which is
       what ALL over an empty set means in logic -- would make a half-authored rule fire
       on the first tick, which is the worst possible moment to learn about it. */
    if (!r.nclause) return false;
    for (int i = 0; i < r.nclause; i++) {
        bool v;
        if (r.clause[i].kind == ENH_ZONE) {
            const int n = w.inzone ? w.inzone(r.clause[i].house, g_enhCell, ruleIndex) : 0;
            v = (n >= r.clause[i].num);
            if (r.clause[i].negate) v = !v;
        } else {
            v = enh_clause_true(r.clause[i], w);
        }
        if (r.all && !v) return false;
        if (!r.all && v) return true;
    }
    return r.all ? true : false;
}

void enh_tick(const EnhWorld& w)
{
    for (size_t i = 0; i < g_enh.size(); i++) {
        EnhRule& r = g_enh[i];
        const bool now = enh_rule_true(r, w, (int)i);
        const bool edge = now && !r.was;
        r.was = now ? 1 : 0;
        if (!edge || r.spent) continue;
        if (!r.repeat) r.spent = 1;
        r.firedAt = w.tick;

        for (int e = 0; e < r.neffect; e++) {
            const int ci = enh_counter_index(r.effect[e].name, true);
            if (r.effect[e].kind == ENH_SET) g_enhCounter[ci].value = r.effect[e].num;
            else                             g_enhCounter[ci].value += r.effect[e].num;
        }
        bool sprang = false;
        if (r.carrier[0] && w.spring) sprang = w.spring(r.carrier);
        EnhFireLog lg; lg.rule = (int)i; lg.tick = w.tick; lg.sprang = sprang;
        g_enhFired.push_back(lg);
        /* The legibility rail: when a rule fires, say so and say what it did. A rule
           that fires invisibly is indistinguishable from one that never fired. */
        fprintf(stderr, "enhanced: t%d  %s fired%s%s%s\n", w.tick, r.name,
                r.carrier[0] ? " -> " : "", r.carrier[0] ? r.carrier : "",
                r.carrier[0] && !sprang ? "  (carrier already gone)" : "");
    }
}

/* Back to tick zero, for a reload or a restart. The counters and the edge state are the
   only things this module owns; everything else it reads. */
void enh_reset_runtime(void)
{
    for (size_t i = 0; i < g_enh.size(); i++) {
        g_enh[i].was = 0;
        g_enh[i].spent = 0;
        g_enh[i].firedAt = -1;
    }
    for (size_t i = 0; i < g_enhCounter.size(); i++) g_enhCounter[i].value = 0;
    g_enhFired.clear();
}

/* ---------- edit_mod.h ---------- */

/* The footprint the armed type would cover, drawn under the cursor. */
void edit_draw_footprint(int fbw, int fbh)
{
    if (!g_editOn || !g_editOverMap) return;
    if (g_editMode == 4) return;      /* SCRIPT has no cell under the pointer */

    /* A cliff piece armed from the ELEVATN drawer stamps through the TERRAIN path, not
       the height brush. The click handler routes on exactly this test, so the preview
       has to route on it too: without that the status line reads STAMP Sxx while the
       overlay under the pointer paints the 2x2 brush lattice, which is a promise about
       a w x h block answered by drawing something else. Picking an elevation TOOL
       clears the arm, so the brush and a slope piece are never live at once. */
    const bool slopeArmed = (g_editMode == 2 && g_terrArmed >= 0 &&
                             eui_is_slope(g_terrArmed));

    /* ELEVATION: the blocks the brush covers, snapped to the 2x2 block lattice the tool
       actually works in -- showing a single cell would be a lie about what will move. */
    /* THE SMOOTH BRUSH'S OWN FOOTPRINT. It works on the CORNER lattice with a round
       profile, so drawing the tier tool's 2x2 block square here would promise a shape
       the click does not paint. Two tints: the full-strength centre, and the ring that
       fades. */
    if (g_editMode == 2 && !slopeArmed && g_sbrPage == 1) {
        const float reach = g_sbrVal[0] + g_sbrVal[1];
        const float ccx = (float)g_editCellX + 0.5f, ccy = (float)g_editCellY + 0.5f;
        int g0x = (int)floorf(ccx - reach), g1x = (int)ceilf(ccx + reach);
        int g0y = (int)floorf(ccy - reach), g1y = (int)ceilf(ccy + reach);
        if (g0x < 0) g0x = 0;
        if (g0y < 0) g0y = 0;
        if (g1x > g_gridW - 1) g1x = g_gridW - 1;
        if (g1y > g_gridH - 1) g1y = g_gridH - 1;
        begin_overlay(fbw, fbh);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        for (int cy = g0y; cy <= g1y; cy++)
            for (int cx = g0x; cx <= g1x; cx++) {
                const float dx = (float)cx + 0.5f - ccx, dy = (float)cy + 0.5f - ccy;
                const float d = sqrtf(dx * dx + dy * dy);
                if (d > reach) continue;
                const bool wet = (edit_land_at(cx, cy) == EDIT_LAND_WATER);
                const bool core = (d <= g_sbrVal[0]);
                if (wet) glColor4f(1.0f, 0.35f, 0.35f, 0.20f);
                else if (core) glColor4f(0.56f, 0.89f, 1.0f, 0.30f);
                else glColor4f(0.56f, 0.89f, 1.0f, 0.12f);
                glBegin(GL_TRIANGLES);
                sb_place_cell_tris(cx, cy, fbw, fbh);
                glEnd();
            }
        glDisable(GL_BLEND);
        end_overlay();
        return;
    }
    if (g_editMode == 2 && !slopeArmed) {
        const int bx = g_editCellX / 2, by = g_editCellY / 2;
        const bool ready = elev_ready();
        begin_overlay(fbw, fbh);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        for (int y = by - g_elevBrush + 1; y <= by + g_elevBrush - 1; y++)
            for (int x = bx - g_elevBrush + 1; x <= bx + g_elevBrush - 1; x++) {
                if (x < 0 || y < 0 || x >= elev_bw() || y >= elev_bh()) continue;
                for (int dy = 0; dy < 2; dy++)
                    for (int dx = 0; dx < 2; dx++) {
                        const int cx = 2 * x + dx, cy = 2 * y + dy;
                        if (cx >= g_gridW || cy >= g_gridH) continue;
                        glColor4f(ready ? 0.56f : 1.0f, ready ? 0.89f : 0.35f,
                                  ready ? 1.0f : 0.35f, 0.22f);
                        glBegin(GL_TRIANGLES);
                        sb_place_cell_tris(cx, cy, fbw, fbh);
                        glEnd();
                    }
            }
        glDisable(GL_BLEND);
        end_overlay();
        return;
    }

    /* TERRAIN, and a cliff piece hand-stamped from the ELEVATN drawer: the exact cells
       the block will overwrite, so a 4x3 river mouth shows its whole shape before it
       lands rather than after. Green where it will write, RED where this theater's bank
       has no icon -- those are SKIPPED, and a skipped cell you were not told about is a
       hole in your river, or a gap in your cliff. A cell that falls off the map is drawn
       as nothing at all, because there is no ground under the pointer to tint; the cell
       count on the status line is what reports those. */
    if (g_editMode == 1 || slopeArmed) {
        if (g_terrArmed < 0) return;
        const EditTemplate* e = &EDIT_TEMPLATES[g_terrArmed];
        begin_overlay(fbw, fbh);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        for (int dy = 0; dy < (int)e->h; dy++)
            for (int dx = 0; dx < (int)e->w; dx++) {
                const int cx = g_editCellX + dx, cy = g_editCellY + dy;
                if (cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) continue;
                int sea = 0;
                const bool ok = tt_slot_of(g_pack.theater, g_terrArmed,
                                           dy * (int)e->w + dx, &sea) >= 0;
                glColor4f(ok ? 0.35f : 1.0f, ok ? 1.0f : 0.25f, ok ? 0.45f : 0.25f,
                          ok ? 0.22f : 0.34f);
                glBegin(GL_TRIANGLES);
                sb_place_cell_tris(cx, cy, fbw, fbh);
                glEnd();
            }
        glDisable(GL_BLEND);
        end_overlay();
        return;
    }

    if (g_editArmed < 0) return;
    const EditItem* t = &EDIT_ITEMS[g_editArmed];

    begin_overlay(fbw, fbh);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    /* Per CELL, not per block. A 3x4 refinery with one corner in the water is a
       different thing to tell the player than "this does not fit", and the browser
       prototype learned the same lesson: the useful answer names the corner. */
    for (int i = 0; i < (int)t->n; i++) {
            const int cx = g_editCellX + t->dx[i], cy = g_editCellY + t->dy[i];
            if (cx >= g_gridW || cy >= g_gridH) continue;
            const bool ok = edit_cell_ok(cx, cy);
            glColor4f(ok ? 0.20f : 1.0f, ok ? 1.0f : 0.22f, 0.24f, ok ? 0.15f : 0.34f);
            glBegin(GL_TRIANGLES);
            sb_place_cell_tris(cx, cy, fbw, fbh);
            glEnd();
        }
    /* The outline carries the shape once the fill is faint enough to see through. */
    glLineWidth(1.0f);
    for (int i = 0; i < (int)t->n; i++) {
            const int cx = g_editCellX + t->dx[i], cy = g_editCellY + t->dy[i];
            if (cx >= g_gridW || cy >= g_gridH) continue;
            const bool ok = edit_cell_ok(cx, cy);
            glColor4f(ok ? 0.45f : 1.0f, ok ? 1.0f : 0.40f, 0.45f, ok ? 0.55f : 0.85f);
            float c[4], r[4];
            world_to_screen((float)cx,     terrain_cell_corner_y(cx,cy,cx, cy),         (float)cy,     fbw, fbh, &c[0], &r[0]);
            world_to_screen((float)cx + 1, terrain_cell_corner_y(cx,cy,cx + 1, cy),     (float)cy,     fbw, fbh, &c[1], &r[1]);
            world_to_screen((float)cx + 1, terrain_cell_corner_y(cx,cy,cx + 1, cy + 1), (float)cy + 1, fbw, fbh, &c[2], &r[2]);
            world_to_screen((float)cx,     terrain_cell_corner_y(cx,cy,cx, cy + 1),     (float)cy + 1, fbw, fbh, &c[3], &r[3]);
            glBegin(GL_LINE_LOOP);
            for (int i = 0; i < 4; i++) glVertex2f(c[i], r[i]);
            glEnd();
        }
    glDisable(GL_BLEND);
    end_overlay();
}

const char* const EDIT_OWNED[] = {
    "TERRAIN", "OVERLAY", "SMUDGE", "STRUCTURES", "UNITS", "INFANTRY",
    /* [Waypoints] joins the owned sections now that the editor can place them. It was
       passed through untouched before, which was right while nothing here could change
       it -- and would have silently discarded every start the moment something could. */
    "Waypoints"
};

bool edit_section_is_owned(const char* name)
{
    /* [Triggers] is owned ONLY once the editor has changed one. An untouched mission
       keeps its own line order, its own spacing and its own comments -- which is the
       whole reason the writer copies a source through instead of regenerating it. */
    if (g_trigDirty && !strcasecmp(name, "Triggers")) return true;
    /* Same rule for the zones: untouched, the mission keeps its own 4,000-odd lines in
       their own order; touched, they are ours. */
    if (g_zoneDirty && !strcasecmp(name, "CellTriggers")) return true;
    /* And for the teams. Note Write_INI also does ini.Clear("Teams") to wipe the legacy
       section name (teamtype.cpp:409); nothing in the shipped set has one, so the
       passthrough would carry a stale [Teams] through if one ever appeared. */
    if (g_teamDirty && !strcasecmp(name, "TeamTypes")) return true;
    /* The Enhanced sections are entirely ours -- no shipped mission has them -- but they
       are still only claimed once something is in them, so a mission the editor merely
       opened does not gain two empty sections. */
    if (g_enhDirty && (!strcasecmp(name, "EnhancedScript") ||
                       !strcasecmp(name, "EnhancedZones"))) return true;
    for (int i = 0; i < EDIT_OWNED_N; i++) {
        const char* a = EDIT_OWNED[i];
        const char* b = name;
        while (*a && *b && toupper((unsigned char)*a) == toupper((unsigned char)*b)) { a++; b++; }
        if (!*a && !*b) return true;
    }
    return false;
}

/* Infantry stand on one of five sub-cell positions (StoppingCoordAbs): the centre and
   four quincunx spots. SimObject carries the world position, not the index, so the index
   is recovered from the fractional part -- which is exact, because whatever put the man
   there stood him on one of those five points: the brain reading a mission, or
   edit_place_q putting one down. The quincunx is the one table above, not a second copy
   of it. */
int edit_subcell_of(float wx, float wz, int cx, int cy)
{
    const float fx = wx - (float)cx, fz = wz - (float)cy;
    int best = 0; float bd = 1e9f;
    for (int i = 0; i < 5; i++) {
        const float dx = fx - EDIT_SUBCELL_X[i], dz = fz - EDIT_SUBCELL_Z[i];
        const float d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

/* MOVING AN OBJECT MUST NOT DETACH ITS TRIGGER.
 *
 * The key is house|type|CELL, which is what identifies an object in an INI -- and the
 * cell is exactly the part a move changes. Without this, dragging a tagged building two
 * cells left silently dropped the trigger it carried and the order it had, and the map
 * saved as if it never had them. On a scripted mission that is the difference between a
 * mission that works and one that quietly does nothing.
 *
 * So the entry follows the object. */
void edit_prior_rekey(const char* house, const char* type, int fromCell, int toCell)
{
    char from[64], to[64];
    edit_prior_key(from, sizeof from, house, type, fromCell);
    edit_prior_key(to,   sizeof to,   house, type, toCell);
    for (size_t i = 0; i < g_editPrior.size(); i++)
        if (!strcmp(g_editPrior[i].key, from)) {
            snprintf(g_editPrior[i].key, sizeof g_editPrior[i].key, "%s", to);
            return;
        }
}

/* AND ERASING ONE MUST NOT LEAVE ITS TRIGGER BEHIND.
 *
 * The same key, the other direction. An entry whose object is gone is not inert: it is
 * house|type|cell, so the next object of that type placed on that cell for that house
 * silently picks up the dead one's order and trigger. Undo is unaffected -- the delete
 * snapshot carries the whole table, so the entry comes back with the object.
 *
 * TWO IDENTICAL OBJECTS CAN SHARE A CELL. edit_cell_ok refuses a footprint only over
 * BUILDING and TERRAIN, so a second rifleman of the same house may stand on the first,
 * and the two share one key. The entry therefore goes only once the LAST of them has,
 * which is why this is called after the erase rather than before it. */
void edit_prior_drop(const char* house, const char* type, int cell)
{
    for (size_t i = 0; i < g_objects.size(); i++)
        if (!strcmp(g_objects[i].house, house) && !strcmp(g_objects[i].type, type) &&
            g_objects[i].cy * edit_ini_w() + g_objects[i].cx == cell) return;
    char key[64];
    edit_prior_key(key, sizeof key, house, type, cell);
    for (size_t i = 0; i < g_editPrior.size(); i++)
        if (!strcmp(g_editPrior[i].key, key)) {
            g_editPrior.erase(g_editPrior.begin() + i);
            return;
        }
}

/* ATTACH A RULE TO AN OBJECT.
 *
 * The trigger is the trailing field on a STRUCTURES / UNITS / INFANTRY line, and the
 * editor already remembers each object's own trigger and order in the prior table so a
 * shipped mission keeps them. Tagging is therefore a write INTO that table rather than a
 * new field on SimObject: the writer already reads from there, so nothing downstream has
 * to learn about this.
 *
 * 705 structures, 296 infantry and 111 vehicles carry one across the campaign, and they
 * come in groups -- mean 4.1 objects per trigger -- so this is a gesture you repeat, not
 * a property you set once.
 */
void edit_set_object_trigger(int idx, const char* trig)
{
    if (idx < 0 || idx >= (int)g_objects.size()) return;
    const SimObject& o = g_objects[idx];
    char key[64];
    edit_prior_key(key, sizeof key, o.house, o.type, o.cy * edit_ini_w() + o.cx);
    for (size_t i = 0; i < g_editPrior.size(); i++)
        if (!strcmp(g_editPrior[i].key, key)) {
            snprintf(g_editPrior[i].trig, sizeof g_editPrior[i].trig, "%s",
                     trig && *trig ? trig : "None");
            return;
        }
    /* No entry yet: an object the editor placed, which has no history. Give it one so
       the tag has somewhere to live. */
    EditPrior e;
    memset(&e, 0, sizeof e);
    snprintf(e.key,   sizeof e.key,   "%s", key);
    /* The same default the writer would have given it, so the tag does not silently
       change its behaviour as a side effect of being tagged. */
    snprintf(e.order, sizeof e.order, "%s", edit_default_order(o.type));
    snprintf(e.trig,  sizeof e.trig,  "%s", trig && *trig ? trig : "None");
    g_editPrior.push_back(e);
}

/* How many objects carry this rule. */
int edit_tagged_count(int t)
{
    if (t < 0 || t >= (int)g_triggers.size()) return 0;
    int n = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const char* tr = edit_trigger_for(g_objects[i]);
        if (tr && !strcasecmp(tr, g_triggers[t].name)) n++;
    }
    return n;
}

void edit_read_overlay_extra(const char* path)
{
    g_ovExtra.clear();
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[512];
    bool in = false;
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { in = !strncasecmp(p, "[OVERLAY]", 9); continue; }
        if (!in || *p == ';' || *p == '\r' || *p == '\n' || !*p) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        const int cell = atoi(p);
        char nm[16];
        snprintf(nm, sizeof nm, "%s", eq + 1);
        for (char* e = nm + strlen(nm);
             e > nm && (e[-1] == '\r' || e[-1] == '\n' || e[-1] == ' '); ) *--e = 0;
        if (cell < 0 || cell >= EDIT_GRID_MAX || !nm[0]) continue;
        bool known = false;
        for (int i = 0; i < 5 && !known; i++) if (!strcasecmp(nm, WALL_NAME[i])) known = true;
        if (!known && (nm[0] == 'T' || nm[0] == 't') && (nm[1] == 'I' || nm[1] == 'i')) {
            /* TI1..TI12 and nothing else -- a name merely starting "TI" is not enough. */
            const int n = atoi(nm + 2);
            if (n >= 1 && n <= 12) known = true;
        }
        if (known) continue;
        OverlayExtra e;
        e.cell = cell;
        snprintf(e.name, sizeof e.name, "%s", nm);
        g_ovExtra.push_back(e);
    }
    fclose(f);
    if (!g_ovExtra.empty())
        fprintf(stderr, "edit: carrying %d overlay cell%s the editor does not model "
                        "(crates, concrete, field decoration)\n",
                (int)g_ovExtra.size(), g_ovExtra.size() == 1 ? "" : "s");
}

/* THE TWO OpenCNC3D-OWNED [Basic] KEYS, read for the map being opened.
 *
 * OpenCNC3DKind says whether the map belongs in the User Maps list or the skirmish one.
 * OpenCNC3DSmooth says the rung tool is unlocked on it because somebody has already painted
 * smooth ground here -- see g_elevIniUnlock.
 *
 * BOTH, WHICH IS WHY THE EARLY `break` IS GONE. It stopped at the first key found, so
 * whichever of the two came second in the file was never read.
 *
 * IT ASSIGNS THE LIVE FLAG AS WELL AS THE LATCH, and that is what stops the previous
 * map's unlock standing over this one: this runs on every editor load -- the first boot,
 * OPEN, NEW's donor reload, and the round trip through PLAY -- before anything can look
 * at the flag.
 *
 * THE WHOLE KEY AND ITS '=' ARE MATCHED (edit_ini_value), never a prefix of it: every
 * key of ours starts with the same nine letters, so a prefix compare would read an
 * OpenCNC3DSmooth line as OpenCNC3DKind and turn a multiplayer map into a single one.
 *
 * Maps saved by earlier builds spell the two keys CNC3DKind and CNC3DSmooth. Each is
 * read only when the key above is absent, and a save writes only the keys above. */
const char* edit_ini_value(const char* p, const char* key)
{
    const size_t n = strlen(key);
    if (strncasecmp(p, key, n)) return NULL;
    p += n;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '=') return NULL;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

void edit_read_kind(const char* path)
{
    g_mapIsMulti = 0;
    g_elevIniUnlock = false;
    g_elevSmoothUnlock = false;
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[1024];
    bool inBasic = false;
    int kind = -1, kindEarlier = -1, smooth = -1, smoothEarlier = -1;
    while (fgets(line, sizeof line, f)) {
        const char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { inBasic = !strncasecmp(p, "[BASIC]", 7); continue; }
        if (!inBasic) continue;
        const char* v;
        if      ((v = edit_ini_value(p, "OpenCNC3DKind")))   kind          = strstr(v, "Multi") ? 1 : 0;
        else if ((v = edit_ini_value(p, "OpenCNC3DSmooth"))) smooth        = strchr(v, '1') ? 1 : 0;
        else if ((v = edit_ini_value(p, "CNC3DKind")))       kindEarlier   = strstr(v, "Multi") ? 1 : 0;
        else if ((v = edit_ini_value(p, "CNC3DSmooth")))     smoothEarlier = strchr(v, '1') ? 1 : 0;
    }
    fclose(f);
    if (kind < 0)   kind   = kindEarlier;
    if (smooth < 0) smooth = smoothEarlier;
    g_mapIsMulti = (kind == 1) ? 1 : 0;
    g_elevIniUnlock = (smooth == 1);
    g_elevSmoothUnlock = g_elevIniUnlock;
}

/* THE MAP'S OWN NAME, out of [Basic] Name=. The map-list parser reads the same key for
   every map in the folder; this reads it for the ONE map that is open, which is the copy
   the title strip shows and SAVE writes back.
 *
 * Call it AFTER g_editScen is set. Every map the cartridge ships and every map this
 * editor has written so far carries its own SLOT NAME in that key -- Name=USER03 -- and
 * that is not a name, it is the file repeated. Telling the two apart needs the slot, and
 * leaving the title empty in that case is what makes the strip fall back to the slot
 * instead of printing it twice. */
void edit_read_title(const char* path)
{
    g_editTitle[0] = 0;
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[512];
    bool inBasic = false;
    while (fgets(line, sizeof line, f)) {
        const char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { inBasic = !strncasecmp(p, "[BASIC]", 7); continue; }
        if (!inBasic) continue;
        if (strncasecmp(p, "Name=", 5)) continue;
        snprintf(g_editTitle, sizeof g_editTitle, "%s", p + 5);
        break;
    }
    fclose(f);
    edit_title_trim(g_editTitle);
    if (!strcasecmp(g_editTitle, g_editScen)) g_editTitle[0] = 0;
}

void edit_read_prior(const char* path)
{
    g_editPrior.clear();
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[2048];
    int sect = 0;   /* 1 structures, 2 units, 3 infantry */
    while (fgets(line, sizeof line, f)) {
        const char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') {
            sect = 0;
            if (!strncasecmp(p, "[STRUCTURES]", 12)) sect = 1;
            else if (!strncasecmp(p, "[UNITS]", 7))  sect = 2;
            else if (!strncasecmp(p, "[INFANTRY]", 10)) sect = 3;
            continue;
        }
        if (!sect) continue;
        const char* eq = strchr(p, '=');
        if (!eq) continue;

        char house[24] = {0}, type[24] = {0}, order[24] = {0}, trig[24] = {0};
        int health = 0, cell = -1, face = 0, sub = 0, got = 0;
        if (sect == 1)
            got = sscanf(eq + 1, "%23[^,],%23[^,],%d,%d,%d,%23[^,\r\n]",
                         house, type, &health, &cell, &face, trig);
        else if (sect == 2)
            got = sscanf(eq + 1, "%23[^,],%23[^,],%d,%d,%d,%23[^,],%23[^,\r\n]",
                         house, type, &health, &cell, &face, order, trig);
        else
            got = sscanf(eq + 1, "%23[^,],%23[^,],%d,%d,%d,%23[^,],%d,%23[^,\r\n]",
                         house, type, &health, &cell, &sub, order, &face, trig);
        if (got < 4 || cell < 0) continue;

        EditPrior e;
        edit_prior_key(e.key, sizeof e.key, house, type, cell);
        snprintf(e.order, sizeof e.order, "%s", order[0] ? order : "Guard");
        snprintf(e.trig,  sizeof e.trig,  "%s", trig[0]  ? trig  : "None");
        g_editPrior.push_back(e);
    }
    fclose(f);
    fprintf(stderr, "edit: remembered the order and trigger of %d objects\n",
            (int)g_editPrior.size());
}

void edit_emit_owned(FILE* out)
{
    const int n = (int)g_objects.size();

    edit_emit_waypoints(out);
    if (g_trigDirty) edit_emit_triggers(out);
    if (g_zoneDirty) edit_emit_zones(out);
    if (g_teamDirty) edit_emit_teams(out);
    if (g_enhDirty) enh_emit(out);

    fputs("\r\n[TERRAIN]\r\n", out);
    for (int i = 0; i < n; i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_TERRAIN) continue;
        fprintf(out, "%d=%s,None\r\n", o.cy * edit_ini_w() + o.cx, o.type);
    }

    /* Walls and tiberium are OVERLAY cells and never reach g_objects -- the brain emits
       them on their own channels and cnc_eyes keeps them in g_walls and g_tib. Writing
       only g_objects here would drop every wall and every tiberium field on the map. */
    fputs("\r\n[OVERLAY]\r\n", out);
    for (size_t i = 0; i < g_walls.size(); i++)
        /* .owner is the CellClass owner -- "None" for anything a scenario painted in --
           NOT the wall type. Writing it turned all 42 sandbags into None on the first
           round trip. The type is .kind, an index into the engine's own five, and
           WALL_NAME is already in this file. */
        fprintf(out, "%d=%s\r\n", g_walls[i].y * edit_ini_w() + g_walls[i].x,
                WALL_NAME[g_walls[i].kind]);
    for (size_t i = 0; i < g_tib.size(); i++) {
        /* ONE ROW PER CELL. A CellClass holds a single Overlay, so two rows on one key
           are two answers to one question and whichever is read last wins by accident.
           The wall is written above and the wall wins: it is the thing standing on the
           cell, and the tiberium brush refuses to paint onto one. The guard is for a
           document that already holds both, which the wall tool can still make. */
        bool walled = false;
        for (size_t k = 0; k < g_walls.size() && !walled; k++)
            if (g_walls[k].x == g_tib[i].x && g_walls[k].y == g_tib[i].y) walled = true;
        if (walled) continue;
        fprintf(out, "%d=TI%d\r\n", g_tib[i].y * edit_ini_w() + g_tib[i].x,
                (int)g_tib[i].kind + 1);
    }
    /* And the ones the editor does not model, unless it has since put something of its
       own on that cell. */
    for (size_t i = 0; i < g_ovExtra.size(); i++) {
        const int cx = g_ovExtra[i].cell % edit_ini_w(),
                  cy = g_ovExtra[i].cell / edit_ini_w();
        bool taken = false;
        for (size_t k = 0; k < g_walls.size() && !taken; k++)
            if (g_walls[k].x == cx && g_walls[k].y == cy) taken = true;
        for (size_t k = 0; k < g_tib.size() && !taken; k++)
            if (g_tib[k].x == cx && g_tib[k].y == cy) taken = true;
        if (!taken)
            fprintf(out, "%d=%s\r\n", g_ovExtra[i].cell, g_ovExtra[i].name);
    }

    /* SMUDGE NAMES ARE A TABLE, NOT A FORMULA.
     *
     * This wrote "SC%d" with type+1 for every smudge, and the type is the engine's raw
     * SmudgeType enum: craters 0-5, scorches 6-11, bibs 12-14 (defines.h:1379-1393,
     * names in sdata.cpp). So a crater was written as a scorch, a scorch under a name
     * six too high, and a bib as "SC13". The engine's From_Name does not know those
     * names, so it DROPPED them -- and 25 of the 100 shipped missions carry authored
     * craters and scorches, every one of which was destroyed by opening the map and
     * saving it. Measured on SCB06EC: nine authored smudges in, nine wrong names out.
     *
     * The line beside this one is why it went unnoticed. The brain normalises tiberium
     * on the way out (Overlay - OVERLAY_TIBERIUM1, dllinterface.cpp:8407) so "TI%d" with
     * kind+1 is correct there; it does NOT normalise the smudge (:8509), and the two
     * lines look identical.
     *
     * BIBS ARE NOT WRITTEN AT ALL. They are the aprons the engine lays under a building
     * by itself, and no shipped mission authors one -- all 221 authored smudges in the
     * campaign are CR1 or SC1..SC6. Writing them back would freeze an engine-derived
     * decoration into the file, so moving the building later would leave its apron
     * behind under nothing. */
    static const char* const SMUDGE_NAME[] = {
        "CR1", "CR2", "CR3", "CR4", "CR5", "CR6",
        "SC1", "SC2", "SC3", "SC4", "SC5", "SC6",
        "BIB1", "BIB2", "BIB3"
    };
    static const int SMUDGE_NAME_N = (int)(sizeof SMUDGE_NAME / sizeof SMUDGE_NAME[0]);
    static const int SMUDGE_FIRST_BIB = 12;

    fputs("\r\n[SMUDGE]\r\n", out);
    for (size_t i = 0; i < g_smudges.size(); i++) {
        const int t = (int)g_smudges[i].type;
        if (t < 0 || t >= SMUDGE_NAME_N) continue;   /* not a smudge this engine has */
        if (t >= SMUDGE_FIRST_BIB) continue;         /* the engine lays its own bibs */
        const int cell = g_smudges[i].y * edit_ini_w() + g_smudges[i].x;
        fprintf(out, "%d=%s,%d,%d\r\n", cell, SMUDGE_NAME[t], cell,
                (int)g_smudges[i].data);
    }

    int k = 0;
    fputs("\r\n[STRUCTURES]\r\n", out);
    for (int i = 0; i < n; i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING) continue;
        fprintf(out, "%03d=%s,%s,%d,%d,%d,%s\r\n", k++, o.house, o.type,
                edit_health_of(o), o.cy * edit_ini_w() + o.cx, o.face < 0 ? 0 : o.face,
                edit_trigger_for(o));
    }

    k = 0;
    fputs("\r\n[UNITS]\r\n", out);
    for (int i = 0; i < n; i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_UNIT) continue;
        fprintf(out, "%03d=%s,%s,%d,%d,%d,%s,%s\r\n", k++, o.house, o.type,
                edit_health_of(o), o.cy * edit_ini_w() + o.cx, o.face < 0 ? 0 : o.face,
                edit_order_for(o), edit_trigger_for(o));
    }

    k = 0;
    fputs("\r\n[INFANTRY]\r\n", out);
    for (int i = 0; i < n; i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_INFANTRY) continue;
        fprintf(out, "%03d=%s,%s,%d,%d,%d,%s,%d,%s\r\n", k++, o.house, o.type,
                edit_health_of(o), o.cy * edit_ini_w() + o.cx,
                edit_subcell_of(o.wx, o.wz, o.cx, o.cy),
                edit_order_for(o), o.face < 0 ? 0 : o.face, edit_trigger_for(o));
    }
}

/* Copy src to dst, swapping the owned sections for what the editor holds. Returns the
   number of objects written, or -1. */
int edit_write_ini(const char* src, const char* dst)
{
    FILE* in = fopen(src, "rb");
    if (!in) { fprintf(stderr, "edit: cannot read %s\n", src); return -1; }
    FILE* out = fopen(dst, "wb");
    if (!out) { fclose(in); fprintf(stderr, "edit: cannot write %s\n", dst); return -1; }

    char line[2048];
    bool skipping = false, emitted = false, inBasic = false, wroteKind = false;
    bool inMap = false, wroteName = false;
    /* Does [MAP] already carry OpenCNC3DTheater? Asked before the copy starts, because
       the line can come after an earlier spelling of the same key. */
    bool mapHasTheater = false;
    while (fgets(line, sizeof line, in)) {
        const char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { inMap = !strncasecmp(p, "[MAP]", 5); continue; }
        if (inMap && edit_ini_value(p, "OpenCNC3DTheater")) { mapHasTheater = true; break; }
    }
    rewind(in);
    inMap = false;
    while (fgets(line, sizeof line, in)) {
        const char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') {
            char name[64]; int j = 0;
            const char* q = p + 1;
            while (*q && *q != ']' && j < (int)sizeof name - 1) name[j++] = *q++;
            name[j] = 0;
            /* THE MAP'S KIND, kept in [BASIC]. Singleplayer maps are offered by the
               game's User Maps screen; multiplayer ones show up in the skirmish map
               list. The engine ignores a key it does not know, so this rides along in
               the mission's own file rather than in a sidecar that can go missing. */
            /* THE MAP'S NAME, owned the same way. A map the editor renamed must say so
               in the document, because [Basic] Name= is the only place anything looks:
               this editor's OPEN MAP browser and the game's own User Maps list both read
               it, and the FILE cannot carry the name (the game finds user maps by
               probing USER00..USER99). A source whose [Basic] had no Name= at all gets
               one here, at the end of the section. */
            if (inBasic && !wroteName) {
                fprintf(out, "Name=%s\r\n", edit_map_title());
                wroteName = true;
            }
            if (inBasic && !wroteKind) {
                fprintf(out, "OpenCNC3DKind=%s\n", g_mapIsMulti ? "Multi" : "Single");
                /* THE SMOOTH-BRUSH UNLOCK, owned exactly as the tag below is: written
                   only while it is true, and any older copy dropped further down, so a
                   map that has never been smoothed keeps a file with no line in it. */
                if (g_elevSmoothUnlock) fprintf(out, "OpenCNC3DSmooth=1\n");
                /* THE ENHANCED TAG. Written only when the map really has Enhanced rules,
                   and REMOVED when the last one is deleted -- a map that claims to need
                   an engine it does not need would be refused for nothing. The 1995
                   engine ignores the key; what it cannot ignore is that the carriers
                   would never fire, which is why the claim has to be honest. */
                if (!g_enh.empty()) fprintf(out, "Enhanced=1\n");
                wroteKind = true;
            }
            inBasic = (!strcasecmp(name, "BASIC"));
            inMap = (!strcasecmp(name, "MAP"));
            skipping = edit_section_is_owned(name);
            if (skipping && !emitted) { edit_emit_owned(out); emitted = true; }
            /* THE MAP'S STRIDE, stated where the brain reads it: a big map carries
               [MAP] Version=1 (display.cpp:1297) so its cell numbers and its sparse
               .BIN are read on the 128 grid. The key is owned like OpenCNC3DKind is --
               written to MATCH the document and any stale copy dropped -- because a
               map whose file and whose cells disagree about the stride is corrupted
               silently, cell by cell. A legacy map's [MAP] passes through untouched
               (no shipped mission carries the key, and the byte-identity gate holds). */
            if (inMap && edit_map_big()) {
                fputs(line, out);
                fputs("Version=1\r\n", out);
                continue;
            }
        }
        /* The name is rewritten WHERE IT STOOD rather than dropped and re-appended:
           Name= is usually the first line of [Basic] on a shipped mission, and moving it
           to the bottom would churn every mission file the editor ever opens for no
           reason. A second copy, if a file somehow carried one, is dropped. */
        if (inBasic && !strncasecmp(p, "Name", 4) && p[4] == '=') {
            if (!wroteName) {
                fprintf(out, "Name=%s\r\n", edit_map_title());
                wroteName = true;
            }
            continue;
        }
        /* Drop any previous copy of the key rather than accumulating them. */
        if (inBasic && edit_is_kind_line(p)) continue;
        if (inBasic && !strncasecmp(p, "Enhanced", 8) && p[8] == '=') continue;
        if (inMap && !strncasecmp(p, "Version=", 8)) continue;
        /* The theater key in its earlier spelling is written back in the current one,
           unless the section already carries the current one, which then stands. */
        if (inMap && edit_ini_value(p, "CNC3DTheater")) {
            if (!mapHasTheater) {
                const char* v = edit_ini_value(p, "CNC3DTheater");
                fprintf(out, "OpenCNC3DTheater=%s", v);
                const size_t vl = strlen(v);
                if (!vl || v[vl - 1] != '\n') fputs("\r\n", out);
            }
            continue;
        }
        if (!skipping) fputs(line, out);
    }
    if (inBasic && !wroteName) {
        fprintf(out, "Name=%s\r\n", edit_map_title());
        wroteName = true;
    }
    if (inBasic && !wroteKind) {
        fprintf(out, "OpenCNC3DKind=%s\n", g_mapIsMulti ? "Multi" : "Single");
        if (g_elevSmoothUnlock) fprintf(out, "OpenCNC3DSmooth=1\n");
        if (!g_enh.empty()) fprintf(out, "Enhanced=1\n");
    }
    /* A source file with none of the owned sections still needs them. */
    if (!emitted) edit_emit_owned(out);
    fclose(in);
    fclose(out);

    int n = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const ObjKind k = g_objects[i].kind;
        if (k == K_BUILDING || k == K_UNIT || k == K_INFANTRY || k == K_TERRAIN) n++;
    }
    fprintf(stderr, "edit: wrote %s -- %d objects, %d walls, %d tiberium, %d smudges\n",
            dst, n, (int)g_walls.size(), (int)g_tib.size(), (int)g_smudges.size());
    return n;
}

/* The terrain, as the engine reads it. A legacy map is the dense 8192-byte form,
   byte for byte what it always was. A big map is written in the ONLY form the brain's
   Read_Binary_Big parses: {u16 cell, u8 template, u8 icon} records, little-endian,
   ascending, clear cells omitted -- the same bytes Write_Binary_Big itself would
   produce (map.cpp:1286). A dense 32768-byte file here would not be a format choice,
   it would be a map the engine misreads record by record. */
bool edit_write_bin(const char* dst)
{
    if (!g_editHaveBin) { fprintf(stderr, "edit: no .BIN was loaded; not writing one\n"); return false; }
    FILE* f = fopen(dst, "wb");
    if (!f) { fprintf(stderr, "edit: cannot write %s\n", dst); return false; }
    if (!edit_map_big()) {
        for (int i = 0; i < 64 * 64; i++) { fputc(g_editTmpl[i], f); fputc(g_editIcon[i], f); }
        fclose(f);
        fprintf(stderr, "edit: wrote %s (8192 bytes)\n", dst);
        return true;
    }
    /* THIS FORMAT CANNOT EXPRESS A MAP BIGGER THAN ITS OWN STRIDE, and it has no way to
       say so in the file. Its key is sixteen bits and its cells are read back at 128, so
       a wider document written here would come back as ground somewhere else entirely,
       record by record, with nothing anywhere reporting it. Refuse instead: the XL format
       exists for maps past this point and this editor does not write it yet. */
    if (g_editBinW > C3D_INI_STRIDE || g_editBinH > C3D_INI_STRIDE) {
        fclose(f);
        remove(dst);
        fprintf(stderr, "edit: this map is %dx%d and the big-map .BIN can only express %d "
                        "square. Not writing one, because the cells would be read back as "
                        "different ground.\n",
                g_editBinW, g_editBinH, C3D_INI_STRIDE);
        return false;
    }
    int recs = 0;
    for (int cy = 0; cy < g_editBinH; cy++)
        for (int cx = 0; cx < g_editBinW; cx++) {
            const int i = cy * g_editBinW + cx;
            /* 255 is TEMPLATE_NONE and 0 is TEMPLATE_CLEAR1; Read_Binary_Big prefills
               every cell clear, so neither is stored -- exactly its writer's rule. */
            if (g_editTmpl[i] == 255 || g_editTmpl[i] == 0) continue;
            /* THE KEY IS AT THE FORMAT'S STRIDE, NOT THE DOCUMENT'S. They are both 128
               for every big map this editor loads today, so emitting the bare index was
               right by coincidence rather than by construction; spelling the conversion
               out is what keeps it right if a document ever arrives at another width. */
            const int key = cy * C3D_INI_STRIDE + cx;
            fputc(key & 255, f); fputc((key >> 8) & 255, f);
            fputc(g_editTmpl[i], f); fputc(g_editIcon[i], f);
            recs++;
        }
    fclose(f);
    fprintf(stderr, "edit: wrote %s (%d records, %d bytes, Version=1 sparse)\n",
            dst, recs, recs * 4);
    return true;
}

/* The heightmap, 65x65 raw bytes -- the .HGT the bake reads with --heights.
 *
 * Written only when the elevation tool has actually been used. A map whose heights came
 * off the cartridge should keep them BYTE FOR BYTE: writing an untouched heightmap back
 * out would be harmless today and a slow way to lose fidelity the first time anything in
 * this path rounds differently. */
bool edit_write_hgt(const char* dst)
{
    if (!g_elevTouched) return false;
    const size_t corners = (size_t)(g_gridW + 1) * (size_t)(g_gridH + 1);
    if (g_pack.corner.size() < corners) {
        fprintf(stderr, "edit: no heightmap loaded; not writing one\n");
        return false;
    }
    FILE* f = fopen(dst, "wb");
    if (!f) { fprintf(stderr, "edit: cannot write %s\n", dst); return false; }
    /* (W+1)^2 raw bytes: 4225 for a legacy map -- the same file it always was -- and
       16641 for a 128 one; bake5 --heights sizes from the file. */
    fwrite(&g_pack.corner[0], 1, corners, f);
    fclose(f);
    fprintf(stderr, "edit: wrote %s (%zu bytes)\n", dst, corners);
    return true;
}

/* Aim at the middle of the SCREEN, not the middle of the map. That exercises the whole
   round trip the interactive cursor uses -- pixel in, cell out, cell drawn back at the
   same pixel -- and a cursor that lands anywhere but the centre of the picture is a
   visible failure rather than a subtle one. A map cell chosen by index proves only that
   something drew somewhere. */
/* Arm something and put one down. This runs BEFORE draw_frame, because an object pushed
   after the frame is drawn is an object that does not appear in it -- which is how the
   first version of this proof came out showing a cursor and a footprint over bare
   ground and no building at all. */
void edit_shot_prepare(int fbw, int fbh)
{
    if (!g_editOn) return;
    edit_update_hover((float)fbw * 0.5f, (float)fbh * 0.5f, fbw, fbh);
    if (g_editArmed < 0 && g_editOverMap) {
        g_editArmed = 0;                                   /* FACT */
        /* Walk outward from the centre of the screen for ground this will actually go
           on. The point of the shot is to show a placement AND a refusal, and the
           centre of the picture is as likely to be sea as anything else. */
        const int t0x = g_editCellX, t0y = g_editCellY;
        bool put = false;
        for (int r = 0; r <= 12 && !put; r++)
            for (int dy = -r; dy <= r && !put; dy++)
                for (int dx = -r; dx <= r && !put; dx++) {
                    if (r && abs(dx) != r && abs(dy) != r) continue;   /* ring only */
                    put = edit_place_q(t0x + dx, t0y + dy, true);
                }
        if (!put)
            fprintf(stderr, "edit: no buildable ground within 12 cells of %d,%d\n",
                    t0x, t0y);
        edit_place_q(t0x, t0y, false);   /* the one refusal worth printing */
        /* Leave the cursor where the centre pointed, which on this map straddles the
           shore -- so the footprint shows green and red cells side by side rather than
           one uniform verdict. */
        g_editCellX = t0x;
        g_editCellY = t0y;
    }
}

/* A MINIMAL INI FOR A MAP THAT HAS NONE.
 *
 * edit_write_ini copies a source through and swaps the sections it owns, which is what
 * preserves the mission briefing, the triggers and the AI base list on a shipped mission. A map
 * made from scratch has no source to preserve, and copying the DONOR mission's would
 * give it somebody else's briefing and win condition.
 *
 * So a new map gets a header of its own. These are the same values the browser editor
 * writes, for the same reason: nothing in this editor edits houses, credits or
 * triggers, so they are stated plainly rather than left absent for the engine to guess
 * at. Only the sections edit_write_ini does NOT own are written here -- it appends the
 * rest itself.
 *
 * SO THE MISSING [OVERLAY] IS NOT THE MISSING TIBERIUM. This seed carries no [OVERLAY],
 * no [TERRAIN], no [STRUCTURES] and no [SMUDGE], and it should not: all of those are
 * owned sections, and the writer appends every one of them from the document a moment
 * later. This file is only ever read back by edit_write_ini itself, which drops the
 * owned sections it finds and emits its own in their place. A new map has no tiberium
 * because nothing in this editor can put a cell of it down, not because a heading is
 * missing here.
 */
bool edit_write_seed_ini(const char* dst)
{
    FILE* f = fopen(dst, "wb");
    if (!f) { fprintf(stderr, "edit: cannot write %s\n", dst); return false; }
    const int   thidx  = eui_theater_index(g_pack.theater);
    const char* thname = EUI_THEATERS[thidx];
    /* The TD brain has four theaters and SNOW is not one of them: a snow map says
       Theater=WINTER to the engine (same template set, same land data) and carries
       OpenCNC3DTheater=SNOW for the pipeline and the editor, which read it first. */
    const char* thbrain = (thidx == 3) ? "WINTER"
                        : (thidx == 4) ? "DESERT" : thname;
    fprintf(f, "; Written by the OpenCNC3D map editor. Cells are y*%d + x.\r\n",
            edit_ini_w());
    fprintf(f, "[Basic]\r\n");
    /* The map's own name if it has been given one, and its slot if it has not. Both
       lists that show a user map read this key and nothing else. */
    fprintf(f, "Name=%s\r\n", edit_map_title());
    /* WHOSE MISSION THIS IS. [Basic] Player= is the house the engine hands to the human,
       and it is read only in a normal game (scenarioini.cpp:369). A skirmish map keeps the
       key anyway: the value is inert there, and a complete header is worth more than a
       missing line. */
    fprintf(f, "Player=%s\r\n", EUI_HOUSES[g_mapPlayer].key);
    fprintf(f, "CarryOverMoney=0\r\nBuildLevel=7\r\nTheme=No theme\r\n");
    fprintf(f, "Intro=x\r\nBrief=x\r\nAction=x\r\nWin=x\r\nLose=x\r\nPercent=0\r\n");
    fprintf(f, "OpenCNC3DKind=%s\r\n", g_mapIsMulti ? "Multi" : "Single");
    if (g_elevSmoothUnlock) fprintf(f, "OpenCNC3DSmooth=1\r\n");
    fprintf(f, "\r\n[MAP]\r\n");
    /* Version FIRST: the engine reads it before it sizes anything else, and a seeded
       big map with the key missing would be read at the legacy stride. */
    if (edit_map_big()) fprintf(f, "Version=1\r\n");
    /* Theater lives in [MAP] and not in [Basic]; reading it from the wrong section is a
       known trap in this engine and writing it to the wrong one is the same trap. */
    fprintf(f, "Theater=%s\r\n", thbrain);
    fprintf(f, "OpenCNC3DTheater=%s\r\n", thname);
    fprintf(f, "X=%d\r\nY=%d\r\nWidth=%d\r\nHeight=%d\r\n", g_mapX, g_mapY, g_mapW, g_mapH);
    /* A SECTION FOR EVERY HOUSE THE ENGINE HAS. It is not what makes a house exist:
       HouseClass::Read_INI walks HOUSE_FIRST to HOUSE_COUNT and news every one of them,
       taking a default for each key a missing section would have carried
       (house.cpp:1961-2010). What the sections do is make a seeded map STATE its houses
       rather than inherit whatever the defaults happen to be, which is the same reason
       the keys above are written out instead of left absent. */
    for (int h = 0; h < EUI_HOUSE_N; h++) {
        fprintf(f, "\r\n[%s]\r\n", EUI_HOUSES[h].key);
        fprintf(f, "Credits=5000\r\nMaxBuilding=150\r\nMaxUnit=150\r\n");
        fprintf(f, "Allies=%s\r\nEdge=North\r\n", EUI_HOUSES[h].key);
    }
    fprintf(f, "\r\n[Waypoints]\r\n");
    fclose(f);
    fprintf(stderr, "edit: seeded a new %s for %s\n", thname,
            g_editScen);
    return true;
}

void edit_save(void)
{
    if (!g_editOn || !g_editScen[0]) return;
    char src[1024], ini[1024], bin[1024];
    const char* sep = (g_editDir[0] && g_editDir[strlen(g_editDir) - 1] != '/') ? "/" : "";

    /* WHERE A MAP GOES. The cartridge's own missions are read-only source material: a
       map you made is filed in user_maps/ beside them, which is also the folder the
       game's own User Maps list reads. The source to copy through is wherever this
       scenario was LOADED from, so editing a shipped mission and saving it makes a user
       map of it rather than overwriting the cartridge. */
    char dstdir[1024];
    edit_userdir(dstdir, sizeof dstdir);      /* rooted, so a Play cannot nest it */
    edit_make_userdir(dstdir);

    snprintf(src, sizeof src, "%s%s%s.INI", g_editDir, sep, g_editScen);
    {   /* Where this map's own source is: beside the missions if it was opened there,
           in user_maps if it was saved before, and NOWHERE if it was just made -- in
           which case one is seeded rather than inheriting the donor's briefing. */
        FILE* t = fopen(src, "rb");
        if (t) { fclose(t); }
        else {
            snprintf(src, sizeof src, "%s/%s.INI", dstdir, g_editScen);
            t = fopen(src, "rb");
            if (t) fclose(t);
            else if (!edit_write_seed_ini(src)) return;
        }
    }
    snprintf(ini, sizeof ini, "%s/%s.INI", dstdir, g_editScen);
    snprintf(bin, sizeof bin, "%s/%s.BIN", dstdir, g_editScen);
    /* Write the INI through a temporary: the source and the destination are the same
       file, and truncating it before reading it would lose the sections being preserved. */
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s/%s.INI.tmp", dstdir, g_editScen);
    if (edit_write_ini(src, tmp) < 0) {
        edit_toast(EUI_DANGER, "SAVE FAILED", "could not write the mission file");
        return;
    }
    remove(ini);
    if (rename(tmp, ini) != 0) {
        edit_toast(EUI_DANGER, "SAVE FAILED", ini);
        return;
    }
    edit_write_bin(bin);
    /* THE DISK MATCHES THE SCREEN AGAIN, and only here: every earlier return in this
       function is a save that did not happen, and clearing the flag on one of those
       would be the editor promising a file that was never written. */
    g_editDirty = false;
    {
        char what[128], where[200];
        snprintf(what, sizeof what, "SAVED  %s", g_editScen);
        snprintf(where, sizeof where, "%s map in user_maps/  %d objects, %d walls",
                 g_mapIsMulti ? "multiplayer" : "singleplayer",
                 (int)g_objects.size(), (int)g_walls.size());
        edit_toast(EUI_GREEN, what, where);
    }
    {
        char hgt[1024];
        snprintf(hgt, sizeof hgt, "%.*s.HGT", (int)(strlen(ini) - 4), ini);
        edit_write_hgt(hgt);
    }
    /* The autosave clock restarts from EVERY write, manual or not, so pressing SAVE
       pushes the next automatic one a full interval out rather than leaving it due. */
    g_editSavedAt = g_editFrame;
}

/* THE PACK A SCENARIO BOOTS WITH, resolved from the scenario rather than from the
   session. Every editor reboot used to copy the command line's --pack through, which
   was right only while every map in a session shared one theater: playing a WINTER
   user map in a session launched on SCG01EA.pack repainted winter templates against
   the temperate bank -- tt_slot_of answered -1 for most of them and the map came up
   as bald temperate ground.

   The rule is the reskin rule stated at edit_reskin_from_bin: a baked pack of its own
   always wins (campaign scenarios, the donors); otherwise the map borrows its
   THEATER's donor pack, and the theater is read from the map's own INI -- never from
   whatever the session happened to be born with. */
const char* edit_pack_for(const char* dir, const char* scen)
{
    static char buf[1104];
    snprintf(buf, sizeof buf, "%s.pack", scen ? scen : "");
    FILE* f = fopen(buf, "rb");
    if (f) { fclose(f); return buf; }

    int th = 0;
    char ini[1088];
    snprintf(ini, sizeof ini, "%s%s%s.INI", dir ? dir : "",
             (dir && *dir && dir[strlen(dir) - 1] != '/') ? "/" : "",
             scen ? scen : "");
    f = fopen(ini, "rb");
    if (f) {
        char line[256];
        int earlier = -1;
        while (fgets(line, sizeof line, f)) {
            /* OpenCNC3DTheater is the truth when present (snow maps say Theater=WINTER
               to the brain); a plain Theater= only stands until it appears. A map saved
               by an earlier build spells it CNC3DTheater, which stands in for it when it
               is absent. Whole keys, as edit_ini_value matches them: a prefix compare
               reads the value from the wrong column. */
            const char* v;
            if ((v = edit_ini_value(line, "OpenCNC3DTheater"))) {
                th = eui_theater_index(v);
                earlier = -1;
                break;
            }
            if ((v = edit_ini_value(line, "CNC3DTheater")))
                earlier = eui_theater_index(v);
            else if ((v = edit_ini_value(line, "Theater")))
                th = eui_theater_index(v);
        }
        if (earlier >= 0) th = earlier;
        fclose(f);
    }
    snprintf(buf, sizeof buf, "%s.pack", edit_donor_for(th));
    return buf;
}

/* GROW (or shrink) THE LOADED WORLD to a new grid, in place.
 *
 * The pack on screen is the THEATER's tile bank plus a grid of cells pointing into
 * it, so a 128 map borrowing a 64 donor pack is the same trick re-skinning always
 * was -- there just have to BE 128x128 cells to repoint. This is the third place the
 * world grid commits, and it performs exactly the loader's dance (load_pack, "THE
 * COMMIT"): grid, shroud corners, hole table, in that order, so nothing strided by
 * the old dims survives. The caller repaints every cell afterwards (blank map,
 * reskin), which is what makes the borrowed art honest again.
 *
 * The baked CM tint is DROPPED on any resize: it is 4225 corner colours baked against
 * the donor's own relief, there is no honest way to stretch it over a different
 * grid, and an empty tint is the documented pre-PKC draw (plain modulate). A re-bake
 * regenerates it for the map's own heights. */
void edit_set_world_grid(int nw, int nh)
{
    if (nw == g_gridW && nh == g_gridH) return;
    if (nw < 16 || nw > C3D_MAP_MAX || nh < 16 || nh > C3D_MAP_MAX) {
        fprintf(stderr, "edit: refused a %dx%d world (16..%d)\n", nw, nh, C3D_MAP_MAX);
        return;
    }
    const int ow = g_gridW, oh = g_gridH;
    std::vector<PackCell> cells((size_t)nw * (size_t)nh);
    for (int cy = 0; cy < nh; cy++)
        for (int cx = 0; cx < nw; cx++) {
            PackCell c;
            memset(&c, 0, sizeof c);
            c.x = (short)cx; c.y = (short)cy;
            /* Mid-grey until the bake computes a real mean colour: the in-game radar
               plots avg[], and black would read as unexplored. Every set gets the same
               placeholder, so switching terrain art on a fresh grid changes nothing. */
            memset(c.avg, 96, sizeof c.avg);
            if (cx < ow && cy < oh) {
                /* Keep the old cell where one stood at this spot (row-major guess,
                   scan fallback -- the same lookup edit_pack_cell makes). */
                const size_t guess = (size_t)cy * (size_t)ow + (size_t)cx;
                const PackCell* src = NULL;
                if (guess < g_pack.cell.size() &&
                    g_pack.cell[guess].x == cx && g_pack.cell[guess].y == cy)
                    src = &g_pack.cell[guess];
                else
                    for (size_t k = 0; k < g_pack.cell.size(); k++)
                        if (g_pack.cell[k].x == cx && g_pack.cell[k].y == cy) {
                            src = &g_pack.cell[k];
                            break;
                        }
                if (src) c = *src;
            }
            cells[(size_t)cy * nw + cx] = c;
        }
    g_pack.cell.swap(cells);
    g_cellHolesGen++;

    /* Corners: ground level everywhere, the old relief kept where it overlaps. A map
       arriving here is about to be flattened (blank) or re-dressed from its .HGT
       (reskin), so this is a sane interim, not a look. */
    if (!g_pack.corner.empty()) {
        std::vector<unsigned char> corn((size_t)(nw + 1) * (nh + 1), ELEV_RUNG[1]);
        for (int gy = 0; gy <= (oh < nh ? oh : nh); gy++)
            for (int gx = 0; gx <= (ow < nw ? ow : nw); gx++)
                if ((size_t)(gy * (ow + 1) + gx) < g_pack.corner.size())
                    corn[(size_t)gy * (nw + 1) + gx] = g_pack.corner[gy * (ow + 1) + gx];
        g_pack.corner.swap(corn);
    }
    g_pack.cmtint.clear();

    /* THE COMMIT, in the loader's order. */
    g_pack.mapW = nw; g_pack.mapH = nh;
    g_gridW = nw; g_gridH = nh;
    shroud_set_world_grid(nw + 1, nh + 1);
    memset(g_cellHoles, 0, sizeof g_cellHoles);
    for (size_t i = 0; i < g_pack.cell.size(); i++)
        g_cellHoles[g_pack.cell[i].y * nw + g_pack.cell[i].x] = g_pack.cell[i].holes;
    g_terrainBase = (float)ELEV_RUNG[1] * (1.0f / 64.0f);
    g_terrainHTop = g_terrainHBot = 0.0f;
    g_shadeReady = false;
    g_euiRadarDirty = 1;
    fprintf(stderr, "edit: world grid %dx%d -> %dx%d\n", ow, oh, nw, nh);
}

/* A FREE NAME FOR A NEW MAP, from a small known space.
 *
 * USER00..USER99, and the space is the point: the GAME lists user maps by PROBING these
 * names rather than reading the directory, because app/opencnc3d.cpp has to compile for
 * Windows 98 against a freestanding mingw and specops_scan already refuses to drag
 * dirent.h in for exactly that reason. The editor may use dirent -- cnc_eyes is not in
 * that build -- but what it WRITES has to be findable by something that cannot.
 *
 * It also fixes a smaller thing: without this a new map kept whatever name was open, so
 * saving one would file it under a cartridge mission's name. */
void edit_next_user_name(char* out, int n)
{
    char dir[1024];
    edit_userdir(dir, sizeof dir);
    for (int i = 0; i < 100; i++) {
        char path[1200];
        snprintf(path, sizeof path, "%s/USER%02d.INI", dir, i);
        FILE* f = fopen(path, "rb");
        if (f) { fclose(f); continue; }
        snprintf(out, n, "USER%02d", i);
        return;
    }
    snprintf(out, n, "USER99");     /* all taken: reuse the last rather than refuse */
}

/* Byte copy. The copy is the SOURCE the save then writes through, which is what carries
   the mission briefing, the houses, the win/lose conditions and everything else this editor
   does not model across to the new file. Without it a Save As off a cartridge mission
   would land on edit_save's "no source, seed a fresh header" path and quietly throw all
   of that away. */
bool edit_copy_file(const char* src, const char* dst)
{
    FILE* in = fopen(src, "rb");
    if (!in) return false;
    FILE* out = fopen(dst, "wb");
    if (!out) { fclose(in); return false; }
    char buf[8192];
    size_t got;
    bool ok = true;
    while ((got = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, got, out) != got) { ok = false; break; }
    fclose(in);
    if (fclose(out) != 0) ok = false;
    if (!ok) remove(dst);
    return ok;
}

/* Where the map that is open reads its unowned sections from, resolved exactly the way
   edit_save resolves it. Empty when there is no source at all, which is the case for a
   map made from nothing and never saved -- edit_save seeds a header for that one. */
void edit_source_ini(char* out, int n)
{
    out[0] = 0;
    if (!g_editScen[0]) return;
    const char* sep = (g_editDir[0] && g_editDir[strlen(g_editDir) - 1] != '/') ? "/" : "";
    char p[1200];
    snprintf(p, sizeof p, "%s%s%s.INI", g_editDir, sep, g_editScen);
    FILE* f = fopen(p, "rb");
    if (f) { fclose(f); snprintf(out, n, "%s", p); return; }
    char dir[1024];
    edit_userdir(dir, sizeof dir);
    snprintf(p, sizeof p, "%s/%s.INI", dir, g_editScen);
    f = fopen(p, "rb");
    if (f) { fclose(f); snprintf(out, n, "%s", p); }
}

/* Open the dialog, with the map's current name in the field and the slot the copy will
   take resolved and shown. */
void edit_saveas_open(void)
{
    if (!g_editOn) return;
    g_euiMenuOpen = false;
    g_euiModal = MODAL_SAVEAS;
    eui_num_close();
    g_numKind = NAME_MAP;
    g_numRow  = -1;
    /* Seeded with the NAME, never with the slot: USER07 is not a name and offering it
       as one is how a map ends up called USER07 on purpose. */
    snprintf(g_numBuf, sizeof g_numBuf, "%.*s", eui_name_cap(), g_editTitle);
    /* Opened holding the current name, and the first keystroke replaces the lot: the
       cap is already reached, so appending would drop every character typed. */
    g_numPristine = true;
    edit_next_user_name(g_saveasSlot, sizeof g_saveasSlot);
    SDL_StartTextInput();
    fprintf(stderr, "edit: SAVE AS -- the copy will be %s\n", g_saveasSlot);
}

/* Enter, or the SAVE button. */
void edit_saveas_commit(void)
{
    edit_title_trim(g_numBuf);
    if (!g_numBuf[0]) {
        /* Refused the way a name collision is refused: say why and stay open, because
           closing on a blank name would leave the map called USER07 and look like the
           dialog had simply not worked. */
        edit_toast(EUI_DANGER, "THE MAP NEEDS A NAME",
                   "a blank one would leave it reading as its slot");
        return;
    }
    /* The source FIRST, while g_editScen still names the map we are copying FROM. */
    char src[1200];
    edit_source_ini(src, sizeof src);

    char dstdir[1024];
    edit_userdir(dstdir, sizeof dstdir);
    edit_make_userdir(dstdir);

    /* The next free slot, re-resolved at commit rather than trusted from open time:
       a Play or a Trace between the two could have taken it. */
    char slot[32];
    edit_next_user_name(slot, sizeof slot);

    if (src[0]) {
        char seed[1200];
        snprintf(seed, sizeof seed, "%s/%s.INI", dstdir, slot);
        if (!edit_copy_file(src, seed))
            fprintf(stderr, "edit: could not copy %s to %s -- the new map gets a fresh "
                            "header instead of this one's briefing\n", src, seed);
    }

    snprintf(g_editScen,  sizeof g_editScen,  "%s", slot);
    snprintf(g_editTitle, sizeof g_editTitle, "%s", g_numBuf);
    snprintf(g_saveasSlot, sizeof g_saveasSlot, "%s", slot);
    eui_num_close();
    g_euiModal = MODAL_NONE;

    edit_save();        /* toasts SAVED; the one below is the answer to what was asked */
    {
        char what[96], where[200];
        snprintf(what, sizeof what, "SAVED AS  %s", g_editTitle);
        snprintf(where, sizeof where, "%s.INI in user_maps/  --  you are now editing "
                 "this copy", g_editScen);
        edit_toast(EUI_GREEN, what, where);
    }
}

void edit_blank_map(int sizeIdx, int multi)
{
    edit_next_user_name(g_editScen, sizeof g_editScen);
    /* A NEW MAP HAS NO NAME, and must not inherit the donor's. New Map reboots onto a
       cartridge mission for its tile bank, so without this a blank map would arrive
       calling itself "GDI Mission 1" and would be filed under that name. It shows as
       its slot until SAVE AS gives it one. */
    g_editTitle[0] = 0;
    /* WHICH ROW WAS ASKED FOR, held inside the table. The script verb that drives this
       dialog passes the row straight through from a text file and nothing checked it,
       so an out-of-range number read past the end of EUI_SIZES; a longer table does not
       fix that, it only moves where it lands. */
    if (sizeIdx < 0 || sizeIdx >= EUI_SIZE_N) {
        fprintf(stderr, "edit: size row %d does not exist (0..%d); using MEDIUM\n",
                sizeIdx, EUI_SIZE_N - 1);
        sizeIdx = 1;
    }
    const bool custom = (sizeIdx == EUI_SIZE_CUSTOM);
    const int w = custom ? g_newW : EUI_SIZES[sizeIdx].w;
    const int h = custom ? g_newH : EUI_SIZES[sizeIdx].h;
    /* The GRID first: the four legacy presets are playable rectangles inside the
       64x64 grid; the BIG MAP preset is the full 128 grid with its rectangle inset,
       and a TYPED one takes whichever grid its longest side can be numbered on. The
       world must be that size before anything below paints into it. */
    const int grid = custom ? eui_new_grid() : EUI_SIZES[sizeIdx].grid;
    edit_set_world_grid(grid, grid);
    /* The DOCUMENT follows the grid: a new map's .BIN is exactly the world, and the
       blank pass below writes every cell of it. Without this, making a 64 map right
       after a 128 one would leave the document strided at the old width. */
    g_editBinW = g_editBinH = grid;
    g_mapX = (grid - w) / 2;  g_mapY = (grid - h) / 2;
    g_mapW = w;               g_mapH = h;
    g_mapIsMulti = multi;

    g_objects.clear();
    g_walls.clear();
    g_tib.clear();
    g_smudges.clear();
    g_ovExtra.clear();

    /* AND THE SCRIPT, which a blank map plainly does not have.
     *
     * New Map reboots on the donor mission first and then blanks the world, and this
     * only ever blanked the WORLD -- so a brand-new map opened from SCG09EA arrived
     * carrying its nineteen rules, eighteen teams and twenty-nine zone cells, all now
     * pointing at objects that no longer exist. The mission check reported 62 errors on
     * an empty map, which is exactly what it should have reported and is how this was
     * found; worse, touching any one of those rules marked the section dirty and wrote
     * the whole inherited script into the new map's file.
     *
     * g_editPrior goes too: it is the per-object order and trigger table, keyed by
     * house|type|cell, so a newly placed object landing on one of the donor's keys
     * inherited that mission's trigger. */
    g_triggers.clear();  g_trigSel = -1;  g_trigDirty = false;
    g_teams.clear();     g_teamSel = -1;  g_teamOrder = -1;  g_teamMember = 0;
    g_teamDirty = false;
    edit_zones_clear();                   /* g_cellTrig and its dirty flag */
    enh_clear();                          /* rules, counters, zones, selections */
    g_editPrior.clear();
    g_zonePaint = g_tagMode = g_enhPaint = false;

    /* AND THE VERDICTS ABOUT THE MAP THAT WAS OPEN. This lives here rather than beside
       the reboot because edit_request_new has a FAST PATH: when the new map's theater
       already matches the loaded pack there is nothing to reload, so it calls this
       directly and returns, and the reboot's own reset never runs. Temperate is the
       dialog's default, so on a temperate map that fast path is what pressing CREATE
       actually does -- and the blank map came up wearing the previous map's error
       count. Both paths come through here. */
    edit_trace_invalidate();
    g_scriptRowOff = 0;
    g_scriptScroll = 0.0f;

    /* Plain ground everywhere, with the cartridge's own per-cell CLEAR icon so a blank
       map does not visibly tile. */
    int painted = 0;
    if (g_editHaveBin)
        for (int cy = 0; cy < g_editBinH; cy++)
            for (int cx = 0; cx < g_editBinW; cx++)
                if (edit_paint_cell(cx, cy, 255, (cx & 3) | ((cy & 3) << 2))) painted++;
    fprintf(stderr, "edit: blanked %d of %d cells\n", painted, g_editBinW * g_editBinH);

    /* Flat, at rung 1 -- the rung the ladder calls "ground". */
    /* FLAT, AND AT THE HEIGHT THIS PACK CALLS GROUND.
     *
     * The obvious version writes rung 1 (64) into every corner and produces a map that
     * draws pure black. g_terrainBase is the map's own median height, fixed when the
     * pack loaded, and every drawn y is measured from it -- so on a map whose median is
     * 90, flattening to 64 puts the entire world BELOW the sea and the seabed covers it.
     * The ground has to be flattened AND the datum moved with it. */
    if (!g_pack.corner.empty()) {
        for (size_t i = 0; i < g_pack.corner.size(); i++)
            g_pack.corner[i] = ELEV_RUNG[1];
        g_terrainBase = (float)ELEV_RUNG[1] * (1.0f / 64.0f);
        g_terrainHTop = g_terrainHBot = 0.0f;
        g_shadeReady = false;      /* the lighting is derived from the heights */
    }

    /* AND THE BUILDING PAD OVERLAY, the one piece of donor state this list had missed.
     *
     * Every height the renderer draws, and every height the editor's geometry
     * reads, comes through corner_raw, and corner_raw prefers the pad to the map's own
     * corner. The elevation tool's own tier readout does NOT: elev_seed reads
     * g_pack.corner directly, which is exactly why the tools reported themselves working
     * while nothing moved. Until this line the pad was rebuilt only from a brain dump,
     * and a blank map never gets another one, so the last dump's pads stood
     * over ground the elevation tools were writing underneath: a raise or a lower wrote
     * its corners and nothing appeared to move. Raised ground that cannot be modified is
     * one omission, not two.
     *
     * MEASURED on a medium map, sampling all 4096 cells. A new DESERT map came up with
     * 103 cells off the flat, a one rung plateau over x20..34, y15..26, from its donor's
     * thirteen buildings on high ground. It is not a desert fault: a new map in the
     * theater already loaded takes the fast path above and never reboots, so it inherits
     * whatever map was open (61 cells, from a session on the fifth Nod mission), and the
     * three theaters that looked clean were only lucky in their donors carrying no
     * buildings at all. On the 128 grid it is not even stale, it is displaced: a pad
     * written at stride 65 and read back at stride 129 puts the plateau elsewhere again.
     *
     * REBUILT RATHER THAN ZEROED, because the rebuild is what owns these two arrays: it
     * is idempotent, it derives only from the raw corners, and it answers for whatever
     * the object list holds, which here is nothing. It runs AFTER the flatten so that it
     * measures the ground this map actually has, and it leaves g_shadeReady alone, which
     * is right because the line above has already cleared it. */
    terrain_pads_rebuild();

    ah_report_clear();           /* a new document, so no report and no standing arm */
    g_elevSeeded = false;
    g_elevConverted = true;      /* a map made on the ladder is already on it */
    g_elevTouched = true;        /* so its .HGT is written */
    /* AND THE SMOOTH-BRUSH UNLOCK IS THE PREVIOUS MAP'S, so it goes with the previous
       map. This is not covered by the load path: edit_request_new has a FAST PATH that
       never reboots when the new map's theater matches the pack already loaded, so
       edit_read_kind is not called and nothing else would clear it. A blank map is on
       the ladder anyway, which is what the line above says. */
    g_elevSmoothUnlock = g_elevIniUnlock = false;
    elev_seed();
    g_elevConverted = true;

    /* A new map has no starts. A MULTIPLAYER one gets two placed for it, in opposite
       corners of the playable rect: a skirmish map with fewer than two seats cannot be
       played at all, and shipping the blank map in that state would mean every new map
       began broken. They are meant to be moved. */
    edit_waypoints_clear();
    if (multi) {
        const int inset = 4;
        g_waypoint[0] = (g_mapY + inset) * edit_ini_w() + (g_mapX + inset);
        g_waypoint[1] = (g_mapY + h - 1 - inset) * edit_ini_w()
                      + (g_mapX + w - 1 - inset);
    } else {
        g_waypoint[EDIT_WAYPT_HOME] =
            (g_mapY + h / 2) * edit_ini_w() + (g_mapX + w / 2);
    }
    g_waypointArmed = -1;

    g_undo.clear(); g_redo.clear(); g_editLoadedOk = false;
    /* A BLANK DOCUMENT IS NOT UNSAVED WORK. The undo stack is gone with the map it
       belonged to, so the flag derived from it goes too, and the quit warning is
       disarmed with it. */
    g_editDirty = false; g_editQuitAsked = false;
    g_editArmed = -1; g_terrArmed = -1;
    g_euiRadarDirty = 1;
    g_mapListBuilt = false;
    edit_frame_map();
    {
        char sub[160];
        snprintf(sub, sizeof sub, "%s, %dx%d playable, saves as %s",
                 multi ? "multiplayer" : "singleplayer", w, h, g_editScen);
        edit_toast(EUI_GOLD, "NEW MAP", sub);
    }
}

int  g_editOpenReq = 0;
char g_editOpenScen[32] = "";
char g_editOpenDir[1024] = "";
int  g_editNewPending = 0;

/* THE FOLDER TRAVELS WITH THE NAME. Opening used to pass the scenario alone and the
   reboot then looked for it under the session's launch --dir, which is not where the
   USER MAPS tab found it. Passing both is what makes the browser's two tabs actually
   openable, and it is why MapEntry now carries a dir. */
void edit_request_open(const char* scen, const char* dir)
{
    snprintf(g_editOpenScen, sizeof g_editOpenScen, "%s", scen ? scen : "");
    snprintf(g_editOpenDir,  sizeof g_editOpenDir,  "%s", dir  ? dir  : "");
    /* THE REPORT BELONGS TO THE MAP IT WAS MEASURED ON, and opening another one is the
       one way it could outlive its subject. Undo, redo, revert, every elevation stroke
       and a brand new document all cleared it already; OPEN did not, so a fit run on one
       map left its marks standing while a different map came up underneath them. Cleared
       here, at the REQUEST, rather than after the reboot, because the frames between the
       two still draw and the marks would describe ground that is on its way out. */
    ah_report_clear();
    g_editOpenReq = 1;
}

void edit_request_new(void)
{
    /* A NUMBER STILL BEING TYPED IS STILL AN ANSWER. CREATE can arrive with the size
       field open and uncommitted, and throwing that away would make the button ignore
       the very thing on screen. Same two functions ENTER calls. */
    if (g_numKind == NUM_NEWSIZE) eui_num_commit();
    /* WHOSE MISSION THIS IS, settled here rather than at the blank map: the theater path
       below finishes only after a reboot, and both paths have to reach the same answer.
       A skirmish map takes GoodGuy, which the engine will not read. */
    g_mapPlayer = (g_newMulti == NEWKIND_NOD) ? EUI_HOUSE_NOD : EUI_HOUSE_GDI;
    /* Same theater as the pack already loaded? Then nothing has to be reloaded. */
    if (g_newTheater == eui_theater_index(g_pack.theater)) {
        /* The kind is three-valued now and this parameter is the multiplayer FLAG. */
        edit_blank_map(g_newSize, g_newMulti == NEWKIND_MULTI);
        return;
    }
    snprintf(g_editOpenScen, sizeof g_editOpenScen, "%s", edit_donor_for(g_newTheater));
    g_editOpenReq = 2;
    g_editNewPending = 1;
    fprintf(stderr, "edit: new map wants %s, reloading onto %s for its tile bank\n",
            EUI_THEATERS[g_newTheater], g_editOpenScen);
}

bool edit_reskin_from_bin(const char* dir, const char* scen)
{
    if (g_pack.cell.empty()) {
        fprintf(stderr, "reskin: no pack cells loaded yet -- called too early\n");
        return false;
    }
    if (!edit_load_bin(dir, scen)) {
        fprintf(stderr, "reskin: no .BIN for %s -- the borrowed pack's own terrain "
                "stands\n", scen ? scen : "");
        return false;
    }

    /* A big map re-skins a borrowed 64 pack the same way it re-skins its tiles: the
       world grows to the document's own size first, then every cell is pointed at its
       art. Shrinking back for a legacy map after a big one uses the same call. */
    if (g_editBinW != g_gridW || g_editBinH != g_gridH)
        edit_set_world_grid(g_editBinW, g_editBinH);

    /* The heights, if the map carries them. Without a .HGT the borrowed pack's relief
       stays, which would be somebody else's hills under this map's tiles -- so a map
       with no heightmap is flattened rather than left wearing them. */
    char hgt[1024];
    snprintf(hgt, sizeof hgt, "%s%s%s.HGT", dir ? dir : "",
             (dir && *dir && dir[strlen(dir) - 1] != '/') ? "/" : "", scen ? scen : "");
    FILE* f = fopen(hgt, "rb");
    if (f) {
        const size_t corners = (size_t)(g_gridW + 1) * (size_t)(g_gridH + 1);
        std::vector<unsigned char> h(corners);
        const size_t got = fread(&h[0], 1, corners, f);
        fclose(f);
        if (got == corners && g_pack.corner.size() >= corners) {
            for (size_t i = 0; i < corners; i++) g_pack.corner[i] = h[i];
            fprintf(stderr, "reskin: %s.HGT applied\n", scen);
        } else if (got != corners) {
            fprintf(stderr, "reskin: %s.HGT is %zu bytes, this %dx%d map's heightmap "
                    "is %zu -- ignored, flattening instead\n", scen, got,
                    g_gridW, g_gridH, corners);
            for (size_t i = 0; i < g_pack.corner.size(); i++) g_pack.corner[i] = 64;
        }
    } else if (!g_pack.corner.empty()) {
        for (size_t i = 0; i < g_pack.corner.size(); i++) g_pack.corner[i] = 64;
        fprintf(stderr, "reskin: no %s.HGT -- flattened rather than wearing the "
                "borrowed pack's relief\n", scen);
    }
    g_terrainBase = 1.0f;
    g_terrainHTop = g_terrainHBot = 0.0f;
    g_shadeReady = false;

    int n = 0;
    for (int cy = 0; cy < g_editBinH; cy++)
        for (int cx = 0; cx < g_editBinW; cx++)
            if (edit_repaint_cell(cx, cy)) n++;
    fprintf(stderr, "reskin: %s -- %d of %d cells repainted from its own .BIN\n",
            scen, n, g_editBinW * g_editBinH);
    return n > 0;
}

int  g_editPlayReq = 0;

/* Called by the loop at a safe point. Returns true if the world was rebooted, which the
   caller needs to know because every pointer it held into the old one is now dead. */
bool edit_service_play(SDL_Window* win, const GameOpts* o)
{
    /* OPEN and NEW ride the same reboot as PLAY: all three need the pack and the mission
       reloaded, and all three must happen at a point in the loop where nothing is
       half-drawn. */
    if (g_editOpenReq) {
        const int req = g_editOpenReq;
        g_editOpenReq = 0;
        static GameOpts nx;
        static char scen[32];
        static char dir[1024];
        nx = *o;
        snprintf(scen, sizeof scen, "%s", g_editOpenScen);
        nx.scen = scen;
        /* THE MAP'S OWN FOLDER, not the session's launch folder, and this line is the
           whole of the import bug.

           `nx = *o` copies the command line the process started with, and Editor.app
           always starts it with --dir missions/. The OPEN dialog's USER MAPS tab scans
           missions/user_maps/. So the reboot below looked for the chosen scenario in a
           folder it is not in, and because game_shutdown() has already run by then, the
           editor was left alive over a world that no longer existed. That is what
           "the editor crashes when importing a map" is from the outside.

           It appeared to work because exactly two user maps, USER01 and USER91, also
           exist under missions/ by the same name. Every other one, including any map a
           player imports from another C&C editor, could not be opened at all.

           A NEW MAP takes the missions root instead, because its donor mission is a
           cartridge scenario and lives there: making a Desert map from a session opened
           on a user map printed "edit: could not open SCB01EA" and then drew nothing,
           which is the same bug wearing its other face. */
        if (req == 2) edit_maps_root(dir, sizeof dir);
        else          snprintf(dir, sizeof dir, "%s", g_editOpenDir);
        /* WITH ITS TRAILING SLASH. The engine glues the folder and the scenario together
           with no separator (see boot_precheck), and the browser lists user maps from
           edit_userdir, which has none: without this, every user map opened from the
           browser booted "missions/user_mapsUSER07.INI" and was refused as missing. */
        {
            const size_t dl = strlen(dir);
            if (dl && dir[dl - 1] != '/' && dl + 1 < sizeof dir) { dir[dl] = '/'; dir[dl + 1] = 0; }
        }
        if (dir[0]) nx.dir = dir;
        nx.pack = edit_pack_for(nx.dir, scen);   /* the map's own pack, or its
                                                    theater's donor -- see edit_pack_for */
        nx.edit = 1;
        game_shutdown();
        if (!game_boot(win, &nx)) {
            /* SAY IT ON SCREEN, not only on stderr. game_shutdown has already run, so
               the editor is now sitting over a torn-down world and the loop falls
               straight through into tick and draw: the player sees an empty map and no
               reason for it. edit_toast prints to stderr as well, so the log keeps what
               it always had. */
            edit_toast(EUI_DANGER, "COULD NOT OPEN THAT MAP", scen);
            fprintf(stderr, "edit: could not open %s in %s\n", scen,
                    dir[0] ? dir : "(the session's own folder)");
            return false;
        }
        g_editOn = true;
        refresh_objects();
        /* A DIFFERENT MAP IS OPEN NOW, so everything that describes the last one has to
           go. Deliberately NOT done inside game_boot: Play and Trace also reboot, and
           the whole point of a trace is that its verdicts survive the trip back.
             - the trace badges are keyed by RULE NAME, and names like atk1, win, lose
               and prod recur across the campaign, so they do not merely go blank on the
               next map -- they land on its rules and read as evidence.
             - the mission check's badge is only recomputed when something is edited, so
               it kept showing the previous map's count until you touched something.
             - a paint or tag mode left on means the next right-drag to look around
               silently edits the map you just opened. */
        edit_trace_invalidate();          /* clears the trace AND marks the check stale */
        /* And the unsaved-work flag, for the same reason as everything else on this
           list: it describes the map that WAS open, and a different one is open now.
           (Opening still discards the old map's unsaved edits without asking. That is
           the same flag's next job and a separate report.) */
        g_editDirty = false; g_editQuitAsked = false;
        g_zonePaint = g_tagMode = g_enhPaint = false;
        g_scriptRowOff = 0;
        g_scriptScroll = 0.0f;
        /* AND THE SMOOTH-BRUSH UNLOCK, which belongs to the map and not to the session.
           It is set to what the map that was JUST OPENED said, not to false: this line
           runs AFTER game_boot, so edit_read_kind has already read the file, and a bare
           false here would throw the file's own answer away and re-lock a map that says
           it is unlocked. The previous map's unlock cannot survive either way. */
        g_elevSmoothUnlock = g_elevIniUnlock;
        if (req == 2 && g_editNewPending) {
            g_editNewPending = 0;
            /* The kind is three-valued now and this parameter is the multiplayer FLAG. */
            edit_blank_map(g_newSize, g_newMulti == NEWKIND_MULTI);
        }
        return true;
    }
    if (g_editTraceReq) {
        g_editTraceReq = 0;
        /* Same reboot PLAY uses, and for the same reason: the trace has to watch the
           real engine run the real mission, which means the mission has to be booted
           for play rather than for editing. */
        static GameOpts tr;
        static char trScen[32], trDir[1024];
        tr = *o;
        edit_save();
        snprintf(trScen, sizeof trScen, "%s", g_editScen);
        {
            char root[1024];
            edit_maps_root(root, sizeof root);
            snprintf(trDir, sizeof trDir, "%suser_maps/", root);
        }
        tr.scen = trScen;
        tr.dir  = trDir;
        tr.reskin = 1;
        tr.pack = edit_pack_for(trDir, trScen);
        tr.edit = 0;
        game_shutdown();
        if (!game_boot(win, &tr)) {
            fprintf(stderr, "edit: could not boot %s for a trace\n", trScen);
            return false;
        }
        g_editOn = false;
        const int ticks = g_editTraceMin * 900;
        trace_run(&tr, ticks);
        const int fired = (int)g_traceFired.size();

        /* And straight back to the editor, on the same map, with the answer kept. */
        static GameOpts back;
        back = tr;
        back.edit = 1;
        game_shutdown();
        if (!game_boot(win, &back)) {
            fprintf(stderr, "edit: could not return to the editor after the trace\n");
            return false;
        }
        g_editOn = true;
        g_sbOn = false;
        refresh_objects();
        {
            char sub[128];
            snprintf(sub, sizeof sub, "%d of %d rules fired in %d minutes",
                     fired, (int)g_triggers.size(), g_editTraceMin);
            edit_toast(EUI_GREEN, "TRACE DONE", sub);
        }
        return true;
    }
    if (!g_editPlayReq) return false;
    const int req = g_editPlayReq;
    g_editPlayReq = 0;

    /* Static, because game_boot keeps the pointer and the loop's frame will be gone. */
    static GameOpts next;
    static char playScen[32], playDir[1024];
    next = *o;

    /* PLAY THE MAP THAT IS OPEN, not the one the editor was launched with.
     *
     * `*o` still carries the scenario and folder from the command line. After NEW MAP or
     * OPEN MAP the map on screen is a different one entirely -- and edit_save() always
     * writes into user_maps/ -- so copying *o straight through booted the donor mission
     * instead. That is exactly what it looked like: make a map, press Play, watch a
     * different map load.
     *
     * The map that is open is g_editScen, and after the save it is in user_maps/. Its
     * terrain comes from its own .BIN over a borrowed pack, so reskin travels with it. */
    snprintf(playScen, sizeof playScen, "%s", g_editScen);
    {
        char root[1024];
        edit_maps_root(root, sizeof root);
        snprintf(playDir, sizeof playDir, "%suser_maps/", root);
    }
    next.scen   = playScen;
    next.dir    = playDir;
    next.reskin = 1;

    if (req == 1) {
        edit_save();                       /* play what is on screen, not what is on disk */
        next.edit = 0;
        g_playFromEditor = true;
        /* PLAY MEANS THE GAME, INCLUDING HOW THE GAME LOOKS.
         *
         * g_fx.enabled is zero-initialised and only app/opencnc3d.cpp turns it on -- it calls
         * game_visuals_default_enhanced("opencnc3d-fx.cfg") unless --classic. The editor is
         * launched as cnc_eyes directly, by Editor.app, which passes no --gfx, so every
         * mission played out of the editor came up in CLASSIC: the pre-chain picture and
         * the old DOS HUD. You were testing your map against a presentation the game
         * does not ship with. Same call the game makes, same preset file, so a tuned
         * opencnc3d-fx.cfg is honoured here too. */
        if (!g_fx.enabled) {
            game_visuals_default_enhanced("opencnc3d-fx.cfg");
            fprintf(stderr, "edit: playing in ENHANCED, the way the game starts\n");
        }
        /* Playing OUT OF THE EDITOR is the moment you are asking whether the script
           works, so the feed comes on. A plain playthrough of a shipped mission has no
           such question and gets no overlay. */
        g_feedOn = true;
        g_feedShow = true;
        feed_reset();
        fprintf(stderr, "edit: playing %s from %s\n", playScen, playDir);
    } else {
        next.edit = 1;
        g_feedOn = false;
        g_playFromEditor = false;
        /* And the chain goes off again on the way back: the editor's panel is text on
           flat panels and has no business being bloomed, graded or run through a CRT
           curve. */
        g_fx.enabled = 0;
        fx_filter_set(0);
        sb_set_hud_new(0);
        fprintf(stderr, "edit: back to the editor on %s\n", playScen);
    }

    /* AFTER the save above: a first Play of a fresh map has no INI on disk until
       edit_save writes it, and the pack is resolved from that INI's Theater=. */
    next.pack = edit_pack_for(playDir, playScen);

    game_shutdown();
    if (!game_boot(win, &next)) {
        fprintf(stderr, "edit: could not restart the mission\n");
        return false;
    }
    /* game_boot has already reloaded the .BIN and the prior orders -- it does that for
       any boot with edit set -- so doing it again here just says everything twice. */
    g_editOn = (next.edit != 0);
    /* The game's own DOS sidebar and the editor's panel are both right-hand furniture
       and cannot share the edge. Play gets the game's; editing gets the editor's. */
    g_sbOn = !g_editOn;
    /* And the camera goes back to the console's: yaw zero, pitch from the zoom, eye
       height from the ground. Playing a mission from a camera the console never had
       would be measuring something else. */
    if (!g_editOn) {
        edit_cam_release();
        if (g_camLook) { g_camLook = false; SDL_SetRelativeMouseMode(SDL_FALSE); }
    }
    g_euiRadarDirty = 1;
    refresh_objects();
    return true;
}

void edit_shot_overlay_at_screen_centre(int fbw, int fbh)
{
    if (!g_editOn) return;
    edit_draw_footprint(fbw, fbh);
    edit_draw_overlay(fbw, fbh);
    if (getenv("OPENCNC3D_EDIT_SAVE")) edit_save();
    fprintf(stderr, "edit: screen centre (%d,%d) -> cell %d,%d%s\n",
            fbw / 2, fbh / 2, g_editCellX, g_editCellY,
            g_editOverMap ? "" : "  (off the map)");
}

int edit_undotest(const char* dir, const char* scen)
{
    char before[1024], after[1024];
    snprintf(before, sizeof before, "/tmp/undotest-before-%s.INI", scen);
    snprintf(after,  sizeof after,  "/tmp/undotest-after-%s.INI",  scen);

    char src[1024];
    snprintf(src, sizeof src, "%s%s%s.INI", dir ? dir : "",
             (dir && *dir && dir[strlen(dir) - 1] != '/') ? "/" : "", scen);

    const int n0 = (int)g_objects.size(), w0 = (int)g_walls.size();
    if (edit_write_ini(src, before) < 0) {
        fprintf(stderr, "UNDOTEST|FAIL|could not write the baseline\n");
        return 1;
    }

    /* Edits of every kind the editor can make, so undo is tested against all of them
       and not just the easy one. A cell is searched for rather than assumed: which
       ground is buildable depends on the map. */
    int made = 0;
    g_editOwner = 0;
    for (int i = 0; i < EDIT_ITEM_N && made < 3; i++) {
        if (EDIT_ITEMS[i].kind != EDIT_KIND_BUILDING) continue;
        g_editArmed = i;
        for (int cy = 1; cy < 62 && made < 3; cy++)
            for (int cx = 1; cx < 62 && made < 3; cx++)
                if (edit_place_q(cx, cy, true)) { made++; break; }
    }
    /* A wall, a move and an erase as well. */
    int extra = 0;
    for (int cy = 1; cy < 62 && extra < 1; cy++)
        for (int cx = 1; cx < 62 && extra < 1; cx++)
            if (edit_cell_ok(cx, cy)) { edit_wall_put(cx, cy, 0); extra++; break; }
    const int nEdits = made + extra;
    fprintf(stderr, "UNDOTEST|made %d edits (%d objects, %d walls)\n",
            nEdits, (int)g_objects.size(), (int)g_walls.size());
    if (nEdits == 0) {
        fprintf(stderr, "UNDOTEST|FAIL|could not make a single edit to undo\n");
        return 1;
    }

    for (int i = 0; i < nEdits; i++) edit_undo();

    int fails = 0;
    if ((int)g_objects.size() != n0 || (int)g_walls.size() != w0) {
        fprintf(stderr, "UNDOTEST|FAIL|counts: objects %d want %d, walls %d want %d\n",
                (int)g_objects.size(), n0, (int)g_walls.size(), w0);
        fails++;
    }
    if (edit_write_ini(src, after) < 0) {
        fprintf(stderr, "UNDOTEST|FAIL|could not write the comparison\n");
        return fails + 1;
    }

    /* The files, byte for byte. */
    FILE* a = fopen(before, "rb");
    FILE* b = fopen(after,  "rb");
    if (!a || !b) {
        fprintf(stderr, "UNDOTEST|FAIL|could not reopen the two files\n");
        if (a) fclose(a);
        if (b) fclose(b);
        return fails + 1;
    }
    long off = 0; int diff = -1;
    for (;;) {
        const int ca = fgetc(a), cb = fgetc(b);
        if (ca != cb) { diff = (int)off; break; }
        if (ca == EOF) break;
        off++;
    }
    fclose(a); fclose(b);
    if (diff >= 0) {
        fprintf(stderr, "UNDOTEST|FAIL|the two files differ at byte %d\n", diff);
        fprintf(stderr, "UNDOTEST|      %s\nUNDOTEST|      %s\n", before, after);
        fails++;
    } else {
        fprintf(stderr, "UNDOTEST|ok  |%ld bytes identical after %d undos\n", off, nEdits);
    }

    /* And redo has to put them all back again. */
    for (int i = 0; i < nEdits; i++) edit_redo();
    if ((int)g_objects.size() != n0 + made || (int)g_walls.size() != w0 + extra) {
        fprintf(stderr, "UNDOTEST|FAIL|redo: objects %d want %d, walls %d want %d\n",
                (int)g_objects.size(), n0 + made, (int)g_walls.size(), w0 + extra);
        fails++;
    } else {
        fprintf(stderr, "UNDOTEST|ok  |redo restored all %d edits\n", nEdits);
    }

    /* REVERT goes all the way back, in one step. */
    edit_revert();
    if ((int)g_objects.size() != n0 || (int)g_walls.size() != w0) {
        fprintf(stderr, "UNDOTEST|FAIL|revert: objects %d want %d, walls %d want %d\n",
                (int)g_objects.size(), n0, (int)g_walls.size(), w0);
        fails++;
    } else {
        fprintf(stderr, "UNDOTEST|ok  |revert returned to the map as loaded\n");
    }

    /* ----------------------------------------------------------------------------
     *  THE DELETE STACK: one rung per press, and the ground back to clear at the end.
     *
     *  The fixture is BUILT rather than found, because no shipped cell carries all
     *  five layers at once: a cell gets a template, a tiberium overlay, a crater, a
     *  wall and a man standing on the lot, and DELETE is then pressed six times. A
     *  stack that empties the cell in one press fails on press one; a stack that only
     *  ever takes the top thing fails on press three, where the old code answered
     *  "nothing to erase" over a crater and a tiberium field; a stack that never
     *  reaches the ground fails on press five. The sixth press must REFUSE and leave
     *  the undo stack alone -- a DELETE that keeps reporting success on an empty cell
     *  is a row of undo steps that undo nothing.
     *
     *  The counts are the whole document's, not the cell's, so nothing here re-uses
     *  the arithmetic the stack itself aims with.
     * -------------------------------------------------------------------------- */
    {
        int cx = -1, cy = -1;
        for (int y = g_mapY + 1; y < g_mapY + g_mapH - 1 && cx < 0; y++)
            for (int x = g_mapX + 1; x < g_mapX + g_mapW - 1 && cx < 0; x++)
                if (edit_cell_ok(x, y) && !edit_wall_at(x, y) &&
                    edit_tib_at(x, y) < 0 && edit_smudge_at(x, y) < 0) { cx = x; cy = y; }

        /* A tile this theater's bank really carries, that is not plain ground and that
           still leaves the cell buildable -- otherwise the man cannot be stood on it. */
        int nT = 0;
        const TtSlot* tt = tt_table(g_pack.theater, &nT);
        int wt = -1, wi = 0;
        for (int k = 0; k < nT && wt < 0; k++) {
            if (tt[k].tmpl == 255 || tt[k].tmpl == 0) continue;
            if (!EDIT_LAND_BUILD[edit_land_of(tt[k].tmpl, tt[k].icon)]) continue;
            wt = tt[k].tmpl; wi = tt[k].icon;
        }
        int man = -1;
        for (int i = 0; i < EDIT_ITEM_N && man < 0; i++)
            if (EDIT_ITEMS[i].kind == EDIT_KIND_INFANTRY) man = i;

        if (cx < 0 || wt < 0 || man < 0 || !g_editHaveBin) {
            fprintf(stderr, "UNDOTEST|FAIL|delete stack untested: free cell %d,%d, "
                    "buildable non-clear tile %d in %s, infantry item %d, .BIN %d\n",
                    cx, cy, wt, g_pack.theater, man, g_editHaveBin ? 1 : 0);
            fails++;
        } else if (!edit_paint_cell(cx, cy, wt, wi)) {
            fprintf(stderr, "UNDOTEST|FAIL|delete stack untested: could not paint "
                    "template %d icon %d onto %d,%d\n", wt, wi, cx, cy);
            fails++;
        } else {
            /* The fixture. Both go straight into the document rather than through their
               brushes: what is under test is DELETE reaching them, not how they arrived. */
            TibCell tc; memset(&tc, 0, sizeof tc);
            tc.x = (short)cx; tc.y = (short)cy;
            g_tib.push_back(tc);
            SmudgeCell sc; memset(&sc, 0, sizeof sc);
            sc.x = (short)cx; sc.y = (short)cy;      /* type 0 is CR1, a crater */
            g_smudges.push_back(sc);
            edit_wall_put(cx, cy, 0);
            g_editOwner = 0;
            g_editArmed = man;
            const bool stood = edit_place_q(cx, cy, true);

            const int u0 = (int)g_undo.size();
            int eo = (int)g_objects.size(), ew = (int)g_walls.size(),
                es = (int)g_smudges.size(), et = (int)g_tib.size();
            const int o0 = eo, w1 = ew, s0 = es, t0 = et;
            if (!stood) {
                fprintf(stderr, "UNDOTEST|FAIL|delete stack untested: no infantryman "
                        "would stand on %d,%d\n", cx, cy);
                fails++;
            } else {
                int took = 0;
                bool clear = false;
                for (int step = 0; step < 5; step++) {
                    if      (step == 0) eo--;
                    else if (step == 1) ew--;
                    else if (step == 2) es--;
                    else if (step == 3) et--;
                    else                clear = true;
                    char nm[40];
                    const int lay = edit_erase_peek(cx, cy, nm, sizeof nm);
                    const bool hit = edit_erase_at(cx, cy);
                    const int tm = g_editTmpl[cy * g_editBinW + cx];
                    if (!hit || (int)g_objects.size() != eo ||
                        (int)g_walls.size() != ew || (int)g_smudges.size() != es ||
                        (int)g_tib.size() != et || tm != (clear ? 255 : wt) ||
                        (int)g_undo.size() != u0 + step + 1) {
                        fprintf(stderr, "UNDOTEST|FAIL|delete %d of 5 at %d,%d took "
                                "'%s' (rung %d, %s): objects %d want %d, walls %d want "
                                "%d, smudges %d want %d, tiberium %d want %d, template "
                                "%d want %d, undo depth %d want %d\n",
                                step + 1, cx, cy, nm, lay, hit ? "took it" : "refused",
                                (int)g_objects.size(), eo, (int)g_walls.size(), ew,
                                (int)g_smudges.size(), es, (int)g_tib.size(), et,
                                tm, clear ? 255 : wt,
                                (int)g_undo.size(), u0 + step + 1);
                        fails++;
                        break;
                    }
                    took++;
                }
                if (took == 5) {
                    fprintf(stderr, "UNDOTEST|ok  |five presses on %d,%d took five "
                            "things one at a time -- object, wall, crater, tiberium, "
                            "then the ground back to template 255\n", cx, cy);
                    /* The sixth press: nothing left, so nothing happens and no undo
                       step is filed. */
                    const int uEnd = (int)g_undo.size();
                    if (edit_erase_at(cx, cy) || (int)g_undo.size() != uEnd) {
                        fprintf(stderr, "UNDOTEST|FAIL|a sixth press on an empty cell "
                                "reported success or filed an undo step (%d -> %d)\n",
                                uEnd, (int)g_undo.size());
                        fails++;
                    } else {
                        fprintf(stderr, "UNDOTEST|ok  |the sixth press refuses an "
                                "already empty cell and files no undo step\n");
                    }
                    /* And five undos put all five back. */
                    for (int i = 0; i < 5; i++) edit_undo();
                    const int tm = g_editTmpl[cy * g_editBinW + cx];
                    if ((int)g_objects.size() != o0 || (int)g_walls.size() != w1 ||
                        (int)g_smudges.size() != s0 || (int)g_tib.size() != t0 ||
                        tm != wt) {
                        fprintf(stderr, "UNDOTEST|FAIL|five undos did not rebuild the "
                                "cell: objects %d want %d, walls %d want %d, smudges "
                                "%d want %d, tiberium %d want %d, template %d want "
                                "%d\n", (int)g_objects.size(), o0, (int)g_walls.size(),
                                w1, (int)g_smudges.size(), s0, (int)g_tib.size(), t0,
                                tm, wt);
                        fails++;
                    } else {
                        fprintf(stderr, "UNDOTEST|ok  |five undos rebuilt the cell one "
                                "rung at a time, tiberium and crater included\n");
                    }
                }
            }
        }
    }

    fprintf(stderr, "UNDOTEST|%s|%d failures\n", fails ? "FAILED" : "PASSED", fails);
    return fails;
}

int g_enhTestHand = 0;
int g_enhTestSprang = 0;

int edit_scripttest(const char* dir, const char* scen)
{
    int fails = 0;
    char src[1024];
    snprintf(src, sizeof src, "%s%s%s.INI", dir ? dir : "",
             (dir && *dir && dir[strlen(dir) - 1] != '/') ? "/" : "", scen);

    {
        int zn = 0;
        for (int c = 1; c < edit_ini_cells(); c++) if (g_cellTrig[c] >= 0) zn++;
        fprintf(stderr, "SCRIPTTEST|%s|%d rules, %d zone cells\n", scen,
                (int)g_triggers.size(), zn);
    }

    /* 1. UNTOUCHED: write it out and compare the two sections against the source. */
    char out1[1024];
    snprintf(out1, sizeof out1, "/tmp/scripttest-%s.INI", scen);
    if (edit_write_ini(src, out1) < 0) {
        fprintf(stderr, "SCRIPTTEST|FAIL|could not write\n");
        return 1;
    }
    {
        /* Compare section by section rather than whole-file: the writer regroups the
           sections it owns, which is by construction and not what this is testing. */
        static const char* SEC[2] = { "[Triggers]", "[CellTriggers]" };
        for (int k = 0; k < 2; k++) {
            char a[1 << 16], b[1 << 16];
            size_t na = 0, nb = 0;
            for (int which = 0; which < 2; which++) {
                FILE* f = fopen(which ? out1 : src, "rb");
                if (!f) continue;
                char line[1024];
                bool in = false;
                char* dst = which ? b : a;
                size_t* n = which ? &nb : &na;
                while (fgets(line, sizeof line, f)) {
                    const char* p = line;
                    while (*p == ' ' || *p == '\t') p++;
                    if (*p == '[') { in = !strncasecmp(p, SEC[k], strlen(SEC[k])); continue; }
                    if (!in || *p == '\r' || *p == '\n' || !*p) continue;
                    const size_t L = strlen(p);
                    if (*n + L < (1 << 16)) { memcpy(dst + *n, p, L); *n += L; }
                }
                fclose(f);
            }
            if (na != nb || (na && memcmp(a, b, na) != 0)) {
                fprintf(stderr, "SCRIPTTEST|FAIL|%s changed on an untouched save "
                        "(%d bytes in, %d out)\n", SEC[k], (int)na, (int)nb);
                fails++;
            } else {
                fprintf(stderr, "SCRIPTTEST|ok  |%s survives untouched (%d bytes)\n",
                        SEC[k], (int)na);
            }
        }
    }

    /* 1b. TAGGING: attach a rule to an object and confirm it reaches the file. The tag
       is a trailing field on an object line, so it is easy to write a mission where the
       rule exists, the object exists, and nothing connects them. */
    if (!g_triggers.empty() && !g_objects.empty()) {
        int victim = -1;
        for (size_t i = 0; i < g_objects.size() && victim < 0; i++)
            if (g_objects[i].kind == K_BUILDING) victim = (int)i;
        if (victim < 0) victim = 0;
        char was[32];
        snprintf(was, sizeof was, "%s", edit_trigger_for(g_objects[victim]));
        edit_set_object_trigger(victim, g_triggers[0].name);
        const char* now = edit_trigger_for(g_objects[victim]);
        if (!now || strcasecmp(now, g_triggers[0].name)) {
            fprintf(stderr, "SCRIPTTEST|FAIL|tagging %s with %s did not take\n",
                    g_objects[victim].type, g_triggers[0].name);
            fails++;
        } else {
            fprintf(stderr, "SCRIPTTEST|ok  |%s carries %s (was %s)\n",
                    g_objects[victim].type, now, was);
        }
        edit_set_object_trigger(victim, was);
    }

    /* 1c. TEAMS: re-emit every shipped team and compare to its own line.
       This is the strongest check available for the format, because it does not test
       my parser against my writer -- it tests both against the cartridge. A wrong field
       order, a missed default or a dropped trailing flag all show up as a mismatch. */
    {
        FILE* rf = fopen(src, "rb");
        int checked = 0, differ = 0;
        if (rf) {
            char ln[1024];
            bool in = false;
            while (fgets(ln, sizeof ln, rf)) {
                char* p = ln;
                while (*p == ' ' || *p == '\t') p++;
                if (*p == '[') { in = !strncasecmp(p, "[TeamTypes]", 11); continue; }
                if (!in || *p == ';' || *p == '\r' || *p == '\n' || !*p) continue;
                char* eq = strchr(p, '=');
                if (!eq) continue;
                *eq = 0;
                char* val = eq + 1;
                for (char* e = val + strlen(val); e > val && (e[-1] == '\r' || e[-1] == '\n'); )
                    *--e = 0;
                const int ti = edit_team_by_name(p);
                if (ti < 0) {
                    fprintf(stderr, "SCRIPTTEST|FAIL|team %s did not survive reading\n", p);
                    differ++;
                    continue;
                }
                char mine[512];
                edit_team_line(g_teams[ti], mine, sizeof mine);
                checked++;
                if (strcasecmp(mine, val)) {
                    if (differ < 3)
                        fprintf(stderr, "SCRIPTTEST|FAIL|team %s\n  theirs %s\n  mine   %s\n",
                                p, val, mine);
                    differ++;
                }
            }
            fclose(rf);
        }
        if (differ) { fails++; }
        else if (checked)
            fprintf(stderr, "SCRIPTTEST|ok  |all %d teams re-emit byte for byte\n", checked);
    }

    /* 1d. TEAM EDITING: build a team through the same calls the buttons make, save it,
       read it back and confirm it arrived intact. This is the half the byte-for-byte
       check above cannot reach -- that one proves the format, this one proves the
       editor's own actions produce something legal. */
    {
        const size_t was = g_teams.size();
        edit_team_row(0, false);                    /* ADD TEAM */
        if (g_teams.size() != was + 1 || g_teamSel < 0) {
            fprintf(stderr, "SCRIPTTEST|FAIL|ADD TEAM did not add one\n");
            fails++;
        } else {
            EditTeam& T = g_teams[g_teamSel];
            char nm[16]; snprintf(nm, sizeof nm, "%s", T.name);
            g_teamOrder = 0;
            edit_team_row(7, false);                /* ADD ORDER after order 0 */
            edit_team_row(7, false);                /* and another             */
            /* Make the last one a Loop back to 0, then insert ahead of it: the loop
               target has to move with the insertion or the chain silently retargets,
               which is the bug this step exists to catch. */
            g_teamOrder = 2;
            for (int i = 0; i < 4; i++) edit_team_row(8, false);   /* Move -> Loop */
            if (g_teams[g_teamSel].mis[2].mission != 9) {
                fprintf(stderr, "SCRIPTTEST|FAIL|order cycling did not reach Loop\n");
                fails++;
            }
            g_teams[g_teamSel].mis[2].arg = 1;      /* loop back to order 1 */
            g_teamOrder = 0;
            edit_team_row(7, false);                /* insert at 1: loop must follow */
            if (g_teams[g_teamSel].mis[3].arg != 2) {
                fprintf(stderr, "SCRIPTTEST|FAIL|inserting an order left the Loop "
                                "pointing at %d, should be 2\n",
                        g_teams[g_teamSel].mis[3].arg);
                fails++;
            }
            edit_team_row(10, false);               /* drop it again: loop comes back */
            const int li = g_teams[g_teamSel].nmission - 1;
            if (g_teams[g_teamSel].mis[li].arg != 1) {
                fprintf(stderr, "SCRIPTTEST|FAIL|dropping an order left the Loop "
                                "pointing at %d, should be 1\n",
                        g_teams[g_teamSel].mis[li].arg);
                fails++;
            }
            /* Five member classes and no more. */
            for (int i = 0; i < 8; i++) {
                EditTeam& U = g_teams[g_teamSel];
                if (U.nclass >= TEAM_CLASS_MAX) break;
                snprintf(U.cls[U.nclass].code, sizeof U.cls[0].code, "E%d", i + 1);
                U.cls[U.nclass].num = i + 1;
                U.nclass++;
            }
            if (g_teams[g_teamSel].nclass > TEAM_CLASS_MAX) {
                fprintf(stderr, "SCRIPTTEST|FAIL|%d member classes; the engine holds 5\n",
                        g_teams[g_teamSel].nclass);
                fails++;
            }
            const EditTeam mine = g_teams[g_teamSel];
            char out3[1024];
            snprintf(out3, sizeof out3, "/tmp/scripttest-team-%s.INI", scen);
            if (edit_write_ini(src, out3) < 0) {
                fprintf(stderr, "SCRIPTTEST|FAIL|could not write the team copy\n");
                fails++;
            } else {
                edit_read_teams(out3);
                const int back = edit_team_by_name(nm);
                if (back < 0) {
                    fprintf(stderr, "SCRIPTTEST|FAIL|team %s did not come back\n", nm);
                    fails++;
                } else {
                    char a[512], b[512];
                    edit_team_line(mine, a, sizeof a);
                    edit_team_line(g_teams[back], b, sizeof b);
                    if (strcmp(a, b)) {
                        fprintf(stderr, "SCRIPTTEST|FAIL|team %s changed over a save\n"
                                        "  out %s\n  in  %s\n", nm, a, b);
                        fails++;
                    } else {
                        fprintf(stderr, "SCRIPTTEST|ok  |an authored team survives a "
                                        "save: %s=%s\n", nm, a);
                    }
                }
            }
            /* Put the mission back as it was for the checks that follow. */
            edit_read_teams(src);
        }
    }

    /* 1e. BUILT IT: the one native event whose parameter the editor could not author.
       Its Data is a raw StructType index, so this checks the index the file carries
       still names the building the engine would match. */
    {
        int checked = 0, bad = 0;
        for (size_t i = 0; i < g_triggers.size(); i++) {
            if (g_triggers[i].event != 16) continue;
            checked++;
            const int d = g_triggers[i].data;
            if (d < 0 || d >= EDIT_STRUCT_N) {
                fprintf(stderr, "SCRIPTTEST|FAIL|rule %s builds structure %d, which is "
                                "not a StructType\n", g_triggers[i].name, d);
                bad++;
            } else {
                fprintf(stderr, "SCRIPTTEST|ok  |rule %s fires on %s (%s, StructType %d)\n",
                        g_triggers[i].name, trig_struct_name(d), EDIT_STRUCT_CODE[d], d);
            }
        }
        if (bad) fails++;
        (void)checked;
    }

    /* 1f. ENHANCED: author a rule the 1995 engine cannot express, save it, read it back.
       The condition here -- five minutes AND the Hand of Nod standing AND not already
       done -- is three clauses, which is exactly the thing a native trigger cannot say
       and the reason this tier exists. */
    {
        enh_clear();
        EnhRule r;
        memset(&r, 0, sizeof r);
        snprintf(r.name, sizeof r.name, "ambush");
        snprintf(r.carrier, sizeof r.carrier, "amb1");
        r.all = 1;
        r.repeat = 0;
        r.firedAt = -1;
        r.clause[0].kind = ENH_TIME;  r.clause[0].num = 300;
        r.clause[1].kind = ENH_TYPE;  r.clause[1].num = 1;
        snprintf(r.clause[1].house, sizeof r.clause[1].house, "BadGuy");
        snprintf(r.clause[1].name,  sizeof r.clause[1].name,  "HAND");
        r.clause[2].kind = ENH_COUNTER; r.clause[2].negate = 1; r.clause[2].num = 1;
        snprintf(r.clause[2].name, sizeof r.clause[2].name, "done");
        r.nclause = 3;
        r.effect[0].kind = ENH_ADD;   r.effect[0].num = 1;
        snprintf(r.effect[0].name, sizeof r.effect[0].name, "done");
        r.neffect = 1;
        g_enh.push_back(r);
        g_enhCell[1000] = 0;
        g_enhCell[1001] = 0;
        g_enhDirty = true;

        char mine[512];
        enh_rule_line(g_enh[0], mine, sizeof mine);

        char out4[1024];
        snprintf(out4, sizeof out4, "/tmp/scripttest-enh-%s.INI", scen);
        if (edit_write_ini(src, out4) < 0) {
            fprintf(stderr, "SCRIPTTEST|FAIL|could not write the Enhanced copy\n");
            fails++;
        } else {
            enh_read(out4);
            if (g_enh.size() != 1) {
                fprintf(stderr, "SCRIPTTEST|FAIL|1 Enhanced rule out, %d back\n",
                        (int)g_enh.size());
                fails++;
            } else {
                char back[512];
                enh_rule_line(g_enh[0], back, sizeof back);
                if (strcmp(mine, back)) {
                    fprintf(stderr, "SCRIPTTEST|FAIL|Enhanced rule changed over a save\n"
                                    "  out %s\n  in  %s\n", mine, back);
                    fails++;
                } else if (enh_zone_cells(0) != 2) {
                    fprintf(stderr, "SCRIPTTEST|FAIL|2 zone cells out, %d back\n",
                            enh_zone_cells(0));
                    fails++;
                } else if (!g_enhTagged) {
                    fprintf(stderr, "SCRIPTTEST|FAIL|the map was not tagged Enhanced, so "
                                    "an engine that cannot run it would not be warned\n");
                    fails++;
                } else {
                    fprintf(stderr, "SCRIPTTEST|ok  |an Enhanced rule survives a save: "
                                    "%s=%s\n", g_enh[0].name, back);
                }
            }
            /* And the tag comes OFF again when the last rule goes, so a map does not go
               on claiming to need an engine it no longer needs. */
            g_enh.clear();
            g_enhDirty = true;
            char out5[1024];
            snprintf(out5, sizeof out5, "/tmp/scripttest-enh0-%s.INI", scen);
            if (edit_write_ini(out4, out5) >= 0) {
                enh_read(out5);
                if (g_enhTagged) {
                    fprintf(stderr, "SCRIPTTEST|FAIL|the Enhanced tag survived deleting "
                                    "every Enhanced rule\n");
                    fails++;
                }
            }
        }

        /* The evaluator itself, on a world this harness makes up: the point is the
           LOGIC -- three clauses, ALL, one negated, edge-triggered, once only. */
        enh_clear();
        g_enh.push_back(r);
        enh_reset_runtime();
        EnhWorld w;
        memset(&w, 0, sizeof w);
        w.credits = 0; w.units = 0; w.buildings = 0; w.inzone = 0; w.fired = 0;
        w.typecount = enh_test_typecount;
        w.spring = enh_test_spring;
        g_enhTestHand = 0;
        g_enhTestSprang = 0;

        w.tick = 200;  enh_tick(w);          /* too early, and no Hand      */
        w.tick = 27000; enh_tick(w);         /* late enough, still no Hand  */
        if (g_enhTestSprang) {
            fprintf(stderr, "SCRIPTTEST|FAIL|the Enhanced rule fired with its TYPE "
                            "clause false\n");
            fails++;
        }
        g_enhTestHand = 1;
        w.tick = 27100; enh_tick(w);         /* now all three hold          */
        if (g_enhTestSprang != 1) {
            fprintf(stderr, "SCRIPTTEST|FAIL|the Enhanced rule did not fire when all "
                            "three clauses held (sprang %d times)\n", g_enhTestSprang);
            fails++;
        }
        w.tick = 27200; enh_tick(w);
        w.tick = 27300; enh_tick(w);
        if (g_enhTestSprang != 1) {
            fprintf(stderr, "SCRIPTTEST|FAIL|a once-only Enhanced rule fired %d times\n",
                    g_enhTestSprang);
            fails++;
        } else {
            const int ci = enh_counter_index("done", false);
            if (ci < 0 || g_enhCounter[ci].value != 1) {
                fprintf(stderr, "SCRIPTTEST|FAIL|the rule's counter is %d, should be 1\n",
                        ci < 0 ? -1 : g_enhCounter[ci].value);
                fails++;
            } else {
                fprintf(stderr, "SCRIPTTEST|ok  |Enhanced: fires once when all three "
                                "clauses hold, and not before\n");
            }
        }
        enh_clear();
    }

    /* 1g. AUTHORING an Enhanced rule through the buttons, then playing it. This half
       matters because the format round-trip above proves nothing about whether the
       editor's ADD RULE makes something the runtime can actually run: the carrier has
       to exist, its event has to be None, and the pair has to survive a save together. */
    {
        enh_clear();
        const size_t trigWas = g_triggers.size();
        edit_enh_row(0, false);                  /* ADD RULE */
        if (g_enh.size() != 1 || g_enhSel != 0) {
            fprintf(stderr, "SCRIPTTEST|FAIL|ADD RULE did not add an Enhanced rule\n");
            fails++;
        } else if (g_triggers.size() != trigWas + 1) {
            fprintf(stderr, "SCRIPTTEST|FAIL|ADD RULE did not create a carrier trigger\n");
            fails++;
        } else {
            const int ci = edit_trigger_by_name(g_enh[0].carrier);
            if (ci < 0) {
                fprintf(stderr, "SCRIPTTEST|FAIL|the rule names carrier %s and no such "
                                "trigger exists\n", g_enh[0].carrier);
                fails++;
            } else if (g_triggers[ci].event != 0) {
                /* A carrier with a real event would fire TWICE: once when the engine
                   springs it and once when this tier does. */
                fprintf(stderr, "SCRIPTTEST|FAIL|carrier %s has event %s, not None\n",
                        g_enh[0].carrier, TRIG_EVENT[g_triggers[ci].event]);
                fails++;
            } else {
                /* Add a second condition through the chip path and check ALL is honest:
                   with the second condition false the rule must not fire. */
                EnhRule& R = g_enh[0];
                R.clause[R.nclause].kind = ENH_TYPE;
                R.clause[R.nclause].num = 1;
                snprintf(R.clause[R.nclause].house, 16, "BadGuy");
                snprintf(R.clause[R.nclause].name, 16, "HAND");
                R.nclause++;
                char nm[16], cr[8];
                snprintf(nm, sizeof nm, "%s", R.name);
                snprintf(cr, sizeof cr, "%s", R.carrier);

                char out6[1024];
                snprintf(out6, sizeof out6, "/tmp/scripttest-enhauth-%s.INI", scen);
                if (edit_write_ini(src, out6) < 0) {
                    fprintf(stderr, "SCRIPTTEST|FAIL|could not write the authored map\n");
                    fails++;
                } else {
                    enh_read(out6);
                    edit_read_triggers(out6);
                    const int back = enh_rule_by_name(nm);
                    const int bci  = edit_trigger_by_name(cr);
                    if (back < 0 || bci < 0) {
                        fprintf(stderr, "SCRIPTTEST|FAIL|the rule (%d) or its carrier "
                                        "(%d) did not survive the save\n", back, bci);
                        fails++;
                    } else if (g_enh[back].nclause != 2) {
                        fprintf(stderr, "SCRIPTTEST|FAIL|2 conditions out, %d back\n",
                                g_enh[back].nclause);
                        fails++;
                    } else if (g_triggers[bci].event != 0) {
                        fprintf(stderr, "SCRIPTTEST|FAIL|the carrier's event changed "
                                        "over a save\n");
                        fails++;
                    } else {
                        fprintf(stderr, "SCRIPTTEST|ok  |an authored Enhanced rule and "
                                        "its carrier survive together: %s -> %s\n",
                                nm, cr);
                    }
                }
            }
        }
        /* DELETE takes the carrier with it, so a save cannot leave an inert trigger
           behind that nothing will ever fire. */
        if (!g_enh.empty()) {
            g_enhSel = 0;
            char cr[8];
            snprintf(cr, sizeof cr, "%s", g_enh[0].carrier);
            edit_enh_row(1, false);
            if (edit_trigger_by_name(cr) >= 0) {
                fprintf(stderr, "SCRIPTTEST|FAIL|deleting the rule left carrier %s "
                                "behind, a trigger nothing can ever fire\n", cr);
                fails++;
            }
        }
        /* Back to what the FILE says, all three of them: the mission check runs next and
           would otherwise audit a document this harness had emptied. */
        enh_clear();
        enh_read(src);
        edit_read_triggers(src);
        edit_read_teams(src);
    }

    /* 1h. THE MISSION CHECK, run over this mission. Every row it prints is a claim
       about the SHIPPED data, so running it across all 95 is how its claims get
       audited: a check that cries wolf on cartridge missions is a check nobody will
       read. Failures here are not asserted -- the shipped campaign really does contain
       dead rules -- but they are printed so the gate can total them. */
    {
        edit_check_run();
        for (size_t i = 0; i < g_check.size(); i++)
            fprintf(stderr, "CHECK|%s|%s -- %s\n",
                    g_check[i].level == CHK_ERROR ? "ERR " :
                    g_check[i].level == CHK_WARN  ? "WARN" : "note",
                    g_check[i].what, g_check[i].why);
        fprintf(stderr, "CHECK|TOTAL|%d errors, %d warnings\n",
                g_checkErrors, g_checkWarns);
    }

    /* 2. EDITED: change a rule, write, and re-read. The rules that come back have to be
       the rules that went out. */
    if (!g_triggers.empty()) {
        std::vector<EditTrigger> want;
        g_triggers[0].event  = 11;      /* Time */
        g_triggers[0].action = 1;       /* Win  */
        g_triggers[0].data   = 137;
        g_trigDirty = true;
        want = g_triggers;

        char out2[1024];
        snprintf(out2, sizeof out2, "/tmp/scripttest-edit-%s.INI", scen);
        if (edit_write_ini(src, out2) < 0) {
            fprintf(stderr, "SCRIPTTEST|FAIL|could not write the edited copy\n");
            return fails + 1;
        }
        edit_read_triggers(out2);
        edit_read_teams(out2);
        if (g_triggers.size() != want.size()) {
            fprintf(stderr, "SCRIPTTEST|FAIL|%d rules went out, %d came back\n",
                    (int)want.size(), (int)g_triggers.size());
            fails++;
        } else {
            int bad = 0;
            for (size_t i = 0; i < want.size(); i++) {
                const EditTrigger& A = want[i];
                const EditTrigger& B = g_triggers[i];
                if (strcasecmp(A.name, B.name) || A.event != B.event ||
                    A.action != B.action || A.data != B.data ||
                    strcasecmp(A.house, B.house) || A.persist != B.persist) bad++;
            }
            if (bad) {
                fprintf(stderr, "SCRIPTTEST|FAIL|%d of %d rules came back different\n",
                        bad, (int)want.size());
                fails++;
            } else {
                fprintf(stderr, "SCRIPTTEST|ok  |all %d rules survive an edited save\n",
                        (int)want.size());
            }
        }
    }

    fprintf(stderr, "SCRIPTTEST|%s|%d failures\n", fails ? "FAILED" : "PASSED", fails);
    return fails;
}
