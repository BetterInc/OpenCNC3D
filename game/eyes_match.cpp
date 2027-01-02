/* eyes_match.cpp -- options, matches, surrender and the watchdogs.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

char g_visCfgPath[512] = "";
FxState g_visOnDisk;
bool g_visHaveBaseline = false;

void game_visuals_remember(const char* path)
{
    if (!path || !*path) { g_visCfgPath[0] = 0; g_visHaveBaseline = false; return; }
    snprintf(g_visCfgPath, sizeof g_visCfgPath, "%s", path);
    /* ONE FILE. The F5 panel's SAVE and this write the same path, or a player would have
       two presets that disagree and no way to tell which one the game read. */
    fxp_set_save_path(g_visCfgPath);
    /* NO I/O HERE. Loading is game_visuals_default_enhanced's job and it has already run
       by the time the shell calls this. What is taken here is the BASELINE. */
    opt_visuals_adopt();
    fprintf(stderr, "visuals: remembering %s (mouse scheme %d, right button scrolls %d)\n",
            g_visCfgPath, fx_mouse_scheme(&g_fx), g_fx.right_drag_scroll);
}

int g_gmwWarming = 0;

void opt_visuals_sync(void)
{
    if (!g_visCfgPath[0]) return;      /* remembering is off: every automated run */
    if (g_gmwWarming) return;          /* a hidden warm-up frame, not a choice */
    /* a Rally or Gun Game match forces the Enhanced picture, which is the match's
       choice, not the player's */
    if (g_rlyGfxBefore >= 0 && g_rlyGfxBefore != FX_MODE_ENHANCED) return;
    if (g_gunGraphicsBeforeMatch >= 0 && g_gunGraphicsBeforeMatch != FX_MODE_ENHANCED) return;
    if (!g_visHaveBaseline) return;
    if (fxp_is_open()) { g_visOnDisk = g_fx; return; }  /* the panel owns its own SAVE */
    if (g_optOpen) return;             /* still on the glass; the player is not done */
    if (memcmp(&g_visOnDisk, &g_fx, sizeof g_fx) == 0) return;
    if (fx_save(&g_fx, g_visCfgPath))
        printf("VISCFG|wrote|%s\n", g_visCfgPath);
    else
        fprintf(stderr, "visuals: cannot write %s, so this session's settings will not "
                        "be remembered\n", g_visCfgPath);
    /* Taken as done either way, for the reason the controls sync gives. */
    g_visOnDisk = g_fx;
}

int g_autoLeave = 0;

/* LEAVING NOW TAKES TWO CLICKS, because 1995 asks first.
   `item` is the button on whatever page the dialog is showing: DOPT_ABORT on the pause
   page raises the confirmation, and DOPT_CF_ABORT on the confirmation is the one that
   actually ends the mission. `what` is only for the log line. */
void opt_push_abort_click(float mscaleX, float mscaleY, int item, const char* what)
{
    SDL_Event e;
    int x, y, w, h, fx, fy;

    if (g_optEnhanced) {
        /* THE ENHANCED DIALOG LAYS ITS SEATS OUT APART FROM THE 1995 RECTANGLES, and it is
           the dialog on screen in every graphics mode, so a click aimed at the 1995
           rectangle lands on another seat or on nothing. Each seat carries the control
           it stands for, so the click goes to the seat drawn for this one, the way
           emclick aims. */
        em_title_mode(g_optOnTitle ? 1 : 0);
        em_options(&g_optState); em_viewport(g_fbW, g_fbH);
        if (!em_item_rect(item, &x, &y, &w, &h))
            return;
        fx = x + w / 2;
        fy = y + h / 2;
    } else {
        if (!dopt_item_rect(&g_optState, item, &x, &y, &w, &h))
            return;
        fx = g_optX0 + (x + w / 2) * g_optScale;
        fy = g_optY0 + (y + h / 2) * g_optScale;
    }
    /* Back into the window POINTS SDL reports events in. */
    if (mscaleX > 0.0f) fx = (int)(fx / mscaleX);
    if (mscaleY > 0.0f) fy = (int)(fy / mscaleY);

    memset(&e, 0, sizeof e);
    e.type = SDL_MOUSEBUTTONDOWN;
    e.button.button = SDL_BUTTON_LEFT;
    e.button.state = SDL_PRESSED;
    e.button.clicks = 1;
    e.button.x = fx;
    e.button.y = fy;
    SDL_PushEvent(&e);
    e.type = SDL_MOUSEBUTTONUP;
    e.button.state = SDL_RELEASED;
    SDL_PushEvent(&e);
    fprintf(stderr, "autoleave: clicked %s at %d,%d\n", what, fx, fy);
}

FS_ModeInfo g_resInfo;
g_resInject_t g_resInject;

/* THE LIST AND THE CHOSEN ENTRY, from the dial. A 0x0 dial (the desktop's) lands on
   entry 0; so does a dial equal to the desktop's own size or to its usable room, which
   is what the Windowed apply writes for entry 0; a size found in the list lands on it;
   a size the display does not offer lands on entry 0 rather than on some other size. */
void vis_seed_res(DOPT_Visuals* v)
{
    int k, dw, dh, uw, uh;
    const int fw = (int)g_fx.res_w, fh = (int)g_fx.res_h;
    if (g_resInject.on) {
        v->nres = fs_pick_modes(g_resInject.mw, g_resInject.mh, g_resInject.n,
                                g_resInject.deskw, g_resInject.deskh,
                                g_resInject.usablew, g_resInject.usableh,
                                v->res_w, v->res_h, v->res_fit, DOPT_RES_MAX, &g_resInfo);
        g_resInfo.display = -1;
    } else {
        v->nres = fs_enum_modes(SDL_GL_GetCurrentWindow(), v->res_w, v->res_h, v->res_fit,
                                DOPT_RES_MAX, &g_resInfo);
    }
    res_desktop(&dw, &dh, &uw, &uh);
    v->residx = 0;
    v->resolution_changed = 0;
    if ((fw == 0 && fh == 0) || (fw == dw && fh == dh) || (fw == uw && fh == uh))
        return;
    for (k = 1; k < v->nres; k++)
        if (v->res_w[k] == fw && v->res_h[k] == fh) v->residx = k;
}

/* One mode's rows, as the dialog shows them. `mode` is whose rows they are: an art value
   the dialog no longer lists becomes that mode's default (fx_art_withdraw), so the closed
   box never shows a choice its list does not have. */
void prof_from_rows(DOPT_Profile* p, const float* rows, int mode)
{
    size_t k;
    float r[FXR_COUNT];
    memcpy(r, rows, sizeof r);
    fx_art_withdraw(r, mode);
    memset(p, 0, sizeof *p);
    for (k = 0; k < sizeof VIS_FXR / sizeof VIS_FXR[0]; k++)
        p->elem[VIS_FXR[k].elem] = r[VIS_FXR[k].fxr] >= 0.5f ? 1 : 0;
    p->elem[DOPT_VE_SUPERSAMPLE] = 0; /* retired UI slot; keep enum/save compatibility */
    p->texset      = vis_clampi(r[FXR_TEXSET], 0, DOPT_TEX_COUNT - 1);
    p->infset      = vis_clampi(r[FXR_INFSET], FX_INF_N64, FX_INF_DOS);
    p->model_soldiers = r[FXR_SOLDIERS] >= 0.5f ? 1 : 0;
    p->uiscale     = vis_clampi(r[FXR_UISCALE], 0, DOPT_UI_COUNT - 1);
    p->perspective = vis_clampi(r[FXR_PERSP], 0, DOPT_PERSP_COUNT - 1);
}

/* Back to native-resolution profiles. The retired enum remains ABI compatible. */
void rows_from_prof(float* r, const DOPT_Profile* p, float ss_was)
{
    size_t k;
    for (k = 0; k < sizeof VIS_FXR / sizeof VIS_FXR[0]; k++)
        r[VIS_FXR[k].fxr] = p->elem[VIS_FXR[k].elem] ? 1.0f : 0.0f;
    (void)ss_was;
    r[FXR_SS] = 1.0f; /* Visuals always uses native resolution. */
    r[FXR_TEXSET]  = (float)p->texset;
    r[FXR_INFSET]  = (float)p->infset;
    r[FXR_SOLDIERS] = p->model_soldiers ? 1.0f : 0.0f;
    r[FXR_UISCALE] = (float)p->uiscale;
    r[FXR_PERSP]   = (float)p->perspective;
}

void vis_from_fx(DOPT_Visuals* v)
{
    int m, r;
    const int mode = fx_mode_of(&g_fx);
    v->mode = mode;
    for (m = 0; m < DOPT_MODE_COUNT; m++)
        prof_from_rows(&v->prof[m], g_fx.mode_row[m], m);
    if (mode == FX_MODE_ENHANCED) {
        float live[FXR_COUNT];
        for (r = 0; r < FXR_COUNT; r++) live[r] = fx_mode_live(&g_fx, r);
        prof_from_rows(&v->prof[mode], live, mode);
    }
    /* WHETHER THIS MAP'S PACK CAN ACTUALLY SWAP THE GROUND. Two theaters never had a 1995
       original, and a pack baked before that art existed carries none either; both looked
       identical from the dialog, which took the click and drew the cartridge anyway. */
    v->dos_tex_ok = (g_pack.terrainTexDos >= 0) ? 1 : 0;
    v->enh_tex_ok = g_pack.theater[0] ? rt_enh_available(g_pack.theater)
                  : (rt_enh_available("TEMPERAT") || rt_enh_available("DESERT")
                     || rt_enh_available("WINTER"));
    /* RED ALERT asks of its own sets, not of the placeholder pack's (ra3d_terrain.h):
       its 1995 tiles and its Enhanced pack for the mission's theater. */
    if (g_raModule) {
        v->dos_tex_ok = ra2d_load_terrain() ? 1 : 0;
        v->enh_tex_ok = ra3d_enh_available();
    }

    /* THE GLOBAL ROWS, seeded from the dials, and the display's sizes enumerated FRESH
       each open: a display can be plugged in or changed while the game runs. */
    v->dispmode = (int)(g_fx.display_mode + 0.5f);
    if (v->dispmode < 0 || v->dispmode > DOPT_DISP_FULLSCREEN) v->dispmode = DOPT_DISP_BORDERLESS;
    vis_seed_res(v);
    v->vsync = vis_clampi(g_fx.vsync, 0, 2);
    v->hdr   = hdr_offered() ? 1 + vis_clampi(g_fx.hdr_look, 0, 3) : 0;
    v->fps   = g_fx.show_stats ? 1 : 0;
}

void opt_apply_gameplay(void* user, const DOPT_Gameplay* g)
{
    (void)user;
    if (!g) return;
    g_fx.mouse_scheme      = (float)(g->on[DOPT_G_MOUSE] < 0 ? 0 : g->on[DOPT_G_MOUSE] >= FX_MOUSE_COUNT
                                     ? FX_MOUSE_COUNT - 1 : g->on[DOPT_G_MOUSE]);
    g_fx.right_drag_scroll = g->on[DOPT_G_RPUSH];
    g_fx.cash_tick         = g->on[DOPT_G_CASHTICK];
    g_fx.wasd_scroll       = g->on[DOPT_G_WASD];
    g_fx.pic_bright        = (float)g->bright;
    g_fx.pic_contrast      = (float)g->contrast;
    g_fx.pic_colour        = (float)g->colour;
    g_fx.hb_mode           = (float)g->bars;
    g_fx.quiet_queue       = g->quiet;
    g_fx.classic_large     = g->large;
    g_fx.hover_help        = g->help;
    /* a number of the player's own in the settings file stays until the slider is moved */
    if (dopt_fps_step((int)(g_fx.fps_limit + 0.5f)) != g->fps) g_fx.fps_limit = (float)dopt_fps_of(g->fps);
    em_set_hover_help(g_fx.hover_help);
}

/* THE DISPLAY ROWS: the window is switched only when the mode or the size actually
   changed, so pressing OK does not flicker the display, and it is found through the
   current GL context because this callback was never handed a window. */
