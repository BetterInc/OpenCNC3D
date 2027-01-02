/* eyes_menus.cpp -- settings and menus the shell opens.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* Scripted camera and picking, headless. Shares every code path with the live loop:
   the script calls the same pan/zoom/clamp/pick functions the keyboard and mouse do. */
int game_run_script(SDL_Window* win, const GameOpts* o)
{
    const GlsLoopScope glsLoop;  /* frames kept across only inside this run (gl_state_cache.h) */
    g_scriptOpts = o;            /* the `remission` verb boots the next mission with these */
    g_fxTaaSync = 1;             /* a scripted picture is reproducible (fx_taa_apply) */
    refresh_objects();
    startup_trace_prepare_loading(true);
    for (int i = 0; i < o->ticks; i++) {
        cheat_tick();
        if (edit_sim_frozen()) { /* the editor's world does not move */ } else
        if (!brain_advance(0)) break;
        g_simTicks++;
        refresh_objects();
    }
    int dw = o->w, dh = o->h;
    SDL_GL_GetDrawableSize(win, &dw, &dh);
    hidpi_note_backing(win);
    clamp_camera(dw, dh);
    fprintf(stderr, "script: %d warm-up ticks, %zu objects, surface %dx%d\n",
            o->ticks, g_objects.size(), dw, dh);
    const int rc = run_script(o->script, win, dw, dh);
    report_coverage();
    report_sound();
    return rc;
}

int game_run_shot(SDL_Window* win, const GameOpts* o)
{
    const GlsLoopScope glsLoop;  /* frames kept across only inside this run (gl_state_cache.h) */
    g_fxTaaSync = 1;             /* a scripted picture is reproducible (fx_taa_apply) */
    /* A trace is a headless run whose output is the report, not the picture, so it
       takes over before the shot path spends time drawing one. */
    if (g_traceTicks > 0) return trace_run(o, g_traceTicks);
    {
        const char* shot = o->shot;
        const int shot_ticks = o->ticks;
        const bool dumpobj = o->dumpobj != 0;
        if (!o->posetest) {
            /* Every tick, not every eighth: the walk cycle integrates the distance
               covered between consecutive dumps, so skipping dumps would hand it
               eight ticks of travel in one go and make the legs stutter. */
            refresh_objects();                   /* tick 0 baseline */
            for (int i = 0; i < shot_ticks; i++) {
                cheat_tick();
                if (edit_sim_frozen()) { /* the editor's world does not move */ } else
                if (!brain_advance(0)) {
                    /* Verdict, or genuine stop? dllinterface.cpp returns false for
                       both: after On_Game_Over (:1668 / :1688) and as
                       `return (GameActive)` (:1740). Say which one this was. */
                    if (g_gameOver.valid) {
                        printf("SHOT|gameover|%s|movie=%s|score=%d|minutes=%d|tick=%d\n",
                               g_gameOver.win ? "WIN" : "LOSE", g_gameOver.movie,
                               g_gameOver.score, g_gameOver.minutes, i);
                        fflush(stdout);
                        fprintf(stderr, "shot: scenario decided (%s) at tick %d\n",
                                g_gameOver.win ? "WIN" : "LOSE", i);
                    } else {
                        fprintf(stderr, "CNC_Advance_Instance returned false at tick %d "
                                        "with no game-over event: the engine stopped\n", i);
                    }
                    break;
                }
                g_simTicks++;
                refresh_objects();
            }
        }
        startup_trace_prepare_loading();
        fprintf(stderr, "shot: %d ticks, %zu objects\n", shot_ticks, g_objects.size());
        if (dumpobj)
            for (size_t i = 0; i < g_objects.size(); i++)
                printf("P|%d|%s|%s|%d|%d|wx=%.3f|wz=%.3f|fw=%d|fh=%d|face=%d\n",
                       (int)g_objects[i].kind, g_objects[i].type, g_objects[i].house,
                       g_objects[i].cx, g_objects[i].cy, g_objects[i].wx, g_objects[i].wz,
                       g_objects[i].fw, g_objects[i].fh, g_objects[i].face);
        if (g_measure)
            report_placement();
        if (g_dumpfacing)
            report_facing();
        int dw = o->w, dh = o->h;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        /* The panel scales by this, so a --shot must set it too -- otherwise a
           screenshot shows a panel a different size to the one on screen, and every
           judgement made from the screenshot is about a picture nobody will ever see. */
        {
            int ww = 0, wh = 0;
            SDL_GetWindowSize(win, &ww, &wh);
            g_uiBacking = ww > 0 ? (float)dw / (float)ww : 1.0f;
        }
        /* The panel scales by this, so a --shot must set it too -- otherwise a
           screenshot shows a panel a different size to the one on screen, and every
           judgement made from the screenshot is about a picture nobody will ever see. */
        {
            int ww = 0, wh = 0;
            SDL_GetWindowSize(win, &ww, &wh);
            g_uiBacking = ww > 0 ? (float)dw / (float)ww : 1.0f;
        }
        /* The panel scales by this, so a --shot must set it too -- otherwise a
           screenshot shows a panel a different size to the one on screen, and every
           judgement made from the screenshot is about a picture nobody will ever see. */
        {
            int ww = 0, wh = 0;
            SDL_GetWindowSize(win, &ww, &wh);
            g_uiBacking = ww > 0 ? (float)dw / (float)ww : 1.0f;
        }
        /* The panel scales by this, so a --shot must set it too -- otherwise a
           screenshot shows a panel a different size to the one on screen, and every
           judgement made from the screenshot is about a picture nobody will ever see. */
        {
            int ww = 0, wh = 0;
            SDL_GetWindowSize(win, &ww, &wh);
            g_uiBacking = ww > 0 ? (float)dw / (float)ww : 1.0f;
        }
        /* In edit mode, park the cursor on the middle of the screen and place one thing
           BEFORE the frame is drawn, then draw the overlays over it. Without this a
           --shot of --edit is indistinguishable from a --shot without it, which is no
           proof at all. */
        if (g_scripttest) {
            const int bad = edit_scripttest(o->dir, o->scen ? o->scen : "");
            return bad ? 1 : 0;
        }
        if (g_elevtest) {
            const int bad = edit_elevtest();
            return bad ? 1 : 0;
        }
        if (g_painttest) {
            const int bad = edit_painttest();
            return bad ? 1 : 0;
        }
        if (g_undotest) {
            const int bad = edit_undotest(o->dir, o->scen ? o->scen : "");
            return bad ? 1 : 0;
        }
        edit_shot_prepare(dw, dh);
        hidpi_note_backing(win);
        /* TAA: the settled picture, as the scripted shot verb takes it. A --shot run is
           not on the automated list, so the mode switch's hidden warm-up would otherwise
           run during these frames and hand the kept frame Enhanced's own mode rows (its
           HUD, terrain art and filtering) in place of the ones the command line asked
           for; fx_taa_settle_begin holds it, as it holds the frame counter's clock. */
        for (int warm = fx_taa_settle_begin(); warm > 0; warm--) { draw_frame(dw, dh); gls_frame_end(); }
        fx_taa_settle_end();
        draw_frame(dw, dh);
        if (g_editOn) {
            edit_shot_overlay_at_screen_centre(dw, dh);
            eui_draw_nogo(dw, dh);
            eui_draw_ahmark(dw, dh);
            eui_draw_waypoints(dw, dh);
            eui_draw_zones(dw, dh);
            eui_draw_tags(dw, dh);
            eui_draw(dw, dh);
        }
        glFinish();
        report_coverage();
        if (g_dumpanim)
            report_anim();
        bool ok = grab_and_write(shot, dw, dh);
        fprintf(stderr, "shot: wrote %s (%dx%d) -> %s\n", shot, dw, dh, ok ? "ok" : "FAILED");
        return ok ? 0 : 1;
    }
}

/* THE VISUALS SCREEN, OPENED FROM THE MAIN MENU.
 *
 *  The pause menu walks to this page through its own button and needs nothing new. The
 *  MAIN menu cannot: it runs in the shell, which has no DOS sidebar pack, no 8-bit
 *  surface and no business learning what a DOPT_State is. So the shell asks for the
 *  screen and this runs it -- one modal loop, the same dialog, the same page, the same
 *  bindings the pause menu uses, so there is one Visuals screen in the program and not
 *  two that can disagree.
 *
 *  It loads dossidebar.pack itself if no mission has been booted yet, which at the main
 *  menu is the normal case. */
/* THE MENUS ARE ENHANCED IN EVERY GRAPHICS MODE. Classic and N64 change the mission's
   picture and its HUD; the title, its screens and the pause dialog are the Enhanced ones
   whichever mode is chosen, in both games. The 1995 and 1996 menu screens are never shown
   to a player: under Classic they had fallen behind (Red Alert's Load, Skirmish and
   Multiplayer answered with an operating-system box there while Enhanced opened them).
   OPENCNC3D_MENU_1995=1 still draws the 1995 menus. It exists for scripted runs that click
   those screens by their own rectangles; the Enhanced menu lays the same controllers out
   differently, and a click aimed at a 1995 rectangle lands on nothing there. */
/* EACH GAME DRAWS ITS OWN ENHANCED KIT. Red Alert is known two ways: g_optRedAlert from the
   frontend at the title, before any mission (game_set_n64_unavailable), and g_raModule from
   game_boot once one has started. Either way it gets the Enhanced screens only from Red
   Alert's own kit (em_set_red_alert), never Tiberian Dawn's; Tiberian Dawn never draws Red
   Alert's. */
extern "C" int game_enhanced_menu_enabled(void)
{
    static int menu1995 = -1;
    if (menu1995 < 0) { const char *e = SDL_getenv("OPENCNC3D_MENU_1995"); menu1995 = e && e[0] == '1'; }
    const bool redAlert = g_raModule || g_optRedAlert;
    return redAlert == (em_red_alert() != 0) && !menu1995;
}

/* THE MENU'S VERTICAL SYNC IS THE PLAYER'S, as the mission's is. The main menu never asked
   for a swap interval, so before the first mission it ran on whatever the driver started
   with (on with WGL, so a menu that also slept a fixed time each pass missed every other
   refresh), and after one it kept whatever that mission had last set. The menu calls this
   once per pass; it asks the driver only when the wanted interval changes, so a change on
   the Settings screen takes effect on the next swap here too. */
static void hdr_dials(HDR_Dials* d)
{
    d->look = (int)(g_fx.hdr_look + 0.5f); d->white = g_fx.hdr_white; d->peak = g_fx.hdr_peak;
}
extern "C" void game_hdr_setup(int allowed) { (void)hdr_dials; hdr_setup(allowed, hdr_dials); }

extern "C" void game_menu_vsync(void)
{
    const int want = g_vsyncCLI ? g_vsyncMode : vsync_from_row();
    em_set_hover_help(g_fx.hover_help);
    if (want == g_vsyncApplied) return;
    if (SDL_GL_SetSwapInterval(want) != 0 && want == -1) SDL_GL_SetSwapInterval(1);
    g_vsyncApplied = want;
    fprintf(stderr, "GL_SWAP     = requested %d, got %d (menu)\n", want, SDL_GL_GetSwapInterval());
}

