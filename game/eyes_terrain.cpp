/* eyes_terrain.cpp -- drawing the ground and cliffs.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

float g_treeCullX0 = 0.0f, g_treeCullX1 = 0.0f;
float g_treeCullZ0 = 0.0f, g_treeCullZ1 = 0.0f;
bool  g_treeCullValid = false;
float g_treeCullPad = 0.0f;
int g_nTreeLit = 0, g_nTreeLitCut = 0;
int g_nTreeNrm = 0, g_nTreeNrmCut = 0;
int g_nTreeSun = 0, g_nTreeSunCut = 0;
int g_nTreeRefl = 0, g_nTreeReflCut = 0;
float g_castBoxSun[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
float g_castBoxRefl[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
int   g_castBoxSunOn = 0, g_castBoxReflOn = 0;

void tree3d_cull_bounds(int fbw, int fbh)
{
    float xz = 0.0f, y = 0.0f;
    tree3d_reach(&xz, &y);
    g_treeCullPad = xz + 2.0f;      /* the ground box's own float-slop margin, kept */
    g_treeCullValid = view_plane_box(fbw, fbh, g_terrainHBot - 0.02f,
                                     g_terrainHTop + y,
                                     &g_treeCullX0, &g_treeCullX1,
                                     &g_treeCullZ0, &g_treeCullZ1);
}

/* THE TERRAIN COLOUR PIPE, and why it is not one texture unit any more.
 *
 * The cartridge's ground combiner (G_SETCOMBINE 0xFC15982B / 0x4433FFFF at ROM
 * 0x19A5AC, under G_CYC_1CYCLE from ROM 0x19C3C0) is
 *
 *     out_c = clamp8( ((TEXEL0_c - tint_c) * lit + 0x80) >> 8 )
 *
 * per channel, where tint is the vertex RGB (the CM layer, terrain_tint) and lit is
 * the vertex ALPHA (the per-corner light, terrain_shade). It SUBTRACTS before it
 * modulates, and the subtracted amount does not depend on the texel.
 *
 * CAN IT FOLD INTO THE PER-VERTEX COLOUR WE ALREADY SEND? No, and the arithmetic
 * says so in one line. GL_MODULATE with a per-vertex colour C gives out = T * C.
 * Matching the console needs
 *
 *     T * C = (T - tint) * lit / 256      =>      C = lit/256 - (tint * lit) / (256 * T)
 *
 * and C would then be a function of the TEXEL, which a vertex colour cannot be. The
 * subtracted term is a constant offset, not a scale, so no choice of vertex colour
 * reproduces it on any texel but one. The fold would be exact and free; it is simply
 * not available. So the pass costs a second texture env stage:
 *
 *     unit 0  GL_COMBINE  RGB   = GL_SUBTRACT (TEXTURE, PRIMARY_COLOR)   -> T - tint
 *                         ALPHA = GL_REPLACE  (TEXTURE)                  -> the water hole
 *     unit 1  GL_COMBINE  RGB   = GL_MODULATE (PREVIOUS, PRIMARY_COLOR alpha) -> * lit
 *                         ALPHA = GL_REPLACE  (PREVIOUS)
 *
 * with the vertex colour carrying tint in RGB and lit in ALPHA. That is the RDP's
 * structure one for one, including the clamp: GL clamps GL_SUBTRACT to [0,1] and the
 * RDP clamps (A-B)*C at the cycle output, and since lit >= 0 a negative difference
 * lands on zero either way. Unit 1 samples nothing; it is bound to the same atlas
 * only because a texture env stage has to be enabled to apply.
 *
 * THE ONE REMAINING DEVIATION, stated rather than hidden: the RDP's multiplier is
 * /256 with a +0x80 round, GL's is /255. That is a sub-level difference (at most one
 * output level) and it is NOT new -- the plain modulate this replaces had exactly the
 * same /255, so nothing about the tint made it worse. Registered in known-gap notes.
 *
 * TIER 1: this is the one place where the Voodoo 2 is BETTER than GL fixed function.
 * Glide's colour combine has the form natively, in ONE TMU and one pass:
 *     grColorCombine(GR_COMBINE_FUNCTION_SCALE_OTHER_MINUS_LOCAL,
 *                    GR_COMBINE_FACTOR_LOCAL_ALPHA,
 *                    GR_COMBINE_LOCAL_ITERATED, GR_COMBINE_OTHER_TEXTURE, FXFALSE)
 * = (texture - iterated_rgb) * iterated_alpha, which IS the cartridge's arm. See
 * docs/tier1-gap.md. */
/* WHICH TERRAIN ATLAS IS DRAWING. One place, so the draw and the two script verbs that
   report UVs can never disagree about what is on screen. Falls back to the cartridge's
   whenever the DOS one is absent -- a pre-PKG pack, or SNOW and SAND, which have no DOS
   original at all. Both atlases are the same size and the same packing, so every cell's
   UVs address either one and nothing else in the draw changes. */
/* BUILD THE REMASTER'S ATLAS, once, the first time the player asks to see it.
 *
 * Synchronous, and it stalls for about two and a half seconds on the frame they choose
 * it. That is deliberate: it happens where the game already pauses to load, it happens
 * once per theater per session, and a background thread for a thing that runs at most
 * three times a session is machinery nobody would be able to test. If the build fails --
 * no install, an install that has been deleted since the dialog last looked, an archive
 * we cannot read -- it says so once and the DOS atlas keeps drawing.
 *
 * WHAT IT DOES NOT DO IS SHIP ANY OF IT. The atlas exists in memory and in the driver
 * for as long as the mission is loaded, and nowhere else. Nothing is written to disk.
 */
/* The radar's third triple, averaged over a built sheet, so the map agrees with the
   ground the moment the ground changes. Same rule as the other two. */
void terrain_remaster_radar(const RtAtlas& a)
{
    for (size_t i = 0; i < g_pack.cell.size(); i++) {
        PackCell& c = g_pack.cell[i];
        const int t0 = (int)(c.u0 * (float)a.uw + 0.5f), t1 = (int)(c.u1 * (float)a.uw + 0.5f);
        const int s0 = (int)(c.v0 * (float)a.uh + 0.5f), s1 = (int)(c.v1 * (float)a.uh + 0.5f);
        const int xa = t0 < t1 ? t0 : t1, xb = t0 < t1 ? t1 : t0;
        const int ya = s0 < s1 ? s0 : s1, yb = s0 < s1 ? s1 : s0;
        long ar = 0, ag = 0, ab = 0, an = 0;
        for (int y = ya; y < yb; y += 8) {
            if (y < 0 || y >= a.h) continue;
            for (int x = xa; x < xb; x += 8) {
                const unsigned char* q;
                if (x < 0 || x >= a.w) continue;
                q = a.rgba + ((size_t)y * a.w + x) * 4;
                if (q[3] < 128) continue;                    /* water hole */
                ar += q[0]; ag += q[1]; ab += q[2]; an++;
            }
        }
        if (an > 0) {
            c.avg[FX_TEX_REMASTER][0] = (unsigned char)(ar / an);
            c.avg[FX_TEX_REMASTER][1] = (unsigned char)(ag / an);
            c.avg[FX_TEX_REMASTER][2] = (unsigned char)(ab / an);
        }
    }
}

/* The detail scale the experimental cells are built at, from what this GPU can hold.
   Main thread only: it asks GL. */
void terrain_remaster_scale(int mode)
{
    rt_generated_temperate_on = mode;
    if (mode && !strcmp(g_pack.theater, "TEMPERAT")) {
        GLint maxTexture = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
        rt_detail_scale = maxTexture >= 16384 ? RT_K_DETAIL
                        : maxTexture >= 8192 ? 9 : RT_K_BASE;
        fprintf(stderr, "remaster: experimental 256px cells in %dpx atlas slots (GPU max %d)\n",
                TT_TS * rt_detail_scale, (int)maxTexture);
    }
}

SDL_Thread*  g_rtpThread = NULL;
SDL_atomic_t g_rtpDone;
RtAtlas      g_rtpAtlas;
int          g_rtpOk = 0;
int          g_rtpMode = -1;
char         g_rtpDir[RM_PATH_MAX];
char         g_rtpTheater[16];
char         g_rtpScen[20];
int          g_rtpTried = 0;
char         g_rtpTriedScen[20] = "";
GLuint       g_rtpTex = 0;
int          g_rtpRow = -1;
int          g_rtpFrames = 0;
int          g_rtpAllow = -1;
int g_bootAutomated = -1;
bool g_rtpAsked = false;

bool enh_ahead_on(void)
{
    if (g_fx.enabled) return false;              /* Enhanced is on screen: it builds its own */
    /* (asked at loading, before a script's options are known, so the run's own kind is
       taken from game_boot rather than from the script) */
    if (g_bootAutomated == 1 && !g_rtpAsked) return false;
    if (g_rtpAllow < 0) g_rtpAllow = opt_run_is_automated() ? 0 : 1;
    if (g_rtpAllow != 1) return false;
    if (g_raModule && !(g_pack.theater[0] == 'R' && g_pack.theater[1] == 'A')) return false;
    return true;
}

void terrain_remaster_prebuild_stop(void)
{
    terrain_remaster_prebuild_join();
    if (g_rtpTex) { glDeleteTextures(1, &g_rtpTex); g_rtpTex = 0; }
    rt_atlas_free(&g_rtpAtlas);
    g_rtpOk = 0; g_rtpRow = -1; g_rtpMode = -1;
    SDL_AtomicSet(&g_rtpDone, 0);
    g_rtpFrames = 0;
    g_rtpTriedScen[0] = 0;   /* a restarted mission is a new pack: it gets its own try */
}

/* ONE DRAW FROM A TEXTURE, WITH NOTHING WRITTEN, so the driver makes it resident now
   rather than on the first frame that shows it. For a half-gigabyte sheet that is most
   of a quarter of a second, measured, and the point is to choose when it is paid. */
void terrain_remaster_touch(GLuint tex, const char* why)
{
    const Uint64 t0 = SDL_GetPerformanceCounter();
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex);
    glBegin(GL_TRIANGLES);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(-1.0f, -1.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(-0.99f, -1.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex2f(-1.0f, -0.99f);
    glEnd();
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_TEXTURE_2D);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glFinish();
    fprintf(stderr, "remaster: %s, resident in %.1f ms\n", why,
            (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                / (double)SDL_GetPerformanceFrequency());
}

/* The finished sheet, taken as the pack's Remastered texture: a new GL name, so the one
   the mode in use may be drawing from is never written under it. */
void terrain_remaster_take(GLuint tex, const RtAtlas& a, int mode)
{
    PackTex t;
    memset(&t, 0, sizeof t);
    t.w = a.w; t.h = a.h; t.uw = a.uw; t.uh = a.uh;
    t.gl = tex;
    fx_filter_note(t.gl, GL_NEAREST);   /* the bilinear toggle has to reach it too */
    if (g_pack.terrainTexRemaster >= 0) {
        if (g_pack.tex[g_pack.terrainTexRemaster].gl)
            glDeleteTextures(1, &g_pack.tex[g_pack.terrainTexRemaster].gl);
        g_pack.tex[g_pack.terrainTexRemaster] = t;
    } else {
        g_pack.tex.push_back(t);
        g_pack.terrainTexRemaster = (int)g_pack.tex.size() - 1;
    }
    g_pack.remasterGeneratedMode = mode;
    g_pack.remasterTried = true;
    terrain_remaster_radar(a);
    terrain_remaster_touch(tex, "sheet taken");
}

GLuint terrain_remaster_newtex(int w, int h)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glBindTexture(GL_TEXTURE_2D, 0);
    return t;
}

/* Once a frame, from the frame hook. Starts the build, then feeds the GPU a band. */
void terrain_remaster_prebuild_tick(void)
{
    const int mode = 1;              /* the experimental sheet: generated ground */
    if (g_rtpAllow < 0) g_rtpAllow = opt_run_is_automated() ? 0 : 1;
    if (!g_rtpAllow && !g_rtpThread && g_rtpRow < 0) return;
    if (strcmp(g_rtpTriedScen, g_pack.scen)) {
        terrain_remaster_prebuild_stop();
        g_rtpTried = 0;
        snprintf(g_rtpTriedScen, sizeof g_rtpTriedScen, "%s", g_pack.scen);
    }
    g_rtpFrames++;
    if (!g_rtpTried) {
        /* Wait out the mission's own start, and never when there is nothing to do. */
        if (g_rtpFrames < 10 || g_pack.terrainCart.empty()) return;
        g_rtpTried = 1;
        if (g_pack.terrainTexRemaster >= 0 && g_pack.remasterGeneratedMode == mode) return;
        /* ONLY FOR A RUN THAT ASKS FOR IT. The sheet is the ground only where the art in use
           is the Remastered set, which the Visuals screen no longer offers and a saved file
           can no longer choose (fx_art_withdraw); only the F5 panel's terrain row and a
           command line still can. Built for nobody, it was one block of up to half a
           gigabyte and a texture as large again, held for the mission, on every temperate or
           desert map of a machine with the Collection installed, with nothing drawing from
           it. A set chosen later is built on first use
           (terrain_remaster_ensure), as it always was when no thread could be started. */
        {
            bool wanted = fx_texset_get() == FX_TEX_REMASTER;
            for (int m = 0; m < FX_MODE_COUNT && !wanted; m++)
                wanted = (int)(g_fx.mode_row[m][FXR_TEXSET] + 0.5f) == FX_TEX_REMASTER;
            if (!wanted) return;
        }
        if (!rm_find_install(g_rtpDir, sizeof g_rtpDir)) return;
        if (!strcmp(g_pack.theater, "SNOW") || !strcmp(g_pack.theater, "SAND")) return;
        terrain_remaster_scale(mode);
        snprintf(g_rtpTheater, sizeof g_rtpTheater, "%s", g_pack.theater);
        snprintf(g_rtpScen, sizeof g_rtpScen, "%s", g_pack.scen);
        g_rtpMode = mode;
        g_rtpOk = 0;
        memset(&g_rtpAtlas, 0, sizeof g_rtpAtlas);
        SDL_AtomicSet(&g_rtpDone, 0);
        g_rtpThread = SDL_CreateThread(terrain_remaster_prebuild_run, "rtprebuild", NULL);
        fprintf(stderr, "remaster: building the experimental ground in the background\n");
        if (!g_rtpThread) { fprintf(stderr, "remaster: no thread, so it waits for first use\n"); }
        return;
    }
    if (g_rtpThread && SDL_AtomicGet(&g_rtpDone)) {
        terrain_remaster_prebuild_join();
        if (!g_rtpOk) { fprintf(stderr, "remaster: the background build failed\n"); return; }
        g_rtpTex = terrain_remaster_newtex(g_rtpAtlas.w, g_rtpAtlas.h);
        terrain_remaster_touch(g_rtpTex, "empty sheet");
        g_rtpRow = 0;
    }
    if (g_rtpRow >= 0 && g_rtpTex) {
        /* 256 rows a frame: 16 MB of a 16384 wide sheet, a millisecond or two. */
        const int band = 256;
        const int rows = (g_rtpRow + band <= g_rtpAtlas.h) ? band : g_rtpAtlas.h - g_rtpRow;
        glBindTexture(GL_TEXTURE_2D, g_rtpTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, g_rtpRow, g_rtpAtlas.w, rows, GL_RGBA,
                        GL_UNSIGNED_BYTE, g_rtpAtlas.rgba + (size_t)g_rtpRow * g_rtpAtlas.w * 4);
        glBindTexture(GL_TEXTURE_2D, 0);
        g_rtpRow += rows;
        if (g_rtpRow >= g_rtpAtlas.h) {
            terrain_remaster_take(g_rtpTex, g_rtpAtlas, g_rtpMode);
            fprintf(stderr, "remaster: %s atlas %dx%d ready ahead of time, %d tiles placed\n",
                    g_rtpTheater, g_rtpAtlas.w, g_rtpAtlas.h, g_rtpAtlas.placed);
            g_rtpTex = 0;
            g_rtpRow = -1;
            rt_atlas_free(&g_rtpAtlas);
        }
    }
}