void opt_apply_display(const DOPT_Visuals* v)
{
    const int mode = v->dispmode;
    /* An unlisted custom window size displays as Desktop in the selector. A feature
       checkbox must not commit that fallback. Only a display-mode/size choice can. */
    if (mode == (int)(g_fx.display_mode + 0.5f) && !v->resolution_changed) return;
    /* ENTRY 0 IS THE DESKTOP'S OWN. Under borderless and true fullscreen it is written as
       0 x 0, the dial's word for "the desktop's". Under WINDOWED it has to be a real
       window, so it resolves to the desktop's usable room here, and the birth of the
       window resolves a 0x0 dial the same way. */
    int dw, dh, uw, uh;
    int rw = (v->residx > 0 && v->residx < v->nres) ? v->res_w[v->residx] : 0;
    int rh = (v->residx > 0 && v->residx < v->nres) ? v->res_h[v->residx] : 0;
    int oldw = (int)g_fx.res_w, oldh = (int)g_fx.res_h;
    int changed;
    res_desktop(&dw, &dh, &uw, &uh);
    if (rw == 0 && rh == 0 && mode == DOPT_DISP_WINDOWED && uw > 0 && uh > 0) {
        rw = uw;
        rh = uh;
    }
    /* THE "CHANGED" TEST READS THE DIAL THE WAY THE SEED DOES, so a preset that spells
       the desktop as its size (or as 0x0 under WINDOWED) is the same choice as entry 0 and
       does not switch a window that has not changed. */
    if (oldw == dw && oldh == dh) { oldw = 0; oldh = 0; }
    if (oldw == uw && oldh == uh) { oldw = 0; oldh = 0; }
    if (oldw == 0 && oldh == 0 && mode == DOPT_DISP_WINDOWED && uw > 0 && uh > 0) {
        oldw = uw;
        oldh = uh;
    }
    changed = ((int)(g_fx.display_mode + 0.5f) != mode) || (oldw != rw) || (oldh != rh);
    /* NOT IN AN AUTOMATED RUN: a hidden window is never given the display's size and a
       fullscreen one would measure the wrong thing (the note on the window flags). The
       dial is still written, which is what a gate reads. */
    if (changed && !opt_run_is_automated() && !fs_background_only()) {
        SDL_Window* win = SDL_GL_GetCurrentWindow();
        if (!fs_apply_mode(win, mode, rw, rh)) {
            /* Rollback can fail too. Record the mode the driver actually left us in,
               rather than showing or later saving a fullscreen mode we no longer have. */
            game_display_changed(win, fs_window_mode(win));
            return;
        }
    } else if (changed) { printf("DISPLAY|deferred|mode=%d|automated run\n", mode); fflush(stdout); }
    g_fx.display_mode = (float)mode;
    g_fx.res_w = (float)rw;
    g_fx.res_h = (float)rh;
}

void game_display_started(int mode, int rw, int rh)
{
    g_fx.display_mode = (float)mode;
    g_fx.res_w = (float)rw;
    g_fx.res_h = (float)rh;
    game_diagnostics_configuration();
}

/* Keyboard switches are shared by menu, mission, movie and campaign event loops.
   Remember the successful SDL change too, so a restart returns to the same mode. */
void game_display_changed(SDL_Window* win, int mode)
{
    if (!win || opt_run_is_automated() || fs_background_only()
        || (SDL_GetWindowFlags(win) & SDL_WINDOW_HIDDEN)) return;
    int rw = (int)g_fx.res_w, rh = (int)g_fx.res_h;
    if (mode == FS_MODE_WINDOWED) SDL_GetWindowSize(win, &rw, &rh);
    else if (mode == FS_MODE_FULLSCREEN) {
        SDL_DisplayMode actual;
        if (SDL_GetWindowDisplayMode(win, &actual) == 0) { rw = actual.w; rh = actual.h; }
    }
    game_display_started(mode, rw, rh);
    if (g_optOpen) {
        g_optState.vis.dispmode = mode;
        g_optState.vis.residx = 0;
        for (int k = 0; k < g_optState.vis.nres; k++)
            if (g_optState.vis.res_w[k] == rw && g_optState.vis.res_h[k] == rh)
                g_optState.vis.residx = k;
    }
    /* An open dialog/panel owns its pending choices and its normal save on close.
       A menu hotkey has no mission loop to perform opt_visuals_sync later. The Enhanced
       picture a Rally or a Gun Game match forces is not the player's choice and is not
       written either. */
    if (g_visCfgPath[0] && !g_optOpen && !fxp_is_open()
        && (g_gunGraphicsBeforeMatch < 0 || g_gunGraphicsBeforeMatch == FX_MODE_ENHANCED)
        && (g_rlyGfxBefore < 0 || g_rlyGfxBefore == FX_MODE_ENHANCED)) {
        if (fx_save(&g_fx, g_visCfgPath)) opt_visuals_adopt();
        else fprintf(stderr, "visuals: cannot remember the keyboard display change\n");
    }
}

/* THE MODE IN USE, PUT ON SCREEN from the live fields that hold its rows: the art, the
   sidebar and its scale, the filter, the decal edge and the camera, which a dial alone
   does not move. The one place this is done, for the dialog and for the boot alike. */
void vis_push_mode(void)
{
    const int mode = fx_mode_of(&g_fx);
    g_fx.ecur_on = 1;
    g_fx.efx_enh = 1;
    fx_texset_set((int)g_fx.texset);
    fx_grass_follow_texset();   /* the grass is tuned against the 1995 bank */
    fx_infset_set((int)g_fx.infset);
    sb_set_hud_new(g_fx.new_hud);
    sb_set_ui_scale(1 + (int)(g_fx.ui_scale + 0.5f));
    /* CLASSIC keeps the cartridge's own hard decal edge: the softening is a dial of the
       lit world's, shared by the other two modes, and not a row of Classic's. */
    decal_set_soft(mode == FX_MODE_ENHANCED ? g_fx.decal_soft : 0.0f);
    fx_filter_set(g_fx.bilinear);   /* the row owns the filter; see fx_filter.h */
    cam_apply_option();
}

/* INTO AND OUT OF CLASSIC THE GROUND STAYS WHERE IT IS. The camera is one pair of numbers
   for every mode, and the modes put it in different places: Classic in the middle of the
   map it shows, which ends at the sidebar, the 3D ones in the middle of the window, at the
   height of the ground there. The picture jumped by up to three cells each way. What is
   under the middle of the window before the change is put back under it after; and a change
   back with the view not moved in between puts back the very numbers it had, so going to
   and fro at the edge of the map, where a view may have to give way, wanders nowhere. */
struct ViewHold {
    bool  had;
    int   was;
    float wx, wz, camX, camZ;
    ViewHold() : had(false), was(fx_mode_of(&g_fx)), wx(0.0f), wz(0.0f), camX(g_camX), camZ(g_camZ)
    {
        if (g_gridW > 0 && g_gridH > 0 && g_fbW > 0 && g_fbH > 0)
            had = screen_to_world(0.5f * (float)g_fbW, 0.5f * (float)g_fbH, g_fbW, g_fbH, &wx, &wz);
    }
    void keep(void) const
    {
        static int   backMode = -1, nowMode = -1;
        static float backX, backZ, nowX, nowZ;
        const int now = fx_mode_of(&g_fx);
        if (!had || now == was || (now != FX_MODE_CLASSIC && was != FX_MODE_CLASSIC)) return;
        const bool back = backMode >= 0 && nowMode == was && camX == nowX && camZ == nowZ
                          && (backMode == FX_MODE_CLASSIC) == (now == FX_MODE_CLASSIC);
        if (back) {
            g_camX = backX; g_camZ = backZ;
        } else {
            /* (more than once, for the ground under the middle can stand at another height) */
            for (int k = 0; k < 4; k++) {
                float x, z;
                if (!screen_to_world(0.5f * (float)g_fbW, 0.5f * (float)g_fbH, g_fbW, g_fbH, &x, &z)) break;
                g_camX += wx - x; g_camZ += wz - z;
            }
        }
        clamp_camera(g_fbW, g_fbH);
        backMode = was; backX = camX; backZ = camZ;
        nowMode = now; nowX = g_camX; nowZ = g_camZ;
    }
};

/* THE VISUALS SCREEN'S WHOLE BLOCK, APPLIED.
 *
 *  EVERY MODE'S SETTINGS go into its own entry in FxState::mode_row, so a change made on
 *  another mode's tab is kept for when that mode is chosen, and is saved with the rest.
 *
 *  THE MODE IN USE then goes onto the live fields. Classic draws the original
 *  top-down sprite scene; N64 draws the cartridge-style 3D picture; Enhanced
 *  retains the existing lit 3D picture.
 *
 *  THE GLOBAL ROWS are the machine's, applied whatever the mode.
 *
 *  THE INPUT SWITCHES ARE NOT TOUCHED HERE. The mode governs the picture; how the game is
 *  driven stays the player's, on the Gameplay page, applied by opt_apply_gameplay alone.
 *  This arm used to force the mouse buttons back to the shipped binding under Classic, and because the Visuals screen
 *  writes the preset on the way out, choosing Classic silently rewrote it on disc. */
void opt_apply_visuals(void* user, const DOPT_Visuals* v)
{
    int m, r;
    const ViewHold hold;
    (void)user;
    if (!v) return;
    const int mode = (g_gunGraphicsBeforeMatch < 0 && v->mode >= 0 && v->mode < DOPT_MODE_COUNT)
        ? v->mode : DOPT_MODE_ENHANCED;
    const int was = fx_mode_of(&g_fx);
    fx_lighting_ensure(&g_fx);
    if(was==FX_MODE_ENHANCED && g_fx.lighting_active>=0)fx_lighting_capture(&g_fx,g_fx.lighting_active);

    float previousEnhanced[FXR_COUNT];
    memcpy(previousEnhanced,g_fx.mode_row[FX_MODE_ENHANCED],sizeof previousEnhanced);
    for (m = 0; m < DOPT_MODE_COUNT; m++)
        rows_from_prof(g_fx.mode_row[m], &v->prof[m],
                       (m == was && was == FX_MODE_ENHANCED) ? g_fx.ss_scale
                                                            : g_fx.mode_row[m][FXR_SS]);

    fx_lighting_mode_edits(&g_fx,previousEnhanced);

    g_fx.dos_classic           = (mode == DOPT_MODE_CLASSIC) ? 1 : 0;
    g_fx.enabled               = (mode == DOPT_MODE_ENHANCED) ? 1 : 0;
    g_fx.experimental_textures = 0;
    {
        float row[FXR_COUNT];
        memcpy(row, g_fx.mode_row[mode], sizeof row);
        /* A preset can carry a set this build cannot supply -- the withdrawn Remastered
           art, or DOS from a pack that carries the second atlas when this one does not.
           Fall back rather than draw nothing, and fall back HERE as well as in
           terrain_atlas_index, so the value that gets saved back is one that can be
           honoured instead of a request that quietly means something else every time it
           is read. */
        {
            int want;
            fx_art_withdraw(row, mode);
            want = (int)(row[FXR_TEXSET] + 0.5f);
            if (want == DOPT_TEX_DOS && !v->dos_tex_ok) want = FX_TEX_N64;
            row[FXR_TEXSET] = (float)want;
        }
        for (r = 0; r < FXR_COUNT; r++)
            fx_mode_set_live(&g_fx, r, row[r]);
    }

    if(mode==FX_MODE_ENHANCED && g_fx.lighting_active>=0)fx_lighting_apply(&g_fx,g_fx.lighting_active);
    g_fx.vsync      = (float)v->vsync;
    if (v->hdr) g_fx.hdr_look = (float)(v->hdr - 1);
    g_fx.show_stats = v->fps ? 1 : 0;
    vis_push_mode();
    opt_apply_display(v);
    hold.keep();
    game_diagnostics_configuration();
}

/* RESET TO DEFAULTS, the Advanced page's button, for ONE graphics mode: the one its tabs
 * point at. Two cases, because what "that mode's defaults" means depends on whether the
 * mode is the one on screen.
 *
 * ANOTHER MODE: only its own settings go back to how they shipped. Nothing on screen
 * changes, and the apply that dosopt runs next files them into that mode's entry.
 *
 * THE MODE IN USE: the whole picture goes back to fx_defaults, which is the ONE source and
 * not a copy, exactly as this button always did, and then that mode's own settings are
 * laid over it. IT TAKES THE WHOLE STATE AND PUTS BACK THE FIELDS THAT ARE NOT THIS
 * MODE'S PICTURE, rather than naming the fields to restore: a named list is what this was,
 * twenty-six fields long, and it went stale the way a second copy of a list always does,
 * so 38 dials survived one press. Copying the defaults over the struct means a dial added
 * tomorrow is covered on the day it is added, by nobody remembering anything.
 *
 * WHAT IS CARRIED ACROSS, and why none of it is this mode's picture:
 *   mouse_scheme, right_drag_scroll, cash_tick  INPUT and a SOUND, on the Gameplay page
 *   grab_button, keybind  INPUT too, on the Key Bindings page
 *       behind their own callback. The Visuals screen writes the preset on the way out, so
 *       a reset that cleared these would erase a player's choice from the file on disc.
 *   the display, vertical sync and the FPS counter  the GLOBAL rows, which sit above the
 *       tabs and belong to the machine rather than to any mode.
 *   mode_row  the OTHER two modes' settings, which this button does not promise to touch.
 *   enabled, experimental_textures  which mode is in use, which is not this page's to
 *       move; the apply that follows sets both from v->mode in any case.
 *
 * The dialog is then re-seeded from the dials and applies them the ordinary way, which is
 * what carries everything a dial alone does not do: the filter, the art, the sidebar, the
 * UI scale, the decal edge and the camera. */
