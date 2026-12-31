/* eyes_edit_height.cpp -- map editor: heights and coasts.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"
#include "autoheight_mod.h"

/* A DIGEST OF EXACTLY THE CORNERS THE SEA USES, so the fit can say -- rather than claim
   -- that it did not move one of them. Taken either side of the write, which is the only
   place in this file that touches g_pack.corner: if the two agree, no corner any of whose
   four cells is water changed, and that is the whole of the promise this feature makes to
   the water. A sampled height at one hand-picked cell is not the same test and was not
   enough: the first version of the gate read one lake cell that happened to sit where the
   fit would have written the byte it already had, so pulling the water guard out left the
   gate green while fifty-two other corners of sea moved. */
unsigned ah_wet_hash(void)
{
    unsigned h = 2166136261u;
    const int hw = g_gridW + 1;
    for (int gy = 0; gy <= g_gridH; gy++)
        for (int gx = 0; gx <= g_gridW; gx++) {
            if (!sbr_corner_wet(gx, gy)) continue;
            h = (h ^ (unsigned)g_pack.corner[gy * hw + gx]) * 16777619u;
            h = (h ^ (unsigned)(gy * hw + gx)) * 16777619u;
        }
    return h;
}

/* THE FIT. Returns the number of corners rewritten, or 0 with a reason in why. */
int ah_fit(char* why, int whyN)
{
    if (why && whyN > 0) why[0] = 0;
    if (!g_editHaveBin || g_pack.corner.empty()) {
        if (why) snprintf(why, whyN, "this map carries no heightmap to write into");
        return 0;
    }
    static short         own[EDIT_GRID_MAX];
    static unsigned char wall[EDIT_GRID_MAX];
    static short         dist[EDIT_GRID_MAX];
    static signed char   side[EDIT_GRID_MAX];
    static short         lvl[EDIT_GRID_MAX];
    static int           q[EDIT_GRID_MAX];
    /* THE MARKS ARE BUILT HERE AND PUBLISHED AT THE END. edit_commit is the funnel that
       clears the standing report, and this fit goes through it, so a fit that wrote its
       marks straight into g_ahMark would have them wiped by its own commit and would
       then publish a count of zero beside a disagreement count of eighty-six. That is
       the same disease as counting the report twice, arriving by the other door. */
    static unsigned char mk[EDIT_GRID_MAX];
    /* The ground the fit decides on, in the rung tool's own units, and the two arrays
       the ladder turns it into. Static for the same reason everything above is: a 128
       map's corner grid is 16641 bytes and this is not a function to put on a stack. */
    static unsigned char tier[ELEV_BLOCKS_MAX * ELEV_BLOCKS_MAX];
    static unsigned char kk[ELEV_K_MAX * ELEV_K_MAX];
    static unsigned char nh[C3D_CORN_MAX * C3D_CORN_MAX];

    /* ONE STRIDE. The .BIN's rows and the world's rows are the same rows on every map
       this editor loads today, and everything below indexes both with g_gridW. An XL
       document re-indexed at its own width would make that false, so it is checked
       rather than assumed: reading one grid at the other's stride would fit a heightmap
       to art that is somewhere else. */
    if (g_editBinW != g_gridW || g_editBinH != g_gridH) {
        if (why) snprintf(why, whyN, "this map's cells are stored %dx%d and its world is "
                          "%dx%d; the fit reads both at one stride and will not guess",
                          g_editBinW, g_editBinH, g_gridW, g_gridH);
        return 0;
    }

    /* THE GENERATOR. The same method as tools/autoheight/generate.py, which made the
       approved heightmaps of every map the cartridge left flat (autoheight_mod.h is the
       port and says what it does). It reads the tiles, the playable rectangle, the
       buildings already placed and, on a multiplayer map, the starts, and answers every
       corner: plateaus closed across the gaps in their cliff lines, contradictory art
       out-voted rather than left for the map maker, water settled on its lowest bank and
       carved, ramps spread, bases level, and the big open ground rolling. */
    if (!g_elevSeeded) elev_seed();
    sbr_recount_ladder();
    const int offBefore = g_elevOffLadder;
    AutoHeightIn ain;
    ain.W = g_gridW; ain.H = g_gridH;
    ain.tmpl = g_editTmpl; ain.icon = g_editIcon;
    /* g_mapX..g_mapH is the INI's rectangle grown by one cell on every side (the brain's
       own widening, see above); the generator wants the INI's own */
    ain.px = std::max(0, g_mapX + 1); ain.py = std::max(0, g_mapY + 1);
    ain.pw = std::max(1, std::min(g_gridW - ain.px, g_mapW - 2));
    ain.ph = std::max(1, std::min(g_gridH - ain.py, g_mapH - 2));
    for (const SimObject& o : g_objects) {
        if (o.kind != K_BUILDING) continue;
        const EditItem* it = eui_item_by_code(o.type);
        if (!it) continue;
        std::vector<std::pair<int, int>> fc;
        for (int k = 0; k < (int)it->n; k++)
            fc.push_back({o.cx + it->dx[k], o.cy + it->dy[k]});
        ain.foot.push_back(fc);
    }
    if (g_mapIsMulti)
        for (int k = 0; k < EDIT_MAX_PLAYERS; k++)
            if (g_waypoint[k] >= 0)
                ain.starts.push_back({g_waypoint[k] % edit_ini_w(), g_waypoint[k] / edit_ini_w()});
    /* PROOF ONLY: the swells' rolling field is drawn from a different random generator
       than tools/autoheight's, so a corner-for-corner comparison with it is made with
       them off (tools/autoheight/port_check.py, gate G190). */
    ain.swells = getenv("OPENCNC3D_AUTOHGT_NOSWELLS") == NULL;
    ain.seed = 2166136261u;
    for (const char* c = g_editScen; *c; c++) ain.seed = (ain.seed ^ (unsigned char)*c) * 16777619u;
    AutoHeightOut aout;
    autoheight_generate(ain, aout);
    const int np = aout.places, orphans = aout.orphans, clamped = aout.clamped;
    memset(mk, 0, sizeof mk);
    int disagree = 0;
    for (int i = 0; i < g_gridW * g_gridH; i++) {
        const int v = aout.mark[i];
        mk[i] = v == AHG_OUTVOTED ? AH_DISAGREE : v == AHG_CLAMPED ? AH_CLAMPED
              : v == AHG_ORPHAN ? AH_ORPHAN : 0;
        disagree += v == AHG_OUTVOTED;
    }
    (void)own; (void)wall; (void)dist; (void)side; (void)lvl; (void)q; (void)tier; (void)kk;
    for (int i = 0; i < (g_gridW + 1) * (g_gridH + 1); i++) nh[i] = aout.corner[i];

    /* THE BYTES: every corner, the water's included. The generator settles each body of
       water on the lowest terrace beside it and carves it flat below that, which is how
       every generated map the game ships draws its water, so the sea is written with the
       land rather than left at whatever height it had under ground that has moved. */
    EditSnap before = edit_snapshot("auto heightmap");
    const unsigned wetWas = ah_wet_hash();
    const int hw = g_gridW + 1;
    int wrote = 0, moved = 0, held = 0;
    for (int gy = 0; gy <= g_gridH; gy++)
        for (int gx = 0; gx <= g_gridW; gx++) {
            const int i = gy * hw + gx;
            const unsigned char v = nh[i];
            if (g_pack.corner[i] != v) moved++;
            g_pack.corner[i] = v;
            wrote++;
        }

    const bool wetkept = (ah_wet_hash() == wetWas);

    /* A FIT THAT MOVED NO BYTE IS NOT AN EDIT. Running it again on ground that already
       agrees with its own cliff art rewrites every corner with the value already there,
       and an undo entry for that is an undo entry that appears not to work -- while
       claiming the heightmap had been touched would start writing a .HGT for a map that
       never had one. The report is still published: it describes the map as it stands,
       and standing still is an answer. */
    if (moved) {
        /* THE FOUR THINGS A WRITE INTO THE CORNERS OWES THE REST OF THE GAME. Without
           the first the .HGT is never saved; without the second the shading still reads
           flat on ground that has moved; without the third a height query under a
           building answers off the stale building pad; without the last the radar keeps
           the old relief. */
        g_elevTouched  = true;
        g_shadeReady   = false;
        terrain_pads_rebuild();
        g_euiRadarDirty = 1;

        /* THE UNLOCK, AND IT IS INSIDE THE UNDO ENTRY -- the smooth brush's own
           arrangement, for the same reason and by the same flag. The snapshot above
           still carries the old value, so undoing this fit takes the ground AND the
           unlock back together. It is NOT g_elevConverted: CONVERT is a separate,
           deliberate, announced act with its own "it cannot be undone" contract, and a
           fit that set it would put that act inside the undo stack by a side door. */
        g_elevSmoothUnlock = true;

        /* The tier field is a reading of the ground, so re-read it: the rung brush must
           not go on deriving from a field that describes the map as it was. This also
           refreshes the off-the-ladder count the panel prints. */
        g_elevSeeded = false;
        elev_seed();

        edit_commit(before);      /* ONE undo step for the whole map, and it clears the
                                     standing report on its way through */
    } else {
        sbr_recount_ladder();     /* nothing moved, but the readout still has to be true */
    }

    /* OFF THE LADDER, COUNTED: the playable corners not on a rung that are not the
       sea's. The generator puts ramps, carved banks and swells there by design, so this
       is a reading for the report, not an invariant; what keeps the panel usable is the
       unlock above. Counted on the same lattice elev_seed and sbr_recount_ladder walk. */
    int stray = 0;
    for (int by = 0; by < elev_bh(); by++)
        for (int bx = 0; bx < elev_bw(); bx++) {
            static const int DS[4][2] = { {0,0}, {2,0}, {0,2}, {2,2} };
            for (int k = 0; k < 4; k++) {
                const int gx = 2 * bx + DS[k][0], gy = 2 * by + DS[k][1];
                if (gx > g_gridW || gy > g_gridH) continue;
                if (gx < g_mapX || gx >= g_mapX + g_mapW ||
                    gy < g_mapY || gy >= g_mapY + g_mapH) continue;
                if (sbr_corner_wet(gx, gy)) continue;
                const int b = g_pack.corner[gy * (g_gridW + 1) + gx];
                int on = 0;
                for (int r = 0; r < 5; r++) if (b == ELEV_RUNG[r]) on = 1;
                if (!on) stray++;
            }
        }

    memcpy(g_ahMark, mk, sizeof g_ahMark);
    memset(&g_ah, 0, sizeof g_ah);
    g_ah.valid     = true;
    g_ah.places    = np;
    g_ah.orphans   = orphans;
    g_ah.wrote     = wrote;
    g_ah.moved     = moved;
    g_ah.held      = held;
    g_ah.disagree  = disagree;
    g_ah.clamped   = clamped;
    g_ah.offBefore = offBefore;
    g_ah.offAfter  = g_elevOffLadder;
    g_ah.stray     = stray;
    g_ah.wetkept   = wetkept;
    g_ah.gridW     = g_gridW;
    g_ah.gridH     = g_gridH;
    g_ah.marked    = ah_mark_count();
    fprintf(stderr, "edit: auto heightmap -- %d placements, %d corners written, %d moved,"
            " %d held for water, %d cells marked (%d disagree, %d clamped, %d orphan"
            " art); off the ladder %d -> %d, %d of them not the sea's; the sea's own"
            " corners %s\n",
            np, wrote, moved, held, g_ah.marked, disagree, clamped, orphans,
            offBefore, g_ah.offAfter, stray, wetkept ? "did not move" : "MOVED");
    return wrote;
}