/* The menu uses the HUD's existing clips, gain, FX bus and bounded voices. */
extern "C" void game_enhanced_menu_sound(int click)
{
    if (!game_enhanced_menu_enabled()) return;
    unsigned before = g_ambHudPlays[click ? 1 : 0];
    ambience_hud_sound(click != 0);
    if (SDL_getenv("OPENCNC3D_BACKGROUND") && g_ambHudPlays[click ? 1 : 0] != before)
        fprintf(stderr, "MENU_AUDIO|%s|clip=%s\n", click ? "click" : "hover", g_ambNames[g_ambHudLastClip]);
}

void game_use_red_alert_dials(void)
{
    fx_red_alert_dials(1);
}

static void deck_first_run(FxState* s)
{
    if (!deck_running()) return;
    s->vsync = 1.0f;
    fprintf(stderr, "DECK|first run settings\n");
}

void game_visuals_default_enhanced(const char* preset)
{
    g_fxDither = deck_running();
    /* A PRESET NAMED ON THE COMMAND LINE WINS. --gfx FILE is an explicit instruction and
       the working folder's opencnc3d-fx.cfg is a remembered convenience; the explicit one
       must not be overwritten by the remembered one. Only the chain's master switch is
       applied here in that case, which is what "start Enhanced" means. */
    if (g_fxPresetNamed) {
        g_fx.enabled = 1;
        fx_filter_set(g_fx.bilinear);
        fx_texset_set((int)g_fx.texset);
        fx_infset_set((int)g_fx.infset);
        sb_set_hud_new(g_fx.new_hud);
        sb_set_ui_scale(1 + (int)(g_fx.ui_scale + 0.5f));
        decal_set_soft(g_fx.decal_soft);
        fprintf(stderr, "FX|preset|keeping the one named with --gfx; %s not loaded\n",
                preset ? preset : "(none)");
        return;
    }
    FILE* f = (preset && *preset) ? fopen(preset, "r") : NULL;
    g_fx.enabled = 1;
    if (f) {
        fclose(f);
        fx_load(&g_fx, preset);      /* the player's own last save */
        fxp_set_save_path(preset);
        /* A SAVE FROM BEFORE THE GRAPHICS MODES carries one set of rows, and under Classic
           those were Enhanced's: fx_mode_migrate says why and moves them. */
        if (fx_mode_rows_loaded == 0) fx_mode_migrate(&g_fx);
    } else {
        fprintf(stderr, "FX|no preset at %s; enhanced with the shipped defaults\n",
                preset ? preset : "(none)");
        deck_first_run(&g_fx);
    }
    fprintf(stderr, "FX|graphics mode|%s\n", FX_MODE_NAME[fx_mode_of(&g_fx)]);
    /* THE MODE THE PLAYER LAST CHOSE, PUT ON SCREEN: the art, the sidebar and its scale,
       the filter, the decal edge and the camera, from the live fields that hold that
       mode's rows. A PLAYER-facing step that only here and the Visuals dialog take, never
       --gfx: see sb_set_hud_new in cnc_sidebar.h for why that distinction is load bearing
       rather than fussy. It used to push the live rows whatever the mode, so a player who
       chose Classic came back to Classic with the 1995 terrain, the new sidebar and the
       filter on, all standing from Enhanced. */
    vis_push_mode();
}

char g_raSharedCfg[512] = "";
char g_raOwnCfg[512] = "";
int  g_raHidpiShared = 0;

