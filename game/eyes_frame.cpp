/* eyes_frame.cpp -- one whole frame.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int    g_fpOn = -1;
Uint64 g_fpFrame0 = 0, g_fpLast = 0, g_fpWin0 = 0;
FpSec  g_fpSec[FPROF_SECTIONS];
int    g_fpN = 0, g_fpFrames = 0;
double g_fpWinSum = 0.0, g_fpWinWorst = 0.0;
bool   g_fpManual = false;

void fprof_mark(const char* name)
{
    g_glsQueryAfter = name;
    perf_trace_section(name);
    gpu_prof_mark(name);
    if (g_fpOn < 0) g_fpOn = getenv("OPENCNC3D_FRAMEPROF") ? 1 : 0;
    if (!g_fpOn) return;
    /* Diagnostic only: attribute GPU completion to each pass when timestamp
       queries are unavailable. This serializes the pipeline and must never be
       interpreted as ordinary frame timing. Default profiling remains nonblocking. */
    static const bool synchronize=[](){
        const char* value=getenv("OPENCNC3D_FRAMEPROF_SYNC");
        const bool enabled=value && strcmp(value,"0");
        if(enabled)printf("FRAMEPROFMODE|cpu+gpu-serialized|not-live-frame-time\n");
        return enabled;
    }();
    if(synchronize)glFinish();
    const Uint64 t = SDL_GetPerformanceCounter();
    if (!g_fpLast) { g_fpLast = g_fpFrame0 = g_fpWin0 = t; return; }
    int k = 0;
    while (k < g_fpN && g_fpSec[k].name != name) k++;
    if (k == g_fpN) {
        if (g_fpN >= FPROF_SECTIONS) {
            static bool said = false;
            if (!said) { said = true; printf("FRAMEPROFFULL|sections=%d|dropped=%s\n", FPROF_SECTIONS, name); }
            return;
        }
        g_fpSec[k].name = name; g_fpSec[k].ms = 0.0; g_fpSec[k].sum = 0.0; g_fpN++;
    }
    g_fpSec[k].ms += fprof_now_ms(g_fpLast, t);
    g_fpLast = t;
}

unsigned long g_fpQueryWin = 0, g_fpQueryWorst = 0;

void fprof_report(Uint64 t)
{
    const double mean = g_fpWinSum / (double)g_fpFrames;
    printf("FRAMEPROF|frames=%d|mean=%.2f|worst=%.1f", g_fpFrames, mean, g_fpWinWorst);
    for (int k = 0; k < g_fpN; k++)
        printf("|%s=%.2f", g_fpSec[k].name, g_fpSec[k].sum / (double)g_fpFrames);
    printf("\n");
    static unsigned long keptAt = 0, forgotAt = 0;
    printf("GLQUERY|frames=%d|mean=%.2f|worst=%lu|kept=%lu|forgot=%lu\n", g_fpFrames,
           (double)g_fpQueryWin / (double)g_fpFrames, g_fpQueryWorst,
           g_glsFramesKept - keptAt, g_glsFramesForgot - forgotAt);
    keptAt = g_glsFramesKept; forgotAt = g_glsFramesForgot;
    for (int k = 0; k < g_glsQuerySiteN; k++)
        printf("GLQUERYSITE|%s|%s:%d|per_frame=%.2f|after=%s\n", g_glsQuerySite[k].what, g_glsQuerySite[k].file,
               g_glsQuerySite[k].line, (double)g_glsQuerySite[k].n / (double)g_fpFrames, g_glsQuerySite[k].after);
    g_glsQuerySiteN = 0;
    g_fpQueryWin = 0; g_fpQueryWorst = 0;
    if (gls_query_verify())
        printf("GLQUERYVERIFY|checked=%lu|mismatches=%lu|skips=%lu|foreign=%lu|frames_kept=%lu|frames_forgot=%lu\n",
               g_glsVerifyChecked, g_glsVerifyMismatches, g_glsVerifySkips, g_glsVerifyForeign,
               g_glsFramesKept, g_glsFramesForgot);
    fflush(stdout);
    if(getenv("OPENCNC3D_PERFDETAIL")) {
        mesh_batch_dump();mesh_prepared_draw_dump();mesh_prepared_bulk_dump();mesh_prepared_cache_dump();ebld_texture_ready_dump();livery_wanted_cache_dump();mesh_range_cull_dump();mesh_depth_direct_dump();clear_blend_gpu_dump();mesh_direct_glow_dump();
#ifdef _WIN32
        wave_static_report();
#endif
        evhc_pick_frame_dump();pick_projection_dump();world_snapshot_dump();
        printf("TERRAINSUNCACHE|hits=%lu|misses=%lu\n",g_terrainShadowHits,g_terrainShadowMisses);
        printf("CORPSEGRID|tested=%lu|objects=%zu|bodies=%zu\n",g_irPushCandidates,g_objects.size(),g_irBody.size());
    }
    for (int k = 0; k < g_fpN; k++) g_fpSec[k].sum = 0.0;
    g_fpFrames = 0; g_fpWinSum = 0.0; g_fpWinWorst = 0.0; g_fpWin0 = t;
}

void fprof_end(void)
{
    gpu_prof_end();
    const unsigned long queries = g_glsQueries;
    g_glsQueries = 0;
    if (g_fpOn <= 0 || !g_fpLast) { g_glsQuerySiteN = 0; return; }
    g_fpQueryWin += queries;
    if (queries > g_fpQueryWorst) g_fpQueryWorst = queries;
    const Uint64 t = SDL_GetPerformanceCounter();
    const double total = fprof_now_ms(g_fpFrame0, t);
    g_fpFrames++;
    g_fpWinSum += total;
    const double mean = g_fpWinSum / (double)g_fpFrames;
    if (total > 25.0 && total > 2.0 * mean && g_fpFrames > 3) {
        printf("FRAMESPIKE|%.1fms|mean=%.1f", total, mean);
        for (int k = 0; k < g_fpN; k++)
            if (g_fpSec[k].ms >= 1.0) printf("|%s=%.1f", g_fpSec[k].name, g_fpSec[k].ms);
        printf("\n");
    }
    if (total > g_fpWinWorst) g_fpWinWorst = total;
    for (int k = 0; k < g_fpN; k++) { g_fpSec[k].sum += g_fpSec[k].ms; g_fpSec[k].ms = 0.0; }
    if (!g_fpManual && fprof_now_ms(g_fpWin0, t) >= 5000.0) fprof_report(t);
    g_fpFrame0 = g_fpLast = t;
    g_glsQueryAfter = "frame start";
}

/* THE PLACEMENT GHOST: the pending building itself, see-through, standing where it would
   stand, green while the footprint takes it and red while it does not. The fourth layer
   of the modern placement cursor (the block in cnc_sidebar.h has the other three).

   IT IS THE REAL MODEL, through the same door the object loop uses (draw_object_mesh),
   so Enhanced shows the remastered building, the authored one where installed, or the
   cartridge's, whichever the placed building would be drawn with. The object is made up
   here and never enters g_objects: a complete building of the player's house, at full
   strength, with no heap id, so nothing keyed on an id can find it.

   A DEPTH PASS FIRST, so the ghost is one clean translucent skin rather than a stack of
   every face behind every other face. It writes depth only (colour masked off); the two
   colour passes after it draw where that depth is matched, without writing depth: one
   blended, one added on top for the glow. The
   ghost's depth is left in the buffer, which is what a solid model would leave, and
   nothing after it in the world pass tests against it.

   The tint and alpha go through draw_mesh's own per-draw hooks (g_meshTintR,
   g_meshAlphaScale), so this needs no second vertex pipeline, and a colour mask and a
   depth mask are fixed function: the Voodoo 2 draws it as it stands. */
void draw_place_ghost(void)
{
    if (!place_modern() || !g_sbOn || !g_sbPlacing || g_sbHoverX < 0
        || g_sbPlaceIdx < 0 || g_sbPlaceIdx >= (int)g_sbState.entry.size()) return;
    const SbEntry& e = g_sbState.entry[g_sbPlaceIdx];
    int bw = 1, bh = 1;
    sb_place_dims(&bw, &bh);

    SimObject g;
    memset(&g, 0, sizeof g);
    g.kind = K_BUILDING;
    snprintf(g.type, sizeof g.type, "%s", e.name);
    if (const char* art = type_art_alias(g.type)) {
        snprintf(g.mtype, sizeof g.mtype, "%s", g.type);
        snprintf(g.type, sizeof g.type, "%s", art);
    }
    snprintf(g.house, sizeof g.house, "%s", g_playerHouse);
    g.act = -1;
    for (size_t i = 0; i < g_objects.size(); i++)
        if (is_players(g_objects[i]) && g_objects[i].act >= 0) { g.act = g_objects[i].act; break; }
    if (g.act < 0) g.act = g_sb.nod ? 1 : 0;
    g.cx = g.tcx = g_sbHoverX;
    g.cy = g.tcy = g_sbHoverY;
    g.fw = bw; g.fh = bh;
    g.ex = g.wx = (float)g_sbHoverX + (float)bw * 0.5f;
    g.ez = g.wz = (float)g_sbHoverY + (float)bh * 0.5f;
    g.face = g.tface = -1;
    g.id = -1;
    g.lx = g.ly = -1;
    g.str = g.maxstr = 1;
    g.doing = g.dostage = -1;
    g.makecnt = g.doorstage = g.status = -1;
    g.pips = 0; g.maxpips = -1;
    g.flashme = -1;
    g.group = -1;
    g.nav = g.tar = -1;
    g.rideKey = -1;
    g.wobmode = -1;

    const int mi = mesh_for(g);
    if (mi < 0) return;                   /* nothing to draw it with: the footprint stands alone */
    const bool ok = sb_legal_origin(g_sbHoverX, g_sbHoverY);
    /* THE WALL LINE: a wall piece placed in line with one of the player's own lays the
       pieces between as well (sb_wall_fill_cells), and the ghost stands on each of them,
       so the line reads before the click exactly as it will be built. */
    int fill[64];
    const int nfill = sb_wall_fill_cells(fill, 64);
    struct GhostAt {
        SimObject* g; int mi; const int* fill; int nfill;
        void operator()(int pass) const
        {
            const int cx = g->cx, cy = g->cy;
            const float wx = g->wx, wz = g->wz;
            draw_object_mesh(mi, *g, pass);
            for (int k = 0; k < nfill; k++) {
                const int fx = fill[k] % SB_STRIDE, fz = fill[k] / SB_STRIDE;
                g->cx = g->tcx = fx; g->cy = g->tcy = fz;
                g->ex = g->wx = wx + (float)(fx - cx);
                g->ez = g->wz = wz + (float)(fz - cy);
                draw_object_mesh(mi, *g, pass);
            }
            g->cx = g->tcx = cx; g->cy = g->tcy = cy;
            g->ex = g->wx = wx; g->ez = g->wz = wz;
        }
    } ghost_at_all = { &g, mi, fill, nfill };

    g_placeGhostPass = true;
    g_meshNoShroud = true;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);

    /* 1: depth only */
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    ghost_at_all(MODE_OPAQUE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glEnable(GL_TEXTURE_2D);
    ghost_at_all(MODE_CUTOUT);
    glDisable(GL_ALPHA_TEST);

    /* 2: the colour, on the surface pass 1 kept */
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (ok) { g_meshTintR = 150; g_meshTintG = 255; g_meshTintB = 170; }
    else    { g_meshTintR = 255; g_meshTintG = 110; g_meshTintB = 100; }
    g_meshAlphaScale = 120;
    glEnable(GL_TEXTURE_2D);
    ghost_at_all(MODE_OPAQUE);
    glEnable(GL_TEXTURE_2D);
    ghost_at_all(MODE_CUTOUT);
    /* 3: THE GLOW, the same skin again, added rather than blended, so the ghost reads as
       light cast in the shape of the building rather than as a dim copy of it. */
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    g_meshAlphaScale = 70;
    glEnable(GL_TEXTURE_2D);
    ghost_at_all(MODE_OPAQUE);
    glEnable(GL_TEXTURE_2D);
    ghost_at_all(MODE_CUTOUT);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    g_meshAlphaScale = 255;
    g_meshTintR = g_meshTintG = g_meshTintB = 255;

    glDisable(GL_TEXTURE_2D);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    g_meshNoShroud = false;
    g_placeGhostPass = false;
}

int g_gunHeldChoice = -1, g_gunHeldToken = 0;
Uint32 g_gunHeldSince = 0;

