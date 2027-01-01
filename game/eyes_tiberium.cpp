/* eyes_tiberium.cpp -- tiberium, trees, building pads and smudges.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* imm_draw_triangles, declared in terrain_seam.h: v as GL_TRIANGLES from client-side
   arrays in one call, then the current colour and texture coordinates left as the last
   corner's, which is what the per-corner calls it replaces left behind for whatever is
   drawn next. Every array a previous pass may have left enabled is switched off inside
   the push, because the draw would read it; the pop puts them all back. */
void imm_draw_triangles(const std::vector<ImmVert>& v, bool unit1)
{
    if (v.empty()) return;
    static GLint units = 0;
    if (!units) {
        glGetIntegerv(GL_MAX_TEXTURE_UNITS, &units);
        units = units < 2 ? 2 : units > 8 ? 8 : units;
    }
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    /* With a buffer bound, the pointers below would be read as offsets into it. */
    if (grass_buf_load() && gls_array_binding() != 0) gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_INDEX_ARRAY);
    glDisableClientState(GL_EDGE_FLAG_ARRAY);
    for (int u = units - 1; u >= 0; u--) {
        glClientActiveTexture(GL_TEXTURE0 + u);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, sizeof(ImmVert), v[0].p);
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_FLOAT, sizeof(ImmVert), v[0].c);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(2, GL_FLOAT, sizeof(ImmVert), v[0].t0);
    if (unit1) {
        glClientActiveTexture(GL_TEXTURE1);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, sizeof(ImmVert), v[0].t1);
        glClientActiveTexture(GL_TEXTURE0);
    }
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)v.size());
    glPopClientAttrib();
    const ImmVert& l = v.back();
    glColor4f(l.c[0], l.c[1], l.c[2], l.c[3]);
    glTexCoord2f(l.t0[0], l.t0[1]);
    if (unit1) glMultiTexCoord2f(GL_TEXTURE1, l.t1[0], l.t1[1]);
}

void draw_seabed(void)
{
    if (water_fx_wanted()) water_field_sync();
    if (water_bed_draw()) return;
    if (g_pack.seabedTex < 0)
        return;                 /* pre-PKA pack: no floor baked. See known-gap notes. */
    if (water_painted_floor()) return;   /* winter and snow: their own painted water */
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_pack.tex[g_pack.seabedTex].gl);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    set_wrap(0);                                     /* GL_REPEAT: the tile wraps */
    // The opaque bed is a background, never a coplanar competitor to the
    // subdivided physical bank. The native two-triangle ground needs no bias.
    const bool lowerBed=terrain_surface_bed_bias() && !water_plane_on();
    if(lowerBed){glPushAttrib(GL_POLYGON_BIT|GL_ENABLE_BIT);glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(1.0f,2.0f);}
    draw_water_quads(0.0f, 0.0f, 0.0f, false, 1.0f);   /* colour is per corner now */
    if(lowerBed)glPopAttrib();
    glColor3f(1.0f, 1.0f, 1.0f);
    glDisable(GL_TEXTURE_2D);
}

void draw_water(void)
{
    /* ENHANCED: the shore-aware surface in water_mod.h draws instead, when it can. The
       return is the whole hook; everything below stays the cartridge's pass. */
    if (water_fx_draw()) return;

    if (g_pack.waterTex1 >= 0 && g_pack.waterTex2 >= 0) {
        /* The cartridge's counter ticks once per rendered frame and its rates are per
           tick. Ours is the ENGINE frame, so --shot stays byte-reproducible. The fmodf
           folds are not cosmetic: the console re-folds uls mod 128 quarter-texels every
           frame and we would otherwise let a float32 grow until it lost sub-texel
           precision and the sea visibly jittered in a long run. */
        const float F = (float)g_engineFrame;
        const float phase = fmodf(F * 0.0625f, 6.2831853f);
        const float du1 = -fmodf(6.5f * F + 65.0f, 128.0f) / 128.0f;
        const float dv1 = -fmodf(4.6f * F + 88.0f, 128.0f) / 128.0f;
        const float du2 = -fmodf(2.8f * F - 23.0f, 128.0f) / 128.0f;
        const float dv2 = -fmodf(2.2f * F - 43.0f, 128.0f) / 128.0f;

        /* RGB = WATER1 * WATER2 on two texture units, ALPHA = 170/255 from the primary
           colour, then one ordinary src-alpha blend over the seabed. Two TMUs is exactly
           what the Voodoo 2 has, so this is Tier 1 native rather than Tier 1 debt. */
        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_pack.tex[g_pack.waterTex1].gl);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        glActiveTexture(GL_TEXTURE1);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, g_pack.tex[g_pack.waterTex2].gl);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);                       /* console: Z_CMP set, Z_UPD clear */
        glColor4f(1.0f, 1.0f, 1.0f, 170.0f / 255.0f);

        glBegin(GL_TRIANGLES);
        for (size_t i = 0; i < g_pack.cell.size(); i++) {
            const PackCell& c = g_pack.cell[i];
            if (!c.holes || !cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y)) continue;
            const int cxs[6] = { c.x, c.x, c.x + 1, c.x + 1, c.x, c.x + 1 };
            const int czs[6] = { c.y, c.y + 1, c.y, c.y, c.y + 1, c.y + 1 };
            for (int k = 0; k < 6; k++) {
                const int cx = cxs[k], cz = czs[k];
                const float ang = phase + 256.0f * (float)(cx + cz);
                const float wu = WATER_WARP_REPEATS * sinf(ang);
                const float wv = WATER_WARP_REPEATS * cosf(ang);
                const float bu = WATER_REPEATS_PER_CELL * (float)cx + wu;
                const float bv = WATER_REPEATS_PER_CELL * (float)cz + wv;
                glMultiTexCoord2f(GL_TEXTURE0, bu + du1, bv + dv1);
                glMultiTexCoord2f(GL_TEXTURE1, bu + du2, bv + dv2);
                /* RGB carries the shroud byte, ALPHA stays the console's 170/255 blend
                   weight. Same extrapolation as the sea floor above. */
                const float vis = shroud_corner_vis(cx, cz);
                glColor4f(vis, vis, vis, 170.0f / 255.0f);
                glVertex3f((float)cx, terrain_cell_corner_y(c.x,c.y,cx,cz), (float)cz);
            }
        }
        glEnd();

        glActiveTexture(GL_TEXTURE1);
        glDisable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE0);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        return;
    }

    glDisable(GL_TEXTURE_2D);
    const float t = (float)(g_engineFrame % 256) * (float)(M_PI * 2.0 / 256.0);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < g_pack.cell.size(); i++) {
        const PackCell& c = g_pack.cell[i];
        if (!c.holes || !cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y)) continue;
        for (int k = 0; k < 4; k++) {
            const int cx = c.x + (k == 1 || k == 2 ? 1 : 0);
            const int cz = c.y + (k >= 2 ? 1 : 0);
            const float vx = (float)cx, vz = (float)cz;
            /* two crossing swells, one slow, one half-speed and finer */
            const float w = 0.5f * sinf(0.9f * (vx + vz) + 4.0f * t)
                          + 0.5f * sinf(1.7f * (vx - vz) - 2.0f * t);
            const float b = 0.09f * w;                 /* brightness ripple */
            /* The shroud byte, same as the textured surface above and the sea floor
               under it, and OURS for the same reason they are: without it this
               fallback stayed at full brightness under the shroud and outlined the
               reveal edge along the shoreline. */
            const float vis = shroud_corner_vis(cx, cz);
            glColor3f((0.11f + b * 0.4f) * vis, (0.20f + b * 0.8f) * vis,
                      (0.29f + b) * vis);
            glVertex3f(vx, -0.015f, vz);
        }
    }
    glEnd();
}

void draw_tiberium(void)
{
    static bool announced = false;
    if (g_tib.empty())
        return;

    /* THE FLAT OVERLAY IS OFF UNDER SOLID CRYSTALS, and it is a dial rather than a
       consequence so it can be put back. It is a whole tiberium field in its own
       right, and drawing it under another one leaves two fields at different heights
       to read apart -- the decal's clusters sit between the crystals and look like
       more crystals lying down. This early-out is guarded on the crystals actually
       drawing: with them off the decal is the entire picture and the dial must not
       reach it. */
    if (g_fx.enabled && g_fx.tib3d && !g_fx.tib3d_decal && g_tib3dHave)
        return;

    /* THE REAL ART: the cartridge's ANY_TI filmstrips out of dostib.pack. One flat
       quad per cell, frame = the engine's OverlayData verbatim (cell.cpp:1041 uses
       it as the SHP frame index with no arithmetic). Alpha-tested cutout, depth
       writes off (a ground decal must never occlude), depth test on (hills still
       hide distant fields). Falls through to the procedural crystals below only
       when the pack is absent, which dostib_load announced at startup. */
    if (g_dostibHave) {
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        glDepthMask(GL_FALSE);
        /* MODULATE is stated rather than inherited: draw_terrain leaves a two-stage
           COMBINE env bound when the colour-map tint is on, and under that env a
           per-vertex colour is not the primary colour this pass means to send. */
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        int bound = -1;
        for (size_t i = 0; i < g_tib.size(); i++) {
            const TibCell& tc = g_tib[i];
            if (!cell_shown(tc.x, tc.y))
                continue;
            int kind  = tc.kind  < g_dostibTypes  ? tc.kind  : g_dostibTypes - 1;
            int stage = tc.stage < g_dostibFrames ? tc.stage : g_dostibFrames - 1;
            const DostibSlot& s = g_dostibSlot[(size_t)kind * g_dostibFrames + stage];
            if ((int)s.sheet != bound) {
                if (bound >= 0) glEnd();
                glBindTexture(GL_TEXTURE_2D, g_dostibTex[s.sheet]);
                glBegin(GL_TRIANGLES);   /* the ground's own split; see the vertex block */
                bound = (int)s.sheet;
            }
            const float u0 = (float)s.x0 / (float)g_dostibTexW;
            const float v0 = (float)s.y0 / (float)g_dostibTexH;
            const float u1 = (float)(s.x0 + g_dostibFW) / (float)g_dostibTexW;
            const float v1 = (float)(s.y0 + g_dostibFH) / (float)g_dostibTexH;
            /* the decal hugs the terrain: same corner heights as the ground quad */
            const float x = (float)tc.x, z = (float)tc.y;
            const float y00 = terrain_cell_corner_y(tc.x,tc.y,tc.x, tc.y)     + 0.010f;
            const float y10 = terrain_cell_corner_y(tc.x,tc.y,tc.x + 1, tc.y)     + 0.010f;
            const float y11 = terrain_cell_corner_y(tc.x,tc.y,tc.x + 1, tc.y + 1) + 0.010f;
            const float y01 = terrain_cell_corner_y(tc.x,tc.y,tc.x, tc.y + 1) + 0.010f;
            /* A crystal field is lit by the ground it grows out of, exactly as the
               smudge decals are: draw_terrain's own per-corner shade times the shroud
               byte at the same corner. This pass used to emit flat white, which was
               invisible while the ground was drawn at full light under the shroud and
               became a lit green rim tracing the reveal edge once it was not.
               OURS by the same extrapolation as the decal pass: this overlay's own
               combiner has not been disassembled. */
            const float s00 = terrain_shade(tc.x,     tc.y)     * shroud_corner_vis(tc.x,     tc.y);
            const float s10 = terrain_shade(tc.x + 1, tc.y)     * shroud_corner_vis(tc.x + 1, tc.y);
            const float s11 = terrain_shade(tc.x + 1, tc.y + 1) * shroud_corner_vis(tc.x + 1, tc.y + 1);
            const float s01 = terrain_shade(tc.x,     tc.y + 1) * shroud_corner_vis(tc.x,     tc.y + 1);
            /* The ground's SW-NE split, for the same reason the smudge pass takes it: a quad
               in NW, NE, SE, SW order decomposes on the other diagonal and is a different
               surface, in the cell's interior only, on any cell whose corners are not
               coplanar. Here the 0.010 lift above already hid any twist shallower than
               0.020, so nothing was visibly wrong; this is brought into line so the two
               decal passes and the ground all tessellate the same way, which is what the
               Glide half needs. */
            /* NW, SW, NE */
            glColor3f(s00, s00, s00); glTexCoord2f(u0, v0); glVertex3f(x,        y00, z);
            glColor3f(s01, s01, s01); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
            glColor3f(s10, s10, s10); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
            /* NE, SW, SE */
            glColor3f(s10, s10, s10); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
            glColor3f(s01, s01, s01); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
            glColor3f(s11, s11, s11); glTexCoord2f(u1, v1); glVertex3f(x + 1.0f, y11, z + 1.0f);
        }
        if (bound >= 0) glEnd();
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);   /* the shade is per-vertex; leave white behind */
        glDepthMask(GL_TRUE);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_TEXTURE_2D);
        return;
    }

    if (!announced) {
        announced = true;
        fprintf(stderr, "tiberium: %zu cells from the engine; drawing procedural "
                        "crystals (no dostib.pack -- run bake_dostiberium.py for "
                        "the cartridge's own ANY_TI art)\n",
                g_tib.size());
    }
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < g_tib.size(); i++) {
        const TibCell& tc = g_tib[i];
        if (!cell_shown(tc.x, tc.y))
            continue;
        /* stage 0..11: more and taller crystals as the patch matures */
        const int n = 3 + (int)tc.stage / 2;             /* 3..8 crystals   */
        const float hmax = 0.10f + 0.02f * (float)tc.stage;
        for (int c = 0; c < n; c++) {
            const unsigned h1 = tib_hash(tc.x, tc.y, c * 2);
            const unsigned h2 = tib_hash(tc.x, tc.y, c * 2 + 1);
            const float cx = (float)tc.x + 0.12f + 0.76f * (float)(h1 & 1023) / 1023.0f;
            const float cz = (float)tc.y + 0.12f + 0.76f * (float)(h2 & 1023) / 1023.0f;
            const float hh = hmax * (0.6f + 0.4f * (float)((h1 >> 10) & 255) / 255.0f);
            const float hw = 0.05f + 0.35f * hh;
            /* the cartridge's own greens: pale crystal face, darker flank */
            const float shade = 0.75f + 0.25f * (float)((h2 >> 10) & 255) / 255.0f;
            for (int q = 0; q < 2; q++) {
                const float dx = q ? hw : 0.0f, dz = q ? 0.0f : hw;
                glColor3f(0.62f * shade, 0.83f * shade, 0.35f * shade);
                glVertex3f(cx - dx, 0.0f, cz - dz);
                glVertex3f(cx + dx, 0.0f, cz + dz);
                glColor3f(0.91f * shade, 0.94f * shade, 0.63f * shade);
                glVertex3f(cx, hh, cz);
            }
        }
    }
    glEnd();
}

/* HOW MUCH OF ITSELF A CLUMP IS SHOWING, 0 to 1. A new one scales up out of nothing and
   a harvested one scales down into it, which is what makes a field grow and be eaten
   rather than blink. Off the ENGINE clock like every other motion here, so two --shot
   runs still agree. t0 below zero means the clump was there when the mission started
   and has no entrance to play -- otherwise every field on every map would sprout at
   the moment it first came into view. */
float tib3d_growth(const Tib3dInst& in)
{
    const float T = g_fx.tib3d_growtime;
    if (T <= 0.001f)
        return in.dying ? 0.0f : 1.0f;      /* 0 on the dial is the old instant pop */
    if (in.t0 < 0.0f)
        return in.dying ? 0.0f : 1.0f;
    float u = (engine_time() * (1.0f / 15.0f) - in.t0) / T;
    if (u < 0.0f) u = 0.0f;
    if (u > 1.0f) u = 1.0f;
    u = u * u * (3.0f - 2.0f * u);          /* ease both ends */
    return in.dying ? 1.0f - u : u;
}

unsigned g_tib3dSig  = 0;
bool     g_tib3dSigOk = false;

unsigned tib3d_signature(void)
{
    unsigned h = 2166136261u;
    h = (h ^ (unsigned)g_tib.size()) * 16777619u;
    for (size_t i = 0; i < g_tib.size(); i++) {
        const TibCell& t = g_tib[i];
        h = (h ^ (unsigned)(unsigned short)t.x) * 16777619u;
        h = (h ^ (unsigned)(unsigned short)t.y) * 16777619u;
        h = (h ^ (unsigned)t.kind)  * 16777619u;
        h = (h ^ (unsigned)t.stage) * 16777619u;
    }
    /* The two dials that move geometry rather than shading. Quantised so a slider
       being dragged does not rebuild on every pixel of travel. */
    h = (h ^ (unsigned)(g_fx.tib3d_size    * 1000.0f)) * 16777619u;
    h = (h ^ (unsigned)(g_fx.tib3d_density * 1000.0f)) * 16777619u;
    h = (h ^ (unsigned)(g_fx.tib3d_pod     * 1000.0f)) * 16777619u;
    h = (h ^ (unsigned)(g_fx.tib3d_seat    * 1000.0f)) * 16777619u;
    return h;
}

/* THE MERGE: what the field wants, against what is already standing there.

   Three outcomes per clump, and the point of all three is that nothing appears or
   disappears in one frame:
     * in both lists            -- it keeps the clock it already had, so a field that is
                                   only being harvested at its far edge does not restart
                                   every clump on the map.
     * wanted, not standing     -- born, and it scales up out of nothing. If it was
                                   ALREADY dying it is revived instead, from exactly the
                                   size it had shrunk to, so a cell that regrows while
                                   its old clump is still going does not jump.
     * standing, not wanted     -- it starts dying, from exactly the size it had grown
                                   to, and is dropped once it reaches nothing.

   The very first build has no entrance: t0 below zero means the clump was there when
   the mission started. Otherwise every field would sprout the moment the pack loaded. */
