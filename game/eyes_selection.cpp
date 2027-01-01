/* eyes_selection.cpp -- selection brackets, rings and order marks.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* Every object whose silhouette covers this pixel, in the order pick_at would rank them.
   This exists so an unexpected pick can be argued about with evidence rather than
   adjusted until it looks right. */
void probe_at(float col, float row, int fbw, int fbh)
{
    printf("PROBE|at=%.1f,%.1f|candidates:\n", col, row);
    int n = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!visible(o)) continue;
        if (!poly_contains(object_screen_poly(o, fbw, fbh, true), col, row)) continue;
        ScreenPoly s = object_screen_poly(o, fbw, fbh, false);
        if (!poly_contains(s, col, row)) continue;
        printf("PROBE|  %-8s %-8s id=%-3d cell=%2d,%2d fp=%dx%d class=%d depth=%d "
               "aabb=%.0f,%.0f..%.0f,%.0f area=%.0f\n",
               o.type, kind_name(o.kind), o.id, o.cx, o.cy, o.fw, o.fh,
               pick_class(o), (int)paint_depth(o), s.c0, s.r0, s.c1, s.r1, poly_area(s));
        n++;
    }
    if (!n) printf("PROBE|  (none - bare ground)\n");
}

void draw_marks(int fbw, int fbh)
{
    if (g_marks.empty()) return;
    begin_overlay(fbw, fbh);
    glColor3f(1.0f, 0.15f, 0.15f);
    glBegin(GL_LINES);
    for (size_t i = 0; i + 1 < g_marks.size(); i += 2) {
        const float c = g_marks[i], r = g_marks[i + 1];
        glVertex2f(c - 14.0f, r); glVertex2f(c - 4.0f, r);
        glVertex2f(c + 4.0f, r);  glVertex2f(c + 14.0f, r);
        glVertex2f(c, r - 14.0f); glVertex2f(c, r - 4.0f);
        glVertex2f(c, r + 4.0f);  glVertex2f(c, r + 14.0f);
    }
    glEnd();
    end_overlay();
}

/* A BUILDING'S BOX LESS THE OVERHANG ROWS ON TOP. The engine's size enum is a box that
   can be taller than the ground the building takes: the rows at the top (north) of the box
   that no cell of Occupy_List reaches are only overhang, the part of the 1995 and 1996
   picture that rose above the building's own cells, and other things may stand there.
   Red Alert's Iron Curtain and Forward Command Post are 2x2 boxes standing on their bottom
   row, its Tesla Coil, AA Gun and Gap Generator 1x2 boxes standing on their bottom cell,
   its Advanced Power Plant and Soviet Tech Center 3x3 boxes standing on their bottom two
   rows; Tiberian Dawn's Obelisk and Advanced Guard Tower (1x2), Hand of Nod (2x3), Weapons
   Factory and Temple of Nod (3x3) are the same, and so are the civilian houses V01, V02,
   V04, V20 and V24 in both games. The placement grid already shows those rows free
   (g_bldOccNow), and the selection bracket is drawn on this rectangle so that it covers
   the ground the building stands on rather than the overhang above it.
   ONLY THE TOP ROWS. A free row at the bottom of a box is the building's own apron, which
   its model covers and its units use: Tiberian Dawn's Barracks (the row its soldiers walk
   out on) and Refinery (the harvester's dock) keep their whole box, as does a free column
   at a side (the Westwood building, V37). A brain without the occ= export sends 0, which
   keeps the box.
   NOT IN TIBERIAN DAWN'S N64 MODE. That mode reproduces the cartridge's picture, and which
   rectangle the cartridge's own bracket is drawn on has not been read out of the ROM, so
   it keeps the engine's whole box there until it has. Red Alert has no cartridge, and its
   N64 mode trims as Enhanced does. */
void bracket_trim_overhang(const SimObject& o, float* z0)
{
    if (o.kind != K_BUILDING || o.occ == 0u) return;
    if (!g_raModule && fx_mode_of(&g_fx) == FX_MODE_N64) return;
    const int fw = o.fw > 0 ? o.fw : 1, fh = o.fh > 0 ? o.fh : 1;
    for (int dy = 0; dy < fh; dy++)
        for (int dx = 0; dx < fw; dx++) {
            const int bit = dy * fw + dx;
            if (bit < 32 && ((o.occ >> bit) & 1u)) {
                *z0 += (float)dy;        /* dy rows above the first occupied one are free */
                return;
            }
        }
    /* no occupied cell inside the box: keep it whole */
}

/* THE RECTANGLE THE BRACKET IS DRAWN ON, in world cells. draw_selection draws it and the
   control-group digit is anchored to its corner, so the two cannot drift apart. */
void sel_bracket_rect(const SimObject& o, float* bx0, float* bz0,
                             float* bx1, float* bz1)
{
    float x0, z0, x1, z1;
    footprint_rect(o, &x0, &z0, &x1, &z1);
    bracket_trim_overhang(o, &z0);       /* the box's free top rows are not its ground */
    /* THE BRACKET FOLLOWS THE BODY. footprint_rect is built on o.ex/o.ez, the
       engine's once-per-tick truth, while the mesh above it is drawn at o.wx/o.wz,
       the interpolated position. With inter-tick interpolation on, that left a
       vehicle's bracket stepping at the tick rate under a hull moving every frame,
       which reads as judder. Shift the rectangle by the same offset the body was
       shifted by. Infantry never showed it because the arm below rebuilds their
       bracket on wx/wz outright, and the health bar and the radar blip were already
       placed from wx/wz, so this was the last drawn thing reading raw truth.
       Deliberately here and not in footprint_rect: its other callers are
       instruments (the footprint overlay, the placement report, the radar's
       buildings) that must go on measuring where the ENGINE has the object.
       With interpolation off, wx equals ex and this is exactly zero. */
    const float dx = o.wx - o.ex, dz = o.wz - o.ez;
    x0 += dx; x1 += dx;
    z0 += dz; z1 += dz;
    if (o.kind == K_INFANTRY) {          /* a man does not own a whole cell */
        x0 = o.wx - 0.22f; x1 = o.wx + 0.22f;
        z0 = o.wz - 0.22f; z1 = o.wz + 0.22f;
    }
    *bx0 = x0; *bz0 = z0; *bx1 = x1; *bz1 = z1;
}

/* C&C's white footprint bracket. Drawn in world space on the ground so it sits under the
   model the way the original selection box did. */
