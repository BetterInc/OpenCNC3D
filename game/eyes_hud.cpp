/* eyes_hud.cpp -- chat, health bars and labels over units.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int g_cheatFogApplied = -1;

void cheat_fog_sync(void)
{
    const int want = g_cheats.on[DOPT_CH_FOG] ? 1 : 0;
    if (g_cheatFogApplied == want)
        return;
    /* --noshroud already turned it off from the command line; do not turn it back on
       underneath somebody who asked for that. */
    if (!g_shroudCLIOff)
        g_shroudOn = want;
    g_cheatFogApplied = want;
}

void cheat_show(const char* scenario)
{
    if (g_editOn) return;        /* same modal trap as opt_show */
    /* NOT IN A NETWORK MATCH, WITHOUT EXCEPTION. Every switch on that page
       moves one machine's world and not the other's, which is a desync by another name;
       the fair version of a cheat in a match is a lobby rule that travels. The page does
       not open, and the three script doors below refuse for the same reason, so a gate
       cannot arm a switch this key cannot. */
    if (nm_active()) {
        printf("CHEAT|menu|REFUSED, this is a network match\n");
        fflush(stdout);
        return;
    }
    cheat_defaults_once();
    g_cheatsArmed = true;
    dopt_open_cheats(&g_optState, g_dbPack);
    g_optState.scenario = scenario;
    g_optState.version = "OpenCNC3D";
    dopt_set_cheats(&g_optState, &g_cheats);
    dopt_set_cheats_locked(&g_optState, nm_active());   /* redundant under the refusal above */
    /* AND WHAT KIND OF GAME IT IS, on the same footing: a match renames the row that ends
       it, and a player who has already resigned can only leave. Both a Skirmish and a
       network match count, because both are games with other commanders in them. */
    dopt_set_match(&g_optState, g_skirmishRunning ? 1 : 0, g_surrendered);
    dopt_bind_cheats(&g_optState, cheat_apply);
    g_optOnTitle = false; g_optEnhanced = game_enhanced_menu_enabled() != 0; em_reset(); g_optOpen = true;
    SDL_ShowCursor(SDL_DISABLE);
    cur_lock(MOUSE_NORMAL);
}

