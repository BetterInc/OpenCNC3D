/* eyes_grass_field.cpp -- how the grass moves.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

GRASSPFNBLENDEQUATION grass_glBlendEquation = 0;

/* The top of a frame (gl_state_cache.h): the equation set to adding by command. Before
   the entry point is resolved nothing can have changed it from GL's own adding. */
void gls_frame_blend_equation(void)
{
    if (gls_query_verify()) {
        GLint e = GL_FUNC_ADD; (glGetIntegerv)(GL_BLEND_EQUATION_RGB, &e);
        g_glsVerifyChecked++;
        char d[16]; snprintf(d, sizeof d, "0x%X", (unsigned)e);
        if (e != GL_FUNC_ADD) gls_verify_report("frame start", GL_BLEND_EQUATION_RGB, __FILE__, __LINE__, "0x8006", d);
    }
    if (grass_glBlendEquation) grass_glBlendEquation(GL_FUNC_ADD);
    else { g_glsShadow.blendEq.known = true; g_glsShadow.blendEq.i[0] = g_glsShadow.blendEq.i[1] = GL_FUNC_ADD; }
}

int  g_crushGlTried = 0;
int  g_crushGlReady = 0;

int grass_crush_gl_load(void)
{
    if (g_crushGlTried) return g_crushGlReady;
    g_crushGlTried = 1;
    void* p = SDL_GL_GetProcAddress("glBlendEquation");
    if (!p) p = SDL_GL_GetProcAddress("glBlendEquationEXT");
    grass_glBlendEquation = (GRASSPFNBLENDEQUATION)p;
    g_crushGlReady = grass_glBlendEquation ? 1 : 0;
    if (!g_crushGlReady)
        fprintf(stderr, "GRASS|crush|glBlendEquation is not exported by this driver; "
                        "the crush field cannot run and the grass stays off\n");
    return g_crushGlReady;
}

GrassCrushDials g_crushDials = {
    60.0f,      /* tread_life:  lands on 2 ulps a tick, an achieved 68.3 s        */
    18.0f,      /* cover_life:  lands on 8 ulps a tick, an achieved 17.1 s        */
    0.78f,      /* gauge                                                          */
    0.22f,      /* band                                                           */
    1.00f,      /* press                                                          */
    1.00f,      /* skirt, in blade heights. See the geometry note at crush_skirt   */
    0.13f,      /* blade_height, until g_fx.grass_height exists                    */
    0.30f,      /* flatten                                                         */
    4.00f,      /* fade                                                            */
    3.00f       /* ring                                                            */
};

FxRT   g_crushRT;
int    g_crushRes = 0;
int    g_crushW = 0, g_crushH = 0;
int    g_crushGridW = 0, g_crushGridH = 0;
char   g_crushScen[20] = "";
int    g_crushFrame = -1;
int    g_crushHalveSaid = 0;
int    g_crushMaxTex = 0;
int    g_crushRTRefused = 0;
int    g_crushShroudFrame = -2;
int    g_crushShroudX0 = 0, g_crushShroudZ0 = 0, g_crushShroudX1 = -1, g_crushShroudZ1 = -1;
unsigned char g_crushShroudCells[sizeof g_shroudCell];
int    g_crushShroudGate = -1;
int    g_crushShroudGX = 0, g_crushShroudGY = 0;
int    g_crushShroudGW = -1, g_crushShroudGH = -1;
int    g_crushShroudCornW = -1, g_crushShroudCornH = -1;
bool g_crushApronOn = true;
int  g_crushApronSaid = -1;
int g_crushNoteFrame = -1;
int g_crushOverflow  = 0;

CrushHull crush_hull_for_mesh(int mi)
{
    CrushHull h;
    /* The median of the table above, for a type whose model the pack cannot resolve. */
    h.beam = 0.441f; h.len = 0.900f;
    if (mi < 0 || mi >= (int)g_pack.mesh.size())
        return h;
    std::map<int, CrushHull>::const_iterator it = g_crushHullCache.find(mi);
    if (it != g_crushHullCache.end())
        return it->second;
    float xs = 0.0f, zs = 0.0f;
    const std::vector<PackTri>& tris = g_pack.mesh[mi].tris;
    for (size_t i = 0; i < tris.size(); i++) {
        if (tris[i].mode == MODE_SHADOW)
            continue;                       /* the shadow blob is not the object */
        for (int k = 0; k < 3; k++) {
            const float ax = fabsf(tris[i].v[k].x), az = fabsf(tris[i].v[k].z);
            if (ax > xs) xs = ax;
            if (az > zs) zs = az;
        }
    }
    if (xs > 0.0f || zs > 0.0f) {
        const float a = 2.0f * (xs < zs ? xs : zs) * MODEL_SCALE;
        const float b = 2.0f * (xs > zs ? xs : zs) * MODEL_SCALE;
        if (a > 0.02f) h.beam = a;
        if (b > 0.02f) h.len  = b;
    }
    g_crushHullCache[mi] = h;
    return h;
}

/* THE SKIRT: how far past a silhouette the ground must be cleared, in cells.
   The keystone of the whole feature is that a blade writes no depth, so the terrain's
   own triangle still fills the ground-normal buffer behind it at alpha 1.0 and the post
   chain lights the blade exactly as it lights the ground beside it. That inverts
   wherever a blade overlaps an OBJECT: there the scene depth belongs to the object, the
   ground normal's alpha is 0, the ground lambert is skipped and the occlusion weight
   doubles, which draws a dark halo one blade tall around every building and unit. The
   fix is geometric and it is here: the cover footprint is grown so that no blade can
   overlap a silhouette in the first place.

   The number. A blade of height h projects h*cos(pitch) up the screen; a ground offset
   of d toward the camera projects d*sin(pitch). They are equal at d = h*cot(pitch), so
   cot is the factor, and it is taken at the FLATTEST pitch this tier can reach because
   that is where it is largest: 1.01 blade heights at the cartridge's near zoom, 2.05 at
   the 26 degree isometric floor the shipped field of view allows. Sizing it off the
   TOP-DOWN pitch instead, or off 1/cos, understates it at the flat end, which is the
   end that actually costs a halo.

   The isometric floor is folded in whenever the perspective row is on, including at the
   tilt dial's 0 where the console lerp still runs. That is one step wider than the frame
   strictly needs and it is the point: dragging the tilt dial then never resizes the
   skirt, and the constant above stays constant.

   The result is then held at no less than 1.65 blade heights, which is the clearance
   this file has always cut and is worth keeping: a blade that leans in the wind reaches
   further than a blade standing up, and the cost of being generous is a slightly wider
   bare margin, while the cost of being tight is a halo the whole feature gets blamed
   for. */
float crush_skirt_cells(void)
{
    float pitch = GRASS_CRUSH_PITCH_FLAT;
    if (cam_option_active()) {
        const float isoFloor = (cam_fovy_deg() * 0.5f + 2.0f) * (float)M_PI / 180.0f;
        if (isoFloor < pitch) pitch = isoFloor;
    }
    float clear = 1.0f / tanf(pitch);
    if (clear < 1.65f) clear = 1.65f;   /* never tighter than this file has always cut */
    float s = g_crushDials.blade_height * clear * g_crushDials.skirt;
    if (s < 0.0f) s = 0.0f;
    return s;
}

/* The per-tick decay step, quantised onto the fp16 grid. See GRASS_CRUSH_ULP. */
float crush_step_for_life(float seconds)
{
    if (seconds < 0.01f) seconds = 0.01f;
    const float raw = 1.0f / (seconds * GRASS_CRUSH_TICKS_HZ);
    int k = (int)(raw / GRASS_CRUSH_ULP + 0.5f);
    if (k < 1) k = 1;                         /* the ceiling: 2048 ticks, 136.5 s */
    if (k > 2048) k = 2048;                   /* the floor:   one tick             */
    return (float)k * GRASS_CRUSH_ULP;
}

const char* GRASS_CRUSH_GLSL_DECODE =
    "/* f is the RGBA the crush field returned. */\n"
    "float grass_crush_press(vec4 f)   { return clamp(f.r, 0.0, 1.0); }\n"
    "float grass_crush_cover(vec4 f)   { return clamp(f.g, 0.0, 1.0); }\n"
    "float grass_crush_shroud(vec4 f)  { return clamp(f.b, 0.0, 1.0); }\n"
    "float grass_crush_trample(vec4 f) { return clamp(f.a, 0.0, 1.0); }\n";

/* ---- Allocation ------------------------------------------------------------------
   fx_rt_init cannot be used: it is RGBA8 by construction and says so at fx_gl.h:330-333.
   This is the same two dozen lines as wave_rt_init (game/water_mod.h:884-908) with the
   format changed and the failure message made specific. GL_LINEAR on both filters
   because the blade samples between texels and because vertex texture fetch is measured
   to filter correctly. */
