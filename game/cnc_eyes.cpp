/**************************************************************************************************
 * OpenCNC3D "EYES" -- Command & Conquer rendered from N64 assets, driven by the live GPL brain.
 *
 * SDL2 + OpenGL 1.x fixed-function. It dlopens the Tiberian Dawn logic DLL, starts a real
 * mission, ticks it at the engine's native 15 Hz, and draws:
 *      - the terrain, one textured quad per cell, from the N64 tile banks
 *      - buildings / vehicles / terrain objects as N64 meshes, with their ROM textures
 *      - infantry as 2D billboarded sprites, because that is what the N64 did
 *
 * There is deliberately NO shader, NO VBO, NO GL 3.x anything: every draw is glBegin/glEnd
 * triangles with a modelview/projection matrix pair, because the eventual target is Glide on
 * a 3dfx Voodoo2, which has no programmable pipeline at all. Each glBegin block maps
 * one-to-one onto grDrawTriangle with a hand-built transform.
 *
 * ------------------------------------------------------------------------------------
 * ASSETS
 * ------------------------------------------------------------------------------------
 * Everything comes from a single baked pack (SCEN.pack, built by bake.py): textures already
 * decoded to RGBA and padded to power-of-two, meshes already flattened to a triangle soup
 * with per-vertex UV and RGBA, terrain already resolved to per-cell atlas UVs. The renderer
 * therefore contains no JSON parser, no PNG decoder and no OBJ parser -- which is also what
 * the Win98 build will want.
 *
 * ------------------------------------------------------------------------------------
 * THE CAMERA / WORLD TRANSFORM
 * ------------------------------------------------------------------------------------
 *   world.x = cellX, world.z = cellY, world.y = height. One engine cell == one world unit.
 *
 *   N64 model units are EXACTLY 1/1024 of a cell (2^10). Read straight off the ROM, not
 *   fitted: the flat ground-overlay display lists decode to axis-aligned quads centred on
 *   the model origin, and an overlay covers precisely one cell --
 *       slot 180 (road strip)      x = -512 .. +511      <- one cell, edge to edge
 *       slot 183 (road patch)      x = -512 .. +511,  z = -510 .. +512
 *       slots 151/152 (tiberium)   x,z = -515 .. +515    <- 1024 + a 3-unit bleed per side
 *   A single-scale least-squares fit of all 37 confirmed civilian meshes V01..V37 against
 *   the art bound the engine declares (BuildingTypeClass::Dimensions() = BSIZE footprint
 *   minus a fifth) independently lands on 1/1054, i.e. on the same number within the
 *   scatter of C&C's art-vs-footprint mismatch.
 *
 *   The old 1/512 was calibrated on V30/V34-36/V12, believed to be one cell across. V30 is
 *   BSIZE_21 not 1x1, and the N64 art for all four badly underfills its declared footprint,
 *   so that anchor was worth nothing. Everything was drawn exactly 2x oversized.
 *
 *   Those same quads also settle the model origin: they run -512..+512, i.e. N64 meshes are
 *   authored centred on their own origin. So an object must be drawn at the centre of its
 *   FOOTPRINT, not at the centre of its top-left cell. The brain now reports that centre
 *   directly (BuildingClass::Center_Coord, which adds CenterOffset[Class->Size]), so the
 *   renderer keeps no building-size table of its own.
 *
 *   TWO CAMERAS, and the C key flips between them live. See the Camera section for the
 *   arithmetic; the short version:
 *
 *     CAM_N64 (the real one, default)
 *         PERSPECTIVE. 50 degree VERTICAL field of view, yaw exactly ZERO, pitch
 *         44.691 .. 52.712 degrees linearly coupled to the camera distance, distance
 *         2400 .. 3800 leptons (256 leptons = 1 cell), default 3000, look-at target at
 *         y = -1 lepton. Recovered from the ROM, not guessed: see n64_camera.json.
 *         Because the yaw is zero the map draws as an AXIS-ALIGNED SQUARE GRID. Screen
 *         X is world X, screen down is world +Z. It is not a diamond and never was.
 *
 *     CAM_ORTHO (the renderer's old guess, kept only for comparison)
 *         Orthographic, yaw 45 deg about Y, pitch atan(0.5) = 26.565 deg about X: the
 *         classic PC 2:1 C&C diamond, where a cell projects exactly twice as wide as
 *         tall. Neither the 45 nor the 26.565 appears anywhere in the N64 ROM, and the
 *         ROM calls guOrtho zero times. Kept so the difference can be seen, not because
 *         it is right.
 *
 *   Three things follow from perspective that the orthographic path never had to face,
 *   and all three are handled rather than hand-waved:
 *     - a sprite's size on SCREEN now depends on its depth. The billboard keeps a fixed
 *       world size and the projection does the shrinking, so the pick rectangle can no
 *       longer be "world size times zoom": it projects the quad's real corners.
 *     - the visible ground is a TRAPEZOID, wider at the top of the screen. Terrain
 *       drawing and the camera clamp both work off the four unprojected screen corners.
 *     - zoom runs the other way. Ours counted pixels per cell (bigger = closer); the
 *       console counts distance (bigger = further). One zoom_step() owns the sense.
 *
 * ------------------------------------------------------------------------------------
 * DRAW ORDER (matters, and is Glide-reproducible)
 * ------------------------------------------------------------------------------------
 *   1 seabed under holes       depth write on   (BOTTOM.IMG; see README)
 *   2 water surface           alpha 170/255, depth test, NO depth write
 *   3 terrain triangles       alpha cut, depth write on -- draws OVER the water, which
 *                             is what gives the shoreline its art-texel edge
 *   4 mesh opaque triangles   depth write on
 *   5 mesh shadows            alpha blend, depth test, NO depth write. AFTER the
 *                             bodies: the cartridge puts each model's shadow faces LAST
 *                             in its own display list.
 *   6 mesh cutout triangles   alpha test 0.5, depth write on
 *   7 infantry sprites        alpha test, billboarded to the fixed camera
 *
 * USAGE
 *   cnc_eyes [--scen SCB01EA] [--pack FILE] [--shot out.png --ticks N] ...
 *   see --help
 **************************************************************************************************/