void vis_shared_hidpi_follow(const FxState* s, const char* path)
{
    if (!g_raSharedCfg[0] || !g_visCfgPath[0] || !path) return;
    if (strcmp(path, g_visCfgPath) || strcmp(path, g_raOwnCfg)) return;
    const int want = s->hidpi ? 1 : 0;
    if (want == g_raHidpiShared) return;
    /* The row as fx_save writes it, marked when it stands off the compiled default, worked
       out before the file is read so that reading it and replacing it sit close together. */
    char row[96];
    snprintf(row, sizeof row, "%-18s %d%s", "hidpi", want,
             want != FX_HIDPI_DEFAULT ? "    # moved" : "");
    std::string in;
    if (!hidpi_read_all(g_raSharedCfg, &in)) { vis_shared_hidpi_fail("cannot read it", want); return; }
    if (hidpi_text_value(in, FX_HIDPI_DEFAULT, NULL) == want) { g_raHidpiShared = want; return; }
    if (in.compare(0, 12, "enh_textures") != 0 && in.find("\nenh_textures") == std::string::npos) {
        vis_shared_hidpi_fail("it is empty or not a whole settings file (another game may be "
                              "saving it)", want);
        return;
    }
    std::string out;
    int replaced = 0;
    size_t body, next;
    for (size_t at = 0; at < in.size(); at = next) {
        hidpi_line_bounds(in, at, &body, &next);
        if (hidpi_line_value(in.data() + at, body - at, NULL) >= 0) {
            out.append(row);
            out.append(in, body, next - body);   /* this line's own ending, if it had one */
            replaced++;
        } else {
            out.append(in, at, next - at);
        }
    }
    if (!replaced) {
        const char* eol = in.find("\r\n") != std::string::npos ? "\r\n" : "\n";
        if (!in.empty() && in[in.size() - 1] != '\n') out.append(eol);
        out.append(row);
        out.append(eol);
    }
    std::string target = g_raSharedCfg;
#ifndef _WIN32
    struct stat st;
    {
        char* real = realpath(g_raSharedCfg, NULL);
        if (real) { target = real; free(real); }
    }
    if (access(target.c_str(), W_OK) != 0 || stat(target.c_str(), &st) != 0) {
        vis_shared_hidpi_fail("cannot write it", want);
        return;
    }
#endif
    const std::string tmp = target + ".tmp";
    FILE* w = fopen(tmp.c_str(), "wb");
    bool ok = w && fwrite(out.data(), 1, out.size(), w) == out.size();
#ifndef _WIN32
    if (ok) ok = fchmod(fileno(w), st.st_mode & 07777) == 0;
#endif
    if (w && fclose(w) != 0) ok = false;
    if (ok) {
        std::string again;
        if (!hidpi_read_all(g_raSharedCfg, &again) || again != in) {
            remove(tmp.c_str());
            vis_shared_hidpi_fail("it changed while being rewritten (another game saved it)", want);
            return;
        }
#ifdef _WIN32
        ok = MoveFileExA(tmp.c_str(), target.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
        ok = rename(tmp.c_str(), target.c_str()) == 0;
#endif
    }
    if (!ok) {
        if (w) remove(tmp.c_str());   /* only a temporary this call made */
        vis_shared_hidpi_fail("cannot write it", want);
        return;
    }
    g_raHidpiShared = want;
    printf("VISCFG|hidpi|wrote|%s|%d\n", g_raSharedCfg, want);
    fflush(stdout);
}

/* RED ALERT'S VISUALS AT BOOT. Two modes, Classic and Enhanced, and nothing of N64.

   THE DIALS COME IN THREE LAYERS, each over the one before:
   1. The shared Enhanced visual defaults, plus Red Alert's own HUD/tree/grass feature
      defaults, already in g_fx.
   2. C&C's saved file (tdPreset), where one sits in the game folder: every dial its player
      moved off the shared default can carry to Red Alert, unless Red Alert's own saved
      file overrides it. A dial C&C's file holds at the shared default is not
      a choice and is not carried.
   3. Red Alert's own saved file (preset): everything it holds, as C&C's own file is for
      C&C, so whatever was saved from the F5 panel in Red Alert comes back on the next
      start; the layers below only fill what it does not name. The one exception is the
      window: display mode, resolution and vsync follow C&C's file where there is one, so
      the two modules open the same window.
   A file that held N64 starts in Classic. With no saved file, an interactive Red Alert
   launch starts Enhanced with the shared compiled defaults, like Tiberian Dawn.

   Classic keeps Red Alert's own rows whatever C&C's file says: the 1996 art, the original
   sidebar, no filter. Saves go to Red Alert's file, never to C&C's, but for the one
   full-resolution line below.

   AN AUTOMATED RUN STARTS IN CLASSIC (classicOnly), whatever a player last chose in that
   folder, so a gate reads the picture it was written against; a preset named with --gfx
   still wins, as for C&C.

   FULL RESOLUTION FOLLOWS C&C'S FILE, like the window. The app made the window from C&C's
   hidpi line (game_hidpi_wanted), so that is the value put on Red Alert's live row, over
   whatever Red Alert's own file says: the row shows what the window was made with, unless
   --hidpi or --nohidpi decided the window. And a save of Red Alert's own file that changes
   the row writes it to C&C's file as well (vis_shared_hidpi_follow), because that is the
   file the next start reads. */
void game_visuals_default_ra(const char* preset, const char* tdPreset, int classicOnly)
{
    g_fxDither = deck_running();
    if (g_fxPresetNamed) {
        if (fx_mode_of(&g_fx) == FX_MODE_N64) { g_fx.dos_classic = 1; g_fx.enabled = 0; }
        vis_push_mode();
        fprintf(stderr, "RA3D|visuals|%s (the preset named with --gfx)\n", FX_MODE_NAME[fx_mode_of(&g_fx)]);
        return;
    }
    FxState ra;
    fx_defaults(&ra);
    int haveRa = 0;
    FILE* f = (preset && *preset) ? fopen(preset, "r") : NULL;
    if (f) { fclose(f); haveRa = fx_load(&ra, preset) ? 1 : 0; }
    FILE* t = (tdPreset && *tdPreset) ? fopen(tdPreset, "r") : NULL;
    if (t) {
        fclose(t);
        /* C&C's file read the way C&C reads it, over C&C's defaults, then only what it
           moved off them is carried, the dials and each mode's own rows, and only where
           Red Alert's default is C&C's. */
        FxState td, tdDefault, raDefault;
        const int ra = g_fxRedAlert;
        fx_defaults(&raDefault);
        fx_red_alert_dials(0);
        fx_defaults(&tdDefault);
        td = tdDefault;
        fx_load(&td, tdPreset);
        if (fx_mode_rows_loaded == 0) fx_mode_migrate(&td);
        fx_red_alert_dials(ra);
        int carried = 0;
        for (const FxParam* p = FX_PARAMS; p->kind != FXP_END; p++) {
            if (p->kind == FXP_GROUP) continue;
            if (p->kind == FXP_BOOL) {
                if (*fx_iptr(&td, p) != *fx_iptr(&tdDefault, p) &&
                    *fx_iptr(&raDefault, p) == *fx_iptr(&tdDefault, p)) {
                    *fx_iptr(&g_fx, p) = *fx_iptr(&td, p); carried++;
                }
            } else if (*fx_fptr(&td, p) != *fx_fptr(&tdDefault, p) &&
                       *fx_fptr(&raDefault, p) == *fx_fptr(&tdDefault, p)) {
                *fx_fptr(&g_fx, p) = *fx_fptr(&td, p); carried++;
            }
        }
        for (int m = 0; m < FX_MODE_COUNT; m++)
            for (int r = 0; r < FXR_COUNT; r++)
                if (td.mode_row[m][r] != tdDefault.mode_row[m][r] &&
                    raDefault.mode_row[m][r] == tdDefault.mode_row[m][r]) {
                    g_fx.mode_row[m][r] = td.mode_row[m][r]; carried++;
                }
        /* THE COMMAND KEYS travel the same way the mouse scheme and the drag button (rows
           of the table above) do: a key moved in C&C is Red Alert's too until Red Alert
           keeps a file of its own, which then names every key itself. Both games share the
           default table, so carrying only what moved keeps the binding whole. */
        for (int k = 0; k < FXK_COUNT; k++)
            if (td.keybind[k] != tdDefault.keybind[k]) { g_fx.keybind[k] = td.keybind[k]; carried++; }
        fprintf(stderr, "RA3D|visuals|%d of %s's values moved off C&C's defaults carried\n",
                carried, tdPreset);
    }
    if (!haveRa && !t) deck_first_run(&g_fx);
    if (haveRa) {
        const FxState window = g_fx;
        fx_load(&g_fx, preset);
        if (fx_mode_rows_loaded == 0) fx_mode_migrate(&g_fx);
        if (t) {
            g_fx.display_mode = window.display_mode;
            g_fx.res_w = window.res_w;
            g_fx.res_h = window.res_h;
            g_fx.vsync = window.vsync;
            g_fx.hdr_look = window.hdr_look;
            g_fx.hdr_white = window.hdr_white;
            g_fx.hdr_peak = window.hdr_peak;
        }
    }
    if (t) {
        int found = 0;
        g_fx.hidpi = hidpi_file_value(tdPreset, &found);
        g_raHidpiShared = g_fx.hidpi;
        snprintf(g_raSharedCfg, sizeof g_raSharedCfg, "%s", tdPreset);
        snprintf(g_raOwnCfg, sizeof g_raOwnCfg, "%s", preset ? preset : "");
        fx_saved_hook = vis_shared_hidpi_follow;
        fprintf(stderr, "RA3D|hidpi|live=%d|from=%s%s\n", g_fx.hidpi, tdPreset,
                hidpi_found_note(found));
    }
    fxp_set_save_path(preset);
    int mode = classicOnly ? FX_MODE_CLASSIC
             : haveRa ? fx_mode_of(&ra) : FX_MODE_ENHANCED;
    if (mode == FX_MODE_N64) mode = FX_MODE_CLASSIC;
    g_fx.mode_row[FX_MODE_CLASSIC][FXR_TEXSET]   = (float)FX_TEX_DOS;
    g_fx.mode_row[FX_MODE_CLASSIC][FXR_NEWHUD]   = 0.0f;
    g_fx.mode_row[FX_MODE_CLASSIC][FXR_BILINEAR] = 0.0f;
    for (int r = 0; r < FXR_COUNT; r++) fx_mode_set_live(&g_fx, r, g_fx.mode_row[mode][r]);
    g_fx.dos_classic = mode == FX_MODE_CLASSIC ? 1 : 0;
    g_fx.enabled = mode == FX_MODE_ENHANCED ? 1 : 0;
    vis_push_mode();
    fprintf(stderr, "RA3D|visuals|%s|dials from Red Alert's defaults%s%s\n", FX_MODE_NAME[mode],
            t ? ", C&C's moved values" : "", haveRa ? ", Red Alert's saved file" : "");
}

/* THE HIDPI DIAL, before there is a window: the preset's own row (or the one named with
   --gfx or --visualscfg, already loaded), its compiled default when the preset is silent,
   and the command line's --hidpi / --nohidpi over all of them.
   shared says the preset is Tiberian Dawn's file asked about for Red Alert (the app's
   display_cfg, whenever that file exists). It then decides even in a run that named Red
   Alert's own file with --visualscfg: full resolution is one setting for both games, and
   game_visuals_default_ra puts the same answer on Red Alert's live row. *from says where
   the answer came from, for the app's DISPLAY|hidpi line. */
int game_hidpi_wanted(const char* preset, int shared, const char** from)
{
    static char src[600];
    int v, found = 0;
    if (g_hiDpiOff) { v = 0; snprintf(src, sizeof src, "--nohidpi"); }
    else if (g_hiDpi) { v = 1; snprintf(src, sizeof src, "--hidpi"); }
    else if (g_fxPresetNamed) { v = g_fx.hidpi ? 1 : 0; snprintf(src, sizeof src, "--gfx"); }
    else if (g_visCfgPath[0] && !shared) {
        v = g_fx.hidpi ? 1 : 0;
        snprintf(src, sizeof src, "--visualscfg %s", g_visCfgPath);
    } else {
        v = hidpi_file_value(preset, &found);
        snprintf(src, sizeof src, "%s%s", (preset && *preset) ? preset : "(none)",
                 hidpi_found_note(found));
    }
    if (from) *from = src;
    return v;
}

int game_display_wanted(const char* preset, int* mode, int* rw, int* rh)
{
    FxState t;
    int found = 0;
    fx_defaults(&t);
    /* Explicit --gfx / --visualscfg settings were already loaded by the arg pass. */
    if (g_fxPresetNamed || g_visCfgPath[0]) {
        t = g_fx;
        found = g_fxDisplayPresetLoaded ? 1 : 0;
    } else if (preset && *preset) {
        FILE* f = fopen(preset, "r");
        if (f) {
            fclose(f);
            if (fx_load(&t, preset)) found = 1;
        }
    }
    if (mode) {
        *mode = (int)(t.display_mode + 0.5f);
        if (*mode < 0 || *mode > FS_MODE_FULLSCREEN) *mode = FS_MODE_BORDERLESS;
    }
    if (rw) *rw = (int)t.res_w;
    if (rh) *rh = (int)t.res_h;
    return found;
}

/* THE POINTER OVER A SCREEN OPENED FROM THE TITLE (Settings, Load, a notice): the 1995
   arrow from the dialog's sidebar pack, the plain arrow locked, the system's hidden.
   RED ALERT'S POINTER IS IN ITS OWN PACK (ra3d/cursor-*.pack), not in the sidebar pack these
   screens open with, so from Red Alert's title that load found no MOUSE shape and, the menu
   having hidden the system's arrow to draw its own, the screen had no pointer at all. The
   snow set's arrow is Red Alert's arrow. With no art anywhere the system's arrow is shown.
   True when the 1995 arrow is drawn. */
bool cur_dialog_pointer(const char* who)
{
    bool ok = g_curShape != NULL;
    char cerr[256] = "";
    if (!ok) ok = cur_init(g_dbPack, cerr, sizeof cerr);
    if (!ok) {
        FILE* rp = fopen("ra3d/cursor-snow.pack", "rb");
        if (rp) { fclose(rp); ok = cur_init(NULL, cerr, sizeof cerr, 1); }
    }
    if (ok) {
        SDL_ShowCursor(SDL_DISABLE);
        cur_lock(MOUSE_NORMAL);   /* 1995 shows the plain arrow over a modal dialog */
    } else {
        fprintf(stderr, "%s: %s; falling back to the OS cursor\n", who, cerr);
        SDL_ShowCursor(SDL_ENABLE);
    }
    return ok;
}

int g_titleScreenAudioMs = 0;

int lang_hook_choose(int i)
{
    const LangPack* p = i > 0 ? lang_pack_at(i) : NULL;
    if (i > 0 && (!p || !lang_installed(p->code.c_str(), p->game.c_str()))) return 0;
    snprintf(g_langCode, sizeof g_langCode, "%s", p ? p->code.c_str() : "en");
    g_langTxtFor.clear();
    lang_apply_audio();
    if (g_optCfgPath[0] && !opt_controls_save(g_optCfgPath))
        fprintf(stderr, "language: cannot write %s; the choice lasts this session only\n", g_optCfgPath);
    return 1;
}

const EM_LangHooks g_langHooks = {
    lang_hook_count, lang_hook_name, lang_hook_current, lang_hook_installed, lang_hook_missing,
    lang_hook_choose, lang_hook_download, lang_hook_progress, lang_hook_cancel, lang_hook_translate
};

int game_lang_fetch_cli(const char* spec)
{
    /* CODE for Tiberian Dawn's pack, CODE:ra for Red Alert's */
    char code[8];
    snprintf(code, sizeof code, "%s", spec);
    char* colon = strchr(code, ':');
    if (colon) { *colon = 0; g_raModule = !strcmp(colon + 1, "ra"); }
    lang_set_root(g_raModule ? "ra3d/audio" : "dosdata");
    if (!lang_download(code)) {
        char m[256]; lang_progress(NULL, NULL, m, sizeof m);
        printf("LANG|fetch|%s|FAILED|%s\n", code, m);
        return 1;
    }
    long long last = -1;
    for (;;) {
        long long done = 0, total = 0;
        char m[256];
        const int st = lang_progress(&done, &total, m, sizeof m);
        if (done / 20000000 != last) { last = done / 20000000; printf("LANG|fetch|%s|%lld/%lld\n", code, done, total); }
        if (st != LANG_RUNNING) {
            printf("LANG|fetch|%s|%s|%s|installed=%d\n", code, st == LANG_DONE ? "DONE" : "STOPPED", m,
                   lang_installed(code, lang_game()) ? 1 : 0);
            return st == LANG_DONE ? 0 : 1;
        }
        SDL_Delay(200);
    }
}

const char* game_lang_movie(const char* path)
{
    static char buf[700];
    const char* slash = path ? strrchr(path, '/') : NULL;
    if (!slash || (strncmp(path, "dosdata/movies/", 15) && strncmp(path, "ra3d/movies/", 12))) return path;
    char name[96];
    snprintf(name, sizeof name, "movies/%s", slash + 1);
    return lang_path(name, buf, sizeof buf) ? buf : path;
}

int game_visuals_open(SDL_Window* win, const char* dospack, const char* shot)
{
    if (!win) return 0;
    /* What the dials were on the way in, so the write on the way out can tell an actual
       tuning session from a player who opened the screen and looked at it. */
    const FxState fxOnOpen = g_fx;
    bool feedback_queued = false;
    const unsigned hover_before = g_ambHudPlays[0], click_before = g_ambHudPlays[1];
    const int audioMsOnOpen = g_titleScreenAudioMs;
    if (!g_dbPack) {
        char err[256];
        g_dbPack = db_pack_load(dospack && *dospack ? dospack : "dossidebar.pack",
                                err, sizeof err);
        if (!g_dbPack) {
            fprintf(stderr, "visuals: cannot draw the screen without dossidebar.pack "
                            "(%s)\n", err);
            return 0;
        }
    }

    dopt_open_visuals(&g_optState, g_dbPack);
    {
        DOPT_Visuals v;
        memset(&v, 0, sizeof v);
        vis_from_fx(&v);
        v.from_menu = 1;
        dopt_set_visuals(&g_optState, &v);
        /* The keyboard focus on the mode in use. dopt_open_visuals chose it from the
           block as it stood BEFORE this seed, which put it on Classic every time. */
        g_optState.selected = DOPT_V_CLASSIC + g_optState.vis.mode;
    }
    dopt_bind_visuals(&g_optState, opt_apply_visuals);
    dopt_bind_visuals_reset(&g_optState, opt_reset_visuals);
    /* And the input switches, seeded the same way and bound to their OWN callback, so the
       page below cannot be reached through the visuals arm. */
    {
        DOPT_Gameplay g;
        memset(&g, 0, sizeof g);
        gp_from_fx(&g);
        dopt_set_gameplay(&g_optState, &g);
    }
    dopt_bind_gameplay(&g_optState, opt_apply_gameplay);
    /* AND THE GAME AND SOUND SETTINGS, for the screen's Gameplay and Audio tabs: the block
       the pause menu's Game Controls carries. Seeded as the pause menu seeds it when no
       controls file has filled it yet (the defaults, the mixer's own music and sound, the
       voices at the sound's level), so binding it, which applies it at once, changes
       nothing the player hears; and its baseline is taken, so the write on the way out
       happens only if a slider moved. */
    if (!g_optSeeded) {
        dopt_settings_init(&g_optState.set);
        if (g_au) {
            g_optState.set.music = codex_music_ceiling() * DOPT_VOL_TOP / 255;
            g_optState.set.sound = cnc_audio_get_sound_volume(g_au) * DOPT_VOL_TOP / 255;
            g_optState.set.speech = g_optState.set.sound;
        }
        g_optSeeded = true;
    }
    if (!g_optHaveBaseline) { g_optOnDisk = g_optState.set; g_optHaveBaseline = true; }
    dopt_bind(&g_optState, NULL, opt_apply_settings);
    lang_install_hooks();

    /* THE LINE THAT MADE THIS BUTTON DEAD FROM THE DAY IT WAS ADDED (cd0240b, 19 Aug
       2026). opt_draw's very first statement is `if (!g_optOpen || !g_dbPack) return;`
       and g_optOpen was written true in exactly ONE place in the whole program, the
       pause route. So this screen opened at the dosopt level, handled its keys and its
       clicks correctly, and drew NOTHING: the loop below cleared to black and swapped,
       ESC closed it, and from the outside the button looked like it did nothing.
       Nothing detected it either -- G42 drives the PAUSE route and asserts only the
       OPTVIS| state, so it cannot fail on this. */
    g_optOnTitle = true; g_optEnhanced = game_enhanced_menu_enabled() != 0; em_reset(); g_optOpen = true;

    /* AND THE POINTER, which is the other half of why it read as dead. cur_init is
       called in exactly one place, game_boot, so on the menu path it has never run: the
       OS arrow was hidden on the next line and no DOS pointer was drawn in its place,
       leaving a screen with no cursor at all to click its own buttons with. Same call
       and the same fallback game_boot uses; an old pack degrades to the OS arrow rather
       than to nothing.

       NOT ONCE PER PROCESS, which is how this was written and is the other half of the
       report. Ending a mission calls cur_free from game_shutdown, and cur_free drops
       g_curShape because the pack it points into is about to go back to sb_free. A static
       "already tried" latch therefore skipped the reload on a second visit while still
       remembering that the FIRST one had succeeded: the OS arrow was hidden on the next
       line, cur_draw returned on its own !g_curShape guard, and the screen had no pointer
       at all to click its own buttons with -- the same symptom this block was added to
       cure, one mission later.

       g_curShape is exactly the state cur_init sets and cur_free clears, so ask it rather
       than a latch that only remembers the question. Art still loaded is reused; art that
       went out with a mission is reloaded from the pack loaded above. cur_init allocates
       nothing -- g_curShape and g_curPal8 are both pointers INTO the pack -- so the
       reload cannot leak, and the one cur_init per boot / one cur_free per shutdown
       pairing is untouched. */
    {
        cur_dialog_pointer("visuals");
    }
    for (;;) {
        int dw = 0, dh = 0, winw = 0, winh = 0;
        SDL_Event e;
        int mx = 0, my = 0, done = 0;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        SDL_GetWindowSize(win, &winw, &winh);
        {
            const float sx = winw > 0 ? (float)dw / (float)winw : 1.0f;
            const float sy = winh > 0 ? (float)dh / (float)winh : 1.0f;
            int wx = 0, wy = 0;
            SDL_GetMouseState(&wx, &wy);
            mx = (int)(wx * sx); my = (int)(wy * sy);
            /* draw_cursor_top reads these, in framebuffer pixels, which is what mx/my
               already are. The main loop feeds them the same way. */
            g_mouseScrC = (float)mx; g_mouseScrR = (float)my;
        }
        while (SDL_PollEvent(&e)) {
            int dx, dy, act = DOPT_ACT_NONE;
            if (fs_handle_event(&e)) continue;
            if (g_optEnhanced) em_sound_event(&e, win);
            /* Both early exits clear the flag. Leaving it true would put the mission's
               own draw path into its dialog-open branch on the next boot. */
            if (e.type == SDL_QUIT) { g_optOpen = false; cur_unlock(); return 1; }
            opt_layout(dw, dh);
            /* A Key Bindings box waiting for a key takes this one, whatever it is. */
            if (e.type == SDL_KEYDOWN && g_optEnhanced && em_keys_capturing()) {
                em_keys_capture((int)e.key.keysym.sym, (int)e.key.keysym.scancode);
            } else if (e.type == SDL_KEYDOWN) {
                int k = 0;
                switch (e.key.keysym.sym) {
                case SDLK_ESCAPE: k = DOPT_KEY_ESC;   break;
                case SDLK_UP:     k = DOPT_KEY_UP;    break;
                case SDLK_DOWN:   k = DOPT_KEY_DOWN;  break;
                case SDLK_LEFT:   k = DOPT_KEY_LEFT;  break;
                case SDLK_RIGHT:  k = DOPT_KEY_RIGHT; break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER: k = DOPT_KEY_ENTER; break;
                default: break;
                }
                if (k) act = em_opt_key(&g_optState, k);
            } else if (e.type == SDL_MOUSEMOTION) {
                opt_to_dos(e.motion.x*dw/(winw?winw:1), e.motion.y*dh/(winh?winh:1), &dx, &dy);
                em_opt_motion(&g_optState, dx, dy);
            } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                opt_to_dos(e.button.x*dw/(winw?winw:1), e.button.y*dh/(winh?winh:1), &dx, &dy);
                act = em_opt_press(&g_optState, dx, dy);
            } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
                opt_to_dos(e.button.x*dw/(winw?winw:1), e.button.y*dh/(winh?winh:1), &dx, &dy);
                act = em_opt_release(&g_optState, dx, dy);
            } else if (e.type == SDL_MOUSEWHEEL) {
                /* THE WHEEL OVER A DIALOG LIST, and it is new here in the sense that it
                   has never worked at all: dopt_scroll shipped with the jukebox and no
                   loop ever routed an event into it, so the wheel did nothing over the
                   track list either. Positive delta scrolls DOWN, so the natural
                   direction is the negated wheel, which is the same expression the menu
                   shell's two lists use. */
                opt_scroll(-e.wheel.y);
            }
            /* OK on the Visuals page reports RESUME, which here means "close me". */
            if (act == DOPT_ACT_RESUME) done = 1;
            if (act == DOPT_ACT_EXIT)   { g_optOpen = false; cur_unlock(); return 1; }
        }
        if (done) break;
        title_screen_audio();   /* the menu theme plays on under the screen */

        cnc_screen_viewport(dw, dh);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        opt_draw(dw, dh, mx, my);
        /* Sized by the DIALOG, not by a sidebar: there is none on this screen, and the
           one sb_layout would measure changes arm once a mission has loaded the 640x480
           HUD pack, which outlives the mission that loaded it. opt_draw has just run
           opt_layout, so g_optScale is this frame's and not the last window size's. */
        draw_cursor_top(dw, dh, true, (float)g_optScale);   /* the ONE pointer, over the dialog */
        /* The shot comes off the BACK buffer, so it is taken before the swap and not
           after: after the swap that buffer's contents are undefined. game_draw's own
           note says the same thing for the tactical harness. Then straight out through
           the ordinary close path below, so the no-write-unless-moved rule is exercised
           rather than bypassed. */
        if (shot) {
            /* Hidden regression: actual Settings event loop, an inert Display tab.
               Repeated motion and release must not duplicate feedback or write CFG. */
            if (g_optEnhanced && fs_background_only() && SDL_getenv("OPENCNC3D_MENU_FEEDBACK_GATE")) {
                if (!feedback_queued) {
                    int x,y,w,h; if (!em_item_rect(-1,&x,&y,&w,&h)) return 1;
                    SDL_Event probe = {}; probe.type = SDL_MOUSEMOTION;
                    probe.motion.x = (x+w/2)*winw/dw; probe.motion.y = (y+h/2)*winh/dh;
                    SDL_PushEvent(&probe); SDL_PushEvent(&probe);
                    probe.type = SDL_MOUSEBUTTONDOWN; probe.button.button = SDL_BUTTON_LEFT;
                    SDL_PushEvent(&probe); probe.type = SDL_MOUSEBUTTONUP; SDL_PushEvent(&probe);
                    feedback_queued = true; continue;
                }
                if (g_ambHudPlays[0] != hover_before+1 || g_ambHudPlays[1] != click_before+1 ||
                    memcmp(&fxOnOpen,&g_fx,sizeof g_fx) != 0) {
                    fprintf(stderr,"ENMENU|settings-feedback|FAIL\n"); return 1;
                }
                fprintf(stderr,"ENMENU|settings-feedback|hover=1|click=1|release/duplicate-motion=0|CFG=unchanged\n");
            }
            if (*shot) game_grab_png(shot, dw, dh);
            break;                       /* "" means one frame and no file: see cnc_game.h */
        }
        picture_before_swap(win);
        SDL_GL_SwapWindow(win);
        SDL_Delay(TITLE_SCREEN_FRAME_MS);
    }
    g_optOpen = false;
    cur_unlock();
    SDL_ShowCursor(SDL_ENABLE);
    /* How much mix this screen fed while it was up, and the theme it leaves playing: a
       screen that starves the score reports audio_ms=0. */
    printf("VISUALS|close|audio_ms=%d|theme=%s|playing=%d\n",
           g_titleScreenAudioMs - audioMsOnOpen, g_au ? cnc_music_current(g_au) : "",
           g_au ? cnc_music_playing(g_au) : 0);
    fflush(stdout);
    /* Remember it, but ONLY IF SOMETHING MOVED. "Use my last saved config" needs closing
       this screen to save it, and that was the whole of the old behaviour: it wrote
       unconditionally. So merely OPENING the screen and closing it again minted a
       opencnc3d-fx.cfg holding the current dials, and from that moment the player was pinned
       to them -- every future change to the shipped defaults loaded and was immediately
       overwritten by their own accidental snapshot. the project owner had one, which is why the
       tuned picture could not have reached him through a new default either.
       FxState is int and float throughout with no padding, so memcmp is exact. */
    /* the game and sound settings, remembered the way the pause menu's are */
    opt_controls_sync();
    if (memcmp(&fxOnOpen, &g_fx, sizeof g_fx) != 0)
        fx_save(&g_fx, g_fxpSavePath);
        /* AND THE PER-FRAME SYNC IS TOLD. Without this its baseline is still the state
           this screen opened on, so it would write the same file again next frame. */
        opt_visuals_adopt();
    return 0;
}