/* THE BUTTON, AND IT ASKS BEFORE IT REPLACES. The fit rewrites every corner it can
   reach, so on a map that already carries hand-authored relief it says how much it is
   about to overwrite and waits to be asked again. On flat ground there is nothing to
   lose and it runs at once.
 *
 * THERE IS NO LADDER CHECK HERE, DELIBERATELY. This is the control an unconverted map
 * needs, and it is drawn on the conversion gate's own card for that reason; a version of
 * it that answered "CONVERT THIS MAP first" answered with the one act that would destroy
 * its own input. */
void ah_button(void)
{
    char why[220] = { 0 };
    if (!g_editHaveBin || g_pack.corner.empty()) {
        snprintf(g_elevWhy, sizeof g_elevWhy, "this map carries no heightmap to write "
                 "into");
        edit_toast(EUI_DANGER, "NO HEIGHTMAP", g_elevWhy);
        return;
    }
    const bool armed = g_ahArmed && (g_editFrame - g_ahArmedAt) < AH_ARM_FRAMES;
    const int relief = ah_relief_corners();
    if (relief > 0 && !armed) {
        char sub[220];
        snprintf(sub, sizeof sub, "%d corners are not flat and this replaces all of "
                 "them. Click again to fit the ground to the cliff art.", relief);
        g_ahArmed = true;
        g_ahArmedAt = g_editFrame;
        snprintf(g_elevWhy, sizeof g_elevWhy, "%s", sub);
        edit_toast(EUI_GOLD, "THIS REPLACES THE RELIEF", sub);
        fprintf(stderr, "edit: auto heightmap armed -- %d corners of relief to replace\n",
                relief);
        return;
    }
    g_ahArmed = false;
    if (ah_fit(why, sizeof why) > 0) {
        char sub[220];
        snprintf(sub, sizeof sub, "%d placements read, %d corners moved, %d left to the "
                 "water, %d cells the fit would not commit to", g_ah.places, g_ah.moved,
                 g_ah.held, g_ah.marked);
        g_elevWhy[0] = 0;
        edit_toast(g_ah.moved ? EUI_CYAN : EUI_DIM,
                   g_ah.moved ? "HEIGHTMAP FITTED"
                              : "THE GROUND ALREADY AGREES WITH THE ART", sub);
        return;
    }
    snprintf(g_elevWhy, sizeof g_elevWhy, "%s",
             why[0] ? why : "the fit did nothing and did not say why");
    edit_toast(EUI_DANGER, "HEIGHTMAP NOT FITTED", g_elevWhy);
}

/* THE AUTO HEIGHTMAP'S REPORT, on the ground, in the ELEVATION panel's own mode.
 *
 * Three reasons, three colours, because they are three different problems: RED where
 * two placements asked for different ground in the same place, AMBER where the fit ran
 * out of rungs, GREY where a piece of cliff art has no template origin to read.
 *
 * IT DRAWS EXACTLY WHAT ah_mark_count COUNTED, and it counts what it draws so a gate can
 * put the two numbers side by side. That is not belt and braces: the first build of this
 * feature counted at the fit and counted again in the drawer, and the two answers parted
 * company on the second map because they walked different rectangles at different
 * strides. One array, one stride, one walk. */