void terrain_remaster_ensure(void)
{
    char dir[RM_PATH_MAX];
    RtAtlas a;
    const int mode = g_fx.experimental_textures ? 1 : 0;

    /* A BACKGROUND BUILD IN FLIGHT is joined first, never raced: the two share the
       scale globals. If it built the sheet this mode wants, it is finished here, all at
       once, which is still the cost of an upload and not of a build. */
    if (g_rtpThread || g_rtpRow >= 0) {
        terrain_remaster_prebuild_join();
        if (g_rtpOk && g_rtpMode == mode && !strcmp(g_rtpScen, g_pack.scen)
            && !(g_pack.terrainTexRemaster >= 0 && g_pack.remasterGeneratedMode == mode)) {
            if (!g_rtpTex) g_rtpTex = terrain_remaster_newtex(g_rtpAtlas.w, g_rtpAtlas.h);
            const int from = g_rtpRow >= 0 ? g_rtpRow : 0;
            glBindTexture(GL_TEXTURE_2D, g_rtpTex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, from, g_rtpAtlas.w, g_rtpAtlas.h - from, GL_RGBA,
                            GL_UNSIGNED_BYTE, g_rtpAtlas.rgba + (size_t)from * g_rtpAtlas.w * 4);
            glBindTexture(GL_TEXTURE_2D, 0);
            terrain_remaster_take(g_rtpTex, g_rtpAtlas, mode);
            g_rtpTex = 0;
        } else if (g_rtpTex) {
            glDeleteTextures(1, &g_rtpTex);
            g_rtpTex = 0;
        }
        g_rtpRow = -1;
        rt_atlas_free(&g_rtpAtlas);
    }

    if (g_pack.terrainTexRemaster >= 0 && g_pack.remasterGeneratedMode == mode) return;
    if (g_pack.terrainTexRemaster < 0 && g_pack.remasterTried) return;
    g_pack.remasterTried = true;                       /* one attempt per pack, success or not */
    if (g_pack.terrainCart.empty()) return;
    if (!rm_find_install(dir, sizeof dir)) {
        fprintf(stderr, "remaster: no Command & Conquer Remastered Collection found; "
                        "keeping the DOS terrain art\n");
        return;
    }
    terrain_remaster_scale(mode);
    if (!rt_build_atlas(dir, g_pack.theater, &g_pack.terrainCart[0],
                        g_pack.terrainCartW, g_pack.terrainCartH, &a))
        return;

    {
        PackTex t;
        memset(&t, 0, sizeof t);
        t.w = a.w; t.h = a.h; t.uw = a.uw; t.uh = a.uh;
        if (g_pack.terrainTexRemaster >= 0)
            t.gl = g_pack.tex[g_pack.terrainTexRemaster].gl;
        else glGenTextures(1, &t.gl);
        glBindTexture(GL_TEXTURE_2D, t.gl);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
        fx_filter_note(t.gl, GL_NEAREST);   /* the bilinear toggle has to reach it too */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.w, t.h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, a.rgba);
        glBindTexture(GL_TEXTURE_2D, 0);
        if (g_pack.terrainTexRemaster >= 0)
            g_pack.tex[g_pack.terrainTexRemaster] = t;
        else {
            g_pack.tex.push_back(t);
            g_pack.terrainTexRemaster = (int)g_pack.tex.size() - 1;
        }
        g_pack.remasterGeneratedMode = mode;
    }

    terrain_remaster_radar(a);
    rt_atlas_free(&a);
}

void terrain_enh_ensure(void)
{
    RtAtlas a;
    if (g_pack.terrainTexEnh >= 0 || g_pack.enhTried) return;
    g_pack.enhTried = true;
    if (g_pack.terrainCart.empty()) return;
    const Uint64 t0 = SDL_GetPerformanceCounter();
    if (!rt_build_atlas_enh(g_pack.theater, &g_pack.terrainCart[0], g_pack.terrainCartW,
                            g_pack.terrainCartH,
                            g_pack.terrainDos.empty() ? NULL : &g_pack.terrainDos[0],
                            g_pack.terrainDosW, g_pack.terrainDosH, &a)) {
        fprintf(stderr, "enhanced terrain: none for %s; the 1995 art draws\n", g_pack.theater);
        return;
    }
    water_static_atlas_prepare(a);
    PackTex t;
    memset(&t, 0, sizeof t);
    t.w = a.w; t.h = a.h; t.uw = a.uw; t.uh = a.uh;
    glGenTextures(1, &t.gl);
    glBindTexture(GL_TEXTURE_2D, t.gl);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
    fx_filter_note(t.gl, GL_NEAREST);   /* the bilinear toggle has to reach it too */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, t.w, t.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, a.rgba);
    glBindTexture(GL_TEXTURE_2D, 0);
    g_pack.tex.push_back(t);
    g_pack.terrainTexEnh = (int)g_pack.tex.size() - 1;
    /* the radar's fourth triple, from the sheet itself */
    for (size_t i = 0; i < g_pack.cell.size(); i++) {
        PackCell& c = g_pack.cell[i];
        const int xa = (int)(fminf(c.u0, c.u1) * (float)a.uw + 0.5f), xb = (int)(fmaxf(c.u0, c.u1) * (float)a.uw + 0.5f);
        const int ya = (int)(fminf(c.v0, c.v1) * (float)a.uh + 0.5f), yb = (int)(fmaxf(c.v0, c.v1) * (float)a.uh + 0.5f);
        long ar = 0, ag = 0, ab = 0, an = 0;
        for (int y = ya; y < yb; y += 8) {
            if (y < 0 || y >= a.h) continue;
            for (int x = xa; x < xb; x += 8) {
                if (x < 0 || x >= a.w) continue;
                const unsigned char* q = a.rgba + ((size_t)y * a.w + x) * 4;
                if (q[3] < 128) continue;                    /* water hole */
                ar += q[0]; ag += q[1]; ab += q[2]; an++;
            }
        }
        if (an > 0) {
            c.avg[FX_TEX_ENH][0] = (unsigned char)(ar / an);
            c.avg[FX_TEX_ENH][1] = (unsigned char)(ag / an);
            c.avg[FX_TEX_ENH][2] = (unsigned char)(ab / an);
        }
    }
    /* the variants, by bank slot */
    g_pack.enhVar.clear();
    if (a.nvar > 0) {
        int nslots = 0;
        const TtSlot* tab = tt_table(g_pack.theater, &nslots);
        const int pitch = a.uw / TT_COLS, rows = a.uh / pitch;
        g_pack.enhVar.assign((size_t)nslots, EnhVar());
        for (int s = 0; s < nslots; s++)
            if (tab[s].slot < (unsigned)nslots) g_pack.enhVar[tab[s].slot].icon = tab[s].icon;
        for (int e = 0; e < a.nvar; e++) {
            const int* v = a.var + (size_t)e * RT_VAR_INTS;
            if (v[0] < 0 || v[0] >= nslots || v[1] < 1 || v[1] > 2) continue;
            EnhVar& ev = g_pack.enhVar[v[0]];
            ev.has |= (unsigned char)(1 << v[1]);
            ev.w = (unsigned char)v[2]; ev.h = (unsigned char)v[3];
            ev.du[v[1]] = (float)(v[4] % TT_COLS - v[0] % TT_COLS) / (float)TT_COLS;
            ev.dv[v[1]] = (float)(v[4] / TT_COLS - v[0] / TT_COLS) / (float)rows;
        }
    }
    rt_atlas_free(&a);
    fprintf(stderr, "enhanced terrain: %s sheet ready in %.0f ms\n", g_pack.theater,
            (double)(SDL_GetPerformanceCounter() - t0) * 1000.0 / (double)SDL_GetPerformanceFrequency());
}

/* WHICH PAINTING OF A PIECE A CELL DRAWS on the Enhanced sheet: 0 the first, 1 or 2 a
   variant (EnhVar). The 1995 maps lay a cliff piece beside a copy of itself in about a
   seventh of its placements, and one painting twice in a row repeats exactly at map scale.
   The choice is by PLACEMENT: the placement's corner (the cell less its icon's place in
   the template), counted in template widths and heights, x + 2y modulo 3. Two copies side
   by side, or one above the other, differ by 1 or 2 and so never draw the same painting,
   nor do two copies one piece apart; every cell of one placement draws the same one. A
   piece without that variant draws its first painting. OPENCNC3D_TERRAINVAR=off draws the
   first painting everywhere. */
bool enh_variants_off(void)
{
    static int off = -1;
    if (off < 0) { const char* e = getenv("OPENCNC3D_TERRAINVAR"); off = (e && !strcmp(e, "off")) ? 1 : 0; }
    return off != 0;
}

int terrain_atlas_index(void)
{
    const int drawn = terrain_texset_drawn();
    if (drawn == FX_TEX_ENH && g_pack.terrainTexEnh >= 0
        && g_pack.terrainTexEnh < (int)g_pack.tex.size())
        return g_pack.terrainTexEnh;
    if (drawn == FX_TEX_REMASTER && g_pack.terrainTexRemaster >= 0
        && g_pack.terrainTexRemaster < (int)g_pack.tex.size())
        return g_pack.terrainTexRemaster;
    if (drawn == FX_TEX_DOS && g_pack.terrainTexDos >= 0
        && g_pack.terrainTexDos < (int)g_pack.tex.size())
        return g_pack.terrainTexDos;
    /* The cartridge index is bounds-checked too, and has never been. Every caller
       dereferences the answer immediately, so an index out of range on a truncated or
       hand-made pack is a read off the end of a vector rather than a missing texture.
       Clamping to 0 draws the wrong sheet, which is visible; reading past the end is
       not. */
    if (g_pack.terrainTex >= 0 && g_pack.terrainTex < (int)g_pack.tex.size())
        return g_pack.terrainTex;
    return 0;
}

GLuint g_cliffHeightTex = 0, g_cliffNormalTex = 0, g_roadRoughnessTex = 0,
              g_cliffReliefProg = 0;
bool g_cliffReliefTried = false;
bool g_cliffReliefSlot[TT_TEMPERAT_SLOTS];
bool g_roadReliefSlot[TT_TEMPERAT_SLOTS];
bool g_shoreReliefSlot[TT_TEMPERAT_SLOTS];
bool g_bridgeReliefSlot[TT_TEMPERAT_SLOTS];
bool g_riverReliefSlot[TT_TEMPERAT_SLOTS];
float g_cliffHeightScale = 0.25f;

bool cliff_relief_pack(const char* path, const char* magic, size_t header,
                              std::vector<unsigned char>& out)
{
    if (!path) return false;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END)) {
        fclose(f); return false;
    }
    long size = ftell(f);
    if (size < (long)header || size > 64L * 1024 * 1024) {
        fclose(f); return false;
    }
    rewind(f);
    out.resize((size_t)size);
    bool ok = fread(&out[0], 1, out.size(), f) == out.size();
    fclose(f);
    if (!ok || memcmp(&out[0], magic, 8) || rt_le32(&out[8]) != 2) return false;
    return true;
}