#include "eyes_internal.h"

#if !defined(OPENCNC3D_NO_MAIN) || defined(OPENCNC3D_KEEP_MAIN)
/* The standalone renderer, kept exactly as it was from the outside: same flags, same
   headless modes, same exit codes. It is now one caller of the four calls above, so
   every gate that runs ./cnc_eyes is also a test of the seam the menu uses. */
#include "gpu_prime.h"

int main(int argc, char** argv)
{
    opencnc3d_prefer_discrete_gpu();
    GameOpts o;
    memset(&o, 0, sizeof(o));
    const int prc = game_parse_args(argc, argv, &o);
    if (prc) return prc;
    if (getenv("OPENCNC3D_PREPARED_PICK_RAY"))
        printf("SCREENRAY|prepared=%d\n", mesh_perf_switch("OPENCNC3D_PREPARED_PICK_RAY") ? 1 : 0);

    /* --audiodevicetest ASKS FOR A REAL DEVICE on a run nobody is listening to, so it will
       not do so without being told which driver to ask. The test it exists for names a
       driver that cannot exist; the bare flag would open this machine's own sound card and
       play the mission through it. */
    if (g_audioDeviceTest) {
        const char* drv = getenv("SDL_AUDIODRIVER");
        if (!drv || !drv[0]) {
            fprintf(stderr, "--audiodevicetest refused: SDL_AUDIODRIVER is not set, and without it"
                            " this automated run would play through a real sound device\n");
            return 2;
        }
    }

    /* --uitest BEFORE SDL_Init, because it needs nothing: no window, no GL context, no
       scenario. It compares the editor panel's layout against its hit test, and both are
       pure arithmetic on a frame size. Several frame sizes are checked, because a control
       that is only reachable at one size is a control that breaks on the first resize. */
    if (g_uitest) {
        /* Frame sizes AND backing scales. The harness used to run only at backing 1.0 --
           so the Retina path, the whole reason eui_scale exists, had never once been
           tested. The short frames are here because the grid has a minimum height and
           the buttons are pinned to the bottom: that is where they collide. */
        static const int SIZES[][2] = {
            {1280, 720}, {1600, 1000}, {1920, 1200}, {2560, 1440},
            {3440, 1440}, {1024, 640}, {1280, 560}, {1280, 480}};
        static const float BACKINGS[] = { 1.0f, 2.0f };
        g_editOn = true;
        int bad = 0;
        /* Both modes: the category strip is five tabs wide in OBJECTS and seven in
           TERRAIN, and the grid holds different things, so testing one proves nothing
           about the other. The terrain drawers need a theater, which a headless run has
           not loaded -- so they are stubbed with one entry each purely so the geometry
           gets exercised. */
        /* SCRIPT is walked twice: it has two views with different row counts, and the
           team view is the one with fourteen rows to fit. Six is m == 5, which maps
           back to SCRIPT with the team view on. */
        /* EIGHT PASSES NOW. ELEVATN has two pages and they are different layouts, so
           walking the mode once proves nothing about the page that was not showing.
           m == 7 is ELEVATN with the smooth brush's page up. */
        for (int m = 0; m < 9; m++) {
            g_editMode = (m >= 5 && m <= 6) ? 4 : (m == 7 || m == 8) ? 2 : m;
            g_scriptView = (m == 5) ? 1 : (m == 6) ? 2 : 0;
            g_sbrPage = (m == 7) ? 1 : 0;
            if (m == 6) {
                /* One Enhanced rule with a carrier and two conditions, so the chips,
                   the clause nodes and the terminal all have something to be. */
                enh_clear();
                g_scriptView = 2;
                EnhRule r;
                memset(&r, 0, sizeof r);
                snprintf(r.name, sizeof r.name, "uitest");
                snprintf(r.carrier, sizeof r.carrier, "x000");
                r.all = 1; r.firedAt = -1;
                r.clause[0].kind = ENH_TIME; r.clause[0].num = 50;
                r.clause[1].kind = ENH_TYPE; r.clause[1].num = 1;
                snprintf(r.clause[1].house, sizeof r.clause[1].house, "BadGuy");
                snprintf(r.clause[1].name,  sizeof r.clause[1].name,  "HAND");
                r.nclause = 2;
                g_enh.push_back(r);
                g_enhSel = 0; g_enhClause = 0;
                /* and the carrier itself, so the carriers column has a box to probe */
                g_triggers.clear();
                EditTrigger ct;
                memset(&ct, 0, sizeof ct);
                snprintf(ct.name, sizeof ct.name, "x000");
                ct.event = 0;
                ct.action = 4;
                snprintf(ct.house, sizeof ct.house, "BadGuy");
                snprintf(ct.team, sizeof ct.team, "None");
                g_triggers.push_back(ct);
            }
            if (m == 5) {
                /* One team, selected, so the chips and the order chain are live. */
                g_teams.clear();
                EditTeam t;
                edit_team_defaults(&t);
                snprintf(t.name, sizeof t.name, "uitest");
                snprintf(t.cls[0].code, sizeof t.cls[0].code, "E1");
                t.cls[0].num = 4; t.nclass = 1;
                t.mis[0].mission = 5; t.mis[0].arg = 1;
                t.mis[1].mission = 9; t.mis[1].arg = 0; t.nmission = 2;
                g_teams.push_back(t);
                g_teamSel = 0; g_teamOrder = 0; g_teamMember = 0;
            }
            /* STARTS lays out differently for the two map kinds -- six seats or the
               named cells -- so both are walked. */
            if (m == 3) g_mapIsMulti = (g_mapIsMulti ? 0 : 1);
            if (m == 1) {
                g_terrBuilt = true;
                for (int g = 0; g < TG_COUNT; g++) {
                    g_terrList[g].clear();
                    for (int k = 0; k < 9; k++) g_terrList[g].push_back(k);
                }
                g_terrGroup = 0; g_terrScroll = 0;
            }
            if (m == 2 || m == 7) {
                /* THE LADDER SIDE: the page the panel shows once the map is on it. */
                g_elevSeeded = true;
                g_elevTotal = 100;
                g_elevOffLadder = 0;
                g_elevConverted = true;
                g_elevSmoothUnlock = false;
            }
            if (m == 8) {
                /* AND THE OTHER SIDE, WHICH HAD NEVER ONCE BEEN WALKED. The comment
                   here used to say both sides of the conversion gate were tested, and
                   then set g_elevConverted for every pass that reached it -- so the
                   card an imported map actually opens on was never probed at all. It
                   is the card the auto heightmap's button lives on, and it replaces
                   the whole strip, so a layout that only works on one side is a layout
                   that breaks the first time someone opens an unconverted map. */
                g_elevSeeded = true;
                g_elevTotal = 100;
                g_elevOffLadder = 34;
                g_elevConverted = false;
                g_elevSmoothUnlock = false;
            }
            for (size_t b = 0; b < sizeof(BACKINGS) / sizeof(BACKINGS[0]); b++) {
                g_uiBacking = BACKINGS[b];
                for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); i++)
                    bad += edit_uitest(SIZES[i][0], SIZES[i][1]);
            }
        }
        g_editMode = 0;
        g_scriptView = 0;
        g_sbrPage = 0;
        g_teams.clear();
        g_teamSel = -1;
        g_triggers.clear();
        g_trigSel = -1;
        enh_clear();
        g_uiBacking = 1.0f;
        fprintf(stderr, "UITEST|TOTAL|%d failures\n", bad);
        return bad ? 1 : 0;
    }

    /* --confinetest BEFORE SDL_Init, for the reason --uitest is: the pointer-cage
       decision is a pure function of eight facts and needs no window, no display and no
       pointer to interrogate.
       WHAT IT PROVES is the only half of pointer confinement a headless run can reach,
       which is that the decision REFUSES. Whether the OS then holds the pointer inside a
       fullscreen window is a property of a real two-display desktop and is tested
       nowhere. That is recorded rather than glossed over.
       THE CASE COUNT IS PRINTED so the suite can assert it, because a table that quietly
       stopped covering a veto would otherwise pass by covering nothing. */
    if (g_confineTest) {
        struct CCase {
            const char* what;
            bool asked, automated;
            int  displays;
            bool fullscreen, focus, mousefocus, editing, dialog, want;
        };
        /* Row 0 is the ONLY combination that may ever cage the pointer. Every row below
           it moves exactly one fact away from row 0 and must refuse, so a veto somebody
           deleted shows up as one NAMED failure rather than as a vague total. */
        static const CCase T[] = {
            { "a player who asked, fullscreen and focused on two displays",
              true,  false, 2, true,  true,  true,  false, false, true  },
            { "nobody asked for it",
              false, false, 2, true,  true,  true,  false, false, false },
            { "something other than a hand is driving the run",
              true,  true,  2, true,  true,  true,  false, false, false },
            { "one display, so there is nowhere for the pointer to escape to",
              true,  false, 1, true,  true,  true,  false, false, false },
            { "windowed",
              true,  false, 2, false, true,  true,  false, false, false },
            { "the window is not the active one",
              true,  false, 2, true,  false, true,  false, false, false },
            { "the pointer is over somebody else's window",
              true,  false, 2, true,  true,  false, false, false, false },
            { "the editor owns the pointer",
              true,  false, 2, true,  true,  true,  true,  false, false },
            { "the pause dialog is up",
              true,  false, 2, true,  true,  true,  false, true,  false },
        };
        int cases = 0, bad = 0;
        for (size_t i = 0; i < sizeof(T) / sizeof(T[0]); i++) {
            const bool got = confine_wanted(T[i].asked, T[i].automated, T[i].displays,
                                            T[i].fullscreen, T[i].focus, T[i].mousefocus,
                                            T[i].editing, T[i].dialog);
            cases++;
            if (got != T[i].want) {
                bad++;
                printf("CONFINETEST|FAIL|%s|got=%d|want=%d\n", T[i].what,
                       got ? 1 : 0, T[i].want ? 1 : 0);
            }
        }
        /* AND EVERY AUTOMATED ENTRY POINT ON ITS OWN, against confine_automated itself.
           The table above takes "automated" as a GIVEN and would stay green with the list
           that computes it reduced to nothing, so each flag is set alone and asked alone.
           The last pass is the NEGATIVE, and it is what makes the eleven before it mean
           anything: with no flag set at all the same call has to answer false, or the
           predicate is simply saying yes to everybody. */
        for (int k = 0; k <= 12; k++) {
            GameOpts h;
            const char* what = "a bare run";
            memset(&h, 0, sizeof h);
            g_playTicks = 0; g_run_seconds = 0.0;
            g_autoesc = 0.0; g_autoabort = 0.0; g_autoplay = false;
            g_edgePlay = false;
            switch (k) {
            case 0:  h.shot = "x";           what = "--shot";      break;
            case 1:  h.script = "x";         what = "--script";    break;
            case 2:  h.hidden = 1;           what = "--hidden";    break;
            case 3:  h.picktest = 1;         what = "--picktest";  break;
            case 4:  h.posetest = "x";       what = "--posetest";  break;
            case 5:  h.forcewin_ticks = 1;   what = "--flowtest";  break;
            case 6:  g_playTicks = 1;        what = "--playticks"; break;
            case 7:  g_run_seconds = 1.0;    what = "--run";       break;
            case 8:  g_autoesc = 1.0;        what = "--autoesc";   break;
            case 9:  g_autoabort = 1.0;      what = "--autoabort"; break;
            case 10: g_autoplay = true;      what = "--autoplay";  break;
            case 11: g_edgePlay = true;      what = "--edgeplay";  break;
            default: break;   /* k == 12 sets nothing, and that is the point of it */
            }
            cases++;
            const bool got = confine_automated(&h);
            if (got != (k <= 11)) {
                bad++;
                printf("CONFINETEST|FAIL|%s reads automated=%d, want %d\n",
                       what, got ? 1 : 0, (k <= 11) ? 1 : 0);
            }
            /* AND THE EXCEPTION, ASKED SEPARATELY AT EVERY ONE OF THEM. --edgeplay is
               automated AND keeps its window; every other entry point is automated and
               loses it. Asking both questions of all thirteen is what stops the next
               person folding the second answer back into the first: the day this returns
               true for --shot, a hundred scripted runs start taking the desk again, and
               the day it returns false for --edgeplay, G124 cannot measure and only a
               release finds out. */
            cases++;
            const bool real = confine_needs_real_window(&h);
            if (real != (k == 11)) {
                bad++;
                printf("CONFINETEST|FAIL|%s reads needs-real-window=%d, want %d\n",
                       what, real ? 1 : 0, (k == 11) ? 1 : 0);
            }
        }
        g_edgePlay = false;
        printf("CONFINETEST|cases=%d|failures=%d\n", cases, bad);
        fflush(stdout);
        return bad ? 1 : 0;
    }

    /* AND DO NOT BECOME THE ACTIVE APPLICATION. A hidden window is not by itself enough
       on macOS: SDL gives the process the Regular activation policy, so it takes the menu
       bar and the keyboard focus the moment it starts, which is most of what "takes over
       my desktop" means when a suite runs a hundred of them. This hint makes it an
       accessory process instead: no Dock tile, no activation, no focus taken. It must be
       set BEFORE SDL_Init, which is why it is here rather than beside the window. */
    if ((confine_automated(&o) || fs_background_only())
        && !g_scriptShowWindow && !confine_needs_real_window(&o)) {
        SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);

    /* A DEFAULT WORTH OPENING. The editor used to open at the game's 1280x720, which
       is a small window for a tool whose whole right-hand edge is chrome. With no
       explicit --w/--h it now takes most of the display it is opening on, so the map
       gets the room the sidebar leaves. The game's own default is untouched. */
    if (o.edit && !g_sizeGiven && !o.shot) {
        SDL_Rect usable;
        if (SDL_GetDisplayUsableBounds(0, &usable) == 0 && usable.w > 0 && usable.h > 0) {
            int w = (int)(usable.w * 0.86f), h = (int)(usable.h * 0.90f);
            if (w < 1280) w = 1280;
            if (h < 800)  h = 800;
            if (w > usable.w) w = usable.w;
            if (h > usable.h) h = usable.h;
            o.w = w; o.h = h;
            fprintf(stderr, "edit: opening at %dx%d (display usable %dx%d)\n",
                    w, h, usable.w, usable.h);
        }
    }

    Uint32 flags = SDL_WINDOW_OPENGL;
    /* HIDDEN FOR EVERY AUTOMATED RUN, not just --shot and --script. See the note on
       confine_automated: one list decides the cage, the window and the sound -- and
       confine_needs_real_window beside it, which is the one entry point whose whole
       subject IS the window and which therefore keeps a visible, focusable one. */
    if ((confine_automated(&o) || fs_background_only())
        && !g_scriptShowWindow && !confine_needs_real_window(&o))
        flags |= SDL_WINDOW_HIDDEN;
    /* RESIZABLE, always. It used to be set only for --resize, so the window the project owner was
       given could not be dragged to any other size at all. Nothing downstream assumes a
       fixed size: dw/dh are read fresh from SDL_GL_GetDrawableSize every frame and the
       viewport and the panel layout are both computed from them. */
    flags |= SDL_WINDOW_RESIZABLE;
    /* HIGH DPI, IN EDIT MODE ONLY. Without it the drawable equals the window and a
       Retina display renders the editor at half the resolution it could -- text soft,
       the panel physically half the size the browser drew the same design at. It is NOT
       turned on for the game: that would quadruple its fill cost, and the game is aimed
       at a Voodoo2. */
    /* AND ON DEMAND, because otherwise the scaled path cannot be MEASURED. The only
       code path in this program that runs on a drawable bigger than its window is the
       editor, the editor refuses to edge scroll, and so the half of the edge code that
       turns window points into framebuffer columns had no test of any kind. One flag
       makes the game itself run at the display's real backing, which is what the backing
       arm of --edgeplay needs and what the editor's own playtest has been doing all
       along. Off by default: the game is aimed at a Voodoo2 and a 2x drawable quadruples
       its fill cost. */
    /* AND FOR THE ENHANCED GAME, through the hidpi dial, when the player turns it on: the
       Voodoo2 this once had to fit is no longer a target, and a Retina panel shown a
       half-resolution picture magnified by the system is the soft, stair-stepped image the
       anti-aliasing work set out to remove. The dial is off by default all the same,
       because four times the pixels is the largest single cost on the frame (fx_defaults
       has the measurements). The HUD, the F5 panel and the pointer keep their physical
       size (they choose their zoom in window points, g_fxHidpi), the pointer and the
       edge scroll were already converted from points to pixels for the editor, and
       picking unprojects in drawable pixels. hidpi_wanted_at_start says when it applies:
       a player's run by the dial, an automated one only when it asks explicitly. */
    const bool runAutomated = confine_automated(&o) || fs_background_only();
    const int hidpiWanted = hidpi_wanted_at_start(o.script, runAutomated);
    g_fxTaaSync = runAutomated ? 1 : 0;   /* (fx_post.h, the end of fx_taa_apply) */
    /* those finishes cost more than the frame on a Steam Deck: a timed run turns them off to
       measure what a player gets (tests/deck/live.sh) */
    if (getenv("OPENCNC3D_AS_PLAYED")) g_fxTaaSync = 0;
    if (o.edit || hidpiWanted) flags |= SDL_WINDOW_ALLOW_HIGHDPI;
    /* --fullscreen. NOT combined with the hidden window a --shot run uses: a hidden
       window is never given the display's size, so the two together would report a
       fullscreen run at the requested size and quietly measure the wrong thing. */
    if (fs_start_fullscreen && !o.shot) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (g_resizeW > 0 && g_resizeH > 0) flags |= SDL_WINDOW_RESIZABLE;
    SDL_Window* win = SDL_CreateWindow("OpenCNC3D eyes", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, o.w, o.h, flags);
    if (!win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 1; }
    fs_set_change_handler(win, game_display_changed);
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) { fprintf(stderr, "SDL_GL_CreateContext: %s\n", SDL_GetError()); return 1; }
    SDL_GL_MakeCurrent(win, ctx);
    game_hdr_setup(0);     /* here only when OPENCNC3D_HDR=1 asks, to measure it */
    /* WHAT BACKING THE WINDOW GOT, said once: whether a hidden window on this display is
       given two pixels a point is the display's decision, not this program's. */
    {
        int ww = 0, wh = 0, dw = 0, dh = 0;
        SDL_GetWindowSize(win, &ww, &wh);
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        fprintf(stderr, "HIDPI|asked=%d|window %dx%d|drawable %dx%d\n",
                (o.edit || hidpiWanted) ? 1 : 0, ww, wh, dw, dh);
        hidpi_note_backing(win);
    }
    if (g_resizeW > 0 && g_resizeH > 0) {
        SDL_SetWindowSize(win, g_resizeW, g_resizeH);
        SDL_PumpEvents();
        int rw = 0, rh = 0;
        SDL_GL_GetDrawableSize(win, &rw, &rh);
        fprintf(stderr, "RESIZE|asked %dx%d|window now %dx%d|drawable %dx%d\n",
                o.w, o.h, g_resizeW, g_resizeH, rw, rh);
    }
    fprintf(stderr, "GL_VERSION  = %s\nGL_RENDERER = %s\n",
            glGetString(GL_VERSION), glGetString(GL_RENDERER));
    /* WHAT WE ACTUALLY GOT, not what was asked for. Requesting a 24-bit depth buffer
       and a double-buffered visual does not mean the driver handed one over, and on a
       machine that falls back to a software GL the request is granted on paper and the
       depth test then discards nearly every polygon: a black tactical view with a
       handful of surviving quads, which is exactly what Windows showed first. The
       multitexture line is the other half of the same question, because the generic
       Microsoft software renderer is OpenGL 1.1 and has no multitexture at all, while
       this renderer's terrain pass assumes it. Both are cheap to print and neither can
       be inferred from the version string alone. */
    {
        int dbits = 0, sbits = 0, dbl = 0;
        SDL_GL_GetAttribute(SDL_GL_DEPTH_SIZE, &dbits);
        SDL_GL_GetAttribute(SDL_GL_STENCIL_SIZE, &sbits);
        SDL_GL_GetAttribute(SDL_GL_DOUBLEBUFFER, &dbl);
        const char* ext = (const char*)glGetString(GL_EXTENSIONS);
        fprintf(stderr, "GL_GOT      = depth %d, stencil %d, doublebuffer %d\n",
                dbits, sbits, dbl);
        fprintf(stderr, "GL_MULTITEX = %s\n",
                (ext && strstr(ext, "GL_ARB_multitexture")) ? "yes" : "NO (terrain will not draw)");
        if (dbits < 16)
            fprintf(stderr, "GL WARNING: depth buffer is %d bits. The 3D view needs one;"
                            " without it the depth test throws most of the terrain away.\n", dbits);
    }

    /* Sound. The standalone renderer owns the engine for its own lifetime, exactly as
       the merged app does, so every gate that runs ./cnc_eyes also exercises the audio
       seam. --picktest and --shot are pure measurements with no clock, so they get no
       device: opening one there would only make CI depend on a sound card.
       A device that refuses to open is not an error anywhere: audio_boot returns an
       engine that makes no noise and the run carries on. */
    AudioBootOpts ab;
    memset(&ab, 0, sizeof ab);
    ab.dosdata = o.dosdata;
    ab.wav = o.audiowav;
    ab.music_vol255 = o.musicvol;
    ab.sound_vol255 = o.soundvol;
    /* NOTHING AUTOMATED MAKES A NOISE, and the list is exhaustive on purpose.
       This used to name four ways in -- no-sound, picktest, a screenshot and a script --
       and every harness mode added since arrived outside it, so a gate run or a probe
       could play music and effects through the speakers of whoever happened to be at the
       machine. That is not a preference, it is a run nobody asked to hear.

       The rule is one sentence: if this process was started by a tool rather than by a
       person sitting down to play, it is silent. Anything added here later that drives
       the game without a hand on the mouse belongs in this list on the day it is
       written, not the first time somebody is interrupted by it.

       --audiowav is the single exception and it is deliberate: it RECORDS rather than
       plays, which is the one automated reason to want the mixer running. */
    const bool automated = confine_automated(&o);
    /* Presentation animations run on a fixed step in an automated run, so a scripted
       picture of one is the same picture every time. */
    if (automated) g_ehqStep = 1.0f / 60.0f;
    /* --audiodevicetest is the other exception, and it is a test and not a player: it asks
       for a device so the refused-device path can be exercised, and main has already
       refused it unless SDL_AUDIODRIVER is set. --nosound still wins over it. */
    ab.silent = o.nosound || (automated && !o.audiowav && !g_audioDeviceTest);
    CncAudio* au = audio_boot(&ab);
    game_set_audio(au);

    int rc = 1;
    if (game_boot(win, &o)) {
        if (o.picktest)     rc = game_run_picktest(&o);
        else if (o.script)  rc = game_run_script(win, &o);
        else if (o.shot)    rc = game_run_shot(win, &o);
        else                rc = (game_loop(win, &o) == GAME_EXIT_ERROR) ? 1 : 0;
        game_shutdown();
    }

    game_set_audio(NULL);
    audio_boot_shutdown(au);

    SDL_GL_DeleteContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return rc;
}
#endif /* OPENCNC3D_NO_MAIN */