void eui_draw_ahmark(int fbw, int fbh)
{
    if (!g_editOn || g_editMode != 2 || !g_ah.valid) return;
    if (g_ah.gridW != g_gridW || g_ah.gridH != g_gridH) return;

    begin_overlay(fbw, fbh);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    int drawn = 0;
    for (int cy = 0; cy < g_gridH; cy++)
        for (int cx = 0; cx < g_gridW; cx++) {
            const int m = g_ahMark[cy * g_gridW + cx];
            if (!m) continue;
            drawn++;
            if (m == AH_DISAGREE)     glColor4f(0.78f, 0.16f, 0.12f, 0.30f);
            else if (m == AH_CLAMPED) glColor4f(0.88f, 0.66f, 0.16f, 0.28f);
            else                      glColor4f(0.62f, 0.64f, 0.68f, 0.24f);
            glBegin(GL_TRIANGLES);
            sb_place_cell_tris(cx, cy, fbw, fbh);
            glEnd();
        }
    glDisable(GL_BLEND);
    end_overlay();
    {   /* Said when it changes, not per frame -- the same rule the no-go overlay keeps.
           A gate reads this line against the verb's own count. */
        static int told = -1;
        if (told != drawn) {
            told = drawn;
            fprintf(stderr, "AHOVERLAY|drawn=%d|report=%d|grid=%dx%d\n",
                    drawn, g_ah.marked, g_gridW, g_gridH);
        }
    }
}

bool     g_elevStrokeOn = false;
int      g_elevStrokeBX = -1, g_elevStrokeBY = -1;
int      g_elevStrokeWrote = 0;

void elev_stroke_apply(int bx, int by)
{
    char why[220] = {0};
    const int n = elev_paint(bx, by, g_elevBrush, g_elevTierSel, g_elevTool,
                             why, sizeof why);
    if (n) {
        g_elevStrokeWrote += n;
    } else if (why[0]) {
        snprintf(g_elevWhy, sizeof g_elevWhy, "%s", why);
        fprintf(stderr, "edit: elevation refused at block %d,%d -- %s\n", bx, by, why);
    }
}

void elev_stroke_end(void)
{
    if (!g_elevStrokeOn) return;
    g_elevStrokeOn = false;
    if (g_elevStrokeWrote > 0) {
        edit_commit(g_elevStrokeBefore);
        fprintf(stderr, "edit: elevation stroke rewrote %d cells\n", g_elevStrokeWrote);
    }
    g_elevStrokeBefore.objects.clear();
    g_elevStrokeBefore.tmpl.clear();
    g_elevStrokeBefore.icon.clear();
}

bool          g_sbrOn = false;
double        g_sbrHeld = 0.0;
int           g_sbrCX = 0, g_sbrCY = 0;
bool          g_sbrMoved = false;
bool          g_sbrSaidWet = false;
int           g_sbrWet = 0, g_sbrFoot = 0;
int           g_sbrTicks = 0;
unsigned      g_sbrLastMs = 0;
bool          g_sbrHaveMs = false;
int           g_sbrLoX, g_sbrLoY, g_sbrHiX, g_sbrHiY;
unsigned char g_sbrBase[C3D_CORN_MAX * C3D_CORN_MAX];
float         g_sbrDose[C3D_CORN_MAX * C3D_CORN_MAX];

/* Is a corner one the sea uses? The corner belongs to up to four cells and the water
   surface is drawn from the same lattice, so ANY water neighbour disqualifies it. */
bool sbr_corner_wet(int gx, int gy)
{
    for (int dy = -1; dy <= 0; dy++)
        for (int dx = -1; dx <= 0; dx++) {
            const int cx = gx + dx, cy = gy + dy;
            if (cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) continue;
            if (edit_land_at(cx, cy) == EDIT_LAND_WATER) return true;
        }
    return false;
}

/* The brush's profile: 1 inside the centre, a smoothstep down to 0 across the falloff.
   Distances are in CELLS, on the corner lattice, measured from the centre of the cell
   the pointer is over. */
float sbr_weight(int gx, int gy, float ccx, float ccy)
{
    const float size = g_sbrVal[0], fall = g_sbrVal[1];
    const float dx = (float)gx - ccx, dy = (float)gy - ccy;
    const float d = sqrtf(dx * dx + dy * dy);
    if (d <= size) return 1.0f;
    if (d >= size + fall) return 0.0f;
    const float t = (d - size) / fall;
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

/* One corner's byte, from the byte it had when the stroke began and the dose it has
   taken since. A pure function, which is the whole reason the stroke is reproducible. */
unsigned char sbr_value(unsigned char base, float dose)
{
    float v;
    if (g_sbrTool == 2) {
        const float flat = (float)sbr_flat_byte();
        float k = 1.0f - SBR_ERASE_K * dose;   /* clamped: it ARRIVES, and then stops */
        if (k < 0.0f) k = 0.0f;
        v = flat + ((float)base - flat) * k;
    }
    else if (g_sbrTool == 1)
        v = (float)base - SBR_RAISE_RATE * dose;
    else
        v = (float)base + SBR_RAISE_RATE * dose;
    const long r = lrintf(v);
    return (unsigned char)(r < 0 ? 0 : r > 255 ? 255 : r);
}

/* The tier field the RUNG tool derives from, brought back into agreement with the
   corners this stroke moved. Same rule elev_seed uses -- a block's tier is the LOWEST
   of its four outer corners -- applied only to the blocks the stroke reached, so the
   rest of the map keeps whatever it had. elev_seed itself is not called: it would wipe
   the GRADED PASS and RAMP fields, which this stroke has no business touching. */
void sbr_reseed_tiers(void)
{
    if (g_pack.corner.empty()) return;
    const int hw = g_gridW + 1;
    int bx0 = (g_sbrLoX - 1) / 2, bx1 = g_sbrHiX / 2;
    int by0 = (g_sbrLoY - 1) / 2, by1 = g_sbrHiY / 2;
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > elev_bw() - 1) bx1 = elev_bw() - 1;
    if (by1 > elev_bh() - 1) by1 = elev_bh() - 1;
    for (int by = by0; by <= by1; by++)
        for (int bx = bx0; bx <= bx1; bx++) {
            int lo = 4;
            static const int D[4][2] = { {0,0}, {2,0}, {0,2}, {2,2} };
            for (int k = 0; k < 4; k++) {
                const int gx = 2 * bx + D[k][0], gy = 2 * by + D[k][1];
                if (gx > g_gridW || gy > g_gridH) continue;
                const int t = elev_tier_of(g_pack.corner[gy * hw + gx]);
                if (t < lo) lo = t;
            }
            g_elevTier[by * elev_bw() + bx] = (unsigned char)lo;
        }
}

/* How much of the playable rect is off the ladder NOW. elev_seed prints this and also
   rebuilds three fields; this only counts, so the status card can stay honest after a
   stroke that deliberately put corners between the rungs.
   THE SAME WALK elev_seed MAKES, deliberately: it counts a block's four outer corners,
   which double-counts the ones two blocks share and skips the odd rows entirely. That
   is a peculiar denominator, but it is the denominator the panel has always printed --
   "332 of 728" -- and a recount on a different one turns a number that was going down
   into a number that changed shape. One walk, in two places, and a gate that reads the
   readout before and after can compare them. */
void sbr_recount_ladder(void)
{
    if (g_pack.corner.empty()) return;
    int off = 0, tot = 0;
    for (int by = 0; by < elev_bh(); by++)
        for (int bx = 0; bx < elev_bw(); bx++) {
            static const int D[4][2] = { {0,0}, {2,0}, {0,2}, {2,2} };
            for (int k = 0; k < 4; k++) {
                const int gx = 2 * bx + D[k][0], gy = 2 * by + D[k][1];
                if (gx > g_gridW || gy > g_gridH) continue;
                if (gx < g_mapX || gx >= g_mapX + g_mapW ||
                    gy < g_mapY || gy >= g_mapY + g_mapH) continue;
                const int b = g_pack.corner[gy * (g_gridW + 1) + gx];
                int on = 0;
                for (int r = 0; r < 5; r++) if (b == ELEV_RUNG[r]) on = 1;
                tot++;
                if (!on) off++;
            }
        }
    g_elevOffLadder = off;
    g_elevTotal = tot;
}