const char* CLIFF_RELIEF_VS =
    "#version 120\n"
    "uniform sampler2D uHeight; uniform float uHeightScale;\n"
    "uniform float uSlot, uFlip; uniform vec4 uNeighbors, uNeighborFlips;\n"
    "varying vec2 vColorUV, vHeightUV, vLocal; varying vec4 vColor;\n"
    "varying vec3 vBaseNormal, vWorld;\n"
    "vec2 orient(vec2 p, float f) {\n"
    "  if (mod(f,2.0) > 0.5) p.x = 1.0-p.x;\n"
    "  if (f > 1.5) p.y = 1.0-p.y; return p;\n"
    "}\n"
    "vec2 atlasUV(float slot, vec2 p, float flip) {\n"
    "  return (vec2(mod(slot,32.0),floor(slot/32.0))*256.0 + vec2(0.5)\n"
    "          + orient(p,flip)*255.0)/8192.0;\n"
    "}\n"
    "float sampleH(float slot, vec2 p, float flip) {\n"
    "  return texture2D(uHeight, atlasUV(slot,p,flip)).r;\n"
    "}\n"
    "void main() {\n"
    "  vec2 q = gl_MultiTexCoord2.xy;\n"
    "  vec2 hu = atlasUV(uSlot,q,uFlip);\n"
    "  float h = texture2D(uHeight, hu).r;\n"
    "  const float mid = 128.0/255.0, w = 0.14;\n"
    "  if (q.x < w) {\n"
    "    float t = mid;\n"
    "    if (uNeighbors.x >= 0.0) t = 0.5*(sampleH(uSlot,vec2(w,q.y),uFlip)\n"
    "                       +sampleH(uNeighbors.x,vec2(1.0-w,q.y),uNeighborFlips.x));\n"
    "    t = mix(mid,t,smoothstep(0.0,w,min(q.y,1.0-q.y)));\n"
    "    h = mix(t,h,smoothstep(0.0,w,q.x));\n"
    "  }\n"
    "  if (q.x > 1.0-w) {\n"
    "    float t = mid;\n"
    "    if (uNeighbors.y >= 0.0) t = 0.5*(sampleH(uSlot,vec2(1.0-w,q.y),uFlip)\n"
    "                       +sampleH(uNeighbors.y,vec2(w,q.y),uNeighborFlips.y));\n"
    "    t = mix(mid,t,smoothstep(0.0,w,min(q.y,1.0-q.y)));\n"
    "    h = mix(t,h,smoothstep(0.0,w,1.0-q.x));\n"
    "  }\n"
    "  if (q.y < w) {\n"
    "    float t = mid;\n"
    "    if (uNeighbors.z >= 0.0) t = 0.5*(sampleH(uSlot,vec2(q.x,w),uFlip)\n"
    "                       +sampleH(uNeighbors.z,vec2(q.x,1.0-w),uNeighborFlips.z));\n"
    "    t = mix(mid,t,smoothstep(0.0,w,min(q.x,1.0-q.x)));\n"
    "    h = mix(t,h,smoothstep(0.0,w,q.y));\n"
    "  }\n"
    "  if (q.y > 1.0-w) {\n"
    "    float t = mid;\n"
    "    if (uNeighbors.w >= 0.0) t = 0.5*(sampleH(uSlot,vec2(q.x,1.0-w),uFlip)\n"
    "                       +sampleH(uNeighbors.w,vec2(q.x,w),uNeighborFlips.w));\n"
    "    t = mix(mid,t,smoothstep(0.0,w,min(q.x,1.0-q.x)));\n"
    "    h = mix(t,h,smoothstep(0.0,w,1.0-q.y));\n"
    "  }\n"
    "  vec4 p = gl_Vertex; p.y += (h - 128.0/255.0) * (uHeightScale*255.0/127.0);\n"
    "  gl_Position = gl_ModelViewProjectionMatrix * p;\n"
    "  vColorUV = gl_MultiTexCoord0.xy; vHeightUV = hu; vLocal = q;\n"
    "  vBaseNormal = gl_Normal; vWorld = p.xyz; vColor = gl_Color;\n"
    "}\n";

const char* CLIFF_RELIEF_FS =
    "#version 120\n"
    "uniform sampler2D uColorTex, uNormal, uHeight, uRoughness; uniform float uHeightScale; uniform int uNormalPass; uniform int uTinted, uRoad, uShore, uBridge;\n"
    "varying vec2 vColorUV, vHeightUV, vLocal; varying vec4 vColor;\n"
    "varying vec3 vBaseNormal, vWorld;\n"
    "void main() {\n"
    "  if (uShore != 0 && texture2D(uColorTex,vColorUV).a < 0.5) discard;\n"
    "  if (uNormalPass != 0) {\n"
    "    float lift = (texture2D(uHeight,vHeightUV).r-128.0/255.0)*(255.0/127.0);\n"
    "    float rough = texture2D(uRoughness,vHeightUV).r;\n"
    "    float roadMix = uRoad != 0 ? 1.0 : (uBridge != 0 ? 1.0-smoothstep(0.82,0.98,rough) : 0.0);\n"
    "    float raised = smoothstep(0.08,0.45,lift), gravel = smoothstep(0.01,0.04,-lift);\n"
    "    float stone = mix(raised,gravel,roadMix);\n"
    "    vec3 detail = texture2D(uNormal, vHeightUV).rgb * 2.0 - 1.0;\n"
    "    float k = mix(1.0,clamp(uHeightScale/0.36,0.0,1.67),roadMix);\n"
    "    detail = normalize(vec3(detail.x*k,detail.y,detail.z*k));\n"
    "    vec3 base = normalize(vBaseNormal);\n"
    "    vec3 n = normalize(vec3(base.x + detail.x, base.y + detail.y - 1.0, base.z + detail.z));\n"
    "    vec3 geom = normalize(cross(dFdx(vWorld),dFdy(vWorld)));\n"
    "    if (geom.y < 0.0) geom = -geom;\n"
    "    float border = min(min(vLocal.x,1.0-vLocal.x),min(vLocal.y,1.0-vLocal.y));\n"
    "    vec3 roadN = normalize(mix(base,n,smoothstep(0.0,0.016,border)));\n"
    "    vec3 rockN = normalize(mix(geom,n,smoothstep(0.06,0.16,border)));\n"
    "    n = normalize(mix(rockN,roadN,roadMix));\n"
    "    n = normalize(mix(base,n,stone));\n"
    "    float wet = mix(1.0,0.76+0.06*rough,step(0.45,gravel));\n"
    "    float material = mix(1.0-0.08*raised,wet,roadMix);\n"
    "    gl_FragColor = vec4(n * 0.5 + 0.5, material); return;\n"
    "  }\n"
    "  vec4 t = texture2D(uColorTex, vColorUV);\n"
    "  if (t.a < 0.5) discard;\n"
    "  vec3 rgb = (uTinted != 0) ? max(t.rgb-vColor.rgb, vec3(0.0))*vColor.a : t.rgb*vColor.rgb;\n"
    "  gl_FragColor = vec4(rgb, t.a);\n"
    "}\n";

/* ---- THE SAME RELIEF, BY PARALLAX OCCLUSION MAPPING --------------------------------
 *
 *  WHY. The geometric relief draws every cliff and road cell as a 24x24 lattice, about
 *  1,150 triangles whose vertices each read the height map, three to five times a frame
 *  (colour, ground normals, sun casters, reflection), with the lattice's colours rebuilt
 *  on the CPU for every pass. Measured on SCG01EA at 1920x1080: 29.2 ms a frame with it,
 *  20.7 without. The parallax path draws each such cell as the two triangles the plain
 *  ground uses and finds the relief per PIXEL instead: the fragment walks its own view
 *  ray down through the same height map until the ray passes under the surface, and
 *  takes the colour and the normal from where it went under. The work is per covered
 *  pixel and a handful of texture reads, not per vertex and per pass.
 *
 *  WHAT IT GIVES UP, and it is the standard trade: the silhouette is the flat cell's, the
 *  depth written is the flat cell's (so a unit standing against a rock is sorted by the
 *  ground, not the rock), and the rock casts no sun shadow of its own shape (the steep
 *  base cells still cast as the plain ground does). The shading, the texture detail and
 *  the apparent depth of the rock are the same height and normal maps, sampled with the
 *  same neighbour blend at the tile edges as the geometric path's vertex stage.
 *
 *  THE HEIGHT IS ALONG THE WORLD'S UP, exactly as the geometric path moves its vertices,
 *  so the march is in world units: a point on the view ray at height H over the base is
 *  offset in the cell by H * V.xz / V.y. The steps are a dial, experimental_relief_steps.
 * ---------------------------------------------------------------------------------- */
const char* CLIFF_POM_VS =
    "#version 120\n"
    "varying vec2 vColorUV, vLocal; varying vec4 vColor;\n"
    "varying vec3 vBaseNormal, vWorld;\n"
    "void main() {\n"
    "  gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex;\n"
    "  vColorUV = gl_MultiTexCoord0.xy; vLocal = gl_MultiTexCoord2.xy;\n"
    "  vBaseNormal = gl_Normal; vWorld = gl_Vertex.xyz; vColor = gl_Color;\n"
    "}\n";

const char* CLIFF_POM_FS =
    "#version 120\n"
    "uniform sampler2D uColorTex, uNormal, uHeight, uRoughness;\n"
    "uniform float uHeightScale, uSteps; uniform int uNormalPass, uTinted, uRoad, uShore, uBridge;\n"
    "uniform float uSlot, uFlip; uniform vec4 uNeighbors, uNeighborFlips, uUV;\n"
    "uniform vec4 uNUV[4];\n"
    "uniform vec3 uCam;\n"
    "varying vec2 vColorUV, vLocal; varying vec4 vColor;\n"
    "varying vec3 vBaseNormal, vWorld;\n"
    "vec2 orient(vec2 p, float f) {\n"
    "  if (mod(f,2.0) > 0.5) p.x = 1.0-p.x;\n"
    "  if (f > 1.5) p.y = 1.0-p.y; return p;\n"
    "}\n"
    "vec2 atlasUV(float slot, vec2 p, float flip) {\n"
    "  return (vec2(mod(slot,32.0),floor(slot/32.0))*256.0 + vec2(0.5)\n"
    "          + orient(p,flip)*255.0)/8192.0;\n"
    "}\n"
    "float sampleH(float slot, vec2 p, float flip) {\n"
    "  return texture2D(uHeight, atlasUV(slot,p,flip)).r;\n"
    "}\n"
    /* the geometric path's vertex-stage blend, verbatim: toward the neighbour's edge
       height over the outer 0.14 of the cell, and toward mid where there is none */
    "float heightAt(vec2 q) {\n"
    "  float h = sampleH(uSlot, q, uFlip);\n"
    "  const float mid = 128.0/255.0, w = 0.14;\n"
    "  if (q.x < w) { float t = mid;\n"
    "    if (uNeighbors.x >= 0.0) t = 0.5*(sampleH(uSlot,vec2(w,q.y),uFlip)+sampleH(uNeighbors.x,vec2(1.0-w,q.y),uNeighborFlips.x));\n"
    "    t = mix(mid,t,smoothstep(0.0,w,min(q.y,1.0-q.y))); h = mix(t,h,smoothstep(0.0,w,q.x)); }\n"
    "  if (q.x > 1.0-w) { float t = mid;\n"
    "    if (uNeighbors.y >= 0.0) t = 0.5*(sampleH(uSlot,vec2(1.0-w,q.y),uFlip)+sampleH(uNeighbors.y,vec2(w,q.y),uNeighborFlips.y));\n"
    "    t = mix(mid,t,smoothstep(0.0,w,min(q.y,1.0-q.y))); h = mix(t,h,smoothstep(0.0,w,1.0-q.x)); }\n"
    "  if (q.y < w) { float t = mid;\n"
    "    if (uNeighbors.z >= 0.0) t = 0.5*(sampleH(uSlot,vec2(q.x,w),uFlip)+sampleH(uNeighbors.z,vec2(q.x,1.0-w),uNeighborFlips.z));\n"
    "    t = mix(mid,t,smoothstep(0.0,w,min(q.x,1.0-q.x))); h = mix(t,h,smoothstep(0.0,w,q.y)); }\n"
    "  if (q.y > 1.0-w) { float t = mid;\n"
    "    if (uNeighbors.w >= 0.0) t = 0.5*(sampleH(uSlot,vec2(q.x,1.0-w),uFlip)+sampleH(uNeighbors.w,vec2(q.x,w),uNeighborFlips.w));\n"
    "    t = mix(mid,t,smoothstep(0.0,w,min(q.x,1.0-q.x))); h = mix(t,h,smoothstep(0.0,w,1.0-q.y)); }\n"
    "  return h;\n"
    "}\n"
    /* PAST THE CELL'S EDGE THE RAY GOES ON INTO THE NEIGHBOUR, on the neighbour's own tile:
       clamping it at the edge instead smeared the edge texel along the rest of the march,
       which showed as streaks down every tall rock that stood near a cell boundary.
       k: 0 this cell, 1 left, 2 right, 3 north, 4 south; p is the point in that cell. */
    "int cellOf(vec2 q, out vec2 p) {\n"
    "  p = q;\n"
    "  if (q.x < 0.0) { p = vec2(q.x+1.0, clamp(q.y,0.0,1.0)); return 1; }\n"
    "  if (q.x > 1.0) { p = vec2(q.x-1.0, clamp(q.y,0.0,1.0)); return 2; }\n"
    "  if (q.y < 0.0) { p = vec2(q.x, q.y+1.0); return 3; }\n"
    "  if (q.y > 1.0) { p = vec2(q.x, q.y-1.0); return 4; }\n"
    "  return 0;\n"
    "}\n"
    "float nSlot(int k) { return k==1 ? uNeighbors.x : k==2 ? uNeighbors.y : k==3 ? uNeighbors.z : uNeighbors.w; }\n"
    "float nFlip(int k) { return k==1 ? uNeighborFlips.x : k==2 ? uNeighborFlips.y : k==3 ? uNeighborFlips.z : uNeighborFlips.w; }\n"
    "float heightFar(vec2 q) {\n"
    "  vec2 p; int k = cellOf(q, p);\n"
    "  if (k == 0) return heightAt(q);\n"
    "  float s = nSlot(k);\n"
    "  return s >= 0.0 ? sampleH(s, p, nFlip(k)) : 128.0/255.0;\n"
    "}\n"
    "void main() {\n"
    "  const float mid = 128.0/255.0;\n"
    "  float S = uHeightScale*255.0/127.0;\n"
    "  vec2 q0 = clamp(vLocal, 0.0, 1.0);\n"
    "  vec3 V = normalize(uCam - vWorld);\n"
    "  vec2 shift = V.xz / max(V.y, 0.2);\n"
    "  float top = (1.0-mid)*S, bot = -mid*S;\n"
    "  float n = max(uSteps, 2.0);\n"
    "  float dH = (top-bot)/n;\n"
    "  float H = top;\n"
    "  float d = (heightFar(q0+shift*H)-mid)*S;\n"
    "  float pH = H, pD = d;\n"
    "  for (int i = 0; i < 64; i++) {\n"
    "    if (float(i) >= n || H <= d) break;\n"
    "    pH = H; pD = d; H -= dH;\n"
    "    d = (heightFar(q0+shift*H)-mid)*S;\n"
    "  }\n"
    "  float a = pH-pD, b = H-d;\n"
    "  float Hh = (H <= d) ? mix(pH, H, a/max(a-b,1e-5)) : H;\n"
    "  vec2 qr = q0+shift*Hh; vec2 q; int kc = cellOf(clamp(qr,-0.999,1.999), q);\n"
    "  float hs = kc == 0 ? uSlot : nSlot(kc), hf = kc == 0 ? uFlip : nFlip(kc);\n"
    "  vec4 rect = kc == 0 ? uUV : uNUV[kc-1];\n"
    "  if (uShore != 0 && texture2D(uColorTex,mix(rect.xy,rect.zw,q)).a < 0.5) discard;\n"
    "  bool flatHit = hs < 0.0;\n"
    "  vec2 hu = atlasUV(max(hs,0.0),q,hf);\n"
    "  if (uNormalPass != 0) {\n"
    "    if (flatHit) { gl_FragColor = vec4(normalize(vBaseNormal)*0.5+0.5, 1.0); return; }\n"
    "    float lift = (texture2D(uHeight,hu).r-128.0/255.0)*(255.0/127.0);\n"
    "    float rough = texture2D(uRoughness,hu).r;\n"
    "    float roadMix = uRoad != 0 ? 1.0 : (uBridge != 0 ? 1.0-smoothstep(0.82,0.98,rough) : 0.0);\n"
    "    float raised = smoothstep(0.08,0.45,lift), gravel = smoothstep(0.01,0.04,-lift);\n"
    "    float stone = mix(raised,gravel,roadMix);\n"
    "    vec3 detail = texture2D(uNormal, hu).rgb * 2.0 - 1.0;\n"
    "    float k = mix(1.0,clamp(uHeightScale/0.36,0.0,1.67),roadMix);\n"
    "    detail = normalize(vec3(detail.x*k,detail.y,detail.z*k));\n"
    "    vec3 base = normalize(vBaseNormal);\n"
    "    vec3 nn = normalize(vec3(base.x + detail.x, base.y + detail.y - 1.0, base.z + detail.z));\n"
    "    float border = min(min(q.x,1.0-q.x),min(q.y,1.0-q.y));\n"
    "    vec3 roadN = normalize(mix(base,nn,smoothstep(0.0,0.016,border)));\n"
    "    vec3 rockN = normalize(mix(base,nn,smoothstep(0.06,0.16,border)));\n"
    "    nn = normalize(mix(rockN,roadN,roadMix));\n"
    "    nn = normalize(mix(base,nn,stone));\n"
    "    float wet = mix(1.0,0.76+0.06*rough,step(0.45,gravel));\n"
    "    float material = mix(1.0-0.08*raised,wet,roadMix);\n"
    "    gl_FragColor = vec4(nn * 0.5 + 0.5, material); return;\n"
    "  }\n"
    "  vec4 t = texture2D(uColorTex, mix(rect.xy, rect.zw, q));\n"
    "  if (t.a < 0.5) discard;\n"
    "  vec3 rgb = (uTinted != 0) ? max(t.rgb-vColor.rgb, vec3(0.0))*vColor.a : t.rgb*vColor.rgb;\n"
    "  gl_FragColor = vec4(rgb, t.a);\n"
    "}\n";