int crush_rt_init(FxRT* rt, int w, int h)
{
    if (rt->fbo && rt->w == w && rt->h == h) return 1;
    fx_rt_free(rt);
    glGenTextures(1, &rt->tex);
    glBindTexture(GL_TEXTURE_2D, rt->tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F_ARB, w, h, 0, GL_RGBA, GL_FLOAT, NULL);
    fx_glGenFramebuffers(1, &rt->fbo);
    fx_glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);
    fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rt->tex, 0);
    const GLenum st = fx_glCheckFramebufferStatus(GL_FRAMEBUFFER);
    rt->w = w; rt->h = h; rt->depth = 0;
    if (st != GL_FRAMEBUFFER_COMPLETE) {
        /* Said once, in the same shape as the other refusals in this file. The caller
           stops asking after a refusal, so a repeat could only be a later mission
           meeting the same driver. */
        static int said = 0;
        if (!said) {
            said = 1;
            fprintf(stderr, "GRASS|crush|half-float target %dx%d refused (0x%x); "
                            "the grass stays off\n", w, h, (unsigned)st);
        }
        fx_rt_free(rt);
        return 0;
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    return 1;
}

void grass_crush_free(void)
{
    fx_rt_free(&g_crushRT);
    g_crushRTRefused = 0;           /* a new mission may ask for a target once more */
    g_crushW = g_crushH = g_crushRes = 0;
    g_crushGridW = g_crushGridH = 0;
    g_crushScen[0] = 0;
    g_crushFrame = -1;
    g_crushShroudFrame = -2;
    g_crushShroudX1 = -1;
    g_crushVeh.clear(); g_crushRect.clear(); g_crushTick.clear();
    g_crushRectExtra.clear();
    g_crushRing.clear();
    g_crushPrev.clear();
    g_crushBld.clear();
    g_crushApronSaid = -1;
    g_crushNoteFrame = -1;
    g_crushOverflow = 0;
    /* THE HULL CACHE IS KEYED ON A MESH INDEX INTO THE PACK, SO IT CANNOT OUTLIVE ONE.
       Freeing the pack invalidates every index and the next mission's load renumbers
       them, so a surviving entry answers with whatever hull now sits at that index. Too
       wide and a Recon Bike lays Mammoth tracks; too narrow and the vehicle's flanks
       fall outside their own cover rectangle, where the blades overlap the silhouette
       and draw the dark halo this whole mechanism exists to prevent. Cleared in the
       free and not in the reset above it: the reset runs on a save load, while the free
       is what the mission-to-mission teardown calls, and the effects pass's own mesh
       caches record being fixed on the load path alone and leaving the mission change
       broken. */
    g_crushHullCache.clear();
}

/* ---- A BUILDING'S APRON IS CLAIMED GROUND TOO.
   Every apron (SmudgeType BIB1..BIB3, 12..14) is two rows of cells, and the engine lays
   its top-left on the footprint's LAST row (Bib_And_Offset), so its upper row lies inside
   the footprint and its lower row always lies one row south of it. Claiming the footprint
   alone left the grass standing on that lower row and cut a straight line across every
   apron at the footprint's south edge: bare gravel above, blades below. The apron cells
   are claimed here the way the footprint is, one rectangle a run of cells along a row,
   and take the same skirt.
   The cells are the engine's own: Tiberian Dawn prints one SMUDGE| line per apron cell
   (g_smudges), and Red Alert's apron cells are read from its engine's map on every parse
   into g_crushApronRa (ra3d_cells_from_map). An apron leaves those lists when its building
   is sold or destroyed (the engine's own Disown), the stamp stops, and the grass regrows
   on it on the regrowth clock, as it does under a razed footprint.
   g_crushApronOn is the control for the gate that holds this (--grassonaprons clears it)
   and is never off in play. */
int crush_apron_rects(const std::vector<SmudgeCell>& cells)
{
    std::vector<int> keys;
    for (size_t i = 0; i < cells.size(); i++) {
        const SmudgeCell& c = cells[i];
        if (c.type < 12 || c.type > 14) continue;
        if (c.x < 0 || c.y < 0 || c.x >= g_gridW || c.y >= g_gridH) continue;
        keys.push_back((int)c.y * 512 + (int)c.x);
    }
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    int runs = 0;
    for (size_t i = 0; i < keys.size();) {
        size_t j = i + 1;
        while (j < keys.size() && keys[j] == keys[j - 1] + 1 && keys[j] % 512 != 0) j++;
        CrushRect r;
        r.x0 = (float)(keys[i] % 512);         r.z0 = (float)(keys[i] / 512);
        r.x1 = (float)(keys[j - 1] % 512 + 1); r.z1 = r.z0 + 1.0f;
        g_crushRect.push_back(r);
        runs++;
        i = j;
    }
    /* (logged whenever the number of claimed cells changes: once a building, not a tick) */
    if ((int)keys.size() != g_crushApronSaid) {
        g_crushApronSaid = (int)keys.size();
        fprintf(stderr, "GRASS|aprons|cells=%d|runs=%d|frame=%d\n",
                (int)keys.size(), runs, g_engineFrame);
    }
    return runs;
}