void opt_show(const char* scenario)
{
    /* NOT OVER THE EDITOR. Once g_optOpen is set it sits above the mouse branch in the
       event chain and swallows every button event, so the editor panel goes completely
       dead -- and ESC is the first key anyone presses. The only ways out are Resume and
       Abort, and Abort quits, discarding unsaved edits. Same reason draw_cam_hud stands
       down in edit mode. */
    if (g_editOn) return;
    /* The settings are the PLAYER'S and they outlive a mission, like the camera mode.
       They are seeded once from whatever the engine is actually set to, so the first
       time the dialog opens the sliders show the truth instead of snapping everything
       to zero, which is exactly what a zeroed struct plus dopt_bind's immediate apply
       would do.

       UNLESS THE SHELL ALREADY RESTORED THEM from the player's own settings file, which
       is what g_optSeeded already being true means by the time this runs. Reseeding then
       would throw away the very thing that file exists to carry, and the player would
       watch their remembered speed snap back to 3 the first time they pressed ESC.
       The other order matters just as much: with NO file the seed below still runs, so a
       launch carrying --musicvol or --soundvol still shows the volume it is actually
       playing at. */
    static bool seeded = false;
    if (!seeded && !g_optSeeded) {
        dopt_settings_init(&g_optState.set);
        if (g_au) {
            /* THE UNDUCKED LEVEL, not the live one. The DATABASE page fades the music
               down a quarter and back up over a second and a half, and the fade back up
               OUTLIVES the page. A player who closes the codex and presses ESC inside
               that second and a half would otherwise have the half-restored volume read
               off the mixer and written into their Sound Controls slider as if they had
               set it there -- their music setting quietly lowered by a screen that is
               supposed to leave it alone. codex_music_ceiling() is the level the fade is
               climbing back to, and when no duck has ever happened it IS the mixer. */
            g_optState.set.music = codex_music_ceiling() * DOPT_VOL_TOP / 255;
            g_optState.set.sound = cnc_audio_get_sound_volume(g_au) * DOPT_VOL_TOP / 255;
            g_optState.set.speech = g_optState.set.sound;
        }
        /* LAST, NOT FIRST. It used to be set before the block above, and the moment
           codex_music_ceiling() started being called in there that became a bug: the
           ceiling asks whether the slider has been seeded, saw the flag already true,
           and handed back the DEFAULT dopt_settings_init had just written instead of
           the mixer's real level. The seed then wrote that default straight back, so
           the music slider pinned to its default on first open and a --musicvol on the
           command line was thrown away. Nothing inside the block reads the flag. */
        g_optSeeded = true;
    }
    seeded = true;
    /* Whatever the block ended up holding is now the baseline the write compares against,
       so opening this dialog and closing it again writes nothing. A no-op when nothing is
       being remembered, and when the shell restored a file it has already been taken. */
    opt_controls_baseline();
    dopt_open(&g_optState, g_dbPack);
    dopt_set_n64_unavailable(&g_optState, g_raModule ? 1 : 0);
    g_optState.scenario = scenario;
    g_optState.version = g_raModule ? "RED ALERT 3D" : "OpenCNC3D";
    /* RESTATE has the mission's briefing, and offers the movie only when there is a
       player to run it and a file to play: 1995's own rule for the Video button
       (scenario.cpp:797-803), with "no player" counting as "no file". Set after
       dopt_open, which runs the layout the box is measured in. */
    dopt_set_briefing(&g_optState, g_briefText,
                      (g_moviePlay && brief_video_name()[0]) ? 1 : 0);
    dopt_layout(&g_optState, g_dbPack);
    /* THE SLOT DIALOG's rows come from the index this file owns, and a new save's
       field opens on the mission and how far into it the player is, in minutes of
       engine time (15 ticks a second is the engine's own clock, TIMER_SECOND). The
       player types over it. Saving a skirmish is refused by game_save_slot, and the
       button is greyed here for the same reason so the refusal is seen before the
       click. */
    dopt_bind_slots(&g_optState, g_skirmishRunning ? NULL : opt_slot_rows);
    {
        char d[48];
        snprintf(d, sizeof d, "%s %d min", g_bootScen, g_engineFrame / (15 * 60));
        dopt_slots_default(&g_optState, d);
    }
    /* WHAT KIND OF GAME THIS IS, every time the dialog opens. A match renames the row
       that ends it to SURRENDER, and once this player has resigned that row becomes
       LEAVE MATCH: both a Skirmish and a network match count, because both are games
       with other commanders in them. */
    dopt_set_match(&g_optState, g_skirmishRunning ? 1 : 0, g_surrendered);
    dopt_bind(&g_optState, NULL, opt_apply_settings);
    lang_install_hooks();
    /* Seed the checkboxes from what the chain is ACTUALLY set to before binding, or the
       bind's immediate apply would push a zeroed struct into it and switch the picture
       off the first time anybody opened the pause menu. */
    {
        DOPT_Visuals v;
        memset(&v, 0, sizeof v);
        vis_from_fx(&v);
        dopt_set_visuals(&g_optState, &v);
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
    /* The score list, rebuilt on every open so it reflects whatever the audio engine
       actually has, and seeded with the row that is sounding right now. */
    jb_build_list();
    dopt_set_tracks(&g_optState, g_jbTracks.empty() ? NULL : &g_jbTracks[0],
                    (int)g_jbTracks.size(), jb_playing_row());
    dopt_bind_jukebox(&g_optState, opt_jukebox);
    g_optOnTitle = false; g_optEnhanced = game_enhanced_menu_enabled() != 0; em_reset(); g_optOpen = true;
    SDL_ShowCursor(SDL_DISABLE);
    /* 1995 shows the plain arrow over a modal dialog, and LATCHES it there:
       conquer.cpp:216-220 is Override_Mouse_Shape(MOUSE_NORMAL, false) / Options.Process()
       / Revert_Mouse_Shape. A bare cur_set survived exactly one frame here, because
       update_cursor runs every frame with no g_optOpen guard and re-picks the map under
       the pointer -- which is why the project owner saw the move (and, over his own MCV, the deploy)
       cursor on the pause menu. Every exit from the dialog calls cur_unlock. */
    cur_lock(MOUSE_NORMAL);
    /* The brain's own Frame counter goes out with this line, and with OPTIONS|abort
       below, because the pause gate's whole question is "did the world advance while
       the dialog was up". Asking that as a tick COUNT over a wall-clock sleep is what
       made G13 fail on a machine that was also compiling: a starved renderer produces
       fewer frames and the count fell out of its band with nothing wrong. Two frame
       numbers and a subtraction answer the same question and cannot be starved. */
    printf("OPTIONS|open|frame=%d\n", g_engineFrame);
    fflush(stdout);
}

/* Did this click land on the radar, and if so, where does it want the camera?
   The rectangle comes from minimap_layout, which derives it from the DOS radar hole, so
   the pixels that are clickable are exactly the pixels that were plotted. */
bool minimap_hit(float col, float row, int fbw, int fbh, float* wx, float* wz)
{
    if (!sb_radar_shown()) return false;
    minimap_layout(fbw, fbh);
    if (g_mmW <= 0) return false;
    if (col < g_mmX || col >= g_mmX + g_mmW || row < g_mmY || row >= g_mmY + g_mmH)
        return false;
    *wx = (float)g_mapX + (col - (float)g_mmX) / g_mmScale;
    *wz = (float)g_mapY + (row - (float)g_mmY) / g_mmScale;
    return true;
}

/* THE RADAR TAKES ORDERS, ON THE LEFT BUTTON. 1995 does the same and the code is
   RadarClass::Radar_Activate's click handler (radar.cpp:1427-1515): with something
   selected a LEFTPRESS runs Mouse_Left_Release -- the order -- and only an EMPTY
   selection makes the press a Set_Tactical_Position jump. This build already puts every
   order on the left button (see the note over ui_click_action), so the radar follows the
   same split rather than inventing a second grammar for one control.

   Returns false when there is no order in this press, and the caller then jumps the
   camera exactly as it always did. Two cases say false:
     - nothing selected, which is 1995's own else arm;
     - a latched Repair or Sell, which is a structure mode and not a selection. Walking
       the radar to the building you mean to sell must not drop the latch, and dropping
       it is what ui_order_at's head does, which is right for a click on the map and
       wrong for this one.

   No pick and no modifier keys. The radar has no silhouette to aim at, so the cell is
   the whole answer and the probe reports whatever the engine finds standing in it; and
   the special-key flags are already zero, because ui_order_at is the only thing that
   ever sets them and it restores them on its way out. The engine stays the authority:
   INPUT_REQUEST_COMMAND_AT_POSITION is the same door ui_order_at uses, and
   OpenCNC3D_Cell_To_Pixel refuses a cell the engine's own view would reject rather than
   handing it a hopeful pixel. */
bool minimap_order(float wx, float wz)
{
    if (!BrainInput || g_selCount == 0) return false;
    if (g_sbRepairOn || g_sbSellOn || g_sbPowerOn)     return false;

    const int cx = (int)floorf(wx), cy = (int)floorf(wz);
    int px, py;
    if (!engine_pixels_for_cell(cx, cy, &px, &py)) {
        printf("MINIMAP|order|cell=%d,%d|REJECTED by the engine view\n", cx, cy);
        return true;                  /* it was an order, and it failed; not a jump */
    }
    const int probe = BrainProbe ? BrainProbe(px, py) : -1;
    BrainInput(INPUT_REQUEST_COMMAND_AT_POSITION, 0, 0, px, py, 0, 0);
    /* The probe read exactly as ui_order_at reads it, and for the same reasons: the
       probe is shroud-blind so an order into shroud is a real move whatever it said,
       and a selection of pure buildings is exempt from that exemption because a
       structure moves nowhere. ACTION_NONE 0, ACTION_NOMOVE 2, ACTION_ATTACK 5,
       CUR_ACTION_NO_DEPLOY 21. */
    const bool vis = cell_is_visible(cx, cy);
    const bool refused = (vis || selection_is_buildings())
                       && (probe == 0 || probe == 2 || probe == 21);
    const bool attack = vis && probe == 5;
    if (g_orderMarksOn)
        add_order_mark(cx, cy, refused ? 2 : (attack ? 1 : 0));
    if (refused && probe == 21) say_cannot_deploy();
    printf("MINIMAP|order|cell=%d,%d|enginepx=%d,%d|probe=%d|%s%s\n",
           cx, cy, px, py, probe,
           refused ? (probe == 2 ? "REFUSED(nomove)" : "REFUSED(none)")
                   : (attack ? "ATTACK" : "MOVE"),
           vis ? "" : "|shroud");
    return true;
}

void chat_say(int tick, unsigned colour, const char* fmt, ...)
{
    ChatLine c;
    va_list ap;
    c.tick = tick;
    c.colour = colour;
    va_start(ap, fmt);
    vsnprintf(c.text, sizeof c.text, fmt, ap);
    va_end(ap);
    g_chat.push_back(c);
    /* The cap and the row count are the SAME number on purpose: see the header. */
    while (g_chat.size() > (size_t)CHAT_ROWS) g_chat.erase(g_chat.begin());
}

/* A REFUSED DEPLOY SAYS SO IN WORDS. The engine answers an MCV that cannot unfold where
   it stands with ACTION_NO_DEPLOY and its only feedback is Speak(VOX_DEPLOY)
   (foot.cpp), whose clip audio.cpp names "cannot deploy here". That voice is not played
   here, so the refusal was a red ring and nothing else, and the usual cause, the
   player's own escort standing on the 3x3 pad, was invisible. The line goes in the
   match pane under OPTIONS, the same place and the same white as the match's other
   news, in every game mode and not only a match.

   ONE LINE FOR A BURST OF CLICKS. A player who does not understand the refusal clicks
   again, and ten identical rows would push the chat out of the pane; a repeat inside
   the line's own life refreshes its age instead of adding another. Presentation only:
   the order already went to the engine, which stays the authority. */
void say_cannot_deploy(void)
{
    static const char kLine[] = "CANNOT DEPLOY HERE";
    printf("MATCHMSG|nodeploy|tick=%d\n", g_engineFrame);
    fflush(stdout);
    if (!g_chat.empty() && !strcmp(g_chat.back().text, kLine)
        && g_engineFrame - g_chat.back().tick < CHAT_LIFE_TICKS) {
        g_chat.back().tick = g_engineFrame;
        return;
    }
    chat_say(g_engineFrame, 0xFFFFFFu, "%s", kLine);
}

int  g_feedTick0 = -1;

void feed_reset(void)
{
    g_feed.clear();
    g_feedGone.assign(g_triggers.size(), 0);
    g_feedTick0 = -1;
    g_chat.clear();
    /* A NEW MISSION IS NOT STILL SHOWING THE LAST ONE'S ENDING. Both of these outlive a
       mission otherwise: the map would open fully revealed and the next verdict would
       think its reveal had already run. */
    g_verdictRevealMs = -1.0;
    g_surrendered = 0;
    g_surrSeats = 0;
    shroud_reveal(0);
    sb_set_spectator(0);
}

void feed_add(int tick, unsigned colour, const char* fmt, ...)
{
    FeedLine f;
    f.tick = tick;
    f.colour = colour;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(f.text, sizeof f.text, fmt, ap);
    va_end(ap);
    g_feed.push_back(f);
    /* A rolling window: the last dozen are what you are watching, and an unbounded
       list in a half-hour mission is a memory leak with a view. */
    if (g_feed.size() > 64) g_feed.erase(g_feed.begin());
}

void feed_service(int frame)
{
    if (!g_feedOn || g_editOn || !BrainTriggerInfo) return;
    if (g_feedTick0 < 0) {
        g_feedTick0 = frame;
        if (g_feedGone.size() != g_triggers.size())
            g_feedGone.assign(g_triggers.size(), 0);
    }
    const int t = frame - g_feedTick0;
    for (size_t i = 0; i < g_triggers.size() && i < g_feedGone.size(); i++) {
        if (g_feedGone[i]) continue;
        if (BrainTriggerInfo(g_triggers[i].name, 0, 0, 0, 0)) continue;
        g_feedGone[i] = 1;
        const EditTrigger& r = g_triggers[i];
        /* A carrier reports through its Enhanced rule, which says what actually decided
           to fire it. Reporting both puts two lines on the same tick for one event, and
           the carrier's own line would read "never -> ..." because its event is None. */
        {
            bool carried = false;
            for (size_t k = 0; k < g_enh.size() && !carried; k++)
                if (!strcasecmp(g_enh[k].carrier, r.name)) carried = true;
            if (carried) continue;
        }
        feed_add(t, EUI_CYAN, "%s   %s -> %s%s%s", r.name,
                 TRIG_EVENT_HUMAN[r.event], TRIG_ACTION_HUMAN[r.action],
                 (trig_action_has_team(r.action) && r.team[0] &&
                  strcasecmp(r.team, "None")) ? "  " : "",
                 (trig_action_has_team(r.action) && r.team[0] &&
                  strcasecmp(r.team, "None")) ? r.team : "");
    }
    /* Enhanced rules report themselves: the evaluator knows the tick exactly. */
    for (size_t i = 0; i < g_enh.size(); i++) {
        if (g_enh[i].firedAt < 0) continue;
        bool told = false;
        for (size_t k = 0; k < g_feed.size() && !told; k++)
            if (g_feed[k].tick == g_enh[i].firedAt &&
                !strncmp(g_feed[k].text, g_enh[i].name, strlen(g_enh[i].name))) told = true;
        if (told) continue;
        feed_add(g_enh[i].firedAt, EUI_GREEN, "%s   ENHANCED %s of %d -> %s",
                 g_enh[i].name, g_enh[i].all ? "ALL" : "ANY", g_enh[i].nclause,
                 g_enh[i].carrier[0] ? g_enh[i].carrier : "nothing");
    }
}

bool g_chatEntry = false;
char g_chatBuf[NM_CHAT_MAX];

void chat_open(void)
{
    /* ONLY IN A MATCH, and never on top of another modal. The editor, the options
       dialog, the codex and the tuning panel all own the keyboard when they are up, and
       a scenario that has already been decided has nobody left to talk to. */
    if (!nm_active() || g_editOn || g_optOpen || g_chatEntry) return;
    g_chatEntry = true;
    g_chatBuf[0] = '\0';
    /* MANDATORY. The lobby stops text input on its way out, so the game starts with it
       off and SDL_TEXTINPUT never arrives until somebody asks for it. */
    SDL_StartTextInput();
}

void chat_close(bool send)
{
    if (send && g_chatBuf[0]) {
        /* nm_chat_say echoes locally and puts it on the wire; the drawer reads the
           echo back through the same path every other peer's line arrives on, so the
           speaker sees their own line in the same colour and order everybody else does. */
        nm_chat_say(g_chatBuf);
    }
    g_chatBuf[0] = '\0';
    g_chatEntry = false;
    SDL_StopTextInput();
}

/* THE PLAYER'S PANE: ten rows, stacked downwards from under the OPTIONS plate. No box
   and no header, because this is not an instrument. */
void draw_chat_feed(int fbw, int fbh)
{
    if (g_editOn) return;
    if (g_chat.empty() && !g_chatEntry) return;
    sb_layout(fbw, fbh);
    {
        const float S = g_sb.GunPlayers ? (float)sb_gun_layout(fbw, fbh).scale : (float)sb_scale();
        const float rowH = 12.0f * S;
        const float x = 6.0f * S;
        float y = sb_chrome_bottom() + 4.0f * S;
        const int n = (int)g_chat.size() > CHAT_ROWS ? CHAT_ROWS : (int)g_chat.size();
        int i;
        begin_overlay(fbw, fbh);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        for (i = 0; i < n; i++) {
            const ChatLine& c = g_chat[g_chat.size() - n + i];
            const float r = ((c.colour >> 16) & 255) / 255.0f;
            const float g = ((c.colour >> 8) & 255) / 255.0f;
            const float b = (c.colour & 255) / 255.0f;
            sb_text(x, y + i * rowH, c.text, S, r, g, b);
        }
        if (g_chatEntry) {
            /* The line being typed sits under the ten, in this player's own colour, so
               you can see who you are about to speak as. */
            char line[160];
            const unsigned mine = nm_active() ? net_seat_rgb(nm_seat()) : 0xFFFFFFu;
            const float r = ((mine >> 16) & 255) / 255.0f;
            const float g = ((mine >> 8) & 255) / 255.0f;
            const float b = (mine & 255) / 255.0f;
            const float ey = y + n * rowH;
            snprintf(line, sizeof line, "%s: %s", chat_my_name(), g_chatBuf);
            sb_text(x, ey, line, S, r, g, b);
            /* AN UNDERSCORE THAT BLINKS ON THE ENGINE'S CLOCK, not the wall's: about
               half a second at the standard rate, it holds still in a stopped world,
               and a screenshot gate can reproduce it. */
            if (((g_engineFrame / 8) & 1) == 0) {
                const float cx = x + sb_text_w(line, S);
                sb_rect(cx, ey + 9.0f * S, cx + 5.0f * S, ey + 10.0f * S, r, g, b, 1.0f);
            }
        }
        glDisable(GL_BLEND);
        end_overlay();
    }
}

void draw_script_feed(int fbw, int fbh)
{
    if (!g_feedOn || !g_feedShow || g_editOn) return;
    const float S = fbh > 1400 ? 2.0f : 1.0f;
    const int MAXROWS = 12;
    const int n = (int)g_feed.size() > MAXROWS ? MAXROWS : (int)g_feed.size();
    const float rowH = 14.0f * S;
    /* Sized to the longest line it is about to draw. A fixed width looked fine until a
       rule with a long action name and a team name ran straight out of the box. */
    float widest = sb_text_w("SCRIPT   00 FIRED   F7 HIDES", S);
    for (int i = 0; i < n; i++) {
        const FeedLine& f = g_feed[g_feed.size() - n + i];
        char probe[128];
        snprintf(probe, sizeof probe, "%d:%02d  %s", f.tick / 900, (f.tick / 15) % 60,
                 f.text);
        const float pw = sb_text_w(probe, S);
        if (pw > widest) widest = pw;
    }
    const float w = widest + 14.0f * S;
    const float h = 22.0f * S + (n ? n : 1) * rowH;
    const float x = 8.0f * S;
    /* Bottom left: the sidebar owns the right edge and the camera readout the top. */
    const float y = (float)fbh - h - 8.0f * S;

    begin_overlay(fbw, fbh);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    sb_rect(x, y, x + w, y + h, 0.03f, 0.05f, 0.07f, 0.78f);
    sb_frame(x, y, x + w, y + h, 0.35f, 0.45f, 0.55f, 0.45f);
    char hd[64];
    snprintf(hd, sizeof hd, "SCRIPT   %d FIRED   F7 HIDES", (int)g_feed.size());
    sb_text(x + 6.0f * S, y + 5.0f * S, hd, S, 0.55f, 0.62f, 0.70f);
    if (!n) {
        sb_text(x + 6.0f * S, y + 20.0f * S, "nothing yet", S, 0.40f, 0.45f, 0.50f);
    }
    for (int i = 0; i < n; i++) {
        const FeedLine& f = g_feed[g_feed.size() - n + i];
        char line[128];
        snprintf(line, sizeof line, "%d:%02d  %s", f.tick / 900, (f.tick / 15) % 60,
                 f.text);
        const float r = (((f.colour) >> 16) & 255) / 255.0f;
        const float g = (((f.colour) >> 8) & 255) / 255.0f;
        const float b = ((f.colour) & 255) / 255.0f;
        sb_text(x + 6.0f * S, y + 20.0f * S + i * rowH, line, S, r, g, b);
    }
    glDisable(GL_BLEND);
    end_overlay();
}

int g_camHud = 0;

void draw_cam_hud(int fbw, int fbh)
{
    /* The editor owns the title bar this would draw into, and a camera readout is a
       renderer-debugging tool, not something a mission author needs. */
    if (g_editOn) return;
    char l1[80], l2[80];
    float br, bg, bb;
    if (g_camMode == CAM_N64) {
        br = 0.10f; bg = 0.22f; bb = 0.42f;
        snprintf(l1, sizeof(l1), "CAM N64  PERSPECTIVE");
        snprintf(l2, sizeof(l2), "FOV%.0f YAW%.0f PITCH%.1f DIST%.0f  C=OLD",
                 cam_fovy_deg(), g_camYaw * 180.0f / (float)M_PI + 0.0f,
                 n64_pitch() * 180.0f / (float)M_PI, g_dist);
    } else {
        br = 0.36f; bg = 0.22f; bb = 0.04f;
        snprintf(l1, sizeof(l1), "CAM OLD  ORTHOGRAPHIC");
        snprintf(l2, sizeof(l2), "YAW45 PITCH26.6 ZOOM%.1fPX  C=N64", g_zoom);
    }

    begin_overlay(fbw, fbh);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const float w = 8.0f + (sb_text_w(l2, 1.0f) > 0.0f ? sb_text_w(l2, 1.0f) : 300.0f);
    sb_rect(8.0f, 8.0f, 8.0f + w, 46.0f, br, bg, bb, 0.82f);
    sb_frame(8.0f, 8.0f, 8.0f + w, 46.0f, 1.0f, 1.0f, 1.0f, 0.35f);
    sb_text(12.0f, 11.0f, l1, 1.0f, 1.0f, 1.0f, 1.0f);
    sb_text(12.0f, 26.0f, l2, 1.0f, 0.82f, 0.86f, 0.92f);
    glDisable(GL_BLEND);
    end_overlay();
}

/* The blanket's overhang ring lies OUTSIDE the terrain, so cell_shown() says no for it
   and the ring would be clipped away again. Admit a cell that merely TOUCHES a drawn
   one, which is exactly the ring and nothing more. */
int shroud_shown_ring_cb(int x, int y)
{
    /* The view cull applies to the blanket for the same reason it applies to the
       ground: at the 128 ceiling the blanket is 16k more per-cell quads. A blanket
       cell the box proves off screen covers no drawn pixel -- the terrain under it
       was culled by the SAME box with the SAME margin -- so the seal the ring
       guarantees at the drawn edge is preserved wherever that edge is visible. */
    if (!cell_in_view(x, y))
        return 0;
    return cell_shown(x, y) || cell_shown(x - 1, y) || cell_shown(x + 1, y)
        || cell_shown(x, y - 1) || cell_shown(x, y + 1);
}

/* The cells cell_in_view admits, as the rectangle they make inside [*x0,*x1) x [*y0,*y1).
   The test is a box, one condition on x and one on y, so what it admits is a rectangle;
   each axis is asked with the other half of the box opened out to every cell. */
void shroud_view_rect_cb(int* x0, int* y0, int* x1, int* y1)
{
    if (!g_cullOn || !g_cullValid || !g_clip_to_map)
        return;
    const float lo = -1e30f, hi = 1e30f;
    const float m = CELL_VIEW_MARGIN;
    while (*x0 < *x1 && !cell_in_box(*x0, 0, m, g_cullX0, g_cullX1, lo, hi)) (*x0)++;
    while (*x1 > *x0 && !cell_in_box(*x1 - 1, 0, m, g_cullX0, g_cullX1, lo, hi)) (*x1)--;
    while (*y0 < *y1 && !cell_in_box(0, *y0, m, lo, hi, g_cullZ0, g_cullZ1)) (*y0)++;
    while (*y1 > *y0 && !cell_in_box(0, *y1 - 1, m, lo, hi, g_cullZ0, g_cullZ1)) (*y1)--;
}

int    g_shroudPerfOn = 0;
double g_shroudLastMs = 0.0;

void shroud_dispatch_draw(void)
{
    Uint64 t0 = 0;
    if (g_shroudEditorOff)
        return;                    /* the editor draws no blanket, see shroud_mod.h */
    if (!g_shroudRimOn && (!g_shroudOn || g_shroudRevealed))
        return;                    /* otherwise the rim alone is drawn, see shroud_is_rim */
    if (g_shroudPerfOn) { glFinish(); t0 = SDL_GetPerformanceCounter(); }
    /* Clip the blanket to the rect + margin, exactly the cells the terrain
       draws (cell_shown): a blanket over never-drawn out-of-rect cliffs was
       the black-wedge artifact at the frame edges. */
    {
        /* +1: ONE RING PAST the drawn terrain on every side. The blanket rides above
           the ground it covers, so clipping it to exactly the terrain's own range left
           the outermost strip of ground uncovered and lit -- see the note in
           shroud_draw_soft. The ring cells are off the shroud grid, report HIDDEN, and
           draw as plain opaque black core quads: 2*(w+h)+4 extra quads. */
        const int m = g_terrainMargin + 1;
        int sx0 = g_mapX - m, sy0 = g_mapY - m;
        int sx1 = g_mapX + g_mapW + m, sy1 = g_mapY + g_mapH + m;
        if (sx0 < -1) sx0 = -1;
        if (sy0 < -1) sy0 = -1;
        /* Red Alert's map is its own, up to 128 cells, not the placeholder pack's grid */
        const int gw = g_raModule ? C3D_MAP_MAX : g_gridW, gh = g_raModule ? C3D_MAP_MAX : g_gridH;
        if (sx1 > gw + 1) sx1 = gw + 1;
        if (sy1 > gh + 1) sy1 = gh + 1;
        if (g_shroudSoft) {
            /* What the blanket's vertices are made of besides the shroud: the ring's
               rectangle, and every input of shroud_ground_y (terrain_y's corners, pads,
               relief lift and water plane, and the holes). */
            const float tb = g_terrainBase;
            const unsigned key[] = {
                (unsigned)g_clip_to_map, (unsigned)g_mapX, (unsigned)g_mapY,
                (unsigned)g_mapW, (unsigned)g_mapH, (unsigned)g_terrainMargin,
                (unsigned)g_raModule, (unsigned)g_gridW, (unsigned)g_gridH,
                g_groundGen, g_padEpoch, terrain_surface_generation(), water_plane_epoch(),
                g_cellHolesGen, shroud_key_bits(tb), ra3d_flat_ground() ? 1u : 0u,
                g_pack.corner.empty() ? 1u : 0u, g_shroudGroundY == shroud_ground_y ? 1u : 0u
            };
            shroud_draw_soft(sx0, sy0, sx1, sy1, shroud_ring_cb, shroud_view_rect_cb,
                             shroud_in_view_cb, key, (int)(sizeof key / sizeof key[0]));
        } else
            shroud_draw(sx0, sy0, sx1, sy1, shroud_shown_ring_cb);
    }
    if (g_shroudPerfOn) {
        glFinish();
        g_shroudLastMs = (double)(SDL_GetPerformanceCounter() - t0) * 1000.0
                         / (double)SDL_GetPerformanceFrequency();
    }
}

/* THE STRIP LENGTH OF A VEHICLE, AN AIRCRAFT OR A SHIP, as Dimensions().width in DOS
   pixels, or 0 for no strip. The health bar and the pip row both ask it, so the two
   strips can never part.

   Tiberian Dawn's comes from the cartridge model (cart_dimw_for_mesh), because its brain
   loads no DOS unit art and reports the same floor for every vehicle.

   RED ALERT HAS NO CARTRIDGE, and its brain draws the 1996 art, so the dump's dimw is the
   1996 sprite's own: UnitTypeClass::Dimensions, three quarters of the largest frame up to
   48 (18 for a Ranger or a Light Tank, 27 for a Medium Tank, 36 for a Mammoth Tank or an
   MCV), and 21 for every aircraft but the Badger. That is the length 1996's
   TechnoClass::Draw_It gives the bar, and the same range the cartridge's models give
   Tiberian Dawn's vehicles. A ship keeps none: VesselTypeClass::Dimensions answers 48 for
   every hull, which stood a selected Destroyer's bar two cells tall. */
int strip_dimw_vehicle(const SimObject& o)
{
    if (g_raModule)
        return o.kind == K_VESSEL ? 0 : o.dimw;
    const int mi = mesh_for(o);
    /* Not on the cartridge (the S.S.M. Launcher, the Visceroid): no length of its own to
       read, but the engine has the 1995 one. Without a bar a selected one showed no health
       at all. */
    if (mi < 0)
        return o.dimw;
    return cart_dimw_for_mesh(mi);
}

/* The decision loop, shared by the draw pass and hbdump so the dump can never claim a
   bar the frame did not draw. */
std::vector<HBar> collect_health_bars(int fbw, int fbh)
{
    std::vector<HBar> out;
    (void)fbw; (void)fbh;
    if (!g_hbOn)
        return out;
    const float hscale = hb_height_scale();
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind == K_TERRAIN || o.kind == K_OTHER)
            continue;                     /* trees and anims have no health bar */
        if (!visible(o))
            continue;
        if (!hb_wanted(o))
            continue;
        /* No dimw means a brain older than the export. Draw nothing rather than invent
           a length: a guessed bar is worse than no bar. */
        if (o.dimw <= 0)
            continue;
        /* BUILDINGS and INFANTRY: the brain's dimw is already the console's number.
           VEHICLES and AIRCRAFT: it is not -- see cart_dimw_for_mesh. Aircraft joined
           this arm in v0.6.0, when they first reached the renderer at all; the comment
           had named them since the health bar was written. */
        int dimw = o.dimw;
        /* (and Red Alert's: its vehicles and aircraft take the 1996 sprite's width, its
           ships none, see strip_dimw_vehicle) */
        if (o.kind == K_UNIT || o.kind == K_AIRCRAFT || o.kind == K_VESSEL) {
            dimw = strip_dimw_vehicle(o);
            if (dimw <= 0)
                continue;
        }
        const unsigned ratio = hb_ratio256(o.str, o.maxstr);
        /* The console truncates to whole DOS PIXELS before scaling, so the fill
           quantises in 1/24-cell steps -- and there is NO Bound(1,..) minimum: at zero
           health the fill really is zero, unlike the 1995 game's one-pixel sliver. */
        const float L = (float)dimw / 24.0f;
        float F = (float)((int)((float)ratio / 256.0f * (float)dimw)) / 24.0f;
        float T = L;
        if (hb_bold()) {
            T = std::max(L, o.kind == K_INFANTRY ? 0.85f : 1.1f);
            F = T * std::min(1.0f, (float)ratio / 256.0f);
        }
        HBar b;
        b.idx  = i;
        b.x1   = o.wx - L * 0.5f - hb_off();   /* the object's own left edge */
        b.x0   = b.x1 - hb_width(o);
        b.z    = o.wz + overlay_zoff(o);   /* Class->vtbl[+0x1C]; 0 for non-buildings */
        /* AIRBORNE: the cartridge lifts the strip by Altitude*10 leptons for
           RTTI_AIRCRAFT (ROM 0x17645C). Registered in known-gap notes as owed since the
           health bar was written, and unfixable until aircraft existed here. Without it
           an Orca's bar draws on the ground UNDER the aircraft instead of beside it.
           o.ylift stays: it is the LST deck height for a rider, a different lift. */
        b.yBot = terrain_y((b.x0 + b.x1) * 0.5f, b.z) + o.ylift + alt_lift(o);
        /* (shorter nearer in than the default zoom under Enhanced, hb_height_scale) */
        b.yFill = b.yBot + F * hscale;
        b.yTop  = b.yBot + T * hscale;
        out.push_back(b);
    }
    return out;
}