GLuint g_cliffPomProg = 0;
bool   g_cliffPomTried = false;
bool   g_reliefCasterPass = false;

GLuint cliff_pom_prog(void)
{
    if (g_cliffPomTried) return g_cliffPomProg;
    g_cliffPomTried = true;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, CLIFF_POM_VS, "cliff-pom-vs");
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, CLIFF_POM_FS, "cliff-pom-fs");
    if (!vs || !fs) return 0;
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs); fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint linked = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &linked);
    fx_glDeleteShader(vs); fx_glDeleteShader(fs);
    if (!linked) {
        char log[4096]; GLsizei n = 0;
        if (fx_glGetProgramInfoLog) fx_glGetProgramInfoLog(p, (GLsizei)sizeof log, &n, log);
        log[n < (GLsizei)sizeof log ? n : (GLsizei)sizeof log - 1] = 0;
        fprintf(stderr, "FX|program|cliff-pom FAILED TO LINK\n%s\n", log);
        fx_glDeleteProgram(p); return 0;
    }
    g_cliffPomProg = p;
    return p;
}

bool cliff_relief_ensure(void)
{
    if (g_cliffReliefTried) return g_cliffReliefProg != 0;
    if (!fx_gl_ready) return false;
    g_cliffReliefTried = true;
    GLint vertexUnits = 0;
    glGetIntegerv(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, &vertexUnits);
    if (vertexUnits < 2) {
        fprintf(stderr, "cliff relief: GPU has only %d vertex texture units\n", vertexUnits);
        return false;
    }
    g_cliffHeightScale = g_fx.experimental_height;
    const char* scaleEnv = getenv("OPENCNC3D_HEIGHT_SCALE");
    if (scaleEnv && *scaleEnv) {
        g_cliffHeightScale = (float)atof(scaleEnv);
        if (g_cliffHeightScale < 0) g_cliffHeightScale = 0;
        if (g_cliffHeightScale > 0.60f) g_cliffHeightScale = 0.60f;
    }
    const char* cp = rt_override_path("OPENCNC3D_CLIFF_OVERRIDE", "temperate_cliffs_rgb.pack",
        "art/generated/temperate_cliffs/approved_style_v1/cliffs_rgb_color_matched.pack",
        "../art/generated/temperate_cliffs/approved_style_v1/cliffs_rgb_color_matched.pack");
    if (!cp || !rt_override_exists(cp)) return false;
    const char* hp = rt_override_path("OPENCNC3D_HEIGHT_OVERRIDE", "temperate_cliffs_height.pack",
        "art/generated/temperate_cliffs/approved_style_v1/cliffs_height.pack",
        "../art/generated/temperate_cliffs/approved_style_v1/cliffs_height.pack");
    const char* np = rt_override_path("OPENCNC3D_NORMAL_OVERRIDE", "temperate_cliffs_normal.pack",
        "art/generated/temperate_cliffs/approved_style_v1/cliffs_normal.pack",
        "../art/generated/temperate_cliffs/approved_style_v1/cliffs_normal.pack");
    std::vector<unsigned char> height, normal;
    if (!cliff_relief_pack(hp, "C3DHEIGH", RT_CLIFF_HEADER_BYTES, height)
        || !cliff_relief_pack(np, "C3DNORML", RT_CLIFF_HEADER_BYTES, normal)
        || rt_le32(height.data()+8) != 2 || rt_le32(normal.data()+8) != 2) {
        fprintf(stderr, "cliff relief: height or normal pack unavailable\n");
        return false;
    }
    const char* rp = rt_override_path("OPENCNC3D_ROAD_OVERRIDE", "temperate_roads_rgb.pack",
        "art/generated/temperate_roads/approved_style_v1/roads_rgb.pack",
        "../art/generated/temperate_roads/approved_style_v1/roads_rgb.pack");
    const char* rhp = rt_override_path("OPENCNC3D_ROAD_HEIGHT_OVERRIDE", "temperate_roads_height.pack",
        "art/generated/temperate_roads/approved_style_v1/roads_height.pack",
        "../art/generated/temperate_roads/approved_style_v1/roads_height.pack");
    const char* rnp = rt_override_path("OPENCNC3D_ROAD_NORMAL_OVERRIDE", "temperate_roads_normal.pack",
        "art/generated/temperate_roads/approved_style_v1/roads_normal.pack",
        "../art/generated/temperate_roads/approved_style_v1/roads_normal.pack");
    const char* rrp = rt_override_path("OPENCNC3D_ROAD_ROUGHNESS_OVERRIDE", "temperate_roads_roughness.pack",
        "art/generated/temperate_roads/approved_style_v1/roads_roughness.pack",
        "../art/generated/temperate_roads/approved_style_v1/roads_roughness.pack");
    std::vector<unsigned char> roadHeight, roadNormal, roadRoughness;
    bool roads = rp && rt_override_exists(rp)
        && cliff_relief_pack(rhp, "C3DROADH", RT_ROAD_HEADER_BYTES, roadHeight)
        && cliff_relief_pack(rnp, "C3DROADN", RT_ROAD_HEADER_BYTES, roadNormal)
        && cliff_relief_pack(rrp, "C3DROADR", RT_ROAD_HEADER_BYTES, roadRoughness)
        && rt_le32(roadHeight.data()+8) == 2
        && rt_le32(roadNormal.data()+8) == 2
        && rt_le32(roadRoughness.data()+8) == 2;
    const char* sp = rt_override_path("OPENCNC3D_SHORE_OVERRIDE", "temperate_shores_rgb.pack",
        "art/generated/temperate_shores/remastered_style_v1/shores_rgb.pack",
        "../art/generated/temperate_shores/remastered_style_v1/shores_rgb.pack");
    const char* shp = rt_override_path("OPENCNC3D_SHORE_HEIGHT_OVERRIDE", "temperate_shores_height.pack",
        "art/generated/temperate_shores/remastered_style_v1/shores_height.pack",
        "../art/generated/temperate_shores/remastered_style_v1/shores_height.pack");
    const char* snp = rt_override_path("OPENCNC3D_SHORE_NORMAL_OVERRIDE", "temperate_shores_normal.pack",
        "art/generated/temperate_shores/remastered_style_v1/shores_normal.pack",
        "../art/generated/temperate_shores/remastered_style_v1/shores_normal.pack");
    std::vector<unsigned char> shoreHeight, shoreNormal;
    bool shores = sp && rt_override_exists(sp)
        && cliff_relief_pack(shp, "C3DSHORH", RT_SHORE_HEADER_BYTES, shoreHeight)
        && cliff_relief_pack(snp, "C3DSHORN", RT_SHORE_HEADER_BYTES, shoreNormal);
    const char* bp = rt_override_path("OPENCNC3D_BRIDGE_OVERRIDE", "temperate_bridges_rgb.pack",
        "art/generated/temperate_bridges/remastered_style_v1/bridges_rgb.pack",
        "../art/generated/temperate_bridges/remastered_style_v1/bridges_rgb.pack");
    const char* bhp = rt_override_path("OPENCNC3D_BRIDGE_HEIGHT_OVERRIDE", "temperate_bridges_height.pack",
        "art/generated/temperate_bridges/remastered_style_v1/bridges_height.pack",
        "../art/generated/temperate_bridges/remastered_style_v1/bridges_height.pack");
    const char* bnp = rt_override_path("OPENCNC3D_BRIDGE_NORMAL_OVERRIDE", "temperate_bridges_normal.pack",
        "art/generated/temperate_bridges/remastered_style_v1/bridges_normal.pack",
        "../art/generated/temperate_bridges/remastered_style_v1/bridges_normal.pack");
    const char* brp = rt_override_path("OPENCNC3D_BRIDGE_ROUGHNESS_OVERRIDE", "temperate_bridges_roughness.pack",
        "art/generated/temperate_bridges/remastered_style_v1/bridges_roughness.pack",
        "../art/generated/temperate_bridges/remastered_style_v1/bridges_roughness.pack");
    std::vector<unsigned char> bridgeHeight, bridgeNormal, bridgeRoughness;
    bool bridges = bp && rt_override_exists(bp)
        && cliff_relief_pack(bhp, "C3DBRIDH", RT_SHORE_HEADER_BYTES, bridgeHeight)
        && cliff_relief_pack(bnp, "C3DBRIDN", RT_SHORE_HEADER_BYTES, bridgeNormal)
        && cliff_relief_pack(brp, "C3DBRIDR", RT_SHORE_HEADER_BYTES, bridgeRoughness)
        && rt_le32(bridgeHeight.data()+8) == 2
        && rt_le32(bridgeNormal.data()+8) == 2
        && rt_le32(bridgeRoughness.data()+8) == 2;
    const char* rvp = rt_override_path("OPENCNC3D_RIVER_OVERRIDE", "temperate_rivers_rgb.pack",
        "art/generated/temperate_rivers/remastered_style_v1/rivers_rgb.pack",
        "../art/generated/temperate_rivers/remastered_style_v1/rivers_rgb.pack");
    const char* rvhp = rt_override_path("OPENCNC3D_RIVER_HEIGHT_OVERRIDE", "temperate_rivers_height.pack",
        "art/generated/temperate_rivers/remastered_style_v1/rivers_height.pack",
        "../art/generated/temperate_rivers/remastered_style_v1/rivers_height.pack");
    const char* rvnp = rt_override_path("OPENCNC3D_RIVER_NORMAL_OVERRIDE", "temperate_rivers_normal.pack",
        "art/generated/temperate_rivers/remastered_style_v1/rivers_normal.pack",
        "../art/generated/temperate_rivers/remastered_style_v1/rivers_normal.pack");
    std::vector<unsigned char> riverHeight, riverNormal;
    bool rivers = rvp && rt_override_exists(rvp)
        && cliff_relief_pack(rvhp, "C3DRIVRH", RT_SHORE_HEADER_BYTES, riverHeight)
        && cliff_relief_pack(rvnp, "C3DRIVRN", RT_SHORE_HEADER_BYTES, riverNormal);
    const int cell = RT_OVERRIDE_SRC, side = cell * 32;
    std::vector<unsigned char> ha((size_t)side*side, 128);
    std::vector<unsigned char> na((size_t)side*side*3, 128);
    std::vector<unsigned char> ra((size_t)side*side, 255);
    for (int i = 0; i < side*side; i++) na[(size_t)i*3+1] = 255;
    int count = 0, roadCount = 0, shoreCount = 0, bridgeCount = 0, riverCount = 0;
    for (int i = 0; i < TT_TEMPERAT_N; i++) {
        const TtSlot& s = TT_TEMPERAT[i];
        if (roads && s.tmpl >= 93 && s.tmpl <= 135 && s.icon < 12
            && s.slot < TT_TEMPERAT_SLOTS) {
            int idx = ((int)s.tmpl-93)*12+s.icon;
            unsigned int ho = rt_le32(&roadHeight[12+idx*4]);
            unsigned int no = rt_le32(&roadNormal[12+idx*4]);
            unsigned int ro = rt_le32(&roadRoughness[12+idx*4]);
            if (!ho || !no || !ro || (size_t)ho+cell*cell > roadHeight.size()
                || (size_t)no+cell*cell*3 > roadNormal.size()
                || (size_t)ro+cell*cell > roadRoughness.size()) continue;
            int sx = (s.slot % 32) * cell, sy = (s.slot / 32) * cell;
            for (int y = 0; y < cell; y++) {
                memcpy(&ha[(size_t)(sy+y)*side+sx], &roadHeight[ho+y*cell], cell);
                memcpy(&na[((size_t)(sy+y)*side+sx)*3],
                       &roadNormal[no+y*cell*3], cell*3);
                memcpy(&ra[(size_t)(sy+y)*side+sx],
                       &roadRoughness[ro+y*cell], cell);
            }
            g_cliffReliefSlot[s.slot] = true;
            g_roadReliefSlot[s.slot] = true;
            count++; roadCount++;
            continue;
        }
        if (shores && s.slot < TT_TEMPERAT_SLOTS) {
            unsigned int ho = rt_le32(&shoreHeight[12+(size_t)s.slot*4]);
            unsigned int no = rt_le32(&shoreNormal[12+(size_t)s.slot*4]);
            if (ho && no && (size_t)ho+cell*cell <= shoreHeight.size()
                && (size_t)no+cell*cell*3 <= shoreNormal.size()) {
                int sx = (s.slot % 32) * cell, sy = (s.slot / 32) * cell;
                for (int y = 0; y < cell; y++) {
                    memcpy(&ha[(size_t)(sy+y)*side+sx], &shoreHeight[ho+y*cell], cell);
                    memcpy(&na[((size_t)(sy+y)*side+sx)*3],
                           &shoreNormal[no+y*cell*3], cell*3);
                }
                g_cliffReliefSlot[s.slot] = true;
                g_shoreReliefSlot[s.slot] = true;
                count++; shoreCount++;
                continue;
            }
        }
        if (bridges && s.slot < TT_TEMPERAT_SLOTS) {
            unsigned int ho = rt_le32(&bridgeHeight[12+(size_t)s.slot*4]);
            unsigned int no = rt_le32(&bridgeNormal[12+(size_t)s.slot*4]);
            unsigned int ro = rt_le32(&bridgeRoughness[12+(size_t)s.slot*4]);
            if (ho && no && ro && (size_t)ho+cell*cell <= bridgeHeight.size()
                && (size_t)no+cell*cell*3 <= bridgeNormal.size()
                && (size_t)ro+cell*cell <= bridgeRoughness.size()) {
                int sx = (s.slot % 32) * cell, sy = (s.slot / 32) * cell;
                for (int y = 0; y < cell; y++) {
                    memcpy(&ha[(size_t)(sy+y)*side+sx], &bridgeHeight[ho+y*cell], cell);
                    memcpy(&na[((size_t)(sy+y)*side+sx)*3],
                           &bridgeNormal[no+y*cell*3], cell*3);
                    memcpy(&ra[(size_t)(sy+y)*side+sx],
                           &bridgeRoughness[ro+y*cell], cell);
                }
                g_cliffReliefSlot[s.slot] = true;
                g_bridgeReliefSlot[s.slot] = true;
                count++; bridgeCount++;
                continue;
            }
        }
        if (rivers && s.slot < TT_TEMPERAT_SLOTS) {
            unsigned int ho = rt_le32(&riverHeight[12+(size_t)s.slot*4]);
            unsigned int no = rt_le32(&riverNormal[12+(size_t)s.slot*4]);
            if (ho && no && (size_t)ho+cell*cell <= riverHeight.size()
                && (size_t)no+cell*cell*3 <= riverNormal.size()) {
                int sx = (s.slot % 32) * cell, sy = (s.slot / 32) * cell;
                for (int y = 0; y < cell; y++) {
                    memcpy(&ha[(size_t)(sy+y)*side+sx], &riverHeight[ho+y*cell], cell);
                    memcpy(&na[((size_t)(sy+y)*side+sx)*3],
                           &riverNormal[no+y*cell*3], cell*3);
                }
                g_cliffReliefSlot[s.slot] = true;
                g_riverReliefSlot[s.slot] = true;
                count++; riverCount++;
                continue;
            }
        }
        if (s.tmpl < 13 || s.tmpl > 50 || s.icon >= 6 || s.slot >= TT_TEMPERAT_SLOTS) continue;
        int idx = ((int)s.tmpl - 13) * 6 + s.icon;
        unsigned int ho = rt_le32(&height[12 + idx*4]);
        unsigned int no = rt_le32(&normal[12 + idx*4]);
        if (!ho || !no || (size_t)ho + cell*cell > height.size()
            || (size_t)no + cell*cell*3 > normal.size()) continue;
        int sx = (s.slot % 32) * cell, sy = (s.slot / 32) * cell;
        for (int y = 0; y < cell; y++) {
            memcpy(&ha[(size_t)(sy+y)*side+sx], &height[ho+y*cell], cell);
            memcpy(&na[((size_t)(sy+y)*side+sx)*3], &normal[no+y*cell*3], cell*3);
        }
        g_cliffReliefSlot[s.slot] = true;
        count++;
    }
    GLuint vs = fx_compile(GL_VERTEX_SHADER, CLIFF_RELIEF_VS, "cliff-relief-vs");
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, CLIFF_RELIEF_FS, "cliff-relief-fs");
    if (!vs || !fs) return false;
    g_cliffReliefProg = fx_glCreateProgram();
    fx_glAttachShader(g_cliffReliefProg, vs); fx_glAttachShader(g_cliffReliefProg, fs);
    fx_glLinkProgram(g_cliffReliefProg);
    GLint linked = 0;
    fx_glGetProgramiv(g_cliffReliefProg, GL_LINK_STATUS, &linked);
    fx_glDeleteShader(vs); fx_glDeleteShader(fs);
    if (!linked) { fx_glDeleteProgram(g_cliffReliefProg); g_cliffReliefProg = 0; return false; }
    glGenTextures(1, &g_cliffHeightTex);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_cliffHeightTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, side, side, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, &ha[0]);
    glGenTextures(1, &g_cliffNormalTex);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, g_cliffNormalTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, side, side, 0, GL_RGB, GL_UNSIGNED_BYTE, &na[0]);
    glGenTextures(1, &g_roadRoughnessTex);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, g_roadRoughnessTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, side, side, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, &ra[0]);
    glActiveTexture(GL_TEXTURE0);
    /* TILE VARIANTS, not cells. This counts entries of the temperate tile table that
       received height and normal data, so it is a property of the art and fixed for the
       run. How many CELLS a pass draws is a different number and moves with the camera.
       Calling it cells made a frame rate impossible to reason about. */
    fprintf(stderr, "terrain relief: GPU displacement active for %d tile variants (%d road, %d shore, %d bridge, %d river), 24x24 mesh, scale %.2f\n",
            count, roadCount, shoreCount, bridgeCount, riverCount, g_cliffHeightScale);
    return true;
}