void tib3d_merge(void)
{
    const float now = engine_time() * (1.0f / 15.0f);
    const float T   = g_fx.tib3d_growtime;

    if (!g_tib3dSigOk) {                       /* the first build of this mission */
        g_tib3dInst = g_tib3dWant;
        for (size_t i = 0; i < g_tib3dInst.size(); i++) {
            g_tib3dInst[i].dying = 0;
            g_tib3dInst[i].t0 = -1.0f;
        }
        return;
    }

    std::map<unsigned long long, size_t> have;
    for (size_t i = 0; i < g_tib3dInst.size(); i++)
        have[tib3d_key(g_tib3dInst[i])] = i;

    std::vector<Tib3dInst> out;
    out.reserve(g_tib3dInst.size() + g_tib3dWant.size());
    std::vector<bool> used(g_tib3dInst.size(), false);

    for (size_t i = 0; i < g_tib3dWant.size(); i++) {
        Tib3dInst w = g_tib3dWant[i];
        std::map<unsigned long long, size_t>::iterator it = have.find(tib3d_key(w));
        if (it == have.end()) {                /* born */
            w.dying = 0;
            w.t0 = now;
        } else {
            const Tib3dInst& o = g_tib3dInst[it->second];
            used[it->second] = true;
            if (o.dying) {                     /* revived from the size it had left */
                const float f = tib3d_growth(o);
                w.dying = 0;
                w.t0 = (T > 0.001f) ? now - f * T : -1.0f;
            } else {
                w.dying = 0;
                w.t0 = o.t0;                   /* keeps its own clock */
            }
        }
        out.push_back(w);
    }

    for (size_t i = 0; i < g_tib3dInst.size(); i++) {
        if (used[i])
            continue;
        Tib3dInst o = g_tib3dInst[i];
        if (!o.dying) {                        /* starts dying from the size it reached */
            const float f = tib3d_growth(o);
            o.dying = 1;
            o.t0 = (T > 0.001f) ? now - (1.0f - f) * T : now;
        }
        if (tib3d_growth(o) > 0.001f)
            out.push_back(o);                  /* still visible; keep it going */
    }
    g_tib3dInst.swap(out);
}

/* ---- THE RINGS RULE: how a cell is filled from a version 3 pack -------------------------
   The remastered Tiberium (art/remaster/resources) draws a field as the 1995 game does,
   cell by cell, in 3D: the cell's overlay (TI1..TI12, `kind`) picks its LAYOUT, where its
   rings of soil sit, how many and how big, and its density frame (OverlayData, `stage`)
   picks each ring's growth stage, from a bare ring through a sprout and a mid-growth
   cluster to a full one. The table is read off the 1995 sprites (tib3d_layout.h, generated
   by tools/art/remaster/resources/tib_layout.py). Each ring stands on its own random turn
   and a small jitter, so a repeated shape does not stamp the same picture twice; a ring's
   crystal is one of its stage's shape variants, picked once from the cell's hash and kept
   through its stages.
   WHY ONLY FOR THE NEW PACK: the version 1/2 clumps are imported placeholders with a fill
   rule of their own (tib3d_rebuild below), and that look is what ships until the remaster
   is approved, so it is kept byte for byte rather than half changed. tib3d_density does
   not apply here: the count is the 1995 art's.

   GROWTH IS THE ENGINE'S: OverlayData rises one step per growth event (map.cpp's growth
   logic) and a Blossom Tree's spread seeds a neighbouring cell at 1, so a growing cell
   walks along its layout's frames. Every ring and crystal is an instance with an identity
   (cell, ring, clump, pod), and the merge scales a new one up from nothing and a gone one
   down over tib3d_growtime:
     - a ring (a mound of earth, its radius TIB3D_RINGS_POD_RATIO times its cluster's) keeps
       its identity, place and size while the cell's density keeps it (its size is the 1995
       crater's, not its crystal's), so it never jumps as its crystal grows;
     - a crystal stepping to its next stage is a new clump: the old shrinks as the new grows
       in the same place, so a sprout swells into a cluster rather than popping;
     - harvesting walks the same frames back down.
   Placement, turn and size come from the cell's hash: deterministic, so two --shot runs
   agree. */
void tib3d_rebuild_rings(void)
{
    const float dial = g_fx.tib3d_size / 0.27036f;      /* the size dial scales the field */
    const std::vector<int>& pods = g_tib3dVariants[0];
    for (size_t i = 0; i < g_tib.size(); i++) {
        const TibCell& tc = g_tib[i];
        int frame = tc.stage; if (frame < 0) frame = 0; if (frame > 11) frame = 11;
        const int kind = (tc.kind >= 0 && tc.kind < 12) ? tc.kind : 0;
        for (int j = TIB3D_LAY_FIRST[kind]; j < TIB3D_LAY_FIRST[kind + 1]; j++) {
            const Tib3dLayRing& L = TIB3D_LAY_RING[j];
            const int st = L.stage[frame];
            if (!st)
                continue;
            const unsigned k = (unsigned)(j - TIB3D_LAY_FIRST[kind]);
            const unsigned h1 = tib3d_hash(tc.x, tc.y, k * 3u + 0x7101u);
            const unsigned h2 = tib3d_hash(tc.x, tc.y, k * 3u + 0x7102u);
            const unsigned h3 = tib3d_hash(tc.x, tc.y, k * 3u + 0x7103u);
            /* the ring, a mound of earth: the 1995 crater's radius times
               TIB3D_RINGS_MOUND_SCALE, a little bigger or smaller per ring, and one of the
               pack's mound shapes (a low, a middling and a tall one), picked per ring */
            const int podIdx = pods[((h3 >> 4) & 0xffu) % pods.size()];
            const Tib3dClump& pc = g_tib3dClump[podIdx];
            const float rr = L.r * TIB3D_RINGS_MOUND_SCALE * dial
                           * (0.94f + 0.12f * (float)((h1 >> 8) & 255) / 255.0f);
            const float podScale = (pc.radius > 0.0001f) ? rr / pc.radius : 0.0f;
            float x = L.x + 0.05f * ((float)(h2 & 1023) / 1023.0f - 0.5f);
            float z = L.z + 0.05f * ((float)(h3 & 1023) / 1023.0f - 0.5f);
            const float in = rr * 0.8f;
            if (x < in) x = in; if (x > 1.0f - in) x = 1.0f - in;
            if (z < in) z = in; if (z > 1.0f - in) z = 1.0f - in;
            Tib3dInst ring;
            ring.cx = tc.x; ring.cy = tc.y;
            ring.x = (float)tc.x + x;
            ring.z = (float)tc.y + z;
            const float pyaw = 6.2831853f * (float)((h3 >> 12) & 1023) / 1023.0f;
            ring.sn = sinf(pyaw); ring.cs = cosf(pyaw);
            ring.scale = podScale;
            ring.lift = 0.0f;
            ring.clump = (unsigned char)podIdx;
            ring.k = (unsigned char)k;
            ring.pod = 1;
            ring.dying = 0; ring.t0 = -1.0f;
            /* GROUNDED: the mound beds a little into the terrain (TIB3D_RINGS_BED of its
               height), its flared foot under the ground, so it does not perch on it */
            ring.lift = -TIB3D_RINGS_BED * pc.height * podScale;
            if (podScale > 0.0001f)
                g_tib3dWant.push_back(ring);
            if (st < 2)
                continue;                          /* a bare ring */
            /* the crystal: its stage's variant, sized so its mid-growth sibling's radius is
               the ring's over TIB3D_RINGS_POD_RATIO: small and compact on a big mound */
            const unsigned var = (h1 >> 16) & 0xffu;
            const std::vector<int>& mids = g_tib3dVariants[2];
            const Tib3dClump& mid = g_tib3dClump[mids[var % mids.size()]];
            const float ratio = TIB3D_RINGS_POD_RATIO * (g_fx.tib3d_pod > 0.01f ? g_fx.tib3d_pod / 0.85f : 1.0f);
            const float scale = (mid.radius > 0.0001f) ? rr / (ratio * mid.radius) : 0.0f;
            if (scale <= 0.0f)
                continue;
            const std::vector<int>& vl = g_tib3dVariants[st - 1];
            Tib3dInst c = ring;
            c.clump = (unsigned char)vl[var % vl.size()];
            c.scale = scale;
            const float yaw = 6.2831853f * (float)((h2 >> 12) & 1023) / 1023.0f;
            c.sn = sinf(yaw); c.cs = cosf(yaw);
            c.lift = pc.seat * podScale * g_fx.tib3d_seat + ring.lift;
            c.pod = 0;
            g_tib3dWant.push_back(c);
        }
    }
    tib3d_merge();
}

void tib3d_rebuild(void)
{
    g_tib3dWant.clear();
    if (!g_tib3dHave || g_tib3dClump.empty()) {
        g_tib3dInst.clear();
        return;
    }
    if (g_tib3dRings) {
        tib3d_rebuild_rings();
        return;
    }
    const float size = g_fx.tib3d_size;
    const float dens = g_fx.tib3d_density;
    for (size_t i = 0; i < g_tib.size(); i++) {
        const TibCell& tc = g_tib[i];
        int stage = tc.stage; if (stage < 0) stage = 0; if (stage > 11) stage = 11;
        const Tib3dFill& fl = TIB3D_FILL[stage];
        int n = (int)(fl.count * dens + 0.5f);
        if (n < 1) n = 1;
        if (n > 8) n = 8;
        /* A CRYSTAL AND ITS POD ARE ONE THING. The pod is the brown rock a crystal
           grows out of, so it is placed AT that crystal, scaled to it rather than to
           the cell, and pushed in first so the crystal draws over the dip in its
           middle. One pod per cell placed on its own was tried and is wrong: the
           crystals then stand on bare ground a third of a cell from the only pod
           there is. */
        for (int k = 0; k < n; k++) {
            /* kind rides in the hash so two neighbouring overlay types scatter
               differently. It selects nothing: the twelve TI shapes are not
               reproduced and tib3d_mod.h says so. */
            const unsigned base = (unsigned)k * 3u + (unsigned)tc.kind * 97u;
            const unsigned h1 = tib3d_hash(tc.x, tc.y, base);
            const unsigned h2 = tib3d_hash(tc.x, tc.y, base + 1u);
            const unsigned h3 = tib3d_hash(tc.x, tc.y, base + 2u);
            Tib3dInst in;
            in.clump = fl.pick[h1 % fl.npick];
            if (in.clump >= g_tib3dClump.size())
                in.clump = (unsigned char)(g_tib3dClump.size() - 1);
            const Tib3dClump& c  = g_tib3dClump[in.clump];
            const Tib3dClump& pc = g_tib3dClump[TIB3D_POD];
            /* 0.75 to 1.15 of the dial, so a field is not a row of identical props */
            in.scale = size * (0.75f + 0.40f * (float)((h1 >> 8) & 255) / 255.0f);
            /* The pod is sized to ITS crystal and a little wider, so what shows around
               the base is rock rather than a fixed collar the small clumps rattle in. */
            float podScale = 0.0f;
            if (pc.radius > 0.0001f)
                podScale = in.scale * (c.radius / pc.radius) * g_fx.tib3d_pod;
            /* Keep the pair's footprint inside its own cell, or a field's edge grows a
               fringe the decal underneath does not have. Capped so a wide clump still
               has somewhere to move to. */
            float inset = c.radius * in.scale;
            const float podInset = pc.radius * podScale;
            if (podInset > inset) inset = podInset;
            if (inset > 0.38f) inset = 0.38f;
            const float span = 1.0f - 2.0f * inset;
            in.x = (float)tc.x + inset + span * (float)(h2 & 1023) / 1023.0f;
            in.z = (float)tc.y + inset + span * (float)(h3 & 1023) / 1023.0f;
            const float yaw = 6.2831853f * (float)((h2 >> 12) & 1023) / 1023.0f;
            in.sn = sinf(yaw);
            in.cs = cosf(yaw);
            in.cx = tc.x;
            in.cy = tc.y;
            /* THE CRYSTAL STANDS ON THE POD, NOT IN IT. The pod is a crater with a dip
               in the middle, so a crystal whose base is at ground level sits in the
               hole with the rim standing up around it -- which is what a field looked
               like. tib3d_load measures each clump's surface height at its own middle;
               lifting the crystal by the pod's, at the pod's scale, seats it on the
               rock. Zero when there is no pod, and the dial scales it for the case
               where a clump's own base is meant to bed in a little further. */
            in.lift = (podScale > 0.0001f)
                    ? pc.seat * podScale * g_fx.tib3d_seat : 0.0f;
            /* the pod, on its own bearing so a field is not a row of matching rings */
            if (podScale > 0.0001f) {
                Tib3dInst pod = in;
                pod.clump = (unsigned char)TIB3D_POD;
                pod.scale = podScale;
                pod.lift  = 0.0f;      /* the pod is what sits on the ground */
                const float pyaw = 6.2831853f * (float)((h3 >> 12) & 1023) / 1023.0f;
                pod.sn = sinf(pyaw);
                pod.cs = cosf(pyaw);
                pod.k = (unsigned char)k;
                pod.pod = 1;
                g_tib3dWant.push_back(pod);
            }
            in.k = (unsigned char)k;
            in.pod = 0;
            g_tib3dWant.push_back(in);
        }
    }
    tib3d_merge();
}

/* Both passes over one batch, so the geometry is built once. Pass 2 is the lit surface;
   pass 3 adds the crystal's own light through the emissive mask in the sheet's alpha,
   which under MODULATE reaches the blender as src alpha and so scales exactly the texels
   that are meant to burn. Additive with depth writes off: a glow lights itself and
   never occludes what is behind it. */
void tib3d_flush(bool glowPass)
{
    if (g_tib3dIdx.empty())
        return;
    glVertexPointer(3, GL_FLOAT, 0, &g_tib3dPos[0]);
    glTexCoordPointer(2, GL_FLOAT, 0, &g_tib3dUV[0]);
    glColorPointer(3, GL_UNSIGNED_BYTE, 0, &g_tib3dCol[0]);
    glDrawElements(GL_TRIANGLES, (GLsizei)g_tib3dIdx.size(),
                   GL_UNSIGNED_SHORT, &g_tib3dIdx[0]);
    if (glowPass) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDepthMask(GL_FALSE);
        glColorPointer(3, GL_UNSIGNED_BYTE, 0, &g_tib3dGlow[0]);
        glDrawElements(GL_TRIANGLES, (GLsizei)g_tib3dIdx.size(),
                       GL_UNSIGNED_SHORT, &g_tib3dIdx[0]);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    g_tib3dPos.clear();
    g_tib3dUV.clear();
    g_tib3dCol.clear();
    g_tib3dGlow.clear();
    g_tib3dIdx.clear();
}

/* THE CRACKS THE CRYSTALS COME OUT OF, drawn after the terrain and before the clumps.
   ONE DECAL PER CRYSTAL, under that crystal, so the fracture reads as the ground giving
   way where the mineral pushed through rather than as a pattern stamped on the cell
   grid. It walks the same instance list the clumps do and skips the pods, which are not
   crystals and would double every decal.

   ADDITIVE, AND THAT IS THE WHOLE POINT. It adds light to whatever ground is already
   there instead of covering it, so grass stays grass and sand stays sand under a field
   and only goes greener and lit along the cracks. The tile is written premultiplied by
   bake_tib3d.py, so the blend is GL_ONE, GL_ONE and its alpha is not consulted at all.
   Depth writes off, depth test on, which is the rule every ground decal here follows. */
/* HOW HARD A GIVEN CLUMP IS BURNING THIS INSTANT, in 1 - depth .. 1.

   OFF THE ENGINE CLOCK AND NOTHING ELSE. engine_time is the brain's own frame plus the
   sub-tick phase, so this is simulated seconds: identical on two --shot runs of one
   script, and no faster on a machine that draws more frames. A wall clock here would
   cost the determinism gates and gain nothing a player could see.

   The phase is a hash of the clump, so a field shimmers instead of throbbing as one
   light; the rate is deliberately slow and NOT a dial, because what wants tuning by eye
   is how deep it swings and a second slider for speed is a knob nobody moves twice. */
float tib3d_pulse(unsigned seed)
{
    const float depth = g_fx.tib3d_pulse;
    if (depth <= 0.001f)
        return 1.0f;
    const float t = engine_time() * (1.0f / 15.0f);      /* simulated seconds */
    const float phase = (float)(seed & 1023) / 1024.0f;
    const float s = sinf(6.2831853f * (0.21f * t + phase));
    return 1.0f - depth * 0.5f + depth * 0.5f * s;
}

/* The instance list, brought up to date. Both passes need it and either can be the
   first to run in a frame, so neither owns the rebuild. */
void tib3d_ensure(void)
{
    const unsigned sig = tib3d_signature();
    if (!g_tib3dSigOk || sig != g_tib3dSig) {
        tib3d_rebuild();
        g_tib3dSig = sig;
        g_tib3dSigOk = true;
    }
    /* Drop the ones that have finished shrinking. Here rather than in the merge because
       a clump keeps dying between rebuilds, and a field that is not changing gets no
       rebuild at all. */
    size_t w = 0;
    for (size_t i = 0; i < g_tib3dInst.size(); i++) {
        if (g_tib3dInst[i].dying && tib3d_growth(g_tib3dInst[i]) <= 0.001f)
            continue;
        if (w != i) g_tib3dInst[w] = g_tib3dInst[i];
        w++;
    }
    g_tib3dInst.resize(w);
}

/* THE CONTACT PATCH under every mound of a version 3 pack (the rings rule): a soft
   disturbed-earth shadow multiplied into the ground (GL_ZERO, GL_SRC_COLOR), wider than the
   mound and darkest under it, so there is no hard line where a mound meets the ground and
   it reads as standing in it. It follows the terrain on a 3 x 3 grid of samples, so a slope
   carries it. Scaled with the mound's growth; a hidden cell draws none. GL 1.1, one 64 x 64
   texture: Tier 1 safe (docs/tier1-gap.md). */