void grass_crush_note_tick(void)
{
    /* CLASSIC AND WIN98 RECORD NOTHING. Grass exists only on the Enhanced tier, so a
       tier that will never draw it must not pay for a grid walk fifteen times a second
       either. Switched off and on again, the field is correct from the tick after,
       because the queue's own backlog cap empties it and the draw half then clears the
       field rather than replaying a partial history: a switched-off field is also a
       freshly cleared one. */
    /* NOT g_fxActive, AND THAT IS THE WHOLE OF A BUG THIS ALMOST SHIPPED WITH.
       g_fxActive means "the chain is running RIGHT NOW", and it is raised by the world
       pass and lowered again when the chain presents. This function is not called from
       the world pass: it is called once per engine tick, from the object refresh, which
       runs between frames with the flag down. Guarded on it, this returned early on
       every tick a mission ever ran, the queue was empty on every drawn frame, and
       nothing was ever stamped into the field. The grass still drew, because the draw
       does not need the queue; what silently did not exist was every tread mark, the
       cover under every building and hull, and the shroud channel. A feature that looks
       finished and does none of the four things it was asked for.
       g_fx.enabled is the tier switch and it is stable between frames, so it carries the
       CLASSIC promise this guard was actually written for: Classic and the Win98 build
       leave it at 0 and never record a thing. */
    if (!g_fx.enabled || !g_fx.grass) {
        /* The building record goes with the field: switched on again, every standing
           building is a first sighting, and only one still going up earns a ring. */
        g_crushRectExtra.clear();
        g_crushBld.clear();
        return;
    }

    /* SELF-DEDUPLICATED ON THE FRAME NUMBER. refresh_objects is called more than once
       for some ticks: the shot path re-dumps and the interactive loop re-dumps on a
       pause (game/cnc_eyes.cpp:4029-4034 makes the same point about efx_step). A second
       record for one tick would decay the field twice for it. */
    if (g_engineFrame == g_crushNoteFrame) { g_crushRectExtra.clear(); return; }
    g_crushNoteFrame = g_engineFrame;

    /* A BACKLOG THIS LONG IS CLEARED, NOT TRIMMED, and the difference is the whole
       argument of this file. Trimming, which is what "stop growing the queue" quietly
       amounts to and what the wave sim does on purpose (at most four steps a frame,
       game/water_mod.h:1000-1002), makes the amount of decay a function of how the ticks
       happened to batch into drawn frames: one in four in the interactive loop against
       thirty to one under a script. Measured on the first build of this file: 125 ticks
       of backlog left the mark at 0.8828 where 125 steps should have left 0.8779, i.e.
       five ticks vanished. A wave dies in two seconds and can afford that; a mark that
       is meant to last a minute cannot.

       So past the cap the queue is emptied, the flag is raised, and this tick becomes
       the only one in it. The draw half then clears the field rather than replaying a
       partial history, which is a discontinuity the player can see once instead of a
       quiet lie that never stops. Eight seconds of game time with no drawn frame means
       something else has already gone very wrong. */
    if ((int)g_crushTick.size() >= GRASS_CRUSH_MAXSTEPS) {
        g_crushOverflow = 1;
        g_crushTick.clear();
        g_crushVeh.clear();
        g_crushRect.clear();
        g_crushRing.clear();
    }

    CrushTick t;
    t.frame     = g_engineFrame;
    t.vehFirst  = (int)g_crushVeh.size();
    t.rectFirst = (int)g_crushRect.size();
    t.vehCount  = 0;
    t.rectCount = 0;
    t.ringFirst = (int)g_crushRing.size();
    t.ringCount = 0;

    /* ---- CLAIMED GROUND, straight off the footprint map the renderer already keeps.
       g_bldCellNow is stamped for every non-limboed K_BUILDING over its own fw x fh
       (game/cnc_eyes.cpp:3853-3862), sentinel -1 (3530), aged once per tick (4043). It
       is the engine's own answer to "is this cell claimed right now", it is already
       maintained, and walking it costs one pass over the live grid rather than a walk
       of g_objects with the footprint arithmetic repeated.

       Run-length encoded per row, then each run is one rectangle. The skirt is a square
       dilation and dilation distributes over a union, so dilating each run separately
       and letting them overlap gives exactly the dilation of the whole footprint set,
       whatever shape the set is. Overlap costs nothing: the stamps are GL_MAX. */
    for (int z = 0; z < g_gridH; z++) {
        int x = 0;
        while (x < g_gridW) {
            if (g_bldCellNow[z * g_gridW + x] < 0) { x++; continue; }
            const int x0 = x;
            while (x < g_gridW && g_bldCellNow[z * g_gridW + x] >= 0) x++;
            CrushRect r;
            r.x0 = (float)x0; r.z0 = (float)z;
            r.x1 = (float)x;  r.z1 = (float)(z + 1);
            g_crushRect.push_back(r);
            t.rectCount++;
        }
    }
    /* ---- AND THE APRONS, whose lower row the footprint never covers. See
       crush_apron_rects. */
    if (g_crushApronOn)
        t.rectCount += crush_apron_rects(g_raModule ? g_crushApronRa : g_smudges);
    else if (g_crushApronSaid != -2) {
        g_crushApronSaid = -2;
        fprintf(stderr, "GRASS|aprons|off (--grassonaprons)\n");
    }
    for (size_t i = 0; i < g_crushRectExtra.size(); i++) {
        g_crushRect.push_back(g_crushRectExtra[i]);
        t.rectCount++;
    }
    g_crushRectExtra.clear();

    /* ---- THE RING ROUND A BUILDING THAT HAS JUST GONE UP.
       A structure put down during the mission presses the grass round it flat and clears
       it, and the grass stays gone for as long as the structure stands. When it is sold
       or destroyed its footprint leaves g_bldCellNow, the stamp stops, and the ring grows
       back on the regrowth clock and stands up on the tread clock, exactly as the ground
       under a razed footprint does.

       Driven entirely off the footprint map, so every house's buildings count: the jolt
       that goes with a placement is the local player's alone, but the ground is the
       world's. The timeline is written HERE, in ticks since the first sighting, so the
       field holds the same values whichever frames the ticks were drawn in. */
    {
        std::map<int, CrushBld> seen;
        for (int z = 0; z < g_gridH; z++)
            for (int x = 0; x < g_gridW; x++) {
                const int k = g_bldCellNow[z * g_gridW + x];
                if (k < 0) continue;
                std::map<int, CrushBld>::iterator it = seen.find(k);
                if (it == seen.end()) {
                    CrushBld b; b.x0 = x; b.z0 = z; b.x1 = x + 1; b.z1 = z + 1;
                    b.born = g_engineFrame; b.ring = 0;
                    seen[k] = b;
                } else {
                    if (x < it->second.x0) it->second.x0 = x;
                    if (z < it->second.z0) it->second.z0 = z;
                    if (x + 1 > it->second.x1) it->second.x1 = x + 1;
                    if (z + 1 > it->second.z1) it->second.z1 = z + 1;
                }
            }
        /* The keys of buildings standing in BSTATE_CONSTRUCTION this tick, by the same
           origin-cell key the footprint map is stamped with. */
        std::map<int, int> building;
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_BUILDING || o.limbo) continue;
            if (o.doing != DOSMAKE_BSTATE_CONSTRUCTION) continue;
            if (o.cx < 0 || o.cy < 0 || o.cx >= g_gridW || o.cy >= g_gridH) continue;
            building[o.cy * g_gridW + o.cx] = 1;
        }
        for (std::map<int, CrushBld>::iterator it = seen.begin(); it != seen.end(); ++it) {
            std::map<int, CrushBld>::iterator old = g_crushBld.find(it->first);
            if (old != g_crushBld.end()
                && old->second.x0 == it->second.x0 && old->second.z0 == it->second.z0
                && old->second.x1 == it->second.x1 && old->second.z1 == it->second.z1) {
                it->second.born = old->second.born;
                it->second.ring = old->second.ring;
            } else {
                it->second.ring = building.count(it->first) ? 1 : 0;
                if (getenv("OPENCNC3D_GRASS_CRUSHDBG"))
                    fprintf(stderr, "CRUSH|bld|new|key=%d|frame=%d|%d,%d-%d,%d|ring=%d\n",
                            it->first, g_engineFrame, it->second.x0, it->second.z0,
                            it->second.x1, it->second.z1, (int)it->second.ring);
            }
        }
        if (getenv("OPENCNC3D_GRASS_CRUSHDBG"))
            for (std::map<int, CrushBld>::const_iterator it = g_crushBld.begin();
                 it != g_crushBld.end(); ++it)
                if (!seen.count(it->first))
                    fprintf(stderr, "CRUSH|bld|gone|key=%d|frame=%d|ring=%d\n",
                            it->first, g_engineFrame, (int)it->second.ring);
        g_crushBld.swap(seen);   /* a footprint that has gone is simply not carried over */

        /* The two clocks, in ticks. A dial at 0 lands the step on the first tick. */
        const float flatT = g_fx.crush_flatten * GRASS_CRUSH_TICKS_HZ;
        const float fadeT = g_fx.crush_fade * GRASS_CRUSH_TICKS_HZ;
        for (std::map<int, CrushBld>::const_iterator it = g_crushBld.begin();
             it != g_crushBld.end(); ++it) {
            if (!it->second.ring) continue;
            const float age = (float)(g_engineFrame - it->second.born);
            float pr = flatT > 0.0f ? age / flatT : 1.0f;
            float cv = age < flatT ? 0.0f : (fadeT > 0.0f ? (age - flatT) / fadeT : 1.0f);
            if (pr > 1.0f) pr = 1.0f;
            if (cv > 1.0f) cv = 1.0f;
            if (cv < 0.0f) cv = 0.0f;
            CrushRing r;
            r.x0 = (float)it->second.x0; r.z0 = (float)it->second.z0;
            r.x1 = (float)it->second.x1; r.z1 = (float)it->second.z1;
            r.press = pr; r.cover = cv;
            g_crushRing.push_back(r);
            t.ringCount++;
        }
    }

    /* ---- THE VEHICLES.
       Every exclusion below is a bug that would otherwise be shipped:

         K_UNIT only. K_AIRCRAFT flies (o.alt is in leptons, game/cnc_eyes.cpp:2348), so
           an Orca overhead would grind a trench along its flight path. A landed
           helicopter arguably should press the grass and that is one extra test on
           o.alt, left out because the requirement says vehicles.
         not water_is_boat (game/water_mod.h:829-834). BOAT and LST are on water, where
           there is no grass, and BOAT is the one hull authored across rather than along.
         not o.limbo. game/cnc_eyes.cpp:3310-3313 records that a harvester docking at a
           refinery goes limbo=1 and STAYS IN THE DUMP for the whole 599-tick dock.
           Without this test it sits at the refinery door pinning the field for forty
           seconds and grinding a permanent bald patch there.
         id >= 0, or smooth_key is meaningless.

       POSITION IS ENGINE TRUTH. o.wx is assigned from o.ex in the parse
       (game/cnc_eyes.cpp:3798) and only the DRAW overwrites it with the smoothed value,
       so at this point the two are the same number and the record is free of the
       sub-tick phase. What the player sees is that truth put through a five-tap box
       filter, which lags it by about 1.5 ticks: 0.075 cells at a Medium Tank's 0.05
       cells a tick, or 1.2 texels of the field at 16 a cell, which is inside the band's
       own one-texel floor. Stated rather than left to be discovered, because the
       alternative is stamping from the draw and making the mark a function of the frame
       rate. */
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_UNIT || o.id < 0 || o.limbo) continue;
        if (water_is_boat(o) || (g_raModule && ant3d::type(o.type))) continue;

        const int key = smooth_key(o);
        const CrushHull hull = crush_hull_for_mesh(mesh_for(o));

        CrushVeh v;
        v.x = o.ex; v.z = o.ez;
        v.px = o.ex; v.pz = o.ez;
        v.beam = hull.beam; v.len = hull.len;
        v.dirx = 0.0f; v.dirz = 1.0f;
        v.moved = 0; v.haveDir = 0;
        v.state = CRUSH_NEVER;
        int lastMoved = -1;

        std::map<int, CrushPrev>::iterator p = g_crushPrev.find(key);
        if (p != g_crushPrev.end()) {
            lastMoved = p->second.lastMoved;
            const float dx = o.ex - p->second.x, dz = o.ez - p->second.z;
            const float d  = sqrtf(dx * dx + dz * dz);
            /* A TELEPORT IS NOT A DRIVE. The same threshold and the same reason as the
               running track (game/cnc_eyes.cpp:2830-2834) and the movement filter
               (2794): beyond one cell in one tick the history is not this journey. A
               recycled heap slot, a reinforcement drop and a transport unloading all
               land here, and without the guard each of them paints a tread line across
               the map. */
            if (d > 1.0e-5f && d <= SMOOTH_JUMP_CELLS) {
                v.px = p->second.x; v.pz = p->second.z;
                v.dirx = dx / d; v.dirz = dz / d;
                v.moved = 1; v.haveDir = 1;
                lastMoved = g_engineFrame;
            } else if (p->second.haveDir) {
                v.dirx = p->second.dirx; v.dirz = p->second.dirz;
                v.haveDir = 1;
            }
        }
        /* See GRASS_CRUSH_STILL_TICKS: a pause inside the brain's own stutter is still
           driving, and only a vehicle that has stood for longer than that is parked. A
           vehicle that has never moved at all was standing there before anybody was
           looking, which is the start of a mission or the grass being switched on, and
           it claims its ground at once exactly as a building does. */
        if (lastMoved >= 0)
            v.state = (g_engineFrame - lastMoved <= GRASS_CRUSH_STILL_TICKS)
                          ? CRUSH_DRIVING : CRUSH_PARKED;
        g_crushVeh.push_back(v);
        t.vehCount++;

        CrushPrev np;
        np.x = o.ex; np.z = o.ez;
        np.dirx = v.dirx; np.dirz = v.dirz;
        np.haveDir = v.haveDir;
        np.lastFrame = g_engineFrame;
        np.lastMoved = lastMoved;
        g_crushPrev[key] = np;
    }

    /* PRUNED, or the map grows for the life of the process and a slot reused after a
       long gap inherits a stale position. Thirty ticks is two seconds, the same TTL the
       wake's boat list uses (game/water_mod.h:998-1000). */
    for (std::map<int, CrushPrev>::iterator it = g_crushPrev.begin(); it != g_crushPrev.end(); ) {
        if (g_engineFrame - it->second.lastFrame > 30) {
            std::map<int, CrushPrev>::iterator dead = it++;
            g_crushPrev.erase(dead);
        } else {
            ++it;
        }
    }

    g_crushTick.push_back(t);
}