static void hb_quad(float x0, float y0, float x1, float y1, float z)
{
    if (x1 <= x0 || y1 <= y0) return;
    glVertex3f(x0, y0, z); glVertex3f(x1, y0, z); glVertex3f(x1, y1, z); glVertex3f(x0, y1, z);
}

/* Blocks on a dark plate. The one the health ends in is lit as far as it goes, so nothing
   of the measure is lost. No two quads overlap: they lie in one plane and write depth. */
static void hb_blocks(const HBar& b, unsigned ratio256, float ratio)
{
    float r = 0.28f, g = 1.0f, bl = 0.30f;                  /* hb_colour's thresholds */
    if (ratio256 < 0x3F)      { r = 1.0f; g = 0.16f; bl = 0.10f; }
    else if (ratio256 < 0x7F) { r = 1.0f; g = 0.86f; bl = 0.18f; }
    /* the gaps are the same on every bar; a slim one's sides are thinner, to leave it colour */
    const float L = b.yTop - b.yBot, k = hb_height_scale(), gap = 0.035f * k;
    const float e = std::min(gap, (b.x1 - b.x0) * 0.2f);
    const int   n = std::max(4, (int)(L / (HB_BLOCK * k) + 0.5f));
    const float step = (L - gap) / (float)n, lit = std::min(1.0f, std::max(0.0f, ratio)) * (float)n;
    glColor3f(0.02f, 0.02f, 0.02f);
    hb_quad(b.x0, b.yBot, b.x0 + e, b.yTop, b.z);
    hb_quad(b.x1 - e, b.yBot, b.x1, b.yTop, b.z);
    for (int i = 0; i <= n; i++)
        hb_quad(b.x0 + e, b.yBot + step * (float)i, b.x1 - e, b.yBot + step * (float)i + gap, b.z);
    for (int i = 0; i < n; i++) {
        const float y0 = b.yBot + step * (float)i + gap, y1 = b.yBot + step * (float)(i + 1);
        const float ym = y0 + (y1 - y0) * std::min(1.0f, std::max(0.0f, lit - (float)i));
        glColor3f(r, g, bl);
        hb_quad(b.x0 + e, y0, b.x1 - e, ym, b.z);
        glColor3f(0.05f + r * 0.17f, 0.05f + g * 0.17f, 0.05f + bl * 0.17f);
        hb_quad(b.x0 + e, ym, b.x1 - e, y1, b.z);
    }
}