void draw_tiberium_contact(void)
{
    if (!g_fx.enabled || !g_fx.tib3d || !g_tib3dRings || !g_tib3dContactTex || g_tib.empty())
        return;
    tib3d_ensure();
    if (g_tib3dInst.empty())
        return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_tib3dContactTex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ZERO, GL_SRC_COLOR);
    glDepthMask(GL_FALSE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    /* Written through an OverlayArrays (overlay_arrays.h): immediate mode by default,
       one glDrawArrays with the overlay_arrays dial. The colour is the one white set
       above, so the batch carries positions and texture coordinates only. */
    static OverlayArrays batch;
    batch.reset(false, true);
    batch.begin(GL_TRIANGLES);
    for (size_t i = 0; i < g_tib3dInst.size(); i++) {
        const Tib3dInst& in = g_tib3dInst[i];
        if (!in.pod)
            continue;
        if (!cell_shown(in.cx, in.cy) || shroud_cell_hidden(in.cx, in.cy))
            continue;
        if (g_viewValid && (in.x < g_viewX0 - 2.0f || in.x > g_viewX1 + 2.0f ||
                            in.z < g_viewZ0 - 2.0f || in.z > g_viewZ1 + 2.0f))
            continue;
        const float grow = tib3d_growth(in);
        if (grow <= 0.001f)
            continue;
        const Tib3dClump& c = g_tib3dClump[in.clump];
        const float half = c.radius * in.scale * TIB3D_RINGS_CONTACT_R * grow;
        float vx[3][3], vy[3][3], vz[3][3], vu[3][3], vv[3][3];
        for (int a = 0; a < 3; a++)
            for (int b = 0; b < 3; b++) {
                const float ox = (b - 1) * half, oz = (a - 1) * half;
                vx[a][b] = in.x + ox; vz[a][b] = in.z + oz;
                vy[a][b] = terrain_y(vx[a][b], vz[a][b]) + 0.010f;
                /* NOT turned: GL_CLAMP filters a texel past the edge against the border
                   colour, black, which multiplied into the ground drew hard dark wedges at a
                   turned quad's corners. Kept inside the texture instead; the mound shapes
                   and their jitter vary the field enough. */
                vu[a][b] = 0.02f + 0.48f * b;
                vv[a][b] = 0.02f + 0.48f * a;
            }
        for (int a = 0; a < 2; a++)
            for (int b = 0; b < 2; b++) {
                const int T[6][2] = { {a, b}, {a + 1, b}, {a, b + 1}, {a, b + 1}, {a + 1, b}, {a + 1, b + 1} };
                for (int k = 0; k < 6; k++) {
                    const int r = T[k][0], q = T[k][1];
                    batch.texcoord(vu[r][q], vv[r][q]);
                    batch.vertex(vx[r][q], vy[r][q], vz[r][q]);
                }
            }
    }
    batch.end();
    batch.flush();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
}

void draw_tiberium_ground(void)
{
    if (!g_fx.enabled || !g_fx.tib3d || g_fx.tib3d_ground <= 0.01f)
        return;
    if (!g_tib3dHaveGround || g_tib.empty())
        return;
    tib3d_ensure();
    if (g_tib3dInst.empty())
        return;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_tib3dGround);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    /* Written through an OverlayArrays (overlay_arrays.h): immediate mode by default,
       one glDrawArrays with the overlay_arrays dial, where each crack's colour is
       carried on its six vertices instead of set once before them. */
    static OverlayArrays batch;
    batch.reset(true, true);
    batch.begin(GL_TRIANGLES);
    for (size_t i = 0; i < g_tib3dInst.size(); i++) {
        const Tib3dInst& in = g_tib3dInst[i];
        if (in.pod)
            continue;                     /* a pod is not a crystal; it cracks nothing */
        /* Same cull as the crystal this crack belongs to, see draw_tiberium_solid. */
        if (!cell_shown(in.cx, in.cy) || shroud_cell_hidden(in.cx, in.cy))
            continue;
        if (g_viewValid && (in.x < g_viewX0 - 2.0f || in.x > g_viewX1 + 2.0f ||
                            in.z < g_viewZ0 - 2.0f || in.z > g_viewZ1 + 2.0f))
            continue;
        /* The crack arrives with the crystal it belongs to and leaves with it. */
        const float grow = tib3d_growth(in);
        if (grow <= 0.001f)
            continue;
        /* THE SHROUD, AND NOT THE SUN. This is light the ground gives off, so a slope
           facing away from the sun does not dim it; but a cell nobody has scouted must
           not shine through the black. The four corners are averaged so a decal does
           not jump as the reveal edge crosses its cell. Its own brightness dial rather
           than the crystals', because these overlap: one per crystal means four deep in
           the middle of a field where the crystals themselves do not stack at all. */
        float lit = g_fx.tib3d_ground
                    * tib3d_pulse(tib3d_hash(in.cx, in.cy, (unsigned)in.k)) * 0.25f *
                    (shroud_corner_vis(in.cx,     in.cy) +
                     shroud_corner_vis(in.cx + 1, in.cy) +
                     shroud_corner_vis(in.cx,     in.cy + 1) +
                     shroud_corner_vis(in.cx + 1, in.cy + 1));
        if (lit <= 0.001f)
            continue;
        lit *= grow;
        if (lit > 1.0f) lit = 1.0f;
        batch.color(lit, lit, lit, 1.0f);
        /* Sized to the crystal it belongs to and to nothing else, so a full bush
           breaks more ground than a pair of shards and no dial can put a decal
           somewhere its crystal is not. */
        const Tib3dClump& c = g_tib3dClump[in.clump];
        const float half = (0.34f + 2.2f * c.radius * in.scale) * grow;
        /* The pattern is TURNED, not the quad: the quad stays axis aligned so its four
           corners are four straight terrain samples, and the turn goes on the texture
           coordinates instead. Rotating a unit square about its middle throws the
           corners outside 0..1, which is harmless because the tile is CLAMPed and its
           border is black -- and black added to the ground is nothing at all. The
           pattern itself lives in the inscribed disc, which no rotation leaves. */
        const float ca = in.cs, sa = in.sn;   /* the clump's own bearing */
        static const float U[4][2] = {{-0.5f,-0.5f},{0.5f,-0.5f},{0.5f,0.5f},{-0.5f,0.5f}};
        const float px[4] = { in.x - half, in.x + half, in.x + half, in.x - half };
        const float pz[4] = { in.z - half, in.z - half, in.z + half, in.z + half };
        float vx[4], vy[4], vz[4], vu[4], vv[4];
        for (int k = 0; k < 4; k++) {
            vx[k] = px[k];
            vz[k] = pz[k];
            vy[k] = terrain_y(px[k], pz[k]) + 0.012f;   /* just over the flat decal */
            vu[k] = 0.5f + U[k][0] * ca - U[k][1] * sa;
            vv[k] = 0.5f + U[k][0] * sa + U[k][1] * ca;
        }
        const int tri[6] = { 0, 3, 1, 1, 3, 2 };   /* the ground's own SW-NE split */
        for (int k = 0; k < 6; k++) {
            const int v = tri[k];
            batch.texcoord(vu[v], vv[v]);
            batch.vertex(vx[v], vy[v], vz[v]);
        }
    }
    batch.end();
    batch.flush();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
}

/* ---- The tree's own GLSL pair, and why the trees needed one -------------------------
 *
 *  Every other Enhanced world surface has per-pixel shading. Water builds its own
 *  programs with a normal-mapped surface, a Blinn half-vector specular, a Fresnel term
 *  and a reflection; the terrain gets the console's per-corner normal through the ground
 *  normal buffer and the chain's one-sun lambert. The trees had NOTHING: a per-vertex
 *  abs(N dot L) mapped into a narrow band, and then the post chain re-lit them from a
 *  normal it reconstructs out of the depth buffer's derivatives. On a hull that
 *  reconstruction is fine, because a hull is a few big connected faces. On a canopy of
 *  seven hundred independently angled cards it gives every card its own plane normal and
 *  fires the sun's terminator per card at random, which is a large part of why the first
 *  build read as flat cardboard.
 *
 *  So the trees get a program. It carries four things the old path could not:
 *
 *    1  A REAL SHADING NORMAL, normal-mapped off the sheet, with the tangent frame built
 *       from screen-space derivatives rather than from a tangent attribute nobody wants
 *       to store four more floats a vertex for.
 *    2  WRAPPED DIFFUSE instead of abs(N dot L). A canopy has no hard terminator, and
 *       the absolute value made the shadow side exactly as bright as the lit side, which
 *       took every trace of form out of the tree.
 *    3  TRANSMISSION. Sun coming THROUGH a leaf is the one term that separates foliage
 *       from a green solid, and it is gated on the thickness baked into the vertex, so a
 *       leaf with a metre of canopy behind it does not glow.
 *    4  THE BAKED OCCLUSION, which is the canopy's self-shadowing. See tree3d_mod.h for
 *       the measurement showing the sun map cannot resolve it at this scale.
 *
 *  The wind moved into the vertex stage with it, so the CPU no longer rebuilds three
 *  thousand vertices a tree a frame, and the canopy can flutter on its own phase instead
 *  of the whole tree sliding sideways as one rigid body.
 * ---------------------------------------------------------------------------------- */
const char* TREE_VS =
    "#version 120\n"
    "uniform vec3  uOrigin;\n"
    "uniform float uScale, uYawC, uYawS;\n"
    "uniform vec3  uWind, uLean;\n"
    "uniform float uFlutter, uTime, uPhase;\n"
    /* THE RIG THE ARTIST SHIPPED. Sixty-four bones of three rows each, which is 768 of
       the 4096 vertex uniform components this card reports, and the widest rig in the
       pack is fifty-four. uAnim scales the displacement away from the bind pose rather
       than the pose itself, so nought is the unrigged tree exactly and a value above one
       exaggerates a sway that is otherwise too small to see: measured on oak_1, the
       authored motion peaks at 1.6% of the tree's height, which at this camera is about
       one screen pixel. */
    "uniform vec4  uBone[192];\n"
    "uniform float uAnim, uRigWind;\n"
    /* THE SCATTERED FOLIAGE (foliage3d_mod.h) draws with this same program and sets uFol
       to one; every tree draw leaves it at nought, so none of the block below runs for a
       tree. Its plants carry, on texture unit one, their own id and the point their root
       stands on, which is what lets a whole plant lie down under a tread as one thing
       rather than vertex by vertex. */
    "uniform float uFol;\n"
    /* A ROCK THAT HAS MOVED carries a full rotation (the physics tumbles it), where every
       tree and every still plant only ever turns about the vertical. */
    "uniform float uRock;\n"
    "uniform vec4  uRot[3];\n"
    "uniform sampler2D uCrush;\n"
    "uniform vec2  uCrushSize;\n"
    "varying float vFade;\n"
    "varying vec2  vUV;\n"
    "varying vec3  vN, vW;\n"
    "varying float vAO, vTH, vMAT;\n"
    "void main() {\n"
    "    vec3 p = gl_Vertex.xyz;\n"
    "    if (uAnim > 0.0) {\n"
    "        int i0 = int(gl_MultiTexCoord1.x) * 3;\n"
    "        int i1 = int(gl_MultiTexCoord1.y) * 3;\n"
    "        float bw = gl_MultiTexCoord1.z * (1.0 / 32767.0);\n"
    "        vec4 h = vec4(p, 1.0);\n"
    "        vec3 a = vec3(dot(uBone[i0],   h), dot(uBone[i0+1], h), dot(uBone[i0+2], h));\n"
    "        vec3 b = vec3(dot(uBone[i1],   h), dot(uBone[i1+1], h), dot(uBone[i1+2], h));\n"
    "        p = mix(p, mix(b, a, bw), uAnim);\n"
    "    }\n"
    "    vec3 r = vec3(p.x * uYawC - p.z * uYawS, p.y, p.x * uYawS + p.z * uYawC);\n"
    "    vec3 n = gl_Normal;\n"
    "    vN = vec3(n.x * uYawC - n.z * uYawS, n.y, n.x * uYawS + n.z * uYawC);\n"
    "    if (uRock > 0.5) {\n"
    "        r  = vec3(dot(uRot[0].xyz, p), dot(uRot[1].xyz, p), dot(uRot[2].xyz, p));\n"
    "        vN = vec3(dot(uRot[0].xyz, n), dot(uRot[1].xyz, n), dot(uRot[2].xyz, n));\n"
    "    }\n"
    "    float sway = gl_Color.r * uRigWind;\n"
    "    vAO  = gl_Color.g;\n"
    "    vTH  = gl_Color.b;\n"
    "    vMAT = gl_Color.a;\n"
    /* THE CROWN BENDS AS ONE AND EACH CARD FLUTTERS ON ITS OWN. A single shear along one
       bearing is a tree sliding sideways, which is what the first build did and what the
       director called out. The second term is high frequency, keyed off the vertex's own
       position so neighbouring cards disagree, and it is gated on the material so the
       trunk and the limbs stay still. */
    "    float f = sin(6.2831853 * uTime * 3.1 + uPhase * 3.0 + r.y * 11.0 + r.x * 7.0);\n"
    "    float g = sin(6.2831853 * uTime * 2.3 + uPhase * 5.0 + r.z * 9.0);\n"
    "    vec3 flut = vec3(f, g * 0.35, g) * (uFlutter * vMAT * sway);\n"
    "    vec3 w = uOrigin + r * uScale + (uWind + uLean) * sway + flut;\n"
    "    vFade = 1.0;\n"
    "    if (uFol > 0.5) {\n"
    "        vec4 t1 = gl_MultiTexCoord1;\n"
    "        vec3 root = t1.yzw;\n"
    /* AND A TREAD LAYS IT DOWN, then it goes. The state is one texel per plant: red is
       how far it has been flattened, green how far it has faded. Flattened means every
       vertex swings outward from the root and down, so the plant splays flat rather
       than sinking into the ground. */
    "        if (t1.x >= 0.0) {\n"
    "            vec2 cuv = vec2((mod(t1.x, uCrushSize.x) + 0.5) / uCrushSize.x,\n"
    "                            (floor(t1.x / uCrushSize.x) + 0.5) / uCrushSize.y);\n"
    "            vec4 cs = texture2DLod(uCrush, cuv, 0.0);\n"
    "            float hh = max(w.y - root.y, 0.0);\n"
    "            vec2 rel = w.xz - root.xz;\n"
    "            float rl = length(rel);\n"
    "            vec2 dir = rl > 1.0e-4 ? rel / rl : vec2(cos(t1.x * 2.39996), sin(t1.x * 2.39996));\n"
    "            float f = cs.r * 0.92;\n"
    "            w.xz += dir * (hh * f);\n"
    "            w.y   = root.y + hh * (1.0 - f);\n"
    "            vFade = 1.0 - cs.g;\n"
    "        }\n"
    "    }\n"
    "    vW = w;\n"
    "    vUV = gl_MultiTexCoord0.xy;\n"
    "    gl_Position = gl_ModelViewProjectionMatrix * vec4(w, 1.0);\n"
    "}\n";