float          g_reliefQ[CR_VERTS * 2];
unsigned short g_reliefIdx[CR_IDXS];
float          g_reliefPos[CR_VERTS * 3];
float          g_reliefUV[CR_VERTS * 2];
float          g_reliefCol[CR_VERTS * 4];
float          g_reliefNrm[CR_VERTS * 3];
bool           g_reliefTables = false;
unsigned              g_reliefPosEpoch;

void cliff_relief_tables(void)
{
    int iz, ix, z, x, n;
    if (g_reliefTables) return;
    g_reliefTables = true;
    for (iz = 0; iz < CR_SIDE; iz++)
        for (ix = 0; ix < CR_SIDE; ix++) {
            const int at = iz * CR_SIDE + ix;
            g_reliefQ[at*2+0] = (float)ix / (float)CR_STEPS;
            g_reliefQ[at*2+1] = (float)iz / (float)CR_STEPS;
        }
    n = 0;
    for (z = 0; z < CR_STEPS; z++)
        for (x = 0; x < CR_STEPS; x++) {
            const unsigned short a = (unsigned short)(z*CR_SIDE + x);
            const unsigned short b = (unsigned short)((z+1)*CR_SIDE + x);
            const unsigned short d = (unsigned short)(z*CR_SIDE + x+1);
            const unsigned short e = (unsigned short)((z+1)*CR_SIDE + x+1);
            g_reliefIdx[n++] = a; g_reliefIdx[n++] = b; g_reliefIdx[n++] = d;
            g_reliefIdx[n++] = d; g_reliefIdx[n++] = b; g_reliefIdx[n++] = e;
        }
}

/* One cell's 625 points, into the four arrays.
 *
 *  EVERY EXPRESSION BELOW IS THE ONE THE PER-VERTEX EMITTER USED, CHARACTER FOR
 *  CHARACTER, AND IT IS DELIBERATELY NOT TIDIED. A compiler may keep intermediates wider
 *  than a float (80-bit x87 registers on a build without SSE math) and round only when
 *  they are stored to a 4-byte float. A store into these arrays rounds at exactly the
 *  point the old call into GL did, so the values are identical by construction rather
 *  than by argument. Rearranging any of this, or moving it into the shader, would be a rounding
 *  change, and a rounding change is not something this renderer gets to assume is
 *  invisible.
 *
 *  ONE THING IS DROPPED, and only because nothing reads it: the height-atlas coordinate
 *  that used to go to texture unit 1. Neither shader mentions gl_MultiTexCoord1; the
 *  vertex shader works the coordinate out itself with the tile flip applied, which the
 *  dropped one never applied, so on a mirrored tile it was not even the number the
 *  shader uses. */
void cliff_relief_fill_cell(const PackCell& c, bool normalPass, bool tinted,
                                   float us, float vs, const CliffReliefLight& light,
                                   int cacheRow)
{
    int ix, iz, j, k;
    const bool cached = cacheRow >= 0 && g_reliefPosStamp[cacheRow] == g_reliefPosEpoch;
    float* const store = cacheRow >= 0 ? &g_reliefPosCache[(size_t)cacheRow*CR_VERTS*3] : 0;
    if (cached) memcpy(g_reliefPos, store, sizeof g_reliefPos);
    for (iz = 0; iz < CR_SIDE; iz++)
        for (ix = 0; ix < CR_SIDE; ix++) {
            const int at = iz * CR_SIDE + ix;
            const float fx = (float)ix / (float)CR_STEPS, fz = (float)iz / (float)CR_STEPS;
            const float wx = c.x + fx, wz = c.y + fz;
            const float u = (c.u0 + (c.u1-c.u0)*fx)*us;
            const float v = (c.v0 + (c.v1-c.v0)*fz)*vs;
            const float w[4] = {(1-fx)*(1-fz), fx*(1-fz), (1-fx)*fz, fx*fz};
            g_reliefUV[at*2+0] = u;
            g_reliefUV[at*2+1] = v;
            if (normalPass) {
                float n[3] = {0,0,0};
                for (j=0;j<4;j++) for (k=0;k<3;k++) n[k] += w[j]*light.normal[j][k];
                g_reliefNrm[at*3+0] = n[0];
                g_reliefNrm[at*3+1] = n[1];
                g_reliefNrm[at*3+2] = n[2];
                g_reliefCol[at*4+0] = 1; g_reliefCol[at*4+1] = 1;
                g_reliefCol[at*4+2] = 1; g_reliefCol[at*4+3] = 1;
            } else {
                float shade = 0;
                for (j=0;j<4;j++) shade += w[j]*light.shade[j];
                if (tinted) {
                    float tc[3] = {0,0,0};
                    for (j=0;j<4;j++) for (k=0;k<3;k++) tc[k] += w[j]*light.tint[j][k];
                    g_reliefCol[at*4+0] = tc[0]; g_reliefCol[at*4+1] = tc[1];
                    g_reliefCol[at*4+2] = tc[2]; g_reliefCol[at*4+3] = shade;
                } else {
                    g_reliefCol[at*4+0] = shade; g_reliefCol[at*4+1] = shade;
                    g_reliefCol[at*4+2] = shade; g_reliefCol[at*4+3] = 1;
                }
            }
            if (!cached) {
                g_reliefPos[at*3+0] = wx;
                g_reliefPos[at*3+1] = terrain_y(wx,wz);
                g_reliefPos[at*3+2] = wz;
            }
        }
    if (!cached && store) {
        memcpy(store, g_reliefPos, sizeof g_reliefPos);
        g_reliefPosStamp[cacheRow] = g_reliefPosEpoch;
    }
}

/* The parallax path's draw: each relief cell as the plain ground's two triangles, with
   the same per-corner light the lattice path interpolates, and the cell's own tile and
   neighbours as uniforms, which is all the fragment stage needs to march it. */