/* THE MAIN MENU'S LOAD MISSION. The slot dialog in LOAD mode on the shell's window,
   over black, run the way game_visuals_open runs the Visuals page and for the same
   reason: there is one slot dialog in the program, and the menu borrows it rather than
   drawing a second one that could drift. Cancel closes it with -1; a chosen row closes
   it with the slot number, and the shell does the rest (it has the index too). */
int game_load_menu_open(SDL_Window* win, const char* dospack, const char* shot)
{
    int result = -1;
    if (!win) return -1;
    if (!g_dbPack) {
        char err[256];
        g_dbPack = db_pack_load(dospack && *dospack ? dospack : "dossidebar.pack",
                                err, sizeof err);
        if (!g_dbPack) {
            fprintf(stderr, "load: cannot draw the slot dialog without dossidebar.pack "
                            "(%s)\n", err);
            return -1;
        }
    }
    /* The rows first, then the page: dopt_open_slots asks for them as it opens. */
    dopt_bind_slots(&g_optState, opt_slot_rows);
    dopt_open_slots(&g_optState, g_dbPack, DOPT_SL_LOAD);
    g_optState.scenario = "";
    g_optState.version = "OpenCNC3D";
    printf("LOADMENU|open|rows=%d\n", g_optState.sl.nrows);
    fflush(stdout);
    g_optOnTitle = true; g_optEnhanced = game_enhanced_menu_enabled() != 0; em_reset(); g_optOpen = true;
    {
        /* Same pointer arrangement as the Visuals screen, same reasons. */
        cur_dialog_pointer("load");
    }
    for (;;) {
        int dw = 0, dh = 0, winw = 0, winh = 0;
        SDL_Event e;
        int mx = 0, my = 0, done = 0;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        SDL_GetWindowSize(win, &winw, &winh);
        {
            const float sx = winw > 0 ? (float)dw / (float)winw : 1.0f;
            const float sy = winh > 0 ? (float)dh / (float)winh : 1.0f;
            int wx = 0, wy = 0;
            SDL_GetMouseState(&wx, &wy);
            mx = (int)(wx * sx); my = (int)(wy * sy);
            g_mouseScrC = (float)mx; g_mouseScrR = (float)my;
        }
        while (SDL_PollEvent(&e)) {
            int dx, dy, act = DOPT_ACT_NONE;
            if (fs_handle_event(&e)) continue;
            if (g_optEnhanced) em_sound_event(&e, win);
            if (e.type == SDL_QUIT) { g_optOpen = false; cur_unlock(); return -2; }
            opt_layout(dw, dh);
            /* A Key Bindings box waiting for a key takes this one, whatever it is. */
            if (e.type == SDL_KEYDOWN && g_optEnhanced && em_keys_capturing()) {
                em_keys_capture((int)e.key.keysym.sym, (int)e.key.keysym.scancode);
            } else if (e.type == SDL_KEYDOWN) {
                int k = 0;
                switch (e.key.keysym.sym) {
                case SDLK_ESCAPE: k = DOPT_KEY_ESC;   break;
                case SDLK_UP:     k = DOPT_KEY_UP;    break;
                case SDLK_DOWN:   k = DOPT_KEY_DOWN;  break;
                case SDLK_LEFT:   k = DOPT_KEY_LEFT;  break;
                case SDLK_RIGHT:  k = DOPT_KEY_RIGHT; break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER: k = DOPT_KEY_ENTER; break;
                default: break;
                }
                if (k) act = em_opt_key(&g_optState, k);
            } else if (e.type == SDL_MOUSEMOTION) {
                opt_to_dos(e.motion.x*dw/(winw?winw:1), e.motion.y*dh/(winh?winh:1), &dx, &dy);
                em_opt_motion(&g_optState, dx, dy);
            } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                opt_to_dos(e.button.x*dw/(winw?winw:1), e.button.y*dh/(winh?winh:1), &dx, &dy);
                act = em_opt_press(&g_optState, dx, dy);
            } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
                opt_to_dos(e.button.x*dw/(winw?winw:1), e.button.y*dh/(winh?winh:1), &dx, &dy);
                act = em_opt_release(&g_optState, dx, dy);
            } else if (e.type == SDL_MOUSEWHEEL) {
                opt_scroll(-e.wheel.y);
            }
            if (act == DOPT_ACT_RESUME) { result = -1; done = 1; }   /* Cancel: close me */
            if (act == DOPT_ACT_LOAD)   { result = dopt_slot_pick(&g_optState); done = 1; }
            if (act == DOPT_ACT_EXIT)   { g_optOpen = false; cur_unlock(); return -2; }
        }
        if (done) break;
        title_screen_audio();
        cnc_screen_viewport(dw, dh);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        opt_draw(dw, dh, mx, my);
        draw_cursor_top(dw, dh, true, (float)g_optScale);
        if (shot) {
            if (*shot) game_grab_png(shot, dw, dh);
            break;
        }
        picture_before_swap(win);
        SDL_GL_SwapWindow(win);
        SDL_Delay(TITLE_SCREEN_FRAME_MS);
    }
    g_optOpen = false;
    cur_unlock();
    SDL_ShowCursor(SDL_ENABLE);
    printf("LOADMENU|close|slot=%d\n", result);
    fflush(stdout);
    return result;
}