const char* TREE_FS =
    "#version 120\n"
    "uniform sampler2D uAtlas, uAtlasN, uBark, uBarkN;\n"
    "uniform vec3  uSun, uSecondSun, uSecondSunCol, uCam, uSunCol, uSkyCol, uGndCol; uniform float uSecondSunOn;\n"
    /* GROUND BOUNCE (bounce_mod.h): the ground's albedo map, and in uBounceK the light
       it adds to the ground colour and its daylight factor (bounce_foliage says how);
       uBounceOn 0 keeps uGndCol. */
    "uniform sampler2D uBounceMap; uniform float uBounceOn; uniform vec4 uBounceXf; uniform vec3 uBounceK;\n"
    "uniform int uLightSplit;\n"
    "uniform float uCut, uBurn, uAOAmt, uTrans, uSheen, uAmb, uShroud;\n"
    "uniform float uWrap, uAoFloor, uAoGamma, uAoDirect, uObjectShadowFill, uGain, uStone;\n"
    "varying vec2  vUV;\n"
    "varying vec3  vN, vW;\n"
    "varying float vAO, vTH, vMAT;\n"
    "varying float vFade;\n"
    "void main() {\n"
    /* A FADING PLANT DISSOLVES leaf by leaf: blocks of its own texture drop out in an
       order fixed to the texture, so it thins where it lies instead of turning to glass.
       vFade is one for every tree, and the test cannot pass at one. */
    "    if (vFade < 0.999 && fract(sin(dot(floor(vUV * 96.0), vec2(12.9898, 78.233))) * 43758.5453) >= vFade) discard;\n"
    "    float leaf = step(0.5, vMAT);\n"
    "    vec4 c  = mix(texture2D(uBark,  vUV), texture2D(uAtlas,  vUV), leaf);\n"
    "    vec4 nr = mix(texture2D(uBarkN, vUV), texture2D(uAtlasN, vUV), leaf);\n"
    /* THE CUT RISES AS THE TREE BURNS, which is how the canopy thins. */
    "    if (leaf > 0.5 && c.a < uCut) discard;\n"
    // Neutral sandstone uses the terrain BRDF once, after the shared biome grade.
    // Its reference exposure preserves the user's existing rock_gain dial.
    "    if (uStone > 0.5) { gl_FragColor = uLightSplit == 1 ? vec4(0.0) : vec4(c.rgb*(160.0/255.0)*uShroud*uGain/0.43,1.0); return; }\n"
    "    float rough = clamp(nr.a, 0.06, 1.0);\n"
    /* A TANGENT FRAME WITHOUT A TANGENT ATTRIBUTE: the cotangent construction off the
       screen-space derivatives of the position and the UV. Four derivatives, against
       four more floats on every one of eleven thousand vertices. */
    "    vec3 N = normalize(vN);\n"
    "    vec3 dp1 = dFdx(vW), dp2 = dFdy(vW);\n"
    "    vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);\n"
    "    vec3 dp2p = cross(dp2, N), dp1p = cross(N, dp1);\n"
    "    vec3 T = dp2p * du1.x + dp1p * du2.x;\n"
    "    vec3 B = dp2p * du1.y + dp1p * du2.y;\n"
    "    float inv = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-8);\n"
    "    vec3 tn = nr.xyz * 2.0 - 1.0;\n"
    "    vec3 Nm = normalize(T * inv * tn.x + B * inv * tn.y + N * tn.z);\n"
    "    vec3 V = normalize(uCam - vW);\n"
    "    vec3 L = normalize(uSun);\n"
    /* A LEAF IS LIT THROUGH BOTH FACES AND A CARD'S WINDING IS ARBITRARY, so its normal
       is turned toward the viewer before it is used. Bark is a solid and keeps its own. */
    "    if (leaf > 0.5 && dot(Nm, V) < 0.0) Nm = -Nm;\n"
    /* WRAPPED DIFFUSE, not a clamped lambert and certainly not an absolute value. THE
       WRAP HAS TO BE WIDE. At 0.55 a leaf turned more than about a right angle from the
       sun got exactly nothing, and with the ambient as thin as it was that came out as
       flat black cards sitting beside lit ones: measured on the shipped build, 27.9% of
       the canopy below luminance 12 out of 255. Switching the occlusion off entirely
       moved that to 25.8%, which is how it was established that the occlusion was never
       the cause and the lighting model was. */
    "    float wr = mix(0.15, uWrap, leaf);\n"
    "    float nl = max((dot(Nm, L) + wr) / (1.0 + wr), 0.0);\n"
    /* THE OCCLUSION IS SHAPED, NOT APPLIED RAW. vAO reaches 0.04 deep inside a canopy,
       and a term that low multiplying a thin ambient is a black card. The floor is what
       a canopy interior actually looks like -- dark, and not a hole -- and the gamma
       lifts the bottom of the range where the eye reads the difference. */
    "    float aoS = uAoFloor + (1.0 - uAoFloor) * pow(vAO, uAoGamma);\n"
    "    aoS = mix(aoS, 1.0, uObjectShadowFill);\n"
    "    aoS = mix(1.0, aoS, uAOAmt);\n"
    /* AND IT LEANS ON THE AMBIENT, NOT ON THE SUN. Ambient occlusion is a statement
       about how much SKY a point can see. Letting it dim the direct sun as hard as it
       dims the sky is what turned shaded cards into holes, so the sun keeps most of its
       strength and uAoDirect says how much of it the canopy is allowed to take. */
    "    float direct = nl * mix(1.0, aoS, uAoDirect);\n"
    /* AMBIENT FROM A SKY AND A GROUND, which is what gives a canopy its vertical
       gradient without one light having to do all the work. */
    "    vec3 gndCol = uGndCol;\n"
    "    if (uBounceOn > 0.5) gndCol = max(uGndCol + uBounceK.x * (texture2D(uBounceMap, vW.xz * uBounceXf.xy).rgb * uBounceK.y - 1.0), vec3(0.0));\n"
    "    vec3 amb = mix(gndCol, uSkyCol, Nm.y * 0.5 + 0.5) * aoS * uAmb;\n"
    /* TRANSMISSION: the sun coming THROUGH the leaf, gated on how much foliage is behind
       it. Warm, because a leaf held to the sun is yellow-green and not white. */
    "    float back = pow(max(dot(-L, V), 0.0), 3.0);\n"
    "    vec3 trans = uSunCol * (uTrans * back * (1.0 - vTH) * leaf) * vec3(1.0, 0.92, 0.55);\n"
    "    vec3 H = normalize(L + V);\n"
    "    float spec = pow(max(dot(Nm, H), 0.0), mix(96.0, 8.0, rough)) * uSheen * (1.0 - rough);\n"
    "    vec3 albedo = c.rgb * mix(vec3(1.0), vec3(0.42, 0.30, 0.24), uBurn);\n"
    "    vec3 col = albedo * (uSunCol * direct + amb) + trans * albedo\n"
    "             + uSunCol * spec * aoS * (1.0 - uBurn);\n"
    "    if(uSecondSunOn>0.5) {\n"
    "        vec3 Ls=normalize(uSecondSun),Hs=normalize(Ls+V);\n"
    "        float nl2=max((dot(Nm,Ls)+wr)/(1.0+wr),0.0);\n"
    "        float back2=pow(max(dot(-Ls,V),0.0),3.0);\n"
    "        vec3 trans2=uSecondSunCol*(uTrans*back2*(1.0-vTH)*leaf)*vec3(1.0,0.92,0.55);\n"
    "        float sp2=pow(max(dot(Nm,Hs),0.0),mix(96.0,8.0,rough))*uSheen*(1.0-rough);\n"
    "        col+=albedo*uSecondSunCol*nl2+trans2*albedo+uSecondSunCol*sp2*(1.0-uBurn);\n"
    "    }\n"
    /* ONE EXPOSURE ON THE WHOLE TREE, and it is a dial rather than a constant folded
       into the ambient. Softening the terminator and lifting the ambient to stop the
       canopy cutting black holes in itself also lifted the whole tree: measured on the
       same shot, tree pixels went from 26.0 to 29.8 against the cartridge tree's 25.3
       and the bare ground's 25.4, so the wood read as brighter than the field it stands
       in. Correcting that by pulling the ambient back down would have put the holes
       straight back, so the shape of the light and the level of it are separate
       controls. */
    "    if (uLightSplit == 1) {\n"
    "        vec3 directC = albedo*uSunCol*direct + trans*albedo + uSunCol*spec*aoS*(1.0-uBurn);\n"
    "        gl_FragColor = vec4(clamp(directC/max(col,vec3(0.00001)),0.0,1.0),0.375);return;\n"
    "    }\n"
    "    gl_FragColor = vec4(col * uShroud * uGain, 1.0);\n"
    "}\n";

/* THE SAME TREE, WRITTEN AS A NORMAL. The post chain reconstructs a pixel's normal from
   the depth buffer's derivatives, which is right on a hull and noise on a canopy: hundreds
   of independently angled cards each get their own plane and the sun's terminator fires
   per card. The ground already escapes that by drawing its own normal into a buffer the
   light pass prefers; this is the trees doing the same, with the alpha set to the FOLIAGE
   state rather than the ground one, so the chain takes the normal without also applying
   the ground's own lambert on top of the tree's shader. Same vertex stage as the lit
   pass, so the geometry cannot disagree with itself. */
std::string tree_nrm_fs(void)
{
    return std::string("#version 120\n"
        "uniform sampler2D uAtlas,uAtlasN,uBarkN;uniform float uCut,uNormAlpha,uStone;\n"
        "varying vec2 vUV;varying vec3 vN,vW;varying float vAO,vTH,vMAT,vFade;uniform vec3 uCam;\n")+STONE_TBN_GLSL+
        "void main(){\n"
        "if(vFade<0.999&&fract(sin(dot(floor(vUV*96.0),vec2(12.9898,78.233)))*43758.5453)>=vFade)discard;\n"
        "if(vMAT>0.5&&texture2D(uAtlas,vUV).a<uCut)discard;\n"
        "vec3 N=normalize(vN);if(vMAT>0.5&&dot(N,normalize(uCam-vW))<0.0)N=-N;float cls=uNormAlpha;\n"
        "if(uStone>0.5){vec4 m=vMAT>0.5?texture2D(uAtlasN,vUV):texture2D(uBarkN,vUV);\n"
        "N=stoneNormal(N,vW,vUV,normalize(m.rgb*2.0-1.0));\n"
        "if(cls>0.86&&cls<0.89)cls=0.861+0.028*clamp((m.a-0.48)/0.42,0.0,1.0); }\n"
        "gl_FragColor=vec4(N*0.5+0.5,cls); }\n";
}

GLuint g_treeNrmProg = 0;
int    g_treeNrmTried = 0;
GLuint g_treeProg = 0;
int    g_treeProgTried = 0;

const char* const g_tfxName[TFX_COUNT] = {
#define TFX_STR(n) #n,
    TFX_NAMES(TFX_STR)
#undef TFX_STR
};

GLint g_treeLoc[TFX_COUNT], g_treeNrmLoc[TFX_COUNT];

GLuint tree3d_link(const char* fs_src, const char* label)
{
    if (!fx_gl_ready)
        return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, TREE_VS, label);
    if (!vs) return 0;
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, fs_src, label);
    if (!fs) { fx_glDeleteShader(vs); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs);
    fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint ok = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096]; GLsizei n = 0;
        if (fx_glGetProgramInfoLog) fx_glGetProgramInfoLog(p, (GLsizei)sizeof log, &n, log);
        log[n < (GLsizei)sizeof log ? n : (GLsizei)sizeof log - 1] = 0;
        fprintf(stderr, "FX|program|%s FAILED TO LINK\n%s\n", label, log);
        fx_glDeleteProgram(p);
        p = 0;
    }
    fx_glDeleteShader(vs);
    fx_glDeleteShader(fs);
    return p;
}

GLuint tree3d_prog(void)
{
    if (!g_treeProg && !g_treeProgTried) {
        g_treeProgTried = 1;
        g_treeProg = tree3d_link(TREE_FS, "tree");
        tfx_resolve(g_treeProg, g_treeLoc);
    }
    return g_treeProg;
}

GLuint tree3d_nrm_prog(void)
{
    if (!g_treeNrmProg && !g_treeNrmTried) {
        g_treeNrmTried = 1;
        g_treeNrmProg = tree3d_link(tree_nrm_fs().c_str(), "tree-normals");
        tfx_resolve(g_treeNrmProg, g_treeNrmLoc);
    }
    return g_treeNrmProg;
}

bool g_clumpWholeDrawn = false;
bool g_tree3dPassSet = false;

bool tree3d_gpu_ensure(const Tree3dModel& m)
{
    if (m.vbo) return true;
    if (!grass_buf_load() || m.pos.empty() || m.idx.empty()) return false;
    const size_t nv = m.pos.size() / 3;
    std::vector<TreeGpuVert> V(nv);
    for (size_t i = 0; i < nv; i++) {
        TreeGpuVert& v = V[i];
        for (int k = 0; k < 3; k++) { v.p[k] = m.pos[i*3+k]; v.n[k] = m.nrm[i*3+k]; }
        v.uv[0] = m.uv[i*2]; v.uv[1] = m.uv[i*2+1];
        for (int k = 0; k < 4; k++) v.c[k] = m.col[i*4+k];
        if (!m.skin.empty()) { v.sk[0] = m.skin[i*3]; v.sk[1] = m.skin[i*3+1]; v.sk[2] = m.skin[i*3+2]; }
        else v.sk[0] = v.sk[1] = v.sk[2] = 0;
        v.sk[3] = 0;
    }
    gr_glGenBuffers(1, &m.vbo);
    gr_glGenBuffers(1, &m.ibo);
    gr_glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)(V.size() * sizeof(TreeGpuVert)), &V[0], GL_STATIC_DRAW);
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
    gr_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (FxGLsizeiptr)(m.idx.size() * sizeof(unsigned int)),
                    &m.idx[0], GL_STATIC_DRAW);
    gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}

/* Hand the buffers back; the pack's own free drops the arrays. */
void tree3d_gpu_release(std::vector<Tree3dModel>& models)
{
    if (!g_grassBufReady) return;
    for (size_t i = 0; i < models.size(); i++) {
        if (models[i].vbo) gr_glDeleteBuffers(1, &models[i].vbo);
        if (models[i].ibo) gr_glDeleteBuffers(1, &models[i].ibo);
        models[i].vbo = models[i].ibo = 0;
    }
}

void tree3d_arrays_on(const Tree3dModel& m)
{
    if (tree3d_gpu_ensure(m)) {
        gr_glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
        gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
        const GLsizei st = (GLsizei)sizeof(TreeGpuVert);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_NORMAL_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3, GL_FLOAT, st, (const void*)offsetof(TreeGpuVert, p));
        glNormalPointer(GL_FLOAT, st, (const void*)offsetof(TreeGpuVert, n));
        glTexCoordPointer(2, GL_FLOAT, st, (const void*)offsetof(TreeGpuVert, uv));
        glColorPointer(4, GL_UNSIGNED_BYTE, st, (const void*)offsetof(TreeGpuVert, c));
        if (!m.skin.empty()) {
            glClientActiveTexture(GL_TEXTURE1);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(3, GL_SHORT, st, (const void*)offsetof(TreeGpuVert, sk));
            glClientActiveTexture(GL_TEXTURE0);
        }
        return;
    }
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, &m.pos[0]);
    glNormalPointer(GL_FLOAT, 0, &m.nrm[0]);
    glTexCoordPointer(2, GL_FLOAT, 0, &m.uv[0]);
    glColorPointer(4, GL_UNSIGNED_BYTE, 0, &m.col[0]);
    /* THE BONE PAIR RIDES ON TEXTURE UNIT ONE, as shorts. glTexCoordPointer rejects
       GL_UNSIGNED_BYTE with GL_INVALID_ENUM and says nothing about it, so a byte index
       would have arrived as a tree that never moved. The client unit is put back to
       zero before this returns: every other array in the program assumes it. */
    if (!m.skin.empty()) {
        glClientActiveTexture(GL_TEXTURE1);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(3, GL_SHORT, 0, &m.skin[0]);
        glClientActiveTexture(GL_TEXTURE0);
    }
}

void tree3d_arrays_off(void)
{
    if (g_grassBufReady) {
        gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
        gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    }
    glClientActiveTexture(GL_TEXTURE1);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTexture(GL_TEXTURE0);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

bool g_clumpTrees = true;

/* THE CHANGED PARTS OF A CRYSTAL BUFFER, sent to whatever GL_ARRAY_BUFFER is bound.
   `ranges` are vertex ranges [first, end) in any order, `stride` the bytes one vertex
   takes in that store and `base` the CPU copy it is sent from, which must be current,
   because a vertex that did not change can go up again beside one that did. Ranges
   closer together than a few kilobytes go up as one call, because
   re-sending a little that did not change costs less than another call. The number of
   calls is capped as well: measured through the GL driver, a buffer update costs about
   2 microseconds each at a few hundred a frame and several times that at a thousand,
   while one whole 17 MB store costs under 3 ms. Past the cap, the narrowest gaps left
   are closed until it is met, which sends far less than the whole span between the
   first change and the last. */
void tib3d_upload_ranges(std::vector<std::pair<size_t, size_t> >& ranges,
                                size_t stride, const unsigned char* base)
{
    if (ranges.empty())
        return;
    const size_t MERGE_BYTES = 6144;         /* 256 vertices of the main crystal store */
    const size_t MAX_CALLS   = 256;
    static std::vector<std::pair<size_t, size_t> > runs;
    static std::vector<size_t> gaps;
    std::sort(ranges.begin(), ranges.end());
    const size_t join = MERGE_BYTES / stride;
    runs.clear();
    for (size_t k = 0; k < ranges.size(); k++) {
        if (!runs.empty() && ranges[k].first <= runs.back().second + join) {
            if (ranges[k].second > runs.back().second) runs.back().second = ranges[k].second;
        } else runs.push_back(ranges[k]);
    }
    if (runs.size() > MAX_CALLS) {
        /* keep only the MAX_CALLS - 1 widest gaps as breaks (ties close too) */
        gaps.clear();
        for (size_t r = 1; r < runs.size(); r++)
            gaps.push_back(runs[r].first - runs[r - 1].second);
        const size_t nth = gaps.size() - MAX_CALLS;
        std::nth_element(gaps.begin(), gaps.begin() + nth, gaps.end());
        const size_t cut = gaps[nth];
        size_t w = 0;
        for (size_t r = 1; r < runs.size(); r++) {
            if (runs[r].first - runs[w].second <= cut) runs[w].second = runs[r].second;
            else runs[++w] = runs[r];
        }
        runs.resize(w + 1);
    }
    for (size_t r = 0; r < runs.size(); r++)
        gr_glBufferSubData(GL_ARRAY_BUFFER, (FxGLsizeiptr)(runs[r].first * stride),
                           (FxGLsizeiptr)((runs[r].second - runs[r].first) * stride),
                           base + runs[r].first * stride);
}

/* THE GROUND UNDER A MOUND, its colour: the drawn terrain set's average over the cell
   (PackCell::avg, the radar's own per-cell colour, measured from the drawn sheet at load),
   times its shroud: the albedo, as the ground's own texels are before the light pass. A lookup from
   cell to pack entry is built once per map. */
void tib3d_ground_rgb(int cx, int cy, float vis, unsigned char out[3])
{
    static std::vector<int> s_cellOf;
    static size_t s_cells = (size_t)-1;
    static int s_w = -1;
    if (s_cells != g_pack.cell.size() || s_w != g_gridW) {
        s_cells = g_pack.cell.size(); s_w = g_gridW;
        s_cellOf.assign((size_t)(g_gridW > 0 ? g_gridW : 1) * (g_gridH > 0 ? g_gridH : 1), -1);
        for (size_t i = 0; i < g_pack.cell.size(); i++) {
            const PackCell& pc = g_pack.cell[i];
            if (pc.x >= 0 && pc.y >= 0 && pc.x < g_gridW && pc.y < g_gridH)
                s_cellOf[(size_t)pc.y * g_gridW + pc.x] = (int)i;
        }
    }
    out[0] = 90; out[1] = 80; out[2] = 60;
    if (cx < 0 || cy < 0 || cx >= g_gridW || cy >= g_gridH) return;
    const int ci = s_cellOf[(size_t)cy * g_gridW + cx];
    if (ci < 0) return;
    const int ts = terrain_texset_drawn();
    const unsigned char* a = g_pack.cell[ci].avg[(ts >= 0 && ts < 4) ? ts : 0];
    /* the albedo, as the ground's (the light pass lights both alike), a little darker as
       the contact patch makes the ground right round the mound */
    const float k = vis * (0.5f + 0.5f * TIB3D_RINGS_CONTACT);
    for (int i = 0; i < 3; i++) {
        float f = a[i] * k;
        out[i] = (unsigned char)(f > 255.0f ? 255.0f : f);
    }
}

/* THE SKIRT'S FADE, a version 3 pack only: the clump batch drawn blended, its colour the
   sheet times the vertex shade as ever, its ALPHA the vertex colour's alone (the sheet's
   alpha is the glow mask, not a coverage), through GL_COMBINE; every vertex but a mound's
   skirt carries 255, so everything else draws exactly opaque. An alpha test drops what has
   faded out entirely, so an invisible skirt edge writes no depth. Tier 1: Glide's alpha
   combine takes the iterated (vertex) alpha the same way (docs/tier1-gap.md). */
void tib3d_skirt_begin(void)
{
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.02f);
}