void opt_reset_visuals(void* user, DOPT_Visuals* v, int mode)
{
    FxState d;
    int m, r;
    (void)user;
    if (!v || mode < 0 || mode >= DOPT_MODE_COUNT) return;
    fx_defaults(&d);
    if (mode != v->mode) {
        prof_from_rows(&v->prof[mode], d.mode_row[mode], mode);
        fprintf(stderr, "FX|advanced reset|%s settings to defaults\n", FX_MODE_NAME[mode]);
        return;
    }
    const int theater=g_fx.lighting_active>=0?g_fx.lighting_active:fx_lighting_theater(g_pack.theater);
    if(g_fx.lighting_active>=0)fx_lighting_capture(&g_fx,g_fx.lighting_active);
    for(int t=0;t<FX_LIGHT_THEATERS;t++)
        if(mode!=DOPT_MODE_ENHANCED || t!=theater)
            memcpy(d.lighting[t],g_fx.lighting[t],sizeof d.lighting[t]);
    d.mouse_scheme          = g_fx.mouse_scheme;
    d.grab_button           = g_fx.grab_button;
    memcpy(d.keybind, g_fx.keybind, sizeof d.keybind);
    d.right_drag_scroll     = g_fx.right_drag_scroll;
    d.cash_tick             = g_fx.cash_tick;
    d.wasd_scroll           = g_fx.wasd_scroll;
    /* (the Settings screen puts these back itself, where they are shown) */
    d.pic_bright            = g_fx.pic_bright;
    d.pic_contrast          = g_fx.pic_contrast;
    d.pic_colour            = g_fx.pic_colour;
    d.hb_mode               = g_fx.hb_mode;
    d.quiet_queue           = g_fx.quiet_queue;
    d.classic_large         = g_fx.classic_large;
    d.hover_help            = g_fx.hover_help;
    d.fps_limit             = g_fx.fps_limit;
    d.display_mode          = g_fx.display_mode;
    d.res_w                 = g_fx.res_w;
    d.res_h                 = g_fx.res_h;
    d.vsync                 = g_fx.vsync;
    d.hdr_look              = g_fx.hdr_look;
    d.hdr_white             = g_fx.hdr_white;
    d.hdr_peak              = g_fx.hdr_peak;
    d.show_stats            = g_fx.show_stats;
    d.enabled               = g_fx.enabled;
    d.dos_classic           = g_fx.dos_classic;
    d.experimental_textures = g_fx.experimental_textures;
    for (m = 0; m < FX_MODE_COUNT; m++)
        if (m != mode) memcpy(d.mode_row[m], g_fx.mode_row[m], sizeof d.mode_row[m]);
    for (r = 0; r < FXR_COUNT; r++)
        fx_mode_set_live(&d, r, d.mode_row[mode][r]);
    g_fx = d;
    fx_lighting_select(&g_fx,theater);
    /* AND THE TWO MEMORIES THAT LIVE OUTSIDE THE STRUCT, which the copy above cannot
       reach and which would each hand a pre-reset value straight back.

       THE GRASS LATCH. fx_grass_follow_texset remembers a tick it took away when the
       ground was switched to the cartridge bank, and gives it back when the 1995 bank
       returns. Without forgetting it, a tick the reset had just cleared could be handed
       straight back over the top of the reset.
 */
    fx_grass_forget_cart();
    cam_apply_option();
    vis_from_fx(v);
    fprintf(stderr, "FX|advanced reset to defaults|%s, the mode in use\n", FX_MODE_NAME[mode]);
}

void jb_build_list(void)
{
    g_jbTracks.clear();
    for (int i = 0; i < cnc_music_theme_count(g_au); i++) {
        const ThemeEntry* t = cnc_music_theme(g_au, i);
        if (!t || !t->normal || !cnc_music_theme_available(g_au, i))
            continue;
        DOPT_Track d;
        d.base = t->name;
        d.fullname = t->fullname;
        d.seconds = t->duration;
        d.index = i;
        g_jbTracks.push_back(d);
    }
    printf("JUKEBOX|tracks=%d|themes=%d\n", (int)g_jbTracks.size(),
           cnc_music_theme_count(g_au));
    fflush(stdout);
}

/* Which row of OUR list is sounding, or -1. The audio engine answers in ThemeType, so
   this maps back through the same index the row was built with. */
int jb_playing_row(void)
{
    if (!g_au)
        return -1;
    const int th = cnc_music_index(g_au);
    if (th < 0)
        return -1;
    for (size_t i = 0; i < g_jbTracks.size(); i++)
        if (g_jbTracks[i].index == th)
            return (int)i;
    return -1;
}

void opt_jukebox(void* user, int verb, int arg)
{
    (void)user;
    if (!g_au)
        return;
    switch (verb) {
    case DOPT_JB_PLAY:
        /* START THE TRACK, THEN LEAVE THE WALK ARMED. That is theme.cpp:196-199
           transcribed: ThemeClass::AI plays the pending song and immediately re-arms with
           `Play_Song(Pending); Pending = THEME_PICK_ANOTHER;` under the comment "flag it
           so that a new song will be picked when this one ends". sounddlg.cpp:407 calls
           Queue_Song, and Queue_Song (theme.cpp:273-283) only sets Pending -- it does not
           stop the score, which is what the comment that used to stand here claimed. The
           only thing that stops it is STOP, below.
           au->playlist is the single flag cnc_audio_update reads before starting a next
           track (audio/cncaudio.c:595, our transliteration of that same AI), so clearing
           it here made a hand-picked track the LAST track of the mission. Measured on
           SCG90EA, 900 ticks = 60 s with sfx muted: the score died at second 39 and the
           last ten seconds of the tap read RMS 0.0, against 5763.8 for the same minute
           with no jukebox. */
        cnc_music_play_index(g_au, arg);
        cnc_music_set_playlist(g_au, 1);
        break;
    case DOPT_JB_STOP:
        /* sounddlg.cpp:399 -> Queue_Song(THEME_NONE), the one pending value ThemeClass::AI
           refuses to act on (theme.cpp:185). Playlist off plus stop IS that state, so this
           stays exactly as it is: STOP must still mean silence to the end of the mission. */
        cnc_music_set_playlist(g_au, 0);
        cnc_music_stop(g_au);
        break;
    /* SHUFFLE IS REAL NOW. It used to overload au->playlist, the ADVANCE
       flag, so SHUFFLE OFF stopped the score dead instead of playing the table in order:
       Options.IsScoreShuffle's random pick simply did not exist, and the note here said
       so and left it. cnc_music_next_theme has the branch now (audio/cncaudio.c), seeded
       from a fixed constant so two --shot runs still produce the same score.
       The playlist stays ON either way: whether the next track starts by itself is not
       what either of these buttons means.
       REPEAT is still the old overload and is still wrong -- it plays the current track
       once and then goes silent instead of looping it. Left registered in
       known-gap notes rather than half-fixed alongside this. */
    case DOPT_JB_SHUFFLE:
        cnc_music_set_shuffle(g_au, arg ? 1 : 0);
        cnc_music_set_playlist(g_au, 1);
        break;
    case DOPT_JB_REPEAT:
        cnc_music_set_playlist(g_au, arg ? 0 : 1);
        break;
    default:
        break;
    }
}

DOPT_Cheats g_cheats;
bool g_cheatsInit = false;
bool g_cheatsArmed = false;
bool g_shroudCLIOff = false;
int g_cheatTechSent = 0;
int g_cheatFogSent = 1;
int g_cheatInvulnSent = 0;
int g_cheatBuildAnySent = 0;
int g_cheatSuperSent = 0;
int g_freeInfSent = -1, g_fastShellSent = -1;

void freeinf_tick(void)
{
    /* the tank shell at twice its speed: under Experimental Art, never in a match */
    const int shells = (!nm_active() && g_fx.enabled && g_fx.experimental_textures) ? 1 : 0;
    if (BrainSetFastShells && shells != g_fastShellSent) {
        BrainSetFastShells(shells != 0);
        g_fastShellSent = shells;
        printf("FASTSHELLS|%d\n", shells);
        fflush(stdout);
    }
    if (!BrainSetFreeInfantry)
        return;
    const int want = (!nm_active() && g_fx.enabled && g_fx.experimental_textures
                      && g_fx.freeinf_on) ? 1 : 0;
    if (want != g_freeInfSent) {
        BrainSetFreeInfantry(want != 0);
        g_freeInfSent = want;
        printf("FREEINF|%d\n", want);
        fflush(stdout);
    }
}

int g_wallFillSent = -1;

void wallfill_tick(void)
{
    if (!BrainSetWallFill)
        return;
    const int want = place_wall_reach();
    if (want != g_wallFillSent) {
        BrainSetWallFill(want);
        g_wallFillSent = want;
        printf("WALLFILL|%d\n", want);
        fflush(stdout);
    }
}

/* Called once per engine tick, from the same place the world is advanced. */
void cheat_tick(void)
{
    freeinf_tick();
    wallfill_tick();
    /* NOT IN A MATCH. Every switch here changes one machine's world directly, which is a
       desync by definition. The dialog still draws them; they do nothing. */
    if (nm_active()) return;
    cheat_defaults_once();
    if (!g_cheatsArmed || !BrainDebug)
        return;

    /* THE BUILD LIST. The engine's request FLIPS the flag rather than setting it
       (dllinterface.cpp, DEBUG_REQUEST_UNLOCK_BUILDABLES), so sending it every tick
       would toggle it every tick and the sidebar would flicker between two build lists.
       Sent only when our switch disagrees with what we last sent. */
    if (g_cheatTechSent != g_cheats.on[DOPT_CH_TECH]) {
        BrainDebug(DEBUG_REQUEST_UNLOCK_BUILDABLES, 0, "", 0, 0, false, false);
        g_cheatTechSent = g_cheats.on[DOPT_CH_TECH];
    }

    /* THE SHROUD. This one IS a set rather than a flip, but it still only needs sending
       on a change. Fog ON is the ordinary game, so the engine is asked to UNSHROUD when
       our switch is off. */
    if (g_cheatFogSent != g_cheats.on[DOPT_CH_FOG]) {
        BrainDebug(DEBUG_REQUEST_UNSHROUD, 0, "", 0, 0,
                   g_cheats.on[DOPT_CH_FOG] ? false : true, false);
        g_cheatFogSent = g_cheats.on[DOPT_CH_FOG];
    }

    /* MONEY. Topped up rather than set once, because the player spends it. The amount is
       a DELTA and the engine adds it, so ask for the shortfall rather than the total. */
    if (g_cheats.on[DOPT_CH_MONEY]) {
        const int have = g_playerCredits;
        if (have < CHEAT_MONEY_FLOOR) {
            char amount[16];
            snprintf(amount, sizeof amount, "%d", CHEAT_MONEY_FLOOR - have);
            BrainDebug(DEBUG_REQUEST_ADD_RESOURCES, 0, amount, 0, 0, false, false);
        }
    }

    /* INSTANT BUILD. Once a second rather than every tick: the request forces every one
       of the player's factories complete, and doing that fifteen times a second would
       leave no frame in which a build bar is visible at all. A second is also what the
       switch promises. */
    if (g_cheats.on[DOPT_CH_INSTANT] && (g_simTicks % 15) == 0) {
        BrainDebug(DEBUG_REQUEST_END_PRODUCTION, 0, "", 0, 0, false, false);
    }

    /* IMMUNITY. A state the engine holds, so sent only when it changes. It is asked for
       by player id, and 0 is this client's own player throughout. */
    if (BrainSetBuildAnywhere && g_cheatBuildAnySent != g_cheats.on[DOPT_CH_BUILDANY]) {
        BrainSetBuildAnywhere(0, g_cheats.on[DOPT_CH_BUILDANY] ? true : false);
        g_cheatBuildAnySent = g_cheats.on[DOPT_CH_BUILDANY];
        printf("CHEAT|buildanywhere|%d\n", g_cheatBuildAnySent);
        fflush(stdout);
    }
    if (BrainSetInvincible && g_cheatInvulnSent != g_cheats.on[DOPT_CH_INVULN]) {
        BrainSetInvincible(0, g_cheats.on[DOPT_CH_INVULN] ? true : false);
        g_cheatInvulnSent = g_cheats.on[DOPT_CH_INVULN];
    }

    cheat_fog_sync();
}

/* SUPER WEAPONS, AND WHY THIS RUNS AFTER THE ADVANCE RATHER THAN WITH THE OTHER SWITCHES.
   Two separate mechanisms force it here, and both were measured rather than guessed.

   FIRST, IT MUST BE RE-ASSERTED EVERY TICK, which is how the countdown is defeated. The
   engine starts a recharge the moment a strike is spent, so a one-shot grant would buy
   the player one Ion Cannon and then a three minute wait. Re-arming every tick means the
   tick after a strike it is ready again, which is what "no countdown timers" means. The
   export is idempotent -- SuperClass::Enable no-ops when already present, and
   StripClass::Add scans for duplicates before inserting (sidebar.cpp:1471-1476).

   SECOND, AND THIS IS WHY IT CANNOT SIT IN cheat_tick: HouseClass::AI revokes a super
   weapon whose building the player does not own, and for the NUCLEAR STRIKE it does so
   with the one-time protection explicitly switched off in single player --
   "!(ActiveBScan & STRUCTF_TEMPLE) && (!NukeStrike.Is_One_Time() || GameToPlay ==
   GAME_NORMAL)" (house.cpp:1314). cheat_tick runs BEFORE BrainAdvance, so a grant made
   there is undone by the engine's own AI on the very same tick, and the sidebar the
   renderer then reads has no nuke in it. MEASURED on SCG01EA: granting before the advance
   yielded SW_Ion and SW_AirStrike and never SW_Nuke. Granting after it yields all three.
   Nothing in the brain was changed to make this work; only the order on our side. */