void draw_selection(void)
{
    if (g_selected.empty()) return;
    glDisable(GL_TEXTURE_2D);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    glColor3f(1.0f, 1.0f, 1.0f);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (!visible(o) || !is_selected(o)) continue;
        float x0, z0, x1, z1;
        sel_bracket_rect(o, &x0, &z0, &x1, &z1);
        const float lx = (x1 - x0) * 0.30f, lz = (z1 - z0) * 0.30f;
        /* ON THE GROUND, not at a fixed world height. This used to be a constant
           y = 0.09f, which is only the ground on a map whose terrain happens to sit at
           zero. SCB01EA's heightmap runs 0..194, so the brackets floated clear of the
           units -- the project owner saw them "up in the sky", and the same bug is why they did not
           appear under anything on hilly ground. Each corner now takes its own terrain
           height, so the bracket lies on the slope the unit is standing on.
           The 0.09 lift is kept as a lift ABOVE the terrain rather than an absolute
           height; it is what keeps the line off the ground it is drawn on. */
        const float ly = SEL_LIFT;
        #define SELY(px, pz) (terrain_y((px), (pz)) + ly)
        glBegin(GL_LINES);
        glVertex3f(x0, SELY(x0, z0), z0); glVertex3f(x0 + lx, SELY(x0 + lx, z0), z0);
        glVertex3f(x0, SELY(x0, z0), z0); glVertex3f(x0, SELY(x0, z0 + lz), z0 + lz);
        glVertex3f(x1, SELY(x1, z0), z0); glVertex3f(x1 - lx, SELY(x1 - lx, z0), z0);
        glVertex3f(x1, SELY(x1, z0), z0); glVertex3f(x1, SELY(x1, z0 + lz), z0 + lz);
        glVertex3f(x0, SELY(x0, z1), z1); glVertex3f(x0 + lx, SELY(x0 + lx, z1), z1);
        glVertex3f(x0, SELY(x0, z1), z1); glVertex3f(x0, SELY(x0, z1 - lz), z1 - lz);
        glVertex3f(x1, SELY(x1, z1), z1); glVertex3f(x1 - lx, SELY(x1 - lx, z1), z1);
        glVertex3f(x1, SELY(x1, z1), z1); glVertex3f(x1, SELY(x1, z1 - lz), z1 - lz);
        #undef SELY
        glEnd();
    }
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

/* Cell -> engine input pixels. Done inside the brain when the instrumentation is there,
   because OpenCNC3D_Cell_To_Pixel round-trips its own answer through Pixel_To_Coord and so
   reports a rejected click honestly. The fallback is the same arithmetic here. */
bool engine_pixels_for_cell(int cell_x, int cell_y, int* px, int* py)
{
    if (BrainCellToPixel)
        return BrainCellToPixel(cell_x, cell_y, px, py);
    if (!BrainGetView) return false;
    int v[11];
    BrainGetView(v);                     /* TacPixelX,Y, TacLeptonW,H, TacCoordX,Y, ... */
    const int lx = cell_x * 256 + 128 - v[4];
    const int ly = cell_y * 256 + 128 - v[5];
    *px = ((lx * 24) + 128) / 256 + v[0];
    *py = ((ly * 24) + 128) / 256 + v[1];
    return (unsigned)lx < (unsigned)v[2] && (unsigned)ly < (unsigned)v[3];
}

/* THE ENGINE PIXEL FOR A PICKED OBJECT. Every picked object is aimed at the centre of its
   Target_Coord cell, and the engine answers with MapClass::Close_Object, the nearest
   object to that point. A building counts as standing at the centre of each of its cells,
   so an aircraft sitting on a helipad lost every time: the helicopter is parked on the
   corner the pad's four cells share, the click went to the middle of one of those cells,
   and the pad was nearer. The order became an attack on the pad, and the helicopter took
   no damage however long it sat there. A LANDED aircraft is therefore aimed at its own
   centre, to the pixel, which is where a click on its sprite lands in the 1995 game and
   where Close_Object measures it from. An aircraft in flight is in no cell at all, and
   Close_Object finds it by its own raised point; that aim is left as it was. */
bool engine_pixels_for_object(const SimObject* o, int tx, int ty, int* px, int* py)
{
    if (!o || o->kind != K_AIRCRAFT || o->alt != 0)
        return engine_pixels_for_cell(tx, ty, px, py);
    const int lx = (int)lroundf(o->ex * 256.0f), ly = (int)lroundf(o->ez * 256.0f);
    if (lx < 0 || ly < 0 || !engine_pixels_for_cell(lx >> 8, ly >> 8, px, py))
        return engine_pixels_for_cell(tx, ty, px, py);
    *px += (((lx & 255) - 128) * 24) / 256;
    *py += (((ly & 255) - 128) * 24) / 256;
    return true;
}

/* Our ObjKind -> the brain's DllObjectTypeEnum, for CNC_Select_Object. */
int dll_type_of(ObjKind k)
{
    switch (k) {
    case K_INFANTRY: return INFANTRY;
    case K_UNIT:     return UNIT;
    case K_AIRCRAFT: return AIRCRAFT;
    case K_BUILDING: return BUILDING;
    /* a ship: until the kind existed every Red Alert vessel came through as K_OTHER and
       answered UNKNOWN here, so no click in the 3D modes could select one */
    case K_VESSEL:   return VESSEL;
    default:         return UNKNOWN;
    }
}

/* The ring this object shows now, in world cells, or false for none. */
bool gap_ring_of(const SimObject& o, float* cx, float* cz, float* r)
{
    if (!g_raModule || o.id < 0 || o.str <= 0 || !is_players(o) || !is_selected(o)) return false;
    if (o.kind == K_BUILDING && !strcmp(o.type, "GAP")) {
        *cx = floorf(o.ex) + 0.5f;
        *cz = floorf(o.ez) + 0.5f;
        *r = (float)gap_radius_cells();
    } else if (o.kind == K_UNIT && !strcmp(o.type, "MGG")) {
        *cx = o.wx;
        *cz = o.wz;
        *r = MGG_RING_CELLS;
    } else {
        return false;
    }
    return *r > 0.0f;
}

void gap_ring_record(const SimObject& o, bool classic, float cx, float cz, float r,
                            const float* col, const float* row)
{
    if (g_gapRingRecs.size() >= 64) return;
    GapRingRec q;
    memset(&q, 0, sizeof q);
    snprintf(q.type, sizeof q.type, "%s", o.type);
    q.id = o.id; q.classic = classic ? 1 : 0;
    q.cx = cx; q.cz = cz; q.r = r;
    for (int k = 0; k < 16; k++) { q.col[k] = col[k]; q.row[k] = row[k]; }
    g_gapRingRecs.push_back(q);
}

/* The ring in the 3D modes: a thin line on the ground, each point at the terrain under it
   lifted as the selection bracket is, drawn after the shroud like the bracket so it reads
   over every cell it reaches. One pixel wide for every 720 rows of the buffer it is drawn
   into, so it keeps the same weight at any window height and a supersampled buffer's
   wider line comes back down to it. White at 0.7, a lighter stroke than the bracket's. */