void cliff_relief_draw_pom(GLuint prog, bool normalPass, bool tinted, float us, float vs,
                                  const std::vector<int>& slots, const std::vector<int>& flips,
                                  const std::vector<int>& cells, const std::vector<int>& cellSlot)
{
    fx_glUseProgram(prog);
    fx_set1i(prog, "uColorTex", 0);
    fx_set1i(prog, "uHeight", 1);
    fx_set1i(prog, "uNormal", 2);
    fx_set1i(prog, "uRoughness", 3);
    fx_set1f(prog, "uHeightScale", g_cliffHeightScale);
    fx_set1f(prog, "uSteps", g_fx.experimental_relief_steps);
    fx_set1i(prog, "uNormalPass", normalPass ? 1 : 0);
    fx_set1i(prog, "uTinted", tinted ? 1 : 0);
    fx_set3f(prog, "uCam", g_fxCamPos[0], g_fxCamPos[1], g_fxCamPos[2]);
    const GLint slotLoc = fx_glGetUniformLocation(prog, "uSlot");
    const GLint flipLoc = fx_glGetUniformLocation(prog, "uFlip");
    const GLint neighborLoc = fx_glGetUniformLocation(prog, "uNeighbors");
    const GLint neighborFlipLoc = fx_glGetUniformLocation(prog, "uNeighborFlips");
    const GLint roadLoc = fx_glGetUniformLocation(prog, "uRoad");
    const GLint shoreLoc = fx_glGetUniformLocation(prog, "uShore");
    const GLint bridgeLoc = fx_glGetUniformLocation(prog, "uBridge");
    const GLint uvLoc = fx_glGetUniformLocation(prog, "uUV");
    const GLint nuvLoc = fx_glGetUniformLocation(prog, "uNUV");
    GLfloat hadColor[4], hadNormal[3];
    glGetFloatv(GL_CURRENT_COLOR, hadColor);
    glGetFloatv(GL_CURRENT_NORMAL, hadNormal);
    const bool oneSun = fx_unified_lighting() || (g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals);
    /* only the cells that carry relief, in pack order, already inside the grid */
    for (size_t r = 0; r < cells.size(); r++) {
        const PackCell& c = g_pack.cell[cells[r]];
        const int slot = cellSlot[r];
        if (!cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y)) continue;
        const int at = c.y * g_gridW + c.x;
        const int left = c.x > 0 ? at - 1 : -1;
        const int right = c.x + 1 < g_gridW ? at + 1 : -1;
        const int top = c.y > 0 ? at - g_gridW : -1;
        const int bottom = c.y + 1 < g_gridH ? at + g_gridW : -1;
        if (slotLoc >= 0) fx_glUniform1f(slotLoc, (float)slot);
        if (roadLoc >= 0) fx_glUniform1i(roadLoc, g_roadReliefSlot[slot] ? 1 : 0);
        if (shoreLoc >= 0) fx_glUniform1i(shoreLoc,
            (g_shoreReliefSlot[slot] || g_bridgeReliefSlot[slot] || g_riverReliefSlot[slot]) ? 1 : 0);
        if (bridgeLoc >= 0) fx_glUniform1i(bridgeLoc, g_bridgeReliefSlot[slot] ? 1 : 0);
        if (flipLoc >= 0) fx_glUniform1f(flipLoc, (float)flips[at]);
        if (neighborLoc >= 0) fx_glUniform4f(neighborLoc,
            left >= 0 ? (float)slots[left] : -1.0f, right >= 0 ? (float)slots[right] : -1.0f,
            top >= 0 ? (float)slots[top] : -1.0f, bottom >= 0 ? (float)slots[bottom] : -1.0f);
        if (neighborFlipLoc >= 0) fx_glUniform4f(neighborFlipLoc,
            left >= 0 ? (float)flips[left] : 0.0f, right >= 0 ? (float)flips[right] : 0.0f,
            top >= 0 ? (float)flips[top] : 0.0f, bottom >= 0 ? (float)flips[bottom] : 0.0f);
        if (uvLoc >= 0) fx_glUniform4f(uvLoc, c.u0 * us, c.v0 * vs, c.u1 * us, c.v1 * vs);
        if (nuvLoc >= 0) {
            /* the four neighbours' colour rectangles, for a ray that crosses into them;
               a neighbour off the map repeats this cell's own */
            const int nb[4] = { left, right, top, bottom };
            float r16[16];
            for (int k = 0; k < 4; k++) {
                const int ci = nb[k] >= 0 ? g_reliefCellAt[nb[k]] : -1;
                const PackCell& n2 = ci >= 0 ? g_pack.cell[ci] : c;
                r16[k*4+0] = n2.u0 * us; r16[k*4+1] = n2.v0 * vs;
                r16[k*4+2] = n2.u1 * us; r16[k*4+3] = n2.v1 * vs;
            }
            fx_glUniform4fv(nuvLoc, 4, r16);
        }
        /* the corners, NW NE SW SE, lit exactly as the lattice path lights them */
        const int cx[4] = { c.x, c.x + 1, c.x, c.x + 1 };
        const int cz[4] = { c.y, c.y, c.y + 1, c.y + 1 };
        float col[4][4], nrm[4][3], y[4];
        for (int j = 0; j < 4; j++) {
            const float visibility = shroud_corner_vis(cx[j], cz[j]);
            const float shade = (oneSun ? 160.0f / 255.0f : terrain_shade(cx[j], cz[j])) * visibility;
            if (normalPass) {
                float n[3]; terrain_corner_normal(cx[j], cz[j], n);
                if (n[0] == 0 && n[1] == 0 && n[2] == 0) n[1] = 127;
                for (int k = 0; k < 3; k++) nrm[j][k] = n[k] / 127.0f;
                col[j][0] = col[j][1] = col[j][2] = col[j][3] = 1.0f;
            } else if (tinted) {
                unsigned char t[3]; terrain_tint_shrouded(cx[j], cz[j], visibility, t);
                for (int k = 0; k < 3; k++) col[j][k] = t[k] / 255.0f;
                col[j][3] = shade;
            } else {
                col[j][0] = col[j][1] = col[j][2] = shade; col[j][3] = 1.0f;
            }
            y[j] = terrain_cell_corner_y(c.x,c.y,cx[j],cz[j]);
        }
        const float fq[4][2] = { {0,0}, {1,0}, {0,1}, {1,1} };
        const int order[6] = { 0, 2, 1, 1, 2, 3 };   /* NW SW NE, NE SW SE: the ground's own diagonal */
        glBegin(GL_TRIANGLES);
        for (int k = 0; k < 6; k++) {
            const int j = order[k];
            glMultiTexCoord2f(GL_TEXTURE0, (c.u0 + (c.u1 - c.u0) * fq[j][0]) * us,
                                           (c.v0 + (c.v1 - c.v0) * fq[j][1]) * vs);
            glMultiTexCoord2f(GL_TEXTURE2, fq[j][0], fq[j][1]);
            glColor4f(col[j][0], col[j][1], col[j][2], col[j][3]);
            if (normalPass) glNormal3f(nrm[j][0], nrm[j][1], nrm[j][2]);
            glVertex3f((float)cx[j], y[j], (float)cz[j]);
        }
        glEnd();
    }
    glColor4f(hadColor[0], hadColor[1], hadColor[2], hadColor[3]);
    glNormal3f(hadNormal[0], hadNormal[1], hadNormal[2]);
    fx_glUseProgram(0);
}

void draw_cliff_relief(bool normalPass, bool tinted, float us, float vs)
{
    if (!g_cliffReliefProg) return;
    g_cliffHeightScale = g_fx.experimental_height;
    const char* scaleEnv = getenv("OPENCNC3D_HEIGHT_SCALE");
    if (scaleEnv && *scaleEnv) g_cliffHeightScale = (float)atof(scaleEnv);
    if (g_cliffHeightScale < 0) g_cliffHeightScale = 0;
    if (g_cliffHeightScale > 0.60f) g_cliffHeightScale = 0.60f;
    /* BUILT ONCE PER FRAME, NEVER ACROSS FRAMES. The grid-shaped slot and flip tables,
       the grid-to-pack lookup the parallax path reads its neighbours through, and the
       pack-order list of the cells that carry relief, which both draw loops walk instead
       of the whole map. They used to be rebuilt on every one of the two to four calls a
       frame. They depend on the pack, the theater, the terrain art set and both
       experimental switches, and the last three are live controls, so they are kept only
       for the rest of the frame that built them: a stale entry would feed a neighbour
       lookup the wrong tile and move a seam. Anything that could differ between two calls
       of one frame (the relief answer, the grid, the cell list) is in the test as well. */
    static std::vector<int> slots, flips, cells, cellSlot;
    static bool tMade = false, tOn = false;
    static unsigned tFrame = 0;
    static int tW = 0, tH = 0;
    static size_t tN = 0;
    static const PackCell* tBase = 0;
    cliff_relief_tables();
    const bool reliefOn = cliff_relief_on();
    const PackCell* const base = g_pack.cell.empty() ? 0 : &g_pack.cell[0];
    bool remake = !tMade || tFrame != g_drawFrameSerial || tOn != reliefOn
               || tW != g_gridW || tH != g_gridH || tN != g_pack.cell.size() || tBase != base;
    /* One cache row per cell that can carry relief, handed out on the first pass that
       sees the map. The rows themselves are kept until a pad moves. */
    if (g_reliefPosSlot.size() != (size_t)g_gridW*g_gridH) {
        g_reliefPosSlot.assign((size_t)g_gridW*g_gridH, -1);
        g_reliefPosStamp.clear();
        g_reliefPosCache.clear();
        g_reliefPosEpoch = 0;
        remake = true;          /* the rows are handed out by the walk below */
    }
    if (g_reliefPosEpoch != g_padEpoch) {
        g_reliefPosEpoch = g_padEpoch;
        for (size_t i=0; i<g_reliefPosStamp.size(); i++) g_reliefPosStamp[i] = ~0u;
    }
    if (remake) {
        slots.assign((size_t)g_gridW*g_gridH, -1);
        flips.assign((size_t)g_gridW*g_gridH, 0);
        cells.clear();
        cellSlot.clear();
        for (size_t i=0; i<g_pack.cell.size(); i++) {
            const PackCell& c = g_pack.cell[i];
            if (c.x < 0 || c.y < 0 || c.x >= g_gridW || c.y >= g_gridH) continue;
            int at = c.y*g_gridW+c.x;
            const int slot = reliefOn ? cliff_relief_slot_for(c) : -1;
            slots[at] = slot;
            flips[at] = (c.u1 < c.u0 ? 1 : 0) + (c.v1 < c.v0 ? 2 : 0);
            if (slot >= 0) { cells.push_back((int)i); cellSlot.push_back(slot); }
            if (slots[at] >= 0 && g_reliefPosSlot[at] < 0) {
                g_reliefPosSlot[at] = (int)g_reliefPosStamp.size();
                g_reliefPosStamp.push_back(~0u);
                g_reliefPosCache.resize(g_reliefPosStamp.size() * CR_VERTS * 3);
            }
        }
        /* grid cell -> pack cell, for the neighbours' colour rectangles */
        g_reliefCellAt.assign((size_t)g_gridW * g_gridH, -1);
        for (size_t i = 0; i < g_pack.cell.size(); i++) {
            const PackCell& pc = g_pack.cell[i];
            if (pc.x >= 0 && pc.y >= 0 && pc.x < g_gridW && pc.y < g_gridH)
                g_reliefCellAt[(size_t)pc.y * g_gridW + pc.x] = (int)i;
        }
        tMade = true; tOn = reliefOn; tFrame = g_drawFrameSerial;
        tW = g_gridW; tH = g_gridH; tN = g_pack.cell.size(); tBase = base;
    }
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_cliffHeightTex);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, g_cliffNormalTex);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, g_roadRoughnessTex);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_pack.tex[terrain_atlas_index()].gl);
    /* THE PARALLAX PATH, the default: see CLIFF_POM_FS. The lattice below is the other
       setting of experimental_relief_mode. */
    if ((int)(g_fx.experimental_relief_mode + 0.5f) == 0) {
        const GLuint pp = g_reliefCasterPass ? 0 : cliff_pom_prog();
        if (pp) cliff_relief_draw_pom(pp, normalPass, tinted, us, vs, slots, flips, cells, cellSlot);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
        if (pp || g_reliefCasterPass) return;
    }
    fx_glUseProgram(g_cliffReliefProg);
    fx_set1i(g_cliffReliefProg, "uColorTex", 0);
    fx_set1i(g_cliffReliefProg, "uHeight", 1);
    fx_set1i(g_cliffReliefProg, "uNormal", 2);
    fx_set1i(g_cliffReliefProg, "uRoughness", 3);
    fx_set1f(g_cliffReliefProg, "uHeightScale", g_cliffHeightScale);
    fx_set1i(g_cliffReliefProg, "uNormalPass", normalPass ? 1 : 0);
    fx_set1i(g_cliffReliefProg, "uTinted", tinted ? 1 : 0);
    const GLint slotLoc = fx_glGetUniformLocation(g_cliffReliefProg, "uSlot");
    const GLint flipLoc = fx_glGetUniformLocation(g_cliffReliefProg, "uFlip");
    const GLint neighborLoc = fx_glGetUniformLocation(g_cliffReliefProg, "uNeighbors");
    const GLint neighborFlipLoc = fx_glGetUniformLocation(g_cliffReliefProg, "uNeighborFlips");
    const GLint roadLoc = fx_glGetUniformLocation(g_cliffReliefProg, "uRoad");
    const GLint shoreLoc = fx_glGetUniformLocation(g_cliffReliefProg, "uShore");
    const GLint bridgeLoc = fx_glGetUniformLocation(g_cliffReliefProg, "uBridge");

    /* THE ARRAYS ARE POINTED AT ONCE FOR THE WHOLE PASS. Every cell refills the same four
       arrays in place, and client array data is consumed during the draw call, so the
       pointers never have to move again. The lattice never changes at all.

       THE STATE IS SAVED BY ASKING FOR IT, not with glPushAttrib. The attribute stack is
       shallow and shared with everything else that draws this frame, and the surrounding
       code already takes this approach where it uses client arrays. */
    GLboolean hadVertexArr = glIsEnabled(GL_VERTEX_ARRAY);
    GLboolean hadColorArr  = glIsEnabled(GL_COLOR_ARRAY);
    GLboolean hadNormalArr = glIsEnabled(GL_NORMAL_ARRAY);
    GLfloat   hadColor[4], hadNormal[3];
    glGetFloatv(GL_CURRENT_COLOR, hadColor);
    glGetFloatv(GL_CURRENT_NORMAL, hadNormal);
    glClientActiveTexture(GL_TEXTURE2);
    GLboolean hadTex2Arr = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(2, GL_FLOAT, 0, g_reliefQ);
    glClientActiveTexture(GL_TEXTURE0);
    GLboolean hadTex0Arr = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(2, GL_FLOAT, 0, g_reliefUV);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, g_reliefPos);
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_FLOAT, 0, g_reliefCol);
    /* ONLY the normal pass ever set a normal per vertex. The colour pass inherits the
       current normal and has to keep inheriting it, so its array stays off. */
    if (normalPass) {
        glEnableClientState(GL_NORMAL_ARRAY);
        glNormalPointer(GL_FLOAT, 0, g_reliefNrm);
    }
    int drewCells = 0;
    for (size_t r=0; r<cells.size(); r++) {
        const PackCell& c = g_pack.cell[cells[r]];
        int slot = cellSlot[r];
        if (!cell_shown(c.x,c.y) || !cell_in_view(c.x,c.y)) continue;
        const int at = c.y*g_gridW+c.x;
        const int left = c.x>0 ? at-1 : -1;
        const int right = c.x+1<g_gridW ? at+1 : -1;
        const int top = c.y>0 ? at-g_gridW : -1;
        const int bottom = c.y+1<g_gridH ? at+g_gridW : -1;
        if (slotLoc >= 0) fx_glUniform1f(slotLoc, (float)slot);
        if (roadLoc >= 0) fx_glUniform1i(roadLoc, g_roadReliefSlot[slot] ? 1 : 0);
        if (shoreLoc >= 0) fx_glUniform1i(shoreLoc,
            (g_shoreReliefSlot[slot] || g_bridgeReliefSlot[slot] || g_riverReliefSlot[slot]) ? 1 : 0);
        if (bridgeLoc >= 0) fx_glUniform1i(bridgeLoc, g_bridgeReliefSlot[slot] ? 1 : 0);
        if (flipLoc >= 0) fx_glUniform1f(flipLoc, (float)flips[at]);
        if (neighborLoc >= 0) fx_glUniform4f(neighborLoc,
            left>=0 ? (float)slots[left] : -1.0f, right>=0 ? (float)slots[right] : -1.0f,
            top>=0 ? (float)slots[top] : -1.0f, bottom>=0 ? (float)slots[bottom] : -1.0f);
        if (neighborFlipLoc >= 0) fx_glUniform4f(neighborFlipLoc,
            left>=0 ? (float)flips[left] : 0.0f, right>=0 ? (float)flips[right] : 0.0f,
            top>=0 ? (float)flips[top] : 0.0f, bottom>=0 ? (float)flips[bottom] : 0.0f);
        CliffReliefLight light = {};
        const int cx[4] = {c.x,c.x+1,c.x,c.x+1};
        const int cz[4] = {c.y,c.y,c.y+1,c.y+1};
        const bool oneSun = fx_unified_lighting() || (g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals);
        for (int j=0;j<4;j++) {
            float visibility = shroud_corner_vis(cx[j],cz[j]);
            light.shade[j] = (oneSun ? 160.0f/255.0f : terrain_shade(cx[j],cz[j])) * visibility;
            if (tinted) {
                unsigned char t[3]; terrain_tint_shrouded(cx[j],cz[j],visibility,t);
                for (int k=0;k<3;k++) light.tint[j][k] = t[k]/255.0f;
            }
            if (normalPass) {
                float n[3]; terrain_corner_normal(cx[j],cz[j],n);
                if (n[0]==0 && n[1]==0 && n[2]==0) n[1]=127;
                for (int k=0;k<3;k++) light.normal[j][k]=n[k]/127.0f;
            }
        }
        cliff_relief_fill_cell(c, normalPass, tinted, us, vs, light, g_reliefPosSlot[at]);
        glDrawElements(GL_TRIANGLES, CR_IDXS, GL_UNSIGNED_SHORT, g_reliefIdx);
        drewCells++;
    }
    /* PUT THE CURRENT COLOUR, NORMAL AND TEXTURE COORDINATES BACK BY HAND, and this is
       the one behaviour a client array does not inherit for free. After a draw that used
       an enabled array, GL leaves the matching current value UNDEFINED; immediate mode
       left it holding the last vertex submitted, and the rest of the frame went on to
       inherit exactly that. The last vertex this used to emit was the far corner of the
       last cell drawn, which is the final entry of the arrays, so that entry is replayed.
       With no cell drawn nothing was ever emitted and the values that were here on entry
       are restored instead. */
    if (drewCells > 0) {
        const int last = CR_VERTS - 1;
        glMultiTexCoord2f(GL_TEXTURE0, g_reliefUV[last*2+0], g_reliefUV[last*2+1]);
        glMultiTexCoord2f(GL_TEXTURE2, g_reliefQ[last*2+0], g_reliefQ[last*2+1]);
        glColor4f(g_reliefCol[last*4+0], g_reliefCol[last*4+1],
                  g_reliefCol[last*4+2], g_reliefCol[last*4+3]);
        if (normalPass)
            glNormal3f(g_reliefNrm[last*3+0], g_reliefNrm[last*3+1], g_reliefNrm[last*3+2]);
    } else {
        glColor4f(hadColor[0], hadColor[1], hadColor[2], hadColor[3]);
        glNormal3f(hadNormal[0], hadNormal[1], hadNormal[2]);
    }
    if (normalPass && !hadNormalArr) glDisableClientState(GL_NORMAL_ARRAY);
    if (!hadColorArr) glDisableClientState(GL_COLOR_ARRAY);
    if (!hadVertexArr) glDisableClientState(GL_VERTEX_ARRAY);
    if (!hadTex0Arr) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTexture(GL_TEXTURE2);
    if (!hadTex2Arr) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glClientActiveTexture(GL_TEXTURE0);

    fx_glUseProgram(0);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
}