/* ONE FIXED TICK. Adds this tick's dose to every corner under the brush and rewrites
   the bytes that changed. */
void sbr_tick(void)
{
    if (g_pack.corner.empty()) return;
    const int hw = g_gridW + 1;
    const float dt = 1.0f / SBR_TICK_HZ;
    const float str = g_sbrVal[2];
    /* PER TICK, NOT CUMULATIVE. These two describe the footprint the brush is standing
       on right now, which is the thing the refusal has to talk about; summed over a
       held stroke they would report a hundred and twenty times the number of corners
       the map has. */
    g_sbrWet = g_sbrFoot = 0;
    const float reach = g_sbrVal[0] + g_sbrVal[1];
    const float ccx = (float)g_sbrCX + 0.5f, ccy = (float)g_sbrCY + 0.5f;
    int g0x = (int)floorf(ccx - reach), g1x = (int)ceilf(ccx + reach);
    int g0y = (int)floorf(ccy - reach), g1y = (int)ceilf(ccy + reach);
    if (g0x < 0) g0x = 0;
    if (g0y < 0) g0y = 0;
    if (g1x > g_gridW) g1x = g_gridW;
    if (g1y > g_gridH) g1y = g_gridH;
    for (int gy = g0y; gy <= g1y; gy++)
        for (int gx = g0x; gx <= g1x; gx++) {
            const float w = sbr_weight(gx, gy, ccx, ccy);
            if (w <= 0.0f) continue;
            g_sbrFoot++;
            /* THE SEA REUSES THESE CORNERS. Skipped, and counted so the stroke can say
               so once at the end instead of appearing to do nothing. */
            if (sbr_corner_wet(gx, gy)) { g_sbrWet++; continue; }
            const int i = gy * hw + gx;
            float d = g_sbrDose[i] + w * dt * str;
            if (d > SBR_MAX_DOSE) d = SBR_MAX_DOSE;
            g_sbrDose[i] = d;
            const unsigned char v = sbr_value(g_sbrBase[i], d);
            if (v == g_pack.corner[i]) continue;
            g_pack.corner[i] = v;
            g_sbrMoved = true;
            if (gx < g_sbrLoX) g_sbrLoX = gx;
            if (gy < g_sbrLoY) g_sbrLoY = gy;
            if (gx > g_sbrHiX) g_sbrHiX = gx;
            if (gy > g_sbrHiY) g_sbrHiY = gy;
        }
    g_sbrTicks++;
}

void sbr_stroke_begin(int cx, int cy)
{
    if (g_pack.corner.empty() || !g_editHaveBin) return;
    if (!g_elevSeeded) elev_seed();
    const size_t n = (size_t)(g_gridW + 1) * (size_t)(g_gridH + 1);
    if (g_pack.corner.size() < n) return;
    /* THE SNAPSHOT IS TAKEN NOW AND COMMITTED ONLY IF SOMETHING MOVES. It carries the
       unlock flag as it stands BEFORE this stroke, which is what makes undo put a
       newly unlocked map back where it was. */
    g_sbrBefore = edit_snapshot("smooth brush");
    memcpy(g_sbrBase, &g_pack.corner[0], n);
    memset(g_sbrDose, 0, n * sizeof g_sbrDose[0]);
    g_sbrOn = true;
    /* THE CLOCK LATCH GOES WITH IT: the first pump of this stroke reads the clock and
       charges nothing, so the gap since the pump last ran is not billed to the press. */
    g_sbrHaveMs = false;
    g_sbrHeld = 0.0;
    g_sbrMoved = false;
    g_sbrSaidWet = false;
    g_sbrWet = g_sbrFoot = g_sbrTicks = 0;
    g_sbrLoX = g_sbrLoY = 1 << 20;
    g_sbrHiX = g_sbrHiY = -1;
    g_sbrCX = cx; g_sbrCY = cy;
    g_sbrWhy[0] = 0;
    /* THE FIRST TICK IS NOT FREE. A click that is released inside one tick has to be a
       click that did something, or the tool feels broken at speed; and it still cannot
       unlock anything unless a byte moved, which is the point of the whole arrangement. */
    sbr_tick();
}

/* THE PUMP. Called once a frame with the frame's own dt; consumes whole ticks. */
void sbr_stroke_frame(float dt)
{
    if (!g_sbrOn) return;
    if (dt < 0.0f) dt = 0.0f;
    g_sbrHeld += (double)dt;
    /* HOW MANY TICKS THIS STROKE SHOULD HAVE APPLIED BY NOW, from the TOTAL time held,
       and rounded to nearest rather than accumulated by subtraction. Banking the
       remainder and subtracting a tick at a time looks equivalent and is not: the
       leftover is a float that drifts, and a stroke held for exactly one second came
       out one tick short of a whole second because the drift landed a hair below the
       threshold. Rounding a total puts the nearest boundary half a tick away -- four
       milliseconds -- which is six orders of magnitude past anything the arithmetic
       can accumulate, so the tick count is a function of the time held and nothing
       else. The +1 is the press itself: the button going down is tick zero. */
    const int want = 1 + (int)(g_sbrHeld * (double)SBR_TICK_HZ + 0.5);
    int guard = 0;
    while (g_sbrTicks < want && guard++ < 4096) sbr_tick();
    /* THE SHADING IS THE WHOLE VISUAL READ OF THIS TOOL, so it is rebuilt while the
       stroke is still running rather than at the end. terrain_shade_calc reads the RAW
       corners, so clearing the flag is all it takes; leaving it set is why raising
       ground could leave every cell at the flat value of 0.627 and look like nothing
       had happened. The PADS are not rebuilt here -- that is a stroke-end job, see
       sbr_stroke_end -- because it walks the object list and prints when it changes. */
    if (g_sbrMoved) g_shadeReady = false;
}

void sbr_stroke_end(void)
{
    if (!g_sbrOn) return;
    g_sbrOn = false;
    if (!g_sbrMoved) {
        /* NOTHING MOVED, SO NOTHING HAPPENED. No undo entry, no unlock, no dirty flag,
           no .HGT. A click that changes no byte and still converts the map -- with no
           undo entry to put it back -- is the exact defect this arm exists to refuse. */
        if (g_sbrWet > 0 && !g_sbrSaidWet) {
            snprintf(g_sbrWhy, sizeof g_sbrWhy,
                     "the sea reuses the ground's own corners, so the brush will not "
                     "write a water cell -- painting here would lift the water into a "
                     "hill");
            edit_toast(EUI_GOLD, "SMOOTH BRUSH REFUSED", g_sbrWhy);
            g_sbrSaidWet = true;
        }
        g_sbrBefore.objects.clear();
        g_sbrBefore.tmpl.clear();
        g_sbrBefore.icon.clear();
        g_sbrBefore.corner.clear();
        return;
    }
    /* The rung tool derives from a tier field; bring the blocks this stroke reached back
       into agreement with the ground, so the two tools do share one map. */
    sbr_reseed_tiers();
    sbr_recount_ladder();
    /* WITHOUT THIS THE STROKE IS NEVER SAVED. edit_write_hgt returns early unless the
       elevation has been touched, so a save after a stroke wrote the same .HGT it had
       and said nothing at all. */
    g_elevTouched = true;
    g_shadeReady = false;
    /* AND WITHOUT THIS THE GROUND UNDER A BUILDING DOES NOT MOVE. Every height query
       goes through corner_raw, which prefers the building pad to the map's own corner,
       and the pad is rebuilt only from a brain dump. Raising the block under a
       Construction Yard wrote corner 128 and the height query still read 0.0000. */
    terrain_pads_rebuild();
    /* THE UNLOCK, AND IT IS INSIDE THE UNDO ENTRY. It is set only now, only because a
       byte actually moved, and the snapshot taken at stroke begin still carries the old
       value -- so undoing this stroke takes the heights AND the unlock back together. */
    g_elevSmoothUnlock = true;
    if (g_sbrWet > 0 && !g_sbrSaidWet) {
        snprintf(g_sbrWhy, sizeof g_sbrWhy,
                 "%d corner%s under the brush belong to water and were left alone -- "
                 "the sea reuses the ground's own corners", g_sbrWet,
                 g_sbrWet == 1 ? "" : "s");
        edit_toast(EUI_GOLD, "SMOOTH BRUSH KEPT OFF THE WATER", g_sbrWhy);
        g_sbrSaidWet = true;
    }
    edit_commit(g_sbrBefore);
    g_euiRadarDirty = 1;
    fprintf(stderr, "edit: smooth stroke -- tool %s, %d ticks, corners %d..%d x %d..%d, "
            "%d of %d footprint samples were water\n", SBR_TOOL_NAME[g_sbrTool],
            g_sbrTicks, g_sbrLoX, g_sbrHiX, g_sbrLoY, g_sbrHiY, g_sbrWet, g_sbrFoot);
}