void gap_ring_line(float cx, float cz, float r)
{
    /* four points to a cell of the circumference, so the line follows the ground's rises
       and never cuts a chord through a hill */
    int n = (int)(2.0f * (float)M_PI * r * 4.0f);
    n = n < 48 ? 48 : (n > 1024 ? 1024 : n);
    glBegin(GL_LINE_LOOP);
    for (int k = 0; k < n; k++) {
        const float a = 2.0f * (float)M_PI * (float)k / (float)n;
        const float x = cx + r * cosf(a), z = cz + r * sinf(a);
        glVertex3f(x, terrain_y(x, z) + SEL_LIFT, z);
    }
    glEnd();
}

void draw_gap_rings(int fbw, int fbh)
{
    g_gapRingRecs.clear();
    if (!g_raModule || g_selected.empty()) return;
    GLboolean blendWas = GL_FALSE;
    GLint srcWas = GL_SRC_ALPHA, dstWas = GL_ONE_MINUS_SRC_ALPHA;
    float lw = 1.0f;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        float cx, cz, r;
        if (!visible(o) || !gap_ring_of(o, &cx, &cz, &r)) continue;
        if (g_gapRingRecs.empty()) {
            GLint vp[4] = { 0, 0, 0, 0 };
            glGetIntegerv(GL_VIEWPORT, vp);
            lw = fminf(4.0f, fmaxf(1.0f, floorf((float)vp[3] / 720.0f + 0.5f)));
            blendWas = glIsEnabled(GL_BLEND);
            glGetIntegerv(GL_BLEND_SRC, &srcWas);
            glGetIntegerv(GL_BLEND_DST, &dstWas);
            glDisable(GL_TEXTURE_2D);
            glDepthMask(GL_FALSE);
            glDisable(GL_DEPTH_TEST);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glLineWidth(lw);
            glColor4f(1.0f, 1.0f, 1.0f, 0.70f);
        }
        gap_ring_line(cx, cz, r);
        float col[16], row[16];
        for (int k = 0; k < 16; k++) {
            const float a = 2.0f * (float)M_PI * (float)k / 16.0f;
            const float x = cx + r * cosf(a), z = cz + r * sinf(a);
            world_to_screen(x, terrain_y(x, z) + SEL_LIFT, z, fbw, fbh, &col[k], &row[k]);
        }
        gap_ring_record(o, false, cx, cz, r, col, row);
    }
    if (g_gapRingRecs.empty()) return;
    /* AND CLEAR OF THE FOG, as the pointer is (fx_fog_mask_hole_begin says how). Enhanced
       lays its fog of war on in the resolve from a mask built before this pass, so a ring
       running over fogged or unexplored ground went dim or black with it, where Classic
       draws it over the shroud. The same lines again, into the mask, keep their pixels
       clear. Nothing happens when the mask is not in use (N64). */
    if (fx_fog_mask_hole_begin()) {
        glDisable(GL_DEPTH_TEST);
        glLineWidth(lw);
        for (size_t i = 0; i < g_gapRingRecs.size(); i++)
            gap_ring_line(g_gapRingRecs[i].cx, g_gapRingRecs[i].cz, g_gapRingRecs[i].r);
        fx_fog_mask_hole_end();
    }
    glLineWidth(1.0f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBlendFunc((GLenum)srcWas, (GLenum)dstWas);
    if (!blendWas) glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

/* The engine's RTTI for a soldier, a unit or a building, for OpenCNC3D_Weapon_Range; -1 for
   any other kind. The two games number their RTTI lists differently. Soldiers are asked
   only by rangeringdump, which shows a gate that a selected rifleman is armed yet has no
   outline. */
int range_rtti_of(const SimObject& o)
{
    switch (o.kind) {
    case K_INFANTRY: return g_raModule ? 13 : 1;
    case K_UNIT:     return g_raModule ? 28 : 3;
    case K_BUILDING: return g_raModule ? 5 : 7;
    default:         return -1;
    }
}

/* The outline this object shows now: its firing centre and reach in world cells, and the
   brain's range and muzzle in leptons; false for none. */
bool range_ring_of(const SimObject& o, float* cx, float* cz, float* r, int* range,
                          int* muzzle)
{
    if (!BrainWeaponRange || o.id < 0 || o.str <= 0 || !is_players(o) || !is_selected(o))
        return false;
    if (o.kind != K_BUILDING && !range_ring_launcher(o)) return false;
    const int rtti = range_rtti_of(o);
    if (rtti < 0) return false;
    int best = 0, bestMuzzle = 0, bdx = 0, bdy = 0;
    for (int which = 0; which < 2; which++) {
        int dx = 0, dy = 0, mz = 0;
        const int rg = BrainWeaponRange(rtti, o.id, which, &dx, &dy, &mz);
        if (rg > 0 && rg + mz > best + bestMuzzle) {
            best = rg; bestMuzzle = mz; bdx = dx; bdy = dy;
        }
    }
    if (best <= 0) return false;
    /* a building from the engine's own centre, a vehicle from where it is drawn, so the
       outline moves with it between ticks */
    const float ox = o.kind == K_BUILDING ? o.ex : o.wx;
    const float oz = o.kind == K_BUILDING ? o.ez : o.wz;
    *cx = ox + (float)bdx / 256.0f;
    *cz = oz + (float)bdy / 256.0f;
    *r = (float)(best + bestMuzzle) / 256.0f;
    *range = best; *muzzle = bestMuzzle;
    return true;
}

/* A record of one ring, for rangeringdump: everything but the points. */
RangeRingRec range_ring_rec(const SimObject& o, bool classic, int range, int muzzle,
                                   float cx, float cz, float r)
{
    RangeRingRec q;
    memset(&q, 0, sizeof q);
    snprintf(q.type, sizeof q.type, "%s", o.type);
    q.id = o.id; q.classic = classic ? 1 : 0; q.kind = (int)o.kind;
    q.range = range; q.muzzle = muzzle;
    q.cx = cx; q.cz = cz; q.r = r;
    q.clock = range_ring_clock();
    q.phase = range_ring_phase(q.clock);
    q.dashes = range_ring_dash_count(r);
    q.rmin = 1e9f; q.rmax = -1.0f;
    for (int k = 0; k < 8; k++) { q.rdir[k] = -1.0f; q.adir[k] = 999.0f; }
    return q;
}

/* One drawn point, dx,dz cells from the centre, into the record's measurements. */
void range_ring_measure(RangeRingRec* q, float dx, float dz)
{
    const float d = sqrtf(dx * dx + dz * dz);
    if (d < q->rmin) q->rmin = d;
    if (d > q->rmax) q->rmax = d;
    const float deg = atan2f(dz, dx) * (180.0f / 3.14159265f);
    for (int k = 0; k < 8; k++) {
        float off = fmodf(deg - 45.0f * (float)k + 540.0f, 360.0f) - 180.0f;
        off = fabsf(off);
        if (off < q->adir[k]) { q->adir[k] = off; q->rdir[k] = d; }
    }
}

/* The dashes of one ring in the 3D modes, each on the ground at four points to a cell of
   its length, so it follows the ground's rises rather than cutting a chord through a hill.
   With a record, every point drawn is measured into it. */
void range_ring_draw(float cx, float cz, float r, double phase, int n, RangeRingRec* q)
{
    const double per = RANGE_RING_TAU / (double)n;
    const float len = RANGE_RING_DUTY * (float)per * r;
    int m = (int)ceilf(len * 4.0f);
    m = m < 2 ? 2 : (m > 16 ? 16 : m);
    glBegin(GL_LINES);
    for (int j = 0; j < n; j++) {
        float px = 0.0f, py = 0.0f, pz = 0.0f;
        for (int s = 0; s <= m; s++) {
            const double a = phase + per * ((double)j + (double)RANGE_RING_DUTY * s / m);
            const float dx = r * (float)cos(a), dz = r * (float)sin(a);
            const float x = cx + dx, z = cz + dz, y = terrain_y(x, z) + SEL_LIFT;
            if (s > 0) { glVertex3f(px, py, pz); glVertex3f(x, y, z); }
            px = x; py = y; pz = z;
            if (q) range_ring_measure(q, dx, dz);
        }
    }
    glEnd();
}

/* The outlines in the 3D modes, drawn as the Gap Generator's ring is (draw_gap_rings): on
   the ground under the selection brackets, after the shroud, one pixel wide for every 720
   rows of the buffer, cut out of Enhanced's fog of war. A fainter stroke than that ring,
   white at 0.5, so several selected towers read as light guide lines rather than a cage. */
void draw_range_rings(int fbw, int fbh)
{
    g_rangeRingRecs.clear();
    if (g_selected.empty() || !BrainWeaponRange) return;
    GLboolean blendWas = GL_FALSE;
    GLint srcWas = GL_SRC_ALPHA, dstWas = GL_ONE_MINUS_SRC_ALPHA;
    float lw = 1.0f;
    for (size_t i = 0; i < g_objects.size() && g_rangeRingRecs.size() < (size_t)RANGE_RING_MAX; i++) {
        const SimObject& o = g_objects[i];
        float cx, cz, r;
        int range, muzzle;
        if (!visible(o) || !range_ring_of(o, &cx, &cz, &r, &range, &muzzle)) continue;
        if (g_rangeRingRecs.empty()) {
            GLint vp[4] = { 0, 0, 0, 0 };
            glGetIntegerv(GL_VIEWPORT, vp);
            lw = fminf(4.0f, fmaxf(1.0f, floorf((float)vp[3] / 720.0f + 0.5f)));
            blendWas = glIsEnabled(GL_BLEND);
            glGetIntegerv(GL_BLEND_SRC, &srcWas);
            glGetIntegerv(GL_BLEND_DST, &dstWas);
            glDisable(GL_TEXTURE_2D);
            glDepthMask(GL_FALSE);
            glDisable(GL_DEPTH_TEST);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glLineWidth(lw);
            glColor4f(1.0f, 1.0f, 1.0f, 0.5f);
        }
        RangeRingRec q = range_ring_rec(o, false, range, muzzle, cx, cz, r);
        range_ring_draw(cx, cz, r, q.phase, q.dashes, &q);
        for (int k = 0; k < 16; k++) {
            const int j = k * q.dashes / 16;
            for (int g = 0; g < 2; g++) {
                const double a = range_ring_dash_mid(q.phase, q.dashes, j, g != 0);
                const float x = cx + r * (float)cos(a), z = cz + r * (float)sin(a);
                float sc, sr;
                world_to_screen(x, terrain_y(x, z) + SEL_LIFT, z, fbw, fbh, &sc, &sr);
                if (g) { q.gcol[k] = sc; q.grow[k] = sr; }
                else   { q.col[k] = sc; q.row[k] = sr; q.wx[k] = x; q.wz[k] = z; }
            }
        }
        g_rangeRingRecs.push_back(q);
    }
    if (g_rangeRingRecs.empty()) return;
    /* clear of Enhanced's fog of war, as the Gap Generator's ring is: the dashes only, so
       the ground in the gaps keeps its fog */
    if (fx_fog_mask_hole_begin()) {
        glDisable(GL_DEPTH_TEST);
        glLineWidth(lw);
        for (size_t i = 0; i < g_rangeRingRecs.size(); i++) {
            const RangeRingRec& q = g_rangeRingRecs[i];
            range_ring_draw(q.cx, q.cz, q.r, q.phase, q.dashes, NULL);
        }
        fx_fog_mask_hole_end();
    }
    glLineWidth(1.0f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBlendFunc((GLenum)srcWas, (GLenum)dstWas);
    if (!blendWas) glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

int  g_selCount = 0;
char g_selWhat[32] = "";
char g_selMission[24] = "";
int  g_selNav = -1;
int  g_selTar = -1;

void sync_selection_from_brain(void)
{
    if (!BrainDumpSel) return;
    g_selected.clear();
    g_selCount = 0;
    g_selWhat[0] = 0;
    g_selMission[0] = 0;
    g_selNav = g_selTar = -1;

    FILE* f = capture_brain_call(BrainDumpSel);
    if (!f) return;
    char line[512];
    while (fgets(line, sizeof(line), f)) {
        if (strncmp(line, "SEL|", 4) != 0) continue;
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        char* f2[24];
        const int nf = split_pipes(line, f2, 24);
        if (nf < 4) continue;
        const ObjKind k = kind_from(f2[1]);
        const int id = field(f2, nf, "id", -1);
        if (id < 0) continue;
        g_selected.push_back((int)k * 100000 + id);
        if (!g_selCount) {
            snprintf(g_selWhat, sizeof(g_selWhat), "%s", f2[2]);
            str_field(f2, nf, "mission", g_selMission, sizeof(g_selMission));
            g_selNav = field(f2, nf, "navcell", -1);
            g_selTar = field(f2, nf, "tarcell", -1);
        }
        g_selCount++;
    }
}

void add_order_mark(int cx, int cy, int kind)
{
    OrderMark m;
    m.x = (float)cx + 0.5f;
    m.z = (float)cy + 0.5f;
    m.born = g_engineFrame;
    m.kind = kind;
    g_orderMarks.push_back(m);
}

int g_curCircMesh = -2;
bool g_rallyMarksOn = true;

/* THE BARRACKS' OWN FLAG, lifted out and re-used. Reported: "Take the Flag Pole
   and Animated flag from the Barracks, seperate it, and use it for the Rally Point for
   all buildings. Show the flag if you have set a rally point, and have the building
   selected. Make the flag the player color."

   It replaces a green ring and cross drawn in lines. The ring was legible but it was
   OURS; the flag is the cartridge's, it is the only flag in the ROM, and it already
   carries a real wave (PYLE's slot 30 clip: the middle segment swings 266 units in x and
   427 in z with 53 degrees of yaw). See bake_rally_flag in bake5.py for the extraction --
   the pole is the first three triangles of the Barracks BODY, not a node of its own.

   PLAYER COLOUR BY MULTIPLY, not by palette. The flag's authored colours are near-neutral
   grey and white (120,120,120 and 220,220,220), so glColor with the house's own colour --
   the same house_colour() the selection and the radar use -- carries GDI gold and Nod red
   straight through GL_MODULATE with no second texture and no TLUT swap. That is why
   bake_rally_flag deliberately does NOT whiten this mesh.

   The wave runs off g_engineFrame, so two --shot runs are identical and the flag does not
   speed up with the frame rate. */
int rally_flag_mesh(void)
{
    /* File scope and reset in efx_mesh_reset, NOT a function-local static: it is an index
       into g_pack, and the note there records what a surviving one did to the ion. */
    if (g_rallyFlagCache == -2) {
        std::map<std::string, PackType>::iterator it = g_pack.type.find("RALLYFL");
        g_rallyFlagCache = (it == g_pack.type.end()) ? -1 : it->second.mesh;
    }
    return g_rallyFlagCache;
}

void draw_rally_marks(void)
{
    if (!g_rallyMarksOn || !BrainGetRally) return;
    const int fm = rally_flag_mesh();
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING || o.id < 0 || o.limbo) continue;
        if (!is_selected(o)) continue;      /* only for the factory you have selected */
        /* AND ONLY YOURS. An enemy building can be selected now (ui_left_click routes a
           foreign click through the engine's own door), and where its factory sends what
           it builds is not the player's to see. */
        if (!is_players(o)) continue;
        int cx = -1, cy = -1;
        if (!BrainGetRally(o.id, &cx, &cy)) continue;
        if (cx < 0 || cy < 0) continue;
        const float x = (float)cx + 0.5f, z = (float)cy + 0.5f;

        if (fm >= 0) {
            float r, g, b;
            house_colour(o, &r, &g, &b);
            const PackMesh& m = g_pack.mesh[fm];
            const float nf = (float)(m.animFrames > 0 ? m.animFrames : 1);
            const float t = (float)(g_engineFrame < 0 ? 0 : (g_engineFrame % (int)nf));
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
            g_meshTintR = (unsigned char)(r * 255.0f + 0.5f);
            g_meshTintG = (unsigned char)(g * 255.0f + 0.5f);
            g_meshTintB = (unsigned char)(b * 255.0f + 0.5f);
            draw_mesh(fm, x, z, 0, MODE_OPAQUE, 0, 0.0f, mesh_house(o), 1.0f, 0.0f,
                      false, WOBBLE_NONE, t);
            glEnable(GL_TEXTURE_2D);   /* draw_mesh may leave it off after untextured tris */
            draw_mesh(fm, x, z, 0, MODE_CUTOUT, 0, 0.0f, mesh_house(o), 1.0f, 0.0f,
                      false, WOBBLE_NONE, t);
            glDisable(GL_TEXTURE_2D);
            g_meshTintR = g_meshTintG = g_meshTintB = 255;   /* one draw, then hand it back */
            glColor3f(1.0f, 1.0f, 1.0f);
            glDepthMask(GL_FALSE);
            glEnable(GL_BLEND);
            continue;
        }

        /* A pack from before the flag was baked. The ring is kept for exactly that case
           rather than deleted, so an old pack shows SOMETHING at the rally cell instead
           of nothing at all, which would read as the rally point not being set. */
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glColor3f(0.25f, 1.0f, 0.35f);
        const float y = terrain_y(x, z) + 0.10f;
        const float rr = 0.42f;
        glBegin(GL_LINE_LOOP);
        for (int k = 0; k < 20; k++) {
            const float a = (float)k * (2.0f * (float)M_PI / 20.0f);
            glVertex3f(x + rr * cosf(a), y, z + rr * sinf(a));
        }
        glEnd();
        glBegin(GL_LINES);
        glVertex3f(x - rr, y, z);      glVertex3f(x + rr, y, z);
        glVertex3f(x, y, z - rr);      glVertex3f(x, y, z + rr);
        glEnd();
        glDepthMask(GL_TRUE);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_TEXTURE_2D);
        glColor3f(1.0f, 1.0f, 1.0f);
    }
}