/* The corner light and tint of a terrain cell exactly as draw_terrain computes them, so a
   strip drawn over the cell is lit as the cell under it. */
void terrain_cell_light(const PackCell& c, bool tinted, float s[4], unsigned char t[4][3])
{
    const int xs[4] = { c.x, c.x + 1, c.x + 1, c.x }, zs[4] = { c.y, c.y, c.y + 1, c.y + 1 };
    const bool oneSun = fx_unified_lighting() || (g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals);
    for (int k = 0; k < 4; k++) {
        const float vis = shroud_corner_vis(xs[k], zs[k]);
        s[k] = (oneSun ? 160.0f / 255.0f : terrain_shade(xs[k], zs[k])) * vis;
        if (tinted) terrain_tint_shrouded(xs[k], zs[k], vis, t[k]);
    }
}

void draw_clear_blend_td(bool tinted)
{
    if ((!g_fxActive && !g_clearBlendPrepareOnly) || !g_fx.enabled || g_fx.dos_classic || g_raModule
        || (strcmp(g_pack.theater, "TEMPERAT") && strcmp(g_pack.theater, "DESERT") && strcmp(g_pack.theater,"SAND"))
        || terrain_texset_drawn() != FX_TEX_ENH || !clear_blend_requested()) return;
    static std::vector<unsigned char> eligible;
    static std::vector<int> grassMasks;
    static std::vector<unsigned char> contactEdges;
    static unsigned generation = ~0u;
    static int width = 0, height = 0, count = 0;
    static unsigned detailState=~0u;
    const unsigned details=desert_detail_state();
    if (detailState!=details || generation != g_groundGen || width != g_gridW || height != g_gridH) {
        eligible.assign((size_t)g_gridW * g_gridH, 0);
        grassMasks.assign(eligible.size(),-1);
        contactEdges.assign(eligible.size(),0);
        int nslots = 0;
        const TtSlot* table = tt_table(g_pack.theater, &nslots);
        std::vector<unsigned short> templates((size_t)nslots, 65535),icons((size_t)nslots,0);
        for (int i = 0; i < nslots; ++i)
            if (table[i].slot < nslots) { templates[table[i].slot] = table[i].tmpl;icons[table[i].slot]=table[i].icon; }
        count = 0;
        for (size_t i = 0; i < g_pack.cell.size(); ++i) {
            const PackCell& c = g_pack.cell[i];
            if (c.x < g_mapX || c.y < g_mapY || c.x >= g_mapX + g_mapW
                || c.y >= g_mapY + g_mapH || c.x < 0 || c.y < 0
                || c.x >= g_gridW || c.y >= g_gridH) continue;
            const int slot = ts_slot_of_cell(c, nslots);
            if (slot < 0) continue;
            const int mask=templates[slot]==0?0:terrain_grass_mask_td(templates[slot],icons[slot],enh_cell_variant(c,slot));
            if(mask>=0) {
                const size_t ci=(size_t)c.y*g_gridW+c.x;
                eligible[ci]=1;grassMasks[ci]=mask;++count;
                const unsigned tid=templates[slot];
                contactEdges[ci]=g_terrainGrassMasks.softBoundary.count(tid)!=0;
                // Roads also meet ordinary soil. Their saved foreground matte
                // must fade to the adjoining ground instead of ending on a cell box.
                if(tid>=93 && tid<=135)contactEdges[ci]|=2;
            }
        }
        generation = g_groundGen; width = g_gridW; height = g_gridH;detailState=details;
    }
    if (!count || !clear_blend_prepare(g_gridW, g_gridH, eligible,
                                       clear_blend_seed(g_bootScen), !strcmp(g_pack.theater,"DESERT")
                                           ? g_fx.sand_saturation : !strcmp(g_pack.theater,"SAND") ? 1.0f : g_fx.clear_saturation)) return;
    if (g_clearBlendPrepareOnly) return;
    static std::vector<ClearBlendCell> visible;
    visible.clear();
    for (size_t i = 0; i < g_pack.cell.size(); ++i) {
        const PackCell& source = g_pack.cell[i];
        const int x = source.x, z = source.y;
        if (x < 0 || z < 0 || x >= g_gridW || z >= g_gridH
            || !eligible[(size_t)z * g_gridW + x]
            || !cell_shown(x, z) || !cell_in_view(x, z)) continue;
        ClearBlendCell c;
        memset(&c, 0, sizeof c);
        c.x = x; c.z = z;c.grassMask=grassMasks[(size_t)z*g_gridW+x];
        if (((!strcmp(g_pack.theater,"DESERT") || !strcmp(g_pack.theater,"SAND")) && contactEdges[(size_t)z*g_gridW+x])
            || (contactEdges[(size_t)z*g_gridW+x]&2)) {
            const int nx[4]={x-1,x+1,x,x},nz[4]={z,z,z-1,z+1};
            for(int edge=0;edge<4;edge++)
                if(nx[edge]>=0 && nz[edge]>=0 && nx[edge]<g_gridW && nz[edge]<g_gridH)
                    c.groundEdges[edge]=(float)(grassMasks[(size_t)nz[edge]*g_gridW+nx[edge]]+1);
        }
        c.height[0] = terrain_cell_corner_y(x,z,x, z);
        c.height[1] = terrain_cell_corner_y(x,z,x + 1, z);
        c.height[2] = terrain_cell_corner_y(x,z,x + 1, z + 1);
        c.height[3] = terrain_cell_corner_y(x,z,x, z + 1);
        terrain_cell_light(source, tinted, c.light, c.tint);
        /* under the whole shroud the light is nought, and the ground already drawn is black */
        if (c.light[0] == 0.0f && c.light[1] == 0.0f && c.light[2] == 0.0f && c.light[3] == 0.0f
            && clear_blend_skip_dark()) continue;
        visible.push_back(c);
    }
    clear_blend_draw(visible, tinted);
    static unsigned reported = ~0u;
    if (reported != generation) {
        fprintf(stderr, "CLEARBLEND|td|scene=%s|original=CLEAR1+outlined-features|eligible=%d|visible=%lu\n",
                 g_bootScen, count, (unsigned long)visible.size());
        reported = generation;
    }
}

size_t g_tsGridCells = (size_t)-1;

/* THE JOIN BLEND (terrain_seam.h), drawn after the ground. */
void draw_terrain_seams(bool tinted, bool softCoast, GLuint atGL)
{
    if (terrain_texset_drawn() != FX_TEX_ENH) return;
    terrain_seams_ensure();
    if (!g_seams.ok) return;
    int nslots = 0;
    const TtSlot* tab = tt_table(g_pack.theater, &nslots);
    if (g_tsGridCells != g_pack.cell.size() || (int)g_tsGrid.size() != g_gridW * g_gridH) {
        g_tsGrid.assign((size_t)g_gridW * g_gridH, -1);
        for (size_t i = 0; i < g_pack.cell.size(); i++) {
            const PackCell& c = g_pack.cell[i];
            if (c.x >= 0 && c.y >= 0 && c.x < g_gridW && c.y < g_gridH)
                g_tsGrid[(size_t)c.y * g_gridW + c.x] = (int)i;
        }
        g_tsGridCells = g_pack.cell.size();
        g_tsSlotTmpl.assign(nslots, -1);
        for (int i = 0; i < nslots; i++)
            if (tab[i].slot < (unsigned)nslots) g_tsSlotTmpl[tab[i].slot] = tab[i].tmpl;
    }
    /* the strips go on unit 0, the ground's atlas on unit 1 for its water cut
       (terrain_seam.h, ts_strips_begin) */
    const PackTex& atl = g_pack.tex[terrain_atlas_index()];
    const float aus = (float)atl.uw / (float)atl.w, avs = (float)atl.uh / (float)atl.h;
    ts_strips_begin(tinted, atGL);
    for (int pass = 0; pass < 2; pass++) {            /* 0: left strips, 1: top strips */
        TsPass P;
        if (!ts_pass(g_seams, pass, &P)) continue;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, P.tex);
        g_tsBatch.clear();
        const bool cached = tcache_strips_draw(pass, tinted, aus, avs, nslots, tab);
        for (size_t i = 0; !cached && i < g_pack.cell.size(); i++) {
            const PackCell& a = g_pack.cell[i];
            if (!cell_shown(a.x, a.y) || !cell_in_view(a.x, a.y)) continue;
            const int sa = ts_slot_of_cell(a, nslots);
            if (sa < 0 || g_tsSlotTmpl[sa] <= 0) continue;               /* grass: nothing */
            const int bx = a.x + (pass ? 0 : 1), by = a.y + (pass ? 1 : 0);
            if (bx >= g_gridW || by >= g_gridH) continue;
            const int bi = g_tsGrid[(size_t)by * g_gridW + bx];
            if (bi < 0 || !cell_shown(bx, by)) continue;
            const int sb = ts_slot_of_cell(g_pack.cell[bi], nslots);
            if (sb < 0 || g_tsSlotTmpl[sb] <= 0 || (desert_detail_replaces(g_tsSlotTmpl[sb]) && !(g_tsSlotTmpl[sb]>=149 && g_tsSlotTmpl[sb]<=160))) continue;
            // The physical cliff and its explicit ground matte already own this
            // join. Old colour-only skirts have no matching depth/normal surface.
            if(fx_unified_lighting() && g_tsSlotTmpl[sb]>=13 && g_tsSlotTmpl[sb]<=50)continue;
            /* the strips of the painting that cell draws (enh_cell_variant) */
            const int sbv = sb * TS_VARS + enh_cell_variant(g_pack.cell[bi], sb);
            if ((*P.idx)[sbv] < 0) continue;
            if ((*P.feat)[sbv] && g_seams.cliffTmpl[g_tsSlotTmpl[sa] & 0xFFFF]) continue;   /* never over a cliff */
            float s[4]; unsigned char t[4][3];
            terrain_cell_light(a, tinted, s, t);
            ts_strip_emit(g_seams, pass, P, (*P.idx)[sbv], a.x, a.y, a.u0, a.u1, a.v0, a.v1,
                          aus, avs, s, t, tinted);
        }
        if (!cached) imm_draw_triangles(g_tsBatch, true);
    }
    ts_strips_end(tinted, softCoast, atl.gl, atGL);
}

GLuint g_terrainSurfaceAtlas=0;