void tib3d_flow_begin(void)
{
    const float t = engine_time() * (1.0f / 15.0f);
    glBindTexture(GL_TEXTURE_2D, g_tib3dFlowTex);
    glBlendFunc(GL_ONE, GL_ONE);
    /* ITS OWN BRIGHTNESS, not the glow pass's per-vertex colour: that carries tib3d_glow
       (0.375 shipped) times the pulse, which left the streaks too faint to see at the game
       camera. A hidden clump has no area in the batch, so the shroud still holds; each
       clump's phase is in its texture coordinates. */
    glDisableClientState(GL_COLOR_ARRAY);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glMatrixMode(GL_TEXTURE);
    glPushMatrix();
    glLoadIdentity();
    glTranslatef(0.0f, fmodf(t * TIB3D_RINGS_FLOW_SPEED, 1.0f), 0.0f);
    glScalef(TIB3D_RINGS_FLOW_U, TIB3D_RINGS_FLOW_V, 1.0f);
    glMatrixMode(GL_MODELVIEW);
}

void tib3d_flow_end(void)
{
    glMatrixMode(GL_TEXTURE);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glEnableClientState(GL_COLOR_ARRAY);
    glBindTexture(GL_TEXTURE_2D, g_tib3dTex);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
}

void (*g_tibGpuReset)(void)=NULL;