void cheat_post_advance(void)
{
    if (nm_active()) return;   /* see cheat_tick */
    if (!g_cheatsArmed || !BrainGrantSupers)
        return;
    if (g_cheats.on[DOPT_CH_SUPER]) {
        BrainGrantSupers(0, true);
        g_cheatSuperSent = 1;
    } else if (g_cheatSuperSent) {
        /* Off is sent once, on the change: Remove has nothing to keep re-asserting. */
        BrainGrantSupers(0, false);
        g_cheatSuperSent = 0;
    }
}

int g_netTurnBegun = 0;
int g_netArmed = 0;

int net_drain_cb(void* user, void* out, int max, int frame_delay)
{
    (void)user;
    const int n = BrainDrainEvents ? BrainDrainEvents(out, max, frame_delay) : -1;
    /* A Rally keeps the frame each of its sent controls runs on, to draw the player's own
       racer where those controls will put it (rally_mod.h, rly_predict_frame). */
    if (n >= 0) rly_on_drain(frame_delay);
    return n;
}

double g_netStallSince = 0.0;
bool   g_netStallSaid = false;

int net_pre_advance(void)
{
    if (nm_desynced()) return 0;
    if (!g_netTurnBegun) {
        if (!nm_begin_turn()) return 0;
        g_netTurnBegun = 1;
    }
    if (!nm_turn_ready()) return 0;
    if (!nm_run_turn()) return 0;
    g_netTurnBegun = 0;
    g_netArmed = 1;
    return 1;
}

void net_hash_world(int frame)
{
    /* The dump is hashed from wherever it was taken. When the snapshot buffer holds it,
       the scratch capture file was not written this frame, so reading that file instead
       found no OBJDUMP-END receipt, no hash was ever reported and the desync alarm never
       ran: every match but Gun Game played without one. */
    const bool buffered = g_worldSnapshotMemory;
    if (buffered) g_worldSnapshotOffset = 0;
    else if (g_capture) rewind(g_capture);
    else return;
    unsigned h = 2166136261u;
    char line[1024];                /* the same room the dump reader has, refresh_objects */
    int seen_end = 0;
    while (buffered ? world_snapshot_line(line, sizeof line) : fgets(line, sizeof line, g_capture)) {
        /* The capture file is text, and on Windows a line can end CR LF; the buffer never
           carries the CR. A peer that fell back to the file must hash what one that did
           not would. */
        if (char* cr = strstr(line, "\r\n")) {
            cr[0] = '\n';
            cr[1] = '\0';
        }
        if (!strncmp(line, "VIEW|", 5)) continue;
        if (!strncmp(line, "OBJDUMP-END", 11)) {
            /* THE ENGINE'S OWN RECEIPT NAMES THE FRAME, and a read with no receipt is not a
               dump: refresh_objects runs on paths where the scratch file holds nothing yet,
               and hashing that produced the empty hash 811C9DC5 for frame 0 a second time,
               after the real one, which the alarm read as a desync at frame 0 on the first
               loopback run. No receipt, no report. */
            const char* fr = strstr(line, "frame=");
            if (fr) frame = atoi(fr + 6);
            seen_end = 1;
        }
        const char* p = line;
        for (;;) {
            /* The next local field on the line, whichever comes first. */
            const char* s = NULL;
            for (const char* b = strchr(p, '|'); b; b = strchr(b + 1, '|'))
                if (net_hash_local_field(b)) { s = b; break; }
            if (!s) { h = net_fnv(h, p, strlen(p)); break; }
            h = net_fnv(h, p, (size_t)(s - p) + 1);      /* up to and including the bar */
            const char* e = strchr(s + 1, '|');
            if (!e) break;
            p = e;
        }
    }
    if (seen_end) {
        if (BrainAIStateHash) {
            const unsigned a = BrainAIStateHash();
            const unsigned char bytes[4] = {(unsigned char)a, (unsigned char)(a >> 8),
                (unsigned char)(a >> 16), (unsigned char)(a >> 24)};
            h = net_fnv(h, (const char*)bytes, sizeof bytes);
        }
        if (BrainGunHash) {
            const unsigned mode = BrainGunHash();
            if (mode) {
                const unsigned char bytes[4] = {(unsigned char)mode, (unsigned char)(mode >> 8),
                    (unsigned char)(mode >> 16), (unsigned char)(mode >> 24)};
                h = net_fnv(h, (const char*)bytes, sizeof bytes);
            }
        }
        /* A RALLY'S OWN STATE (rally_mod.h): a held item, a racer's speed or its timers
           move no engine object, so two peers could disagree about them for seconds
           before the dump above showed it. Folded the same way, only in a race. */
        unsigned rh;
        if (rly_net_hash(&rh)) {
            const unsigned char bytes[4] = {(unsigned char)rh, (unsigned char)(rh >> 8),
                (unsigned char)(rh >> 16), (unsigned char)(rh >> 24)};
            h = net_fnv(h, (const char*)bytes, sizeof bytes);
        }
        nm_note_hash((unsigned)frame, h);
    }
}

/* RED ALERT'S LOOSE RULES FILES ARE PART OF WHAT A MATCH STARTS FROM, as much as the map:
   RULES.INI sets every unit's cost, strength and speed, and AFTRMATH.INI the expansion's.
   They sit beside the missions, and the engine reads them from there, so two players' games
   whose copies differ build different armies from the same map and part at the first
   fight. Folded into the map fingerprint, a differing copy is refused before a tick. The
   requested mission folder first, then the shared missions folder beside the content,
   which is the order the engine mounts them in (boot_brain). */
unsigned net_rules_fold(unsigned h, const GameOpts* o)
{
    static const char* const RULES[2] = {"RULES.INI", "AFTRMATH.INI"};
    for (int i = 0; i < 2; i++) {
        char path[1024];
        char buf[8192];
        size_t n;
        FILE* f = NULL;
        if (o->dir && *o->dir) {
            snprintf(path, sizeof path, "%s%s%s", o->dir,
                     o->dir[strlen(o->dir) - 1] != '/' ? "/" : "", RULES[i]);
            f = fopen(path, "rb");
        }
        if (!f && o->content && *o->content) {
            snprintf(path, sizeof path, "%s/../missions/%s", o->content, RULES[i]);
            f = fopen(path, "rb");
        }
        if (!f) continue;
        h = net_fnv(h, RULES[i], strlen(RULES[i]));
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) h = net_fnv(h, buf, n);
        fclose(f);
    }
    return h;
}

unsigned net_scen_hash(const GameOpts* o)
{
    static const char* const EXT[2] = {".INI", ".BIN"};
    unsigned h = 2166136261u;
    int got = 0;
    if (!o->scen || !*o->scen) return 0u;
    for (int i = 0; i < 2; i++) {
        char path[1024];
        char buf[8192];
        size_t n;
        FILE* f;
        snprintf(path, sizeof path, "%s%s%s%s", o->dir ? o->dir : "",
                 (o->dir && *o->dir && o->dir[strlen(o->dir) - 1] != '/') ? "/" : "", o->scen,
                 EXT[i]);
        f = fopen(path, "rb");
        if (!f) continue;
        h = net_fnv(h, EXT[i], strlen(EXT[i]));
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) h = net_fnv(h, buf, n);
        fclose(f);
        got++;
    }
    if (got && o->ra3d) h = net_rules_fold(h, o);
    /* Never hand back a real hash that happens to be zero, because zero is the sentinel. */
    return got ? (h ? h : 1u) : 0u;
}

/* The handshake, run before the scenario is read so the joiner can arm the host's lobby
   rather than its own. Fills `eff` with the options the match will actually use. */
/* THROW THE LOCKSTEP SWITCH. Everything a match needs AFTER its handshake, in one place,
   because it lived only at the bottom of net_match_prepare -- the
   command-line handshake -- and the lobby path skips that function on purpose, since by
   the time the lobby says STARTED the match socket is already live and nm_active() is
   true. So a game started from the MULTIPLAYER screen booted with the brain's lockstep
   switch never thrown and both order sinks null: nm_begin_turn asks the brain for
   nothing, and the turns went out empty from the first tick. It played, it desynced
   nothing, and it was two people watching two separate games. G205 is the gate. */
void net_arm_lockstep(int seats, int humans, int speed, int evsize,
                             unsigned abi, unsigned scen)
{
    g_netSpeed = speed;
    nm_set_engine(net_drain_cb, net_post_cb, NULL, evsize);
    BrainSetLockstep(true);
    g_netTurnBegun = 0;
    g_netArmed = 0;
    g_netStallSince = 0.0;
    fprintf(stderr,
            "net: lockstep ON as seat %d of %d (%d human), speed %d, order wire %d bytes, "
            "layout %08X, scenario bytes %08X\n",
            nm_seat(), seats, humans, speed, evsize, abi, scen);
}

int g_netAiTakeover = 0;
unsigned char g_netSeatColour[NM_MAX_SEATS];
int g_netChatTaken = 0;
bool g_skirmishRunning;
double g_verdictRevealMs = -1.0;
int g_surrendered = 0;
MatchStats g_matchStats;
char g_netFailWhy[96];
char g_netEndNote[48];
int g_netEndNoteTick = 0;

/* THE ONE PLACE A BROKEN MATCH IS NAMED. First reason wins and is said exactly once: the
   live loop and brain_advance can both notice the same break within a frame of each
   other, and a debrief that flickered between two explanations would be worse than one
   that gave neither. Thirty-two characters reach the plate; see MS_HEAD_X in campaign.c. */
void net_fail_say(const char* why)
{
    if (g_netFailWhy[0]) return;
    /* A MACHINE THAT WAS ITSELF FROZEN past the silence limit was dropped by every other
       one, so the host's goodbye or the silence it then finds is the consequence, not the
       cause, and saying THE HOST LEFT would send the player to blame the wrong machine.
       A desync is still named as one: it is a different fault. */
    if (nm_self_stalled() && why && strcmp(why, "THE MACHINES STOPPED AGREEING") != 0)
        why = "THIS MACHINE STOPPED ANSWERING";
    snprintf(g_netFailWhy, sizeof g_netFailWhy, "%s", why ? why : "");
    printf("GAMEOVER|NETLOST|%s\n", g_netFailWhy);
    fflush(stdout);
}

MatchTimeline g_mtl;
bool g_mtlOn = false;
int g_mtlCap = MATCH_SAMPLES;
int g_mtlRows = 0;
char g_mtlHouse[8][16];
int32_t g_mtlBuiltUnits[8], g_mtlBuiltStructs[8];
int32_t g_mtlArmy[8], g_mtlStructs[8], g_mtlArmyPeak[8];
int32_t g_mtlCreditsStart[8];
bool g_mtlCreditsKnown[8];
int g_mtlLastFrame = -1;

/* A new match: forget the last one. Called where the brain boots a scenario. */
void match_timeline_reset(void)
{
    memset(&g_mtl, 0, sizeof g_mtl);
    g_mtlOn = false;
    g_mtlRows = 0;
    g_mtlLastFrame = -1;
    g_mtlOwner.clear();
    memset(g_mtlHouse, 0, sizeof g_mtlHouse);
    memset(g_mtlBuiltUnits, 0, sizeof g_mtlBuiltUnits);
    memset(g_mtlBuiltStructs, 0, sizeof g_mtlBuiltStructs);
    memset(g_mtlArmy, 0, sizeof g_mtlArmy);
    memset(g_mtlStructs, 0, sizeof g_mtlStructs);
    memset(g_mtlArmyPeak, 0, sizeof g_mtlArmyPeak);
    memset(g_mtlCreditsStart, 0, sizeof g_mtlCreditsStart);
    memset(g_mtlCreditsKnown, 0, sizeof g_mtlCreditsKnown);
    /* OPENCNC3D_MATCHTL_CAP (8 .. MATCH_SAMPLES) and OPENCNC3D_MATCHTL_TICKS (1 ..) are for
       gates: a small table proves the halving in a short match. */
    {
        const char* cap = getenv("OPENCNC3D_MATCHTL_CAP");
        const char* tk = getenv("OPENCNC3D_MATCHTL_TICKS");
        g_mtlCap = (cap && atoi(cap) >= 8) ? (atoi(cap) > MATCH_SAMPLES ? MATCH_SAMPLES : atoi(cap)) : MATCH_SAMPLES;
        g_mtlCap &= ~1;
        g_mtl.interval = (tk && atoi(tk) > 0) ? atoi(tk) : 75;    /* five seconds of game time */
    }
}

/* The name a player's house goes by in the world dump (HouseTypeClass::IniName), from its
   HousesType number. The two games number their houses differently: Tiberian Dawn's
   multiplayer houses follow GoodGuy, BadGuy, Neutral and Special; Red Alert's follow its
   eight countries and those four. */