void draw_health_bars(int fbw, int fbh)
{
    hb_hover_find(fbw, fbh);
    const std::vector<HBar> bars = collect_health_bars(fbw, fbh);
    if (bars.empty())
        return;
    /* The console's state: no texture, no shade, no lighting, no culling, depth tested
       AND written, opaque (render mode 0x00552038). */
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < bars.size(); i++) {
        const HBar& b = bars[i];
        const SimObject& o = g_objects[b.idx];
        float r, g, bl;
        hb_colour(hb_ratio256(o.str, o.maxstr), &r, &g, &bl);
        if (hb_bold()) {
            hb_blocks(b, hb_ratio256(o.str, o.maxstr), o.maxstr > 0 ? (float)o.str / (float)o.maxstr : 1.0f);
            continue;
        }
        if (b.yFill > b.yBot) {
            glColor3f(r, g, bl);
            glVertex3f(b.x0, b.yBot,  b.z);
            glVertex3f(b.x1, b.yBot,  b.z);
            glVertex3f(b.x1, b.yFill, b.z);
            glVertex3f(b.x0, b.yFill, b.z);
        }
        if (b.yTop > b.yFill) {
            glColor3f(0.0f, 0.0f, 0.0f);
            glVertex3f(b.x0, b.yFill, b.z);
            glVertex3f(b.x1, b.yFill, b.z);
            glVertex3f(b.x1, b.yTop,  b.z);
            glVertex3f(b.x0, b.yTop,  b.z);
        }
    }
    glEnd();
    glColor3f(1.0f, 1.0f, 1.0f);
}