void draw_tiberium_solid(void)
{
    if (!g_fx.enabled || !g_fx.tib3d)        /* Enhanced only, and off is the console */
        return;
    if (!g_tib3dHave || g_tib.empty())
        return;
    fprof_mark("crystals: before");
    tib3d_ensure();
    fprof_mark("crystals: field merge");
    if (g_tib3dInst.empty())
        return;

    /* The sun the rest of the chain uses. Resolved here rather than read, because the
       only other caller is the post pass, which runs AFTER the world is drawn: reading
       it would light this pass by the previous frame's bearing for one frame after a
       dial moves. fx_sun_dir is arithmetic on two dials and touches no GL. */
    fx_sun_dir();
    const float lx = -g_fxSunDir[0], ly = -g_fxSunDir[1], lz = -g_fxSunDir[2];
    /* A floor under the lambert so a face turned away is dark rather than black. OURS,
       and the same shape as the ramp the model importer bakes for delivered art that
       arrives with no vertex colour of its own. Generous, because a crystal is not a
       matte surface and because the sheet under it is already dark: the first render
       used 0.34/0.66 over the ground shade whole, and a field came out as black
       clutter rather than as anything green. */
    const float FLOOR = 0.46f, RANGE = 0.54f;
    /* AND THE GROUND SHADE ONLY GETS A SHARE. The decal is part of the ground and takes
       the console's slope shade entire; a crystal stands out of it and catches the sky,
       so it keeps just over half its own brightness on the darkest slope. */
    const float GROUND_MIX = 0.45f;
    const float sink = g_fx.tib3d_sink;
    const bool  glow = (g_fx.tib3d_glow > 0.01f);
    /* THE FLOW (a version 3 pack): slow streams of light drifting up through the crystals,
       drawn on the crystals alone after the glow, with the glow's own per-clump pulse */
    const bool  flow = glow && g_tib3dRings && g_tib3dFlowTex;

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_tib3dTex);
    /* MODULATE is stated, not inherited: draw_terrain can leave a two-stage COMBINE
       env bound, and under that a per-vertex colour is not what this pass means. */
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDepthMask(GL_TRUE);          /* solid geometry, unlike the decal it stands on */
    /* NO ALPHA TEST. The sheet's alpha is the emissive mask, not a cutout: testing it
       would punch holes through every texel that does not glow. */
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    /* ---- BUILT ONCE, DRAWN FROM GPU MEMORY ---------------------------------------------
       Measured on SCG22EA zoomed out: 7 ms of a 36 ms frame, flat across a quarter of the
       pixels. Every frame this loop re-transformed and re-lit every visible crystal
       (about 770 clumps, over 100,000 vertices) on the CPU and handed them to the driver
       from ordinary memory, twice with the glow, and the driver copied it all again each
       time. Nearly none of it changes between frames. So the geometry and its sun shade
       now live in GPU buffers that are rebuilt only when their inputs move -- the field
       itself (tib3d_signature), a clump growing or being harvested, its cell's shade or
       shroud, the sun, the sink -- and only the glow, which pulses on the engine clock,
       is refreshed per frame, as one byte triple per vertex. The whole field is drawn
       rather than culled to the view: the GPU discards off-screen triangles for far less
       than the CPU spent deciding. */
    struct TibGpuVert { float p[3], uv[2]; unsigned char c[4]; };
    static GLuint s_vbo = 0, s_glow = 0, s_ibo = 0;
    static GLsizei s_nidx = 0;
    static std::vector<int> s_instFirst, s_instCount, s_instIdx;   /* vertex ranges */
    static std::vector<unsigned char> s_glowBytes;
    const bool gpu = grass_buf_load();
    /* ---- ONE SLOT PER CLUMP, FOR ITS WHOLE LIFE ------------------------------------------
       The buffers above were rebuilt whole whenever ANY clump's inputs moved. A clump
       grows in and is eaten away smoothly over tib3d_growtime seconds, so in a match with
       harvesters working some clump is always mid-animation, and the whole field was
       rebuilt, allocated and re-uploaded on nearly every frame. Measured in an 8-player
       skirmish zoomed out (SCM01EA, 3,458 clumps, about 700,000 vertices): 20 to 75 ms
       frames, and a mean of 15 to 19 ms for this pass alone while the harvesters worked.
       Now every clump owns a SLOT, a fixed range of the vertex buffer with its triangles
       in the index buffer, from the frame it appears until it is gone; then the slot is
       blanked and the next new clump of the same shape takes it. So the index buffer only
       ever grows, and each frame writes and uploads only the slots whose clump grew,
       shrank, changed shade or visibility, appeared or went. A blank slot, or a clump
       hidden or not yet grown, is one repeated point: no area, nothing drawn. The sun and
       the sink move every vertex, so a change to either rewrites them all, as before.
       On a fresh field the slots are in the clump list's order, so the picture is the old
       one exactly; later clumps land in freed slots, which changes only the order two
       crystals are drawn in, and crystals do not overlap. */
    struct TibSlot { int clump, first, count; unsigned long long key; int live, seen; };
    static std::vector<TibSlot> s_slot;
    static std::map<unsigned long long, int> s_slotOf;
    static std::vector<int> s_free[64];
    static std::vector<int> s_instSlot;
    static std::vector<TibGpuVert> s_V;
    static std::vector<unsigned int> s_I;
    /* THE CRYSTALS' OWN INDICES (a version 3 pack's flow pass): every slot holding a crystal
       clump adds its triangles here too, so the flow is drawn on the crystals alone */
    static std::vector<unsigned int> s_Icrys;
    static GLuint s_iboC = 0;
    static size_t s_haveIC = 0, s_capIC = 0;
    /* THE MOUNDS' GROUND BLEND (a version 3 pack): the mounds' own indices, and per vertex
       the colour of the ground the mound stands on with an alpha that is 1 at its foot and
       0 a third of the way up, drawn over the mounds after them (tib3d_ground_blend) */
    static std::vector<unsigned int> s_Imound;
    static GLuint s_iboM = 0, s_gndBuf = 0;
    static size_t s_haveIM = 0, s_capIM = 0;
    static std::vector<unsigned char> s_gndBytes;
    static std::vector<float> s_haveGrow, s_haveLit;
    static std::vector<unsigned char> s_haveShow;
    /* WHERE AND HOW BIG the slot's clump was when it was written: its placement, the
       crystal dials that scale and seat it (through in.scale and in.lift) and the ground
       under it. A size dial, a building pad or a new map changes these without changing
       the clump's identity, and the slot has to be rewritten when they do. */
    struct TibGeo { float x, z, scale, lift, cs, sn, ground; };
    static std::vector<TibGeo> s_haveGeo;
    static std::vector<int> s_dirty;                 /* slots rewritten this frame */
    static size_t s_capV = 0, s_capI = 0;            /* what the GPU buffers hold */
    static size_t s_haveI = 0;                       /* indices the GPU buffer has */
    /* THE GLOW each slot's vertices carry, in s_glowBytes and in the glow store alike, or
       -1 when unknown. The pulse is slow and lands on a byte, so from one frame to the
       next many clumps keep the same glow byte (measured in an 8-player skirmish at
       about 70 frames a second: over 40% of them), and only the ones that moved are
       written and sent. s_glowWhole is set when the glow store is allocated afresh and
       holds nothing yet, so the next glow frame sends it whole. */
    static std::vector<int> s_haveGlow;
    static bool s_glowWhole = true;
    static std::vector<std::pair<size_t, size_t> > s_ranges;
    static float s_haveSun[4] = { 0.0f, 0.0f, 0.0f, -1.0f };
    static int s_stamp = 0;
    s_stamp++;
    s_dirty.clear();
    /* a different clump table (a new pack) invalidates every slot */
    static size_t s_clumpTypes = 0;
    g_tibGpuReset=+[]() {
        GLuint names[]={s_vbo,s_glow,s_ibo,s_iboC,s_iboM,s_gndBuf};
        if (gr_glDeleteBuffers) for (GLuint name:names) if(name) gr_glDeleteBuffers(1,&name);
        s_vbo=s_glow=s_ibo=s_iboC=s_iboM=s_gndBuf=0; s_nidx=0;
        decltype(s_instFirst)().swap(s_instFirst);decltype(s_instCount)().swap(s_instCount);decltype(s_instIdx)().swap(s_instIdx);decltype(s_instSlot)().swap(s_instSlot);decltype(s_glowBytes)().swap(s_glowBytes);
        decltype(s_slot)().swap(s_slot);s_slotOf.clear();for(auto& f:s_free) std::vector<int>().swap(f); decltype(s_V)().swap(s_V);decltype(s_I)().swap(s_I);
        decltype(s_Icrys)().swap(s_Icrys);decltype(s_Imound)().swap(s_Imound);decltype(s_gndBytes)().swap(s_gndBytes);decltype(s_haveGrow)().swap(s_haveGrow);decltype(s_haveLit)().swap(s_haveLit);
        decltype(s_haveShow)().swap(s_haveShow);decltype(s_haveGeo)().swap(s_haveGeo);decltype(s_dirty)().swap(s_dirty);decltype(s_haveGlow)().swap(s_haveGlow);decltype(s_ranges)().swap(s_ranges);
        s_haveIC=s_capIC=s_haveIM=s_capIM=s_capV=s_capI=s_haveI=0;
        s_glowWhole=true; s_haveSun[0]=s_haveSun[1]=s_haveSun[2]=0; s_haveSun[3]=-1;
        s_stamp=0;s_clumpTypes=0;
    };
    if (s_clumpTypes != g_tib3dClump.size()) {
        s_clumpTypes = g_tib3dClump.size();
        s_slot.clear(); s_slotOf.clear(); s_V.clear(); s_I.clear(); s_Icrys.clear();
        s_haveIC = s_capIC = 0;
        s_Imound.clear(); s_haveIM = s_capIM = 0; s_gndBytes.clear();
        for (int k = 0; k < 64; k++) s_free[k].clear();
        s_haveGrow.clear(); s_haveLit.clear(); s_haveShow.clear(); s_haveGeo.clear();
        s_haveGlow.clear();
        s_capV = s_capI = s_haveI = 0;
    }
    /* every clump to its slot, taking a freed one or adding one */
    s_instSlot.assign(g_tib3dInst.size(), -1);
    for (size_t i = 0; i < g_tib3dInst.size(); i++) {
        const Tib3dInst& in = g_tib3dInst[i];
        const unsigned long long key = tib3d_key(in);
        std::map<unsigned long long, int>::iterator f = s_slotOf.find(key);
        int sl;
        if (f != s_slotOf.end()) sl = f->second;
        else {
            const int ct = in.clump & 63;
            if (!s_free[ct].empty()) { sl = s_free[ct].back(); s_free[ct].pop_back(); }
            else {
                const Tib3dClump& c = g_tib3dClump[in.clump];
                TibSlot ns;
                ns.clump = in.clump; ns.first = (int)s_V.size(); ns.count = (int)c.vert.size();
                ns.key = 0; ns.live = 0; ns.seen = 0;
                s_V.resize(s_V.size() + c.vert.size());
                for (size_t k = 0; k < c.idx.size(); k++)
                    s_I.push_back((unsigned int)ns.first + c.idx[k]);
                if (g_tib3dRings && c.stage > 0)
                    for (size_t k = 0; k < c.idx.size(); k++)
                        s_Icrys.push_back((unsigned int)ns.first + c.idx[k]);
                if (g_tib3dRings && c.stage == 0)
                    for (size_t k = 0; k < c.idx.size(); k++)
                        s_Imound.push_back((unsigned int)ns.first + c.idx[k]);
                sl = (int)s_slot.size();
                s_slot.push_back(ns);
                s_haveGrow.push_back(-1.0f); s_haveLit.push_back(-1.0f); s_haveShow.push_back(2);
                s_haveGeo.push_back(TibGeo());
                s_haveGlow.push_back(-1);
            }
            s_slot[sl].key = key; s_slot[sl].live = 1;
            s_slotOf[key] = sl;
            s_haveShow[sl] = 2;                      /* write it this frame */
        }
        s_slot[sl].seen = s_stamp;
        s_instSlot[i] = sl;
    }
    /* clumps that are gone give their slots back, blanked */
    for (size_t sl = 0; sl < s_slot.size(); sl++) {
        TibSlot& t = s_slot[sl];
        if (!t.live || t.seen == s_stamp) continue;
        t.live = 0;
        s_slotOf.erase(t.key);
        s_free[t.clump & 63].push_back((int)sl);
        TibGpuVert z;
        z.p[0] = z.p[1] = z.p[2] = 0.0f; z.uv[0] = z.uv[1] = 0.0f;
        z.c[0] = z.c[1] = z.c[2] = 0; z.c[3] = 255;
        for (int v = 0; v < t.count; v++) s_V[(size_t)t.first + v] = z;
        if (s_gndBytes.size() >= ((size_t)t.first + t.count) * 4)
            memset(&s_gndBytes[(size_t)t.first * 4], 0, (size_t)t.count * 4);
        s_haveShow[sl] = 0;
        s_dirty.push_back((int)sl);
    }
    s_nidx = (GLsizei)s_I.size();
    fprof_mark("crystals: layout");
    const bool allNew = s_haveSun[0] != lx || s_haveSun[1] != ly || s_haveSun[2] != lz
                        || s_haveSun[3] != sink;
    s_haveSun[0] = lx; s_haveSun[1] = ly; s_haveSun[2] = lz; s_haveSun[3] = sink;

    int drawn = 0;
    for (size_t i = 0; i < g_tib3dInst.size(); i++) {
        const Tib3dInst& in = g_tib3dInst[i];
        const int sl = s_instSlot[i];
        const bool show0 = cell_shown(in.cx, in.cy) && !shroud_cell_hidden(in.cx, in.cy);
        const float grow = show0 ? tib3d_growth(in) : 0.0f;
        const bool show = show0 && grow > 0.001f;
        const float vis = 0.25f * (shroud_corner_vis(in.cx,     in.cy) +
                                   shroud_corner_vis(in.cx + 1, in.cy) +
                                   shroud_corner_vis(in.cx,     in.cy + 1) +
                                   shroud_corner_vis(in.cx + 1, in.cy + 1));
        const float lit = ((1.0f - GROUND_MIX) + GROUND_MIX * terrain_shade(in.cx, in.cy)) * vis;
        if (show) drawn++;
        TibGeo geo;
        geo.x = in.x; geo.z = in.z; geo.scale = in.scale; geo.lift = in.lift;
        geo.cs = in.cs; geo.sn = in.sn; geo.ground = show ? terrain_y(in.x, in.z) : 0.0f;
        const TibGeo& had = s_haveGeo[sl];
        const bool sameGeo = had.x == geo.x && had.z == geo.z && had.scale == geo.scale
                             && had.lift == geo.lift && had.cs == geo.cs && had.sn == geo.sn
                             && had.ground == geo.ground;
        if (!allNew && s_haveShow[sl] == (show ? 1 : 0)
            && (!show || (s_haveGrow[sl] == grow && s_haveLit[sl] == lit && sameGeo)))
            continue;
        s_haveShow[sl] = show ? 1 : 0; s_haveGrow[sl] = grow; s_haveLit[sl] = lit;
        s_haveGeo[sl] = geo;
        const Tib3dClump& c = g_tib3dClump[in.clump];
        TibGpuVert* o = &s_V[(size_t)s_slot[sl].first];
        const size_t n = (size_t)s_slot[sl].count;
        if (!show) {
            /* one point, repeated: no area, no fragments */
            TibGpuVert z;
            z.p[0] = in.x; z.p[1] = 0.0f; z.p[2] = in.z;
            z.uv[0] = z.uv[1] = 0.0f; z.c[0] = z.c[1] = z.c[2] = 0; z.c[3] = 255;
            for (size_t v = 0; v < n; v++) o[v] = z;
            if (s_gndBytes.size() >= ((size_t)s_slot[sl].first + n) * 4)
                memset(&s_gndBytes[(size_t)s_slot[sl].first * 4], 0, n * 4);
        } else {
            const float gsc = in.scale * grow;
            /* the ground's colour under this mound: the drawn terrain set's average over
               its cell (the radar's own per-cell colour), lit as the ground there is lit */
            unsigned char gcol[3] = { 0, 0, 0 };
            if (g_tib3dRings && c.stage == 0) {
                if (s_gndBytes.size() < s_V.size() * 4) s_gndBytes.resize(s_V.size() * 4, 0);
                tib3d_ground_rgb(in.cx, in.cy, vis, gcol);
            }
            /* THE FLOW'S PHASE, per clump: a whole number added to v moves nothing in the
               sheet (it repeats), but the flow pass scales v by a fraction, so each clump's
               streaks run at their own phase and a field does not pulse in step */
            const float vphase = g_tib3dRings ? (float)(tib3d_hash(in.cx, in.cy, (unsigned)in.k + 0x51u) & 7u) : 0.0f;
            const float y0 = geo.ground + in.lift * grow
                             - c.height * gsc * sink;
            for (size_t v = 0; v < n; v++) {
                const Tib3dVert& sv = c.vert[v];
                const float px = sv.x * in.cs - sv.z * in.sn;
                const float pz = sv.x * in.sn + sv.z * in.cs;
                o[v].p[0] = in.x + px * gsc;
                o[v].p[1] = y0   + sv.y * gsc;
                o[v].p[2] = in.z + pz * gsc;
                o[v].uv[0] = sv.u; o[v].uv[1] = sv.v + vphase;
                const float nx = sv.nx * in.cs - sv.nz * in.sn;
                const float nz = sv.nx * in.sn + sv.nz * in.cs;
                float d = nx * lx + sv.ny * ly + nz * lz;
                if (d < 0.0f) d = 0.0f;
                /* a ring pack's mound: a higher floor, so a face turned from the sun (the
                   foot's lower band) is not drawn as a black trim, and its skirt FADES: the
                   vertex alpha runs from 0 at the outermost ring (on the ground) to 1 one
                   ring up, so the mound's edge dissolves into the terrain (the batch is
                   blended with its alpha taken from the vertex colour alone, below) */
                const bool mound = g_tib3dRings && c.stage == 0;
                /* a mound takes NO sun term of its own: its form light is painted, and the
                   light pass lights the ground it stands in; a lambert here darkened its
                   wall a second time (measured at the game camera: the wall's band went from
                   0.44 to 0.59 of the ground's brightness without it) */
                float sh = mound ? lit : lit * (FLOOR + RANGE * d);
                if (sh > 1.0f) sh = 1.0f;
                const unsigned char bb = (unsigned char)(sh * 255.0f + 0.5f);
                o[v].c[0] = o[v].c[1] = o[v].c[2] = bb; o[v].c[3] = 255;
                /* THE TEMPERATE MOUND: the soil painted for the desert reads as light brown
                   rings on the temperate theater's dark grass, so there a mound is drawn a
                   deeper, slightly less saturated brown (red down most); the desert takes
                   the paint exactly as approved */
                if (mound && tib3d_temperate()) {
                    o[v].c[0] = (unsigned char)(bb * TIB3D_TEMPERATE_R + 0.5f);
                    o[v].c[1] = (unsigned char)(bb * TIB3D_TEMPERATE_G + 0.5f);
                    o[v].c[2] = (unsigned char)(bb * TIB3D_TEMPERATE_B + 0.5f);
                }
                if (mound) {
                    float a = sv.y / (TIB3D_RINGS_SKIRT * c.height);
                    if (a > 1.0f) a = 1.0f;
                    if (a < 0.0f) a = 0.0f;
                    o[v].c[3] = (unsigned char)(a * 255.0f + 0.5f);
                    /* the ground creeping up the mound: full ground colour at the foot,
                       none from TIB3D_RINGS_GRADE of its height up, the edge made a little
                       irregular by a hash of the vertex; out on the skirt it fades with
                       the skirt, so it never draws a flat disc over the textured ground */
                    const unsigned hv = tib3d_hash((int)v, in.cx * 131 + in.cy, (unsigned)in.k);
                    const float edge = TIB3D_RINGS_GRADE * c.height
                                     * (0.80f + 0.40f * (float)(hv & 255) / 255.0f);
                    float gb = 1.0f - (sv.y - TIB3D_RINGS_SKIRT * c.height) / edge;
                    if (gb > 1.0f) gb = 1.0f;
                    if (gb < 0.0f) gb = 0.0f;
                    gb = gb * gb * (3.0f - 2.0f * gb);
                    unsigned char* gq = &s_gndBytes[((size_t)s_slot[sl].first + v) * 4];
                    gq[0] = gcol[0]; gq[1] = gcol[1]; gq[2] = gcol[2];
                    /* at most TIB3D_RINGS_GRADE_MAX, so the soil's grit shows through the
                       ground colour even at the foot and the band never reads as a flat ring */
                    gq[3] = (unsigned char)(gb * a * TIB3D_RINGS_GRADE_MAX * 255.0f + 0.5f);
                }
            }
        }
        s_dirty.push_back(sl);
    }
    /* legacy per-instance ranges, for the glow below */
    s_instFirst.assign(g_tib3dInst.size(), -1);
    s_instCount.assign(g_tib3dInst.size(), 0);
    for (size_t i = 0; i < g_tib3dInst.size(); i++) {
        const int sl = s_instSlot[i];
        if (s_haveShow[sl] != 1) continue;
        s_instFirst[i] = s_slot[sl].first;
        s_instCount[i] = s_slot[sl].count;
    }
    /* grown with the vertices; what it already holds is kept, because s_haveGlow says so */
    if (s_glowBytes.size() != s_V.size() * 4) s_glowBytes.resize(s_V.size() * 4, 0);
    if (gpu && !s_V.empty()) {
        if (!s_vbo) { gr_glGenBuffers(1, &s_vbo); gr_glGenBuffers(1, &s_glow); gr_glGenBuffers(1, &s_ibo); }
        if (s_I.size() > s_capI) {
            /* the index buffer only grows; room to spare so a few new slots do not
               re-upload it */
            s_capI = s_I.size() + s_I.size() / 4;
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ibo);
            gr_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (FxGLsizeiptr)(s_capI * sizeof(unsigned int)), NULL, GL_STATIC_DRAW);
            gr_glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, (FxGLsizeiptr)(s_I.size() * sizeof(unsigned int)), &s_I[0]);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            s_haveI = s_I.size();
        } else if (s_I.size() != s_haveI) {
            /* A slot's indices never change once it is laid, so the store only needs the
               new slots' tail. The whole store is about 7 MB on a big skirmish map, and
               it used to go up whole every time a clump appeared with no freed slot to
               take. */
            const size_t from = (s_I.size() > s_haveI) ? s_haveI : 0;
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ibo);
            gr_glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, (FxGLsizeiptr)(from * sizeof(unsigned int)),
                               (FxGLsizeiptr)((s_I.size() - from) * sizeof(unsigned int)), &s_I[from]);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            s_haveI = s_I.size();
        }
        /* the crystals' own index list, for the flow pass: it too only grows */
        if (!s_Icrys.empty() && s_Icrys.size() != s_haveIC) {
            if (!s_iboC) gr_glGenBuffers(1, &s_iboC);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_iboC);
            if (s_Icrys.size() > s_capIC) {
                s_capIC = s_Icrys.size() + s_Icrys.size() / 4;
                gr_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (FxGLsizeiptr)(s_capIC * sizeof(unsigned int)), NULL, GL_STATIC_DRAW);
                gr_glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, (FxGLsizeiptr)(s_Icrys.size() * sizeof(unsigned int)), &s_Icrys[0]);
            } else {
                const size_t from = (s_Icrys.size() > s_haveIC) ? s_haveIC : 0;
                gr_glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, (FxGLsizeiptr)(from * sizeof(unsigned int)),
                                   (FxGLsizeiptr)((s_Icrys.size() - from) * sizeof(unsigned int)), &s_Icrys[from]);
            }
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            s_haveIC = s_Icrys.size();
        }
        if (!s_Imound.empty() && s_Imound.size() != s_haveIM) {
            if (!s_iboM) gr_glGenBuffers(1, &s_iboM);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_iboM);
            s_capIM = s_Imound.size() + s_Imound.size() / 4;
            gr_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (FxGLsizeiptr)(s_capIM * sizeof(unsigned int)), NULL, GL_STATIC_DRAW);
            gr_glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, (FxGLsizeiptr)(s_Imound.size() * sizeof(unsigned int)), &s_Imound[0]);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            s_haveIM = s_Imound.size();
        }
        /* the ground blend's colours, whole whenever any slot moved: one byte quad a
           vertex, a fraction of the main store, and only on a frame something changed */
        if (g_tib3dRings && !s_gndBytes.empty() && (!s_dirty.empty() || s_V.size() > s_capV)) {
            if (s_gndBytes.size() < s_V.size() * 4) s_gndBytes.resize(s_V.size() * 4, 0);
            if (!s_gndBuf) gr_glGenBuffers(1, &s_gndBuf);
            gr_glBindBuffer(GL_ARRAY_BUFFER, s_gndBuf);
            gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)s_gndBytes.size(), &s_gndBytes[0], GL_DYNAMIC_DRAW);
            gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
        gr_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
        if (s_V.size() > s_capV) {
            s_capV = s_V.size() + s_V.size() / 4;
            gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)(s_capV * sizeof(TibGpuVert)), NULL, GL_DYNAMIC_DRAW);
            gr_glBufferSubData(GL_ARRAY_BUFFER, 0, (FxGLsizeiptr)(s_V.size() * sizeof(TibGpuVert)), &s_V[0]);
            gr_glBindBuffer(GL_ARRAY_BUFFER, s_glow);
            gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)(s_capV * 4), NULL, GL_STREAM_DRAW);
            s_glowWhole = true;
        } else if (!s_dirty.empty()) {
            /* the rewritten slots */
            s_ranges.clear();
            for (size_t k = 0; k < s_dirty.size(); k++) {
                const size_t lo = (size_t)s_slot[s_dirty[k]].first;
                s_ranges.push_back(std::make_pair(lo, lo + (size_t)s_slot[s_dirty[k]].count));
            }
            tib3d_upload_ranges(s_ranges, sizeof(TibGpuVert), (const unsigned char*)&s_V[0]);
        }
        gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    } else if (!gpu && (!s_dirty.empty() || g_tib3dPos.size() != s_V.size() * 3)) {
        /* no buffer objects: the old client-array path, from the slots, this frame */
        s_instIdx.assign(s_I.begin(), s_I.end());
        g_tib3dPos.clear(); g_tib3dUV.clear(); g_tib3dCol.clear();
        for (size_t v = 0; v < s_V.size(); v++) {
            g_tib3dPos.push_back(s_V[v].p[0]); g_tib3dPos.push_back(s_V[v].p[1]); g_tib3dPos.push_back(s_V[v].p[2]);
            g_tib3dUV.push_back(s_V[v].uv[0]); g_tib3dUV.push_back(s_V[v].uv[1]);
            g_tib3dCol.push_back(s_V[v].c[0]); g_tib3dCol.push_back(s_V[v].c[1]); g_tib3dCol.push_back(s_V[v].c[2]);
        }
    }

    fprof_mark("crystals: update");
    /* THE GLOW, per frame: the clump's pulse on the engine clock, taking the shroud but
       not the sun (a crystal's own light does not go out on the shaded side of a hill,
       and a crystal nobody has scouted must not shine through the black) */
    if (glow) {
        s_ranges.clear();
        for (size_t i = 0; i < g_tib3dInst.size(); i++) {
            if (i >= s_instFirst.size() || s_instFirst[i] < 0) continue;
            const Tib3dInst& in = g_tib3dInst[i];
            const float vis = 0.25f * (shroud_corner_vis(in.cx,     in.cy) +
                                       shroud_corner_vis(in.cx + 1, in.cy) +
                                       shroud_corner_vis(in.cx,     in.cy + 1) +
                                       shroud_corner_vis(in.cx + 1, in.cy + 1));
            float gv = g_fx.tib3d_glow * vis
                       * tib3d_pulse(tib3d_hash(in.cx, in.cy, (unsigned)in.k));
            if (gv > 1.0f) gv = 1.0f;
            const unsigned char gb = (unsigned char)(gv * 255.0f + 0.5f);
            const int sl = s_instSlot[i];
            if (s_haveGlow[sl] == (int)gb) continue;     /* already there, both copies */
            s_haveGlow[sl] = (int)gb;
            const unsigned char px[4] = { gb, gb, gb, 255 };
            const size_t first = (size_t)s_instFirst[i], n = (size_t)s_instCount[i];
            unsigned char* g = &s_glowBytes[first * 4];
            for (size_t v = 0; v < n; v++) memcpy(g + v * 4, px, 4);
            s_ranges.push_back(std::make_pair(first, first + n));
        }
        if (gpu && s_glow && !s_glowBytes.empty()) {
            /* Sent before either draw rather than between them: the first draw does not
               read this store, so the picture is the same and the update is not queued
               behind a draw. */
            gr_glBindBuffer(GL_ARRAY_BUFFER, s_glow);
            const char* orphan = getenv("OPENCNC3D_GLOW_ORPHAN");
            if ((!orphan || strcmp(orphan,"0")) && (s_glowWhole || !s_ranges.empty())) {
                /* Retire the previous frame's store before writing a changed pulse.
                   Upload the complete CPU mirror after orphaning: unchanged slots
                   are needed too, since the new allocation contains no old bytes. */
                gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)(s_capV * 4), NULL, GL_STREAM_DRAW);
                gr_glBufferSubData(GL_ARRAY_BUFFER, 0, (FxGLsizeiptr)s_glowBytes.size(), &s_glowBytes[0]);
            } else if (s_glowWhole)
                gr_glBufferSubData(GL_ARRAY_BUFFER, 0, (FxGLsizeiptr)s_glowBytes.size(), &s_glowBytes[0]);
            else
                tib3d_upload_ranges(s_ranges, 4, &s_glowBytes[0]);
            s_glowWhole = false;
            gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
        }
    }
    fprof_mark("crystals: glow");

    if (s_nidx > 0) {
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        if (gpu) {
            const GLsizei st = (GLsizei)sizeof(TibGpuVert);
            gr_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ibo);
            glVertexPointer(3, GL_FLOAT, st, (const void*)offsetof(TibGpuVert, p));
            glTexCoordPointer(2, GL_FLOAT, st, (const void*)offsetof(TibGpuVert, uv));
            glColorPointer(4, GL_UNSIGNED_BYTE, st, (const void*)offsetof(TibGpuVert, c));
            if (g_tib3dRings) tib3d_skirt_begin();
            glDrawElements(GL_TRIANGLES, s_nidx, GL_UNSIGNED_INT, (const void*)0);
            if (g_tib3dRings) tib3d_skirt_end();
            if (g_tib3dRings && s_iboM && s_haveIM && s_gndBuf) {
                /* the ground blend: the mounds again, untextured, in the ground's colour
                   at each vertex's alpha, over what was just drawn */
                glDisable(GL_TEXTURE_2D);
                gr_glBindBuffer(GL_ARRAY_BUFFER, s_gndBuf);
                glColorPointer(4, GL_UNSIGNED_BYTE, 0, (const void*)0);
                gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_iboM);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDepthMask(GL_FALSE);
                glDepthFunc(GL_LEQUAL);
                glDrawElements(GL_TRIANGLES, (GLsizei)s_haveIM, GL_UNSIGNED_INT, (const void*)0);
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
                glEnable(GL_TEXTURE_2D);
                gr_glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
                gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_ibo);
                glColorPointer(4, GL_UNSIGNED_BYTE, (GLsizei)sizeof(TibGpuVert), (const void*)offsetof(TibGpuVert, c));
            }
            if (glow) {
                gr_glBindBuffer(GL_ARRAY_BUFFER, s_glow);
                glColorPointer(4, GL_UNSIGNED_BYTE, 0, (const void*)0);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                glDepthMask(GL_FALSE);
                glDrawElements(GL_TRIANGLES, s_nidx, GL_UNSIGNED_INT, (const void*)0);
                if (flow && s_iboC && s_haveIC) {
                    tib3d_flow_begin();
                    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s_iboC);
                    glDrawElements(GL_TRIANGLES, (GLsizei)s_haveIC, GL_UNSIGNED_INT, (const void*)0);
                    tib3d_flow_end();
                }
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
            }
            gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
            gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        } else if (!g_tib3dPos.empty()) {
            glVertexPointer(3, GL_FLOAT, 0, &g_tib3dPos[0]);
            glTexCoordPointer(2, GL_FLOAT, 0, &g_tib3dUV[0]);
            glColorPointer(3, GL_UNSIGNED_BYTE, 0, &g_tib3dCol[0]);
            glDrawElements(GL_TRIANGLES, s_nidx, GL_UNSIGNED_INT, &s_instIdx[0]);
            if (glow) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE);
                glDepthMask(GL_FALSE);
                glColorPointer(4, GL_UNSIGNED_BYTE, 0, &s_glowBytes[0]);
                glDrawElements(GL_TRIANGLES, s_nidx, GL_UNSIGNED_INT, &s_instIdx[0]);
                if (flow && !s_Icrys.empty()) {
                    tib3d_flow_begin();
                    glDrawElements(GL_TRIANGLES, (GLsizei)s_Icrys.size(), GL_UNSIGNED_INT, &s_Icrys[0]);
                    tib3d_flow_end();
                }
                glDepthMask(GL_TRUE);
                glDisable(GL_BLEND);
            }
        }
    }

    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);   /* the shade was per vertex; leave white */
    glDisable(GL_TEXTURE_2D);

    static int announced = -1;
    if (announced != drawn / 64) {       /* only when it has moved by a batch's worth */
        announced = drawn / 64;
        fprintf(stderr, "tiberium: %d solid clumps drawn of %zu placed over %zu cells\n",
                drawn, g_tib3dInst.size(), g_tib.size());
    }
}