/* A cheap order-sensitive digest of the whole corner array, for the gates: two strokes
   that are supposed to produce the same ground can be compared in one line without
   saving anything to disk. FNV-1a, 32 bits. */
unsigned sbr_corner_hash(void)
{
    unsigned h = 2166136261u;
    const size_t n = (size_t)(g_gridW + 1) * (size_t)(g_gridH + 1);
    if (g_pack.corner.size() < n) return 0u;
    for (size_t i = 0; i < n; i++) {
        h ^= (unsigned)g_pack.corner[i];
        h *= 16777619u;
    }
    return h;
}

/* The waypoint mutators live here rather than with the rest of the waypoint code:
   they take an undo snapshot, and the snapshot has to exist first. */
void edit_place_waypoint(int i, int cx, int cy)
{
    if (i < 0 || i >= EDIT_WAYPT_COUNT) return;
    if (cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) return;
    EditSnap before = edit_snapshot(edit_waypoint_label(i));
    g_waypoint[i] = cy * edit_ini_w() + cx;
    edit_commit(before);
    g_euiRadarDirty = 1;
    fprintf(stderr, "edit: %s at %d,%d (cell %d)\n", edit_waypoint_label(i), cx, cy,
            g_waypoint[i]);
}

void edit_clear_waypoint(int i)
{
    if (i < 0 || i >= EDIT_WAYPT_COUNT || g_waypoint[i] < 0) return;
    EditSnap before = edit_snapshot("clear waypoint");
    g_waypoint[i] = -1;
    edit_commit(before);
    g_euiRadarDirty = 1;
    fprintf(stderr, "edit: cleared %s\n", edit_waypoint_label(i));
}

/* WHAT THIS MAP NEEDS TO BE ABLE TO SHOW: every multiplayer house standing on it, plus
   the one the chip strip is armed for, so the colour is right the moment the first object
   of it goes down. NOT every house the strip offers: a sheet costs about 0.18 MB on the
   card and the Windows half has to fit inside a Voodoo 2's texture memory, so an author
   pays for the colours the map actually uses and a mission map pays nothing at all. */
void edit_livery_sync(void)
{
    if (!g_editOn || !g_teamColours) return;

    unsigned want = 0;
    if (g_editOwner >= 4 && g_editOwner < EUI_HOUSE_N) want |= 1u << g_editOwner;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const int h = eui_house_index(g_objects[i].house);
        if (h >= 4 && h < EUI_HOUSE_N) want |= 1u << h;
    }
    if (!want) return;              /* a mission map: nothing to resolve, nothing to build */

    /* The houses, every frame. A handful of small writes, and it is what makes the colour
       right on the FIRST frame a map is open, including a one-frame screenshot run. */
    for (int h = 4; h < EUI_HOUSE_N; h++)
        if (want & (1u << h)) g_liveryOf[EUI_HOUSES[h].key] = EUI_HOUSE_LIVERY[h - 4];

    /* The sheets, only for a colour that is actually absent. The builder decides what to
       make by reading this same table, and making one twice would strand the first set of
       textures, so it is handed exactly the houses whose colour is missing and the full
       table is put back afterwards. */
    std::map<std::string, int> full = g_liveryOf;
    g_liveryOf.clear();
    for (std::map<std::string, int>::const_iterator it = full.begin();
         it != full.end(); ++it)
        if (!edit_livery_built(it->second)) g_liveryOf[it->first] = it->second;
    if (!g_liveryOf.empty()) livery_build();
    g_liveryOf = full;
}

void edit_draw_horizon(int fbw, int fbh)
{
    if (!g_editOn) return;
    /* THE OWNERSHIP LIVERIES, RESOLVED HERE. This is the first thing the editor runs
       inside the world draw, before a single object is submitted, so a one-frame
       screenshot shows the right textures rather than the previous frame's. */
    edit_livery_sync();
    begin_overlay(fbw, fbh);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);

    /* Where the horizon falls on screen, from the pitch and the vertical field: the
       centre row plus the tangent of the pitch over the half-field. Clamped so a steep
       look still paints the whole window rather than nothing. */
    const float p = n64_pitch();
    const float halfFov = (cam_fovy_deg() * 0.5f) * 0.0174533f;
    float hy = (float)fbh * 0.5f * (1.0f + tanf(p) / tanf(halfFov));
    if (hy < 0.0f) hy = 0.0f;
    if (hy > (float)fbh) hy = (float)fbh;

    glBegin(GL_TRIANGLES);
    /* Sky: a cold, dark wash that never competes with the map. */
    glColor3f(0.055f, 0.075f, 0.105f); glVertex2f(0, 0);
    glColor3f(0.055f, 0.075f, 0.105f); glVertex2f((float)fbw, 0);
    glColor3f(0.085f, 0.105f, 0.135f); glVertex2f((float)fbw, hy);
    glColor3f(0.055f, 0.075f, 0.105f); glVertex2f(0, 0);
    glColor3f(0.085f, 0.105f, 0.135f); glVertex2f((float)fbw, hy);
    glColor3f(0.085f, 0.105f, 0.135f); glVertex2f(0, hy);
    /* Below it: the ground plane the map sits on, so the map's edge reads as an edge
       rather than as a hole. */
    glColor3f(0.055f, 0.062f, 0.050f); glVertex2f(0, hy);
    glColor3f(0.055f, 0.062f, 0.050f); glVertex2f((float)fbw, hy);
    glColor3f(0.030f, 0.035f, 0.028f); glVertex2f((float)fbw, (float)fbh);
    glColor3f(0.055f, 0.062f, 0.050f); glVertex2f(0, hy);
    glColor3f(0.030f, 0.035f, 0.028f); glVertex2f((float)fbw, (float)fbh);
    glColor3f(0.030f, 0.035f, 0.028f); glVertex2f(0, (float)fbh);
    glEnd();
    glColor3f(1, 1, 1);
    end_overlay();
}

/* Written in the cartridge's own field order and spacing: no spaces after the commas,
   because Fill_In splits on a bare "," and does not trim (trigger.cpp:1099). */
void edit_emit_triggers(FILE* out)
{
    fputs("\r\n[Triggers]\r\n", out);
    for (size_t i = 0; i < g_triggers.size(); i++) {
        const EditTrigger& t = g_triggers[i];
        fprintf(out, "%s=%s,%s,%d,%s,%s,%d\r\n", t.name,
                TRIG_EVENT[t.event], TRIG_ACTION[t.action], t.data,
                t.house[0] ? t.house : "None", t.team[0] ? t.team : "None", t.persist);
    }
}