bool   g_pipOn = true;
GLuint g_pipTex[2] = { 0, 0 };

void pip_upload_tiles(void)
{
    if (g_pipTex[0]) return;
    glGenTextures(2, g_pipTex);
    for (int t = 0; t < 2; t++) {
        unsigned char rgba[16 * 4];
        for (int i = 0; i < 16; i++) {
            const unsigned v = PIP_TILE[t][i];
            rgba[i * 4 + 0] = (unsigned char)((((v >> 11) & 31) * 255) / 31);
            rgba[i * 4 + 1] = (unsigned char)((((v >>  6) & 31) * 255) / 31);
            rgba[i * 4 + 2] = (unsigned char)((((v >>  1) & 31) * 255) / 31);
            rgba[i * 4 + 3] = (v & 1) ? 255 : 0;      /* one-bit alpha */
        }
        glBindTexture(GL_TEXTURE_2D, g_pipTex[t]);
        /* REPEAT is load bearing: one tile per pip comes from the t coordinate being a
           pip COUNT, exactly as the console's tMax = count<<11 does it. NEAREST because
           a 4x4 tile filtered is a smear. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    }
}

/* Shared by the draw pass and pipdump, so the dump can never claim a row the frame did
   not draw -- the same arrangement collect_health_bars has. */
std::vector<PipRow> collect_pip_rows(void)
{
    std::vector<PipRow> out;
    if (!g_pipOn)
        return out;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind == K_TERRAIN || o.kind == K_OTHER) continue;
        if (!visible(o)) continue;
        /* SKIP, do not draw an empty strip. maxpips 0 is "this type has no store", and
           InfantryTypeClass never overrides Max_Pips, so drawing it would put a hollow
           bar beside every rifleman. -1 is a brain older than the export. */
        if (o.maxpips <= 0) continue;
        if (!hb_pips_wanted(o)) continue;
        if (o.dimw <= 0) continue;
        int dimw = o.dimw;
        /* (by the health bar's own rule, so the two strips stay together) */
        if (o.kind == K_UNIT || o.kind == K_AIRCRAFT || o.kind == K_VESSEL) {
            dimw = strip_dimw_vehicle(o);
            if (dimw <= 0) continue;
        }
        int count = o.pips;
        if (count < 0) count = 0;
        if (count > o.maxpips) count = o.maxpips;

        const float L     = (float)dimw / 24.0f;         /* the health bar's length */
        const float pitch = 48.0f / 256.0f;              /* *0x80097AF4, in cells    */
        PipRow r;
        r.idx   = i;
        r.x1    = (o.wx - L * 0.5f) - hb_off() - hb_width(o); /* west of the health bar   */
        r.x0    = r.x1 - 48.0f / 256.0f;                 /* the pip is 48 wide too   */
        r.z     = o.wz + overlay_zoff(o);  /* the same offset, from the same helper */
        /* Same altitude lift as the health bar, from the same helper, so the two strips
           cannot end up at different heights beside one Orca. */
        r.yBot  = terrain_y((r.x0 + r.x1) * 0.5f, r.z) + o.ylift + alt_lift(o);
        r.yFill = r.yBot + (float)count * pitch;
        r.yTop  = r.yBot + (float)o.maxpips * pitch;
        r.count = count;
        r.max   = o.maxpips;
        out.push_back(r);
    }
    return out;
}