void crush_gl_save(CrushGLSave* s)
{
    s->depth   = glIsEnabled(GL_DEPTH_TEST);
    s->blend   = glIsEnabled(GL_BLEND);
    s->alpha   = glIsEnabled(GL_ALPHA_TEST);
    s->cull    = glIsEnabled(GL_CULL_FACE);
    s->scissor = glIsEnabled(GL_SCISSOR_TEST);
    s->tex2d   = glIsEnabled(GL_TEXTURE_2D);
    s->depthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &s->depthMask);
    /* THE GL DEFAULT GOES IN FIRST, for the same reason the depth mask above gets one.
       A refused query leaves its destination untouched, and CrushGLSave is a local, so
       a refused query hands the restore a stack value to pass to glBlendFunc. That call
       is then refused in turn and is a no-op, which leaves the blend function at this
       pass's own GL_ONE, GL_ONE and composites every translucent draw after the grass
       additively: the shroud blanket, the tiberium decals, the tree cutouts. Exactly the
       symptom the blend equation note below is written to avoid.
       The blend factor tokens are GL 1.4 and the alpha equation is GL 2.0, but the gate
       for reaching this code is only that glBlendEquation resolved, which EXT_blend_minmax
       alone satisfies, and the shader chain accepts the ARB object spellings, so both
       gates can pass on a context older than either. */
    s->colMask[0] = s->colMask[1] = s->colMask[2] = s->colMask[3] = GL_TRUE;
    glGetBooleanv(GL_COLOR_WRITEMASK, s->colMask);
    s->srcRGB = GL_ONE;   s->dstRGB = GL_ZERO;
    s->srcA   = GL_ONE;   s->dstA   = GL_ZERO;
    glGetIntegerv(GL_BLEND_SRC_RGB,   &s->srcRGB);
    glGetIntegerv(GL_BLEND_DST_RGB,   &s->dstRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &s->srcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &s->dstA);
    s->eqRGB = GL_FUNC_ADD;   s->eqA = GL_FUNC_ADD;
    glGetIntegerv(GL_BLEND_EQUATION_RGB,   &s->eqRGB);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &s->eqA);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &s->fbo);
    /* THE BOUND TEXTURE ON THE ACTIVE UNIT, which allocation destroys. crush_rt_init
       has to bind its new texture to upload the level, and the wave field's own
       initialiser leaves a bare 0 behind afterwards (game/water_mod.h:907). Inside a
       world pass that is the terrain atlas unbound in the middle of the ground draw.
       The ACTIVE UNIT itself is never changed by this pass, so it is not saved: no
       glActiveTexture is called anywhere below. */
    s->bind2d = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &s->bind2d);
    glGetIntegerv(GL_VIEWPORT, s->vp);
    glGetFloatv(GL_CURRENT_COLOR, s->col);
    s->prog = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &s->prog);
}

void crush_gl_restore(const CrushGLSave* s)
{
    /* THE FRAMEBUFFER GOES BACK TO THE EXACT NAME THAT WAS BOUND, not to g_fxScene.
       water_wave_sim asserts fx_rt_bind(&g_fxScene) on the way out (water_mod.h:1075),
       which is right only while the chain has a scene target. Restoring what was read
       is also correct when the post chain failed to allocate and the world is drawing
       straight to the default framebuffer. */
    fx_glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)s->fbo);
    glViewport(s->vp[0], s->vp[1], s->vp[2], s->vp[3]);
    glBindTexture(GL_TEXTURE_2D, (GLuint)s->bind2d);

    if (s->depth)   glEnable(GL_DEPTH_TEST);   else glDisable(GL_DEPTH_TEST);
    if (s->blend)   glEnable(GL_BLEND);        else glDisable(GL_BLEND);
    if (s->alpha)   glEnable(GL_ALPHA_TEST);   else glDisable(GL_ALPHA_TEST);
    if (s->cull)    glEnable(GL_CULL_FACE);    else glDisable(GL_CULL_FACE);
    if (s->scissor) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
    if (s->tex2d)   glEnable(GL_TEXTURE_2D);   else glDisable(GL_TEXTURE_2D);
    glDepthMask(s->depthMask);
    glColorMask(s->colMask[0], s->colMask[1], s->colMask[2], s->colMask[3]);

    /* THE BLEND EQUATION IS THE ONE THAT WOULD NOT LOOK LIKE THIS FILE'S FAULT. Leave
       GL_MAX behind and the next translucent thing the world draws composites with a
       maximum instead of a sum, which reads as a lighting bug somewhere else entirely.
       Both equations are put back, not just the RGB one. */
    if (grass_glBlendEquation) {
        if (s->eqRGB == s->eqA) {
            grass_glBlendEquation((GLenum)s->eqRGB);
        } else {
            /* Nothing in this tree sets them apart, and restoring a split pair would
               need glBlendEquationSeparate, which the frozen Windows header does not
               declare either. Say so rather than silently collapsing it. */
            static int said = 0;
            if (!said) {
                said = 1;
                fprintf(stderr, "GRASS|crush|separate RGB/alpha blend equations were in "
                                "force (0x%x/0x%x); restoring the RGB one to both\n",
                        (unsigned)s->eqRGB, (unsigned)s->eqA);
            }
            grass_glBlendEquation((GLenum)s->eqRGB);
        }
    }
    /* Same story for the factors. glBlendFuncSeparate is absent from the mingw GL 1.1
       header, so it is never named; nothing in game/ sets a separate pair, and the one
       case where that stops being true is reported rather than guessed at. */
    if (s->srcRGB == s->srcA && s->dstRGB == s->dstA) {
        glBlendFunc((GLenum)s->srcRGB, (GLenum)s->dstRGB);
    } else {
        static int said2 = 0;
        if (!said2) {
            said2 = 1;
            fprintf(stderr, "GRASS|crush|separate RGB/alpha blend factors were in force "
                            "(0x%x,0x%x / 0x%x,0x%x); restoring the RGB pair to both\n",
                    (unsigned)s->srcRGB, (unsigned)s->dstRGB,
                    (unsigned)s->srcA,   (unsigned)s->dstA);
        }
        glBlendFunc((GLenum)s->srcRGB, (GLenum)s->dstRGB);
    }

    glColor4f(s->col[0], s->col[1], s->col[2], s->col[3]);
    if (fx_glUseProgram) fx_glUseProgram((GLuint)s->prog);
}

/* THE QUAD IS EMITTED HERE AND NOT BY fx_fullscreen_quad, AND THAT IS NOT A STYLE
   CHOICE. fx_fullscreen_quad (fx_gl.h:419-441) disables GL_DEPTH_TEST, GL_BLEND,
   GL_ALPHA_TEST and GL_CULL_FACE and restores none of them, and forces the depth mask to
   GL_TRUE. THE DECAY PASS IS A BLEND. Routing it through that helper would turn a
   subtraction into a plain overwrite: the whole field would be set to a flat constant
   every tick, every blade would read uniformly half crushed, no tread would ever appear,
   and there would be no GL error and nothing in the log. Silent and total. The helper is
   a trap for whoever calls it from inside the world pass, it has already cost this
   project one shipped bug, and this is the caller it was waiting for. */
void crush_quad(float x0, float z0, float x1, float z1)
{
    glBegin(GL_QUADS);
    glVertex2f(x0, z0);
    glVertex2f(x1, z0);
    glVertex2f(x1, z1);
    glVertex2f(x0, z1);
    glEnd();
}