void match_house_name(int house, char* out, size_t len)
{
    static const char* const td[4] = { "GoodGuy", "BadGuy", "Neutral", "Special" };
    static const char* const ra[12] = { "Spain", "Greece", "USSR", "England", "Ukraine",
                                        "Germany", "France", "Turkey", "GoodGuy", "BadGuy",
                                        "Neutral", "Special" };
    const int multi = g_raModule ? 12 : 4;
    if (house >= multi) snprintf(out, len, "Multi%d", house - multi + 1);
    else if (house >= 0) snprintf(out, len, "%s", g_raModule ? ra[house] : td[house]);
    else snprintf(out, len, "%s", "-");
}

/* One sample of every row's sidebar figures into slot `at`. */
void match_timeline_sample(int at)
{
    static unsigned char sbuf[1 << 16];
    for (int r = g_mtlRows - 1; r >= 0; r--) {
        int32_t killed = 0, razed = 0, harvested = 0, held = 0;
        memset(sbuf, 0, sizeof(CNCSidebarStruct));
        if (BrainGetState(GAME_STATE_SIDEBAR, g_matchId[r], sbuf, (unsigned int)sizeof sbuf)) {
            const CNCSidebarStruct& sd = *(const CNCSidebarStruct*)sbuf;
            killed = (int32_t)sd.UnitsKilled;
            razed = (int32_t)sd.BuildingsKilled;
            harvested = (int32_t)sd.TotalHarvestedCredits;
            held = (int32_t)sd.Credits + (int32_t)sd.Tiberium;
            if (!g_mtlCreditsKnown[r]) { g_mtlCreditsStart[r] = held; g_mtlCreditsKnown[r] = true; }
        }
        g_mtl.v[r][MATCH_S_SCORE][at] = killed * 2 + razed * 5 + harvested / 10;
        g_mtl.v[r][MATCH_S_ARMY][at] = g_mtlArmy[r];
        g_mtl.v[r][MATCH_S_STRUCTURES][at] = g_mtlStructs[r];
        g_mtl.v[r][MATCH_S_HARVESTED][at] = harvested;
        g_mtl.v[r][MATCH_S_CREDITS][at] = held;
        g_mtl.v[r][MATCH_S_KILLS][at] = killed + razed;
    }
}

void match_timeline_tick(int frameno)
{
    if (!g_skirmishRunning || !BrainGetState || g_matchRows <= 0) return;
    if (frameno == g_mtlLastFrame) return;
    g_mtlLastFrame = frameno;
    const bool first = !g_mtlOn;
    if (first) {
        static unsigned char pbuf[sizeof(CNCPlayerInfoStruct) + 64];
        g_mtlRows = g_matchRows > 8 ? 8 : g_matchRows;
        for (int r = g_mtlRows - 1; r >= 0; r--) {
            memset(pbuf, 0, sizeof pbuf);
            if (BrainGetState(GAME_STATE_PLAYER_INFO, g_matchId[r], pbuf, (unsigned int)sizeof pbuf))
                match_house_name((int)((const CNCPlayerInfoStruct*)pbuf)->House, g_mtlHouse[r],
                                 sizeof g_mtlHouse[r]);
        }
        g_mtl.first_tick = frameno;
        g_mtlOn = true;
        for (int r = 0; r < g_mtlRows; r++)
            printf("MATCHTL|house|row=%d|%s\n", r, g_mtlHouse[r]);
        fflush(stdout);
    }
    /* What stands this tick, and what is new. */
    std::unordered_map<uint32_t, int8_t> now;
    now.reserve(g_objects.size());
    int32_t army[8] = {0}, structs[8] = {0};
    for (const SimObject& o : g_objects) {
        if (!match_kind_counts(o.kind)) continue;
        const int r = match_row_of_house(o.house);
        if (r < 0) continue;
        const uint32_t key = ((uint32_t)o.kind << 24) | ((uint32_t)o.id & 0xFFFFFFu);
        now[key] = (int8_t)r;
        if (o.kind == K_BUILDING) structs[r]++; else army[r]++;
        if (!first && g_mtlOwner.find(key) == g_mtlOwner.end()) {
            if (o.kind == K_BUILDING) g_mtlBuiltStructs[r]++;
            else g_mtlBuiltUnits[r]++;
        }
    }
    g_mtlOwner.swap(now);
    for (int r = 0; r < g_mtlRows; r++) {
        g_mtlArmy[r] = army[r];
        g_mtlStructs[r] = structs[r];
        if (army[r] > g_mtlArmyPeak[r]) g_mtlArmyPeak[r] = army[r];
    }
    /* A sample when one is due. */
    if (frameno >= g_mtl.first_tick + g_mtl.count * g_mtl.interval) {
        if (g_mtl.count >= g_mtlCap) {
            /* FULL: keep every second sample and double the step, so sample k still
               stands at first_tick + k * interval. */
            for (int r = 0; r < 8; r++)
                for (int s = 0; s < MATCH_SERIES; s++)
                    for (int k = 0; k < g_mtlCap / 2; k++)
                        g_mtl.v[r][s][k] = g_mtl.v[r][s][2 * k];
            g_mtl.count = g_mtlCap / 2;
            g_mtl.interval *= 2;
            printf("MATCHTL|halved|samples=%d|interval=%d\n", (int)g_mtl.count, (int)g_mtl.interval);
            fflush(stdout);
        }
        if (frameno >= g_mtl.first_tick + g_mtl.count * g_mtl.interval) {
            match_timeline_sample(g_mtl.count);
            g_mtl.count++;
        }
    }
}

void match_stats_capture(void)
{
    static unsigned char pbuf[sizeof(CNCPlayerInfoStruct) + 64];
    static unsigned char sbuf[1 << 16];
    int i, n = 0;
    /* CLEARED FIRST, AND BEFORE THE GUARD. Otherwise a campaign mission played after a
       match would return here with the MATCH's table still standing, and the shell would
       put a debrief for a game that finished ten minutes ago on the end of a mission. */
    memset(&g_matchStats, 0, sizeof g_matchStats);
    if (!g_skirmishRunning || !BrainGetState) return;
    /* WHY IT ENDED, written AFTER the clear above, or the clear wipes it and a broken
       match's debrief prints the score formula like any finished one. The sentence rides
       with the table because they are read together, one screen, one moment. In order: a
       broken match's reason (which already names this machine if it froze, net_fail_say);
       a win that came straight after an opponent left (which does too, at the departure).
       Nothing else: a match that finished normally gets the formula, even if this machine
       stalled once along the way and nobody dropped it for that. snprintf rather than
       strcpy: the field is fixed and the sources are not. */
    {
        const char* why = g_netFailWhy;
        if (!why[0] && g_netEndNote[0] && g_gameOver.valid && g_gameOver.win && !g_surrendered
            && g_simTicks - g_netEndNoteTick <= NET_END_NOTE_TICKS)
            why = g_netEndNote;
        snprintf(g_matchStats.ended, sizeof g_matchStats.ended, "%s", why);
    }
    for (i = 0; i < g_matchRows && i < 8; i++) {
        const unsigned long long pid = g_matchId[i];
        MatchStatRow* r;
        memset(pbuf, 0, sizeof pbuf);
        if (!BrainGetState(GAME_STATE_PLAYER_INFO, pid, pbuf, (unsigned int)sizeof pbuf))
            continue;
        r = &g_matchStats.row[n];
        {
            const CNCPlayerInfoStruct& pi = *(const CNCPlayerInfoStruct*)pbuf;
            snprintf(r->name, sizeof r->name, "%s", pi.Name[0] ? pi.Name : "PLAYER");
            /* Red Alert's debrief names and paints the row its lobby showed, not the
               library's number for it (ra_library_colour). */
            r->colour = g_raModule ? ra_library_colour((int)pi.ColorIndex) : (int)pi.ColorIndex;
            r->house = (int)pi.House;
            r->defeated = pi.IsDefeated ? 1 : 0;
            r->is_local = (pid == 0) ? 1 : 0;
            r->faction = (i < 8) ? g_matchFaction[i] : 0;
            r->country = (i < 8) ? g_matchHouse[i] : 0;
            if (r->is_local) g_matchStats.side = r->faction;
        }
        memset(sbuf, 0, sizeof(CNCSidebarStruct));
        if (BrainGetState(GAME_STATE_SIDEBAR, pid, sbuf, (unsigned int)sizeof sbuf)) {
            const CNCSidebarStruct& sd = *(const CNCSidebarStruct*)sbuf;
            r->killed = (int)sd.UnitsKilled;
            r->razed = (int)sd.BuildingsKilled;
            r->lost = (int)(sd.UnitsLost + sd.BuildingsLost);
            r->harvested = (int)sd.TotalHarvestedCredits;
            r->units_lost = (int32_t)sd.UnitsLost;
            r->structures_lost = (int32_t)sd.BuildingsLost;
            r->credits_end = (int32_t)sd.Credits + (int32_t)sd.Tiberium;
        }
        r->score = match_score_of(r);
        /* The renderer's own counts for this row (match_timeline_tick), and what follows
           from them. A row the timeline never resolved keeps zeros. */
        if (g_mtlOn && i < g_mtlRows) {
            r->units_built = g_mtlBuiltUnits[i];
            r->structures_built = g_mtlBuiltStructs[i];
            r->army_peak = g_mtlArmyPeak[i];
            r->army_end = g_mtlArmy[i];
            r->structures_end = g_mtlStructs[i];
            r->credits_start = g_mtlCreditsKnown[i] ? g_mtlCreditsStart[i] : r->credits_end;
            for (int s = 0; s < MATCH_SERIES; s++)
                memcpy(g_matchStats.timeline.v[n][s], g_mtl.v[i][s], sizeof g_mtl.v[i][s]);
        } else {
            r->credits_start = r->credits_end;
        }
        r->spent = r->credits_start + r->harvested - r->credits_end;
        if (r->spent < 0) r->spent = 0;
        r->leadership = match_leadership((unsigned)(r->army_end + r->structures_end),
                                         (unsigned)(r->units_lost + r->structures_lost));
        r->efficiency = match_efficiency((unsigned)r->harvested, (unsigned)r->credits_start,
                                         (unsigned)r->credits_end);
        n++;
    }
    g_matchStats.timeline.count = g_mtlOn ? g_mtl.count : 0;
    g_matchStats.timeline.interval = g_mtl.interval;
    g_matchStats.timeline.first_tick = g_mtl.first_tick;
    g_matchStats.nrows = n;
    g_matchStats.valid = n > 0;
    g_matchStats.net = nm_active() ? 1 : 0;
    /* THE LOCAL PLAYER'S OWN VERDICT. A player who resigned lost, whatever the engine
       went on to decide about the houses that were still fighting. */
    g_matchStats.win = (g_gameOver.valid && g_gameOver.win && !g_surrendered) ? 1 : 0;
    /* Game seconds at the engine's nominal fifteen ticks: the same clock every other
       elapsed number in this program is quoted in. */
    g_matchStats.seconds = g_simTicks / 15;
    snprintf(g_matchStats.map, sizeof g_matchStats.map, "%s",
             g_scenLabel ? g_scenLabel : "");
    printf("MATCHSTATS|rows=%d|win=%d|seconds=%d|net=%d|side=%s|ended=%s\n",
           g_matchStats.nrows, g_matchStats.win, g_matchStats.seconds, g_matchStats.net,
           g_matchStats.side ? "Nod" : "GDI", g_matchStats.ended);
    for (i = 0; i < g_matchStats.nrows; i++) {
        const MatchStatRow* r = &g_matchStats.row[i];
        printf("MATCHSTATS|%d|name=%s|colour=%d|house=%d|killed=%d|razed=%d|lost=%d|"
               "harvested=%d|score=%d|defeated=%d|me=%d",
               i, r->name, r->colour, r->house, r->killed, r->razed, r->lost,
               r->harvested, r->score, r->defeated, r->is_local);
        /* Red Alert's rows also say which country they played. */
        if (g_raModule) printf("|country=%d", r->country);
        printf("\n");
        printf("MATCHSTATS|%d|more|units_lost=%d|structures_lost=%d|units_built=%d|"
               "structures_built=%d|army_peak=%d|army_end=%d|structures_end=%d|"
               "credits_start=%d|credits_end=%d|spent=%d|leadership=%d|efficiency=%d\n",
               i, (int)r->units_lost, (int)r->structures_lost, (int)r->units_built,
               (int)r->structures_built, (int)r->army_peak, (int)r->army_end,
               (int)r->structures_end, (int)r->credits_start, (int)r->credits_end,
               (int)r->spent, (int)r->leadership, (int)r->efficiency);
    }
    /* AND THE TIMELINE, one line per row and series, so a gate can hold the graph's
       data against the table it ends on. */
    printf("MATCHTL|samples=%d|interval=%d|first=%d\n", (int)g_matchStats.timeline.count,
           (int)g_matchStats.timeline.interval, (int)g_matchStats.timeline.first_tick);
    for (i = 0; i < g_matchStats.nrows; i++)
        for (int s = 0; s < MATCH_SERIES; s++) {
            printf("MATCHTL|%d|series=%d|", i, s);
            for (int k = 0; k < g_matchStats.timeline.count; k++)
                printf(k ? ",%d" : "%d", (int)g_matchStats.timeline.v[i][s][k]);
            printf("\n");
        }
    fflush(stdout);
}

const MatchStats* game_match_stats(void) { return &g_matchStats; }