void draw_pip_rows(void)
{
    const std::vector<PipRow> rows = collect_pip_rows();
    if (rows.empty()) return;
    pip_upload_tiles();

    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    /* One-bit alpha, and the console's own threshold is 100/255. An alpha TEST rather
       than a blend is what makes the empty pip's core a hole in the depth buffer too,
       which is what the cartridge does. */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 100.0f / 255.0f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    for (int pass = 1; pass >= 0; pass--) {          /* 1 = full run, 0 = empty run */
        glBindTexture(GL_TEXTURE_2D, g_pipTex[pass]);
        glBegin(GL_QUADS);
        for (size_t i = 0; i < rows.size(); i++) {
            const PipRow& r = rows[i];
            const float y0 = pass ? r.yBot  : r.yFill;
            const float y1 = pass ? r.yFill : r.yTop;
            if (y1 <= y0) continue;
            /* t counts PIPS, which is what makes the 4x4 tile repeat once per pip. */
            const float t1 = pass ? (float)r.count : (float)(r.max - r.count);
            glTexCoord2f(0.0f, 0.0f);  glVertex3f(r.x0, y0, r.z);
            glTexCoord2f(1.0f, 0.0f);  glVertex3f(r.x1, y0, r.z);
            glTexCoord2f(1.0f, t1);    glVertex3f(r.x1, y1, r.z);
            glTexCoord2f(0.0f, t1);    glVertex3f(r.x0, y1, r.z);
        }
        glEnd();
    }

    glDisable(GL_ALPHA_TEST);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor3f(1.0f, 1.0f, 1.0f);
}

/* Shared by the draw pass and wrenchdump, the same arrangement collect_health_bars and
   collect_pip_rows have, so the dump can never claim a wrench the frame did not draw. */
std::vector<WrenchQuad> collect_wrenches(void)
{
    std::vector<WrenchQuad> out;
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_BUILDING)
            continue;                 /* the engine only ever sets these on a building */
        /* ONE BIT, and it is IsRepairing. o.wrench is the engine's fifteen-tick blink
           (BuildingClass::IsWrenchVisible) and it is deliberately not asked: a wrench
           that is hidden for fifteen ticks out of every thirty can never be seen to
           complete a revolution, and the turn was chosen over the blink. Everything else
           about the condition is the engine's own and unchanged -- IsRepairing goes false
           by itself at full strength and when the credits run out, so this stops when the
           repairing stops rather than on any timer here. */
        if (!o.repairing)
            continue;
        if (!visible(o))
            continue;
        /* No dimw means a brain older than that export. Draw nothing rather than invent
           an extent: a wrench in the wrong place is worse than no wrench. */
        if (o.dimw <= 0)
            continue;
        const float hw = (float)g_doscrateW[DOSCRATE_WRENCH] / DOSCRATE_CELL_PX * 0.5f;
        const float hh = (float)g_doscrateH[DOSCRATE_WRENCH] / DOSCRATE_CELL_PX * 0.5f;
        /* THE ART IS RESOLVED HERE, AT THE FIRST BUILDING THAT QUALIFIES, AND NOT ONE
           LINE EARLIER. c3d_wrench_mesh resolves the whole console cursor set on its
           first call and LATCHES the answer for the LIFETIME OF THE PROCESS. Asking it
           before there is anything to draw would resolve it against whatever pack
           happened to be loaded at that moment, and in the merged program at menu time
           that is no pack at all -- 0 of 14, latched, and the 3D pointer gone for the
           rest of the run. That is not hypothetical: it is the exact failure G59 was
           written for. Reaching this line means a repairing building is on screen, and
           no repairing building can exist before a mission is loaded. */
        const int wmesh = c3d_wrench_mesh();
        WrenchQuad q;
        q.idx = i;
        q.z   = o.wz + overlay_zoff(o);   /* the same offset the two strips take */
        /* THE LIFT IS THE LARGER OF TWO RULES.
           The footprint rule: the centre of the building's own extent, which is where
           the health bar and the pip row sit. o.ylift is the deck height a rider gets
           and is zero for every building; it is added anyway so this term cannot drift
           away from the health bar's, which adds it too.
           The roof rule: the building's roof read off its model, plus the height of the
           slab's underside above the wrench's own anchor, plus the clearance. On a
           building that is tall for its footprint the footprint rule puts the slab
           INSIDE the structure with its edge on the roofline, which reads as a wrench
           tucked behind the roof; this rule lifts it clear. Measured on the shipped
           pack: the Refinery goes from 1.208 to 1.251, the Weapons Factory from 1.208 to
           1.303, the Barracks stays at 0.8125 because its model's roof rule reads lower.
           Both terms are pure functions of the pack and the engine's dimw, so two runs
           print the same numbers and the sprite quad below takes the same lift. */
        q.top  = (wmesh >= 0) ? mesh_roof_y(mesh_for(o)) : 0.0f;
        q.base = (wmesh >= 0) ? mesh_body_base_y(wmesh) : 0.0f;
        const float footLift = o.ylift + (float)o.dimw / 24.0f * 0.5f;
        const float roofLift = (wmesh >= 0) ? q.top + q.base + WRENCH_CLEARANCE : 0.0f;
        q.lift = (roofLift > footLift) ? roofLift : footLift;
        const float yc = terrain_y(o.wx, q.z) + q.lift;
        q.x0 = o.wx - hw;
        q.x1 = o.wx + hw;
        q.y0 = yc - hh;
        q.y1 = yc + hh;
        out.push_back(q);
    }
    /* THE ART GUARD, and it asks about both kinds: CUR05 first because it is what ships,
       the 1995 sprite second because a pack baked before CUR05 existed still has it.
       Neither present means no wrench at all, announced once at load. The call is the
       latched one made above, so an empty list still never asks. */
    if (!out.empty() && c3d_wrench_mesh() < 0 && !g_doswrenchHave)
        out.clear();
    return out;
}