void crush_ring_outline(const CrushRing& r, float d, float* xs, float* zs)
{
    const float cx[4] = { r.x1, r.x0, r.x0, r.x1 };
    const float cz[4] = { r.z1, r.z1, r.z0, r.z0 };
    int n = 0;
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= GRASS_CRUSH_RING_ARC; i++) {
            const float a = ((float)c + (float)i / (float)GRASS_CRUSH_RING_ARC)
                            * 1.5707963f;
            xs[n] = cx[c] + d * cosf(a);
            zs[n] = cz[c] + d * sinf(a);
            n++;
        }
}

void crush_ring(const CrushRing& r, float radius)
{
    enum { N = 4 * (GRASS_CRUSH_RING_ARC + 1) };
    float ix[N], iz[N], ox[N], oz[N];
    float din  = radius - 0.5f * GRASS_CRUSH_RING_SOFT;
    float dout = radius + 0.5f * GRASS_CRUSH_RING_SOFT;
    if (din < 0.0f) din = 0.0f;
    crush_ring_outline(r, din, ix, iz);
    crush_ring_outline(r, dout, ox, oz);
    glColor4f(r.press, r.cover, 0.0f, 0.0f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(0.5f * (r.x0 + r.x1), 0.5f * (r.z0 + r.z1));
    for (int i = 0; i <= N; i++) glVertex2f(ix[i % N], iz[i % N]);
    glEnd();
    glBegin(GL_TRIANGLE_STRIP);
    for (int i = 0; i <= N; i++) {
        glColor4f(r.press, r.cover, 0.0f, 0.0f);
        glVertex2f(ix[i % N], iz[i % N]);
        glColor4f(0.0f, 0.0f, 0.0f, 0.0f);
        glVertex2f(ox[i % N], oz[i % N]);
    }
    glEnd();
}

/* One track band, swept from where the shoulder was to where it is.
   FLAT TOPPED WITH SOFT SHOULDERS, not a tent, and the difference is the whole
   difference between a mark and no mark. A tent has a zero-width peak, and the measured
   bands are 1.02 to 2.47 texels wide at 16 a cell: rasterised as a tent, a Recon Bike
   driving due east leaves a mean of 0.023 against 1.000 at 45 degrees, i.e. nothing at
   all, and a Mammoth leaves a mark 40 per cent weaker east than north-east. C&C units
   move on an eight-direction grid, four of which are cardinal, so every vehicle's track
   would visibly brighten and dim as it turned a corner.

   So: a core at full value whose HALF WIDTH IS FLOORED AT ONE TEXEL, which guarantees a
   fully covered texel centre at any heading, plus a one-texel ramp either side for the
   soft edge. The same lesson the wake had to learn twice, in its own words: "A press
   must never be smaller than the grid that carries it" (game/water_mod.h:805-810) and
   "never below one texel of the field, or the press falls between samples" (991-994).

   Six vertices, one strip, no texture and no uniform array. Because the strip IS the
   swept segment it cannot leave the gaps the wake's segDist was written to close, and
   there is no per-vehicle cap: forty vehicles cost eighty of these, where the wake's
   uniform array (WAVE_MAXBOATS = 8, game/water_mod.h:813) would have dropped thirty-two
   of them on the floor. */
void crush_band(float ax, float az, float bx, float bz,
                       float nx, float nz, float core, float soft, float press)
{
    const float o1 = core, o2 = core + soft;
    glBegin(GL_TRIANGLE_STRIP);
    glColor4f(0.0f, 0.0f, 0.0f, 0.0f);
    glVertex2f(ax - nx * o2, az - nz * o2);
    glVertex2f(bx - nx * o2, bz - nz * o2);
    glColor4f(press, 0.0f, 0.0f, 0.0f);
    glVertex2f(ax - nx * o1, az - nz * o1);
    glVertex2f(bx - nx * o1, bz - nz * o1);
    glVertex2f(ax + nx * o1, az + nz * o1);
    glVertex2f(bx + nx * o1, bz + nz * o1);
    glColor4f(0.0f, 0.0f, 0.0f, 0.0f);
    glVertex2f(ax + nx * o2, az + nz * o2);
    glVertex2f(bx + nx * o2, bz + nz * o2);
    glEnd();
}

/* The hull's own claim on the ground, in the COVER channel and at full value.
   Separate from the tread and not optional: without it, "stamped only where a vehicle
   MOVED this tick" means a tank that holds position for a minute is standing in lush
   grass and a defensive line reads as untouched meadow. It is also the vehicle half of
   the silhouette clearance, so it carries the same skirt a building's footprint does.

   Oriented along the path taken when there is one, and a SQUARE when there is not: a
   vehicle that has never moved has no heading this pass is entitled to (o.face is the
   hull's own heading, but for a unit that is not turret-equipped the brain writes the
   secondary facing exactly once at Unlimbo and never again, and the primary is not
   worth a second source of truth here), and a square of the hull's LENGTH is guaranteed
   to contain the true footprint at any heading.

   THE COLOUR IS SET BY THE CALLER, because the same shape goes down in three passes: at
   full strength for a vehicle that was already standing there, as a ramp for one that
   has just parked, and as the trample footprint with no skirt at all. */
void crush_hull_cover(const CrushVeh& v, float skirt)
{
    const float hl = 0.5f * v.len  + skirt;
    const float hb = 0.5f * v.beam + skirt;
    if (!v.haveDir) {
        /* The half-diagonal, not the half-length: a rectangle of half-extents (a, b)
           turned by atan(b/a) has an axis-aligned half-width of sqrt(a*a + b*b), which
           for a Medium Tank is 0.626 cells against a half-length of 0.571. A square
           built on the length alone would leave 0.055 cells of the hull's corner
           uncovered at a diagonal facing, which is a blade and a half of overlap and
           therefore a dark notch on exactly two corners of a parked tank. */
        const float a = 0.5f * v.len, b = 0.5f * v.beam;
        const float r = sqrtf(a * a + b * b) + skirt;
        crush_quad(v.x - r, v.z - r, v.x + r, v.z + r);
        return;
    }
    const float fx = v.dirx, fz = v.dirz;
    const float nx = -fz,    nz = fx;
    glBegin(GL_QUADS);
    glVertex2f(v.x - fx * hl - nx * hb, v.z - fz * hl - nz * hb);
    glVertex2f(v.x + fx * hl - nx * hb, v.z + fz * hl - nz * hb);
    glVertex2f(v.x + fx * hl + nx * hb, v.z + fz * hl + nz * hb);
    glVertex2f(v.x - fx * hl + nx * hb, v.z - fz * hl + nz * hb);
    glEnd();
}

/* ---- The shroud channel ----------------------------------------------------------
   Under the SOFT blanket, written per CORNER from shroud_corner_vis, which is one minus
   the same per-corner coverage array the blanket's own vertex fade uses
   (game/shroud_mod.h:559-585). That sharing is the entire point: the blade and the
   blanket cannot then disagree about where the reveal edge is, exactly as the terrain's
   own vertex alpha cannot (game/cnc_eyes.cpp:6786-6800). The HARD blanket is a different
   shape, one flat square a cell, and is written per cell to match: crush_shroud_cell_vis
   below, and the account there of why the corner value cannot be used with it.

   ONE STRIP A CELL ROW, emitted (x, z) then (x, z+1), which makes the two triangles
   (NW, SW, NE) and (NE, SW, SE): the SW-NE diagonal, which is the split draw_terrain
   chose for itself at game/cnc_eyes.cpp:6755-6760 and the one terrain_y samples. The
   interpolation inside a cell therefore matches the ground under it rather than merely
   resembling it.

   THE HALF-TEXEL BIAS, said out loud. A corner sits on a texel BOUNDARY of this field,
   not on a texel centre, so a bilinear read of what was rasterised is offset by half a
   texel: 0.031 cells at 16 texels a cell, 0.063 at 8. The shroud is a feathered field
   several cells across, so this is invisible, but it is a real half-texel and somebody
   measuring the edge should know it is there.

   WHY THE WHOLE MAP IS NOT ALWAYS REWRITTEN. On 128 x 128 cells and below it is: 128
   strips of 258 vertices is exact everywhere, including ground the camera has not
   looked at yet, and crush_shroud_dirty pays for it only on the ticks the shroud
   actually moved. Above that, only the view rectangle plus a margin is
   refreshed, and a cell that has not been refreshed since the shroud lifted there reads
   DARKER than the truth for one refresh. That is the safe direction of staleness and it
   is the one the contract cares about: the failure this channel exists to prevent is lit
   grass on unexplored map, never dark grass on explored map. */
void crush_shroud_rect(int* ox0, int* oz0, int* ox1, int* oz1)
{
    int x0 = 0, z0 = 0, x1 = g_gridW, z1 = g_gridH;
    const int cells = g_gridW * g_gridH;
    if (cells > GRASS_CRUSH_SHROUD_FULL_CELLS && g_viewValid) {
        x0 = (int)floorf(g_viewX0 - GRASS_CRUSH_SHROUD_MARGIN);
        z0 = (int)floorf(g_viewZ0 - GRASS_CRUSH_SHROUD_MARGIN);
        x1 = (int)ceilf (g_viewX1 + GRASS_CRUSH_SHROUD_MARGIN);
        z1 = (int)ceilf (g_viewZ1 + GRASS_CRUSH_SHROUD_MARGIN);
        if (x0 < 0) x0 = 0;
        if (z0 < 0) z0 = 0;
        if (x1 > g_gridW) x1 = g_gridW;
        if (z1 > g_gridH) z1 = g_gridH;
    }
    *ox0 = x0; *oz0 = z0; *ox1 = x1; *oz1 = z1;
}

/* HAS THE SHROUD ITSELF MOVED since the blue channel was written? Everything
   shroud_corner_vis can return is a function of four things: the gate word above, the
   exported grid rectangle the unliftable rim is cut from, the corner grid's stride, and
   the per-cell snapshot the coverage field is averaged out of. Compare all four and the
   answer is EXACT. A comparison rather than a hash, on purpose: a hash that collided
   would leave the channel holding the previous reveal, and lit grass on ground the
   player has not uncovered is the one failure this channel exists to prevent. */
int crush_shroud_changed(void)
{
    const int n = crush_shroud_cells();
    if (crush_shroud_gate() != g_crushShroudGate) return 1;
    if (g_shroudGX != g_crushShroudGX || g_shroudGY != g_crushShroudGY ||
        g_shroudGW != g_crushShroudGW || g_shroudGH != g_crushShroudGH) return 1;
    if (g_shroudCornW != g_crushShroudCornW ||
        g_shroudCornH != g_crushShroudCornH) return 1;
    return n > 0 && memcmp(g_crushShroudCells, g_shroudCell, (size_t)n) != 0;
}

void crush_shroud_remember(void)
{
    const int n = crush_shroud_cells();
    g_crushShroudGate  = crush_shroud_gate();
    g_crushShroudGX    = g_shroudGX;    g_crushShroudGY    = g_shroudGY;
    g_crushShroudGW    = g_shroudGW;    g_crushShroudGH    = g_shroudGH;
    g_crushShroudCornW = g_shroudCornW; g_crushShroudCornH = g_shroudCornH;
    if (n > 0) memcpy(g_crushShroudCells, g_shroudCell, (size_t)n);
}

/* Nothing to do when neither the shroud nor the covered rectangle has moved since the
   last write, which is now what this actually tests. It used to compare the engine's
   tick counter, and that counter advances whether the shroud moved or not, so the
   whole channel was rewritten fifteen times a second with the values it already held. */
int crush_shroud_dirty(void)
{
    int x0, z0, x1, z1;
    crush_shroud_rect(&x0, &z0, &x1, &z1);
    if (x1 <= x0 || z1 <= z0) return 0;
    if (g_crushShroudFrame < 0) return 1;      /* nothing written into blue yet */
    if (g_crushShroudX0 != x0 || g_crushShroudZ0 != z0 ||
        g_crushShroudX1 != x1 || g_crushShroudZ1 != z1) return 1;
    return crush_shroud_changed();
}

/* THE HARD BLANKET HAS NO PER-CORNER TERM, so the corner value cannot be used with it.
   shroud_corner_vis returns 1.0 for every corner in that mode (game/shroud_mod.h:577),
   and that is right for the GROUND: the hard path covers a cell with one flat square,
   and a corner average would dim explored ground whose neighbour merely happens to be
   unseen, with no blanket over it to explain the dimming. It is wrong for a BLADE, which
   stands above the blanket rather than under it. Taken as written the channel reads 1.0
   over the whole map while every unexplored cell is painted opaque black beneath it:
   fully lit grass on unexplored ground at maximum contrast, which is the one failure
   this channel exists to prevent, and silent, with no GL error to find it by.

   So on that path the channel is written per CELL, flat, from the same state the
   blanket's own two passes test (game/shroud_mod.h:402-438): HIDDEN is painted opaque
   and leaves nothing, DARK is painted at SHROUD_DARK_ALPHA and leaves the rest, CLEAR is
   not painted at all. Read from shroud_state_at rather than from shroud_opacity because
   this has to mirror what is actually DRAWN: the hard path carries no reveal test of its
   own, so with the rim on and the map revealed it still paints, and a value that called
   that ground open would put the leak straight back.

   The two guards below are the ones shroud_corner_vis carries (game/shroud_mod.h:575-582)
   and they are here for the same reason: with the editor's override on, or with the
   shroud and its rim both out of play, no blanket is drawn over this cell at all, and
   grass dimmed under nothing is the same defect the other way round. */
float crush_shroud_cell_vis(int x, int z)
{
    if (g_shroudEditorOff)
        return 1.0f;
    if (!g_shroudRimOn && (!g_shroudOn || !g_shroudValid || g_shroudRevealed))
        return 1.0f;
    switch (shroud_state_at(x, z)) {
        case SHROUD_HIDDEN: return 0.0f;
        case SHROUD_DARK:   return 1.0f - SHROUD_DARK_ALPHA;
        default:            return 1.0f;
    }
}

/* Assumes the caller has bound the field, set the cell-space projection and saved the
   state it is about to change. Leaves blending DISABLED and the colour mask on blue. */
void crush_shroud_write(int x0, int z0, int x1, int z1)
{
    glDisable(GL_BLEND);
    glColorMask(GL_FALSE, GL_FALSE, GL_TRUE, GL_FALSE);
    if (!g_shroudSoft) {
        /* Cells [x0,x1) x [z0,z1), which is the same ground the corner strip spans. */
        glBegin(GL_QUADS);
        for (int z = z0; z < z1; z++) {
            for (int x = x0; x < x1; x++) {
                const float v = crush_shroud_cell_vis(x, z);
                glColor4f(0.0f, 0.0f, v, 0.0f);
                glVertex2f((float)x,       (float)z);
                glVertex2f((float)(x + 1), (float)z);
                glVertex2f((float)(x + 1), (float)(z + 1));
                glVertex2f((float)x,       (float)(z + 1));
            }
        }
        glEnd();
    } else {
        for (int z = z0; z < z1; z++) {
            glBegin(GL_TRIANGLE_STRIP);
            for (int x = x0; x <= x1; x++) {
                const float a = shroud_corner_vis(x, z);
                const float b = shroud_corner_vis(x, z + 1);
                glColor4f(0.0f, 0.0f, a, 0.0f); glVertex2f((float)x, (float)z);
                glColor4f(0.0f, 0.0f, b, 0.0f); glVertex2f((float)x, (float)(z + 1));
            }
            glEnd();
        }
    }
    g_crushShroudFrame = g_engineFrame;
    g_crushShroudX0 = x0; g_crushShroudZ0 = z0;
    g_crushShroudX1 = x1; g_crushShroudZ1 = z1;
    crush_shroud_remember();
}

/* ---- The sim ---------------------------------------------------------------------- */
int grass_crush_sim(void)
{
    if (!g_fxActive) return 0;
    if (!fx_gl_ready) return 0;
    if (!grass_crush_gl_load()) return 0;
    /* A target this driver has already refused is not asked for again. A refusal leaves
       g_crushW and g_crushH at zero, which is exactly what makes the size test below
       read as fresh, so without this gate the whole allocate, check and free path would
       run again on every drawn frame for the life of the mission, along with the state
       save and restore around it. It sits after the two cheaper gates above so the
       early-outs still read in cost order. */
    if (g_crushRTRefused) return 0;
    if (g_gridW <= 0 || g_gridH <= 0) return 0;

    /* THE ONE PLACE THE PANEL AND THIS FILE MEET. Copied per frame rather than watched,
       because every one of them is cheap and a dial that is read once at boot is a dial
       the panel cannot move. blade_height is the grass's own height dial: the clearance
       is measured in blade heights, so the two cannot be allowed to disagree. */
    g_crushDials.tread_life   = g_fx.crush_tread_life;
    g_crushDials.cover_life   = g_fx.crush_cover_life;
    g_crushDials.gauge        = g_fx.crush_gauge;
    g_crushDials.band         = g_fx.crush_band;
    g_crushDials.press        = g_fx.crush_press;
    g_crushDials.skirt        = g_fx.crush_skirt;
    g_crushDials.blade_height = g_fx.grass_height;
    g_crushDials.flatten      = g_fx.crush_flatten;
    g_crushDials.fade         = g_fx.crush_fade;
    g_crushDials.ring         = g_fx.crush_bld_ring;

    /* ---- size, cap, and the announcement -------------------------------------- */
    if (!g_crushMaxTex) {
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &g_crushMaxTex);
        if (g_crushMaxTex < 64) g_crushMaxTex = 2048;   /* a driver that will not say */
    }
    int res = GRASS_CRUSH_RES;
    while (res > 1 &&
           ((double)g_gridW * res * (double)g_gridH * res * (double)GRASS_CRUSH_BPT
                > (double)GRASS_CRUSH_MAXBYTES
            || g_gridW * res > g_crushMaxTex || g_gridH * res > g_crushMaxTex))
        res /= 2;
    const int w = g_gridW * res, h = g_gridH * res;
    if (w > g_crushMaxTex || h > g_crushMaxTex) {
        static int said = 0;
        if (!said) {
            said = 1;
            fprintf(stderr, "GRASS|crush|a %dx%d cell map needs a %dx%d field and this "
                            "driver's texture ceiling is %d; the grass stays off\n",
                    g_gridW, g_gridH, w, h, g_crushMaxTex);
        }
        return 0;
    }

    const int fresh = (w != g_crushW || h != g_crushH ||
                       g_crushGridW != g_gridW || g_crushGridH != g_gridH ||
                       strcmp(g_crushScen, g_pack.scen) != 0);

    if (!fresh && !g_crushRT.tex) return 0;

    /* ---- how much of the queue is actually replayed ----------------------------
       Every recorded tick is replayed, and the only cap is the one note_tick already
       applied by emptying the queue and raising the flag. There is deliberately no
       "at most N steps this frame" here: that is the shape of trimming, and trimming is
       what makes the fade follow the frame rate. */
    int nticks = (int)g_crushTick.size();
    int clearFirst = fresh || g_crushOverflow;
    if (g_crushOverflow) {
        static int said = 0;
        if (!said) {
            said = 1;
            fprintf(stderr, "GRASS|crush|more than %d engine ticks passed with no drawn "
                            "frame; the field is cleared rather than under-decayed\n",
                    GRASS_CRUSH_MAXSTEPS);
        }
        g_crushOverflow = 0;
    }

    /* Nothing at all to do: no fresh target, no tick to replay, and the shroud neither
       moved nor changed. Return without touching one bit of GL state. This is the
       common case, three drawn frames in four. */
    if (!clearFirst && nticks == 0 && !crush_shroud_dirty())
        return 1;

    const float sTread = crush_step_for_life(g_crushDials.tread_life);
    const float sCover = crush_step_for_life(g_crushDials.cover_life);
    const float texel  = crush_texel_cells();
    const float skirt  = crush_skirt_cells();
    const float press  = g_crushDials.press < 0.0f ? 0.0f :
                        (g_crushDials.press > 1.0f ? 1.0f : g_crushDials.press);
    /* The trample clock and the two ramps. Each ramp carries its channel's own decay
       step on top, so a texel under a hull climbs at the rate its dial asks for. */
    const float sTrample = crush_trample_step();
    const float sFlat    = crush_step_for_life(g_crushDials.flatten) + sTread;
    const float sPark    = crush_step_for_life(g_crushDials.fade) + sCover;

    /* EVERYTHING FROM HERE DOWN TOUCHES GL, INCLUDING THE ALLOCATION, so the save comes
       first. Allocating after the save rather than before it is not tidiness: the
       initialiser has to bind the new framebuffer and the new texture to build them, and
       the wave field's own initialiser leaves both behind (game/water_mod.h:884-908). On
       the FIRST frame of a mission that meant the world pass carried on drawing the
       ground into the crush field, once, with no error and nothing in the log. Measured
       on this GPU before it was moved. */
    CrushGLSave sv;
    crush_gl_save(&sv);

    if (fresh) {
        if (!crush_rt_init(&g_crushRT, w, h)) {
            g_crushRTRefused = 1;
            crush_gl_restore(&sv);
            return 0;
        }
        g_crushW = w; g_crushH = h; g_crushRes = res;
        g_crushGridW = g_gridW; g_crushGridH = g_gridH;
        /* THE QUEUE SURVIVES A FRESH FIELD, and only a change of MISSION empties it.
           Emptying it here unconditionally threw away every tick recorded before the
           first drawn frame, and still reported success, so the cover channel read 0.0
           under every building footprint and every hull for that frame: the blades stand
           through the silhouette, the scene depth belongs to the object, the ground
           lambert is skipped and the occlusion weight doubles, which is the dark halo
           one blade tall this channel exists to prevent. In the interactive loop that is
           the first frames of every mission. Under a script it is EVERY shot: the
           warm-up runs to completion with nothing drawn, so the first sim call is always
           the fresh one and there is never a second, and the one frame a visual gate
           sees is that one. The field then comes up uniformly zero, which is the state
           this file's own header calls broken grass rather than degraded grass.

           Nothing in the queue is stale on a resize either: every position in it is in
           CELLS, recorded against the grid that was live at that tick, no field size
           changes what a cell is, and the target has just been cleared for the replay to
           land on. Replaying onto a freshly cleared field is what the overflow path
           above already does.

           A queue carried over from the PREVIOUS mission is the one thing that really is
           stale, because its cells belong to another map, so that case is tested for by
           name rather than inferred from the field being new. The test has to read
           g_crushScen before the new name is written over it. An empty recorded name
           means no field has been built yet, which is this mission's own history and is
           kept. */
        if (g_crushScen[0] && strcmp(g_crushScen, g_pack.scen) != 0) {
            g_crushVeh.clear(); g_crushRect.clear(); g_crushTick.clear();
            g_crushRing.clear();
            g_crushPrev.clear();
            g_crushBld.clear();
            nticks = 0;
        }
        snprintf(g_crushScen, sizeof g_crushScen, "%s", g_pack.scen);
        g_crushShroudFrame = -2;
        g_crushShroudX1 = -1;
        if (res != GRASS_CRUSH_RES && !g_crushHalveSaid) {
            g_crushHalveSaid = 1;
            /* LOUD, because the alternative is a quality cliff nobody can account for.
               grass_build's own 16-bit index abort is the precedent for refusing rather
               than degrading quietly, and this one degrades, so it says exactly what it
               cost. */
            fprintf(stderr, "GRASS|crush|a %dx%d cell map at %d texels a cell would be "
                            "%.1f MiB, over the %.0f MiB cap; using %d texels a cell "
                            "instead. One texel is now %.3f cells, so every track band "
                            "is floored at %.3f cells wide and a vehicle's two tracks "
                            "merge into one swathe.\n",
                    g_gridW, g_gridH, GRASS_CRUSH_RES,
                    (double)g_gridW * GRASS_CRUSH_RES * (double)g_gridH * GRASS_CRUSH_RES
                        * GRASS_CRUSH_BPT / (1024.0 * 1024.0),
                    (double)GRASS_CRUSH_MAXBYTES / (1024.0 * 1024.0),
                    res, 1.0 / (double)res, 4.0 / (double)res);
        }
    }

    /* THE PASS'S OWN STATE. Written out rather than assumed, because this runs in the
       middle of the world pass: draw_smudges has just finished and the object meshes
       have not started, so every one of these was left in whatever shape the ground
       decals wanted. glShadeModel is NOT set: draw_frame sets GL_SMOOTH once a frame
       (game/cnc_eyes.cpp:20321), fx_post.h:846 sets it again, and nothing in the tree
       ever sets GL_FLAT, so setting it here would only add a restore that can be got
       wrong. GL_SCISSOR_TEST IS disabled: the editor's playtest containment leaves a
       scissor rectangle in WINDOW coordinates (game/cnc_eyes.cpp:138-141) and a scissor
       applies to any framebuffer, so without this the field would only ever be written
       inside a rectangle the size of the map viewport. */
    if (fx_glUseProgram) fx_glUseProgram(0);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_TEXTURE_2D);

    fx_rt_bind(&g_crushRT);

    /* CELL COORDINATES ALL THE WAY THROUGH. An orthographic projection over the live
       grid means every vertex below is a world position in cells and nothing has to be
       converted to clip space or to texels by hand. Bottom = 0 puts cell z 0 at texture
       row 0, which is the same orientation an uploaded array would have and the same
       one the water field is sampled with, uv = world.xz / (gridW, gridH). */
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0.0, (double)g_gridW, 0.0, (double)g_gridH, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadIdentity();

    if (clearFirst) {
        /* THE CLEAR COLOUR IS GLOBAL STATE AND IT IS PUT BACK, which is this tree's own
           idiom rather than an invention: both fx_post.h:910-914 and water_mod.h:215-219
           read GL_COLOR_CLEAR_VALUE, set their own and restore it, because the frame's
           own clear colour is chosen once in draw_frame and a pass that left a different
           one behind would paint the next frame's background. */
        GLfloat clearc[4];
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearc);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDisable(GL_BLEND);
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);   /* A is the trample clock: untouched */
        glClear(GL_COLOR_BUFFER_BIT);
        glClearColor(clearc[0], clearc[1], clearc[2], clearc[3]);
        /* The shroud is written over the WHOLE map on a fresh field whatever its size:
           a cleared blue channel reads as fully shrouded, and a mission that starts with
           a base in view must not spend a frame with black grass in it. */
        crush_shroud_write(0, 0, g_gridW, g_gridH);
    }

    /* ---- the replay: one decay step and that tick's stamps, per tick ------------- */
    glEnable(GL_BLEND);
    /* R, G and A. B is the shroud and is written by its own pass below. */
    glColorMask(GL_TRUE, GL_TRUE, GL_FALSE, GL_TRUE);

    for (int t = 0; t < nticks; t++) {
        const CrushTick& tk = g_crushTick[(size_t)t];

        /* DECAY. dst = dst - s, once, at a FIXED step. Reverse subtract with both
           factors GL_ONE.
           Two things are load-bearing here and both are measured.
           (1) IT IS SUBTRACTIVE, NOT MULTIPLICATIVE. GL 2.1 does not specify the blend
               rounding mode. dst *= d on a driver that rounds to nearest freezes solid
               for every d above 0.999756, which is inside the range a "how long does a
               mark last" dial wants; a subtraction of at least half an ulp decreases
               under every rounding mode there is.
           (2) IT IS ONE STEP A TICK, NEVER N TICKS BATCHED INTO ONE. Measured on this
               GPU with the multiplicative form: eight single steps at 0.9990 leave
               0.988281 where one batched step leaves 0.991699, and thirty-two leave
               0.953125 against 0.968262, so the batched form is 41 to 48 per cent less
               decayed. That would make the field a function of how the ticks batch into
               drawn frames, which is one to four in the interactive loop and thirty to
               one under a script. The step here is quantised onto the fp16 grid so the
               subtraction is exact, which removes the same class of error at the root
               rather than bounding it. */
        grass_glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
        glBlendFunc(GL_ONE, GL_ONE);
        glColor4f(sTread, sCover, 0.0f, sTrample);
        crush_quad(0.0f, 0.0f, (float)g_gridW, (float)g_gridH);

        /* THE FLOOR, EVERY TICK. A float target does not clamp a blend result, so an
           empty texel goes one step negative for every tick of decay. That used to be
           put right once per drawn frame, which was harmless while every stamp was a
           GL_MAX; the ramps below ADD, and a ramp starting from a value pushed further
           below zero the more ticks a frame happened to batch would make how flat the
           grass lies a function of the frame rate. One quad a tick removes the
           question. */
        grass_glBlendEquation(GL_MAX);
        glColor4f(0.0f, 0.0f, 0.0f, 0.0f);
        crush_quad(0.0f, 0.0f, (float)g_gridW, (float)g_gridH);

        /* RAMPS. A hull standing on grass presses it down over the flatten clock rather
           than in one tick, and a hull that has parked claims its skirt over the fade
           clock rather than in one tick. Both are an ADD of a fixed step, followed by a
           clamp at 1.0. The step carries the decay's own step on top, so a texel under
           a hull climbs at exactly the rate the dial asks for and then holds at 1.0.
           Every step is a whole number of ulps, so the sum is exact wherever the texel
           was itself on the grid; the soft shoulders of the tread bands are the one
           place it may not be, and there the result is rounded once, identically on
           every run of one binary. */
        int ramps = 0;
        for (int i = 0; i < tk.vehCount; i++)
            if (g_crushVeh[(size_t)(tk.vehFirst + i)].state != CRUSH_NEVER) { ramps = 1; break; }
        if (ramps) {
            grass_glBlendEquation(GL_FUNC_ADD);
            glBlendFunc(GL_ONE, GL_ONE);
            for (int i = 0; i < tk.vehCount; i++) {
                const CrushVeh& v = g_crushVeh[(size_t)(tk.vehFirst + i)];
                if (v.state == CRUSH_NEVER) continue;
                /* THE HULL'S OWN FOOTPRINT, and no skirt: this is the grass the vehicle
                   is actually standing on, which is where it lies down. */
                glColor4f(sFlat, 0.0f, 0.0f, 0.0f);
                crush_hull_cover(v, texel);
                /* A parked hull claims its skirt too, as the clearance requires, but
                   gradually: the grass round a tank that has just stopped fades out, it
                   does not blink out. */
                if (v.state == CRUSH_PARKED) {
                    glColor4f(0.0f, sPark, 0.0f, 0.0f);
                    crush_hull_cover(v, skirt);
                }
            }
            grass_glBlendEquation(GL_MIN);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            crush_quad(0.0f, 0.0f, (float)g_gridW, (float)g_gridH);
        }

        /* STAMPS. GL_MAX, so a weaker pass can never lower a stronger one: a vehicle
           parked on its own trail cannot erase it, and two vehicles crossing leave the
           deeper of the two marks rather than a brighter sum. Measured on this GPU: a
           1.0 stamp then an overlapping 0.5 stamp read exactly the same value as the
           1.0-only region after nine hundred decays. */
        grass_glBlendEquation(GL_MAX);
        glBlendFunc(GL_ONE, GL_ONE);      /* ignored by a min/max equation; set anyway */

        /* The rings round buildings put down during the mission. See CrushBld. */
        if (g_crushDials.ring > 0.0f)
            for (int i = 0; i < tk.ringCount; i++)
                crush_ring(g_crushRing[(size_t)(tk.ringFirst + i)], g_crushDials.ring);

        /* Claimed ground, dilated by the skirt. See crush_skirt_cells. */
        glColor4f(0.0f, 1.0f, 0.0f, 0.0f);
        for (int i = 0; i < tk.rectCount; i++) {
            const CrushRect& r = g_crushRect[(size_t)(tk.rectFirst + i)];
            crush_quad(r.x0 - skirt, r.z0 - skirt, r.x1 + skirt, r.z1 + skirt);
        }

        for (int i = 0; i < tk.vehCount; i++) {
            const CrushVeh& v = g_crushVeh[(size_t)(tk.vehFirst + i)];
            /* NOTHING A VEHICLE DOES REMOVES GRASS IN ONE FRAME, with one exception
               below. The COVER channel removes grass rather than pressing it, and the
               first form of this pass stamped it at full strength under any vehicle
               that had not moved THIS TICK. The brain moves units in a stutter (see
               GRASS_CRUSH_STILL_TICKS), so a driving tank stamped it every fifth tick
               along its whole route, hull wide plus the skirt, and the grass it drove
               over was simply gone, regrowing over the seventeen-second cover clock.
               What a hull does now:
                 - standing on grass, driving or parked, it holds the TRAMPLE clock at
                   1.0 under its own footprint, and the ramp above lays the grass down;
                 - once it has left, the clock falls and the blade reads a fade out and
                   then the regrowth off it;
                 - parked, it also claims its skirt, through the ramp above;
                 - a vehicle that was ALREADY STANDING when the field first saw it, at
                   the start of a mission or when the grass is switched on, claims its
                   ground at once, the way a building does. There is no earlier moment
                   for that grass to have been pressed in, and it is the case the
                   clearance gate's switched-on-late frame has to match. */
            if (v.state == CRUSH_NEVER) {
                glColor4f(0.0f, 1.0f, 0.0f, 0.0f);
                crush_hull_cover(v, skirt);
                continue;
            }
            glColor4f(0.0f, 0.0f, 0.0f, 1.0f);
            crush_hull_cover(v, texel);
            if (!v.moved) continue;
            /* TWO BANDS, ONE EITHER SIDE OF THE CENTRE LINE, and the direction comes
               from the PATH rather than from the hull's facing: treads lie along the
               ground a vehicle covered, and a tank turning on the spot must not smear a
               mark sideways. The wake reached the same shape for the neighbouring
               reason, one source at each shoulder rather than one under the keel
               (game/water_mod.h:961-963). They sit inside the footprint and change
               nothing while it is flat; what they leave is the long lean of the two
               tracks after the rest of the swath has stood back up. */
            const float nx = -v.dirz, nz = v.dirx;
            const float half = 0.5f * g_crushDials.gauge * v.beam;
            float core = 0.5f * g_crushDials.band * v.beam;
            if (core < texel) core = texel;      /* the one-texel floor. See crush_band */
            for (int side = 0; side < 2; side++) {
                const float sgn = side ? 1.0f : -1.0f;
                crush_band(v.px + nx * half * sgn, v.pz + nz * half * sgn,
                           v.x  + nx * half * sgn, v.z  + nz * half * sgn,
                           nx, nz, core, texel, press);
            }
        }
    }

    g_crushFrame = g_engineFrame;
    g_crushVeh.clear();
    g_crushRect.clear();
    g_crushRing.clear();
    g_crushTick.clear();

    /* ---- and the shroud, which is a picture of NOW rather than of the ticks ------- */
    crush_shroud_pass();

    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();

    crush_gl_restore(&sv);

    if (getenv("OPENCNC3D_GRASS_CRUSHDBG")) {
        fprintf(stderr, "CRUSH|%dx%d|res=%d|%.2f MiB|ticks=%d|clear=%d|"
                        "tread %.1fs (%d ulp)|cover %.1fs (%d ulp)|"
                        "trample %.1fs of which fade %.1fs|"
                        "texel %.4f cells|skirt %.3f cells|err=0x%x\n",
                g_crushW, g_crushH, g_crushRes,
                (double)g_crushW * g_crushH * GRASS_CRUSH_BPT / (1024.0 * 1024.0),
                nticks, clearFirst,
                1.0 / (sTread * GRASS_CRUSH_TICKS_HZ), (int)(sTread * 2048.0f + 0.5f),
                1.0 / (sCover * GRASS_CRUSH_TICKS_HZ), (int)(sCover * 2048.0f + 0.5f),
                (double)grass_crush_trample_life(), (double)grass_crush_trample_fade(),
                (double)texel, (double)skirt, (unsigned)glGetError());
    }
    return 1;
}