const char* game_net_fail(void) { return g_netFailWhy; }

void verdict_begin_reveal(void)
{
    if (!g_skirmishRunning || g_verdictRevealMs >= 0.0) return;
    g_verdictRevealMs = (double)SDL_GetTicks();
    shroud_reveal(1);
    sb_set_spectator(1);
    printf("GAMEOVER|reveal|ms=%d\n", (int)VERDICT_REVEAL_MS);
    fflush(stdout);
}

/* The colour the room gave that seat, as 0xRRGGBB for the feed. Step 2 of the livery
   ramp, which is the entry the lobby's own swatch was filled from. */
unsigned net_seat_rgb(int seat)
{
    if (seat < 0 || seat >= NM_MAX_SEATS) return 0xFFFFFFu;
    {
        const int lc = g_netSeatColour[seat];
        if (lc < 0 || lc >= LIVERY_COUNT) return 0xFFFFFFu;
        return ((unsigned)LIVERY_BAND[lc][2][0] << 16)
             | ((unsigned)LIVERY_BAND[lc][2][1] << 8)
             |  (unsigned)LIVERY_BAND[lc][2][2];
    }
}

unsigned g_defeatSaid = 0;
bool g_checkLocalDefeat = false;

void match_defeat_message(const char* text, unsigned long long pid)
{
    char line[96];
    int i;
    if (nm_active() && !g_shroudRevealed) g_checkLocalDefeat = true;
    if (!text || !text[0]) return;
    /* The engine's sentence, in this game's voice: it writes the player's name followed
       by "has been defeated.", and the feed speaks in capitals with no full stop. */
    snprintf(line, sizeof line, "%s", text);
    for (i = 0; line[i]; i++) line[i] = (char)toupper((unsigned char)line[i]);
    while (i > 0 && (line[i - 1] == '.' || line[i - 1] == ' ')) line[--i] = 0;
    /* WHOSE COLOUR. The ids this game hands the engine are 0 for the player at this
       machine and seat+1 for everybody else, which is the same mapping the departure
       block uses; outside a match there are no room colours and the line is white. */
    {
        const int seat = nm_active() ? ((pid == 0) ? nm_seat() : (int)pid - 1) : -1;
        const unsigned bit = (seat >= 0 && seat < NM_MAX_SEATS) ? (1u << seat) : 0u;
        if (bit && (g_defeatSaid & bit)) return;
        g_defeatSaid |= bit;
        /* A NAME EVEN WHEN THE ENGINE HAS NONE. MPlayer_Defeated builds the sentence out
           of MPlayerNames, which a match started from a command line never filled, and
           the result was a line beginning with a space. The room knows who sits there. */
        if (line[0] == ' ' || !strncmp(line, "HAS BEEN", 8)) {
            const char* nm = (seat >= 0) ? nm_seat_name(seat) : NULL;
            char named[96];
            snprintf(named, sizeof named, "%s HAS BEEN DEFEATED",
                     (nm && nm[0]) ? nm : "A PLAYER");
            snprintf(line, sizeof line, "%s", named);
            for (i = 0; line[i]; i++) line[i] = (char)toupper((unsigned char)line[i]);
        }
        printf("MATCHMSG|defeat|seat=%d|%s\n", seat, line);
        fflush(stdout);
        chat_say(g_engineFrame, net_seat_rgb(seat), "%s", line);
    }
}

void net_adopt_agreed(const NmSetup* s)
{
    if (!s) return;
    /* Both arming paths come through here, so this is the one place that can say where
       the room's conversation ends and the match's begins. */
    g_netChatTaken = nm_chat_count();
    g_netAiTakeover = s->aitake && !s->gun_game ? 1 : 0;
    /* Kept in LIVERY_BAND's order, which is the engine's. A Red Alert room's colour is a
       PALETTE.CPS row, so it is turned first (ra_library_colour). */
    for (int i = 0; i < NM_MAX_SEATS; i++) {
        const int c = (s->colour[i] < LIVERY_COUNT) ? s->colour[i] : (i & 7);
        g_netSeatColour[i] = (unsigned char)(g_raModule ? ra_library_colour(c) : c);
    }
}

bool net_arm_from_lobby(const GameOpts* o)
{
    if (!BrainSetLockstep || !BrainDrainEvents || !BrainPostEvent || !BrainEventABI) {
        fprintf(stderr, "net: this brain has no lockstep exports, so it cannot play a match\n");
        return false;
    }
    unsigned slots[32];
    memset(slots, 0, sizeof slots);
    const int n = BrainEventABI(slots, 32);
    /* The same word the lobby handshake agreed on, build included (net_build_abi), so
       the line lockstep prints names the match the room actually started. */
    const unsigned abi = net_build_abi(
        (n > 10 && BrainAIPolicy) ? (slots[10] ^ BrainAIPolicy()) * 16777619u : 0u);
    const int evsize = (n > 1) ? (int)slots[1] : 22;
    const NmSetup* ls = nm_lobby_setup();
    net_adopt_agreed(ls);
    const int speed = ls ? ls->speed : NM_DEFAULT_SPEED;
    net_arm_lockstep(nm_seats(), nm_humans(), speed, evsize, abi, net_scen_hash(o));
    return true;
}

bool net_match_prepare(const GameOpts* o, GameOpts* eff)
{
    *eff = *o;
    if (!BrainSetLockstep || !BrainDrainEvents || !BrainPostEvent || !BrainEventABI) {
        fprintf(stderr, "net: this brain has no lockstep exports, so it cannot play a match\n");
        return false;
    }
    unsigned slots[32];
    memset(slots, 0, sizeof slots);
    const int n = BrainEventABI(slots, 32);
    unsigned abi = (n > 10 && BrainAIPolicy) ? (slots[10] ^ BrainAIPolicy()) * 16777619u : 0u;
    /* WHETHER THE MATCH IS A RALLY TRAVELS IN THE LAYOUT WORD as well. Every peer of
       this build races a course (rly_will_race), but a build from before Rally plays the
       same map as an ordinary skirmish, and the two are different worlds from the first
       tick (the race places no start units, runs no triggers and makes no alliances).
       Folding the race into the word both ends compare makes that pairing a refusal at
       the handshake rather than a desync on frame 0. Zero stays zero: it means "could not
       read the engine", which the handshake refuses on its own. */
    if (abi && rly_will_race(o, false)) {
        abi = (abi ^ 0x52414C59u) * 16777619u;
        if (!abi) abi = 1u;
        fprintf(stderr, "net: this side races %s as a Rally\n", o->scen);
    }
    abi = net_build_abi(abi);
    const unsigned scen = net_scen_hash(o);
    const int evsize = (n > 1) ? (int)slots[1] : 22;
    NmSetup s;
    memset(&s, 0, sizeof s);
    const unsigned short port = (unsigned short)(o->net_port > 0 ? o->net_port : NM_PORT_DEFAULT);
    if (o->net_mode == 1) {
        snprintf(s.scenario, sizeof s.scenario, "%s", o->scen ? o->scen : "");
        s.credits = o->credits;
        s.tiberium = o->tiberium;
        s.crates = o->crates;
        for (int i = 0; i < 8; i++)
            snprintf(s.name[i], sizeof s.name[i], "%s", o->player_name[i]);
        s.aitake = o->ai_takeover;
        s.shortgame = o->short_game;
        s.gun_game = !o->ra3d && o->gun_game && !rly_will_race(o, false);
        /* a Rally's laps, which every peer must race alike (rally_mod.h, rly_arm) */
        s.rally_laps = (!o->ra3d && rly_will_race(o, false))
                           ? (o->rally_laps > 0 ? o->rally_laps : RALLY_LAPS_DEFAULT) : 0;
        s.superweapons = o->superweapons;
        s.bases = o->bases;
        s.unit_count = o->unit_count;
        s.ai_difficulty = o->ai_difficulty > 0 ? o->ai_difficulty - 1 : 1;
        for (int i = 0; i < 8; ++i) s.ai_levels[i] = o->ai_levels[i] < 4 ? o->ai_levels[i] : 1;
        /* A RED ALERT ROOM says so, and carries what only that engine reads: its rules,
           its tech level and the seed every peer starts from. The host's own --seed when it
           gave one, otherwise one drawn here, so two matches are not the same match. A
           Tiberian Dawn room leaves all of it zero, as it always sent. */
        if (o->ra3d) {
            s.game = 1;
            s.shroud = o->shroud_regrow;
            s.ctf = o->ctf;
            s.ai_difficulty = o->ai_difficulty > 0 ? o->ai_difficulty - 1 : 1;
            s.build = o->build;
            s.seed = o->seed ? (unsigned)o->seed : net_draw_seed();
            eff->seed = (int)s.seed;   /* and the host plays the seed it offers */
        }
        /* THE COMMAND LINE HAS NO LOBBY TO CHOOSE A SPEED ON, so the host offers its own
           Game Controls setting and the joiners adopt it, which is the same rule the
           screen follows: one peer decides and the number travels. Untouched, that is
           the shipped default and therefore the same pace as a campaign mission; a host
           that has moved its own slider hosts at the speed it is playing at. */
        s.speed = game_speed_setting();
        /* THE ROSTER IS HUMANS FIRST, THEN COMPUTERS, and the total cannot pass eight.
           A host that asks for six people and four computers gets six people and two
           computers rather than a refusal: the people are what somebody is waiting to
           play, and the computers are the part that can give way. It says so on the
           way past rather than trimming in silence. */
        int humans = o->net_players < 2 ? 2 : (o->net_players > NM_MAX_SEATS ? NM_MAX_SEATS : o->net_players);
        int ai = (o->ai_count < 0) ? 0 : o->ai_count;
        if (humans + ai > NM_MAX_SEATS) {
            const int was = ai;
            ai = NM_MAX_SEATS - humans;
            fprintf(stderr, "net: %d players and %d computers is %d seats; the engine seats "
                            "%d, so the match runs with %d computers\n",
                    humans, was, humans + was, NM_MAX_SEATS, ai);
        }
        s.humans = humans;
        s.seats = humans + ai;
        for (int i = 0; i < s.seats; i++) {
            /* Tiberian Dawn's side, 0 or 1; for the Red Alert engine the seat's country. */
            s.house[i] = (unsigned char)(o->ra3d ? o->player_house[i] : (o->player_house[i] ? 1 : 0));
            s.colour[i] = (unsigned char)((o->player_colour[i] < 0 || o->player_colour[i] > 7) ? (i & 7) : o->player_colour[i]);
            s.team[i] = (unsigned char)o->player_team[i];
            s.start[i] = (unsigned char)((o->start_wp[i] >= 0) ? o->start_wp[i] : OPENCNC3D_START_RANDOM);
            s.is_ai[i] = (i >= humans) ? 1 : 0;
            s.mode[i] = (i >= humans) ? NM_SEAT_BOT : NM_SEAT_HUMAN;   /* the CLI's prefix roster */
        }
        if (nm_host(port, &s, abi, scen, humans, 120) < 0) return false;
    } else {
        if (!o->net_addr || nm_join(o->net_addr, port, &s, abi, scen, 120) < 0) return false;
        if (o->scen && strcmp(s.scenario, o->scen) != 0) {
            fprintf(stderr, "net: the host is playing %s and this side was started on %s; "
                            "start it with --scen %s and that map's pack\n",
                    s.scenario, o->scen, s.scenario);
            nm_shutdown();
            return false;
        }
        eff->credits = s.credits;
        eff->tiberium = s.tiberium;
        eff->crates = s.crates;
        /* THE ROOM'S OWN NAMES, which is the host's table: every peer draws and
           prints the same handles. */
        for (int i = 0; i < 8; i++)
            snprintf(eff->player_name[i], sizeof eff->player_name[i], "%s", s.name[i]);
        eff->ai_takeover = s.aitake;
        eff->short_game = s.shortgame;
        eff->gun_game = s.gun_game;
        eff->rally_laps = s.rally_laps;
        eff->superweapons = s.superweapons;
        eff->bases = s.bases;
        eff->unit_count = s.unit_count;
        /* A Red Alert room's own rules, tech level and seed, as the host gave them. */
        if (s.game) {
            eff->shroud_regrow = s.shroud;
            eff->ctf = s.ctf;
            eff->ai_difficulty = (int)s.ai_difficulty + 1;
            if (s.build > 0) eff->build = s.build;
            eff->seed = (int)s.seed;
        }
        for (int i = 0; i < NM_MAX_SEATS; i++) {
            eff->player_house[i] = s.house[i];
            eff->player_colour[i] = s.colour[i];
            eff->player_team[i] = s.team[i];
            eff->start_wp[i] = (s.start[i] == OPENCNC3D_START_RANDOM) ? -1 : s.start[i];
            eff->ai_levels[i] = s.ai_levels[i];
        }
        /* THIS MACHINE'S OWN SEAT, which is no longer always 1. A Red Alert seat holds a
           country, and the side follows from it. */
        eff->side = s.house[nm_seat() < 0 ? 1 : nm_seat()];
        if (o->ra3d) eff->side = ra_country_soviet(eff->side);
    }
    net_adopt_agreed(&s);
    /* THE SEAT MODES TRAVEL INTO THE OPTIONS, host and joiner alike, so arm_skirmish
       builds the roster seat by seat off the same table every peer holds. A setup with
       no modes (an older peer's, or a test that never filled them) keeps the prefix
       arithmetic it always had. */
    {
        int bots = 0, any = 0;
        for (int i = 0; i < NM_MAX_SEATS; i++) {
            eff->seat_mode[i] = s.mode[i];
            if (s.mode[i]) any = 1;
            if (s.mode[i] == NM_SEAT_BOT) bots++;
        }
        eff->ai_count = any ? bots : (s.seats - s.humans);
    }
    eff->net_players = s.humans;
    net_arm_lockstep(s.seats, s.humans, s.speed, evsize, abi, scen);
    return true;
}