void draw_order_marks(void)
{
    if (g_orderMarks.empty()) return;
    /* The move marker is a real model on the ground and goes through the ordinary mesh
       path, so it takes the terrain height and the camera like everything else. Drawn
       before the line-drawn markers because that pass turns texturing off. */
    const int cc = curcirc_mesh();
    if (cc >= 0) {
        /* Enhanced: the remastered rings, on the cartridge's own clip, at their own size.
           c3d_have first: the cursor models (and the remastered ones with them) are
           resolved on the first cursor draw, and a marker can come before any. */
        c3d_have();
        const int dm = (ecur_on() && g_ecurCirc >= 0) ? g_ecurCirc : cc;
        const PackMesh& cm = g_pack.mesh[dm];
        const float save = MODEL_SCALE;
        MODEL_SCALE = save * ecur_rescale(dm);
        for (size_t i = 0; i < g_orderMarks.size(); i++) {
            const OrderMark& m = g_orderMarks[i];
            if (m.kind != 0)
                continue;                     /* attack and refused stay line-drawn */
            const float t = order_mark_age(m);
            const float f = (cm.animFrames > 1)
                          ? t * (float)(cm.animFrames - 1) : -1.0f;
            draw_mesh(dm, m.x, m.z, -1, MODE_OPAQUE,
                      0, 0.0f, 0, 1.0f, 0.012f, false, WOBBLE_NONE, f);
            draw_mesh(dm, m.x, m.z, -1, MODE_CUTOUT,
                      0, 0.0f, 0, 1.0f, 0.012f, false, WOBBLE_NONE, f);
            ecur_glow(dm, m.x, m.z, -1, 0.012f, f);
            if (ecur_is(dm)) g_ecurMarkDraws++;
        }
        MODEL_SCALE = save;
    }
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    for (size_t i = 0; i < g_orderMarks.size(); i++) {
        const OrderMark& m = g_orderMarks[i];
        /* The cartridge's marker drew this one already. Fall back to the diamond only
           when the pack has no CURCIRC, so an old pack still shows something. */
        if (m.kind == 0 && cc >= 0)
            continue;
        /* AN ATTACK ORDER PAINTS NOTHING ON THE GROUND, and a guard here rather than a
           recolour is the point: there is no shape to get right, because neither the
           cartridge nor 1995 marks the ground where an attack was aimed. The console's
           one recovered order model is CURSOR_CIRCLES, which is the MOVE marker drawn
           above; 1995 answers an attack click with the attack CURSOR and the target's own
           white blush, and this renderer already draws both of those.

           The red diamond was ours, written as a debug instrument and meant to live
           behind --ordermarks. It became visible when the whole family was defaulted on,
           on the reasoning that the marker "became the cartridge's own model" -- true of
           the move marker and of nothing else, so the flip put a debug shape on every
           attack click.

           The MARK is still recorded. The refused/attack/move taxonomy is what the ORDER
           line prints and what the gates read; only the paint is gone. */
        if (m.kind == 1)
            continue;
        /* shrinks as it ages, exactly like the original's expanding-then-gone cursor,
           only inverted so the final frame is the smallest */
        const float t = 1.0f - order_mark_age(m);
        const float r = 0.20f + 0.45f * t;
        /* ON THE GROUND THIS MARK IS STANDING ON, not at a fixed world height. These two
           shapes were the last drawn things left on the hard-coded y = 0.10f that
           draw_selection was already corrected off: it is only the ground on a map whose
           heightmap happens to sit at zero, and SCB01EA's runs 0..194. On anything hilly
           the ring floated clear of the cell it was refusing -- a red shape hanging over
           empty ground with nothing under it, which is exactly how a stray debug
           instrument reads. Each vertex takes its own terrain height for the same reason
           the bracket's corners do: at this radius the two ends of a slashed ring can sit
           on visibly different ground. */
        #define OMY(px, pz) (terrain_y((px), (pz)) + 0.10f)
        if (m.kind == 2) {
            /* REFUSED: a no-entry ring with a slash, in red. Painted where the green
               confirm diamond used to be painted dishonestly: the engine is not going
               to do anything with this click and the ground should say so. */
            glColor3f(1.0f, 0.25f, 0.20f);
            glBegin(GL_LINE_LOOP);
            for (int k = 0; k < 16; k++) {
                const float a = (float)k * (float)M_PI / 8.0f;
                const float vx = m.x + r * cosf(a), vz = m.z + r * sinf(a);
                glVertex3f(vx, OMY(vx, vz), vz);
            }
            glEnd();
            const float d = r * 0.70710678f;
            glBegin(GL_LINES);
            glVertex3f(m.x - d, OMY(m.x - d, m.z - d), m.z - d);
            glVertex3f(m.x + d, OMY(m.x + d, m.z + d), m.z + d);
            glEnd();
            continue;
        }
        if (m.kind) glColor3f(1.0f, 0.25f, 0.20f);
        else        glColor3f(0.25f, 1.0f, 0.35f);
        glBegin(GL_LINE_LOOP);
        glVertex3f(m.x - r, OMY(m.x - r, m.z), m.z);
        glVertex3f(m.x, OMY(m.x, m.z - r), m.z - r);
        glVertex3f(m.x + r, OMY(m.x + r, m.z), m.z);
        glVertex3f(m.x, OMY(m.x, m.z + r), m.z + r);
        glEnd();
        #undef OMY
    }
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

/* Left click on the map. Selects what was picked, or clears the selection on bare
   ground. Shift adds. Returns the picked object index, or -1.

   TWO DOORS, and who owns the thing under the pointer decides which one the click takes:
   CNC_Select_Object for the player's own, and the engine's own Selection_At_Mouse for
   everything else, because CNC_Select_Object will not select what the player does not
   own. The block inside carries the whole account. */
int ui_left_click(float col, float row, int fbw, int fbh, bool additive)
{
    /* Placement owns the map click. Keep the scripted and SDL mouse paths on the
       same engine request, so a Classic click cannot become a selection instead. */
    if (sb_placing()) {
        int cx = -1, cy = -1;
        if (place_origin_at(col, row, fbw, fbh, &cx, &cy)) sb_place_at(cx, cy);
        return -1;
    }
    /* The card sits over the world in its corner; a press there is its, not the map's. */
    if (uc_click(col, row, fbw, fbh)) return -1;
    const PickInfo p = pick_at(col, row, fbw, fbh);
    const bool hit = p.index >= 0;
    const char* verdict = "empty";

    if (!BrainSelect || !BrainClearSel) {
        printf("SELECT|at=%.1f,%.1f|NO INPUT EXPORTS\n", col, row);
        return p.index;
    }

    /* Latched Repair / Sell mode: a left click on an own building IS the structure
       command, not a selection (Mouse_Left_Release routes ACTION_REPAIR / ACTION_SELL
       to the repair and sell events). The heap id goes straight to the engine, which
       re-validates everything server-side: DLLExportClass::Repair checks Can_Repair
       and ownership, Sell checks Can_Demolish, so a wrong click is a no-op there.
       A click that hits nothing repairable keeps the mode, exactly like 1995;
       right-click or the panel button leaves it. */
    if ((g_sbRepairOn || g_sbSellOn || g_sbPowerOn) && g_sb.StructureReq) {
        if (hit) {
            const SimObject& o = g_objects[p.index];
            if (o.kind == K_BUILDING && is_players(o) && o.id >= 0) {
                g_sb.StructureReq(g_sbPowerOn ? INPUT_STRUCTURE_POWER : g_sbRepairOn ? INPUT_STRUCTURE_REPAIR
                                               : INPUT_STRUCTURE_SELL, 0, o.id);
                printf("STRUCT|%s|%s|id=%d|str=%d/%d\n",
                       g_sbPowerOn ? "power" : g_sbRepairOn ? "repair" : "sell", o.type, o.id, o.str, o.maxstr);
                return p.index;
            }
            /* A UNIT ON THE REPAIR BAY SELLS BACK, the 1995 sell-unit click
               (display.cpp's ACTION_SELL_UNIT, then EventClass::SELL on the unit). Its own
               door, OpenCNC3D_Sell_Unit, and never the bay's: selling the bay sells the unit
               on it only if the unit is still there when the bay's deconstruction runs, and
               sells the bay otherwise. */
            if (g_sbSellOn && sellable_unit(o)) {
                const int rtti = brain_rtti_of(o.kind);
                const bool ok = BrainSellUnit && rtti >= 0 && BrainSellUnit(0, rtti, o.id);
                printf("STRUCT|sell|UNIT|%s|id=%d|str=%d/%d|%s\n", o.type, o.id, o.str, o.maxstr,
                       ok ? "sold" : BrainSellUnit ? "REFUSED by the engine" : "NO BRAIN EXPORT");
                return p.index;
            }
        }
        /* NO SELLABLE OBJECT: 1995 does not give up here, it falls through to the CELL
           and sells an owned wall standing on it (display.cpp:3306-3313, then 3971-3976
           posting a CELL target, then event.cpp:459 -> HouseClass::Sell_Wall). The
           structure request is the WRONG door for that -- DLLExportClass::Sell builds a
           KIND_BUILDING target and can only reach BuildingClass::Sell_Back, and a wall is
           not a BuildingClass. The right door is the stock
           INPUT_REQUEST_SELL_AT_POSITION, which lands on PlayerPtr->Sell_Wall(cell), and
           the engine re-validates the ownership we tested here. */
        if (g_sbSellOn && BrainInput && p.onMap) {
            const WallCell* w = sellable_wall_at(p.cellX, p.cellY);
            if (w) {
                int px, py;
                if (!engine_pixels_for_cell(p.cellX, p.cellY, &px, &py)) {
                    printf("STRUCT|sell|WALL|cell=%d,%d|REJECTED by the engine view\n",
                           p.cellX, p.cellY);
                    return p.index;
                }
                BrainInput(INPUT_REQUEST_SELL_AT_POSITION, 0, 0, px, py, 0, 0);
                printf("STRUCT|sell|WALL|cell=%d,%d|owner=%s\n",
                       p.cellX, p.cellY, w->owner);
                return p.index;
            }
        }
        printf("STRUCT|%s|at=%.1f,%.1f|no own building here|mode kept\n",
               g_sbRepairOn ? "repair" : "sell", col, row);
        return p.index;
    }

    if (!additive)
        BrainClearSel(0);
    if (hit) {
        const SimObject& o = g_objects[p.index];
        /* AN ENEMY IS NOT OURS TO SELECT THROUGH OUR OWN DOOR, so it goes through the
           engine's. All four arms of CNC_Select_Object test `obj->House == PlayerPtr`
           before they will call Select() (dllinterface.cpp:831-896), which is why a click
           on anything the player does not own has always printed "not-yours" and left the
           brackets off. 1995 selects it, and the code for that is already in this build:
           DisplayClass::TacticalClass::Selection_At_Mouse asks Close_Object what is under
           the pointer and hands it to Mouse_Left_Release with ACTION_SELECT
           (display.cpp:3520-3527), which ends in ObjectClass::Select (object.cpp:916) --
           and Select() never asks who owns the thing. INPUT_REQUEST_SELECT_AT_POSITION is
           the stock export that reaches it (dllinterface.cpp:3751-3768).

           ONLY ON A PLAIN CLICK, and that asymmetry is the point rather than an omission.
           When Close_Object finds nothing -- a shrouded cell, which Selection_At_Mouse
           refuses at display.cpp:3499 and :3516, or a re-pick that simply misses -- the
           else arm at display.cpp:3529 calls Unselect_All on the line below it. On a plain
           click BrainClearSel has already run above, so that costs nothing. On a SHIFT
           click it would throw away the units the player had just gathered, which is a
           worse bug than the one being closed, so shift keeps the old door and an enemy
           stays unselectable by it.

           SHIFT IS READ ON THE FAR SIDE TOO: Selection_At_Mouse asks
           DLL_Export_Get_Input_Key_State(KN_LSHIFT), which reads the special-key flags
           that only ui_order_at ever sets and that it restores to zero on its way out. So
           the door sees no shift here and takes its ACTION_SELECT arm, not the toggle.

           THE ENGINE'S PICK IS NOT OUR PICK. Close_Object scans the clicked cell and its
           eight neighbours, keeps the nearest occupier, and then drops even that one if it
           is more than 0xC0 leptons -- three quarters of a cell -- away
           (map.cpp:1863-1942). We aim at the object's own Target_Coord cell, so what the
           silhouette picked is normally what comes back, but a crowd can put a neighbour
           nearer. The brackets follow the engine either way and seldump names what it
           took, which is rule 2 above doing its job rather than an exception to it. */
        const int t = dll_type_of(o.kind);
        const bool mine = is_players(o);
        bool ok = false;
        const char* miss = mine ? "refused" : "not-yours";
        if (t != UNKNOWN && o.id >= 0) {
            if (mine) {
                ok = BrainSelect(0, t, o.id);
            } else if (!additive && BrainInput) {
                int px, py;
                if (!engine_pixels_for_object(&o, o.tcx, o.tcy, &px, &py)) {
                    miss = "off-engine-view";
                } else {
                    BrainInput(INPUT_REQUEST_SELECT_AT_POSITION, 0, 0, px, py, 0, 0);
                    /* The request answers nothing, so the engine's own list is the only
                       witness that it took. The read at the tail of this function repeats
                       this one harmlessly. */
                    sync_selection_from_brain();
                    ok = g_selCount > 0;
                    if (!ok) miss = "engine-saw-nothing";
                }
            }
        }
        verdict = ok ? "selected" : miss;
        printf("SELECT|at=%.1f,%.1f|cell=%d,%d|hit=%s|type=%s|house=%s|id=%d|%s\n",
               col, row, p.cellX, p.cellY, kind_name(o.kind), o.type, o.house, o.id,
               verdict);
    } else {
        printf("SELECT|at=%.1f,%.1f|cell=%d,%d|hit=none|%s\n",
               col, row, p.cellX, p.cellY, additive ? "unchanged" : "cleared");
    }
    sync_selection_from_brain();
    return p.index;
}

/* Would this box catch this object: drawn, mobile, known to the engine, and with its centre
   inside (the original's rule: a unit is caught when its own spot is inside the band, not
   when a corner of its sprite grazes it). The box's corners come in order. */
bool band_catches(const SimObject& o, float c0, float r0, float c1, float r1,
                         int fbw, int fbh, ScreenPoly* s)
{
    if (!visible(o)) return false;
    if (o.kind != K_UNIT && o.kind != K_INFANTRY && o.kind != K_AIRCRAFT && o.kind != K_VESSEL) return false;
    /* RA's original Select_These admits selectable civilians/scientists
       with Select(true). Keep that eligibility in the engine; TD retains
       its existing ownership rule through CNC_Select_Object. */
    if (o.id < 0 || dll_type_of(o.kind) == UNKNOWN) return false;
    if (!BrainBandSelect && !selectable_by_player(o)) return false;
    *s = object_screen_poly(o, fbw, fbh, false);
    /* no silhouette on this screen (all of it behind the camera, or no shape to
       project): its box is unset, so it has no centre to be inside anything, as a
       click's poly_contains already says */
    if (!s->ok) return false;
    float sc, sr;
    poly_centre(*s, &sc, &sr);
    return !(sc < c0 || sc > c1 || sr < r0 || sr > r1);
}

int ui_band_select(float c0, float r0, float c1, float r1,
                          int fbw, int fbh, bool additive)
{
    band_clamp_pointer(&c1, &r1, fbw, fbh);
    if (c1 < c0) { const float t = c0; c0 = c1; c1 = t; }
    if (r1 < r0) { const float t = r0; r0 = r1; r1 = t; }
    if (!BrainSelect || !BrainClearSel) { printf("BAND|NO INPUT EXPORTS\n"); return 0; }

    std::vector<size_t> cand;
    for (size_t i = 0; i < g_objects.size(); i++) {
        ScreenPoly s;
        if (band_catches(g_objects[i], c0, r0, c1, r1, fbw, fbh, &s)) cand.push_back(i);
    }

    if (!additive) {
        if (BrainBandWouldTake) {
            int would = 0;
            for (size_t k = 0; k < cand.size(); k++) {
                const SimObject& o = g_objects[cand[k]];
                if (BrainBandWouldTake(0, dll_type_of(o.kind), o.id)) would++;
            }
            if (would == 0) {
                sync_selection_from_brain();
                printf("BAND|%.0f,%.0f..%.0f,%.0f|empty|candidates=%d|kept=%d\n",
                       c0, r0, c1, r1, (int)cand.size(), g_selCount);
                return 0;
            }
        }
        BrainClearSel(0);
    }

    /* ONE VOICE FOR THE WHOLE BAND, chosen by the brain at BrainBandDone below. Opened
       only when the end is there to close it. */
    const bool voiced = BrainBandBegin && BrainBandDone && BrainBandBegin(0);
    const long voxBefore = g_sfxAsked;
    int n = 0;
    for (size_t k = 0; k < cand.size(); k++) {
        const SimObject& o = g_objects[cand[k]];
        if ((BrainBandSelect ? BrainBandSelect : BrainSelect)(0, dll_type_of(o.kind), o.id)) n++;
    }
    const long voxInLoop = g_sfxAsked - voxBefore;
    /* and the engine's own end of a band (BrainBandDone): others' units out of a mix,
       harvesters and MCVs out of a fresh box that caught anything else */
    sync_selection_from_brain();
    const int caught = g_selCount;
    if (BrainBandDone && BrainBandDone(0, additive ? 1 : 0)) {
        sync_selection_from_brain();
        printf("BANDTIDY|caught=%d|kept=%d\n", caught, g_selCount);
    }
    /* What the band asked the speakers for: during the selection and at its end. A band
       that took anything should ask once, at the end when the brain chose (voiced=1). */
    printf("BANDVOICE|voiced=%d|in-loop=%ld|at-end=%ld\n", voiced ? 1 : 0, voxInLoop,
           g_sfxAsked - voxBefore - voxInLoop);
    printf("BAND|%.0f,%.0f..%.0f,%.0f|took=%d|selection=%d\n", c0, r0, c1, r1, n, g_selCount);
    return n;
}

/* DOUBLE TAP ON A UNIT TAKES EVERY UNIT OF ITS TYPE IN VIEW. This is the band loop above
   with the rectangle test swapped for a type test: only the player's own mobile units,
   only what is drawn, and only what lands inside the TACTICAL rectangle rather than the
   whole frame. sb_tactical_right is the one function that already knows where the build
   panel starts and it answers the window width when there is no panel, so a unit standing
   behind the bar is not "in view" and is not taken.

   IT IS ALLOWED TO DECLINE, and the release handler depends on that. A fast double click
   on bare ground is how a player issues two move orders; returning false for anything
   that is not one of the player's own mobile units is what makes the caller fall through
   to the ordinary click path instead of swallowing the second order.

   1995 has the whole-screen version of this on E (options.cpp:106 KeySelectView, running
   Map.Select_These over the tactical rectangle at conquer.cpp:659-661). This is the same
   idea narrowed to one type, the two do not collide, and E stays free for the wider one. */
bool ui_select_same_type(float col, float row, int fbw, int fbh, bool additive)
{
    if (!BrainSelect || !BrainClearSel) { printf("SAMETYPE|NO INPUT EXPORTS\n"); return false; }
    const PickInfo p = pick_at(col, row, fbw, fbh);
    if (p.index < 0) return false;
    const SimObject& seed = g_objects[p.index];
    if (seed.kind != K_UNIT && seed.kind != K_INFANTRY && seed.kind != K_AIRCRAFT && seed.kind != K_VESSEL)
        return false;
    if (!selectable_by_player(seed)) return false;
    /* A DOUBLE TAP ON SOMETHING THE ENGINE WOULD DEPLOY IS A DEPLOY, AND NOT A SELECTION.
       Taking every MCV in view is a true answer to the gesture and a useless one: there is
       normally exactly one, it is already selected, and taking it again ATE the second
       click of the pair. So the one building a match opens with could not be laid down by
       the gesture every other unit answers to, and it needed a third, slower click --
       which reads as a dead double click rather than as a rule.

       Best_Object_Action decides it, which is the same authority ui_click_action's
       select-or-order split asks, so the two cannot disagree about what a click was for.
       ACTION_SELF is offered only over the player's own object with exactly one thing
       selected, so nothing else in view can reach this arm. */
    if (BrainProbe && g_selCount > 0) {
        int spx, spy;
        if (engine_pixels_for_cell(seed.tcx, seed.tcy, &spx, &spy)
            && BrainProbe(spx, spy) == CUR_ACTION_SELF) {
            printf("SAMETYPE|%s|at=%.1f,%.1f|declined=deploy\n", seed.type, col, row);
            fflush(stdout);
            return false;
        }
    }
    const ObjKind kind = seed.kind;
    char want[16];
    snprintf(want, sizeof(want), "%s", seed.type);
    const float right = sb_tactical_right(fbw, fbh);

    if (!additive)
        BrainClearSel(0);
    int n = 0;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != kind || strcmp(o.type, want) != 0) continue;
        if (!visible(o) || !selectable_by_player(o)) continue;
        const ScreenPoly s = object_screen_poly(o, fbw, fbh, false);
        float sc, sr;
        poly_centre(s, &sc, &sr);
        if (sc < 0.0f || sc >= right || sr < 0.0f || sr >= (float)fbh) continue;
        if (BrainSelect(0, dll_type_of(o.kind), o.id)) n++;
    }
    sync_selection_from_brain();
    printf("SAMETYPE|%s|at=%.1f,%.1f|right=%.0f|took=%d|selection=%d\n",
           want, col, row, right, n, g_selCount);
    fflush(stdout);
    return true;
}