/* A NOTICE ON THE SHELL'S WINDOW: a captioned box with a lone OK, over black, run the
   way game_load_menu_open runs the slot dialog and for the same reason. It exists so a
   refused mission start is SEEN: before it, a start that turned back left one line in
   the log and put the menu back untouched, which to a player is a button that does
   nothing. Returns 0 when the box was dismissed, -2 when the window was closed. `shot`
   works as it does for the slot dialog: non-NULL draws one frame, writes it when
   non-empty, and closes without waiting for a hand. */
int game_notice_open(SDL_Window* win, const char* dospack, const char* caption,
                     const char* text, const char* shot)
{
    int result = 0;
    if (!win) return -2;
    if (!g_dbPack) {
        char err[256];
        g_dbPack = db_pack_load(dospack && *dospack ? dospack : "dossidebar.pack",
                                err, sizeof err);
        if (!g_dbPack) {
            /* The one notice that cannot be drawn is the one about the very pack that
               draws notices; the log line is all there is then. */
            fprintf(stderr, "notice: cannot draw a box without dossidebar.pack (%s); "
                            "the notice was: %s\n", err, text ? text : "");
            return -2;
        }
    }
    dopt_open_notice(&g_optState, g_dbPack, caption, text);
    g_optState.scenario = "";
    g_optState.version = "OpenCNC3D";
    g_optOnTitle = true; g_optEnhanced = game_enhanced_menu_enabled() != 0; em_reset(); g_optOpen = true;
    {
        /* The box's rectangle in framebuffer pixels, so a picture of it can be measured
           inside the box rather than across a frame that is mostly black. That is the 1995
           dialog's rectangle only when the 1995 dialog draws it: the Enhanced kit draws its
           own panel at its own size and place, so the panel is laid out here the way
           opt_draw lays it out for every frame, and its rectangle is the one reported. */
        int dw = 0, dh = 0;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        opt_layout(dw, dh);
        int bx0 = g_optX0 + g_optState.rx * g_optScale;
        int by0 = g_optY0 + g_optState.ry * g_optScale;
        int bx1 = g_optX0 + (g_optState.rx + g_optState.rw) * g_optScale - 1;
        int by1 = g_optY0 + (g_optState.ry + g_optState.rh) * g_optScale - 1;
        if (g_optEnhanced && em_available()) {
            int ex = 0, ey = 0, ew = 0, eh = 0;
            em_title_mode(1);
            em_options(&g_optState);
            em_viewport(dw, dh);
            if (em_panel_rect(&ex, &ey, &ew, &eh)) {
                bx0 = ex; by0 = ey; bx1 = ex + ew - 1; by1 = ey + eh - 1;
            }
        }
        printf("NOTICE|open|caption=%s|lines=%d|rect=%d,%d,%d,%d|text=%s\n",
               caption ? caption : "", g_optState.brlines, bx0, by0, bx1, by1,
               text ? text : "");
        fflush(stdout);
    }
    {
        cur_dialog_pointer("notice");
    }
    for (;;) {
        int dw = 0, dh = 0, winw = 0, winh = 0;
        SDL_Event e;
        int mx = 0, my = 0, done = 0;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        SDL_GetWindowSize(win, &winw, &winh);
        {
            const float sx = winw > 0 ? (float)dw / (float)winw : 1.0f;
            const float sy = winh > 0 ? (float)dh / (float)winh : 1.0f;
            int wx = 0, wy = 0;
            SDL_GetMouseState(&wx, &wy);
            mx = (int)(wx * sx); my = (int)(wy * sy);
            g_mouseScrC = (float)mx; g_mouseScrR = (float)my;
        }
        while (SDL_PollEvent(&e)) {
            int dx, dy, act = DOPT_ACT_NONE;
            if (fs_handle_event(&e)) continue;
            if (g_optEnhanced) em_sound_event(&e, win);
            if (e.type == SDL_QUIT) { g_optOpen = false; cur_unlock(); return -2; }
            opt_layout(dw, dh);
            /* A Key Bindings box waiting for a key takes this one, whatever it is. */
            if (e.type == SDL_KEYDOWN && g_optEnhanced && em_keys_capturing()) {
                em_keys_capture((int)e.key.keysym.sym, (int)e.key.keysym.scancode);
            } else if (e.type == SDL_KEYDOWN) {
                int k = 0;
                switch (e.key.keysym.sym) {
                case SDLK_ESCAPE: k = DOPT_KEY_ESC;   break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER: k = DOPT_KEY_ENTER; break;
                default: break;
                }
                if (k) act = em_opt_key(&g_optState, k);
            } else if (e.type == SDL_MOUSEMOTION) {
                opt_to_dos(e.motion.x*dw/(winw?winw:1), e.motion.y*dh/(winh?winh:1), &dx, &dy);
                em_opt_motion(&g_optState, dx, dy);
            } else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) {
                opt_to_dos(e.button.x*dw/(winw?winw:1), e.button.y*dh/(winh?winh:1), &dx, &dy);
                act = em_opt_press(&g_optState, dx, dy);
            } else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) {
                opt_to_dos(e.button.x*dw/(winw?winw:1), e.button.y*dh/(winh?winh:1), &dx, &dy);
                act = em_opt_release(&g_optState, dx, dy);
            }
            if (act == DOPT_ACT_RESUME) { result = 0; done = 1; }
            if (act == DOPT_ACT_EXIT)   { g_optOpen = false; cur_unlock(); return -2; }
        }
        if (done) break;
        title_screen_audio();
        cnc_screen_viewport(dw, dh);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        opt_draw(dw, dh, mx, my);
        draw_cursor_top(dw, dh, true, (float)g_optScale);
        if (shot) {
            if (*shot) game_grab_png(shot, dw, dh);
            break;
        }
        picture_before_swap(win);
        SDL_GL_SwapWindow(win);
        SDL_Delay(TITLE_SCREEN_FRAME_MS);
    }
    g_optOpen = false;
    cur_unlock();
    SDL_ShowCursor(SDL_ENABLE);
    printf("NOTICE|close\n");
    fflush(stdout);
    return result;
}

void game_draw(SDL_Window* win)
{
    int dw = 0, dh = 0;
    SDL_GL_GetDrawableSize(win, &dw, &dh);
    draw_frame(dw, dh);
}

int game_grab_png(const char* path, int w, int h)
{
    return grab_and_write(path, w, h) ? 1 : 0;
}

/* IS SOMETHING OTHER THAN A HAND DRIVING THIS RUN? Every automated entry point the two
   binaries have, gathered in one place, because a run that reaches the live loop with
   none of these set is a player. IF ANOTHER ONE IS EVER ADDED, ADD IT HERE.

   IT DECIDES THREE THINGS, and that is the point of there being one of it:
     - the pointer cage never closes on an automated run;
     - the WINDOW is hidden, so nothing steals focus from whoever is working;
     - the mixer is SILENT, unless --audiowav asked for a recording.

   A TEST RUN MUST NOT TAKE THE SCREEN OR THE SPEAKERS. It is not a player, nobody asked
   to watch it, and a suite of two hundred of them makes the desk unusable. That had to be
   asked for twice, because the first fix covered --script alone while the three decisions
   above lived in three separate lists across two files: --run, --autoesc and --playticks
   opened a visible window and played music, --picktest opened one, and in the shell
   --flowtest, --lobbyplay and --lobbyshot all did. There is one list now. ADDING AN ENTRY
   POINT ANYWHERE ELSE AND NOT HERE IS THE BUG.

   --showwindow is the escape for watching an automated run on purpose, and it applies to
   every mode rather than only to --script.
     shot, script, hidden, picktest, posetest   the renderer's own headless modes
     forcewin_ticks                             the shell's campaign-flow driver
     playticks                                  the shell's harness and lobby drivers
     run, autoesc, autoabort, autoplay          the renderer's own timed drivers
   --run earns its place: it is a harness bound and not a player, which is what the note
   at the foot of the live loop says where it cuts a mission short. */