void gun_game_clock(int x, int y, int w, int h, int scale, Uint32 held)
{
    const DB_Shape* clock = g_dbPack ? db_shape(g_dbPack, "CLOCK") : nullptr;
    if (!clock || clock->frames <= 1 || clock->w > 64 || clock->h > 48) return;
    unsigned char pixels[64 * 48] = {}, rgba[64 * 48 * 4] = {};
    DB_Surface mask;
    db_surface_init(&mask, clock->w, clock->h, pixels);
    const int frame = std::min(clock->frames - 1, 1 + (int)(held * (clock->frames - 1) / GUN_CHOICE_HOLD_MS));
    db_draw_shape(&mask, clock, frame, 0, 0);
    for (int i = 0; i < clock->w * clock->h; ++i) {
        if (!pixels[i]) continue;
        rgba[i * 4] = rgba[i * 4 + 1] = rgba[i * 4 + 2] = 168;
        rgba[i * 4 + 3] = 180;
    }
    h6_upload(&g_gunClockTex, rgba, clock->w, clock->h);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    glColor4f(1, 1, 1, 1);
    h6_tex_quad(g_gunClockTex, clock->w, clock->h, x, y, x + w * scale, y + h * scale);
    glDisable(GL_BLEND);
}

// Gun Game uses the sidebar's original cameo textures at whole-pixel scale.
bool gun_game_hud(int fbw, int fbh, int click_x, int click_y)
{
    if (!gun_game_match() || !BrainGunOffer || g_gameOver.valid || sb_super_armed() || ga_open()) return false;
    const char* choices[2] = {};
    const int token = BrainGunOffer(0, &choices[0], &choices[1]);
    if (!token) { g_gunHeldChoice = -1; return false; }

    const int scale = std::max(1, std::min(fbw / 400, fbh / 360));
    const int count = choices[1] ? 2 : 1;
    const int card_width = std::min(176, (fbw / scale - (count - 1) * 8 - 24) / count);
    const int width = (count * card_width + (count - 1) * 8 + 24) * scale;
    const int height = 116 * scale;
    const int x = (fbw - width) / 2, y = (fbh - height) / 2;
    const auto choice_at = [&](float col, float row) {
        for (int i = 0; i < count; ++i) {
            const int bx = x + (12 + i * (card_width + 8)) * scale;
            if (col >= bx && col < bx + card_width * scale
                && row >= y + 28 * scale && row < y + 104 * scale) return i;
        }
        return -1;
    };
    if (click_x >= 0) {
        if (click_x < x || click_x >= x + width || click_y < y || click_y >= y + height) return false;
        g_gunHeldChoice = choice_at(click_x, click_y);
        g_gunHeldToken = token;
        g_gunHeldSince = SDL_GetTicks();
        return true;
    }
    if (g_gunHeldToken != token || choice_at(g_mouseScrC, g_mouseScrR) != g_gunHeldChoice)
        g_gunHeldChoice = -1;
    const Uint32 held = g_gunHeldChoice >= 0 ? SDL_GetTicks() - g_gunHeldSince : 0;
    if (g_gunHeldChoice >= 0 && held >= GUN_CHOICE_HOLD_MS) {
        BrainGunChoose(0, token, g_gunHeldChoice);
        g_gunHeldChoice = -1;
    }

    begin_overlay(fbw, fbh);
    sb_rect(x, y, x + width, y + height, 0.085f, 0.08f, 0.075f, 1.0f);
    sb_frame(x, y, x + width, y + height, 0.63f, 0.53f, 0.32f, 1.0f);
    const char* heading = "HOLD TO CHOOSE YOUR NEXT UNIT";
    sb_text((fbw - sb_text_w(heading, scale)) / 2, y + 9 * scale, heading, scale, 1.0f, 0.85f, 0.54f);
    for (int i = 0; i < count; ++i) {
        const int bx = x + (12 + i * (card_width + 8)) * scale, by = y + 28 * scale;
        const bool hover = g_mouseScrC >= bx && g_mouseScrC < bx + card_width * scale
                           && g_mouseScrR >= by && g_mouseScrR < by + 76 * scale;
        sb_rect(bx, by, bx + card_width * scale, by + 76 * scale, hover ? 0.32f : 0.16f, 0.14f, 0.105f, 1.0f);
        sb_frame(bx, by, bx + card_width * scale, by + 76 * scale, hover ? 1.0f : 0.47f, 0.37f, 0.23f, 1.0f);
        const SbTex* art = sb_cameo(choices[i]);
        if (!art) art = sb_cameo_true(choices[i]);
        if (art && art->uw <= card_width - 8 && art->uh <= 52) {
            const float cx = bx + ((card_width - art->uw) * scale) / 2;
            const float cy = by + ((56 - art->uh) * scale) / 2;
            const float u = (float)art->uw / art->w, v = (float)art->uh / art->h;
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, art->gl);
            glColor4f(1, 1, 1, 1);
            glBegin(GL_QUADS);
            glTexCoord2f(0,0); glVertex2f(cx, cy);
            glTexCoord2f(u,0); glVertex2f(cx + art->uw * scale, cy);
            glTexCoord2f(u,v); glVertex2f(cx + art->uw * scale, cy + art->uh * scale);
            glTexCoord2f(0,v); glVertex2f(cx, cy + art->uh * scale);
            glEnd();
            if (g_gunHeldChoice == i) gun_game_clock((int)cx, (int)cy, art->uw, art->uh, scale, held);
        }
        const char* title = gun_hud_unit_name(choices[i]);
        if (sb_text_w(title, 1) > card_width - 8) title = choices[i];
        sb_text(bx + (card_width * scale - sb_text_w(title, scale)) / 2,
                by + 59 * scale, title, scale, 0.94f, 0.91f, 0.83f);
    }
    end_overlay();
    return true;
}

void cloak_draw_ghosts(void)
{
    g_cloakGhosts = 0;
    /* under the light pass the passes themselves drew it, on its share of the pixels */
    if (cloak_screen_now()) {
        for (size_t k = 0; k < g_objects.size(); k++)
            if (cloak_ghost(g_objects[k]) && visible(g_objects[k])) g_cloakGhosts++;
        return;
    }
    bool any = false;
    for (size_t k = 0; k < g_objects.size() && !any; k++)
        any = cloak_ghost(g_objects[k]) && visible(g_objects[k]);
    if (!any) return;
    EVHCPFNBLENDCOLOR blendColor = evhc_glBlendColor();
    if (!blendColor) return;
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_BLEND);
    const unsigned char tr = g_meshTintR, tg = g_meshTintG, tb = g_meshTintB;
    int drawn = 0;
    for (size_t k = 0; k < g_objects.size(); k++) {
        const SimObject& o = g_objects[k];
        if (!cloak_ghost(o) || !visible(o)) continue;
        const float a = cloak_alpha(o);
        /* its depth: solid and cut-out parts, no colour */
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        cloak_draw_one(o, MODE_OPAQUE);
        glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
        cloak_draw_one(o, MODE_CUTOUT);
        glDisable(GL_ALPHA_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        /* the player's own ghost's darkening, faded in and out with its alpha (cloak_tint) */
        const float bt = cloak_tint(o);
        if (bt > 0.0f) {
            float gr, gg, gb;
            cloak_tint_toward(o, &gr, &gg, &gb);
            g_meshTintR = (unsigned char)(tr + (gr - tr) * bt + 0.5f);
            g_meshTintG = (unsigned char)(tg + (gg - tg) * bt + 0.5f);
            g_meshTintB = (unsigned char)(tb + (gb - tb) * bt + 0.5f);
        }
        /* its colour at its share, on that depth */
        blendColor(0.0f, 0.0f, 0.0f, a);
        glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
        cloak_draw_one(o, MODE_OPAQUE);
        glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
        cloak_draw_one(o, MODE_CUTOUT);
        glDisable(GL_ALPHA_TEST);
        /* and its translucent parts, their own blend, their alpha scaled by the share */
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        g_meshAlphaScale = (unsigned char)(a * 255.0f + 0.5f);
        cloak_draw_one(o, MODE_XLU);
        g_meshAlphaScale = 255;
        g_meshTintR = tr; g_meshTintG = tg; g_meshTintB = tb;
        drawn++;
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    g_cloakGhosts = drawn;
}

/* a world point through the chain's camera to the scene target's pixels, from its middle */
bool cloak_scene_px(float x, float y, float z, float* px, float* py)
{
    const float* m = g_fxVP;
    const float cx = m[0] * x + m[4] * y + m[8] * z + m[12];
    const float cy = m[1] * x + m[5] * y + m[9] * z + m[13];
    const float cw = m[3] * x + m[7] * y + m[11] * z + m[15];
    if (cw <= 1e-6f) return false;
    *px = cx / cw * 0.5f * (float)g_fxScene.w;
    *py = cy / cw * 0.5f * (float)g_fxScene.h;
    return true;
}

float g_cloakShimmerPix = 0.0f;

int cloak_shimmer_mask(float* pix, int* step, int colour)
{
    if (!cloak_shimmer_now()) return 0;
    bool any = false;
    for (size_t k = 0; k < g_objects.size() && !any; k++)
        any = cloak_shimmer(g_objects[k]) > 0.0f && visible(g_objects[k]);
    if (!any || !pix || !step) return any ? 1 : 0;
    *step = g_engineFrame > 0 ? g_engineFrame : 0;
    EVHCPFNBLENDCOLOR blendColor = evhc_glBlendColor();
    if (!blendColor) return 0;
    if (colour) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ZERO, GL_CONSTANT_COLOR);
    } else {
        glDisable(GL_BLEND);
    }
    g_cloakScreenDepth++;
    int drawn = 0;
    float best = 0.0f;
    for (size_t k = 0; k < g_objects.size(); k++) {
        const SimObject& o = g_objects[k];
        const float w = cloak_shimmer(o);
        if (w <= 0.0f || !visible(o)) continue;
        const float y = terrain_y(o.wx, o.wz) + alt_lift(o);
        float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f;
        bool left = false;
        if (cloak_scene_px(o.wx, y, o.wz, &x0, &y0)) {
            left = x0 > 0.0f;
            if (cloak_scene_px(o.wx + 1.0f, y, o.wz, &x1, &y1)
                && cloak_scene_px(o.wx, y, o.wz + 1.0f, &x2, &y2)) {
                const float a = hypotf(x1 - x0, y1 - y0), b = hypotf(x2 - x0, y2 - y0);
                best = std::max(best, std::max(a, b) / 24.0f);
            }
        }
        if (colour)
            blendColor(1.0f - w, left ? 0.0f : 1.0f,
                       1.0f - (1.0f - CLOAK_GHOST_SHADE) * cloak_tint(o), 1.0f);
        cloak_draw_one(o, MODE_OPAQUE);
        glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.5f);
        cloak_draw_one(o, MODE_CUTOUT);
        glDisable(GL_ALPHA_TEST);
        drawn++;
    }
    g_cloakScreenDepth--;
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    /* NO COARSER THAN AT THE DEFAULT ZOOM. Nearer in, a 1995 pixel grows with the
       picture, and at the nearest zooms on a large window its steps were eight to twelve
       screen pixels: the shimmer moved whole slabs of a cloaking tank sideways, which
       read as a model drawn in broken chunks rather than as a wobble. The grid keeps the
       size it has at the default distance from there in, so the default view is the
       1995 grid exactly and a nearer one is a finer wobble over a larger tank. */
    if (g_camMode == CAM_N64 && g_dist < N64_DIST_DEF && g_dist > 0.0f)
        best *= g_dist / N64_DIST_DEF;
    *pix = best > 1.0f ? best : 1.0f;
    if (colour) g_cloakShimmerPix = *pix;
    return drawn;
}