/* THE MARKS OUTSIDE THE PICTURE. Craters, scorch marks and aprons stay for a whole match,
   and each one was worked out and sent to the card every frame wherever the camera stood: a
   long match holds hundreds. Built from the matrices the pass is about to draw with, so it
   is right for whatever picture that is. A mark is a ball round its cell's middle. */
struct MarkCull {
    float pl[5][4];                     /* left, right, bottom, top, behind the eye */
    MarkCull()
    {
        float mv[16], pr[16], m[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, mv);
        glGetFloatv(GL_PROJECTION_MATRIX, pr);
        for (int c = 0; c < 4; c++)
            for (int r = 0; r < 4; r++) {
                m[c * 4 + r] = 0.0f;
                for (int k = 0; k < 4; k++) m[c * 4 + r] += pr[k * 4 + r] * mv[c * 4 + k];
            }
        for (int c = 0; c < 4; c++) {
            pl[0][c] = m[c * 4 + 3] + m[c * 4];
            pl[1][c] = m[c * 4 + 3] - m[c * 4];
            pl[2][c] = m[c * 4 + 3] + m[c * 4 + 1];
            pl[3][c] = m[c * 4 + 3] - m[c * 4 + 1];
            pl[4][c] = m[c * 4 + 3] + m[c * 4 + 2];
        }
        for (int i = 0; i < 5; i++) {
            const float l = sqrtf(pl[i][0] * pl[i][0] + pl[i][1] * pl[i][1] + pl[i][2] * pl[i][2]);
            if (l > 1e-12f) for (int c = 0; c < 4; c++) pl[i][c] /= l;
        }
    }
    /* reach: how many cells past its own the mark is painted */
    bool out(int cx, int cy, float reach) const
    {
        const float x = (float)cx + 0.5f, z = (float)cy + 0.5f;
        const float y0 = terrain_cell_corner_y(cx, cy, cx, cy), y1 = terrain_cell_corner_y(cx, cy, cx + 1, cy + 1);
        const float y = 0.5f * (y0 + y1);
        /* the ground it lies on can stand higher or lower than its own middle */
        const float r = 0.75f + 1.5f * reach + fabsf(y1 - y0) + 1.0f;
        for (int i = 0; i < 5; i++)
            if (pl[i][0] * x + pl[i][1] * y + pl[i][2] * z + pl[i][3] < -r) return true;
        return false;
    }
};
static int g_markCullOff = -1;          /* OPENCNC3D_MARKCULL=0 draws them all, the A/B */
static bool mark_cull_on(void)
{
    if (g_markCullOff < 0) {
        const char* e = getenv("OPENCNC3D_MARKCULL");
        g_markCullOff = (e && !atoi(e)) ? 1 : 0;
    }
    return !g_markCullOff;
}

/* THE REMASTERED BUILDING APRONS, Enhanced only (bibenh_mod.h): every apron cell on the
   same four terrain corners and the same SW-NE split draw_smudges uses, with the same
   polygon offset in place of a lift, three times over. First the COVER pass: the painted
   dirt alpha-blended at the cover dial, lit by the ground's own corner shade and shroud
   as the cartridge's apron is. Then the MULTIPLY, twice, a doubled multiply each time
   (dst * src * 2, texel 128 neutral), dst * (2 src)^2 in all, with a white vertex
   colour: its destination is the lit ground and already carries the light.
   UNDER TIER 2 the same cells are drawn ONCE, through BIBENH_FS, which reads the ground
   under each pixel so the multiply cannot tint a road pink (bibenh_mod.h); the passes
   are Tier 1's answer and the fallback. */
void bibenh_cells(const std::vector<SmudgeCell>& cells, const MarkCull* cull, int b, bool shaded, float du, float dv, int wc, int hc)
{
    for (size_t i = 0; i < cells.size(); i++) {
        const SmudgeCell& sc = cells[i];
        /* SmudgeType BIB1..3 are 12..14, and BIB1 is the 4-wide one */
        if ((int)sc.type != 12 + b || !cell_shown(sc.x, sc.y) || (cull && cull->out(sc.x, sc.y, 0.0f)))
            continue;
        const int frame = (int)sc.data;
        const int col = frame % wc, row = frame / wc;
        if (row >= hc)
            continue;
        const float u0 = col * du, u1 = (col + 1) * du;
        const float v0 = row * dv, v1 = (row + 1) * dv;
        const float x = (float)sc.x, z = (float)sc.y;
        const float y00 = terrain_cell_corner_y(sc.x,sc.y,sc.x, sc.y);
        const float y10 = terrain_cell_corner_y(sc.x,sc.y,sc.x + 1, sc.y);
        const float y11 = terrain_cell_corner_y(sc.x,sc.y,sc.x + 1, sc.y + 1);
        const float y01 = terrain_cell_corner_y(sc.x,sc.y,sc.x, sc.y + 1);
        float s00 = 1.0f, s10 = 1.0f, s11 = 1.0f, s01 = 1.0f;
        if (shaded) {
            s00 = terrain_shade(sc.x,     sc.y)     * shroud_corner_vis(sc.x,     sc.y);
            s10 = terrain_shade(sc.x + 1, sc.y)     * shroud_corner_vis(sc.x + 1, sc.y);
            s11 = terrain_shade(sc.x + 1, sc.y + 1) * shroud_corner_vis(sc.x + 1, sc.y + 1);
            s01 = terrain_shade(sc.x,     sc.y + 1) * shroud_corner_vis(sc.x,     sc.y + 1);
        }
        /* NW, SW, NE */
        glColor3f(s00, s00, s00); glTexCoord2f(u0, v0); glVertex3f(x,        y00, z);
        glColor3f(s01, s01, s01); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
        glColor3f(s10, s10, s10); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
        /* NE, SW, SE */
        glColor3f(s10, s10, s10); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
        glColor3f(s01, s01, s01); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
        glColor3f(s11, s11, s11); glTexCoord2f(u1, v1); glVertex3f(x + 1.0f, y11, z + 1.0f);
    }
}

/* The window rectangle the visible apron cells cover, from the very matrices they are
   drawn with, padded by two pixels and clipped to the viewport; false when none is on
   screen. A cell wholly behind the eye is not on screen; one that straddles the eye's
   plane gives the whole viewport rather than a wrong box. */
bool bibenh_rect(const std::vector<SmudgeCell>& cells, const GLint vp[4], int r[4])
{
    float mv[16], pr[16];
    glGetFloatv(GL_MODELVIEW_MATRIX, mv);
    glGetFloatv(GL_PROJECTION_MATRIX, pr);
    float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
    bool any = false, whole = false;
    for (size_t i = 0; i < cells.size() && !whole; i++) {
        const SmudgeCell& sc = cells[i];
        if ((int)sc.type < 12 || (int)sc.type > 14 || !cell_shown(sc.x, sc.y))
            continue;
        float sx[4], sy[4];
        int behind = 0;
        for (int c = 0; c < 4; c++) {
            const int cx = sc.x + (c & 1), cz = sc.y + (c >> 1);
            const float p[4] = { (float)cx, terrain_cell_corner_y(sc.x,sc.y,cx,cz), (float)cz, 1.0f };
            float e[4], q[4];
            for (int k = 0; k < 4; k++)
                e[k] = mv[k] * p[0] + mv[4 + k] * p[1] + mv[8 + k] * p[2] + mv[12 + k] * p[3];
            for (int k = 0; k < 4; k++)
                q[k] = pr[k] * e[0] + pr[4 + k] * e[1] + pr[8 + k] * e[2] + pr[12 + k] * e[3];
            if (q[3] <= 1e-6f) { behind++; continue; }
            sx[c] = (float)vp[0] + (q[0] / q[3] * 0.5f + 0.5f) * (float)vp[2];
            sy[c] = (float)vp[1] + (q[1] / q[3] * 0.5f + 0.5f) * (float)vp[3];
        }
        if (behind == 4) continue;
        if (behind > 0) { whole = true; break; }
        for (int c = 0; c < 4; c++) {
            if (sx[c] < x0) x0 = sx[c];
            if (sx[c] > x1) x1 = sx[c];
            if (sy[c] < y0) y0 = sy[c];
            if (sy[c] > y1) y1 = sy[c];
        }
        any = true;
    }
    if (whole) {
        r[0] = vp[0]; r[1] = vp[1]; r[2] = vp[2]; r[3] = vp[3];
        return true;
    }
    if (!any) return false;
    int ax = (int)floorf(x0) - 2, ay = (int)floorf(y0) - 2;
    int bx = (int)ceilf(x1) + 2, by = (int)ceilf(y1) + 2;
    if (ax < vp[0]) ax = vp[0];
    if (ay < vp[1]) ay = vp[1];
    if (bx > vp[0] + vp[2]) bx = vp[0] + vp[2];
    if (by > vp[1] + vp[3]) by = vp[1] + vp[3];
    if (bx <= ax || by <= ay) return false;
    r[0] = ax; r[1] = ay; r[2] = bx - ax; r[3] = by - ay;
    return true;
}

void draw_bibenh(const BibEnhTheater* be, const std::vector<SmudgeCell>& cells,
                        bool painted)
{
    const MarkCull markCull;
    const MarkCull* const cull = mark_cull_on() ? &markCull : NULL;
    if (g_fx.bib_enh_strength <= 0.0f) return;
    /* Temperate aprons retain the substrate and honour the saved cover dial,
       as the accepted RA grass reference does. Only explicitly painted looks
       (RA snow) bypass the calibrated ground-preserving shader. */
    bibenh_build(g_fx.bib_enh_strength, painted ? 1.0f : g_fx.bib_enh_cover);

    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    int rect[4] = {0, 0, 0, 0};
    const bool onScreen = bibenh_rect(cells, vp, rect);
    int ncells = 0;
    for (size_t i = 0; i < cells.size(); i++)
        if ((int)cells[i].type >= 12 && (int)cells[i].type <= 14 && cell_shown(cells[i].x, cells[i].y))
            ncells++;
    /* TIER 2 reads the ground (bibenh_mod.h). Painted aprons have no K to correct, a
       version 3 pack has no calibration ground, and `bibhue 0` asks for the passes. */
    const GLuint prog = (g_beHue && !painted && be->hasGround && onScreen) ? bibenh_prog() : 0;
    g_beStat.path = onScreen ? (prog ? 2 : 1) : 0;
    g_beStat.cells = ncells;
    g_beStat.theater = (int)be->theaterId;
    g_beStat.hue = prog ? 1 : 0;
    memcpy(g_beStat.rect, rect, sizeof rect);
    std::vector<float> before;
    const bool probe = g_beStat.armed && onScreen;
    if (probe) bibenh_probe(rect, before);

    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);
    glDepthMask(GL_FALSE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    if (prog) {
        /* One pass, written whole: the shader has already composed the cover and the
           multiply over the ground it read. The scene's alpha is left as the ground
           had it. */
        glActiveTexture(GL_TEXTURE0);
        bibenh_grab(vp, rect, (g_fxActive && g_fxScene.hdr) ? 1 : 0);
        glDisable(GL_BLEND);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
        fx_glUseProgram(prog);
        fx_set1i(prog, "uCover", 0);
        fx_set1i(prog, "uMult", 1);
        fx_set1i(prog, "uScene", 2);
        const float vpf[4] = { (float)vp[0], (float)vp[1], (float)vp[2], (float)vp[3] };
        fx_set4fv(prog, "uVp", 1, vpf);
        fx_set3f(prog, "uGround", be->ground[0], be->ground[1], be->ground[2]);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, g_beScene);
        for (int b = 0; b < 3; b++) {
            const BibEnhApron& A = be->ap[b];
            const float ld = 0.299f * A.mean[0] + 0.587f * A.mean[1] + 0.114f * A.mean[2];
            const float il = ld > 1e-4f ? 1.0f / ld : 1.0f;
            fx_set3f(prog, "uDirt", A.mean[0] * il, A.mean[1] * il, A.mean[2] * il);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, A.mult);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, A.cover);
            glBegin(GL_TRIANGLES);
            bibenh_cells(cells, cull, b, true, (float)g_beCell / (float)A.texw,
                         (float)g_beCell / (float)A.texh, A.wcells, A.hcells);
            glEnd();
        }
        fx_glUseProgram(0);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glEnable(GL_BLEND);
    } else {
    for (int pass = 0; pass < 3; pass++) {
        const bool cover = (pass == 0);
        if (cover && !painted && g_fx.bib_enh_cover <= 0.0f)
            continue;
        if (cover) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        else       glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
        for (int b = 0; b < 3; b++) {
            const BibEnhApron& A = be->ap[b];
            glBindTexture(GL_TEXTURE_2D, cover ? A.cover : A.mult);
            glBegin(GL_TRIANGLES);
            bibenh_cells(cells, cull, b, cover, (float)g_beCell / (float)A.texw,
                         (float)g_beCell / (float)A.texh, A.wcells, A.hcells);
            glEnd();
        }
    }
    }
    if (probe) {
        std::vector<float> after;
        bibenh_probe(rect, after);
        int n = 0, pink = 0;
        double sg[3] = {0, 0, 0}, so[3] = {0, 0, 0};
        for (size_t k = 0; k + 2 < after.size(); k += 3) {
            const double d = fabs(after[k] - before[k]) + fabs(after[k + 1] - before[k + 1])
                           + fabs(after[k + 2] - before[k + 2]);
            if (d * 255.0 <= 24.0) continue;
            n++;
            for (int c = 0; c < 3; c++) { sg[c] += before[k + c]; so[c] += after[k + c]; }
            pink += bibenh_pink(after[k], after[k + 1], after[k + 2]);
        }
        g_beStat.probed = 1;
        g_beStat.px = n;
        g_beStat.pink = pink;
        for (int c = 0; c < 3; c++) {
            g_beStat.ground[c] = n ? sg[c] / n : 0.0;
            g_beStat.out[c] = n ? so[c] / n : 0.0;
        }
        g_beStat.armed = 0;
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDepthMask(GL_TRUE);
    glPolygonOffset(0.0f, 0.0f);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
}

/* The console's priority for a crater or scorch (ROM 0x35E5C): an overlay on the same cell,
   tiberium or a wall, beats it, and it is not drawn. */
bool smudge_cell_covered(const SmudgeCell& sc)
{
    static std::vector<unsigned char> covered;
    static unsigned serial=~0u, gen=~0u;
    const size_t n=(size_t)g_gridW*(size_t)g_gridH;
    if (serial!=g_drawFrameSerial || gen!=g_groundGen || covered.size()!=n) {
        covered.assign(n,0); serial=g_drawFrameSerial; gen=g_groundGen;
        for (const auto& t:g_tib)
            if ((int)t.x>=0 && (int)t.y>=0 && (int)t.x<g_gridW && (int)t.y<g_gridH)
                covered[(size_t)t.y*g_gridW+t.x]=1;
        for (const auto& w:g_walls)
            if ((int)w.x>=0 && (int)w.y>=0 && (int)w.x<g_gridW && (int)w.y<g_gridH)
                covered[(size_t)w.y*g_gridW+w.x]=1;
    }
    if ((int)sc.x>=0 && (int)sc.y>=0 && (int)sc.x<g_gridW && (int)sc.y<g_gridH)
        return covered[(size_t)sc.y*g_gridW+sc.x]!=0;
    /* Preserve out-of-grid answers for malformed/debug cells. */
    for (const auto& t:g_tib) if (t.x==sc.x && t.y==sc.y) return true;
    for (const auto& w:g_walls) if (w.x==sc.x && w.y==sc.y) return true;
    return false;
}

/* One cell of the ground, on its own four corners and the ground's SW-NE split, carrying
   the texture rectangle u0..u1 x v0..v1 and one grey per corner. */
void decalenh_cell(int cx, int cy, float u0, float v0, float u1, float v1,
                          float s00, float s10, float s11, float s01)
{
    const float x = (float)cx, z = (float)cy;
    const float y00 = terrain_cell_corner_y(cx,cy,cx, cy);
    const float y10 = terrain_cell_corner_y(cx,cy,cx + 1, cy);
    const float y11 = terrain_cell_corner_y(cx,cy,cx + 1, cy + 1);
    const float y01 = terrain_cell_corner_y(cx,cy,cx, cy + 1);
    /* NW, SW, NE then NE, SW, SE, as draw_smudges explains */
    glColor4f(s00, s00, s00, 1.0f); glTexCoord2f(u0, v0); glVertex3f(x,        y00, z);
    glColor4f(s01, s01, s01, 1.0f); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
    glColor4f(s10, s10, s10, 1.0f); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
    glColor4f(s10, s10, s10, 1.0f); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
    glColor4f(s01, s01, s01, 1.0f); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
    glColor4f(s11, s11, s11, 1.0f); glTexCoord2f(u1, v1); glVertex3f(x + 1.0f, y11, z + 1.0f);
}