/* The teams, in the cartridge's field order. A line over 255 characters is a stack
   smash in Fill_In rather than a rejected line, so an over-long team is dropped with a
   loud complaint instead of being written out to crash later. */
void edit_emit_teams(FILE* out)
{
    fputs("\r\n[TeamTypes]\r\n", out);
    for (size_t i = 0; i < g_teams.size(); i++) {
        char line[512];
        const int n = edit_team_line(g_teams[i], line, sizeof line);
        if (n >= TEAM_LINE_MAX) {
            fprintf(stderr, "edit: team %s is %d characters and the engine's buffer is "
                            "%d; NOT written. Shorten its order list.\n",
                    g_teams[i].name, n, TEAM_LINE_MAX);
            continue;
        }
        fprintf(out, "%s=%s\r\n", g_teams[i].name, line);
    }
}

/* A free 8-character name, in the shipped style: a word plus a digit. */
void edit_new_team_name(char* out, int n)
{
    for (int i = 1; i < 1000; i++) {
        char cand[10];
        snprintf(cand, sizeof cand, "team%d", i);
        if (edit_team_by_name(cand) < 0) { snprintf(out, n, "%s", cand); return; }
    }
    snprintf(out, n, "team999");
}

/* A free 4-character name. The engine matches case-insensitively and reserves three. */
void edit_new_trigger_name(char* out, int n)
{
    for (int i = 0; i < 1000; i++) {
        char cand[8];
        snprintf(cand, sizeof cand, "n%03d", i);
        bool taken = false;
        for (size_t k = 0; k < g_triggers.size() && !taken; k++)
            if (!strcasecmp(g_triggers[k].name, cand)) taken = true;
        if (!taken) { snprintf(out, n, "%s", cand); return; }
    }
    snprintf(out, n, "n999");
}

void edit_read_zones(const char* path)
{
    edit_zones_clear();
    FILE* f = fopen(path, "rb");
    if (!f) return;
    char line[512];
    bool in = false;
    int n = 0, orphan = 0;
    while (fgets(line, sizeof line, f)) {
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { in = !strncasecmp(p, "[CellTriggers]", 14); continue; }
        if (!in) continue;
        char* eq = strchr(p, '=');
        if (!eq) continue;
        *eq = 0;
        char* v = eq + 1;
        char* e = v + strlen(v);
        while (e > v && (e[-1] == '\r' || e[-1] == '\n' || e[-1] == ' ')) *--e = 0;
        const int cell = atoi(p);
        if (cell <= 0 || cell >= EDIT_GRID_MAX) continue;
        const int t = edit_trigger_by_name(v);
        /* A zone naming a trigger that is not there is dead data the engine drops. Say
           how many rather than silently keeping or silently losing them. */
        if (t < 0) { orphan++; continue; }
        g_cellTrig[cell] = (short)t;
        n++;
    }
    fclose(f);
    if (n || orphan)
        fprintf(stderr, "edit: %d zone cells%s\n", n,
                orphan ? " (and some naming a rule that is not there)" : "");
}

void edit_emit_zones(FILE* out)
{
    fputs("\r\n[CellTriggers]\r\n", out);
    for (int c = 1; c < edit_ini_cells(); c++) {
        const int t = g_cellTrig[c];
        if (t < 0 || t >= (int)g_triggers.size()) continue;
        fprintf(out, "%d=%s\r\n", c, g_triggers[t].name);
    }
}

/* The zone painter takes an undo snapshot, so it lives below the undo machinery
   rather than with the rest of the zone code. */
void edit_paint_zone(int cx, int cy, bool erase)
{
    if (g_trigSel < 0) return;
    EditSnap before = edit_snapshot("zone");
    int n = 0;
    for (int dy = -g_zoneBrush + 1; dy <= g_zoneBrush - 1; dy++)
        for (int dx = -g_zoneBrush + 1; dx <= g_zoneBrush - 1; dx++) {
            const int x = cx + dx, y = cy + dy;
            if (x < 0 || y < 0 || x >= g_gridW || y >= g_gridH) continue;
            const int c = y * edit_ini_w() + x;
            if (c <= 0) continue;          /* cell 0 cannot carry one */
            const short want = erase ? -1 : (short)g_trigSel;
            if (erase && g_cellTrig[c] != g_trigSel) continue;   /* only take back ours */
            if (g_cellTrig[c] == want) continue;
            g_cellTrig[c] = want;
            n++;
        }
    if (!n) return;
    g_zoneDirty = true;
    g_trigDirty = true;      /* the section is ours now, and so are the rules it names */
    edit_commit(before);
}

/* Which drawer a template belongs in, from its name. -1 means it is not offered:
   cliffs (S*), and anything the split does not claim. */
int terr_group_of(const char* nm)
{
    if (!nm || !*nm) return -1;
    if (!strncmp(nm, "BRIDGE", 6)) return TG_BRIDGE;
    if (!strncmp(nm, "FALLS", 5) || !strncmp(nm, "FORD", 4)) return TG_RIVER;
    if (!strncmp(nm, "RV", 2))    return TG_RIVER;
    if (!strncmp(nm, "SH", 2))    return TG_SHORE;
    if (!strncmp(nm, "BR", 2))    return TG_ROCK;
    if (nm[0] == 'W')             return TG_WATER;
    if (nm[0] == 'D')             return TG_ROAD;
    if (nm[0] == 'B')             return TG_ROCK;
    if (nm[0] == 'P')             return TG_GROUND;
    if (!strncmp(nm, "CLEAR", 5)) return TG_GROUND;
    return -1;      /* S* cliffs and anything else: not paintable */
}

void edit_terrain_build(void)
{
    for (int g = 0; g < TG_COUNT; g++) g_terrList[g].clear();
    for (int t = 0; t < EDIT_TEMPLATE_COUNT; t++) {
        const EditTemplate* e = &EDIT_TEMPLATES[t];
        const int g = terr_group_of(e->name);
        if (g < 0) continue;
        /* A DESTROYED bridge is not something anyone authors -- it is what a bridge
           becomes. The browser excludes the four the same way. */
        if (strlen(e->name) > 1 && e->name[strlen(e->name) - 1] == 'D' &&
            !strncmp(e->name, "BRIDGE", 6)) continue;
        /* Offer it if the bank can draw ANY of it, not if it can draw its FIRST icon.
           That distinction is not academic: several templates have no icon 0 in a given
           bank, and requiring one dropped 20 templates in TEMPERAT and 28 in DESERT --
           including BOTH desert bridges, which have 22 of their icons present each. The
           icons that really are absent are skipped per cell at stamp time and shown red
           in the preview, which is where that belongs. */
        int sea = 0, any = 0;
        for (int k = 0; k < (int)e->w * (int)e->h && !any; k++)
            if (tt_slot_of(g_pack.theater, t, k, &sea) >= 0) any = 1;
        if (!any) continue;
        g_terrList[g].push_back(t);
    }
    g_terrBuilt = true;
    fprintf(stderr, "edit: terrain drawers for %s --", g_pack.theater);
    for (int g = 0; g < TG_COUNT; g++)
        fprintf(stderr, " %s %d", TERR_GROUP_NAME[g], (int)g_terrList[g].size());
    fprintf(stderr, "\n");
}

/* Which cells a template covers, and the icon each one takes. The icons run row-major
   across the template's w x h box, which is how the .BIN stores them. */