/* WHAT THE OTHER PLAYERS HAVE SAID SINCE THE LAST LOOK. Drained at frame rate rather
   than on the tick, so a line arrives while you are reading it and not one turn later,
   and so a peer sitting in the options dialog still hears the room.

   NOT AN ORDER, and it never becomes one: it carries no turn, it is not in the world
   hash, and two peers whose panes differ are still playing the same game. */
void net_chat_service(void)
{
    const int have = nm_chat_count();
    while (g_netChatTaken < have) {
        int seat = -1;
        const char* t = nm_chat_line(g_netChatTaken, &seat);
        g_netChatTaken++;
        if (!t || !t[0]) continue;
        {
            const char* nm = (seat >= 0) ? nm_seat_name(seat) : NULL;
            chat_say(g_engineFrame, net_seat_rgb(seat), "%s: %s",
                     (nm && nm[0]) ? nm : "PLAYER", t);
        }
    }
}

/* IS THERE ANYBODY LEFT PLAYING? A match is over when the last person in it resigns,
   and nothing noticed. The engine's own end test (HouseClass::MPlayer_Defeated) counts
   living humans -- but it only ever RUNS when a house is defeated, and under AI Takeover
   a house that resigns is not defeated, it is handed to the computer. So with takeover on
   every player could resign and the computers would fight on for ever with the humans
   watching, which is a game nobody can end.

   Counted over the roster rows, because that is where the seat a row plays and whether a
   person was ever in it are both known. A computer seat has never been a person and does
   not count either way; a seat whose player walked out is gone rather than watching, and
   the departure path has already dealt with its house.

   THE ANSWER IS THE SAME ON EVERY MACHINE, which is what lets the callers act on it
   without agreeing anything further: g_surrSeats is fed only by the surrender that has
   already been agreed on one turn everywhere, and the roster is built in the same order
   on every peer. */
bool no_players_left(void)
{
    int rows = g_matchRows > 0 ? g_matchRows : 1;
    int playing = 0;
    if (rows > 8) rows = 8;
    for (int k = 0; k < rows; k++) {
        const int seat = g_matchSeat[k];
        if (!g_matchHuman[k]) continue;                       /* never a person */
        if (seat < 0 || seat >= 8) continue;
        if (g_surrSeats & (1u << seat)) continue;             /* watching */
        playing++;
    }
    return playing == 0;
}

/* EVERYBODY HAS GONE, SO THE MATCH IS OVER. Ends it the way losing ends it, because
   nobody won: every peer flags its own player, on the same turn, and the ordinary
   game-over path takes it from there and puts the board up. */
void end_match_nobody_left(void)
{
    if (g_gameOver.valid) return;                 /* already ending */
    printf("MATCHMSG|allresigned|the last commander has resigned\n");

    /* ENDED WHERE A VERDICT IS ENDED, NOT WHERE A HOUSE IS KILLED, and the difference is
       the whole reason this is written out rather than handed to the engine.

       Flagging the house to lose does nothing here: that raises IsToLose, which
       HouseClass::AI reads only in a single player game, so in a match the flag is set
       and nobody ever looks at it. The multiplayer arm that DOES end a house is the one
       that blows it up -- and each machine would blow up ITS OWN player, which is a
       different house on every peer, so two worlds would part on the last turn of the
       match.

       Nothing here touches the simulation. Each peer draws its own conclusion from state
       every peer already shares, on the turn they all agreed the last surrender landed,
       so the worlds stay identical and the board goes up on all of them together. There
       is no winner to name: everybody walked away. */
    g_gameOver.valid = 1;
    g_gameOver.win = 0;
    g_gameOver.movie[0] = 0;
    g_gameOver.minutes = g_simTicks / 900 + 1;
    verdict_begin_reveal();
    printf("GAMEOVER|SKIRMISH|LOSE|players=%d|minutes=%d|seat=%d|allresigned\n",
           g_matchRows, g_gameOver.minutes, nm_active() ? nm_seat() : 0);
    fflush(stdout);
}

/* I RESIGN. In a NETWORK match this only asks: the host names a turn, it comes back
   relayed, and net_handle_surrenders does the work on that turn on every machine at once.
   In a local skirmish there is nobody to agree with, so it happens here and now.

   The takeover flag differs by path on purpose: a match reads what the ROOM agreed
   (g_netAiTakeover, off the wire), and a skirmish reads this machine's own options,
   because in a skirmish this machine's options ARE the room. */
void surrender_request(const GameOpts* o)
{
    if (g_surrendered) return;
    if (nm_active()) {
        nm_surrender();
        return;
    }
    {
        const bool takeover = (o && o->ai_takeover && BrainPlayerToAI && BrainPlayerToAI(0));
        if (!takeover) {
            if (BrainPlayerBlowup)      BrainPlayerBlowup(0);
            else if (BrainForceVerdict) BrainForceVerdict(0, false);
        }
        g_surrendered = 1;
        g_surrSeats |= 1u;                       /* a skirmish is a room of one, seat 0 */
        shroud_reveal(1);
        sb_set_spectator(1);
        printf("MATCHMSG|surrender|seat=%d|ai=%d|YOU have surrendered\n",
               0, takeover ? 1 : 0);
        fflush(stdout);
        chat_say(g_engineFrame, 0xFFFFFFu,
                 takeover ? "YOU HAVE SURRENDERED (TAKEN OVER BY THE COMPUTER)"
                          : "YOU HAVE SURRENDERED");
        /* Only reachable under takeover: without it the blowup above defeats the house
           and the engine ends the game itself. */
        if (no_players_left()) end_match_nobody_left();
    }
}

/* WHO HAS RESIGNED, ON THE TURN EVERY MACHINE AGREED ON. The same discipline as a
   departure and for the same reason: one house has to stop existing on ONE frame
   everywhere or the next tick is two different worlds. What differs is that the player is
   still here. They keep sending turns, they are not absent, and the map is uncovered for
   them so they can watch the rest of it out.

   The room's AI TAKEOVER checkbox decides which ending it is, read off the setup that
   crossed the wire rather than off this machine's own options, exactly as the departure
   reads it: both peers must take the same arm. */
void net_handle_surrenders(void)
{
    const int gone = nm_surr_due();
    if (gone < 0) return;
    {
        char who[24];
        const char *nm = nm_seat_name(gone);
        const unsigned long long pid = (unsigned long long)
            ((gone == nm_seat()) ? 0 : gone + 1);
        const bool takeover = (g_netAiTakeover && BrainPlayerToAI && BrainPlayerToAI(pid));
        snprintf(who, sizeof who, "%s", (nm && nm[0]) ? nm : "A PLAYER");
        if (!takeover) {
            if (BrainPlayerBlowup)      BrainPlayerBlowup(pid);
            else if (BrainForceVerdict) BrainForceVerdict(pid, false);
        }
        printf("MATCHMSG|surrender|seat=%d|ai=%d|%s has surrendered\n",
               gone, takeover ? 1 : 0, who);
        fflush(stdout);
        chat_say(g_engineFrame, net_seat_rgb(gone),
                 takeover ? "%s HAS SURRENDERED (TAKEN OVER BY THE COMPUTER)"
                          : "%s HAS SURRENDERED", who);
        /* AND IF IT WAS US, the map opens: a spectator with a shroud is watching a black
           rectangle. Presentation only, and only on this machine. */
        if (gone == nm_seat()) {
            g_surrendered = 1;
            shroud_reveal(1);
            sb_set_spectator(1);
        }
        /* MARKED FOR EVERY MACHINE, not just the one that resigned: the roster draws
           every seat and each peer has to be able to say who is still playing. */
        if (gone >= 0 && gone < 8) g_surrSeats |= (1u << gone);
        if (no_players_left()) end_match_nobody_left();
    }
}

/* WHO HAS LEFT, AND WHAT BECOMES OF THEIR HOUSE. Called from brain_advance, which is
   every path's single advance: the live loop, a scripted run and a `shot` all reach it,
   and this lived in the live loop alone, where no gate could see it. */
void net_handle_departures(void)
{
    /* A DEPARTURE, ON THE TURN EVERY MACHINE AGREED ON, and one of
       two endings for that seat.

       AI TAKEOVER OFF: the house is flagged to lose, which is the
       engine's own defeat path -- it blows up that player's units and
       buildings exactly as losing does, on one frame everywhere, so no
       peer's world diverges.

       AI TAKEOVER ON (the lobby's checkbox): the house is handed to the
       computer instead and the match carries on against it. Same turn,
       same call on every machine, so the world stays one world; the
       engine's own switch-to-AI is what runs, so the base keeps
       building rather than standing still.

       The id is this machine's own key for that seat, which is why the
       mapping below and not the seat number. */
    {
        const int gone = nm_left_due();
        if (gone >= 0) {
            char who[24];
            const char *nm = nm_seat_name(gone);
            const unsigned long long pid = (unsigned long long)
                ((gone == nm_seat()) ? 0 : gone + 1);
            /* The option travels with the match: the host's checkbox
               reached every peer's GameOpts through the lobby setup, so
               all of them take the same arm here. A brain with no
               takeover export falls back to the defeat it always did
               rather than letting the house play itself for nobody. */
            const bool takeover = (g_netAiTakeover && BrainPlayerToAI
                                   && BrainPlayerToAI(pid));
            snprintf(who, sizeof who, "%s",
                     (nm && nm[0]) ? nm : "A PLAYER");
            /* Blowup, not verdict: see OpenCNC3D_Player_Blowup. A brain too old to
               carry it falls back to the losing flag, which is what this did before
               and is better than doing nothing at all. */
            if (!takeover) {
                if (BrainPlayerBlowup)      BrainPlayerBlowup(pid);
                else if (BrainForceVerdict) BrainForceVerdict(pid, false);
            }
            printf("MATCHMSG|seat=%d|ai=%d|%s has left the game\n",
                   gone, takeover ? 1 : 0, who);
            fflush(stdout);
            /* THE DEBRIEF'S LINE, if this departure is what wins the match: a house blown
               up is a defeat the engine counts like any other, so this is the only record
               that the opponent was not beaten but gone. Silence and a goodbye are told
               apart, because "stopped answering" is a dropped connection or a frozen
               machine and "left" is a choice. A house the computer took over plays on,
               and gets no line. Thirty-two characters at most: see net_fail_say. */
            /* And when THIS machine had just frozen past the silence limit, the opponent
               going is the consequence (they dropped this machine, or gave up waiting on
               it), so the line names this machine, as net_fail_say does for a break. */
            if (!takeover) {
                if (nm_self_stalled())
                    snprintf(g_netEndNote, sizeof g_netEndNote, "%s",
                             "THIS MACHINE STOPPED ANSWERING");
                else
                    snprintf(g_netEndNote, sizeof g_netEndNote, "%s %s", who,
                             nm_seat_left_silent(gone) ? "STOPPED ANSWERING" : "LEFT THE GAME");
                g_netEndNoteTick = g_simTicks;
            }
            /* In that seat's own colour, so the message names the
               player the way the roster and their units do: the lobby's
               swatch is a PlayerColorType index, and step 2 of that
               livery's ramp is the entry the square on the setup screen
               was filled from. */
            unsigned rgb = 0xFFFFFFu;
            if (gone < NM_MAX_SEATS) {
                const int lc = g_netSeatColour[gone];
                if (lc >= 0 && lc < LIVERY_COUNT)
                    rgb = ((unsigned)LIVERY_BAND[lc][2][0] << 16)
                        | ((unsigned)LIVERY_BAND[lc][2][1] << 8)
                        |  (unsigned)LIVERY_BAND[lc][2][2];
            }
            chat_say(g_engineFrame, rgb,
                     takeover ? "%s HAS LEFT THE GAME (TAKEN OVER BY THE COMPUTER)"
                              : "%s HAS LEFT THE GAME", who);
        }
    }
}

SDL_atomic_t g_stuckBeat;
SDL_atomic_t g_stuckArmed;
SDL_atomic_t g_stuckFrame;
int g_stuckAfterMs = -1;

#ifdef _WIN32
static HANDLE g_stuckMain = NULL;         /* the main thread, opened to be read */
#endif