void draw_frame(int fbw, int fbh)
{
    if (g_gunGraphicsBeforeMatch >= 0 && fx_mode_of(&g_fx) != FX_MODE_ENHANCED)
        gmw_switch_quiet(FX_MODE_ENHANCED);
    if (g_optOpen || g_cxOpen || g_chatEntry || g_gameOver.valid) g_gunHeldChoice = -1;
    rly_frame_begin();   /* a Rally keeps its sidebar off and its Enhanced picture */
    /* a frame is progress (stuck_watch), and in a running mission the crash stage says the
       drawing is under way while it is, handed back however this returns */
    stuck_beat();
    struct DrawStage {
        const char* was;
        DrawStage() : was(g_bootStage) {
            if (was && !strcmp(was, "mission running"))
                g_bootStage = "mission running: drawing the frame";
        }
        ~DrawStage() { g_bootStage = was; }
    } drawStage;
    gls_frame_begin();      /* nothing cached about GL state survives into a new frame */
    ra3d_enforce_scene();   /* a Red Alert mission with no 3D scene stays in Classic */
    g_drawFrameSerial++;
    /* (a vehicle type first seen in play: one of its wreck textures, ahead of its first death) */
    evhc_prepare_frame();
    /* the ember glow's kept pieces age every frame, so they are released while no glow
       is drawn (the camera away from a burning base, every damaged building repaired) */
    mesh_glow_frame_begin();
    g_meshBatchEditor = g_editOn;
    if (g_editOn) g_groundGen++;      /* the editor rewrites the ground in place */
    if (g_fx.dos_classic && !g_editOn) {
        dos2d_scene(fbw, fbh);
        ga_draw_world(fbw, fbh);
        if (!gun_game_draw_winner(fbw, fbh) && !g_cxOpen && !g_optOpen && !g_chatEntry) {
            if (gun_game_draw_puzzle(fbw, fbh) || ga_draw_panel(fbw, fbh) || gun_game_hud(fbw, fbh)) draw_cursor_top(fbw, fbh);
            else gun_game_draw_hover(fbw, fbh);
        }
        return;
    }
    ra3d_frame_begin();   /* Red Alert outside Classic draws its own sprites (ra3d_sprites_mod.h) */
    terrain_range_refresh();
    /* The radar cursor needs the framebuffer to unproject the four screen corners, and
       it is drawn from inside the sidebar's CPU rasteriser, which is handed no size. */
    g_fbW = fbw; g_fbH = fbh;
    /* The editor's free camera outranges the ROM's fixed-rig far plane; see
       g_camFarBoost at set_camera. 192 cells clears the far corner of a 64x64 board
       from any reachable eye. Here, not in game_loop, so every draw path -- live,
       script, shot -- agrees. Zero for the game and for playtest. */
    g_camFarBoost = (g_editOn || g_freeCam) ? 192.0f : 0.0f;
    /* The authored art set's observer, zeroed here so a dump reads ONE frame. */
    g_m3Drawn = g_m3Tris = g_m3Turn = g_m3InfDrawn = g_m3InfFall = 0;
    g_m3InfViewCulled = g_m3InfSockOnly = 0;
    g_n64fixDrawn = 0;
    g_m3InfLod[0] = g_m3InfLod[1] = g_m3InfLod[2] = g_m3InfLod[3] = 0;
    g_m3InfCloth = 0;
    /* And the soldiers' pose cache, which holds one frame's poses and its own tally. */
    m3_pose_frame();
    apply_move_smoothing();
    /* THE RACERS AND THE CAMERA (rally_mod.h): each racer drawn where the race has it
       between its last two ticks, and the view on the player's vehicle. After the
       smoothing, which they replace for the racers, and before anything is drawn. */
    rly_frame(fbw, fbh);

    /* TIER 2. If the post chain is on, the world is drawn into an offscreen buffer at
       ss_scale times the window and the chain resolves it back down before the sidebar
       draws. rw/rh differ from fbw/fbh ONLY in the viewport below: every projection in
       this function still takes fbw/fbh, so the camera frames the identical picture
       and only the sampling rate changes. That is the whole of the supersampling, and
       it is why the pick, the camera clamp and the radar are untouched by it.
       With the chain off, rw==fbw and nothing at all has been bound. */
    g_fxCasters = fx_draw_shadow_casters;
    g_fxInfCasters = fx_draw_inf_casters;
    g_fxGroundNormals = fx_draw_terrain_normals;
    g_fxMeshBake = fx_draw_mesh_bake;
    g_fxCloakMask = cloak_shimmer_mask;
    g_fxSpecDraw = evhc_draw_spec;
    g_fxSpecWant = evhc_spec_want;
    int rw = fbw, rh = fbh;
    fx_world_begin(fbw, fbh, &rw, &rh);

    /* TIER 2. WHEN THE SUN IS ON, THE CARTRIDGE'S OWN SHADOWS ARE SWITCHED OFF -- all
       FOUR mechanisms, because the console has four and missing one leaves a single
       class of object wearing two shadows at different angles, which reads as a bug
       in the new one. They are: the models' own prim_texa/xlu shadow FACES (pass 4),
       the wall shadow quads, the infantry sprite blob, and the PKD vehicle/aircraft
       shadow table. This one boolean gates all four; nothing else in the file may
       decide it independently. */
    const bool cartShadows = !fx_shadows_replace_cartridge();

    cnc_screen_viewport(rw, rh);
    /* BLACK, not a dark blue-grey. Everything past the drawn terrain shows the clear
       colour and the shroud beside it draws pure black, so a (10,13,18) clear painted
       the map edge as a visible border against the shroud. The cartridge fills black
       (G_SETFILLCOLOR 0x00010001, ROM 0x53578) and gets there the other way: it draws
       its whole 64x64 grid, but cells outside the mission rect are never mapped, so
       opaque shroud covers them. Do NOT chase this by widening g_terrainMargin or
       cell_shown() instead -- out-of-rect cells carry whatever height the mission
       artist parked there and would draw as phantom terrain, which is the bug the
       clip was added to kill. */
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    /* The editor's horizon goes here, immediately after the clear and before any world
       geometry: drawing it before draw_frame put it under the clear, which wiped it. */
    if (g_editOn) edit_draw_horizon(fbw, fbh);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glShadeModel(GL_SMOOTH);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    /* The per-corner shroud field, built ONCE here rather than inside shroud_draw_soft.
       The blanket draws near the end of the frame, but the object passes now sample the
       same field (shroud_env_at), and reading a field built after them would light every
       object off LAST frame's shroud. The ground and the things standing on it must
       agree; on the console they cannot disagree, because both read the same bytes.
       Brought up to date rather than rebuilt: every write to what the field is made of
       marks it dirty (a fetched snapshot, a new or cleared grid, a reveal, the rim verb)
       and the mode it was built in is compared as well, so a frame in which none of that
       happened keeps the field it already has. With the fog off that is every frame. */
    shroud_corners_sync();
    shroud_cache_check_field();   /* OPENCNC3D_SHROUD_CACHE=verify only */
    fprof_mark("prep + shroud corners");

    /* One place decides where the camera legally is, and it is the place that knows the
       real framebuffer size. Zoom changes and window resizes are covered for free. */
    /* THE PERSPECTIVE ROW'S YAW, written ahead of the clamp so the clamp cages the
       turned view (view_ground_bounds reads g_camYaw). Classic writes the zero that was
       always there. */
    cam_apply_option();
    if (g_clamp_camera)
        clamp_camera(fbw, fbh);
    set_camera(fbw, fbh);

    /* What the camera can see this frame, for the terrain test. Computed AFTER the clamp
       so it describes the view that is about to be drawn and not the one before it. */
    view_ground_bounds(fbw, fbh, &g_viewX0, &g_viewX1, &g_viewZ0, &g_viewZ1);
    g_viewValid = true;
    infdeath_view_begin();
    destruction_view_refresh();
    /* The terrain cull box rides the same clamped camera, for the same reason. */
    terrain_cull_bounds(fbw, fbh);
    /* And the trees' box, which is the same rays asked at the height a canopy reaches.
       Here rather than inside the tree passes because all four of them want the one
       answer, and two of them run with the matrices of another view entirely. */
    tree3d_cull_bounds(fbw, fbh);
    /* The tree counters are zeroed HERE and not with the mesh counters further down,
       because the sun map draws its casters before that point and would have its whole
       tally wiped a few lines after making it. */
    g_nTreeLit = g_nTreeLitCut = g_nTreeNrm = g_nTreeNrmCut = 0;
    g_nTreeSun = g_nTreeSunCut = g_nTreeRefl = g_nTreeReflCut = 0;
    g_folFrame++;             /* the scattered foliage rebuilds at most once a frame */
    g_castBoxSunOn = g_castBoxReflOn = 0;

    /* TIER 2. The screen-space passes reconstruct a world position from the depth
       buffer, which needs this frame's own view-projection; and the sun's box is
       fitted to the ground rectangle just computed, so the shadow texels stay dense
       at every zoom instead of being a constant that is coarse close in and wasted
       far out. Both have to happen HERE: after set_camera, before any world geometry. */
    fx_capture_camera();
    g_fxViewX0 = g_viewX0; g_fxViewX1 = g_viewX1;
    g_fxViewZ0 = g_viewZ0; g_fxViewZ1 = g_viewZ1;
    /* THE CHAIN'S ONLY CLOCK, and it is handed IN rather than read in there, which is
       what keeps the post chain's determinism promise a promise. engine_time is the
       brain's own frame plus the sub-tick phase, in ticks at 15 a second, so this is
       seconds of SIMULATED time: identical on two runs of the same script, and no
       faster on a machine that draws more frames. Only the cloud deck reads it. A wall
       clock here would break G4 and G36c; a rendered-frame count would leave those
       green and make the weather race the frame rate, which is the harder one to see. */
    g_fxTime = engine_time() * (1.0f / 15.0f);
    terrain_surface_prepare_scene();
    ground_rev_sync();    /* which cells that moved (terrain_surface.h), for the caches that redo only those */
    /* THE WATER PLANE BEFORE ANY PASS STANDS A PLANT. Plants stand on terrain_y, which
       reads the water plane, and the first pass that drew foliage (the sun's map) came
       before the terrain pass that builds the plane: every chunk was built on a plane not
       yet there and kept the epoch 0, so the mission's first building placed, sold or lost
       rebuilt all of them at once (foliage3d_prepare keeps a chunk only on its own plane). */
    if (water_fx_wanted()) water_field_sync();
    fprof_mark("relief surface");
    fx_gather_lights();
    evhc_gather_lamps();  /* the remastered vehicles' lamps, in slots of their own (evhc_mod.h) */
    tibglow_frame();      /* the crystals' colour and the field's light, before any draw */
    bounce_frame();       /* the ground's bounce map, rebuilt when the ground changes */
    /* Asked here and not beside the caster hookup above: the GL entry points the soldier
       art needs are resolved inside fx_world_begin, so on the first frame drawn the
       answer before it is no. */
    g_fxInfSoldiers = m3inf_available() ? 1 : 0;
    g_fxInfWant = (g_fxInfSoldiers && g_fx.m3inf_shadow) ? 1 : 0;
    sun_recv_floor();
    fx_shadow_stage();
    fprof_mark("sun shadow map");

    /* The native passes retain their cartridge order. Enhanced captures the bed,
       writes opaque terrain depth, resolves live water, then composites the native
       dry-bank colour feather once. The projected opaque mask protects dry land;
       resolving after the feather would erase it into a hard alpha-core cut. */
    /* RED ALERT draws its own mission's ground here instead (ra3d_terrain.h): the sea,
       the terrain and the coast below all belong to the placeholder pack the module loads,
       and none of them may show. Everything after this stands on Red Alert's ground. */
    if (g_raModule) {
        ra3d_world_ground();
        fprof_mark("terrain");
    } else {
    draw_seabed();
    fprof_mark("seabed");
    draw_water();
    fprof_mark("water");
    const bool coastColourDeferred = g_waterSurfaceDeferred;
    draw_terrain(!coastColourDeferred);
    fprof_mark("terrain depth");
    water_fx_draw_after_terrain();
    if(coastColourDeferred) {
        glPushAttrib(GL_DEPTH_BUFFER_BIT);
        glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);
        draw_terrain_layer(false);
        glPopAttrib();
    }
    fprof_mark("terrain colour");
    /* ENHANCED (water_mod.h): after the terrain, the wash laps a little way up the
       sand and the foam rolls over the opaque edge that used to be the coast. */
    water_shore_draw();
    fprof_mark("shore");
    }
    /* GROUND VARIATION, in the band the flat ground art already occupies: after the
       terrain and the shore, before anything that stands on the ground. Drawn here and
       with no depth written, a patch cannot reach a vehicle or a structure however the
       camera is pointed, because everything that could catch one is drawn later and
       nearer. */
    mottle_draw();
    fprof_mark("mottle");
    /* AFTER terrain: the real tiberium art is a flat decal with depth writes off,
       so anything opaque drawn later at y=0 would overpaint it. The fallback
       crystals are depth-written and order-independent, but they follow the same
       slot for one code path. */
    if (!g_ra3dSprites) draw_tiberium();
    fprof_mark("tiberium");
    /* The tiberium ground goes here, between the two: it is ground cover in its own
       right, so it belongs over the terrain and under the scorch marks a battle leaves
       on top of it. Enhanced only; Classic returns from it immediately. */
    if (!g_ra3dSprites) draw_tiberium_contact();   /* the mounds' contact patches, under the cracks */
    if (!g_ra3dSprites) draw_tiberium_ground();
    /* and the same cracks spreading from the blossom trees' roots (ebld_terr.h) */
    if (!g_ra3dSprites) eterr_draw_stains();
    fprof_mark("tiberium ground");
    /* THE GROUND TRACKS (treadmark_mod.h), Enhanced only. Over the ground and over the
       tiberium that has grown on it, because a vehicle drives over both; UNDER the
       scorch marks below, because a crater is a hole in the ground and the tracks that
       were there before it are not in it any more. Classic returns immediately. */
    treadmark_draw();   /* Red Alert's vehicles too: a track is ground, whatever drew the hull */
    fprof_mark("tread marks");
    /* The smudges go with it, and AFTER it: a crater under a tiberium field is
       suppressed by the console's own priority rather than by draw order, but the
       aprons must land on top of the ground and under everything solid. */
    if (!g_ra3dSprites) draw_smudges();
    fprof_mark("smudges");
    /* the blood under the bodies, a decal like the tracks, after the scorches */
    ant3d::fluids();
    infdeath_draw_blood();   /* Red Alert's modelled soldiers bleed like C&C's */
    /* AND AFTER BOTH DECALS: the crystals are solid and write depth, so drawn earlier
       they would take the depth test away from the scorch under them and the apron
       beside them. Enhanced only; Classic returns from this immediately. */
    if (!g_ra3dSprites) draw_tiberium_solid();
    fprof_mark("tiberium crystals");
    /* Red Alert's ore and gems in the same slot, under Enhanced (ra3d_ore_mod.h) */
    if (g_ra3dSprites) {
        ra3d_ore_draw();
        fprof_mark("ore field");
    }

    if (g_grid) {
        glDisable(GL_TEXTURE_2D);
        glColor3f(0.85f, 0.85f, 0.60f);
        glBegin(GL_LINE_LOOP);
        glVertex3f((float)g_mapX, 0.03f, (float)g_mapY);
        glVertex3f((float)(g_mapX + g_mapW), 0.03f, (float)g_mapY);
        glVertex3f((float)(g_mapX + g_mapW), 0.03f, (float)(g_mapY + g_mapH));
        glVertex3f((float)g_mapX, 0.03f, (float)(g_mapY + g_mapH));
        glEnd();
    }

    g_nFallback = g_nMesh = g_nSprite = 0;
    g_nInvisible = g_nComposed = g_nNoCartType = g_nVShadow = 0;
    g_nClumpModel = 0;
    g_fallbackTypes.clear();

    /* Painter order for the meshes themselves: back-to-front by screen depth keeps the
       cutout billboards (trees) compositing sanely against each other. */
    std::vector<size_t> order;
    for (size_t i = 0; i < g_objects.size(); i++)
        if (visible(g_objects[i]) && g_objects[i].kind != K_INFANTRY
            && !gun_ra_sprite_fallback(g_objects[i])
            && (!g_ra3dSprites || ant3d_ready(g_objects[i]) || ebld_ra_ready(g_objects[i]) || evhc_ra_ready(g_objects[i])))
            order.push_back(i);
    struct Cmp {
        static bool less(size_t a, size_t b) {
            return paint_depth(g_objects[a]) < paint_depth(g_objects[b]);
        }
    };
    std::sort(order.begin(), order.end(), Cmp::less);

    /* 3: opaque geometry */
    for (size_t k = 0; k < order.size(); k++) {
        const SimObject& o = g_objects[order[k]];
        /* the player's own cloaked racer is drawn see-through, after the translucent pass */
        if (defer_ghost(o)) continue;
        /* (Red Alert: its reused buildings and trees, and its units and aircraft drawn by
           their remastered models, evhc_mod.h) */
        if (g_ra3dSprites) {
            if (ant3d_draw_object(o, MODE_OPAQUE) || evhc_draw_object(o, MODE_OPAQUE)) g_nMesh++;
            else ebld_draw_object(-1, o, MODE_OPAQUE);
            continue;
        }
        if (dosmake_strip_for(o) >= 0)
            continue;             /* --dosmake: the 1995 scaffold card draws instead */
        /* A Construction Yard in BSTATE_CONSTRUCTION draws the cartridge's own deploy
           RIG instead of itself, whole, on its own clip -- not a growing prefix of its
           sections. See mcvrig_for. */
        float rigT = -1.0f;
        const int rig = mcvrig_for(o, &rigT);
        if (rig >= 0) {
            draw_object_rig(rig, o, MODE_OPAQUE, rigT);
            g_nMesh++;
            continue;
        }
        int mi = world_mesh_for(o);

        if (mi >= 0) {
            draw_object_mesh(mi, o, MODE_OPAQUE);
            g_nMesh++;
            if (g_n64fixLast) g_n64fixDrawn++;
        } else if (o.kind == K_TERRAIN) {
            /* No cartridge model (TC01..TC05; see the proof at ClumpDef above). The
               console draws nothing here and by default so do we. --clumptrees swaps
               in the labelled composition; its opaque parts (trunks) draw right below,
               the leafy cutout parts in pass 5. Either way this is NOT a fallback box:
               the counters and the log tell the truth about which it was. */
            const ClumpDef* cd = g_clumpTrees ? clump_def(o.type) : NULL;
            if (cd && clump_draw_whole(o, MODE_OPAQUE)) {
                g_nClumpModel++;
                if (g_clumpWholeDrawn) clump_whole_log(o);
            } else if (cd) {
                for (int c = 0; c < cd->n; c++) {
                    const int px = o.cx + cd->at[c].dx, py = o.cy + cd->at[c].dy;
                    if (!clump_cell_drawn(px, py)) continue;
                    /* a remastered tree draws whole from its model (ebld_terr.h) */
                    if (eterr_tree_draw(clump_part(o, px, py), MODE_OPAQUE))
                        continue;

                    const int tm = clump_tree_mesh(px, py);
                    if (tm >= 0)
                        draw_mesh(tm, (float)px + 0.5f, (float)py + 0.5f, -1, MODE_OPAQUE);
                }
                g_nComposed++;
                terrain_missing_log(o, "drawn as a COMPOSITION of single trees on its "
                                       "own footprint (--clumptrees)");
            } else {
                g_nInvisible++;
                terrain_missing_log(o, "left invisible, matching the console");
            }
        } else if (cart_lacks_structure_type(o)) {
            g_nNoCartType++;
            nocarttype_log(o);
        } else {
            float r, g, b;
            house_colour(o, &r, &g, &b);
            float half = 0.34f, h = 0.55f;
            if (o.kind == K_BUILDING) { half = 0.48f; h = 1.00f; }
            draw_box(o.wx, o.wz, half, h, r, g, b);
            g_nFallback++;
            g_fallbackTypes[o.type]++;
            fallback_log(o, "box");
        }
    }
    /* THE PIECES OF DEAD BUILDINGS, in the same pass as the objects they came from.
       They are drawn HERE and not inside the object loop because they OUTLIVE the object:
       the engine deletes a killed building eight ticks after it dies and the pieces are
       still in the air.
       This used to draw only the LAUNCHED pieces and leave the rest to the death shed, on
       the claim that the two could not overlap because the shed keeps the low sections and
       the shatter takes the high ones. That claim was measured and it was FALSE in both
       directions -- duplicated sections on 3 of 6 death ticks, and holes on the smooth
       path. The pool now owns the whole building from the tick it dies and
       draw_object_mesh stands down. */
    if (!g_ra3dSprites) shatter_draw(MODE_OPAQUE, false);
    /* And the remastered buildings' pieces (ebld_mod.h), here for the same reason: a
       building worn down, broken or wrecked is drawn from its pieces, and they outlive
       the object. */
    ebld_draw(MODE_OPAQUE, false);   /* (Red Alert: its reused civilian buildings and trees) */
    evhc_draw_wrecks(MODE_OPAQUE, false);
    ant3d::corpses(MODE_OPAQUE);
    /* Deck riders, after the transport so they composite on top of it -- the same order
       UnitClass::Draw_It uses (the hovercraft's own shape, then the piggyback units).
       ylift puts them on the deck plate rather than in the water. Riders are not in
       g_objects, so they are not in `order` and cannot be picked, banded or plotted. */
    for (size_t k = 0; g_ridersDraw && !g_ra3dSprites && k < g_riders.size(); k++) {
        const SimObject& r = g_riders[k];
        if (!visible(r)) continue;
        if (evhc_draw_object(r, MODE_OPAQUE)) { g_nMesh++; continue; }   /* remastered */
        const int rmi = mesh_for(r);
        if (rmi >= 0) {
            draw_mesh(rmi, r.wx, r.wz, draw_heading(r), MODE_OPAQUE,
                      turret_delta(r), rotor_spin(r), mesh_house(r), 1.0f, r.ylift,
                      false, wobble_of(r));
            g_nMesh++;
        }
    }

    /* Sandbag and brick walls are opaque geometry (their display lists carry real
       vertex colours and an authored texture), so their bodies belong here. */
    draw_walls(WALLPASS_OPAQUE);   /* (Red Alert: its reused walls and fences) */
    ra3d_interior_draw(MODE_OPAQUE, 0);   /* (and its indoor missions' walls) */
    /* And the terrain's own wreck, which is opaque cell geometry of exactly the same
       kind: authored texture, real vertex colours, anchored on a cell centre. */
    eterr_frame_begin();   /* the remastered cell decorations' witness (ebld_terr.h) */
    if (!g_ra3dSprites) wreck_draw();
    /* The bonus crates go with the walls and for the same reason: both are cell
       overlays that the console draws through one cell-decoration path, and both bake
       as ordinary opaque meshes. All ten of the crate cube's triangles are MODE_OPAQUE,
       so this is its only pass. The sprite fallback inside draw_crates sets and restores
       its own state, so it is safe in this slot too. */
    if (!g_ra3dSprites) draw_crates();
    else ra3d_draw_cells(MODE_OPAQUE);   /* Red Alert's reused crate and fields */
    /* The field overlays, the third thing that cell-decoration path draws. Their body
       faces are all opaque; the shadow faces go in pass 4 below. This is the pass whose
       anchors fielddump reports. */
    g_fieldRecord = true;
    if (!g_ra3dSprites) draw_fields(MODE_OPAQUE);
    g_fieldRecord = false;
    fprof_mark("objects (opaque)");

    /* 4: shadows -- blended, depth tested, no depth write.
       AFTER the bodies, not before. In every cartridge model that has one, the
       prim_texa/xlu shadow faces are the LAST faces of its display list: FACT 65-68 of
       69, NUKE 130-131 of 132, PYLE 77-82 of 83, SILO 119-120 of 121, WEAP 104-105 of
       109, T01 9-10 of 11, MSAM 34-35 of 38. Drawing them first, as this pass used to,
       let the opaque pass paint over any part of a shadow that fell on its own
       building's concrete pad, where the console keeps it. The state here is exactly
       AA_ZB_XLU_SURF. */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (size_t k = 0; cartShadows && k < order.size(); k++) {
        const SimObject& o = g_objects[order[k]];
        /* the player's own cloaked racer casts nothing (rally_mod.h, rly_draw_ghosts) */
        if (defer_ghost(o)) continue;
        if (g_ra3dSprites) {
            if (!ant3d_draw_object(o, MODE_SHADOW) && !evhc_draw_object(o, MODE_SHADOW)) ebld_draw_object(-1, o, MODE_SHADOW);
            continue;
        }
        if (dosmake_strip_for(o) >= 0)
            continue;             /* --dosmake: the 1995 scaffold card draws instead */
        float rigT = -1.0f;
        const int rig = mcvrig_for(o, &rigT);
        if (rig >= 0) {
            draw_object_rig(rig, o, MODE_SHADOW, rigT);
            continue;
        }
        int mi = world_mesh_for(o);

        if (mi >= 0)
            draw_object_mesh(mi, o, MODE_SHADOW);
        else if (g_clumpTrees && o.kind == K_TERRAIN) {
            if (clump_draw_whole(o, MODE_SHADOW)) continue;   /* its own model, whole */
            const ClumpDef* cd = clump_def(o.type);
            for (int c = 0; cd && c < cd->n; c++) {
                const int px = o.cx + cd->at[c].dx, py = o.cy + cd->at[c].dy;
                if (!clump_cell_drawn(px, py)) continue;
                if (eterr_tree_draw(clump_part(o, px, py), MODE_SHADOW))
                    continue;                 /* a remastered tree (ebld_terr.h) */

                const int tm = clump_tree_mesh(px, py);
                if (tm >= 0)
                    draw_mesh(tm, (float)px + 0.5f, (float)py + 0.5f, -1, MODE_SHADOW);
            }
        }
    }
    for (size_t k = 0; cartShadows && g_ridersDraw && !g_ra3dSprites && k < g_riders.size(); k++) {
        const SimObject& r = g_riders[k];
        if (!visible(r)) continue;
        if (evhc_draw_object(r, MODE_SHADOW)) continue;   /* remastered */
        const int rmi = mesh_for(r);
        if (rmi >= 0)
            draw_mesh(rmi, r.wx, r.wz, draw_heading(r), MODE_SHADOW,
                      turret_delta(r), rotor_spin(r), mesh_house(r), 1.0f, r.ylift);
    }
    /* Wall shadows ride this pass because it already holds exactly the state they need
       -- GL_BLEND on with SRC_ALPHA, depth writes off, alpha test off, GL_MODULATE --
       which is what lets the alpha-89 quads and the alpha-masked fence silhouettes
       composite instead of painting solid. Anyone who restores glDepthMask or drops the
       blend before this line turns every wall shadow into an opaque black slab. */
    if (cartShadows) {
        if (!g_ra3dSprites) draw_walls(WALLPASS_SHADOW);
        if (!g_ra3dSprites) draw_fields(MODE_SHADOW);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    /* 5: cutout geometry (tree billboards, fences) */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    tree3d_pass_reset();          /* the first tree below sets the pass's constants */
    for (size_t k = 0; k < order.size(); k++) {
        const SimObject& o = g_objects[order[k]];
        /* the player's own cloaked racer's cut-out parts are drawn see-through with the
           rest of it, after the translucent pass (rally_mod.h, rly_draw_ghosts) */
        if (defer_ghost(o)) continue;
        if (g_ra3dSprites) {
            if (!ant3d_draw_object(o, MODE_CUTOUT) && !evhc_draw_object(o, MODE_CUTOUT)) ebld_draw_object(-1, o, MODE_CUTOUT);
            continue;
        }
        if (dosmake_strip_for(o) >= 0)
            continue;             /* --dosmake: the 1995 scaffold card draws instead */
        float rigT = -1.0f;
        const int rig = mcvrig_for(o, &rigT);
        if (rig >= 0) {
            draw_object_rig(rig, o, MODE_CUTOUT, rigT);
            continue;
        }
        int mi = world_mesh_for(o);

        if (mi >= 0)
            draw_object_mesh(mi, o, MODE_CUTOUT);
        else if (g_clumpTrees && o.kind == K_TERRAIN) {
            if (clump_draw_whole(o, MODE_CUTOUT)) continue;   /* its own model, whole */
            const ClumpDef* cd = clump_def(o.type);
            for (int c = 0; cd && c < cd->n; c++) {
                const int px = o.cx + cd->at[c].dx, py = o.cy + cd->at[c].dy;
                if (!clump_cell_drawn(px, py)) continue;
                const SimObject part = clump_part(o, px, py);
                if (eterr_tree_draw(part, MODE_CUTOUT)) continue;   /* a remastered tree */

                const int tm = clump_tree_mesh(px, py);
                if (tm >= 0)
                    draw_mesh(tm, (float)px + 0.5f, (float)py + 0.5f, -1, MODE_CUTOUT);
            }
        }
    }
    tree3d_pass_reset();
    /* THE SCATTERED BUSHES AND CLUMPS (foliage3d_mod.h): alpha-cut and depth-written
       like the trees, so here, in the pass the trees draw in. */
    foliage3d_draw(FOL_LIT, 0, 0.0f, 0.0f, 0.0f, 0.0f);
    fprof_mark("trees + foliage");
    if (!g_ra3dSprites) shatter_draw(MODE_CUTOUT, false);
    /* the remastered buildings' pieces, and the damage creeping into a worn one's
       struck sides, which is an alpha-tested redraw and so belongs in this pass */
    ebld_draw(MODE_CUTOUT, false);
    evhc_draw_wrecks(MODE_CUTOUT, false);
    /* Deck riders, after the transport so they composite on top of it -- the same order
       UnitClass::Draw_It uses (the hovercraft's own shape, then the piggyback units).
       ylift puts them on the deck plate rather than in the water. Riders are not in
       g_objects, so they are not in `order` and cannot be picked, banded or plotted. */
    for (size_t k = 0; g_ridersDraw && !g_ra3dSprites && k < g_riders.size(); k++) {
        const SimObject& r = g_riders[k];
        if (!visible(r)) continue;
        if (evhc_draw_object(r, MODE_CUTOUT)) continue;   /* remastered */
        const int rmi = mesh_for(r);
        if (rmi >= 0)
            draw_mesh(rmi, r.wx, r.wz, draw_heading(r), MODE_CUTOUT,
                      turret_delta(r), rotor_spin(r), mesh_house(r), 1.0f, r.ylift);
    }

    /* Chain link, barbed wire and wooden rails are alpha-graded planes: MODE_CUTOUT,
       behind this pass's GL_GREATER 0.5 test. SBAG and BRIK still contribute nothing
       here, but the reason changed on 19 Aug: their shadow quads are MODE_XLU now, not
       mode 0, and they are drawn by the wall SHADOW pass above. */
    draw_walls(WALLPASS_CUTOUT);
    /* (Red Alert's own cell decorations' cut-out triangles: ra3d_props_mod.h) */
    if (g_ra3dSprites) ra3d_props_draw_cells(MODE_CUTOUT);

    /* 5b: TRANSLUCENT geometry -- blended, depth tested, no depth write, no alpha test.
       That state is the cartridge's G_RM_AA_ZB_XLU_SURF read back term by term:
       FORCE_BL with both blender cycles (CLR_IN * A_IN) + (CLR_MEM * 1MA) is exactly
       SRC_ALPHA / ONE_MINUS_SRC_ALPHA, Z_CMP is the depth test, and Z_UPD is CLEAR,
       which is the depth write. ALPHA_CVG_SEL is clear too, and no model display list
       can even reach the alpha-compare bits (their G_SETOTHERMODE_L is shift 3, so bits
       0..2 are never written), so the alpha test has to come OFF for this pass and go
       back on for the sprites below.

       WHY HERE and not after the sprites: on the console these faces are not a pass at
       all, they are the LAST faces of each model's own display list, drawn immediately
       after that model's solid ones. Pass 4 already sits in the same place for the same
       reason. What is OURS is the order BETWEEN objects, which is the existing paint
       order and not something the cartridge specifies.

       Sixty nine faces, sixteen models: windscreens, the Apache canopy, the rocket
       launcher, the Weapons Factory bay, and the two power plants' coolant pools.
       The rocket launcher's pair is its ENTIRE raked front panel, and the cartridge
       gives it no texture at all, so an untextured blue sheet there is right rather
       than a texture that went missing. */
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (size_t k = 0; k < order.size(); k++) {
        const SimObject& o = g_objects[order[k]];
        /* the player's own cloaked racer is a shimmer, drawn whole by rly_draw_ghosts */
        if (defer_ghost(o)) continue;
        if (g_ra3dSprites) {
            if (!ant3d_draw_object(o, MODE_XLU) && !evhc_draw_object(o, MODE_XLU)) ebld_draw_object(-1, o, MODE_XLU);
            continue;
        }
        if (dosmake_strip_for(o) >= 0)
            continue;
        float rigT = -1.0f;
        const int rig = mcvrig_for(o, &rigT);
        if (rig >= 0) {
            draw_object_rig(rig, o, MODE_XLU, rigT);
            continue;
        }
        int mi = world_mesh_for(o);

        if (mi >= 0)
            draw_object_mesh(mi, o, MODE_XLU);
        else if (g_clumpTrees && o.kind == K_TERRAIN) {
            if (clump_draw_whole(o, MODE_XLU)) continue;   /* its own model, whole */
            const ClumpDef* cd = clump_def(o.type);
            for (int c = 0; cd && c < cd->n; c++) {
                const int px = o.cx + cd->at[c].dx, py = o.cy + cd->at[c].dy;
                if (!clump_cell_drawn(px, py)) continue;
                if (eterr_tree_draw(clump_part(o, px, py), MODE_XLU))
                    continue;                 /* a remastered tree (ebld_terr.h) */

                const int tm = clump_tree_mesh(px, py);
                if (tm >= 0)
                    draw_mesh(tm, (float)px + 0.5f, (float)py + 0.5f, -1, MODE_XLU);
            }
        }
    }
    if (!g_ra3dSprites) shatter_draw(MODE_XLU, false);
    /* the remastered buildings' water, and a wreck's scorch on the ground */
    ebld_draw(MODE_XLU, false);
    /* (Red Alert's water crate's ripple rings, over the sea: ra3d_props_mod.h) */
    if (g_ra3dSprites) ra3d_props_draw_cells(MODE_XLU);
    /* the ring of broken earth round a structure put down (ebld_place.h) */
    if (!g_ra3dSprites) eplc_draw_rings();
    evhc_draw_wrecks(MODE_XLU, false);
    /* THE FADING MICRO-PASS. A settled piece past its linger fades on alpha, which needs
       blended state; this sits where GL_BLEND is already on, depth test on, depth write
       off. A piece at alpha 255 never reaches here, so a scene with nothing fading is
       byte-identical to one built without this line. */
    if (!g_ra3dSprites) shatter_draw(MODE_OPAQUE, true);
    if (!g_ra3dSprites) shatter_draw(MODE_CUTOUT, true);
    if (!g_ra3dSprites) shatter_draw(MODE_XLU,    true);
    /* the same for a sinking remastered wreck and a draining pool */
    ebld_draw(MODE_OPAQUE, true);
    evhc_draw_wrecks(MODE_OPAQUE, true);
    ebld_draw(MODE_CUTOUT, true);
    evhc_draw_wrecks(MODE_CUTOUT, true);
    ebld_draw(MODE_XLU,    true);
    evhc_draw_wrecks(MODE_XLU, true);
    /* the player's own submarines fully under, faint through the sea (evhc_mod.h) */
    evhc_draw_dived_ghosts();
    /* and the player's own cloaked racer, the same way (rally_mod.h) */
    rly_draw_ghosts();
    /* (every cloaking vehicle is drawn after the effects: cloak_draw_ghosts) */
    /* AND THEIR EMBER GLOW, additive, after everything translucent and still inside the
       scene target so the bloom picks it up. It sets and restores its own blend and
       depth state, and hands this pass's blend function back. */
    ebld_draw_glow();
    evhc_draw_glow();       /* and the remastered vehicles' wrecks' (evhc_mod.h) */
    evhc_draw_lamp_glows(); /* and the lenses of their lamps */
    fprof_mark("cutout + translucent");
    for (size_t k = 0; g_ridersDraw && !g_ra3dSprites && k < g_riders.size(); k++) {
        const SimObject& r = g_riders[k];
        if (!visible(r)) continue;
        if (evhc_draw_object(r, MODE_XLU)) continue;   /* remastered */
        const int rmi = mesh_for(r);
        if (rmi >= 0)
            draw_mesh(rmi, r.wx, r.wz, draw_heading(r), MODE_XLU,
                      turret_delta(r), rotor_spin(r), mesh_house(r), 1.0f, r.ylift);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_ALPHA_TEST);   /* the sprite passes below expect it, as pass 5 left it */

    /* 6: the --dosmake scaffold cards (when that 1995 look was asked for), then
       infantry sprites. Both are alpha-tested billboards; the scaffolds go first so
       a rifleman walking past a rising building draws over it, not under. In the
       default N64 mode the construction already happened in passes 3..5 (the mesh
       assembled section by section); this loop then only maintains the frame
       memory so BUILDUP| lines re-print for a recycled heap slot. */
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING)
            continue;
        if (o.doing != DOSMAKE_BSTATE_CONSTRUCTION) {
            /* Left the state (or never in it): forget the frame so a second buildup
               on a recycled heap slot prints its BUILDUP| lines afresh. */
            if (o.id >= 0)
                g_makeLastFrame.erase(o.id);
            continue;
        }
        const int si = dosmake_strip_for(o);
        if (si >= 0 && visible(o))
            dosmake_draw_card(o, si);
    }
    g_animPicks.clear();
    g_spriteMisses.clear();

    /* 6a: infantry SHADOWS, before the men so each sprite composites over its own
       blob. THE CARTRIDGE'S OWN, as of wave 6, replacing a wholly invented ellipse.

       The console's draw-command taxonomy has exactly twelve types and exactly ONE of
       them is a shadow: type 10, bucket 0x29A, which the ROM's own DLSafe registry names
       "SoldierShadow" (name records at RAM 0x80096FF4.., format string ROM 0x542C). Its
       only producer is RAM 0x8004B740, which allocates the shadow and the body together,
       and that producer has exactly one caller in the whole ROM: the infantry sprite
       draw at ROM 0x17E38C. So the console shadows infantry and nothing else -- see the
       vehicle-shadow row in known-gap notes, which this survey closed.

       The art is the 8x8 I8 at ROM 0x1B4000, drawn MIRRORED in both axes (G_TX_MIRROR,
       mask 3), i.e. one quadrant of a radially symmetric 16x16 blob.
       game/soldier_shadow_tex.h carries those 64 bytes, generated and self-asserted by
       tools/romdump/soldier_shadow.py; the mirror is expanded HERE at load rather than
       asked of the hardware, because Glide has no mirror wrap and pre-expanding keeps
       this Tier 1 free instead of adding wrap debt.

       Offset (+5, -5) leptons and half-extent 40 leptons are the cartridge's; +X is east
       and -Z is north, so the blob sits north-east of the man, the same direction the
       wall shadows are displaced. Alpha is PRIM_A = 80/255, not our old 0.40, and the
       combiner is A = TEXEL0_A * PRIM_A, which GL_MODULATE reproduces exactly.
       The +0.012 z-fight lift is OURS (the console writes the bare terrain height) and
       is registered as such. --nosprshadow skips the whole block for an A/B.

       cartShadows is the FOURTH gate on it: with the Tier 2 sun on, this blob and the
       shadow map would both draw under the same man. */
    if (cartShadows && g_sprShadow && !g_ra3dSprites) {
        static GLuint sprShadowTex = 0;
        if (!sprShadowTex) {
            /* Mirror the quadrant into the full 16x16 the hardware would sample. */
            unsigned char px[16 * 16 * 2];
            for (int r = 0; r < 16; r++) {
                const int sr = (r < 8) ? r : 15 - r;
                for (int c = 0; c < 16; c++) {
                    const int sc = (c < 8) ? c : 15 - c;
                    const int o = (r * 16 + c) * 2;
                    px[o + 0] = 0;                                   /* luminance: black */
                    px[o + 1] = SOLDIER_SHADOW_I8[sr * 8 + sc];      /* alpha            */
                }
            }
            glGenTextures(1, &sprShadowTex);
            glBindTexture(GL_TEXTURE_2D, sprShadowTex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE_ALPHA, 16, 16, 0,
                         GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, px);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, sprShadowTex);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glColor4f(0.0f, 0.0f, 0.0f, SPRSHADOW_ALPHA);
        glBegin(GL_QUADS);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (o.kind != K_INFANTRY || !visible(o))
                continue;
            const float cx = o.wx + SPRSHADOW_DX + shadow_nudge_x();
            const float cz = o.wz + SPRSHADOW_DZ + shadow_nudge_z();
            const float y = terrain_y(cx, cz) + 0.012f;
            const float h = SPRSHADOW_HALF;
            glTexCoord2f(0.0f, 0.0f); glVertex3f(cx - h, y, cz - h);
            glTexCoord2f(1.0f, 0.0f); glVertex3f(cx + h, y, cz - h);
            glTexCoord2f(1.0f, 1.0f); glVertex3f(cx + h, y, cz + h);
            glTexCoord2f(0.0f, 1.0f); glVertex3f(cx - h, y, cz + h);
        }
        /* Deck riders get one too: the cartridge's enqueue emits shadow and body for
           every infantry sprite draw, with no rider exception. */
        for (size_t k = 0; g_ridersDraw && !g_ra3dSprites && k < g_riders.size(); k++) {
            const SimObject& r = g_riders[k];
            if (r.kind != K_INFANTRY || !visible(r))
                continue;
            const float cx = r.wx + SPRSHADOW_DX + shadow_nudge_x();
            const float cz = r.wz + SPRSHADOW_DZ + shadow_nudge_z();
            const float y = terrain_y(cx, cz) + r.ylift + 0.012f;
            const float h = SPRSHADOW_HALF;
            glTexCoord2f(0.0f, 0.0f); glVertex3f(cx - h, y, cz - h);
            glTexCoord2f(1.0f, 0.0f); glVertex3f(cx + h, y, cz - h);
            glTexCoord2f(1.0f, 1.0f); glVertex3f(cx + h, y, cz + h);
            glTexCoord2f(0.0f, 1.0f); glVertex3f(cx - h, y, cz + h);
        }
        glEnd();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        glColor3f(1.0f, 1.0f, 1.0f);
    }

    /* ---- VEHICLE AND AIRCRAFT SHADOWS ------------------------------------------
       The cartridge's own, one flat quad per vehicle/aircraft type, from the second
       node table at ROM 0x9B3E8 (baked into the pack's PKD block). Every one of the
       eighteen shares a single combiner and render mode:

           colour = PRIM (black), alpha = TEXEL0_A, blend over, Z test, NO Z write

       which is a GL_MODULATE against a vertex colour carrying PRIM, with the
       intensity texture supplying alpha -- nothing here the Voodoo 2 cannot do.

       THE TABLE IS THE RULE. We draw a shadow for exactly the types the cartridge
       lists and no others, rather than deciding from ObjKind: that is what makes
       infantry (their own textured blob, above), buildings, walls and trees (baked
       into their meshes) come out right without a special case here.

       ON THE GROUND, NOT UNDER THE HULL. The console's shadow routine takes a CELL
       and a facing rather than the object's transform, so an aircraft's shadow stays
       on the terrain instead of flying with it. Ground units are unaffected -- their
       hull already sits on the ground -- and the Orca and the A-10 come out right.

       The +0.012 lift off the terrain is OURS, the same z-fight margin the infantry
       shadow uses, and is registered as a divergence: the console writes the bare
       terrain height. --novshadow is the A/B. */
    if (cartShadows && g_vehShadow && !g_pack.vshadow.empty()) {
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (size_t i = 0; i < g_objects.size(); i++) {
            const SimObject& o = g_objects[i];
            if (!visible(o))
                continue;
            std::map<std::string, Pack::VShadow>::const_iterator it =
                g_pack.vshadow.find(o.type);
            if (it == g_pack.vshadow.end())
                continue;
            const Pack::VShadow& vs = it->second;
            float sn, cs;
            facing_rot(draw_facing(o), &sn, &cs);
            glBindTexture(GL_TEXTURE_2D, g_pack.tex[vs.tex].gl);
            /* CLAMP, and it is now true rather than merely load-bearing. THE COMMENT
               THAT USED TO BE HERE SAID the cartridge's G_SETTILE asks for
               cmS = cmT = 2 on every one of the eighteen. IT DOES NOT, and the claim was
               never derived from anything: the extractor did not read cmS or cmT at all.
               Measured off the ROM, the eighteen are nine wrap/wrap, five clamp/clamp,
               and four -- A10, ORCA, HELI, C17 -- MIRROR in S over a 16x32 texture whose
               S runs 0..2, because each of those is half an aircraft the console folds
               back to make the whole shadow. Clamping those drew half a shadow plus a
               solid slab where the other wing belongs, on every air unit.

               The mirror is baked now (bake5.py, bake_vehicle_shadows), so every one of
               the eighteen arrives with its S and T inside 0..1 and one clamp is correct
               for all of them. Clamp is still what we want rather than REPEAT: every
               shadow texture carries a transparent border, and under REPEAT an authored
               coordinate a hair outside the range -- ORCA's are -0.018..2.020 -- wraps
               back into the opaque middle and spills shadow outside the quad, which
               reads as "the shadow is bigger than the vehicle". the project owner caught it that way,
               and that half of the old comment was right. */
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            /* A CLOAKING VEHICLE'S PLATE FADES WITH IT. The plate is drawn here, by type,
               and not by the model, so the see-through pass (cloak_draw_ghosts) never
               reaches it: at the plate's full strength a tank that had faded to nothing
               still left a dark square on the grass, and one the instant it began to
               uncloak. The plate takes the share of the tank that shows. */
            const float plate = cloak_ghost(o) ? cloak_alpha(o) : 1.0f;
            glColor4f((float)vs.pr / 255.0f, (float)vs.pg / 255.0f,
                      (float)vs.pb / 255.0f, (float)vs.pa / 255.0f * plate);
            /* THE SHADOW FOLLOWS THE GROUND. A single quad is flat, so over any terrain
               that is not level it cuts through the hillside -- the ground rises through
               the middle of the shadow while its corners sit correctly. So the quad is
               tessellated into a grid and every vertex gets its own terrain height. The
               corners still land exactly where the cartridge's four vertices say, since
               bilinear interpolation is exact at them; only the interior is new.
               VSHADOW_GRID 4 is 16 sub-quads over a shadow about one cell across, which
               is roughly the heightfield's own resolution -- finer buys nothing because
               terrain_y is itself bilinear between corners. */
            for (int gz = 0; gz < VSHADOW_GRID; gz++) {
                glBegin(GL_QUAD_STRIP);
                for (int gx = 0; gx <= VSHADOW_GRID; gx++) {
                    const float fu = (float)gx / (float)VSHADOW_GRID;
                    for (int e = 0; e < 2; e++) {
                        const float fv = (float)(gz + e) / (float)VSHADOW_GRID;
                        /* bilinear over the cartridge's four corners, v0 v1 v2 v3
                           walking the quad, so (fu,fv) = (0,0) is v0 and (1,1) is v2 */
                        const float w0 = (1.0f - fu) * (1.0f - fv), w1 = fu * (1.0f - fv);
                        const float w2 = fu * fv,                   w3 = (1.0f - fu) * fv;
                        const float mx = vs.x[0]*w0 + vs.x[1]*w1 + vs.x[2]*w2 + vs.x[3]*w3;
                        const float mz = vs.z[0]*w0 + vs.z[1]*w1 + vs.z[2]*w2 + vs.z[3]*w3;
                        const float my = vs.y[0]*w0 + vs.y[1]*w1 + vs.y[2]*w2 + vs.y[3]*w3;
                        const float tu = vs.u[0]*w0 + vs.u[1]*w1 + vs.u[2]*w2 + vs.u[3]*w3;
                        const float tv = vs.v[0]*w0 + vs.v[1]*w1 + vs.v[2]*w2 + vs.v[3]*w3;
                        /* EXACTLY draw_mesh's transform: raw model units through
                           MODEL_SCALE, and its rotation, sines and all. Rolling an
                           equivalent-looking rotation by hand here silently mirrored the
                           quads -- the symmetric shadows hid it, HARV/TRAN/BIKE did not. */
                        const float sx = mx * g_shadowScale, sz = mz * g_shadowScale;
                        const float wx = o.wx + (sx * cs + sz * sn) * MODEL_SCALE
                                         + shadow_nudge_x();
                        const float wz = o.wz + (-sx * sn + sz * cs) * MODEL_SCALE
                                         + shadow_nudge_z();
                        glTexCoord2f(tu, tv);
                        glVertex3f(wx, terrain_y(wx, wz) + my * MODEL_SCALE + 0.012f, wz);
                    }
                }
                glEnd();
            }
            g_nVShadow++;
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        glColor3f(1.0f, 1.0f, 1.0f);
    }

    for (size_t i = 0; g_infantryDraw && i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_INFANTRY || !visible(o) || (g_sb.GunPlayers && gun_ra_name(o.type)))
            continue;
        /* Red Alert in 3D: a soldier with a remastered model is drawn as that model here;
           every other one is its own 1996 sprite on a card (ra3d_draw_sprites) */
        if (g_ra3dSprites) {
            if (m3inf_draw(o)) g_nSprite++;
            continue;
        }
        draw_sprite(o, i);
        g_nSprite++;
    }
    /* Infantry riding a deck. The same billboard as any other rifleman, lifted onto the
       plate by r.ylift; drawn here rather than in the loop above because riders are not
       in g_objects at all. Their walk phase is the standing one: the dump gives a
       limboed man no motion, so the walk tracker sees no delta and holds STAND, which is
       what a passenger does. */
    for (size_t k = 0; g_ridersDraw && !g_ra3dSprites && k < g_riders.size(); k++) {
        const SimObject& r = g_riders[k];
        if (r.kind != K_INFANTRY || !visible(r))
            continue;
        draw_sprite(r, 0);
        g_nSprite++;
    }
    if (g_sb.GunPlayers || !g_ra3dSprites) gun_ra_draw();   /* the gun game's Red Alert roster, and the Funpark dinosaurs */
    if (g_infantryDraw) m3inf_draw_corpses();
    g_fxVehicleCards = NULL;           /* no stale RA card mask after a mode/module change */
    if (g_ra3dSprites) ra3d_draw_sprites();   /* every Red Alert object, overlay and animation */
    fprof_mark("infantry");
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    /* the brass and the spray of the modelled soldiers, Red Alert's among them */
    vehicle_mg_fx_draw_step();
    if (g_infantryDraw || g_vehicleMgShots) infdeath_draw_casings();
    if (g_infantryDraw) infdeath_draw_spray();

    /* 6a2: THE GRASS, AFTER EVERY SPRITE AND EVERY MESH.
       It began one pass after the cutout walls, which put it under the infantry: a blade
       standing in front of a rifleman was painted over by him, because grass writes no
       depth and so cannot occlude anything drawn later, and every sprite pass is later.
       Grass in front of a man has to cover him, so the pass moved down here instead of
       the sprites moving up: the men are alpha tested with depth writes ON (just above),
       so a blade behind one is now correctly rejected by the depth test and only a blade
       genuinely in front of him draws over him.

       WHAT IT IS STILL IN FRONT OF, and each of these is wanted: the translucent faces of
       pass 5b, which write no depth, so a blade nearer than the glass draws over it and a
       blade behind the building is rejected by the building's own opaque depth; and the
       infantry ground shadows of 6a, which a blade in front of should cover.

       WHAT IS STILL IN FRONT OF IT, and each of these is also wanted: the combat effects
       below, the shroud blanket, and the whole UI. The shroud one is load bearing. The
       blanket rides just above the ground with its depth writes off, so it composites
       over a blade rather than being rejected by it, which is what makes the field's
       shroud channel a colour term and not a sorting problem. Moving this pass BELOW the
       shroud would put lit grass on unexplored map.

       The order of the three calls is the whole of the contract:
         grass_bake_sync   builds or repairs the static field. It is the same lazy guard
                           the water field applies, and it has three outcomes: a new
                           scenario rebuilds everything, a terrain-sheet flip rebuilds the
                           COLOUR alone (the mask comes from the cartridge sheet and
                           rebuilding it off the 1995 sheet would carpet every road in
                           grass), and anything else is a no-op.
         grass_crush_sim   replays the recorded ticks into the crush field. It binds its
                           own framebuffer, saves and restores fifteen pieces of state and
                           both matrix stacks, and never calls fx_fullscreen_quad.
         grass_draw        the pass itself.
       IF grass_crush_sim RETURNS 0 THE GRASS MUST NOT DRAW, because with no cover channel
       there is nothing keeping blades out from under a hull. grass_draw asks
       grass_crush_ready() on its own account and declines, so this is belt and braces. */
    /* The F5 grass switch belongs to standard Enhanced too. Its colour follows the
       active ground; Experimental Art is a separate optional asset set. */
    if (g_fxActive && fx_mode_of(&g_fx) == FX_MODE_ENHANCED && g_fx.grass) {
        /* WHERE THE POINTER IS, handed in rather than reached for: the cursor's world
           position is declared far below the point these three headers are included, so
           the grass cannot read it and the host tells it instead. Zero strength whenever
           there is no pointer on the map, which covers every headless run, the option
           dialog being open, and the pointer sitting over the sidebar. */
        const bool touching = g_cursorOn && g_cursorOnMap
                              && g_mouseScrC >= 0.0f && !g_optOpen;
        grass_touch_set(g_cursorWX, g_cursorWZ, touching ? 1.0f : 0.0f);
        grass_bake_sync(grass_bake_cfg_default());
        /* g_grassHave GATES THE FIELD, not just the draw, and leaving it out was a real
           cost on every map the bake turns away. The bake refuses a grid over its ceiling
           and a buffer over its budget, which today is every map above 64 cells a side,
           and leaves g_grassHave at 0. Without this test the crush field is still
           allocated and still stepped every frame, eight megabytes and up, to feed a pass
           that then declines on its own second line. grass_bake_sync stays OUTSIDE the
           test because it is the call that SETS the flag: test first and the bake never
           runs and there is never any grass. */
        if (g_grassHave && grass_crush_sim())
            grass_draw();
    }

    /* 6b: combat effects -- the engine's own anims (muzzle flashes, impacts,
       explosions) and visible bullets, over the units, under the UI. Effects in
       shroud-hidden cells are culled inside efx_draw (assembly change: the module
       predates the shroud pass) so nothing flashes above the black. */
    /* TAA: the scene before the effects, so the blend can tell what they drew. */
    fx_taa_snapshot(FX_TAA_SNAP_FX0);
    /* the world camera as the effects see it, for the Unity explosion's own pass */
    uvfx_capture_camera();
    efx_enh_follow();
    /* (Red Alert's 3D view: OpenCNC3D's effects under Enhanced, in place of the anim cards
       its sprite pass has stood down, ra3d_effects_mod.h) */
    if (!g_ra3dSprites || g_efxEnhOn) efx_draw(g_bbRight, g_bbUp);
    harvestfx_draw(g_bbRight, g_bbUp);
    ra3d_bolt_glow();
    /* and the Obelisk's beam (laser_mod.h): the cartridge's under N64, the bright one that
       feeds the bloom under Enhanced. Classic draws the 1995 lines in its own scene. */
    if (!g_ra3dSprites) laser_draw_3d();
    fprof_mark("effects");
    /* EVERY CLOAKING VEHICLE, at the share of it its cloak leaves, where nothing relights
       the picture (under the light pass the passes above drew it, CloakScreen). HERE,
       after the soldiers and the effects, because it writes its own depth to hide its own
       far side (cloak_draw_ghosts): drawn before them, that depth would cut a soldier
       walking behind a tank faded to nothing out of the picture. What is drawn after it is
       the weather, the shroud and the markers. */
    cloak_draw_ghosts();

    /* 6b-2: THE RAIN (rain_mod.h), Enhanced only. After every object and effect so the
       streaks composite over them, BEFORE the shroud blanket so rain over ground nobody
       has seen is covered by the black exactly as an object would be, and inside the
       scene target so the chain blooms and grades it. Depth-tested, no depth written. */
    rain_streaks_draw();
    /* and the crowns they throw where they land in standing water */
    rain_splash_draw();
    /* 6b-3: THE SNOW (snow_mod.h), Red Alert's snow maps only, Enhanced only. Here for
       the rain's reasons: over every object and effect, under the shroud, inside the
       scene target, and before the second anti-aliasing copy so the reactive mask
       counts each flake as an effect and the blend does not smear it. */
    snow_draw();
    /* the bed goes up and down with them */
    rain_audio_update();
    /* The marks from here to "rain + shroud draw" split what was that one row into five:
       their sum is the row as it was measured before the split. */
    fprof_mark("rain + snow");
    /* TAA: and after them, the rain and the snow, before the shroud covers anything. */
    fx_taa_snapshot(FX_TAA_SNAP_FX1);
    fprof_mark("taa fx1");

    /* 6c: the shroud, after every object pass (objects standing in unexplored cells
       were skipped by visible(), so nothing pokes out of the black). Range = the whole
       pack cell grid, not map rect + margin: cell_shown also admits any in-view cell
       of the terrain pack (see its CAM_N64 branch), so a narrower shroud range left a
       band of naked off-map terrain at the top of the screen. The pack's grid is
       g_gridW x g_gridH, the same seam the rest of this file strides by. */
    const bool fogFieldOn=!g_shroudEditorOff &&
        (g_shroudRimOn || (g_shroudOn && g_shroudValid && !g_shroudRevealed));
    if(fogFieldOn && g_fxActive && fx_mode_of(&g_fx)==FX_MODE_ENHANCED &&
       (g_fx.fow_final>0 || g_fx.fow_noise>0) && fx_fog_mask_begin()) {
        g_shroudMaskPass=1;shroud_dispatch_draw();g_shroudMaskPass=0;
        fx_fog_mask_end();
        fprof_mark("fog mask blanket");
        shroud_corners_sync();
        /* The field is the corner field and the cells' own opacity, so it moves only with
           g_shroudFieldGen: it is packed, and sent to the card, when that moves (the
           generation goes to fx_fog_mask_render, which skips the upload while the
           texture already holds it). Under OPENCNC3D_SHROUD_CACHE=0 it is packed and
           sent every frame. */
        static std::vector<float> fogField, fogCheck;
        static unsigned fogGen = 0;
        static int fogW = 0, fogH = 0;
        const int cache = shroud_cache_mode();
        const bool fresh = cache == 0 || fogGen != g_shroudFieldGen
                        || fogW != g_shroudCornW || fogH != g_shroudCornH;
        if (fresh || cache == 2) {
            std::vector<float>& out = fresh ? fogField : fogCheck;
            out.resize((size_t)g_shroudCornW*g_shroudCornH*4);
            for(int y=0;y<g_shroudCornH;y++)for(int x=0;x<g_shroudCornW;x++) {
                float* f=&out[((size_t)y*g_shroudCornW+x)*4];
                f[0]=shroud_corner_a(x,y);f[1]=shroud_opacity(x,y);f[2]=0;f[3]=1;
            }
            if (fresh) {
                fogGen = g_shroudFieldGen; fogW = g_shroudCornW; fogH = g_shroudCornH;
                g_shroudCache.fogBuilt++;
            } else {
                g_shroudCache.checks++;
                if (out.size() != fogField.size()
                    || memcmp(out.data(), fogField.data(), out.size() * sizeof(float)))
                    shroud_cache_mismatch("fog field", (long)out.size());
            }
        }
        if (!fresh) g_shroudCache.fogKept++;
        fx_fog_mask_render(fogField.data(),g_shroudCornW,g_shroudCornH,g_shroudSoft,
                           SHROUD_SOFT_MAXA,SHROUD_SOFT_OPAQ,cache ? fogGen : 0u);
    }else fx_fog_mask_render(0,0,0,0,0,0);
    fprof_mark("fog field");
    shroud_dispatch_draw();
    fprof_mark("rain + shroud draw");

    /* TAA: the overlays from here to the seam are drawn without the jitter and take the
       current frame where they stand (fx_post.h, fx_taa_overlays_begin). */
    fx_taa_overlays_begin();
    fx_overlay_colour_keep();   /* and what the shimmer of a cloaked vehicle leaves alone */

    /* 7: the placement overlay, last so nothing hides it */
    if (g_diamonds)
        draw_diamonds();

    /* 8: order feedback on the ground (--ordermarks only; it is our instrument, not the
       cartridge's), then selection brackets, then the radar and any click markers on top
       of everything */
    if (g_orderMarksOn)
        draw_order_marks();
    /* Deliberately NOT under --noordermarks: that switch is an instrument for the transient
       move markers, and a rally point is a setting rather than feedback (the note above
       g_rallyMarksOn says why). Unindented because the old indentation claimed the opposite
       and was one added line away from making it true. */
    draw_rally_marks();
    draw_range_rings(fbw, fbh); /* the weapon range outlines, under the Gap ring */
    draw_gap_rings(fbw, fbh);   /* under the brackets, which keep the last word */
    draw_selection();
    /* a Rally's start and finish lines on the ground, then its crates, mines, rockets,
       missiles, Ion Cannon marks and their smoke (rally_mod.h). The lines are painted
       here, after every solid thing, rather than with the ground's decals: tested
       against the depth the vehicles have written, a vehicle standing on a line hides
       it, which a decal drawn under them did not manage for the hovercraft. */
    rly_draw_ground();
    rly_draw_world();

    /* 8c: the CONSOLE cursor, IN THE WORLD. The cartridge draws its pointer as a real
       model standing on the terrain at the picked cell (draw site ROM 0x4D790; the
       cursor's own debug printf carries a float terrain height H, ROM 0x5478) at the
       same 0.25 node scale as everything else (Cursor Scale, RAM 0x80097984), so it
       foreshortens and shrinks with distance instead of staying a fixed pixel size.
       Last of the world passes, so it reads over the selection brackets -- but still
       inside the 3D pass, so terrain in front of the picked point occludes it, which is
       what a node in the scene graph does. */
    if (g_cursorOn && g_cursorOnMap && !eh_power_glyph_is_pointer() && g_mouseScrC >= 0.0f && !g_optOpen
        && !pad_frame_on()) {
        /* Bracketed here rather than inside cursor3d_mod.h so ONE statement covers every
           piece of cursor geometry that module draws -- the body, its flattened shadow,
           the no-entry ring and the screen-edge scroll arrow -- and so the exemption
           cannot be left on for the pass after it. See g_meshNoShroud. */
        g_meshNoShroud = true;
        /* While EDITING, the map-edge scroll arrow is a lie: the editor's camera is
           WASD fly / right-drag, and edge scroll itself is gated off. Playtest keeps
           it. cursor3d_mod.h cannot see g_editOn (include order), so mask its flag
           around the calls instead. */
        const bool edgeArrowSave = g_c3dEdgeArrow;
        /* AND THE PUSH POINTER, masked the same way and for the same reason: cursor3d_mod.h
           is included long before the right button's own block is compiled, so the fact
           travels in a flag rather than in a read. Saved and restored so it cannot be left
           on for the pass after it. */
        const bool pushSave = g_c3dPush;
        if (g_editOn) g_c3dEdgeArrow = false;
        g_c3dPush = g_rbPush && !g_editOn;
        c3d_draw(cur_type(), g_cursorWX, g_cursorWZ);
        /* AND NOT UNDER THE FOG EITHER. Enhanced lays its fog of war on in the resolve,
           through a screen mask built before this pass from the depth behind each pixel.
           The pointer is drawn after that mask, so it took the fog of the ground under
           it: dimmed over fogged cells and black over the shroud, as a unit standing
           there would be. The same draw again, into the mask, clears the pointer's own
           pixels and nothing else. It does nothing when the mask is not in use (N64, or
           both fog of war dials at zero). */
        if (fx_fog_mask_hole_begin()) {
            g_c3dFogHole = true;
            c3d_draw(cur_type(), g_cursorWX, g_cursorWZ);
            g_c3dFogHole = false;
            fx_fog_mask_hole_end();
        }
        g_c3dEdgeArrow = edgeArrowSave;
        g_c3dPush = pushSave;
        g_meshNoShroud = false;
    }

    /* 8a: DOS health bars, screen space, above the selection brackets and below the
       sidebar so a bar can never paint over the panel. */
    /* The world's depth as it stands before the bars, the pip rows and the wrenches,
       for the post chain's passes that look round a pixel (fx_overlay_depth_keep): to
       them none of these is a solid thing standing on the ground. */
    fx_overlay_depth_keep();
    draw_health_bars(fbw, fbh);
    draw_pip_rows();
    /* The repair wrench rides with the other two per-object overlays: same plane, the
       same x and z anchors (its height is its own: the building's roof where that is
       higher than the bar's footprint rule), and drawn after them so it is never hidden
       by a bar it overlaps. It is the LAST world pass, and draw_repair_wrenches relies
       on that: it writes depth without testing it. */
    draw_repair_wrenches();
    eh_draw_power_feedback(fbw,fbh);
    fprof_mark("markers + bars");

    /* 8e: THE MODERN PLACEMENT CURSOR, Enhanced only: the field, the base and the footprint
       draped on the ground, then the ghost standing on them. Last of the world, so nothing
       drawn after can bury it, and above the seam, so the ghost is lit and graded with the
       buildings it is being placed among. The prohibition signs are drawn on the glass,
       in sb_draw_placement. */
    if (place_modern() && g_sbPlacing) {
        sb_draw_place_world();
        draw_place_ghost();
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }

    /* ================= THE SEAM =================================================
       Above this line: the world, in the 3D projection, at the render scale.
       Below it: pixels, at 1:1, into a plain colour target.

       fx_world_end runs the whole chain -- the sun, occlusion, dynamic light, bloom,
       the grade and the VI gamma -- and leaves a NATIVE-sized target bound with the
       state draw_frame's own opening left. With the chain off it does nothing at all
       and the sidebar draws straight to the back buffer, exactly as it always has.

       The health bars are ABOVE the seam and so they are post-processed. That is a
       deliberate choice rather than an oversight: they are world-space geometry that
       has to be depth tested against the terrain (wave 4 -- the console draws them as
       quads standing in the world, not as a screen overlay), and moving them below
       the seam would mean drawing them with no depth buffer to test against. It is
       registered in known-gap notes. */
    fx_taa_overlays_end();
    effects_lab_draw(fbw,fbh,0);
    eh_bar_covers(fbw, fbh);
    fx_world_end();
    fprof_mark("post chain");

    /* 8f: RED ALERT'S ATOM BOMB'S FLASH (ra3d_atom_mod.h), white over the battlefield, below
       the seam so the grade and the bloom do not take it, and under the sidebar, the
       captions and the cursor, which keep reading through it. Nothing outside a Red Alert blast's first
       eight ticks. */
    ra3d_atom_flash_draw(fbw, fbh);

    /* 8d: the primary factory's name for itself. BELOW the seam, unlike the three
       per-object overlays above it, because it is text: fx_world_end's chain would bloom
       and grade it, and it needs no depth buffer to test against since it only ever names
       a building the player has selected and can see. BEFORE the sidebar block, so the
       panel paints over it -- the same ordering rule the health bars follow. */
    effects_lab_draw(fbw,fbh,1);
    ga_draw_world(fbw, fbh);   /* Gun Game abilities on the battlefield, under the HUD */
    draw_primary_labels(fbw, fbh);
    /* and Red Alert's control-group digit on each selected member, on the same terms */
    draw_group_digits(fbw, fbh);
    /* and what a spy shows over a selected building (Red Alert), on the same terms */
    draw_spy_info(fbw, fbh);
    /* and power mode's pointer glyph, on the same terms: a pointer, not part of the map */
    eh_draw_power_pointer(fbw, fbh);
    /* THE RUBBER BAND, on the same terms: it stands on the map, so the sidebar, the top
       tabs and the unit card paint over its walls rather than the walls over them. */
    draw_band(fbw, fbh);
    pad_draw_frame(fbw, fbh);

    /* 8b: the sidebar, plus the engine's placement verdict painted on the ground. The
       radar is no longer a separate pass: it is plotted into the sidebar's own 8-bit
       surface by dos_radar_plot, which the sidebar calls through SbHooks::RadarPlot. */
    /* 8b-: THE DATABASE PAGE, under the sidebar block and over everything else. Under,
       because the four pinned plates have to stay on top of it -- the tab strip is how
       the player gets back out, and a full-screen page drawn after it would bury the
       plate they need to click. The drawer itself has already slid away, so the sidebar
       block that follows paints an empty column and its own chrome. */
    g_cxFrame++;
    g_sbCodexUp = g_cxOpen;
    /* THE DUCK IS STEPPED HERE, NOT IN codex_draw, and not in the tick. The world is
       stopped while the page is up, so a tick-driven fade would never move; and the fade
       back UP outlives the page by a second and a half, so it cannot live inside a draw
       that only happens while the page is open. Every frame, either way. */
    codex_audio_step((double)SDL_GetTicks());
    codex_draw(fbw, fbh);

    if (sb_enabled()) {
        begin_overlay(fbw, fbh);
        if (!g_sb.GunPlayers) sb_draw_placement(fbw, fbh);
        sb_draw_panel(fbw, fbh);
        uc_draw(fbw, fbh);
        sb_draw_queue_digits(fbw, fbh);
        sb_draw_tooltip(fbw, fbh);
        end_overlay();
    }
    /* The sidebar's own share of the "hud + present" row, split out of it: everything
       since the post chain, which with no Red Alert flash, no factory label and no codex
       page on screen is the sidebar block above and nothing else. */
    fprof_mark("hud");

    draw_marks(fbw, fbh);
    /* NOT OVER THE CODEX. The camera readout is a debug instrument that lives in the top
       left corner, which is exactly where the page puts its faction emblem; left on, it
       prints across it. Nothing else in the frame wants it while a modal page is up. */
    if (!g_cxOpen && g_camHud) draw_cam_hud(fbw, fbh);
    draw_script_feed(fbw, fbh);
    if (!g_cxOpen && !g_optOpen && !g_chatEntry && !gun_game_draw_puzzle(fbw, fbh)
        && !ga_draw_panel(fbw, fbh) && !gun_game_hud(fbw, fbh))
        gun_game_draw_hover(fbw, fbh);
    rly_draw_hud(fbw, fbh);   /* a Rally's chooser, race HUD and results (rally_mod.h) */
    if (!g_cxOpen && !g_optOpen && !g_chatEntry && !g_gameOver.valid) pad_draw_wheel(fbw, fbh);
    draw_chat_feed(fbw, fbh);

    /* Do_Win / Do_Lose, the announcement half. THE CONSOLE DOES NOT PRINT TEXT: it
       covers the whole screen -- battlefield and sidebar alike -- with two BLACK.IMG
       widgets and blits a pre-rendered 200x53 gold banner, MACCOMP.IMG or MFAILED.IMG,
       at (60,99) of a 320x240 screen (BriefingCode ROM 0x1CDBB8; the win flag it reads
       is RAM 0x80093864). See verdict_mod.h for the full provenance.

       This block sits AFTER sb_draw_panel and draw_cam_hud, which is what lets the
       black plate cover the sidebar the way the cartridge's does. The 1995 text is kept
       ONLY as a loud fallback for a missing verdict.pack -- absent art must never look
       like working art -- and it is not the DOS truth either (real DOS uses VCR.FNT
       through a gradient palette, not the sidebar's FONT.SHP), which is exactly why it
       must never ship silently. The dwell-and-leave part lives in the game loop. */
    /* THE MAP FIRST, THEN THE WORD. When a match is decided the whole map
       is revealed for a few seconds so everybody can see how it actually ended, and only
       then does the banner cover it. Before this the banner landed on the same frame as
       the verdict, over a battlefield still mostly under fog.

       A campaign mission is untouched: g_verdictRevealMs is only armed in a match, so
       Do_Win there still announces immediately, which is what the cartridge does. */
    if (gun_game_draw_winner(fbw, fbh)) {
        /* Gun Game announces the same winner on every client. */
    } else if (g_gameOver.valid && !verdict_banner_due()) {
        /* the reveal window: no banner yet, and the shroud is off. */
    } else if (g_gameOver.valid) {
        begin_overlay(fbw, fbh);
        if (!verdict_draw(fbw, fbh, g_gameOver.win)) {
            const char* l1 = "MISSION";
            const char* l2 = g_gameOver.win ? "ACCOMPLISHED" : "FAILED";
            const float s = 3.0f * sb_scale();
            const float cx = (float)fbw * 0.42f;  /* tactical centre, left of the panel */
            const float cy = (float)fbh * 0.5f - 32.0f;
            sb_text(cx - sb_text_w(l1, s) * 0.5f, cy, l1, s, 1.0f, 1.0f, 1.0f);
            sb_text(cx - sb_text_w(l2, s) * 0.5f, cy + 30.0f * sb_scale(), l2, s,
                    1.0f, 1.0f, 1.0f);
        }
        end_overlay();
    }

    /* 9: the DOS cursor, over absolutely everything, the way a cursor is. The OS
       cursor is hidden (SDL_ShowCursor in main), so this is the only pointer there
       is; scripts place it with the `cursor` verbs so a screenshot can prove it.
       While the pause dialog is up the caller draws it INSTEAD, after opt_draw, so
       the one pointer sits on top of the dialog rather than under it. */
    /* No pointer during the announcement. Do_Win calls Hide_Mouse (scenario.cpp:407) and
       the console's black verdict screen has no cursor on it at all; a DOS arrow left
       floating over the gold banner would be ours and nobody else's. */
    /* THE POINTER GOES OVER THE PANEL, NOT UNDER IT, so while the panel is up its
       draw is deferred past fx_present. Drawing it here as usual put it inside the post
       chain and therefore underneath an instrument that is drawn after the chain, and
       the pointer vanished the moment it crossed onto the panel (the project owner, first test).
       The cost of deferring is that while the panel is open the pointer misses the CRT
       and the gamma, which is invisible in practice and is the right way round anyway:
       the panel is not part of the picture being judged. */
    const bool pointerNow = !g_optOpen && !g_gameOver.valid;
    /* THE GRAPHICS MODE WIPE takes the pointer out of the chain too, while a snapshot is
       due or on screen: a pointer drawn before it would be frozen into the snapshot and
       then covered by it on the side the line has not reached. */
    const bool pointerLate = fxp_is_open() || gmw_holds_pointer();
    if (pointerNow && !pointerLate)
        draw_cursor_top(fbw, fbh);

    /* TIER 2. The finished picture goes onto the real framebuffer, through the CRT if
       that is covering the sidebar too. Then the graphics mode wipe, over the finished
       picture and not inside it, then the F5 panel, LAST and outside the chain: an
       instrument that is itself bloomed, scanlined and graded cannot be used to judge
       bloom, scanlines and the grade. */
    fx_present();
    fprof_mark("hud + present");
    gmw_frame(fbw, fbh);
    fxp_draw_stats(fbw, fbh);
    fxp_draw(fbw, fbh);
    fprof_mark("panels");
    destruction_trace_gather();
    if (pointerNow && pointerLate)
        draw_cursor_top(fbw, fbh);
}