int edit_template_cells(int tid, int cx, int cy, int* xs, int* ys, int* ics, int max)
{
    if (tid < 0 || tid >= EDIT_TEMPLATE_COUNT) return 0;
    const EditTemplate* e = &EDIT_TEMPLATES[tid];
    int n = 0;
    for (int dy = 0; dy < (int)e->h; dy++)
        for (int dx = 0; dx < (int)e->w; dx++) {
            if (n >= max) return n;
            const int icon = dy * (int)e->w + dx;
            int sea = 0;
            /* An icon the bank does not carry is SKIPPED, not painted black. Several
               templates have holes in their icon range. */
            if (tt_slot_of(g_pack.theater, tid, icon, &sea) < 0) continue;
            xs[n] = cx + dx; ys[n] = cy + dy; ics[n] = icon; n++;
        }
    return n;
}

/* Stamp one template. Returns how many cells it wrote; 0 means nothing landed. */
int edit_stamp_template(int tid, int cx, int cy, bool undoable)
{
    if (tid < 0) return 0;
    /* CLEAR1 is plain ground, and the cartridge does NOT store it as template 0: it
       stores TEMPLATE_NONE (255) and picks the icon from the cell's own coordinates
       (CellClass::Clear_Icon), which is what stops a field of it visibly tiling. Writing
       template 0 would save a map that looks right here and tiles in the game. */
    if (!strcmp(EDIT_TEMPLATES[tid].name, "CLEAR1")) {
        EditSnap before = edit_snapshot("CLEAR");
        const bool ok = edit_paint_cell(cx, cy, 255, (cx & 3) | ((cy & 3) << 2));
        if (ok && undoable) edit_commit(before);
        return ok ? 1 : 0;
    }
    int xs[64], ys[64], ics[64];
    const int n = edit_template_cells(tid, cx, cy, xs, ys, ics, 64);
    if (!n) return 0;

    EditSnap before = edit_snapshot(EDIT_TEMPLATES[tid].name);
    int wrote = 0;
    for (int i = 0; i < n; i++) {
        if (xs[i] < 0 || ys[i] < 0 || xs[i] >= g_gridW || ys[i] >= g_gridH) continue;
        if (edit_paint_cell(xs[i], ys[i], tid, ics[i])) wrote++;
    }
    if (wrote && undoable) edit_commit(before);
    return wrote;
}

const BridgeMouth BRIDGE_MOUTHS[] = {
    { 165,  4, 'W' }, { 165,  8, 'W' }, { 165, 15, 'E' },   /* BRIDGE1, 4x4  */
    { 167,  9, 'E' }, { 167, 10, 'W' }, { 167, 15, 'W' },   /* BRIDGE2, 5x5  */
    { 169, 12, 'W' }, { 169, 23, 'E' },                     /* BRIDGE3, 6x5  */
    { 171, 12, 'W' }, { 171, 18, 'W' },                     /* BRIDGE4, 6x4  */
};

/* Does a crossing dropped here meet the river at its mouths? Fills `why` with the
   reason when it does not, because a refusal that does not say why is the failure mode
   this whole editor is trying to avoid. */
bool edit_crossing_fits(int tid, int cx, int cy, char* why, int whyN,
                               int* badx, int* bady)
{
    if (badx) *badx = -1;
    if (bady) *bady = -1;
    if (tid < 0 || tid >= EDIT_TEMPLATE_COUNT) return false;
    const EditTemplate* e = &EDIT_TEMPLATES[tid];
    int missing = 0, firstX = -1, firstY = -1;
    char firstDir = '?';
    for (int i = 0; i < BRIDGE_MOUTH_N; i++) {
        if ((int)BRIDGE_MOUTHS[i].tmpl != tid) continue;
        const int icon = BRIDGE_MOUTHS[i].icon;
        const int dx = (BRIDGE_MOUTHS[i].dir == 'E') ? 1 : (BRIDGE_MOUTHS[i].dir == 'W') ? -1 : 0;
        const int dy = (BRIDGE_MOUTHS[i].dir == 'S') ? 1 : (BRIDGE_MOUTHS[i].dir == 'N') ? -1 : 0;
        const int x = cx + (icon % (int)e->w) + dx;
        const int y = cy + (icon / (int)e->w) + dy;
        if (!edit_cell_is_water(x, y)) {
            if (!missing) { firstX = x; firstY = y; firstDir = BRIDGE_MOUTHS[i].dir; }
            missing++;
        }
    }
    if (!missing) return true;
    if (why && whyN > 0)
        snprintf(why, whyN, "the river has to carry on past %s. Lay the water first.",
                 missing > 1 ? "both ends" :
                 firstDir == 'E' ? "the east end" :
                 firstDir == 'W' ? "the west end" :
                 firstDir == 'N' ? "the north end" : "the south end");
    if (badx) *badx = firstX;
    if (bady) *bady = firstY;
    return false;
}

bool     g_strokeOn = false;
int      g_strokeCX = -1, g_strokeCY = -1;
int      g_strokeCells = 0;

void edit_stroke_begin(int cx, int cy)
{
    if (g_terrArmed < 0) return;
    g_strokeBefore = edit_snapshot(EDIT_TEMPLATES[g_terrArmed].name);
    g_strokeOn = true;
    g_strokeCX = g_strokeCY = -1;
    g_strokeCells = 0;
    edit_stroke_paint(cx, cy);
}

void edit_stroke_end(void)
{
    if (!g_strokeOn) return;
    g_strokeOn = false;
    if (g_strokeCells > 0) {
        edit_commit(g_strokeBefore);
        fprintf(stderr, "edit: stroke wrote %d cells\n", g_strokeCells);
    }
    /* Nothing landed: no undo step, because an undo that does nothing reads as an undo
       button that does not work. */
    g_strokeBefore.objects.clear();
    g_strokeBefore.tmpl.clear();
    g_strokeBefore.icon.clear();
}

/* WHAT IS AT THIS CELL. Topmost first, which for an editor means the thing a person
   would say they are pointing at: a building covering a cell wins over the scenery it
   was dropped on. Returns an index into g_objects, or -1. */
int edit_object_at(int cx, int cy)
{
    int best = -1;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        const int w = o.fw > 0 ? o.fw : 1, h = o.fh > 0 ? o.fh : 1;
        bool hit;
        if (o.kind == K_BUILDING || o.kind == K_TERRAIN)
            hit = (cx >= o.cx && cx < o.cx + w && cy >= o.cy && cy < o.cy + h);
        else
            hit = (cx == o.cx && cy == o.cy);
        if (!hit) continue;
        /* Later in the list wins: that is draw order, and it is also the order the
           writer emits, so the topmost thing is the one a click means. */
        best = (int)i;
    }
    return best;
}

const SMUDGE_ROW_t SMUDGE_ROW[] = {
    { "CR1", 0 }, { "SC1", 6 }, { "SC2", 7 },
    { "SC3", 8 }, { "SC4", 9 }, { "SC5", 10 }, { "SC6", 11 }
};

/* ------------------------------------------------------------------------------------
 *  The smudge brush
 *
 *  ONE CRATER ROW AND SIX SCORCH ROWS, and the asymmetry is the engine's rather than a
 *  preference.
 *
 *  A CRATER'S TYPE IS NOT THE ONE THE FILE NAMES. For an IsCrater type Mark stores
 *  SMUDGE_CRATER1 + CellClass::Spot_Index(Coord) (smudge.cpp:229), and Read_INI hands it
 *  Cell_Coord(cell), which is the cell CENTRE: both leptons are CELL_LEPTON_W / 2
 *  (function.h:877) and Spot_Index answers 0 for the centre (cell.cpp:1638). So every
 *  crater in every INI loads as CRATER1. Read_INI then keeps the stack level only when
 *  the cell's smudge matches the one it asked for (smudge.cpp:301), so a CR3 row would
 *  lose its data as well as its shape. That is the same reason the tiberium brush above
 *  is one entry rather than twelve. A scorch is not IsCrater, Mark stores the type it was
 *  handed, and the six are six different sprites, so those are six rows. Measured over
 *  the 100 shipped mission files: 221 authored smudge rows, 47 CR1, no CR2..CR6.
 *
 *  REPEATED CLICKS DEEPEN A CRATER instead of doing nothing. That is Mark's own stacking:
 *  a crater laid where a crater already is increments SmudgeData and clamps it at 4
 *  (smudge.cpp:218-219), and the crater art holds exactly five frames for it. It is also
 *  the only way to author the one stack level of 2 the shipped missions contain.
 *
 *  ONE SMUDGE PER CELL otherwise, because Mark writes only where Smudge is SMUDGE_NONE.
 *  A second one is refused with the reason rather than accepted and dropped at load.
 *
 *  The radar is deliberately NOT marked dirty. eui_radar_build paints land types and
 *  object blips and has no smudge layer, so there is nothing there to rebuild.
 * ---------------------------------------------------------------------------------- */