/* THE REMASTERED CRATERS AND SCORCH MARKS (decalenh_mod.h), in its two layers: the cells
   draw_smudges handed over, on the same corners, split and polygon offset as its own pass.
   Red Alert in 3D hands over its own cells (ra3d_sprites_mod.h), read from the engine's map
   rather than from g_smudges, and on its snow asks for the burn on snow (snow, the grey
   char decalenh_snow_soot makes from the temperate set).

   THE SOOT FIRST, a doubled multiply: the ground already in the frame times twice the burn's
   texel, over the 3 x 3 cells round the decal's cell, each on its own corners so the burn
   follows the hills and spreads past its cell with nothing cut off at a cell's edge.
   Mid-grey leaves the ground as it is, so no light term goes in: the ground under it already
   carries its shade and its shroud, and the multiply keeps them. Two burns that overlap
   darken each other, as burns do.

   THEN THE BODY, a crater's soil, over that on its own cell: lit by the ground's own corner
   shade times the shroud like the cartridge's decal, and blended through its faded edge from
   a premultiplied, mipmapped texture. */
void draw_decalenh(const DecalEnhTheater* de, const std::vector<SmudgeCell>& cells,
                          bool snow, bool cover)
{
    /* (cover: the console's priority, a wall or tiberium on the cell beats the mark,
       smudge_cell_covered. Red Alert draws its smudge under the overlay on the same cell,
       cell.cpp, so its cells come without it.) */
    const int slot = g_deCell + 2 * g_deGutter;
    const int sslot = g_deSootCell * g_deSootSpan + 2 * g_deSootGutter;
    const int half = g_deSootSpan / 2;
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);
    glDepthMask(GL_FALSE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_BLEND);
    const MarkCull cull;
    const bool culls = mark_cull_on();

    glBindTexture(GL_TEXTURE_2D, (snow && de->sootSnow) ? de->sootSnow : de->soot);
    glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < cells.size(); i++) {
        const SmudgeCell& sc = cells[i];
        if (!decalenh_has(de, sc.type, sc.data) || !(de->layers[sc.type] & DECALENH_SOOT)
            || !cell_shown(sc.x, sc.y) || (culls && cull.out(sc.x, sc.y, (float)half))
            || (cover && smudge_cell_covered(sc)))
            continue;
        g_deStat.cells++;
        const float sx = (float)(sc.data * sslot + g_deSootGutter);
        const float sy = (float)(sc.type * sslot + g_deSootGutter);
        for (int dy = -half; dy <= half; dy++)
            for (int dx = -half; dx <= half; dx++) {
                if (!cell_shown(sc.x + dx, sc.y + dy))
                    continue;
                const float u0 = (sx + (dx + half) * g_deSootCell) / (float)de->sootw;
                const float v0 = (sy + (dy + half) * g_deSootCell) / (float)de->sooth;
                const float u1 = u0 + (float)g_deSootCell / (float)de->sootw;
                const float v1 = v0 + (float)g_deSootCell / (float)de->sooth;
                decalenh_cell(sc.x + dx, sc.y + dy, u0, v0, u1, v1, 1.0f, 1.0f, 1.0f, 1.0f);
            }
    }
    glEnd();

    glBindTexture(GL_TEXTURE_2D, de->tex);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.004f);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < cells.size(); i++) {
        const SmudgeCell& sc = cells[i];
        if (!decalenh_has(de, sc.type, sc.data) || !(de->layers[sc.type] & DECALENH_BODY)
            || !cell_shown(sc.x, sc.y) || (culls && cull.out(sc.x, sc.y, 0.0f))
            || (cover && smudge_cell_covered(sc)))
            continue;
        if (!(de->layers[sc.type] & DECALENH_SOOT))
            g_deStat.cells++;
        /* The frame's 144-texel cell inside its slot; the gutter round it stays unread. */
        const float u0 = (float)(sc.data * slot + g_deGutter) / (float)de->texw;
        const float u1 = (float)(sc.data * slot + g_deGutter + g_deCell) / (float)de->texw;
        const float v0 = (float)(sc.type * slot + g_deGutter) / (float)de->texh;
        const float v1 = (float)(sc.type * slot + g_deGutter + g_deCell) / (float)de->texh;
        decalenh_cell(sc.x, sc.y, u0, v0, u1, v1,
                      terrain_shade(sc.x,     sc.y)     * shroud_corner_vis(sc.x,     sc.y),
                      terrain_shade(sc.x + 1, sc.y)     * shroud_corner_vis(sc.x + 1, sc.y),
                      terrain_shade(sc.x + 1, sc.y + 1) * shroud_corner_vis(sc.x + 1, sc.y + 1),
                      terrain_shade(sc.x,     sc.y + 1) * shroud_corner_vis(sc.x,     sc.y + 1));
    }
    glEnd();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDepthMask(GL_TRUE);
    glPolygonOffset(0.0f, 0.0f);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_ALPHA_TEST);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    if (g_deStat.cells)
        g_deStat.path = 1;
}

/* The cartridge's scorch marks, craters and building aprons: one textured quad per
   SMUDGE| cell, on that cell's OWN four terrain corners so it follows the hills
   exactly. Everything here is read out of the ROM rather than chosen; see the header
   comment in smudge_mod.h for the citations.

   ONE DECAL PER CELL, with the console's own priority (ROM 0x35E5C): a BIB apron beats
   everything, then an overlay -- tiberium or a wall -- beats a crater or a scorch. The
   DOS original drew the smudge AND the overlay on the same cell (cell.cpp:1017-1033);
   following the console here is a decode, not a preference, and it is why a scorch
   under a tiberium field disappears rather than showing through.

   DEPTH IS A DECAL, NOT A LIFT. The console's rendermode is ZMODE_DEC, so it shares the
   ground's exact vertices and lets the hardware resolve the tie. glPolygonOffset is
   GL's version of that. The tiberium pass above still uses a +0.010 y lift, which is
   OURS and predates this; the two do not fight because a tiberium cell suppresses the
   smudge anyway. */
void draw_smudges(void)
{
    g_beStat.path = 0;        /* `bibdump` reports this frame's aprons, or none */
    g_beStat.cells = 0;
    g_deStat.path = 0;        /* `decaldump` likewise for the craters and scorch marks */
    g_deStat.cells = 0;
    if (!g_smOn || !g_smHave || g_smudges.empty())
        return;
    const SmudgeSet* set = smudge_set_for(g_theater);
    if (!set) {
        static bool said = false;
        if (!said) {
            said = true;
            fprintf(stderr, "smudges: theater %d has no smudge art in the cartridge, "
                            "so none is drawn (it ships TEMPERATE and DESERT only)\n",
                    g_theater);
        }
        return;
    }

    /* THE REMASTERED APRONS (bibenh_mod.h): under Enhanced, with the dial on and the
       pack loaded, the three aprons leave this pass and are multiplied into the ground
       by draw_bibenh after it. */
    const BibEnhTheater* be = (g_beOn && g_beHave && g_fx.enabled && g_fx.bib_enh)
                        ? bibenh_set_for(g_theater) : NULL;
    /* THE REMASTERED CRATERS AND SCORCH MARKS (decalenh_mod.h), likewise: under Enhanced,
       with the dial on, every one the pack has art for leaves this pass for draw_decalenh. */
    const DecalEnhTheater* de = (g_deOn && g_deHave && g_fx.enabled && g_fx.decal_enh)
                          ? decalenh_set_for(g_theater) : NULL;

    /* THE SOFT EDGE, if asked for. See smudge_feather: the alpha is blurred per FRAME at
       load and re-uploaded when the dial moves, so this is a state change and nothing
       per-pixel of ours. */
    smudge_apply_soft(g_smSoftLive);

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, set->tex);
    /* The cartridge sets G_AC_NONE and composites under FORCE_BL, i.e. it BLENDS. The
       alpha in all thirty art files is a strict 1-bit key (bake_smudges.py asserts it and
       refuses to bake anything else), so a 0.5 alpha test was exactly equivalent and cost
       Tier 1 nothing.

       It stops being equivalent the moment the alpha is no longer 1-bit. With softening on
       we do what the console's own render mode says and BLEND, keeping a floor-level alpha
       test so fully transparent texels still cost nothing. Both paths are one state change
       and both are native on the Voodoo 2. */
    if (g_smSoftLive > 0.0f) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.02f);
    } else {
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
    }
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);
    glDepthMask(GL_FALSE);
    /* THE DECAL CARRIES THE GROUND'S OWN LIGHT. smudge_mod.h records the console's
       combiner (0xFC15FE2B/0xFFFFF3F9) as "texel * the terrain's own per-corner shade,
       no CM tint", and the shade comes from the same terrain_shade() grid draw_terrain
       samples, at the same four corners, so the two cannot drift. Until this line the
       pass emitted a flat white primary colour and no per-vertex colour at all, which
       left every bib, scorch and crater at full texel brightness over ground lit to
       160/255 -- a decal about 1.6x brighter than the cell it lies on, on every map and
       every cell, which is what reads as the apron not belonging to the ground.

       The CM tint is deliberately NOT applied: the terrain's second combiner stage
       subtracts it from the texel, and the smudge combiner has no such stage. The
       modulate is stated here rather than inherited, because with a white primary
       colour REPLACE and MODULATE were indistinguishable and this pass is no longer
       immune to whatever env the previous pass left bound. */
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    const MarkCull cull;
    const bool culls = mark_cull_on();
    glBegin(GL_TRIANGLES);   /* the ground's own split; see the vertex block below */
    for (size_t i = 0; i < g_smudges.size(); i++) {
        const SmudgeCell& sc = g_smudges[i];
        if (!cell_shown(sc.x, sc.y) || (culls && cull.out(sc.x, sc.y, 0.0f)))
            continue;

        const bool isBib = (sc.type >= 12);
        if (isBib && be)
            continue;   /* drawn by draw_bibenh below, in the remastered art */
        if (!isBib && decalenh_has(de, sc.type, sc.data))
            continue;   /* drawn by draw_decalenh below, in the remastered art */
        if (!isBib && smudge_cell_covered(sc))
            continue;

        /* The engine enumerates CRATER1..6, SCORCH1..6, BIB1..3; the cartridge's
           terrain loader reads the bibs into slots 1..3 first. */
        const int art = (sc.type <= 11) ? (int)sc.type + 4 : (int)sc.type - 11;
        const int row = art - 1;
        if (row < 0 || row >= g_smTypes)
            continue;
        int frame = (int)sc.data;
        if (frame >= set->nframes[row])
            continue;   /* ROM 0x197374: the console skips a frame past the strip */

        /* The frame inside its slot; the gutter round it (smudge_gutter) is only ever
           reached by the bilinear filter, never addressed. */
        const float u0 = (float)(frame * set->slotW + set->gut) / (float)set->texw;
        const float u1 = (float)(frame * set->slotW + set->gut + g_smFW) / (float)set->texw;
        const float v0 = (float)(row * set->slotH + set->gut) / (float)set->texh;
        const float v1 = (float)(row * set->slotH + set->gut + g_smFH) / (float)set->texh;
        const float x = (float)sc.x, z = (float)sc.y;
        const float y00 = terrain_cell_corner_y(sc.x,sc.y,sc.x, sc.y);
        const float y10 = terrain_cell_corner_y(sc.x,sc.y,sc.x + 1, sc.y);
        const float y11 = terrain_cell_corner_y(sc.x,sc.y,sc.x + 1, sc.y + 1);
        const float y01 = terrain_cell_corner_y(sc.x,sc.y,sc.x, sc.y + 1);
        /* The whole vertex colour draw_terrain sends for this cell, Gouraud across the
           decal exactly as it is across the ground under it: the console's per-corner
           shade TIMES the shroud byte at the same corner.

           The shroud factor is not optional here. Terrain light and shroud arrived as
           two separate changes, and for a while the decal pass carried the first and
           not the second. On a cell in the reveal feather that left the apron reaching
           the framebuffer at the blanket's translucency alone while the ground beside
           it was dimmed twice, once in its own vertex colour and once by the blanket on
           top, so the decal read several times brighter than its own cell and drew a
           lit outline along the shroud edge. Whatever draw_terrain multiplies into the
           ground has to be multiplied into the decal, or the decal stops belonging to
           it.

           The shade is the console's; the shroud byte is OURS, on the same footing as
           the one the sea takes. The cartridge has no separate blanket layer, so "a
           decal is as dark as the ground it lies on" is a consistency law inside this
           renderer rather than a combiner read out of the ROM. */
        const float s00 = terrain_shade(sc.x,     sc.y)     * shroud_corner_vis(sc.x,     sc.y);
        const float s10 = terrain_shade(sc.x + 1, sc.y)     * shroud_corner_vis(sc.x + 1, sc.y);
        const float s11 = terrain_shade(sc.x + 1, sc.y + 1) * shroud_corner_vis(sc.x + 1, sc.y + 1);
        const float s01 = terrain_shade(sc.x,     sc.y + 1) * shroud_corner_vis(sc.x,     sc.y + 1);
        /* THE CONSOLE'S OWN SW-NE SPLIT, and it has to be stated here rather than left to
           the driver. draw_terrain emits this same cell as two explicit triangles for the
           reason its own comment gives: on a cell whose four corners are not coplanar the
           two diagonals are DIFFERENT SURFACES. This pass used to emit a GL_QUAD in
           NW, NE, SE, SW order, which the conventional decomposition splits on the OTHER
           diagonal, so on a twisted cell the decal was not the same surface as the ground
           it is supposed to lie on.

           WHAT THAT IS WORTH, stated carefully, because it is easy to overclaim. The two
           surfaces AGREE ALONG ALL FOUR CELL EDGES and differ only in the interior, peaking
           at half the twist at the cell centre and falling linearly to zero at every edge.
           So the worst this can do is sink a diamond out of the middle of a decal cell while
           leaving a border ring of it drawn. It cannot remove a whole cell and it cannot
           draw a straight seam.

           It is therefore NOT the cause of the bib reports (square gaps under buildings, a
           hard line below a building, a bib cut away on a step), and those are registered
           separately with the readings that do fit their shapes. This is fixed on its own
           merits: relying on the driver's choice of diagonal is exactly the geometry that
           can render differently under Glide on the Win98 half, which is why the standing
           register already recommends closing this class for Tier 1.

           There is deliberately no Y bias in this pass. The fix is to AGREE with the ground,
           not to float above it. */
        /* NW, SW, NE */
        glColor3f(s00, s00, s00); glTexCoord2f(u0, v0); glVertex3f(x,        y00, z);
        glColor3f(s01, s01, s01); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
        glColor3f(s10, s10, s10); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
        /* NE, SW, SE */
        glColor3f(s10, s10, s10); glTexCoord2f(u1, v0); glVertex3f(x + 1.0f, y10, z);
        glColor3f(s01, s01, s01); glTexCoord2f(u0, v1); glVertex3f(x,        y01, z + 1.0f);
        glColor3f(s11, s11, s11); glTexCoord2f(u1, v1); glVertex3f(x + 1.0f, y11, z + 1.0f);
    }
    glEnd();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);   /* the shade is per-vertex; leave white behind */
    glDepthMask(GL_TRUE);
    glPolygonOffset(0.0f, 0.0f);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    if (de)
        draw_decalenh(de);
    if (be)
        draw_bibenh(be);
}

void mesh_wobble(int mode, float cx, float cz, float* ax, float* az)
{
    /* a racer's whole attitude, folded into these two angles (rally_mod.h, rly_place) */
    if (g_rlyDraw && rly_tilt(cx, cz, ax, az)) return;
    *ax = *az = 0.0f;
    if (mode == WOBBLE_VEHICLE || mode == WOBBLE_SUSPENDED) {
        if (mode == WOBBLE_VEHICLE) {
            *ax = 0.1f * sinf(6.0f * cz);
            *az = 0.1f * sinf(6.0f * cx);
        }
        /* AND THE GROUND ITSELF. Everything above is the console's washboard, a fixed
           field of two sines standing in the world that reads no terrain at all, so a
           tank on a hill stood upright and cut into the slope. The slope term is summed
           into the SAME two angles rather than bolted on as a second rotation, so the
           lean and the washboard ride one chain in the console's own order: scale, yaw
           about Y, then world X, then world Z, pivoting at the vehicle's own anchor on
           the ground.

           OURS, NOT THE CARTRIDGE'S, which is why it has an off. The type-1 draw arm's
           terrain-orienting shear is flag bit 0x400 and a ground vehicle issues 0x180, so
           the console never orients one.

           A CENTRAL DIFFERENCE OVER A CONTACT PATCH, not the triangle's normal. A tank
           spans its own hull rather than balancing on a point, and the difference of a
           continuous function is continuous, so nothing pops as a vehicle crosses a cell
           edge or the diagonal a per-triangle normal would break on. terrain_y and not
           the corner normal grid, because terrain_y is planar over the triangle actually
           drawn and it routes the building pad, so a tank parked on a levelled pad stays
           level.

           Ships are deliberately left alone: an LST's terrain_y is the seabed. That also
           keeps a jeep riding an LST's deck level, because a rider on a boat is forced to
           the ship mode. */
        if (g_fx.veh_slope > 0.0f) {
            const float r = (g_fx.veh_slope_span > 0.01f) ? g_fx.veh_slope_span : 0.40f;
            const float dz = terrain_y(cx, cz + r) - terrain_y(cx, cz - r);
            const float dx = terrain_y(cx + r, cz) - terrain_y(cx - r, cz);
            /* +ax drops the SOUTH end and +az raises the EAST end; see the rotating arm
               in draw_mesh, which is where those signs are defined. */
            float sx = -atan2f(dz, 2.0f * r);
            float sz =  atan2f(dx, 2.0f * r);
            const float cap = g_fx.veh_slope_max * 3.14159265f / 180.0f;
            if (cap > 0.0f) {
                if (sx >  cap) sx =  cap; else if (sx < -cap) sx = -cap;
                if (sz >  cap) sz =  cap; else if (sz < -cap) sz = -cap;
            }
            *ax += sx * g_fx.veh_slope;
            *az += sz * g_fx.veh_slope;
        }
    } else if (mode == WOBBLE_SHIP) {
        if (ship_swell_on()) ship_swell_lean(cx, cz, ax, az);
        else *az = 0.07f * sinf(1.6f * cx);
    }
}