#ifdef _WIN32
/* "module+0xoffset" for an address inside a loaded image, or an empty string */
void stuck_where(uintptr_t at, char* out, size_t n)
{
    HMODULE mod = NULL;
    char path[MAX_PATH];
    out[0] = 0;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
                            | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (LPCSTR)at, &mod) || !mod) return;
    const DWORD len = GetModuleFileNameA(mod, path, sizeof path);
    if (!len || len >= sizeof path) return;
    const char* base = path;
    for (const char* p = path; *p; p++)
        if (*p == '\\' || *p == '/') base = p + 1;
    snprintf(out, n, "%s+0x%lx", base, (unsigned long)(at - (uintptr_t)mod));
}

/* The main thread's instruction pointer, and the words at the top of its stack that point
   into code, which is where its callers' return addresses are. Only GetThreadContext and a
   copy of committed stack memory run between the suspend and the resume, so nothing waits
   there on a lock the main thread may hold; the names are looked up after the resume. The
   thread is passed in because two watchers read it: the mission's, below, and the one over
   the way out of the program (game_exit_watch). */
static void stuck_sample(HANDLE who)
{
    enum { WORDS = 512, CALLERS = 12 };
    uintptr_t words[WORDS];
    size_t nwords = 0;
    uintptr_t ip = 0, sp = 0;
    if (!who || SuspendThread(who) == (DWORD)-1) return;
    CONTEXT ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.ContextFlags = CONTEXT_CONTROL;
    if (GetThreadContext(who, &ctx)) {
#ifdef _WIN64
        ip = (uintptr_t)ctx.Rip; sp = (uintptr_t)ctx.Rsp;
#else
        ip = (uintptr_t)ctx.Eip; sp = (uintptr_t)ctx.Esp;
#endif
        MEMORY_BASIC_INFORMATION mbi;
        if (sp && VirtualQuery((const void*)sp, &mbi, sizeof mbi) == sizeof mbi
            && mbi.State == MEM_COMMIT) {
            nwords = ((uintptr_t)mbi.BaseAddress + mbi.RegionSize - sp) / sizeof(uintptr_t);
            if (nwords > WORDS) nwords = WORDS;
            memcpy(words, (const void*)sp, nwords * sizeof(uintptr_t));
        }
    }
    ResumeThread(who);
    char where[200];
    stuck_where(ip, where, sizeof where);
    fprintf(stderr, "STUCK|the main thread is at %s\n", where[0] ? where : "an address in no module");
    char line[1200];
    size_t used = 0;
    int found = 0;
    line[0] = 0;
    for (size_t i = 0; i < nwords && found < CALLERS; i++) {
        MEMORY_BASIC_INFORMATION mbi;
        if (words[i] < 0x10000
            || VirtualQuery((const void*)words[i], &mbi, sizeof mbi) != sizeof mbi
            || mbi.State != MEM_COMMIT || mbi.Type != MEM_IMAGE
            || !(mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE
                                | PAGE_EXECUTE_WRITECOPY))) continue;
        stuck_where(words[i], where, sizeof where);
        if (!where[0]) continue;
        const int n = snprintf(line + used, sizeof line - used, "%s%s", found ? " " : "", where);
        if (n < 0 || (size_t)n >= sizeof line - used) break;
        used += (size_t)n;
        found++;
    }
    if (found) fprintf(stderr, "STUCK|code addresses on its stack, nearest first: %s\n", line);
}
#endif

int SDLCALL stuck_watch(void*)
{
    int last = SDL_AtomicGet(&g_stuckBeat);
    const char* lastStage = g_bootStage;
    Uint32 since = SDL_GetTicks(), next = (Uint32)g_stuckAfterMs;
    int reports = 0;
    for (;;) {
        SDL_Delay(250);
        const int beat = SDL_AtomicGet(&g_stuckBeat);
        const char* stage = g_bootStage;
        const Uint32 now = SDL_GetTicks();
        if (beat != last || stage != lastStage || !SDL_AtomicGet(&g_stuckArmed)) {
            if (reports)
                fprintf(stderr, "STUCK|over: the game moved again after %.1f s\n",
                        (double)(now - since) / 1000.0);
            last = beat; lastStage = stage; since = now;
            next = (Uint32)g_stuckAfterMs; reports = 0;
            continue;
        }
        if (now - since < next || reports >= 4) continue;
        reports++;
        next = next * 2 + (Uint32)g_stuckAfterMs;
        fprintf(stderr, "STUCK|no engine tick and no frame for %.1f s, while: %s (engine frame %d)\n",
                (double)(now - since) / 1000.0, stage ? stage : "?", SDL_AtomicGet(&g_stuckFrame));
#ifdef _WIN32
        stuck_sample(g_stuckMain);
#endif
        fflush(stderr);
    }
    return 0;
}

void stuck_arm(bool on, const GameOpts* o)
{
    if (g_stuckAfterMs < 0) {
        if (!on || !o) return;
        const char* e = getenv("OPENCNC3D_STUCK_AFTER_MS");
        g_stuckAfterMs = (e && *e) ? (atoi(e) > 0 ? atoi(e) : 0)
                                   : (confine_automated(o) ? 0 : 10000);
    }
    if (!g_stuckAfterMs) return;
    stuck_beat();
    SDL_AtomicSet(&g_stuckArmed, on ? 1 : 0);
    static bool started = false;
    if (!on || started) return;
    started = true;
#ifdef _WIN32
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                         &g_stuckMain, THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT
                         | THREAD_QUERY_INFORMATION, FALSE, 0))
        g_stuckMain = NULL;
#endif
    SDL_Thread* t = SDL_CreateThread(stuck_watch, "stuckwatch", NULL);
    if (t) SDL_DetachThread(t);
    else fprintf(stderr, "STUCK|watch|no thread (%s): a stop will not be reported\n", SDL_GetError());
}

#ifdef _WIN32
#include <io.h>
static void __cdecl log_commit_quiet(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {}
#endif

extern "C" void game_log_commit(void)
{
    fflush(stdout);
    fflush(stderr);
#ifdef _WIN32
    const int fd = stderr ? _fileno(stderr) : -1;
    if (fd < 0) return;
    /* _get_osfhandle reports a closed descriptor through the invalid-parameter handler,
       which would end the process; it is quietened for the one call, as fatal_guard.h does */
    const _invalid_parameter_handler was = _set_invalid_parameter_handler(log_commit_quiet);
    const intptr_t os = _get_osfhandle(fd);
    _set_invalid_parameter_handler(was);
    if (os != -1 && os != -2 && GetFileType((HANDLE)os) == FILE_TYPE_DISK)
        FlushFileBuffers((HANDLE)os);
#else
    const int fd = stderr ? fileno(stderr) : -1;
    struct stat sb;
    if (fd >= 0 && fstat(fd, &sb) == 0 && S_ISREG(sb.st_mode))
        fsync(fd);
#endif
}

std::chrono::steady_clock::time_point g_exitT0;
bool g_exitT0Set = false;
const char* volatile g_exitStep = "start";

#ifdef _WIN32
enum { EXIT_WATCH_MS = 15000, EXIT_REPORT_MS = 3000 };
static HANDLE g_exitMain = NULL;
static DWORD WINAPI exit_report(LPVOID)
{
    const char* step = g_exitStep;
    fprintf(stderr, "APP|exit|stuck|step=%s|after=%u ms|the process is ended here\n",
            step ? step : "?", exit_ms());
    game_log_commit();
    stuck_sample(g_exitMain);
    game_log_commit();
    return 0;
}
/* THE REPORT RUNS ON A THREAD OF ITS OWN AND IS GIVEN EXIT_REPORT_MS, and the process is
   ended whether it finished or not. A main thread stopped inside a library's unload (the
   GL driver's, released by SDL_DestroyWindow) holds the loader lock, which the report's
   module lookups and even a new thread's start wait on; one stopped inside a write to the
   log holds the stream. Either would otherwise keep the watcher from ending anything. */
static DWORD WINAPI exit_watch(LPVOID)
{
    Sleep(EXIT_WATCH_MS);
    HANDLE r = CreateThread(NULL, 0, exit_report, NULL, 0, NULL);
    if (r) {
        WaitForSingleObject(r, EXIT_REPORT_MS);
        CloseHandle(r);
    }
    TerminateProcess(GetCurrentProcess(), 3);
    return 0;
}
#endif

extern "C" void game_exit_watch(void)
{
    if (g_exitT0Set) return;
    g_exitT0 = std::chrono::steady_clock::now();
    g_exitT0Set = true;
    fprintf(stderr, "APP|exit|begin\n");
#ifdef _WIN32
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(),
                         &g_exitMain, THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT
                         | THREAD_QUERY_INFORMATION, FALSE, 0))
        g_exitMain = NULL;
    HANDLE t = CreateThread(NULL, 0, exit_watch, NULL, 0, NULL);
    if (t) CloseHandle(t);
    else fprintf(stderr, "APP|exit|watch|no thread (error %lu): a stop will not be ended\n",
                 (unsigned long)GetLastError());
#endif
    game_log_commit();
}

extern "C" void game_exit_step(const char* step)
{
    g_exitStep = step;
    fprintf(stderr, "APP|exit|step=%s|ms=%u\n", step, exit_ms());
    game_log_commit();
}

/* EVERY ADVANCE GOES THROUGH HERE, so that anything which must act after the engine's own
   per-tick AI has exactly one place to live rather than six. */
bool brain_advance(uint64 player)
{
    stuck_beat();
    /* IN A MATCH, THE TURN COMES FIRST. The live loop has already run it (g_netArmed) and
       only advances when it has; every other caller, the scripted and shot paths, blocks
       here for it, because those paths advance in a loop of their own and a false from
       this function is how they stop. */
    if (nm_active()) {
        /* THE HOST HAS GONE AND THIS IS NOT THE HOST: end it here rather than waiting out
           the stall. In a star every link is a link to the host, so there is nothing left
           to wait for. Not once a verdict is in -- a host that quits to its own menu after
           the match is decided sends the same goodbye as one that walks out mid-game, and
           a player who had just won must be shown their own result instead.

           AND IT IS HERE, NOT ONLY IN THE LIVE LOOP, WHICH IS THE WHOLE POINT. The live
           loop is unreachable from --script: every scripted and shot path advances through
           THIS function and stops on a false. Put in the live loop alone, this check was
           invisible to the gate written to prove it -- the fourth time that trap has been
           sprung in this file, and the first time it was caught by the gate rather than by
           the director. */
        if (nm_host_gone() && !g_gameOver.valid) {
            net_fail_say(net_host_gone_why());
            return false;
        }
        if (!g_netArmed) {
            unsigned waited = 0;
            while (!net_pre_advance()) {
                if (nm_desynced()) {
                    fprintf(stderr, "net: DESYNC at frame %u, stopping\n", nm_desync_frame());
                    net_fail_say("THE MACHINES STOPPED AGREEING");
                    return false;
                }
                if (nm_host_gone() && !g_gameOver.valid) {
                    net_fail_say(net_host_gone_why());
                    return false;
                }
                if (++waited > 30000) {
                    fprintf(stderr, "net: no turn from the peer for 30 s, stopping\n");
                    net_fail_say("THE OTHER MACHINES WENT QUIET");
                    return false;
                }
                SDL_Delay(1);
            }
        }
        g_netArmed = 0;
        if (nm_desynced()) {
            fprintf(stderr, "net: DESYNC at frame %u, stopping\n", nm_desync_frame());
            net_fail_say("THE MACHINES STOPPED AGREEING");
            return false;
        }
        /* THE TURN IS SETTLED; NOW APPLY WHAT THIS TURN OWES. A departure takes effect on
           a turn the host named, so it has to land between the barrier and the engine's
           step, in that order, on every machine. */
        net_handle_departures();
        net_handle_surrenders();
        /* AND ANYTHING SAID SINCE THE LAST TICK. The live loop drains this every frame as
           well, for the player sitting in a dialog; here is what covers every OTHER path
           through the game, which is how the departure above came to have no gate for
           four days. Draining twice is free: the ring index only ever moves forward. */
        net_chat_service();
    }
    /* A NEW TICK IS A NEW SOUND WINDOW, and this is the only place in the program that
       knows the window moved. Every effect the advance raises comes back through ev_cb
       before the next block of audio is rendered, so copies of one clip raised here start
       at the same sample and sum coherently; the audio engine caps how many of one clip
       may do that, and it counts starts per window rather than voices in flight so the
       answer does not depend on whether anything is draining the mixer. Before the
       advance, not after: the events are raised inside it. */
    cnc_audio_begin_tick(g_au);
    const bool alive = BrainAdvance(player);
    if (alive) rly_after_advance();   /* the race's count of the brain's frame (rally_mod.h) */
    if (alive) { g_fundsTick++; funds_cue_try(); }   /* a held "Insufficient funds" */
    if (g_checkLocalDefeat) {
        g_checkLocalDefeat = false;
        // The message may name an opponent. Read the local house's own defeat flag.
        struct { CNCPlayerInfoStruct info; unsigned char padding[64]; } state = {};
        if (BrainGetState && BrainGetState(GAME_STATE_PLAYER_INFO, 0,
                reinterpret_cast<unsigned char*>(&state.info), sizeof state) && state.info.IsDefeated) {
            shroud_reveal(1);
            sb_set_spectator(1);
            printf("MATCHMSG|defeat-reveal|seat=%d\n", nm_seat());
        }
    }
    cheat_post_advance();
    return alive;
}