void draw_repair_wrenches(void)
{
    const std::vector<WrenchQuad> qs = collect_wrenches();
    if (qs.empty()) return;

    /* ---- THE CARTRIDGE'S OWN WRENCH ------------------------------------------------
       One call per building into the very function the pointer uses, so the model, the
       spin, the shading flags and the two passes are shared rather than copied. The three
       trailing arguments are the whole difference: the building's own lift instead of the
       pointer's ground nudge; drawn over everything with the depth TEST defeated (this is
       drawn over a structure taller than itself, so a depth-tested wrench would be an
       invisible one) but its depth WRITTEN, so the Enhanced light pass shades the slab
       as the slab and not as the roof behind it -- the enum in c3d_draw_one says why; and
       the ground-marker triangle off -- see c3d_draw_one for why that marker means
       something over ground and nothing over a roof. Writing depth here is safe because
       this is the last world pass of the frame: nothing drawn after it is depth tested,
       so the slab's footprint in the buffer can hide nothing. */
    const int wmesh = c3d_wrench_mesh();
    if (wmesh >= 0) {
        const int frame = wrench_anim_frame();
        g_wrenchDrawn.clear();
        glColor3f(1.0f, 1.0f, 1.0f);
        for (size_t i = 0; i < qs.size(); i++) {
            const SimObject& o = g_objects[qs[i].idx];
            c3d_draw_one(C3D_WRENCH_CODE, o.wx, o.wz, frame, qs[i].lift,
                         C3D_DEPTH_OVER_WRITE_DEPTH, false);
            /* Straight out of draw_mesh, which has just written what it was given and
               what it made of it. Not recomputed from the frame: a record built beside
               the draw agrees with itself whether or not the draw turned anything, and
               that is exactly the hole a dead-animation mutant walked through once. */
            WrenchDraw d;
            snprintf(d.type, sizeof d.type, "%s", o.type);
            d.id   = o.id;
            d.mesh = wmesh;
            d.face = g_meshFace;
            d.yaws = g_meshYawS;  d.yawc = g_meshYawC;
            d.ax   = g_meshAnchorX; d.az = g_meshAnchorZ; d.ay = g_meshAnchorY;
            g_wrenchDrawn.push_back(d);
        }
        glDisable(GL_TEXTURE_2D);
        return;
    }

    /* ---- the fallback: the 1995 sprite, for a pack with no CUR05 in it -------------- */
    if (!g_doswrenchHave) return;
    g_wrenchDrawn.clear();

    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    /* The baked alpha is a hard 0 or 255, so an alpha TEST rather than a blend -- the
       same call every other piece of DOS cutout art in this build makes, and the one
       Tier 1 needs. */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBindTexture(GL_TEXTURE_2D, g_doscrateTex[DOSCRATE_WRENCH]);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < qs.size(); i++) {
        const WrenchQuad& q = qs[i];
        /* v = 0 is the sprite's TOP row and world +y is up, so the top of the quad takes
           v = 0. Getting this backwards draws the wrench upside down, which on a wrench
           is a subtle enough wrong to survive a screenshot. */
        glTexCoord2f(0.0f, 1.0f);  glVertex3f(q.x0, q.y0, q.z);
        glTexCoord2f(1.0f, 1.0f);  glVertex3f(q.x1, q.y0, q.z);
        glTexCoord2f(1.0f, 0.0f);  glVertex3f(q.x1, q.y1, q.z);
        glTexCoord2f(0.0f, 0.0f);  glVertex3f(q.x0, q.y1, q.z);
    }
    glEnd();

    glDisable(GL_ALPHA_TEST);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor3f(1.0f, 1.0f, 1.0f);
}

unsigned char g_primPx[PRIMPL_W * PRIMPL_H];
unsigned char g_primRGBA[PRIMPL_W * PRIMPL_H * 4];
GLuint g_primTex  = 0;
int    g_primW    = 0, g_primH = 0;
bool   g_primTried = false;

/* Build the plate, once. False if the pack has no 8POINT, which is announced once and then
   draws NOTHING -- the same discipline g_doswrenchHave keeps, and for the same reason:
   absent art must never look like working art. */
bool prim_plate(void)
{
    if (g_primTried) return g_primTex != 0;
    g_primTried = true;
    if (!g_dbPack) return false;
    const DB_Font* f = db_font(g_dbPack, "8POINT");
    if (!f) {
        fprintf(stderr, "dosbar: the pack carries no 8POINT font, so the primary-factory "
                        "label cannot be drawn at all\n");
        return false;
    }
    /* db_string_width adds the spacing after EVERY glyph, the last one included, so with a
       negative spacing the right edge of the final CELL is one spacing further out than
       the advance it returns. Subtracting the spacing back is what widens the box to the
       ink instead of clipping the last letter. Measured: 40 advance, 42 cell, 41 of ink. */
    const int w = db_string_width(f, "Primary", DB_FONT8_XSPACING) - DB_FONT8_XSPACING;
    const int h = f->maxh;
    if (w <= 0 || w > PRIMPL_W || h <= 0 || h > PRIMPL_H) {
        fprintf(stderr, "dosbar: \"Primary\" rasterises at %dx%d, which does not fit the "
                        "%dx%d plate\n", w, h, PRIMPL_W, PRIMPL_H);
        return false;
    }
    DB_Surface surf; surf.w = PRIMPL_W; surf.h = PRIMPL_H; surf.px = g_primPx;
    db_clip_reset(&surf);
    /* DB_TBLACK, not DB_BLACK: THIS PLATE HAS NO PLATE. The three captions in
       cnc_sidebar.h sit on an opaque black rectangle because they sit on the interface; a
       black rectangle over the battlefield would be a larger intrusion than the word it
       carries. TPF_FULLSHADOW is the engine's own answer for text on a busy background --
       each letter surrounded by black -- so the letters bring their own outline and
       everything around them stays transparent. */
    memset(g_primPx, DB_TBLACK, sizeof g_primPx);
    unsigned char fp[16];
    db_font_palette_full(fp, DB_WHITE, DB_TBLACK);
    db_print(&surf, f, "Primary", 0, 0, fp, DB_FONT8_XSPACING);
    {
        DB_Surface c; c.w = PRIMPL_W; c.h = PRIMPL_H; c.px = g_primPx;
        db_clip_reset(&c);
        /* want_alpha keys alpha off index 0 and produces a hard 0 or 255, which is what
           the alpha TEST in the draw pass wants and what the Win98 chroma key already is. */
        db_surface_to_rgba(&c, g_dbPack->pal8, g_primRGBA, 1);
    }
    glGenTextures(1, &g_primTex);
    glBindTexture(GL_TEXTURE_2D, g_primTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, PRIMPL_W, PRIMPL_H, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, g_primRGBA);
    g_primW = w; g_primH = h;
    return true;
}

/* Shared by the draw pass and primarydump, the arrangement collect_health_bars,
   collect_pip_rows and collect_wrenches all have, so the dump can never claim a label the
   frame did not draw. */
std::vector<PrimLabel> collect_primary_labels(int fbw, int fbh)
{
    std::vector<PrimLabel> out;
    /* The editor switches the game's sidebar off and has its own chrome and its own free
       camera, and primary is gameplay state rather than map data. */
    if (g_editOn) return out;
    if (!prim_plate()) return out;
    /* Explicit, and not left to whoever happens to have called sb_layout first this frame:
       both the zoom and the tactical edge are written by it. The camera pass makes the
       same call for the same reason. */
    sb_layout(fbw, fbh);
    const float sc    = sb_dos_px_half();
    const float tw    = (float)g_primW * sc, th = (float)g_primH * sc;
    const float right = sb_tactical_right(fbw, fbh);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        /* Buildings only. The engine sets IsLeader on units too, where it means team
           leader, and the export therefore reads it for buildings alone. */
        if (o.kind != K_BUILDING) continue;
        if (!o.primary) continue;
        if (!is_selected(o)) continue;      /* 1995's rule, unchanged */
        if (!visible(o)) continue;
        const ScreenPoly s = object_screen_poly(o, fbw, fbh, false);
        if (!s.ok) continue;                /* every vertex behind the camera */
        PrimLabel L;
        L.idx  = i;
        L.zoom = sc;
        /* THE BOTTOM CENTRE OF THE OBJECT'S OWN DRAWN SILHOUETTE, which is what "below the
           building" means to somebody looking at one. r1 is the largest row of the
           projected mesh, so this follows a tall building's real extent instead of a world
           anchor plus a guessed screen offset, and it is right on both cameras and at every
           zoom. Two DOS pixels of clearance, the same gap the two captions in
           cnc_sidebar.h leave off their anchors. */
        const float cx = (s.c0 + s.c1) * 0.5f;
        L.x0 = cx - tw * 0.5f;
        L.x1 = L.x0 + tw;
        L.y0 = s.r1 + 2.0f * sc;
        L.y1 = L.y0 + th;
        /* CULL, NEVER CLAMP. A caption shoved back on screen is a caption pointing at
           nothing, which is the rule sb_draw_place_tip already states in its own header.
           The tactical view ends at the sidebar's left edge rather than at the window
           edge, which is the distinction sb_tactical_right exists for. */
        if (L.x1 <= 0.0f || L.x0 >= right) continue;
        if (L.y1 <= 0.0f || L.y0 >= (float)fbh) continue;
        out.push_back(L);
    }
    return out;
}