bool confine_automated(const GameOpts* o)
{
    return o->shot != NULL || o->script != NULL || o->hidden != 0
        || o->picktest != 0 || o->posetest != NULL || o->forcewin_ticks > 0
        || g_playTicks > 0 || g_run_seconds > 0.0
        || g_autoesc > 0.0 || g_autoabort > 0.0 || g_autoplay
        /* THE SECOND HALF OF THE LIST, folded in. It used to live in a
           separate expression beside audio_boot, and the two drifted exactly the way the
           comment above predicted they would: the audio copy knew about --edgeplay and
           the seven self-tests, and this one knew about --run, --autoesc, --autoabort
           and --playticks, so each governed a different set and neither governed all of
           it. One list now, and it decides all three things. */
        || g_edgePlay || g_scripttest || g_uitest || g_elevtest
        /* `g_turTest >= 0`, NOT `g_turTest`. It is an ANGLE and its "not asked for" value
           is -1, which is true. The audio list this was folded in from carried the bare
           form, so `automated` there was true on EVERY run and the whole of cnc_eyes was
           silent by accident rather than by rule -- which is also why the gaps in that
           list (--run, --autoesc, --playticks) never showed up as noise. G117 is what
           caught it: the confine self-test's last pass sets no flag at all and requires
           the answer false, and it cannot be false while a default of -1 is being read as
           a request. A flag whose idle value is not zero has to say so at every use. */
        || g_painttest || g_undotest || g_turTest >= 0;
    /* g_confineTest IS DELIBERATELY NOT IN THAT LIST, and it is not an oversight.
       --confinetest walks the decision table and returns BEFORE SDL_Init, so it opens no
       window and no device and there is nothing for this predicate to suppress. Putting
       it in defeats the self-test's own negative case: the last pass sets no flag at all
       and requires the answer false, which is what makes the eleven passes before it mean
       anything, and it cannot be false while the flag that is running the test is itself
       in the list. It was in here for one suite run and G117 caught it, which is the
       self-test doing exactly the job it was written for. */
}

/* THE DECISION. It takes its eight facts as ARGUMENTS rather than reading them, and that
   is the whole reason the table can be walked with no window, no display and no pointer
   anywhere near it. */
bool confine_wanted(bool asked, bool automated, int displays, bool fullscreen,
                           bool focus, bool mousefocus, bool editing, bool dialog)
{
    if (!asked)                return false;
    if (automated)             return false;
    if (displays < 2)          return false;
    if (!fullscreen)           return false;
    if (!focus || !mousefocus) return false;
    /* The editor already owns the pointer: its right-drag free-look enters relative mouse
       mode, which is a grab of its own, and two of those on one window is nobody's
       design. A playtest launched from the editor counts as the editor here, because the
       game is drawn into a sub-rectangle and the window edges are not its edges. */
    if (editing)               return false;
    /* The pause dialog is one of the three keyboard ways out, so it must not be locked
       inside the cage it exists to open. */
    if (dialog)                return false;
    return true;
}