void edit_smudge_put(int x, int y, int type)
{
    const int at = edit_smudge_at(x, y);
    if (at >= 0) {
        if (type >= 6 || (int)g_smudges[at].type >= 6) {
            fprintf(stderr, "edit: %d,%d already carries %s, and a cell holds one "
                    "smudge\n", x, y,
                    (int)g_smudges[at].type < 6 ? "a crater" : "a scorch mark");
            return;
        }
        if ((int)g_smudges[at].data >= 4) {
            fprintf(stderr, "edit: the crater at %d,%d is already at stack level 4, "
                            "which is as deep as the engine lets one get\n", x, y);
            return;
        }
        EditSnap before = edit_snapshot("crater");
        g_smudges[at].data++;
        edit_commit(before);
        fprintf(stderr, "edit: deepened the crater at %d,%d to stack level %d\n",
                x, y, (int)g_smudges[at].data);
        return;
    }
    EditSnap before = edit_snapshot("smudge");
    SmudgeCell sc;
    memset(&sc, 0, sizeof sc);
    sc.x = (short)x; sc.y = (short)y;
    sc.type = (unsigned char)type;
    g_smudges.push_back(sc);
    edit_commit(before);
    fprintf(stderr, "edit: %s at %d,%d  [%d smudges]\n",
            type < 6 ? "crater" : "scorch mark", x, y, (int)g_smudges.size());
}

/* WHAT THE NEXT DELETE WOULD TAKE, and the noun for it. The press and the status card
   both go through this, so the card cannot describe a different stack from the one the
   key walks. */
int edit_erase_peek(int cx, int cy, char* what, size_t n)
{
    if (what && n) what[0] = 0;
    if (cx < 0 || cy < 0) return EDL_EMPTY;
    const int k = edit_object_at(cx, cy);
    if (k >= 0) {
        if (what) snprintf(what, n, "%s", g_objects[k].type);
        return EDL_OBJECT;
    }
    const WallCell* w = edit_wall_at(cx, cy);
    if (w) {
        if (what) snprintf(what, n, "%s wall",
                           w->kind < 5 ? WALL_NAME[w->kind] : "a");
        return EDL_WALL;
    }
    const int sm = edit_smudge_at(cx, cy);
    if (sm >= 0) {
        /* The engine's SmudgeType enum: craters 0-5, scorches 6-11. */
        if (what) snprintf(what, n, "%s",
                           (int)g_smudges[sm].type < 6 ? "a crater" : "a scorch mark");
        return EDL_SMUDGE;
    }
    if (edit_tib_at(cx, cy) >= 0) {
        if (what) snprintf(what, n, "tiberium");
        return EDL_TIBERIUM;
    }
    if (!edit_ground_is_default(cx, cy)) {
        if (what) snprintf(what, n, "the ground");
        return EDL_GROUND;
    }
    return EDL_EMPTY;
}

bool edit_erase_at(int cx, int cy)
{
    char what[40];
    const int layer = edit_erase_peek(cx, cy, what, sizeof what);
    if (layer == EDL_EMPTY) {
        fprintf(stderr, "edit: %d,%d is already empty -- nothing on it and its ground is "
                        "already clear\n", cx, cy);
        return false;
    }
    /* ONE snapshot and ONE commit whichever rung runs: that is what makes one DELETE one
       undo step. The commit is at the bottom, after the rung has succeeded, so a rung
       that refuses leaves no undo entry that would undo nothing. */
    EditSnap before = edit_snapshot("delete");
    bool did = false;
    switch (layer) {
        case EDL_OBJECT: {
            const int k = edit_object_at(cx, cy);
            const SimObject o = g_objects[k];
            g_objects.erase(g_objects.begin() + k);
            /* Its ORDER and TRIGGER live in the prior table keyed by house|type|cell, so
               they have to go with it. The snapshot above carries the table, so undo
               brings the entry back with the object. */
            edit_prior_drop(o.house, o.type, o.cy * edit_ini_w() + o.cx);
            did = true;
            break;
        }
        case EDL_WALL: {
            for (size_t i = 0; i < g_walls.size(); i++) {
                if (g_walls[i].x != cx || g_walls[i].y != cy) continue;
                g_walls.erase(g_walls.begin() + i);
                break;
            }
            /* The neighbours have to be re-masked or they keep pointing at a wall that
               is no longer there -- and BEFORE the commit, not after it as this used to
               do, because the commit is what can fire an autosave and a file written
               between the two carries four stumps aimed at an empty cell. */
            edit_wall_mask(cx, cy - 1); edit_wall_mask(cx + 1, cy);
            edit_wall_mask(cx, cy + 1); edit_wall_mask(cx - 1, cy);
            did = true;
            break;
        }
        case EDL_SMUDGE: {
            const int sm = edit_smudge_at(cx, cy);
            if (sm >= 0) { g_smudges.erase(g_smudges.begin() + sm); did = true; }
            break;
        }
        case EDL_TIBERIUM: {
            const int ti = edit_tib_at(cx, cy);
            if (ti >= 0) {
                g_tib.erase(g_tib.begin() + ti);
                /* THE EIGHT NEIGHBOURS ARE WORTH RE-STAGING and this is not a nicety: a
                   tiberium cell's frame is chosen from how many of its neighbours also
                   carry tiberium, so taking one away leaves the ring around it drawing a
                   density that is no longer there. The brush re-stages after every stroke
                   for the same reason, and an erase is a stroke. */
                edit_tib_restage(cx, cy);
                g_euiRadarDirty = 1;
                did = true;
            }
            break;
        }
        case EDL_GROUND:
            /* BACK TO DEFAULT: TEMPLATE_NONE with the icon this cell's own coordinates
               give it, which is exactly what the palette's own CLEAR1 rung writes. The
               cartridge stores plain ground as 255 and lets Clear_Icon choose, so a
               field of it does not visibly tile. */
            did = edit_paint_cell(cx, cy, 255, (cx & 3) | ((cy & 3) << 2));
            if (!did)
                fprintf(stderr, "edit: %d,%d cannot go back to clear -- this theater's "
                                "bank has no plain-ground tile for it\n", cx, cy);
            break;
        default: break;
    }
    if (!did) return false;
    edit_commit(before);
    g_euiRadarDirty = 1;
    /* The legibility rail: say which rung came off, and what the document holds now, so
       a press that took the wrong thing reads as a mistake rather than a mystery. */
    if (layer == EDL_GROUND)
        fprintf(stderr, "edit: put the ground at %d,%d back to clear\n", cx, cy);
    else
        fprintf(stderr, "edit: deleted %s at %d,%d  [%d objects, %d walls, %d tiberium, "
                        "%d smudges]\n", what, cx, cy, (int)g_objects.size(),
                (int)g_walls.size(), (int)g_tib.size(), (int)g_smudges.size());
    return true;
}