void draw_primary_labels(int fbw, int fbh)
{
    const std::vector<PrimLabel> ls = collect_primary_labels(fbw, fbh);
    if (ls.empty()) return;
    const float u1 = (float)g_primW / (float)PRIMPL_W;
    const float v1 = (float)g_primH / (float)PRIMPL_H;
    begin_overlay(fbw, fbh);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    /* The baked alpha is a hard 0 or 255, so an alpha TEST rather than a blend: the same
       call every other piece of DOS cutout art in this build makes, and the one the Win98
       chroma key already is. */
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBindTexture(GL_TEXTURE_2D, g_primTex);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < ls.size(); i++) {
        const PrimLabel& L = ls[i];
        glTexCoord2f(0.0f, 0.0f); glVertex2f(L.x0, L.y0);
        glTexCoord2f(u1,   0.0f); glVertex2f(L.x1, L.y0);
        glTexCoord2f(u1,   v1);   glVertex2f(L.x1, L.y1);
        glTexCoord2f(0.0f, v1);   glVertex2f(L.x0, L.y1);
    }
    glEnd();
    /* Back to the state begin_overlay left, so the sidebar pass after this one starts
       where it always did. */
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    end_overlay();
}

unsigned char        g_grpPx[GRP_ATLAS_W * GRP_ATLAS_H];
unsigned char        g_grpRGBA[GRP_ATLAS_W * GRP_ATLAS_H * 4];
GLuint               g_grpTex  = 0;
const unsigned char* g_grpFrom = NULL;
int                  g_grpW = 0, g_grpH = 0;
bool                 g_grpOn = true;

/* The atlas, cut again whenever the pack under it changes. False, and nothing drawn, when
   the pack's PIPS has no digit frames: Tiberian Dawn's, or a pack without PIPS at all. */
bool grp_atlas(void)
{
    if (!g_raModule || !g_dbPack) return false;
    const DB_Shape* pips = db_shape(g_dbPack, "PIPS");
    if (!pips || pips->frames < GRP_PIP_DIGIT0 + 10 || pips->w <= 0 || pips->h <= 0
        || pips->w * 10 > GRP_ATLAS_W || pips->h > GRP_ATLAS_H) return false;
    if (g_grpTex && g_grpFrom == pips->pixels) return true;
    DB_Surface surf;
    db_surface_init(&surf, GRP_ATLAS_W, GRP_ATLAS_H, g_grpPx);
    for (int d = 0; d < 10; d++)
        db_draw_shape(&surf, pips, GRP_PIP_DIGIT0 + d, d * pips->w, 0);
    /* Index 0 is the shape's transparency; every other index, the black outline
       included, is drawn, as CC_Draw_Shape draws it with no ghost or fading table. */
    db_surface_to_rgba(&surf, g_dbPack->pal8, g_grpRGBA, 1);
    if (!g_grpTex) {
        glGenTextures(1, &g_grpTex);
        glBindTexture(GL_TEXTURE_2D, g_grpTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glBindTexture(GL_TEXTURE_2D, g_grpTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GRP_ATLAS_W, GRP_ATLAS_H, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, g_grpRGBA);
    g_grpFrom = pips->pixels;
    g_grpW = pips->w;
    g_grpH = pips->h;
    return true;
}

/* One digit's frame as a quad, inside glBegin(GL_QUADS) with g_grpTex bound. The quad is
   the whole 34x8 frame, as SHAPE_CENTER places it; the alpha test drops the empty part. */
void grp_quad(int digit, float x0, float y0, float x1, float y1)
{
    const float u0 = (float)(digit * g_grpW) / (float)GRP_ATLAS_W;
    const float u1 = (float)((digit + 1) * g_grpW) / (float)GRP_ATLAS_W;
    const float v1 = (float)g_grpH / (float)GRP_ATLAS_H;
    glTexCoord2f(u0, 0.0f); glVertex2f(x0, y0);
    glTexCoord2f(u1, 0.0f); glVertex2f(x1, y0);
    glTexCoord2f(u1, v1);   glVertex2f(x1, y1);
    glTexCoord2f(u0, v1);   glVertex2f(x0, y1);
}

/* Shared by the draw pass and groupdump, so the dump can never claim a digit the frame
   did not draw. The 3D modes only; Classic records what it drew in g_dos2dGroupRecs. */
std::vector<GroupDigit> collect_group_digits(int fbw, int fbh)
{
    std::vector<GroupDigit> out;
    if (!g_grpOn || g_editOn || g_selected.empty()) return out;
    if (!grp_atlas()) return out;
    sb_layout(fbw, fbh);
    /* NEVER SMALLER THAN THE DOS BAR WOULD DRAW IT at this window height. The Enhanced
       HUD's own zoom is a step below the DOS bar's (one against two at 1280x720), which
       left the eight-pixel frame too small to read over the 3D scene; taking the larger of
       the two keeps N64 and Enhanced the same size, in whole steps as both bars are.
       ON A RETINA WINDOW the DOS step is chosen in window points and multiplied by the
       whole pixels per point, as sb_layout does for the bar: chosen straight from the
       doubled pixel height it could land a step larger than the HUD around it. */
    const int   hp    = g_fxHidpi > 1 ? g_fxHidpi : 1;
    const int   dosz  = (fbh / hp) / 200 < 1 ? 1 : (fbh / hp) / 200;
    const float sc    = fmaxf(sb_dos_px_half(), (float)((dosz + 1) / 2 * hp));
    const float right = sb_tactical_right(fbw, fbh);
    for (size_t i = 0; i < g_objects.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.group < 0 || o.group > 9) continue;   /* in no group, or not a FootClass */
        if (!is_selected(o)) continue;              /* Draw_Pips' rule, unchanged     */
        if (!is_players(o)) continue;               /* groups are the player's own    */
        if (!visible(o)) continue;
        float x0, z0, x1, z1;
        sel_bracket_rect(o, &x0, &z0, &x1, &z1);
        const float bx[4] = { x0, x1, x1, x0 }, bz[4] = { z0, z0, z1, z1 };
        float left = 0.0f, bottom = 0.0f;
        bool front = true;
        for (int k = 0; k < 4 && front; k++) {
            float c, r;
            front = project_point(bx[k], terrain_y(bx[k], bz[k]) + SEL_LIFT, bz[k],
                                  fbw, fbh, &c, &r);
            if (k == 0 || c < left)   left = c;
            if (k == 0 || r > bottom) bottom = r;
        }
        if (!front) continue;
        GroupDigit D;
        D.idx   = i;
        D.digit = grp_digit(o.group);
        D.zoom  = sc;
        /* The pip origin (5 in, 3 up), then the digit's own (2 right, 1 up), then
           SHAPE_CENTER's half frame. */
        const float cx = left + 7.0f * sc, cy = bottom - 4.0f * sc;
        D.x0 = cx - (float)(g_grpW / 2) * sc;
        D.y0 = cy - (float)(g_grpH / 2) * sc;
        D.x1 = D.x0 + (float)g_grpW * sc;
        D.y1 = D.y0 + (float)g_grpH * sc;
        /* CULL, NEVER CLAMP, the primary label's rule. */
        if (D.x1 <= 0.0f || D.x0 >= right) continue;
        if (D.y1 <= 0.0f || D.y0 >= (float)fbh) continue;
        out.push_back(D);
    }
    return out;
}

void draw_group_digits(int fbw, int fbh)
{
    const std::vector<GroupDigit> ds = collect_group_digits(fbw, fbh);
    if (ds.empty()) return;
    begin_overlay(fbw, fbh);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBindTexture(GL_TEXTURE_2D, g_grpTex);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < ds.size(); i++)
        grp_quad(ds[i].digit, ds[i].x0, ds[i].y0, ds[i].x1, ds[i].y1);
    glEnd();
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    end_overlay();
}