void draw_terrain_layer(bool depthOnly)
{
    terrain_surface_prepare_td();
    if (fx_texset_get() == FX_TEX_REMASTER) terrain_remaster_ensure();
    if (fx_texset_get() == FX_TEX_ENH) terrain_enh_ensure();
    if (fx_texset_get() == FX_TEX_REMASTER && g_fx.experimental_textures
        && g_fx.experimental_relief && !strcmp(g_pack.theater, "TEMPERAT"))
        cliff_relief_ensure();
    const PackTex& at = g_pack.tex[terrain_atlas_index()];
    const float us = (float)at.uw / (float)at.w;   /* atlas was padded to power-of-two */
    const float vs = (float)at.uh / (float)at.h;
    /* THE HALF-TEXEL INSET, and it is only paid when bilinear filtering is on.
       The terrain is an ATLAS: every cell samples its own rectangle out of one sheet.
       Point sampling never leaves that rectangle, but a bilinear sample taken exactly
       ON its edge averages the first texel inside with the last texel of whatever the
       baker packed next door. Where that neighbour is one of the atlas's alpha-0 WATER
       HOLES the blended alpha falls under the 0.5 alpha test, the fragment is
       DISCARDED, and what shows through is the black clear colour: a hairline along
       every cell boundary, horizontal on screen because the N64 camera carries zero
       yaw so the grid's rows project straight across. That is the project owner's "horizontal black
       lines throughout all of the terrain", first run with the toggle on.

       Pulling each edge in by half a texel puts the sample on the first texel's own
       CENTRE instead of on the boundary, so it reads that texel and nothing else.
       Interior samples are untouched and still interpolate. The tile is scaled by one
       texel in 32, which is under a thousandth of a cell on screen.

       The sign follows the rectangle: a few terrain icons are packed mirrored and have
       u1 < u0, and insetting those the same way would push both edges OUTWARD. */
    /* NO INSET ANY MORE, and the reason is that it was the trim bug.
       
       Shrinking every tile's texture coordinates by half a texel stopped the atlas
       neighbour bleeding in, and shaved the outermost half-texel off every tile while it
       did. An organic shore edge drawn right to the tile boundary lost its last half
       texel, so adjacent cells stopped meeting: the project owner's "several pieces of trims in the
       maps are not correctly matching up", which reproduces with bilinear ON and vanishes
       with it OFF, because that is exactly when this line used to fire.

       The atlas carries a one-texel gutter of each tile's own edge now
       (n64_terrain.py, build_atlas), so a bilinear sample at the boundary blends the edge
       with a copy of itself. That IS the per-tile clamp the console's RDP performs, it
       costs no art, and it needs no compensation here. */
    const float hx = 0.0f;
    const float hy = 0.0f;
    /* Only pay for the second stage when the layer has something to draw. CMFLAT and
       a tint that floors to zero everywhere are both exactly the plain modulate. */
    const bool tinted = terrain_tint_live();

    const GLuint atGL = water_terrain_gl(at.gl);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, atGL);
    if (tinted) {
        glActiveTexture(GL_TEXTURE0);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, atGL);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_SUBTRACT);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
        /* ALPHA must stay the TEXEL's, untouched: it is the water hole the alpha
           test below cuts on, and the vertex alpha now carries the light. */
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);

        glActiveTexture(GL_TEXTURE1);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, at.gl);      /* never sampled; the stage needs one */
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PREVIOUS);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_ALPHA);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PREVIOUS);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
        glActiveTexture(GL_TEXTURE0);
    } else {
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    }
    /* Alpha 0 in the atlas is a WATER HOLE, not black. Without the alpha test the
       river and the shoreline paint as solid black slabs. */
    glEnable(GL_ALPHA_TEST);
    const bool softCoast = water_terrain_soft();
    if (softCoast) {
        /* ENHANCED: the coast tiles' alpha is a ramp about the cut (water_mod.h) and it
           is BLENDED, so the sand fades into the sea over a few texels instead of
           stopping at a one-texel step. Interior texels are alpha 1, a no-op blend. */
        /* NVIDIA can quantize a 0.999 reference to 1, making GREATER reject
           even opaque texels. GEQUAL 1 preserves the fully opaque depth core. */
        glAlphaFunc(depthOnly ? GL_GEQUAL : GL_GREATER, depthOnly ? 1.0f : 0.02f);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    } else
        glAlphaFunc(GL_GREATER, 0.5f);
    glColor3f(1.0f, 1.0f, 1.0f);
    /* The console's own tessellation, read off the cartridge's display list (the
       gterrain.c DL emitter at ROM 0x196FFC..0x197028): G_VTX loads the cell's four
       corners as NW, SW, NE, SE and G_TRI2 draws (0,1,2) and (2,1,3) -- so the shared
       diagonal is SW-NE. GL_QUADS would leave that choice to the driver, and on a cell
       whose four corners are not coplanar (133 of the 700 cells in GDI 1's rect) the
       two diagonals are DIFFERENT surfaces. The choice has to be ours, not Glide's --
       and terrain_y() below samples exactly these two triangles, so what a unit stands
       on is what is drawn. Backface culling is off, so the winding is safe. */
    int enhSlots = 0;
    tt_table(g_pack.theater, &enhSlots);
    const bool enhVar = terrain_atlas_index() == g_pack.terrainTexEnh && g_pack.terrainTexEnh >= 0
                      && !g_pack.enhVar.empty();
    /* One array for the whole pass, drawn once (terrain_seam.h, imm_draw_triangles):
       the same corners in the same order that used to go one call at a time. */
    static std::vector<ImmVert> cells;
    cells.clear();
    /* from the GPU when the cache can hold it (terrain_cache.h); this loop otherwise */
    const bool cached = tcache_cells_draw(tinted, us, vs, enhVar, enhSlots);
    for (size_t i = 0; !cached && i < g_pack.cell.size(); i++) {
        const PackCell& c = g_pack.cell[i];
        if (!cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y)) continue;
        if (cliff_relief_slot(c) >= 0 || terrain_surface_has_cell(c.x,c.y)) continue;
        const float x = (float)c.x, z = (float)c.y;
        /* Each vertex takes its exact CORNER height (PK9), so neighbouring cells
           share vertices and the stepped plateau edges come straight out of the
           console's own data (gterrain.c: vtx.y = heightmap[y*65+x] * 4). */
        const float y00 = terrain_cell_corner_y(c.x,c.y,c.x, c.y);
        const float y10 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y);
        const float y11 = terrain_cell_corner_y(c.x,c.y,c.x + 1, c.y + 1);
        const float y01 = terrain_cell_corner_y(c.x,c.y,c.x, c.y + 1);
        float u0 = c.u0 * us, u1 = c.u1 * us;
        float v0 = c.v0 * vs, v1 = c.v1 * vs;
        if (enhVar) {                    /* another painting of the piece (enh_cell_variant) */
            const int slot = ts_slot_of_cell(c, enhSlots);
            const int vk = enh_cell_variant(c, slot);
            if (vk) {
                const EnhVar& ev = g_pack.enhVar[slot];
                u0 += ev.du[vk] * us; u1 += ev.du[vk] * us;
                v0 += ev.dv[vk] * vs; v1 += ev.dv[vk] * vs;
            }
        }
        if (hx > 0.0f) {
            const float du = (u1 > u0) ? hx : -hx, dv = (v1 > v0) ? hy : -hy;
            u0 += du; u1 -= du; v0 += dv; v1 -= dv;
        }
        /* The console's per-corner shade, Gouraud across the cell. Corner values are
           shared with the neighbours, so the lighting is continuous across seams for
           the same reason the geometry is.

           THE SHROUD IS PART OF THAT LIGHT. gterrain.c writes the vertex alpha as
           shade * shroudByte / 255 (ROM 0x1965C0..0x1965E4), so shrouded ground is
           drawn dark and whatever the shroud layer paints over it lands on ground that
           is already dim. Without this factor the blanket was the only thing standing
           between the player and fully lit terrain, and it is translucent by design:
           55% of the ground showed through a mapped-but-unseen cell and 21.6% through
           the feather band around the whole reveal edge. The byte comes from the same
           per-corner coverage array the blanket's own vertex fade uses, so the two
           layers cannot disagree about where the edge is. */
        const float k00 = shroud_corner_vis(c.x,     c.y);
        const float k10 = shroud_corner_vis(c.x + 1, c.y);
        const float k11 = shroud_corner_vis(c.x + 1, c.y + 1);
        const float k01 = shroud_corner_vis(c.x,     c.y + 1);
        /* ONE SUN (sun_lambert, Enhanced only): the console's baked slope shade is
           replaced by the flat value it gives level ground, and the light pass shades
           the slope once, per pixel, from the smooth normal. Level ground is untouched
           either way: 160/255 is exactly what terrain_shade returns for it. */
        /* The sun's direction is computed every frame by the chain whether or not the
           shadow pass runs (fx_sun_dir), so this does not depend on shadow_on: with the
           term tied to the shadow pass, a chain with shadows off lit every field
           against no direction (G36d and G52 caught it on their shadow-off arms). */
        const bool oneSun = fx_unified_lighting() || (g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals);
        const float flat = 160.0f / 255.0f;
        const float s00 = (oneSun ? flat : terrain_shade(c.x,     c.y))     * k00;
        const float s10 = (oneSun ? flat : terrain_shade(c.x + 1, c.y))     * k10;
        const float s11 = (oneSun ? flat : terrain_shade(c.x + 1, c.y + 1)) * k11;
        const float s01 = (oneSun ? flat : terrain_shade(c.x,     c.y + 1)) * k01;
        if (tinted) {
            /* The cartridge's own vertex: RGB = the CM tint, ALPHA = the light. Both
               Gouraud, both shared with the neighbouring cells for the same reason
               the geometry is. The tint is computed FROM the light, shroud included,
               which is why these take the shroud byte rather than the cached grid. */
            unsigned char t00[3], t10[3], t11[3], t01[3];
            terrain_tint_shrouded(c.x,     c.y,     k00, t00);
            terrain_tint_shrouded(c.x + 1, c.y,     k10, t10);
            terrain_tint_shrouded(c.x + 1, c.y + 1, k11, t11);
            terrain_tint_shrouded(c.x,     c.y + 1, k01, t01);
            const float k = 1.0f / 255.0f;
            /* NW, SW, NE */
            imm_put(cells, x,        y00, z,        u0, v0, t00[0]*k, t00[1]*k, t00[2]*k, s00);
            imm_put(cells, x,        y01, z + 1.0f, u0, v1, t01[0]*k, t01[1]*k, t01[2]*k, s01);
            imm_put(cells, x + 1.0f, y10, z,        u1, v0, t10[0]*k, t10[1]*k, t10[2]*k, s10);
            /* NE, SW, SE */
            imm_put(cells, x + 1.0f, y10, z,        u1, v0, t10[0]*k, t10[1]*k, t10[2]*k, s10);
            imm_put(cells, x,        y01, z + 1.0f, u0, v1, t01[0]*k, t01[1]*k, t01[2]*k, s01);
            imm_put(cells, x + 1.0f, y11, z + 1.0f, u1, v1, t11[0]*k, t11[1]*k, t11[2]*k, s11);
            continue;
        }
        /* NW, SW, NE (alpha 1, as glColor3f gave it) */
        imm_put(cells, x,        y00, z,        u0, v0, s00, s00, s00, 1.0f);
        imm_put(cells, x,        y01, z + 1.0f, u0, v1, s01, s01, s01, 1.0f);
        imm_put(cells, x + 1.0f, y10, z,        u1, v0, s10, s10, s10, 1.0f);
        /* NE, SW, SE */
        imm_put(cells, x + 1.0f, y10, z,        u1, v0, s10, s10, s10, 1.0f);
        imm_put(cells, x,        y01, z + 1.0f, u0, v1, s01, s01, s01, 1.0f);
        imm_put(cells, x + 1.0f, y11, z + 1.0f, u1, v1, s11, s11, s11, 1.0f);
    }
    if (!cached) imm_draw_triangles(cells, false);
    terrain_surface_draw(0,atGL);
    if(!depthOnly) {
        draw_clear_blend_td(tinted); /* world and reflection, before feature join strips */
        draw_terrain_seams(tinted, softCoast, atGL);
        draw_td_road_joins(tinted);
        if(softCoast)glDepthMask(GL_FALSE);
    }
    draw_cliff_relief(false, tinted, us, vs);
    glDisable(GL_ALPHA_TEST);
    if (softCoast) glDisable(GL_BLEND);
    if (tinted) {
        /* Put the fixed pipe back exactly as every other pass expects to find it:
           unit 1 off, unit 0 back on MODULATE. Leaving GL_COMBINE bound here would
           silently recolour the next pass that binds a texture. */
        glActiveTexture(GL_TEXTURE1);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDisable(GL_TEXTURE_2D);
        glActiveTexture(GL_TEXTURE0);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    }
    foundation_steps_draw(0);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);   /* the shade is per-vertex; leave white behind */
}

/* Opaque land owns depth. The soft coastal colour fringe is blended only;
   partial-alpha water paint must not write a raised depth plate over the sea. */
void draw_terrain(bool colour)
{
    if(!water_fx_wanted()) { draw_terrain_layer(false);return; }
    GLboolean colourMask[4];glGetBooleanv(GL_COLOR_WRITEMASK,colourMask);
    glPushAttrib(GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT);
    glDepthFunc(GL_LEQUAL);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);glDepthMask(GL_TRUE);
    draw_terrain_layer(true);
    glColorMask(colourMask[0],colourMask[1],colourMask[2],colourMask[3]);glDepthMask(GL_FALSE);
    if(colour) draw_terrain_layer(false);
    glPopAttrib();
}

void water_corner(const PackCell& c,int cx, int cz, float du, float dv, float phase,
                         bool warp, float uvScale)
{
    float u = uvScale * (float)cx + du;
    float v = uvScale * (float)cz + dv;
    if (warp) {
        /* The console's argument is phase + (vtx.x + vtx.z) in ITS world units, which
           are 256 to the cell. Evaluated per SHARED corner, so neighbours agree and the
           sea cannot tear along a cell boundary. */
        const float ang = phase + 256.0f * (float)(cx + cz);
        u += WATER_WARP_REPEATS * sinf(ang);
        v += WATER_WARP_REPEATS * cosf(ang);
    }
    glTexCoord2f(u, v);
    /* THE SHROUD BYTE ON THE SEA. Same corner coverage the ground takes, applied for
       the same reason: the blanket over the sea is translucent across the whole feather
       band, so a sea floor drawn at full brightness reads straight through it.
       OURS, NOT DECODED: the cartridge's shroud-times-light arithmetic is read off the
       terrain colour pass (ROM 0x1965C0..0x1965E4); the water pass re-emits the terrain
       corners but where it takes its vertex colour from has not been disassembled.
       Registered in known-gap notes. */
    const float vis = shroud_corner_vis(cx, cz);
    glColor3f(vis, vis, vis);
    glVertex3f((float)cx, water_plane_floor_y(c,cx,cz), (float)cz);
}

/* The two triangles the console draws, shared diagonal SW-NE, exactly draw_terrain's. */
void water_cell_tris(const PackCell& c, float du, float dv, float phase,
                            bool warp, float uvScale)
{
    water_corner(c,c.x,     c.y,     du, dv, phase, warp, uvScale);   /* NW */
    water_corner(c,c.x,     c.y + 1, du, dv, phase, warp, uvScale);   /* SW */
    water_corner(c,c.x + 1, c.y,     du, dv, phase, warp, uvScale);   /* NE */
    water_corner(c,c.x + 1, c.y,     du, dv, phase, warp, uvScale);   /* NE */
    water_corner(c,c.x,     c.y + 1, du, dv, phase, warp, uvScale);   /* SW */
    water_corner(c,c.x + 1, c.y + 1, du, dv, phase, warp, uvScale);   /* SE */
}

void draw_water_quads(float du, float dv, float phase, bool warp, float uvScale)
{
    const std::vector<PackCell>& cells = water_cells();
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < cells.size(); i++) {
        const PackCell& c = cells[i];
        if (!cell_shown(c.x, c.y) || !cell_in_view(c.x, c.y) || (!water_plane_covers(c) && !water_cell_wet(c))) continue;
        water_cell_tris(c, du, dv, phase, warp, uvScale);
    }
    glEnd();
}