GAME_SPLIT_NOINLINE void game_loop_edgeplay(SDL_Window* const win, bool& running,
        int& frame_count, bool& mdrag, int& mouseC, int& mouseR, bool& edgeArmed, int& dw, int& dh,
        int& winw, int& winh, const float& mscaleX, const float& mscaleY, int& ptContained)
{
        /* --edgeplay: THE EDGE GESTURE, MEASURED WHERE THE PLAYER MAKES IT.
           This exists because the scripted `edge` and `edgeat` verbs cannot see the fault
           they were written to catch. They call edge_scroll_allowed and edge_scroll with
           a pixel the gate hands them, so they skip the whole chain between a hand and
           those two functions: the SDL motion event, mscaleX, mouseC, the window leave
           that resets it to -1, edgeArmed, mdrag, the editor test, and keyboard focus.
           A one line sabotage that stopped the game seeing the pointer in its own
           right-hand strip left every number the script gate prints byte identical, and
           it stayed green over a build whose right edge was dead.

           So this drives the REAL OS POINTER with SDL_WarpMouseGlobal, through the live
           handler, and reads nothing but g_camX afterwards. It never calls edge_scroll or
           edge_scroll_allowed to decide an arm; it only prints what they would say, so a
           red arm can name the refusal instead of just reporting a still camera.

           Four things it insists on, each of them learned by being bitten:
             A VISIBLE WINDOW THAT HAS BEEN RAISED AND FOCUSED. The guard reads
             SDL_WINDOW_INPUT_FOCUS and a hidden window never has it, so a run launched
             from a background shell reports a still camera for a reason that is not the
             bug. Focus is asserted separately and fails with its own message.
             DESKTOP EITHER SIDE OF THE WINDOW. The arm that matters pushes the pointer
             PAST the window, which is impossible if the window is flush with the screen.
             The window is moved to the middle of its display first and the room is
             measured and reported.
             A CAMERA PARKED BEFORE EVERY PROBE, because the map clamp will happily hold
             a camera still and look exactly like a dead edge.
             A FLOOR, NEVER A DISTANCE. The live pan is EDGE_SPEED times a real frame
             time, so the same probe lands a different number every run. */
        if (g_edgePlay) {
            const int EP_LEN = 42, EP_N = 10;
            static int   ep_plate = -1, ep_plateEnd = -1;
            static int   ep_roomL = 0, ep_roomR = 0, ep_push = 0;
            static int   ep_stop = 0, ep_base = -1, ep_held = 0;
            static float ep_x0 = 0.0f, ep_x1 = 0.0f;
            static int   ep_reach = -1, ep_lost = 0, ep_wasFocused = 1;
            static int   ep_try = 0, ep_lastP = -1, ep_slip = 0;
            /* TAKE KEYBOARD FOCUS FIRST AND PROVE IT, then start. A run launched from a
               shell that is itself frontmost opens behind, the guard reads
               SDL_WINDOW_INPUT_FOCUS, and every probe reports a still camera for a reason
               that has nothing to do with the edge. Asking once is not enough either: the
               window is not always mapped yet on the frame the requirement goes out. So it is
               asked every frame until the flag has been set for ten frames running, and
               if it never is the run says exactly that and fails on it. */
            if (!ep_stop && ep_base < 0) {
                const bool hf0 = (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
                if (hf0) ep_held++;
                else {
                    ep_held = 0;
                    SDL_RaiseWindow(win);
                    SDL_SetWindowInputFocus(win);
                }
                if (frame_count > 900) {
                    fprintf(stderr, "EDGEPLAY|FAIL|focus|the window never took keyboard "
                                    "focus, so nothing below would have been measuring "
                                    "the edge\n");
                    g_edgePlayFails++;
                    ep_stop = 1;
                    running = false;
                } else if (ep_held >= 10) {
                    if (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) {
                        fprintf(stderr, "EDGEPLAY|FAIL|setup|needs a windowed window with "
                                        "desktop either side of it; this one is "
                                        "fullscreen\n");
                        g_edgePlayFails++;
                        ep_stop = 1;
                        running = false;
                    } else {
                        SDL_Rect b;
                        int wx = 0, wy = 0;
                        if (SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(win), &b) != 0) {
                            b.x = 0; b.y = 0; b.w = winw; b.h = winh;
                        }
                        SDL_SetWindowPosition(win, b.x + (b.w - winw) / 2,
                                                   b.y + (b.h - winh) / 2);
                        SDL_GetWindowPosition(win, &wx, &wy);
                        ep_roomL = wx - b.x;
                        ep_roomR = (b.x + b.w) - (wx + winw);
                        ep_push  = ep_roomL < ep_roomR ? ep_roomL : ep_roomR;
                        if (ep_push > 300) ep_push = 300;
                        ep_push -= 8;
                        /* WHERE THE WINDOW PINNED PLATE IS, found by asking rather than
                           by hardcoding a row: the 640x480 HUD has one and the DOS bar
                           has none, and the arms below have to mean something on both. */
                        ep_plate = ep_plateEnd = -1;
                        for (int y = 0; y < dh; y++)
                            if (sb_chrome_hit((float)(dw - 1), (float)y, dw, dh) != SBH_NONE) {
                                if (ep_plate < 0) ep_plate = y;
                                ep_plateEnd = y;
                            }
                        fprintf(stderr,
                            "EDGEPLAY|geom|winpts=%dx%d|drawable=%dx%d|mscaleX=%.4f"
                            "|mscaleY=%.4f|EDGE_PT=%d|edge_px=%d|strip_pts=%.2f"
                            "|tacright=%.1f|hudnew=%d|plate_rows=%d..%d|roomL=%d|roomR=%d"
                            "|push=%d|focus_after=%d frame(s)\n",
                            winw, winh, dw, dh, mscaleX, mscaleY, EDGE_PT, edge_px(),
                            mscaleX > 0.0f ? (float)edge_px() / mscaleX : (float)edge_px(),
                            sb_tactical_right(dw, dh), sb_hud_is_new() ? 1 : 0,
                            ep_plate, ep_plateEnd, ep_roomL, ep_roomR, ep_push,
                            frame_count);
                        /* THE UNIT ARM. The strip has to be the same number of POINTS on
                           every display, which is the whole of what a backing scale can
                           get wrong. */
                        edgeplay_check("the strip is EDGE_PT window points wide at this "
                                       "backing scale",
                            mscaleX > 0.0f &&
                            fabsf((float)edge_px() / mscaleX - (float)EDGE_PT) < 0.75f);
                        edgeplay_check("there is desktop on both sides of the window to "
                                       "push into", ep_push >= 40);
                        /* EVERY REFUSAL ALSO ENDS THE RUN. A driver that gives up on its
                           setup and then plays on forever is a hung gate, and a hung gate
                           is worse than a red one. */
                        if (ep_push < 40) { ep_stop = 1; running = false; }
                        else                ep_base = frame_count + 4;
                    }
                }
            }
            /* Focus can be taken away mid run by anything on the desktop. Ask for it back
               rather than reporting nine dead edges; the arm at each probe still reports
               whether the game actually had it when the camera was read. */
            if (!ep_stop && ep_base >= 0) {
                const bool hfNow = (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
                if (!hfNow) {
                    if (ep_wasFocused) ep_lost++;
                    SDL_RaiseWindow(win);
                    SDL_SetWindowInputFocus(win);
                }
                ep_wasFocused = hfNow;
            }
            if (ep_base >= 0 && frame_count >= ep_base && !ep_stop) {
                const int p   = (frame_count - ep_base) / EP_LEN;
                const int sub = (frame_count - ep_base) % EP_LEN;
                if (p >= EP_N) {
                    running = false;
                } else {
                    int wx = 0, wy = 0;
                    SDL_GetWindowPosition(win, &wx, &wy);
                    /* Every target is worked out from the LIVE geometry. A gate that
                       picks its own literal drifts off the thing it meant to measure the
                       moment the window size or the bar width changes. */
                    const int tacPts = (int)(sb_tactical_right(dw, dh) /
                                             (mscaleX > 0.0f ? mscaleX : 1.0f));
                    /* THE BOTTOM ROW OF THE PLATE, not its top. The plate band starts at
                       row 0 on both HUDs at every size measured, so its first row is also
                       inside the TOP scroll strip, and a push there is a diagonal whose
                       east component is only 0.707 of a straight one. That is correct
                       behaviour and a rotten thing to hang a floor on: at a 2x backing it
                       measured 0.997 against a floor of 1.0. The plate's last row is the
                       same control and clear of the top strip. */
                    const int plPts  = ep_plateEnd >= 0
                                     ? (int)((float)ep_plateEnd / (mscaleY > 0.0f ? mscaleY : 1.0f))
                                     : winh / 4;
                    const int midY   = winh / 2;
                    /* want: 1 east, -1 west, 0 nothing may move */
                    static const char* EP_NAME[10] = {
                        "map-side strip, two points inside the tactical view's right edge (must NOT scroll: only the screen edge does)",
                        "the window's own last column",
                        "PUSHED PAST the window's right edge: the reported gesture",
                        "the window-pinned plate at the top of the last column, hovered",
                        "PUSHED PAST the window at that plate's own height",
                        "the innermost POINT of the window strip, EDGE_PT points in",
                        "the middle of the sidebar, between the two strips",
                        "one point further in than the strip is meant to reach",
                        "the window's own first column",
                        "PUSHED PAST the window's left edge"
                    };
                    /* PROBE 0 MUST NOT MOVE, AND UNTIL 1 SEP 2026 IT HAD TO. It sits
                       two points inside the TACTICAL view's right edge, which is the
                       sidebar's left edge, and that used to be a second east strip. It
                       was removed after play testing v0.6.5: with it live, moving the pointer
                       off the map and onto the sidebar to press a button dragged the map
                       east on the way in. The expectation is conditional rather than a
                       flat 0 because it stops being the map the moment there is no bar:
                       under --nosidebar sb_tactical_right returns the window width, this
                       target lands in the window's own strip, and it must scroll there
                       like any other screen edge. No configuration of this gate runs
                       --nosidebar today, so writing the flat 0 would pass; it is written
                       this way so it stays true if one ever does. */
                    const int want = (p == 0) ? (tacPts < winw ? 0 : 1)
                                   : (p == 1) ? 1 : (p == 2) ? 1
                                   : (p == 3) ? (ep_plate >= 0 ? 0 : 1)
                                   : (p == 4) ? 1 : (p == 5) ? 1 : (p == 6) ? 0
                                   : (p == 7) ? 0 : (p == 8) ? -1 : -1;
                    const int tgtY = (p == 3 || p == 4) ? plPts : midY;
                    int tgtX = winw / 2;
                    switch (p) {
                    case 0: tgtX = tacPts - 2;                 break;
                    case 1: tgtX = winw - 1;                   break;
                    case 2: tgtX = winw - 1 + ep_push;         break;
                    case 3: tgtX = winw - 1;                   break;
                    case 4: tgtX = winw - 1 + ep_push;         break;
                    /* 5 and 7 are the pair that pins the strip's WIDTH IN POINTS. One
                       point inside it must scroll and one point outside it must not, and
                       both are counted in points from the window's own edge, so the pair
                       goes red the moment the width stops being twelve points of hand
                       travel. On a 2x display the old drawable-pixel strip put arm 5
                       twelve pixels outside itself. */
                    case 5: tgtX = winw - EDGE_PT;             break;
                    case 6: tgtX = (tacPts + winw) / 2;        break;
                    case 7: tgtX = winw - 1 - EDGE_PT;         break;
                    case 8: tgtX = 0;                          break;
                    case 9: tgtX = -ep_push;                   break;
                    }
                    if (sub == 0) {
                        g_camX = 45.0f; g_camZ = 38.0f;
                        clamp_camera(dw, dh);
                        ep_x0 = g_camX;
                        ep_reach = -1;
                        ep_lost = 0;
                        ep_slip = 0;
                        if (p != ep_lastP) { ep_try = 0; ep_lastP = p; }
                        else                 ep_try++;
                        SDL_WarpMouseGlobal(wx + winw / 2, wy + midY);
                    }
                    if (sub >= 2 && sub < 38) {
                        /* THE POINTER TRAVELS, it is not teleported: twenty steps from the
                           middle of the map to the target, because a fling has to be able
                           to overshoot the strip for the overshoot to be under test. Then
                           it is HELD there, re-asserted every frame to the last step. That
                           is not belt and braces. The platform suppresses the pointing
                           device for a moment after a warp and then snaps the cursor back
                           to wherever the device itself believes it is, so a cursor parked
                           once does not stay parked on a desk with a live mouse on it, and
                           a probe that reads a wandered pointer measures nothing. Holding
                           at the edge is also exactly what the hand being reproduced
                           does. */
                        const int k = (sub - 2) < 20 ? (sub - 2) : 19;
                        const int x0 = winw / 2, y0 = midY;
                        SDL_WarpMouseGlobal(wx + x0 + (tgtX - x0) * (k + 1) / 20,
                                            wy + y0 + (tgtY - y0) * (k + 1) / 20);
                    }
                    /* WHERE THE POINTER IS, ASKED ON EVERY MEASURED FRAME and not only
                       on the frame the camera is read. A negative arm is the one that
                       cannot survive a single stray frame: let the desk's own mouse carry
                       the pointer out of the window for two frames in the middle of the
                       hold and the push rule quite correctly pans east, the warp puts it
                       back, and the probe reports a pointer exactly where it was put and
                       a camera that moved for no reason anyone can see. Any slip at all
                       sends the probe round again. */
                    if (sub >= 24) {
                        if (mouseC > ep_reach) ep_reach = mouseC;
                        {
                            int hgx = 0, hgy = 0, hwx = 0, hwy = 0;
                            SDL_GetGlobalMouseState(&hgx, &hgy);
                            SDL_GetWindowPosition(win, &hwx, &hwy);
                            const int hrx = hgx - hwx, hry = hgy - hwy;
                            const bool hout = (tgtX < 0 || tgtX >= winw);
                            const bool hok = hout
                                ? ((tgtX < 0 ? hrx < 0 : hrx >= winw) &&
                                   hry >= 0 && hry < winh)
                                : (mouseC == (int)((float)tgtX * mscaleX) &&
                                   mouseR == (int)((float)tgtY * mscaleY));
                            if (!hok) ep_slip++;
                        }
                    }
                    if (sub == 24) {
                        /* THE HOLD IS WHAT IS MEASURED, not the journey. The pointer
                           crosses the map-side strip on its way to anywhere further
                           right, so a probe measured from the park reads that crossing as
                           a scroll and a negative arm can never be zero. The reference is
                           taken once the pointer has arrived and stopped; the travel is
                           reported beside it so nothing is hidden. Also the frame the
                           last warp has certainly been polled on, which is when the
                           column the game is holding can be read back. The column
                           itself is sampled across the whole hold rather than on one
                           frame, because a pointer parked on the window's very last point
                           can be nudged one point outside it and back by nothing more
                           than a hand resting on the desk. */
                        ep_x1 = g_camX;
                    }
                    if (sub == 38) {
                        int gx = 0, gy = 0;
                        SDL_GetGlobalMouseState(&gx, &gy);
                        int pc = mouseC, pr = mouseR;
                        const bool pushed = !ptContained &&
                            edge_push_from_outside(win, dw, dh, mscaleY, &pc, &pr);
                        const bool hf = (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
                        const float dx = g_camX - ep_x1;
                        /* DID THE POINTER GO WHERE IT WAS PUT. Each half asks the question
                           its own probe rests on: an inside probe rests on the column the
                           GAME ended up holding, an outside one on the pointer being past
                           the window on the expected side and still level with it, which
                           is the whole of what edge_push_from_outside reads. */
                        const int  relx = gx - wx, rely = gy - wy;
                        const bool outside = (tgtX < 0 || tgtX >= winw);
                        const bool placed = ep_slip == 0 && (outside
                            ? ((tgtX < 0 ? relx < 0 : relx >= winw) &&
                               rely >= 0 && rely < winh)
                            : (mouseC == (int)((float)tgtX * mscaleX) &&
                               mouseR == (int)((float)tgtY * mscaleY)));
                        fprintf(stderr,
                            "EDGEPLAY|probe|%d|%s|target=%d,%d|global=%d,%d|winrel=%d,%d"
                            "|mouse=%d,%d|edge=%d,%d|pushed=%d|focus=%d|armed=%d|mdrag=%d"
                            "|edit=%d|fxp=%d|chrome=%d|overpanel=%d|allowed=%d"
                            "|cam=%.3f->%.3f->%.3f|travel=%+.3f|dx=%+.3f|want=%d"
                            "|focuslost=%d|placed=%d|slip=%d|try=%d\n",
                            p, EP_NAME[p], tgtX, tgtY, gx, gy, gx - wx, gy - wy,
                            mouseC, mouseR, pc, pr, pushed ? 1 : 0, hf ? 1 : 0,
                            edgeArmed ? 1 : 0, mdrag ? 1 : 0, g_editOn ? 1 : 0,
                            fxp_over_panel((float)pc, dh) ? 1 : 0,
                            (int)sb_chrome_hit((float)pc, (float)pr, dw, dh),
                            sb_over_panel((float)pc, (float)pr, dw, dh) ? 1 : 0,
                            edge_scroll_allowed(pc, pr, dw, dh) ? 1 : 0,
                            (double)ep_x0, (double)ep_x1, (double)g_camX,
                            (double)(ep_x1 - ep_x0), dx, want, ep_lost,
                            placed ? 1 : 0, ep_slip, ep_try);

                        if ((ep_lost > 0 || !placed) && ep_try < 3) {
                            /* SOMETHING ON THE DESK INTERFERED, so this probe measured the
                               interference and not the edge. Run it again rather than
                               reporting a colour it did not earn. Three goes, then the
                               arms are asserted anyway and the numbers above say what
                               went wrong. */
                            fprintf(stderr, "EDGEPLAY|retry|%d|try=%d|focuslost=%d"
                                            "|slip=%d\n", p, ep_try, ep_lost, ep_slip);
                            ep_base = frame_count + 2 - p * EP_LEN;
                        } else {
                            edgeplay_check("the pointer is where this probe put it", placed);
                            edgeplay_check("the window still holds keyboard focus", hf);
                            if (want > 0)      edgeplay_check(EP_NAME[p], dx >  1.0f);
                            else if (want < 0) edgeplay_check(EP_NAME[p], dx < -1.0f);
                            else               edgeplay_check(EP_NAME[p], fabsf(dx) < 0.001f);
                            /* REACHABILITY, reported as a NUMBER rather than only as a
                               missing scroll. The pointer was put on the window's last point:
                               whatever column the game ended up holding has to be inside the
                               east strip. At a 2x backing it cannot be the framebuffer's very
                               last column, because a window point becomes two pixels and the
                               last column is odd, so the gap is printed and the arm asks the
                               question that actually matters. */
                            if (p == 1) {
                                fprintf(stderr, "EDGEPLAY|reach|held=%d|last=%d|gap=%d"
                                                "|strip_starts=%d\n",
                                        ep_reach, dw - 1, dw - 1 - ep_reach, dw - edge_px());
                                edgeplay_check("the window's last point lands inside the east "
                                               "strip", ep_reach >= dw - edge_px() &&
                                                        ep_reach < dw);
                            }
                        }
                    }
                }
            }
        }
}

GAME_SPLIT_NOINLINE void game_loop_autoplay(int& frame_count, int& autoplay_step,
        float& ap_unitC, float& ap_unitR, float& ap_destC, float& ap_destR, float& ap_b0C,
        float& ap_b0R, float& ap_b1C, float& ap_b1R, int& ap_unitId, int& ap_destX, int& ap_destY,
        int& dw, int& dh, const float& mscaleX, const float& mscaleY)
{
        /* --autoplay: push REAL SDL mouse events into SDL's own queue on a timer, so the
           press/drag/release state machine in the handler below is exercised with nobody
           at the mouse. Nothing is special-cased: these events are indistinguishable from
           a hand's, and the coordinates are in window points, which is what SDL reports.
           This is the only way to prove the interactive path headlessly; the script verbs
           call ui_* directly and therefore skip exactly this code. */
        if (g_autoplay && autoplay_step < AP_STEPS) {
            /* Stepped by FRAME, not by wall clock, and at most one step per frame.
               A clock-driven version was flaky here for a reason worth writing down: on a
               slow frame two or three steps fired together, so a press, its drag motions
               and its release were pushed into the queue as one burst, and an assertion
               made between two of them read state from before the burst. Frames are the
               only clock that cannot do that. AP_EVERY frames is about 0.2s at 60 fps,
               which also gives the 15 Hz sim a tick or two between an act and its check.
               AND TWO ENGINE TICKS SINCE THE LAST STEP, because "12 frames is 0.2s" holds
               only at 60 fps. With vertical sync off a hidden window runs hundreds of
               frames a second, 12 of them pass inside one engine tick, and a check made
               that soon reads the selection from before the engine took the order: the
               move went out and the NavCom check still failed. Still one step per frame. */
            const int AP_EVERY = 12;
            static int ap_lastTick = -1000;
            if (frame_count >= 24 && (frame_count % AP_EVERY) == 0 && g_simTicks - ap_lastTick >= 2) {
                ap_lastTick = g_simTicks;
                const int s = autoplay_step++;
                /* The pixels are computed ONCE, at the first step, and cached. Recomputing
                   them per step looks tidier and is wrong: the synthetic pointer parks at
                   the band corner, edge_scroll then pans the camera every frame, and the
                   release lands on different ground than the press. That bug is exactly
                   why the old autoplay's "band select" was quietly a single click. */
                if (s == 0) {
                    /* Scroll to the Nod staging area first, the way a player would.
                       Everything below is written in WORLD cells, and how many cells fit
                       on screen is a property of the camera: the N64 camera shows about
                       19 by 18 of them where the old orthographic overview showed the
                       whole mission at once, so a plan that happened to be on screen
                       under one camera is off screen under the other. Centring here is
                       what makes the same plan exercise both. Under the old camera at
                       its auto-fit zoom the whole map already fits, so the clamp puts
                       the camera straight back in the middle and nothing changes. */
                    g_camX = 53.5f; g_camZ = 20.0f;
                    clamp_camera(dw, dh);
                    const int oi = find_object("BGGY", 0);
                    if (oi >= 0) {
                        const ScreenPoly sp = object_screen_poly(g_objects[oi], dw, dh, false);
                        poly_centre(sp, &ap_unitC, &ap_unitR);
                        ap_unitId = g_objects[oi].id;
                    }
                    /* Band corners around the Nod staging area, padded, and kept clear of
                       the screen edges so the pointer cannot trigger edge scrolling. */
                    float b0c, b0r, b1c, b1r;
                    world_to_screen(49.0f, terrain_y(49.0f, 14.0f), 14.0f, dw, dh, &b0c, &b0r);
                    world_to_screen(58.0f, terrain_y(58.0f, 19.0f), 19.0f, dw, dh, &b1c, &b1r);
                    if (b1c < b0c) { const float q = b0c; b0c = b1c; b1c = q; }
                    if (b1r < b0r) { const float q = b0r; b0r = b1r; b1r = q; }
                    ap_b0C = b0c - 30.0f; ap_b0R = b0r - 30.0f;
                    ap_b1C = b1c + 30.0f; ap_b1R = b1r + 30.0f;
                    const float lo = (float)edge_px() + 4.0f;
                    if (ap_b0C < lo) ap_b0C = lo;
                    if (ap_b0R < lo) ap_b0R = lo;
                    if (ap_b1C > (float)dw - lo) ap_b1C = (float)dw - lo;
                    if (ap_b1R > (float)dh - lo) ap_b1R = (float)dh - lo;
                    fprintf(stderr,
                            "AUTOPLAY|plan|unit BGGY id=%d at %.0f,%.0f|dest cell %d,%d at "
                            "%.0f,%.0f|band %.0f,%.0f..%.0f,%.0f\n",
                            ap_unitId, ap_unitC, ap_unitR, ap_destX, ap_destY,
                            ap_destC, ap_destR, ap_b0C, ap_b0R, ap_b1C, ap_b1R);
                }
                if (s == 4) {
                    /* Somewhere the buggy can actually drive to. Ask the engine rather
                       than picking a pretty cell: the old autoplay aimed at 50,30, which
                       holds a tree, so the engine correctly answered ACTION_NONE, the
                       "move order" moved nothing, and nothing said so.
                       This has to happen HERE and not at step 0, because the probe asks
                       Best_Object_Action what THE CURRENT SELECTION would do at that spot,
                       and at step 0 nothing is selected yet. */
                    static const int cand[24][2] = {
                        {57,26},{56,26},{57,25},{55,26},{56,25},{57,24},
                        {55,25},{54,26},{56,24},{54,25},{53,26},{55,24},
                        {52,26},{53,25},{54,24},{52,25},{51,26},{53,24},
                        {57,27},{56,27},{55,27},{54,27},{53,27},{52,27}};
                    ap_destX = ap_destY = -1;
                    const float rightEdge = sb_panel_x(dw) - 20.0f;
                    for (int k = 0; k < 24 && ap_destX < 0; k++) {
                        float cc, rr;
                        world_to_screen((float)cand[k][0] + 0.5f,
                                        terrain_y((float)cand[k][0] + 0.5f,
                                                  (float)cand[k][1] + 0.5f),
                                        (float)cand[k][1] + 0.5f, dw, dh, &cc, &rr);
                        if (cc < 40.0f || cc > rightEdge ||
                            rr < 40.0f || rr > (float)dh - 40.0f) continue;
                        int epx, epy;
                        if (!engine_pixels_for_cell(cand[k][0], cand[k][1], &epx, &epy)) continue;
                        if (BrainProbe && BrainProbe(epx, epy) != 1) continue;   /* 1 = ACTION_MOVE */
                        ap_destX = cand[k][0]; ap_destY = cand[k][1];
                        ap_destC = cc; ap_destR = rr;
                    }
                    fprintf(stderr, "AUTOPLAY|plan|dest cell %d,%d at %.0f,%.0f\n",
                            ap_destX, ap_destY, ap_destC, ap_destR);
                    autoplay_check("the engine offers a move somewhere south east",
                                   ap_destX >= 0);
                }
                switch (s) {
                case 0:  push_motion(ap_unitC, ap_unitR, mscaleX, mscaleY); break;
                case 1:  push_button(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT,
                                     ap_unitC, ap_unitR, mscaleX, mscaleY); break;
                case 2:  push_button(SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT,
                                     ap_unitC, ap_unitR, mscaleX, mscaleY);
                         fprintf(stderr, "AUTOPLAY|act|single left click on the buggy\n"); break;
                case 3:  autoplay_check("left click selects exactly that buggy",
                                        g_selCount == 1 &&
                                        g_selected.size() == 1 &&
                                        g_selected[0] == (int)K_UNIT * 100000 + ap_unitId); break;
                case 4:  push_motion(ap_destC, ap_destR, mscaleX, mscaleY); break;
                /* The order is a LEFT click now (the project owner, 21 Aug 2026), and unlike the
                   old right-button order it fires on RELEASE, so this step has to push
                   both halves. They are queued together and drained in the same frame;
                   with no motion between them the press cannot become a band, so the
                   release arrives as a click. */
                case 5:  push_button(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT,
                                     ap_destC, ap_destR, mscaleX, mscaleY);
                         push_button(SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT,
                                     ap_destC, ap_destR, mscaleX, mscaleY);
                         fprintf(stderr, "AUTOPLAY|act|left click (order) on cell %d,%d\n",
                                 ap_destX, ap_destY); break;
                case 6:  autoplay_check("left click on bare ground gives the selection a "
                                        "NavCom and KEEPS it selected",
                                        g_selCount == 1 &&
                                        g_selNav == ap_destY * g_brainStride + ap_destX); break;
                case 7:  push_motion(ap_b0C, ap_b0R, mscaleX, mscaleY); break;
                case 8:  push_button(SDL_MOUSEBUTTONDOWN, SDL_BUTTON_LEFT,
                                     ap_b0C, ap_b0R, mscaleX, mscaleY); break;
                case 9:  push_motion((ap_b0C + ap_b1C) * 0.5f, (ap_b0R + ap_b1R) * 0.5f,
                                     mscaleX, mscaleY); break;
                case 10: {
                         push_motion(ap_b1C, ap_b1R, mscaleX, mscaleY);
                         autoplay_check("dragging raises the band rectangle", g_bandOn);
                         /* The 3D box has to sit on the drag, not near it. Under
                            --fullscreen the drawable is the display and o->w/o->h is
                            whatever was asked for, which is the one configuration that
                            can tell a live viewport from a stale one. */
                         const float be = band_roundtrip_error(dw, dh);
                         fprintf(stderr, "AUTOPLAY|band|roundtrip=%.2f px|surface %dx%d\n",
                                 be, dw, dh);
                         autoplay_check("the band's 3D box lands on the drag rectangle",
                                        be < 3.0f);
                         } break;
                case 11: push_button(SDL_MOUSEBUTTONUP, SDL_BUTTON_LEFT,
                                     ap_b1C, ap_b1R, mscaleX, mscaleY);
                         fprintf(stderr, "AUTOPLAY|act|left DRAG released\n"); break;
                case 12: autoplay_check("the drag selected the whole Nod force",
                                        g_selCount >= 5); break;
                /* S IS THE STOP KEY AND X IS NO LONGER AN ALIAS FOR IT. Both were
                   bound to stop while scatter had no key at all; X is 1995's scatter
                   and now calls it, so a plan that presses X to stop would assert the
                   wrong verb and pass only for as long as the two stayed conflated. */
                case 13: { SDL_Event k; memset(&k, 0, sizeof(k));
                           k.type = SDL_KEYDOWN; k.key.state = SDL_PRESSED;
                           k.key.keysym.sym = SDLK_s; k.key.keysym.scancode = SDL_SCANCODE_S;
                           SDL_PushEvent(&k);
                           fprintf(stderr, "AUTOPLAY|act|S (stop)\n"); } break;
                case 14: autoplay_check("S cleared the NavCom of the selection",
                                        g_selCount > 0 && g_selNav < 0); break;
                case 15: { SDL_Event k; memset(&k, 0, sizeof(k));
                           k.type = SDL_KEYDOWN; k.key.state = SDL_PRESSED;
                           k.key.keysym.sym = SDLK_ESCAPE; k.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
                           SDL_PushEvent(&k);
                           g_autoLeave = 1;
                           fprintf(stderr, "AUTOPLAY|act|ESC (opens the pause dialog; "
                                           "Abort Mission is clicked next frame)\n"); } break;
                }
            }
        }
}
