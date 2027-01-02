/* eyes_loop.cpp -- the game loop and shutdown.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"
#include "frame_limit.h"

GAME_SPLIT_NOINLINE void game_loop_camera_input(SDL_Window* const win, int& tick_count,
        int& mouseC, int& mouseR, bool& edgeArmed, int& dw, int& dh, const float& mscaleX,
        const float& mscaleY, int& ptOxPts, int& ptOyPts, int& ptContained, double& now, float& dt,
        float& camDt, const Uint8*& ks)
{
        float dc = 0.0f, dr = 0.0f;
        /* THE EDITOR'S FLY CAMERA, before the game's arrow pan and instead of it.
           Unreal's keys: WASD relative to where you are looking, Q and E down and up,
           shift to move faster. Held keys rather than key events, so movement is smooth
           and diagonals work. */
        /* The editor owns the camera while it is open: F5's free cam gives it back. */
        if (g_editOn && g_freeCam) freecam_set(false);
        if (ks && (g_editOn || g_freeCam)) {
            float fwd = 0.0f, right = 0.0f, up = 0.0f;
            if (ks[SDL_SCANCODE_W]) fwd   += 1.0f;
            if (ks[SDL_SCANCODE_S]) fwd   -= 1.0f;
            if (ks[SDL_SCANCODE_D]) right += 1.0f;
            if (ks[SDL_SCANCODE_A]) right -= 1.0f;
            if (ks[SDL_SCANCODE_E]) up    += 1.0f;
            if (ks[SDL_SCANCODE_Q]) up    -= 1.0f;
            if (fwd != 0.0f || right != 0.0f || up != 0.0f) {
                /* Scaled by the frame time so the speed is the same on any machine,
                   and by 60 so g_camSpeed reads as "cells per frame at 60fps". */
                float k = dt * 60.0f;
                if (ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT]) k *= 3.0f;
                edit_cam_fly(fwd * k, right * k, up * k);
            }
        }
        // The launch code owns the keyboard until the strike is sent or cancelled.
        if (ks && !g_gunLaunch.active && !rly_owns_input()) {
        const bool wasd = wasd_pans();
        /* Mirror Madness swaps left and right for its victim. */
        const bool mirror = gun_game_wasd_pan() && ga_mirrored();
        if (ks[SDL_SCANCODE_LEFT]  || (wasd && ks[SDL_SCANCODE_A])) dc -= mirror ? -1.0f : 1.0f;
        if (ks[SDL_SCANCODE_RIGHT] || (wasd && ks[SDL_SCANCODE_D])) dc += mirror ? -1.0f : 1.0f;
        if (ks[SDL_SCANCODE_UP]    || (wasd && ks[SDL_SCANCODE_W])) dr -= 1.0f;
        if (ks[SDL_SCANCODE_DOWN]  || (wasd && ks[SDL_SCANCODE_S])) dr += 1.0f;
        if (dc != 0.0f && dr != 0.0f) { dc *= 0.70710678f; dr *= 0.70710678f; }
        /* the controller's right stick, as far as it is pushed */
        { float px, py; pad_camera(&px, &py); dc += px; dr += py; }
        if (dc != 0.0f || dr != 0.0f)
            {
                const float step = KEY_SPEED * scroll_fit(dh) * camDt;
                pan_screen_px(dc * step, dr * step, dw, dh);
            }

        /* Edge scroll, suppressed while a middle-drag is in progress so the two do not
           fight each other, and DISARMED until the first real mouse move (the pointer
           opens parked at centre; an untouched mouse must not scroll the view). */
        /* ...and over the F5 panel, for the same reason it is suppressed over the
           sidebar: the panel sits against the LEFT edge, so every slider on it is also
           inside the edge-scroll margin and tuning one would pan the map away. */
        /* Never while EDITING: the editor owns its camera (WASD fly / right-drag),
           and a pointer parked at the viewport edge to reach the rail or the sidebar
           must not drag the world along. Playtest (g_editOn false) keeps it. */
        /* Never while the window is in the BACKGROUND. SDL_WINDOWEVENT_LEAVE is mouse
           focus, not keyboard focus, so the tracked pointer is cleared only when the
           pointer physically leaves: click a window on another display with the pointer
           left sitting in an edge strip and mouseC keeps the value it had, so the camera
           pans on by itself for as long as the game is not the active window, until the
           map clamp stops it. A second display is what makes leaving the game without
           taking the pointer out of it the ordinary case. */
        const bool probeHold = sprobe_holding();
        if (probeHold) {
            mouseC = g_sprobe.x; mouseR = g_sprobe.y;
            g_mouseScrC = (float)mouseC; g_mouseScrR = (float)mouseR;
            edgeArmed = true;
            if (!g_sprobe.anchored) {
                /* the ground point under the view's centre before the first step */
                g_sprobe.anchored = true;
                if (g_sprobe.haveCam) { g_camX = g_sprobe.camX; g_camZ = g_sprobe.camZ; }
                clamp_camera(dw, dh);
                g_sprobe.ax = g_camX; g_sprobe.az = g_camZ;
                g_sprobe.ay = cam_at_y();
                g_sprobe.px = g_sprobe.ax; g_sprobe.py = g_sprobe.ay; g_sprobe.pz = g_sprobe.az;
                float c0 = 0.0f, r0 = 0.0f;
                project_point_original(g_sprobe.ax, g_sprobe.ay, g_sprobe.az, dw, dh, &c0, &r0);
                printf("SCROLLPROBE|i=0|t=%.3f|dt=0.000|cam_dt=0.000|tick=%d|cam=%.5f,%.5f"
                       "|scr=%.3f,%.3f|mode=%s|fb=%dx%d|map=%d,%d,%d,%d\n", now, tick_count,
                       g_camX, g_camZ, c0, r0, FX_MODE_NAME[fx_mode_of(&g_fx)], dw, dh,
                       g_mapX, g_mapY, g_mapW, g_mapH);
                g_sprobe.sc = c0; g_sprobe.sr = r0;
            }
        }
        const bool haveFocus = probeHold
                            || (SDL_GetWindowFlags(win) & SDL_WINDOW_INPUT_FOCUS) != 0;
        /* WHERE THE EDGE IS ASKED FROM. Normally the tracked pointer, which is inside the
           window. When the hand has pushed the pointer clean out of the window it is the
           edge it left by instead: see edge_push_from_outside for what that costs and
           what it refuses. A pushed pointer skips edge_scroll_allowed on purpose, because
           that guard exists to stop the map panning out from under a pointer that is
           reaching for a control, and there is no control outside the window.

           A PLAYTEST ASKS A DIFFERENT FUNCTION, because there the game's screen is the
           editor's map viewport and not the window: leaving the viewport is not leaving
           anything, and there very much ARE controls out there. See playtest_edge_push
           for the two triggers per edge that answers with. */
        int edgeC = mouseC, edgeR = mouseR;
        bool edgePushed = false;
        if (haveFocus && !cam_pan_busy() && !probeHold) {
            if (!ptContained)
                edgePushed = edge_push_from_outside(win, dw, dh, mscaleY,
                                                    &edgeC, &edgeR)
                          || edge_push_covered(win, dw, dh, &edgeC, &edgeR);
            else
                edgePushed = playtest_edge_push(win, ptOxPts, ptOyPts, dw, dh,
                                                mscaleX, mscaleY, &edgeC, &edgeR);
        }
        if (!g_editOn && edgeArmed && !cam_pan_busy() && haveFocus && !pad_wheel(NULL) &&
            (edgePushed || edge_scroll_allowed(edgeC, edgeR, dw, dh)))
            edge_step(edgeC, edgeR, dw, dh, camDt);
        }
}

GAME_SPLIT_NOINLINE void game_loop_tick(const GameOpts* const o, int& exit_reason,
        const double* const& SPEED_HZ, double& next_tick, bool& running, int& tick_count,
        int& frame_count, double& gameover_ms, int& gameover_frame, bool& sim_over,
        int& real_forcewin_tick, double& now)
{
            int guard = 0;
            while (now >= next_tick && guard < 5) {
                /* A MATCH ADVANCES WHEN THE TURN IS READY AND NOT BEFORE. Not ready means
                   come back next frame with no debt: the clock is moved up to now, so a
                   slow peer produces a pause and never a burst of catch-up ticks. A desync
                   or a departed peer ends the session, loudly, the way the engine stopping
                   does; the design's takeover and rejoin are Phase 5. */
                if (nm_active()) {
                    /* A DEPARTURE IS NO LONGER THE END OF THE MATCH: one
                       player quitting closed the whole application on every other
                       machine. Only a parted simulation ends it now; a peer that leaves
                       is a house that dies -- or is taken over -- on an agreed turn,
                       inside brain_advance, which is the one place every path advances
                       through. It used to be handled HERE, which meant no scripted run
                       could reach it and the gate that proves it could not exist. */
                    if (nm_desynced()) {
                        fprintf(stderr, "net: the match is over (DESYNC) at tick %d\n",
                                tick_count);
                        /* NOT GAME_EXIT_ERROR ANY MORE. This closed the application: the
                           window went away mid-match and the only account of it was a
                           line in a log file the player has to be told how to find. A
                           parted simulation ends the match, and a match that has ended
                           goes to the debrief like every other one. */
                        /* THIRTY-TWO CHARACTERS IS THE WHOLE BUDGET: the debrief's
                           header field runs from MS_HEAD_X to 311 at seven pixels a
                           glyph. A longer sentence does not wrap, it runs off the plate. */
                        net_fail_say("THE MACHINES STOPPED AGREEING");
                        running = false;
                        exit_reason = GAME_EXIT_NETLOST;
                        break;
                    }
                    /* THE HOST WENT: end it now rather than in thirty seconds. Every
                       other player was reached THROUGH the host, so there is nothing left
                       to wait for and the stall timer below would only be counting. */
                    /* NOT ONCE A VERDICT IS IN. A host that quits to its own menu after
                       the match is decided sends the same goodbye as one that walks out
                       mid-game, and without this guard a player who had just WON would be
                       shown "the host left the game" instead of their own result. The
                       verdict is the older fact and it wins. */
                    if (nm_host_gone() && !g_gameOver.valid) {
                        fprintf(stderr, "net: the host left at tick %d; the match is "
                                        "over\n", tick_count);
                        net_fail_say(net_host_gone_why());
                        running = false;
                        exit_reason = GAME_EXIT_NETLOST;
                        break;
                    }
                    if (!net_pre_advance()) {
                        /* NOT READY IS NOT SILENT. Three seconds in, say who; thirty
                           seconds in, end it the way a departed peer ends it. Without
                           this a peer that died with no goodbye froze everyone else's
                           world for ever with no message, which reads as a crash. */
                        if (g_netStallSince == 0.0) {
                            g_netStallSince = now;
                        } else if (now - g_netStallSince > 30000.0) {
                            /* NAME WHO WENT QUIET, on the screen and not only in the log.
                               The three-second warning below already names them; this is
                               the same courtesy at the end, and it is the difference
                               between "it crashed" and "Anna's machine dropped off". */
                            char who[64]; int wn = 0, sk;
                            const unsigned mask = nm_waiting_mask();
                            who[0] = '\0';
                            for (sk = 0; sk < 8; sk++) {
                                if (!(mask & (1u << sk))) continue;
                                wn += snprintf(who + wn, sizeof who - (size_t)wn,
                                               "%s%d", wn ? " AND " : "", sk);
                                if (wn >= (int)sizeof who) break;
                            }
                            fprintf(stderr, "net: no turn from a peer for 30 s at tick %d; "
                                            "the match is over\n", tick_count);
                            /* ONE seat is worth naming and fits; a crowd is not and does
                               not -- seven seats spelled out is four times the width the
                               plate has. Thirty-two characters, see the desync arm. */
                            if (who[0] && !strstr(who, " AND ")) {
                                char msg[96];
                                snprintf(msg, sizeof msg, "SEAT %s WENT QUIET", who);
                                net_fail_say(msg);
                            } else {
                                net_fail_say("THE OTHER MACHINES WENT QUIET");
                            }
                            running = false;
                            exit_reason = GAME_EXIT_NETLOST;
                            break;
                        } else if (now - g_netStallSince > 3000.0 && !g_netStallSaid) {
                            g_netStallSaid = true;
                            /* NAME WHO IS LATE. "waiting for a peer" is what a player
                               calls a freeze; "waiting for seat 3" is a thing they can
                               look across the room and act on. */
                            {
                                char who[64]; int wn = 0, sk;
                                const unsigned mask = nm_waiting_mask();
                                who[0] = '\0';
                                for (sk = 0; sk < NM_MAX_SEATS; sk++)
                                    if (mask & (1u << sk))
                                        wn += snprintf(who + wn, sizeof who - wn,
                                                       "%s%d", wn ? "," : "", sk);
                                fprintf(stderr, "net: waiting for a turn from seat%s %s "
                                                "at tick %d (%d seats in the match)\n",
                                        (mask & (mask - 1)) ? "s" : "",
                                        who[0] ? who : "?", tick_count, nm_seats());
                            }
                        }
                        next_tick = now; break;
                    }
                    g_netStallSince = 0.0;
                    g_netStallSaid = false;
                }
                /* The testing switches act once per engine tick, on every path that has
                   one, because three of the five are not states the engine holds: money
                   has to be topped up, production has to be finished and the shroud has
                   to be kept in step. */
                cheat_tick();
                if (edit_sim_frozen()) { /* the editor's world does not move */ } else
                if (!perf_trace_brain_advance()) {
                    /* CNC_Advance_Instance returns false for TWO completely different
                       reasons and the difference is the whole mission-end feature.
                       After a real verdict it fires On_Game_Over and then returns
                       false (dllinterface.cpp:1668 win, :1688 loss). Its only other
                       false is `return (GameActive);` at :1740, which really is the
                       engine stopping. g_gameOver.valid is the discriminator: the
                       event has already been delivered through ev_cb by the time
                       this call returns. */
                    if (g_gameOver.valid) {
                        sim_over = true;
                        next_tick = now;
                        if (gameover_ms < 0.0) {
                            gameover_ms = (double)SDL_GetTicks();
                            gameover_frame = frame_count;
                        }
                        fprintf(stderr, "gameover: engine verdict %s at tick %d; "
                                        "dwelling 3s before the shell takes over\n",
                                g_gameOver.win ? "WIN" : "LOSE", tick_count);
                    } else if (g_netFailWhy[0]) {
                        /* brain_advance refused the tick because the MATCH broke, and it
                           has already said why. Not the engine stopping, so not an error
                           exit: the shell takes this to the debrief. */
                        running = false;
                        exit_reason = GAME_EXIT_NETLOST;
                    } else {
                        fprintf(stderr, "CNC_Advance_Instance returned false at tick %d "
                                        "with no game-over event: the engine stopped\n",
                                tick_count);
                        running = false;
                        exit_reason = GAME_EXIT_ERROR;
                    }
                    break;
                }
                g_simTicks++;
                tick_count++;
                next_tick += 1000.0 / SPEED_HZ[game_speed_setting()];
                guard++;
                /* The regular flow gate fabricates a verdict to walk many missions
                   quickly. The RA finale gate requests the brain's actual verdict,
                   preserving its score and post-score movie names. */
                if (o->forcewin_ticks > 0 && tick_count >= o->forcewin_ticks
                    && !g_gameOver.valid) {
                    if (o->forcewin_real) {
                        if (real_forcewin_tick < 0) {
                            if (!BrainForceVerdict || !BrainForceVerdict(0, true)) {
                                fprintf(stderr, "FLOWTEST|real-verdict|could not flag win\n");
                                running = false;
                                exit_reason = GAME_EXIT_ERROR;
                                break;
                            }
                            real_forcewin_tick = tick_count;
                            printf("FLOWTEST|real-verdict|flagged at tick %d\n", tick_count);
                            fflush(stdout);
                        } else if (tick_count - real_forcewin_tick > 180) {
                            fprintf(stderr, "FLOWTEST|real-verdict|engine did not finish\n");
                            running = false;
                            exit_reason = GAME_EXIT_ERROR;
                            break;
                        }
                    } else {
                        g_gameOver.valid = 1;
                        g_gameOver.win = 1;
                        /* The TD campaign gate uses this diagnostic clip. Red Alert's
                           actual win movie comes from the engine's verdict; a synthetic
                           gate must not claim a TD movie belongs to its campaign. */
                        if (o->ra3d) g_gameOver.movie[0] = 0;
                        else snprintf(g_gameOver.movie, sizeof(g_gameOver.movie), "CONSYARD");
                        g_gameOver.score = 1234; g_gameOver.leadership = 88;
                        g_gameOver.efficiency = 77; g_gameOver.base_points = 748;
                        g_gameOver.credits = 2500;
                        g_gameOver.minutes = g_simTicks / 900 + 1;
                        printf("FLOWTEST|synthetic WIN at tick %d\n", tick_count);
                        fflush(stdout);
                        /* Freeze exactly as the real verdict does, so the synthetic path
                           differs from the real one ONLY in how the verdict arrived.
                           G14 stayed green over a dead feature precisely because it did
                           not: it kept ticking while BrainAdvance kept returning true. */
                        sim_over = true;
                        next_tick = now;
                        gameover_ms = (double)SDL_GetTicks();
                        gameover_frame = frame_count;
                        perf_trace_refresh_objects();
                        break;
                    }
                }

                /* --playticks: leave on the tick, not on the clock. */
                if (g_playTicks > 0 && tick_count >= g_playTicks) {
                    fprintf(stderr, "playticks: %d engine ticks reached, leaving the "
                                    "mission\n", tick_count);
                    running = false;
                    exit_reason = GAME_EXIT_MENU;
                    perf_trace_refresh_objects();
                    break;
                }
                /* Once per tick, not once per catch-up burst: the walk cycle steps per
                   engine tick, so a burst of 5 ticks with one dump would show one stage
                   of animation for five ticks of travel. */
                perf_trace_refresh_objects();
            }
            /* The selection is the engine's, not ours: re-read it after time has passed
               so a unit that died, or that the engine dropped, loses its bracket. */
            if (guard) sync_selection_from_brain();
            if (now > next_tick + 1000.0) next_tick = now;
}

GAME_SPLIT_NOINLINE void game_loop_after_draw(bool& running, int& tick_count, int& mouseC,
        int& mouseR, int& dw, int& dh, const int& dwFull, const int& dhFull, int& ptContained,
        double& now, float& dt, float& camDt)
{
        if (g_sprobe.on) {
            ScrollProbe& sp = g_sprobe;
            if (sprobe_holding() && sp.anchored) {
                sp.held++;
                float c1 = 0.0f, r1 = 0.0f, c2 = 0.0f, r2 = 0.0f, cc = 0.0f, rc = 0.0f;
                project_point_original(sp.ax, sp.ay, sp.az, dw, dh, &c1, &r1);
                project_point_original(sp.px, sp.py, sp.pz, dw, dh, &c2, &r2);
                const float aty = cam_at_y();
                project_point_original(g_camX, aty, g_camZ, dw, dh, &cc, &rc);
                printf("SCROLLPROBE|i=%d|t=%.3f|vdt=%.3f|dt=%.3f|cam_dt=%.3f|tick=%d|cam=%.5f,%.5f"
                       "|aty=%.5f|step=%.3f,%.3f|scr=%.3f,%.3f|mode=%s|cammode=%d|fb=%dx%d\n",
                       sp.held, now, sp.nclock ? sp.lastDt : dt * 1000.0, dt * 1000.0f,
                       camDt * 1000.0f, tick_count, g_camX,
                       g_camZ, aty, c2 - sp.sc, r2 - sp.sr, c1, r1,
                       FX_MODE_NAME[fx_mode_of(&g_fx)], (int)g_camMode, dw, dh);
                sp.px = g_camX; sp.py = aty; sp.pz = g_camZ; sp.sc = cc; sp.sr = rc;
                {
                    char gl[400]; int gn = 0; gl[0] = 0;
                    for (int k = 0; k < 9; k++) {
                        float gc = 0.0f, gr = 0.0f;
                        if (sp.grid) {
                            project_point_original(sp.gw[k][0], sp.gw[k][1], sp.gw[k][2],
                                                   dw, dh, &gc, &gr);
                            gn += snprintf(gl + gn, sizeof gl - gn, "%s%.2f,%.2f", k ? ";" : "",
                                           gc - sp.gs[k][0], gr - sp.gs[k][1]);
                        }
                        /* and the ground under the same screen point now, for the next */
                        const float col = (float)dw * (0.25f + 0.25f * (float)(k % 3));
                        const float row = (float)dh * (0.25f + 0.25f * (float)(k / 3));
                        float wx = 0.0f, wz = 0.0f;
                        screen_to_world(col, row, dw, dh, &wx, &wz);
                        sp.gw[k][0] = wx; sp.gw[k][2] = wz;
                        sp.gw[k][1] = g_fx.dos_classic ? 0.0f : terrain_y(wx, wz);
                        project_point_original(wx, sp.gw[k][1], wz, dw, dh, &gc, &gr);
                        sp.gs[k][0] = gc; sp.gs[k][1] = gr;
                    }
                    if (sp.grid) printf("SCROLLPROBE|grid|i=%d|%s\n", sp.held, gl);
                    sp.grid = true;
                }
                if (sp.dump[0]) {
                    char path[600];
                    snprintf(path, sizeof path, "%s/f%04d.png", sp.dump, sp.held);
                    glFinish();
                    grab_and_write(path, dw, dh);
                }
                if (sp.held >= sp.frames) {
                    printf("SCROLLPROBE|end|held=%d\n", sp.held);
                    running = false;
                }
            }
            sp.seen++;
        }
        /* The editor's overlays go over the world and under the dialog, which is where
           the sidebar's own placement cursor sits too. */
        if (g_editOn) {
            edit_update_hover((float)mouseC, (float)mouseR, dw, dh);
            edit_draw_footprint(dw, dh);   /* what would be covered */
            edit_draw_overlay(dw, dh);     /* the cell itself */
            eui_draw_waypoints(dw, dh);    /* the starts, on the ground */
            eui_draw_zones(dw, dh);        /* and the trigger zones */
            eui_draw_tags(dw, dh);         /* and what carries the rule */
            eui_draw(dw, dh);              /* the editor panel, over everything */
        }
        if (g_optOpen && g_gunWinnerSeat < 0) {
            opt_draw(dw, dh, mouseC, mouseR);
            /* the ONE pointer, over the dialog, at the dialog's size: opt_draw has just
               set g_optScale for this frame, as the title screen's Settings reads it */
            draw_cursor_top(dw, dh, true, (float)g_optScale);
        }
        if (ptContained) {
            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, dwFull, dhFull);
            eui_draw(dwFull, dhFull);
        }
        if (g_grabNextFrame) {
            /* Off the back buffer, before the swap, the same rule every other grab
               in this file follows. */
            g_grabNextFrame = false;
            glFinish();
            printf("RESTATE|shot|%s|%s\n", g_autorestateShot,
                   grab_and_write(g_autorestateShot, dwFull, dhFull) ? "written" : "FAILED");
            fflush(stdout);
        }
        /* THE F5 VERTICAL SYNC ROW, applied live: a change takes effect on the next swap */
        if (!g_vsyncCLI && vsync_from_row() != g_vsyncApplied) {
            const int want = vsync_from_row();
            if (SDL_GL_SetSwapInterval(want) != 0 && want == -1) SDL_GL_SetSwapInterval(1);
            g_vsyncApplied = want;
            const int got=SDL_GL_GetSwapInterval();
            perf_trace_swap_state(want,got);
            fprintf(stderr, "GL_SWAP     = requested %d, got %d (F5)\n", want, got);
        }
}

/* One mission, played. Draws and swaps until the player leaves; never calls exit(),
   never touches the window or the context it was handed. The return value tells the
   shell whether to put the menu back (ESC) or close the program (window closed). */
int game_loop(SDL_Window* win, const GameOpts* o)
{
    const GlsLoopScope glsLoop;  /* frames kept across only inside this loop (gl_state_cache.h) */
    /* THE SIZE THE WINDOW WAS ASKED FOR, and it is deliberately named so it cannot be
       mistaken for the size the window IS. Those two are the same number right up until
       somebody presses CMD+F: SDL_WINDOW_FULLSCREEN_DESKTOP resizes the window to the
       display and the drawable follows it, while o->w and o->h go on saying 1280x720
       for ever. Every screen-space calculation below must use dw/dh, which is read
       fresh from SDL_GL_GetDrawableSize at the top of every frame.

       This is not a hypothetical. Two lines in the band-select drag passed these
       instead, so the moment the project owner went fullscreen the selection ribbon unprojected
       against a 1280x720 viewport that no longer existed and drew nowhere near the
       pointer. Renaming them to fbw0/fbh0 is what makes that mistake a COMPILE ERROR
       rather than a picture the project owner has to notice. */
    const int fbw0 = o->w, fbh0 = o->h;
    int exit_reason = GAME_EXIT_MENU;
    /* CLEARED PER MISSION, so a debrief can never print the previous match's reason. */
    g_netFailWhy[0] = '\0';
    g_netEndNote[0] = '\0';

    /* Apply the selected interval, retaining the user's policy. The August Windows
       slowdown once attributed to presentation was resolved by buffered brain dumps
       (capture_brain_call); it is not evidence that v0.8.4 is present-bound. The actual
       row default is off, with on/adaptive available. Trace requested/returned values
       and CPU/GPU/driver/present intervals before attributing new reports. */
    {
        /* the F5 row (vsync: 0 off, 1 on, 2 adaptive) unless --vsync named one */
        int want = g_vsyncCLI ? g_vsyncMode : vsync_from_row();
        if (SDL_GL_SetSwapInterval(want) != 0 && want == -1) SDL_GL_SetSwapInterval(1);
        g_vsyncApplied = want;
        const int got=SDL_GL_GetSwapInterval();
        perf_trace_swap_state(want,got);
        fprintf(stderr, "GL_SWAP     = requested %d, got %d\n", want, got);
    }
    /* THE GAME SPEED SLIDER, which until v0.6.0 moved and did nothing. It is
       OptionsClass::GameSpeed, 0..6, and the engine's own clock is the only thing it can
       mean, so it scales the tick rate here rather than anywhere else.

       THE CURVE IS OURS and is registered as such. 1995 spends the setting as a frame
       DELAY inside its own main loop, which this build does not share, and the
       cartridge's own timing was never decoded. What is not ours is the ANCHOR: setting
       3 is the 1995 default (options.cpp:73-79) and maps to exactly 15.0 Hz, the rate
       everything in this renderer was built and gated against.

       THE SHIPPED DEFAULT IS NO LONGER THAT ANCHOR. dopt_settings_init ships speed 4,
       18.0 Hz, so a player who never touches the slider runs a fifth faster than the
       rate the measurements were taken at. Only the WALL CLOCK moves: this number paces
       when the next tick is asked for and nothing else, so a run bounded by a tick count
       does the same work and reaches the same world, and only a run bounded by seconds
       gets more of it.

       Read fresh each tick rather than latched, so dragging the slider in the pause
       dialog takes effect immediately, which is what the dialog looks like it promises. */
    const double* const SPEED_HZ = SPEED_HZ_TABLE;
    const double TICK_HZ = 15.0;                 /* the anchor; see SPEED_HZ above */
    const double TICK_MS = 1000.0 / TICK_HZ;
    (void)TICK_MS;
    perf_trace_refresh_objects();
    int prepareWidth = fbw0, prepareHeight = fbh0;
    SDL_GL_GetDrawableSize(win, &prepareWidth, &prepareHeight);
    startup_trace_prepare_required(prepareWidth, prepareHeight);
    boot_screen(0.57f);
    startup_trace_prepare_loading();
    boot_screen(0.85f);
    gmw_prewarm_loading();      /* Enhanced's inputs, when the mission starts in another mode */
    boot_screen_end();
    perf_trace_begin_session(win);
    double start_ms = (double)SDL_GetTicks();
    double next_tick = start_ms;
    /* The editor boots into a stopped world on purpose: the mission is loaded and the
       pack is drawn, but nothing moves, which is the only state a map can be worked on
       in. SPACE still toggles it, so Play is reachable from the same key the game has
       always used to stop time. */
    bool paused = g_editOn, running = true;
    int tick_count = 0, frame_count = 0;
    double quit_after_ms = (g_run_seconds > 0.0) ? g_run_seconds * 1000.0 : 0.0;
    double autoesc_ms = (g_autoesc > 0.0) ? g_autoesc * 1000.0 : 0.0;
    bool autoesc_sent = false;
    double autoabort_ms = (g_autoabort > 0.0) ? g_autoabort * 1000.0 : 0.0;
    double autoleave_dialog_ms = -1.0; /* wall time the dialog was first seen open */
    double gameover_ms = -1.0;         /* wall time the engine declared the mission over */
    int    gameover_frame = 0;         /* frame_count at that instant, for the dwell proof */
    /* The scenario is decided and the sim must stop advancing. Do_Win's announcement
       dwell (scenario.cpp:426-436) calls Call_Back() and Frame_Limiter() only, never
       Logic.AI(): the world is FROZEN for those three seconds and the loop reads no
       keyboard. This latch is what reproduces that here. */
    bool   sim_over = false;
    int    real_forcewin_tick = -1;
    const double camflip_ms = (g_camflip > 0.0) ? g_camflip * 1000.0 : 0.0;
    double next_flip_ms = camflip_ms;
    /* --presskey: -1 not asked, 0 waiting, then the frame it was pushed on; done is -2. */
    int pressKeyFrame = (g_pressKey && *g_pressKey) ? 0 : -1;
    int pressKeyBefore[5] = { 0, 0, 0, 0, 0 };
    int autoplay_step = 0;
    /* --autoplay state: the pixels are resolved once (see the comment at step 0) and the
       checks are assertions, so a bad interactive path fails the run instead of printing
       a cheerful narration nobody reads. */
    float ap_unitC = 0.0f, ap_unitR = 0.0f;
    float ap_destC = 0.0f, ap_destR = 0.0f;
    float ap_b0C = 0.0f, ap_b0R = 0.0f, ap_b1C = 0.0f, ap_b1R = 0.0f;
    int   ap_unitId = -1, ap_destX = -1, ap_destY = -1;

    /* The window is the SDL surface; the drawable can be twice that on a Retina display,
       and every screen coordinate in the camera and picking code is in DRAWABLE pixels.
       SDL reports mouse positions in window points, so scale them here, at the one place
       the platform layer touches the rest of the program. */
    /* THE CAMERA GRAB IS FILE-SCOPE NOW, because two buttons reach it: the middle one
       from this loop and the right one from ui_rbtn_move, which a script verb also calls.
       The name and every reader below are unchanged -- the reference is what lets the
       right button share the ONE flag that suppresses edge scroll instead of adding a
       second flag each of those tests would have to learn about. The incremental anchor
       moved with it, which is why dragC/dragR are gone.
       RESET FIRST: this function is entered again for the next mission, and a grab left
       latched by a mission that ended mid-drag would pan the next one. */
    cam_drag_reset();
    bool& mdrag = g_camDrag;
    int  mouseC = -1, mouseR = -1;
    bool lpress = false;               /* left button held down over the map */
    /* WAS THE PRESS THAT OPENED THIS DRAG THE SECOND OF A DOUBLE TAP. Latched on the
       press and read on the release, so the gesture reads the one event this build knows
       carries a click count. Every synthetic button event pushed from inside this program
       sets clicks to 1 (push_button, and the pause-dialog auto-clicker), so autoplay and
       --autoabort can never trip the gesture by accident. */
    bool ldouble = false;
    int  pressC = 0, pressR = 0;       /* where it went down: the band's first corner */
    /* A GUN GAME ABILITY GAME OR THE LAUNCH CODE, ONCE OPEN, TAKES THE BUTTON RELEASES, so
       a gesture already under way when it opens (the right button's push, the middle
       grab, a left press or band, a held sidebar plate) would never be let go and would go
       on moving the map with no button held. It is abandoned the moment either opens. */
    bool gestureDropped = false;
    const auto drop_gestures_under_modal = [&]() {
        const bool modal = ga_open() || g_gunLaunch.active;
        if (modal && !gestureDropped) {
            cam_drag_reset();
            lpress = false;
            ldouble = false;
            g_bandOn = false;
            sb_pointer_up();
        }
        gestureDropped = modal;
    };
    double last_ms = (double)SDL_GetTicks();
    /* the camera's own clock (cam_dt_smooth), and its per-frame trace for a player's log */
    Uint64 camPrevPc = 0;
    const bool scrollTrace = SDL_getenv("OPENCNC3D_SCROLLTRACE")
                             && SDL_getenv("OPENCNC3D_SCROLLTRACE")[0] == '1';
    sprobe_init();

    /* Mission start, 1995 style: the pointer opens PARKED at screen centre, and edge
       scrolling stays DISARMED until the player actually moves the mouse. Without
       this the pointer sits wherever the OS left it -- usually a corner -- and the
       view starts scrolling away from the start position before the first briefing
       word is read (the project owner's bug). The warp itself synthesises one SDL_MOUSEMOTION,
       which must not arm the edge, hence the swallow flag. */
    bool edgeArmed = false, warpPending = false;
    {
        int winw0 = fbw0, winh0 = fbh0;
        SDL_GetWindowSize(win, &winw0, &winh0);
        if (!fs_background_only()) SDL_WarpMouseInWindow(win, winw0 / 2, winh0 / 2);
        warpPending = true;
        mouseC = fbw0 / 2;
        mouseR = fbh0 / 2;
        g_mouseScrC = (float)mouseC;
        g_mouseScrR = (float)mouseR;
    }

    while (running) {
        startup_trace_frame_begin();
        perf_trace_begin_frame(tick_count);
        destruction_trace_frame_begin();
        int dw = fbw0, dh = fbh0;
        SDL_GL_GetDrawableSize(win, &dw, &dh);
        int winw = fbw0, winh = fbh0;
        SDL_GetWindowSize(win, &winw, &winh);
        const float mscaleX = winw > 0 ? (float)dw / (float)winw : 1.0f;
        const float mscaleY = winh > 0 ? (float)dh / (float)winh : 1.0f;

        /* THE PLAYTEST RUNS INSIDE THE EDITOR'S MAP VIEWPORT. The whole editor stays on
           screen, byte-identical -- rail, panel, title, view bar -- and the GAME renders
           into the viewport rectangle between them, exactly where the map was. The game
           is told its screen is that rectangle (dw/dh shrink), the screen-viewport seam
           adds the offset and the scissor, and pointer events are shifted at the poll.
           ESC is the way back; the pause menu stays reachable through the game's own
           OPTIONS button inside the viewport. */
        const int dwFull = dw, dhFull = dh;
        /* THE VIEWPORT'S ORIGIN IN WINDOW POINTS, AND AN INTEGER ONE. It was a float,
           and the containment test compared the pointer against the float while the
           shift subtracted its TRUNCATION, so the two disagreed by half a point at every
           size where the tool rail's width in drawable pixels is odd. Measured over
           eleven window sizes at a 2x backing: at 7 of them the game's columns 0 and 1
           could not be reached at all, and at 6 of them the outermost point the test
           admitted mapped to column dw ITSELF, one past the last, where the scroller
           returns on its own first line and picking asks about a pixel off the screen.
           The rows have the same fault at 3 and 2 of the eleven, out of the title bar's
           height. One origin, used by the test, by the shift and by the wall rule. */
        int ptOxPts = 0, ptOyPts = 0;
        int ptContained = 0;
        if (g_playFromEditor && !g_editOn) {
            EuiLayout PL;
            eui_layout(dwFull, dhFull, &PL);
            const int gx = (int)PL.railW, gy = (int)PL.topH;
            const int gw = (int)(PL.sideX - PL.railW);
            const int gh = (int)(PL.barY - PL.topH);
            if (gw > 64 && gh > 64) {
                g_vpOffX = gx;
                g_vpOffY = dhFull - (gy + gh);
                dw = gw;
                dh = gh;
                ptOxPts = (int)((float)gx / (mscaleX > 0 ? mscaleX : 1.0f));
                ptOyPts = (int)((float)gy / (mscaleY > 0 ? mscaleY : 1.0f));
                ptContained = 1;
            }
        }
        if (!ptContained) { g_vpOffX = 0; g_vpOffY = 0; }
        /* DRAWABLE PIXELS PER WINDOW POINT -- 2 on a Retina display. The editor panel is
           laid out in design units and multiplies by this, which is what makes it the
           same PHYSICAL size as the browser editor rather than half of it. */
        g_uiBacking = mscaleX > 0.0f ? mscaleX : 1.0f;
        hidpi_note_backing(win);

        game_loop_edgeplay(win, running, frame_count, mdrag, mouseC, mouseR, edgeArmed, dw, dh,
                winw, winh, mscaleX, mscaleY, ptContained);
        game_loop_autoplay(frame_count, autoplay_step, ap_unitC, ap_unitR, ap_destC, ap_destR,
                ap_b0C, ap_b0R, ap_b1C, ap_b1R, ap_unitId, ap_destX, ap_destY, dw, dh, mscaleX,
                mscaleY);

        game_loop_scripted_input(exit_reason, start_ms, running, frame_count, autoesc_ms,
                autoesc_sent, autoabort_ms, autoleave_dialog_ms, gameover_ms, gameover_frame,
                camflip_ms, next_flip_ms, pressKeyFrame, pressKeyBefore, mscaleX, mscaleY);

        SDL_Event e;
        const bool padLive = !g_optOpen && !g_cxOpen && !g_chatEntry && !g_editOn && !g_freeCam
                             && !ptContained && !sim_over && !fxp_is_open() && !g_gunLaunch.active
                             && !ga_open() && !rly_owns_input();
        pad_before_events(padLive, dw, dh, mscaleX, mscaleY);
        while (SDL_PollEvent(&e)) {
            drop_gestures_under_modal();
            if (game_loop_event(win, o, exit_reason, running, tick_count, sim_over, mdrag, mouseC,
                    mouseR, lpress, ldouble, pressC, pressR, edgeArmed, warpPending, dw, dh,
                    mscaleX, mscaleY, dwFull, dhFull, ptOxPts, ptOyPts, ptContained, e)) break;
        }

        pad_mission_end();
        pad_after_events(sim_over, padLive, dw, dh, mscaleX, mscaleY);
        perf_trace_events_end();
        double now = sprobe_now((double)SDL_GetTicks());
        if (g_sprobe.on && g_sprobe.seen == 0 && g_sprobe.mode >= 0
            && g_sprobe.mode < FX_MODE_COUNT)
            gmw_switch_quiet(g_sprobe.mode);
        float dt = (float)(now - last_ms) / 1000.0f;
        last_ms = now;
        if (dt > 0.10f) dt = 0.10f;          /* a stall must not teleport the camera */
        /* The camera's frame time: the high resolution counter, smoothed (cam_dt_smooth). */
        float camDt = dt;
        {
            const Uint64 pc = SDL_GetPerformanceCounter();
            double raw = camPrevPc ? (double)(pc - camPrevPc)
                                     / (double)SDL_GetPerformanceFrequency() : 0.0;
            if (g_sprobe.on && g_sprobe.nclock) raw = g_sprobe.lastDt / 1000.0;
            /* The first frame of a mission has no previous reading: it keeps the
               average where it was rather than feeding it a zero. */
            const bool havePrev = camPrevPc != 0;
            camPrevPc = pc;
            if (g_camClockSmooth)
                camDt = havePrev ? cam_dt_smooth(raw)
                                 : (g_camDtAvg >= 0.0 ? (float)g_camDtAvg : dt);
            if (scrollTrace)
                fprintf(stderr, "SCROLLTRACE|raw_ms=%.3f|ms_dt=%.0f|cam_dt=%.3f|edge=%d"
                                "|cam=%.4f,%.4f\n", raw * 1000.0, dt * 1000.0f,
                        camDt * 1000.0f, g_edgeDir, g_camX, g_camZ);
        }
        /* Not scrolling from an edge until edge_step says so this frame: the block that
           asks it is skipped while a dialog holds the keyboard. */
        g_edgeDir = -1;
        g_edgeBlocked = false;

        /* THE SMOOTH BRUSH IS PUMPED HERE, and it is handed the CLOCK rather than the
           dt above. The dt above has just been clamped so that a stall cannot teleport
           the camera; the brush must not see that clamp, because a frame longer than the
           ceiling would then contribute the ceiling instead of the time it really took
           and a held stroke would be a function of the frame rate again. sbr_frame works
           out its own delta, so there is no dt at this call site for a clamp to reach.
           It also closes a stroke whose button is no longer down -- focus lost, a dialog
           over the map, the page or the mode changed -- which is why the answer to that
           question is handed over with the time. */
        if (g_editOn) sbr_frame((unsigned)now, sbr_stroke_still_held());

        /* NOTHING MAY BE HOLDING THE KEYBOARD. The pause dialog was the only thing
           tested here, so an EDITOR dialog caged the mouse and left this block running:
           the fly camera flew and the arrow keys panned the map behind an open OPEN MAP
           or NEW MAP window, which is the one place the view has to be still. */
        /* g_cxOpen belongs here for the same reason g_optOpen does. The DATABASE page
           swallows key EVENTS, but the camera does not read events -- it reads the
           polled keyboard state every frame, so the arrow keys and the editor's fly
           camera went on driving the view behind a page that had stopped the world. A
           modal that only intercepts events is not modal. */
        if (g_gunLaunch.active) {
            if (sim_over || g_gameOver.valid || !sb_super_armed()) gun_game_launch_cancel();
            else gun_game_launch_update();
        }
        ga_frame(sim_over, dw, dh);
        const Uint8* ks = (g_optOpen || edit_modal_up() || g_cxOpen || g_chatEntry || g_gunLaunch.active
                           || ga_takes_keys())
                          ? NULL : SDL_GetKeyboardState(NULL);
        /* A RALLY DRIVES ON THESE KEYS AND BUTTONS, and nothing below may also pan the
           view on them: the arrows, the edge strip and the right-button push all stand
           down while the race owns the input (rally_mod.h). */
        rly_input_frame(ks, SDL_GetMouseState(NULL, NULL));
        game_loop_camera_input(win, tick_count, mouseC, mouseR, edgeArmed, dw, dh, mscaleX, mscaleY,
                ptOxPts, ptOyPts, ptContained, now, dt, camDt, ks);

        /* THE RIGHT BUTTON'S PUSH, one step a frame on this loop's own clamped dt, from
           the tracked pointer. It sits OUTSIDE the keyboard block on purpose: that block
           stands down while a dialog is up, and the push has to be able to NOTICE a dialog
           and drop its latch rather than be skipped along with it. */
        drop_gestures_under_modal();
        if (!rly_owns_input()) rpush_step((float)mouseC, (float)mouseR, dw, dh, camDt);

        /* THE POINTER CAGE, asked and answered EVERY FRAME rather than on an event. The
           release is why: the window can stop being the active one without this loop
           being handed anything it reads, because SDL_WINDOWEVENT_LEAVE is MOUSE focus
           and a pointer left parked in an edge strip never produces one. That is the
           same asymmetry the edge-scroll focus test above was added for. One window-flag
           read a frame answers both halves, and it must sit OUTSIDE the keyboard block:
           that block is skipped while the pause dialog is up, and the dialog is exactly
           when the cage has to open. */
        {
            const Uint32 wflags = SDL_GetWindowFlags(win);
            /* SDL_WINDOW_FULLSCREEN_DESKTOP carries SDL_WINDOW_FULLSCREEN inside it, so
               this single test accepts both kinds of fullscreen and neither windowed. */
            confine_apply(win, confine_wanted(g_confinePointer != 0,
                                              confine_automated(o),
                                              SDL_GetNumVideoDisplays(),
                                              (wflags & SDL_WINDOW_FULLSCREEN) != 0,
                                              (wflags & SDL_WINDOW_INPUT_FOCUS) != 0,
                                              (wflags & SDL_WINDOW_MOUSE_FOCUS) != 0,
                                              g_editOn || g_playFromEditor,
                                              g_optOpen));
        }

        age_order_marks(dt);

        /* THE ROOM IS HEARD EVERY FRAME, and deliberately ABOVE the pause gate below: a
           player in the options dialog would otherwise drain nothing, so a line sent to
           them would sit in the kernel buffer and that peer would look silent to
           everybody else until they resumed. Neither call advances a turn. */
        if (nm_active()) {
            nm_service();
            net_chat_service();
        }

        /* Did the player change a game control and close the dialog? One compare a frame,
           and see opt_controls_sync for why the write lives here rather than on the eight
           separate paths that clear g_optOpen. */
        opt_settings_sync();

        /* A reboot invalidates everything the frame was holding, so it happens here
           -- after the events, before anything reads the world again. */
        if (edit_service_play(win, o)) {
            paused = g_editOn;
            sim_over = false;
            /* A PLAYTEST OPENS WITH THE EDGE DISARMED, for the reason a mission does.
               This reboot is not a fresh loop: the same locals carry straight across it,
               so edgeArmed is still true from whatever the hand was doing in the editor,
               and the hand was last on the PLAY button, whose right end sits inside the
               window's own wall strip. Without this the map would start panning east the
               instant the mission came up, which is exactly the fault the pointer park
               at mission start exists to prevent. The next move INSIDE the viewport arms
               it again, and that is where the hand has to go anyway. */
            edgeArmed = false;
            perf_trace_cancel_frame();
            continue;
        }

        /* NOTHING ON ONE MACHINE HOLDS A MATCH, and this test used to let three things
           try. The pause key, the pause DIALOG and the codex each stop the world, which
           is right in a campaign and impossible in a game other people are playing: the
           peers do not stop with you. Stopping here does not pause them, it stops this
           machine TAKING ITS TURN, and that turn is what every other peer is waiting on
           -- so the others froze, named the seat at three seconds and ended the match at
           thirty. Opening the pause dialog in a match therefore ended everybody's game
           about a minute later, and from the other side it looked like the match
           finishing on its own.

           A player reading this dialog during a match is not safe, and that is correct:
           a match runs while you think about it. The campaign is untouched, so the pause
           gate's whole question -- did the world advance while the dialog was up -- is
           still asked and still answered the same way there. */
        perf_trace_tick_begin();
        const bool holds_world = !nm_active()
                              && (paused || g_optOpen || codex_holds_the_world());
        if (!holds_world && !sim_over) {
            game_loop_tick(o, exit_reason, SPEED_HZ, next_tick, running, tick_count, frame_count,
                    gameover_ms, gameover_frame, sim_over, real_forcewin_tick, now);
        } else {
            next_tick = now;
        }

        perf_trace_tick_end();

        /* Once per frame, not per motion event: the probe cache inside makes the
           common case (same cell, same selection, same tick) free, and a world that
           ticked under a motionless mouse still refreshes its cursor. */
        update_cursor(dw, dh);

        /* Sound, before the draw rather than after it: the music ring is refilled and
           finished voices retired while the GPU has nothing queued yet, so a long
           decode lands in the gap and not on top of the swap. */
        audio_pump(dw, dh, (int)(dt * 1000.0f),
                   !paused && !g_optOpen && !sim_over && !codex_holds_the_world());

        /* HOW FAR THIS FRAME SITS BETWEEN TWO BRAIN TICKS. The one place g_tickAlpha is
           ever written; see its definition for why that matters to every pixel gate.
           Held at 0 while the world is not advancing, so a paused or finished mission
           shows a still pose rather than one frozen mid-blend at an arbitrary phase. */
        if (!holds_world && !sim_over) {
            double a = 1.0 - (next_tick - now) / TICK_MS;
            if (a < 0.0) a = 0.0;
            if (a > 0.999) a = 0.999;
            /* ONE SWITCH FOR ALL OF IT. "Smooth animations" covers the sub-tick clock
               that blends mesh keyframes and structure stages AND the movement filter,
               because to a player they are one thing: whether the game moves smoothly or
               steps. Off leaves g_tickAlpha at 0, which is exactly the arithmetic that
               shipped before any of this existed. */
            const bool smooth = g_smoothMoveOpt && g_fx.smooth_anim;
            g_tickAlpha  = smooth ? (float)a : 0.0f;
            g_smoothMove = smooth ? 1 : 0;
        } else {
            g_tickAlpha = 0.0f;
            g_smoothMove = 0;    /* a paused world holds still at the engine's own truth */
        }
        /* A RALLY'S OWN SUB-TICK CLOCK, always on and from the period this match's ticks
           really have, which TICK_MS is not at every speed: a racer covers a cell in a
           few ticks and stepping it at the tick rate is not a race (rally_mod.h). */
        rly_frame_clock(!holds_world && !sim_over,
                        1.0 - (next_tick - now) / (1000.0 / SPEED_HZ[game_speed_setting()]));

        ebld_prepare_idle(paused);
        fprof_mark("events + tick + refresh");
        startup_trace_draw_begin();
        perf_trace_draw_begin();
        draw_frame(dw, dh);
        perf_trace_draw_end();
        game_loop_after_draw(running, tick_count, mouseC, mouseR, dw, dh, dwFull, dhFull,
                ptContained, now, dt, camDt);
        fprof_mark("editor + options");
        startup_trace_swap_begin();
        perf_trace_swap_begin();
        picture_before_swap(win);
        SDL_GL_SwapWindow(win);
        gls_frame_end();
        startup_trace_swap_end();
        perf_trace_swap_end();
        fprof_mark("swap");
        fprof_end();
        perf_trace_end_frame(win,dw,dh,tick_count,paused,g_optOpen,holds_world,g_objects.size());
        startup_trace_frame_completed(win, g_objects.size(), g_engineFrame, g_simTicks, dw, dh);
        frame_count++;
        frame_limit_wait(win, (int)(g_fx.fps_limit + 0.5f));

        /* --run is a harness bound, not a player. It must not be able to cut the
           announcement short and throw the verdict away; the dwell is 3 s at most. */
        if (quit_after_ms > 0.0 && !sim_over &&
            (double)SDL_GetTicks() - start_ms >= quit_after_ms)
            running = false;
    }

    /* THE CAGE IS OPENED ON THE WAY OUT, unconditionally and whichever door the mission
       left by. A run that hands the desktop back with the pointer still grabbed has
       broken the machine for everything else on it, and this function has exactly one
       exit, so one call here covers every path into it -- ESC, the window closing, the
       engine stopping, --run expiring and a game-over dwell alike. It costs nothing when
       there was no grab: confine_apply reads the window's flag and returns. */
    confine_apply(win, false);

    {
        double elapsed = ((double)SDL_GetTicks() - start_ms) / 1000.0;
        fprintf(stderr, "ran %.2fs: %d engine ticks (%.2f Hz), %d frames (%.1f fps), %zu objects\n",
                elapsed, tick_count, elapsed > 0 ? tick_count / elapsed : 0.0,
                frame_count, elapsed > 0 ? frame_count / elapsed : 0.0, g_objects.size());
        report_coverage();
        if (g_autoplay)
            fprintf(stderr, "AUTOPLAY|end|%d step(s) run, %d failure(s)\n",
                    autoplay_step, g_autoplayFails);
        if (g_edgePlay)
            fprintf(stderr, "EDGEPLAY|end|%d failure(s)\n", g_edgePlayFails);
        /* Machine readable, for the shell harness: how much world actually happened
           inside this visit, and which door it left by. */
        printf("GAMELOOP|end|ticks=%d|frames=%d|objects=%zu|reason=%d\n",
               tick_count, frame_count, g_objects.size(), exit_reason);
        fflush(stdout);
        report_sound();
    }

    /* An autoplay failure has to reach the shell, or the run is just a story. */
    if (g_autoplayFails || g_edgePlayFails) exit_reason = GAME_EXIT_ERROR;
    perf_trace_end_session();
    return exit_reason;
}

/* ---------------------------------------------------------------------------------- *
 *  game_shutdown -- hand the window back the way it was found.
 *
 *  Every glGenTextures done since game_boot is matched here, and every global that
 *  describes A MISSION (rather than the program, or the command line) goes back to
 *  its start-up value. What deliberately does NOT get reset: the camera MODE, the
 *  zoom limits, --clumptrees, --noshroud and the other switches, because those are
 *  the player's settings and they should survive a trip through the menu.
 *
 *  The brain is not shut down here, and that is on purpose: see boot_brain. It is
 *  loaded once per process and re-armed per mission by CNC_Start_Custom_Instance,
 *  which begins by calling Clear_Scenario() (dllinterface.cpp:1380).
 * ---------------------------------------------------------------------------------- */
void game_shutdown(void)
{
    startup_trace_shutdown();
    /* THE TABLE THE MATCH ENDS ON, taken FIRST, before anything below is pulled down.
       The screen that draws it runs in the shell after this function returns, by which
       time the engine is gone; this is the last moment those numbers exist. Here rather
       than at the end of the live loop because a scripted run and a `shot` never enter
       that loop, and a thing only the live loop can reach is a thing no gate can see --
       which is exactly how the departure handling went four days unwatched.
       Before nm_shutdown, too: the table records whether this was a network match, and
       nm_shutdown is what stops that being answerable. */
    match_stats_capture();
    if (g_gunGraphicsBeforeMatch >= 0) {
        const int restore = g_gunGraphicsBeforeMatch;
        g_gunGraphicsBeforeMatch = -1;
        g_fxpEnhancedLocked = false;
        if (restore != FX_MODE_ENHANCED) {
            gmw_switch_quiet(restore);
            fxp_set_save_path(g_gunSavePath.c_str());
            g_gunSavePath.clear();
            opt_visuals_adopt();
        }
    }
    /* A RALLY HANDS BACK what it took for the match: the player's graphics mode and the
       sidebar (rally_mod.h). */
    rly_shutdown();
    /* THE RAIN STOPS WHEN THE MISSION DOES. Its bed is a LOOPING voice, and a looping
       voice never retires by itself: it holds its mixer slot until it is stopped by
       hand. The only thing that stopped it was the once-a-frame update called from
       draw_frame, so leaving a mission for the menu, where the world is not drawn, left
       it raining over the main menu until the process ended. Here, because this is the
       one function every exit from a mission passes through, scripted or played. */
    rain_audio_stop();
    ambience_free();
    nm_shutdown();   /* says goodbye to the peer if there is one; a no-op otherwise */
    /* THE MISSION IS OVER, AND THE STAGE HAS TO STOP SAYING IT IS RUNNING. Nothing wrote
       g_bootStage on the way out of a mission, so from the first one onward this
       teardown, the score screen, the next briefing movie and the menu behind them all
       carried the "mission running" breadcrumb: a crash line naming a mission start that
       had already finished. The report this mechanism exists for covers mission two
       onward as well, and there the old answer was simply wrong. */
    g_bootStage = "game_shutdown (tearing the mission down)";
    stuck_arm(false);
    /* The texture worker (ebld_mod.h, ebld_async_run) is joined and its job let go here, not
       left for the next mission's pack: a texture still in its hands when the player leaves
       would otherwise hold its decoded copies across the score screen and the menu, and a
       program closing from here would end with the thread still running. */
    ebld_async_drop();
    livery_reset();

    /* TIER 2. The chain's own framebuffers, textures and programs go back with
       everything else a mission allocated. It is legal to call this with the chain
       having never booted; fx_shutdown checks. The DIALS are deliberately NOT reset,
       because boot -> loop -> shutdown repeats on one window and a tuning session
       that lost its values every time the player returned to the menu would be
       useless. */
    mesh_batch_clear();g_terrainShadowKey.clear();
    mesh_wind_unique_clear();
    fx_shutdown();
    bounce_shutdown();      /* the ground bounce's map (bounce_mod.h) */
    smoke_lit_shutdown();   /* lit smoke's depth copy (effects_mod.h) */

    /* Hand the score back. The mission owned the playlist; the menu owns MAP1 and
       restarts it on its way in, so this stops rather than fades: the fade is the
       menu's, over its own quarter second, and doing it twice would just be a dip. */
    if (g_au) {
        cnc_music_set_playlist(g_au, 0);
        cnc_music_stop(g_au);
    }
    g_sfxAsked = g_sfxPlayed = g_voxAsked = g_voxPlayed = 0;
    g_defeatSaid = 0;
    g_checkLocalDefeat = false;

    /* The pause dialog belongs to a mission: its texture goes back with everything
       else boot allocated, and the next mission opens it closed. This is the ninth and
       last way g_optOpen goes false, and the only one that does not call cur_unlock
       itself: cur_free() below drops the pointer override with everything else, so a
       mission torn down with the dialog up cannot leave the next one holding the arrow. */
    opt_free();
    /* AND THE CODEX, for the same reason opt_free is called here: a page left open
       across a teardown carries codex_holds_the_world() into the NEXT mission and
       freezes its tick loop from the first frame, with no way in to close it. */
    codex_close();
    g_autoLeave = 0;

    /* Order matters exactly once: the cursor holds pointers into the sidebar's DOS
       pack, so it has to let go before sb_free frees that pack. */
    cur_free();
    if(g_ehPowerGlyph){glDeleteTextures(1,&g_ehPowerGlyph);g_ehPowerGlyph=0;}
    sb_free();
    dos2d_free();
    ra3d_free();          /* Red Alert's 3D ground and its strips (ra3d_terrain.h) */
    g_ra3dRefusedScene.clear();   /* and a refusal of its Enhanced set for want of memory */
    rm_inf_close();
    new_sprites_close();
    dosinf_free();
    n64inf_free();
    dosmake_free();
    g_makeLastFrame.clear();
    /* A light must not survive the mission that lit it: g_engineFrame restarts, so a
       track left behind would read as freshly seen and hang a glow over the new map. */
    g_fxLightTrack.clear();
    g_makeMisses.clear();
    efx_free();
    verdict_free();
    dostib_free();
    tib3d_free();
    doscrate_free();
    smudge_free();
    bibenh_free();
    decalenh_free();
    /* THE GRASS BELONGS TO THE MISSION. g_grassTile holds byte offsets into a buffer name
       the next mission will reuse, and the ground colour texture was read back off THIS
       pack's atlas. Freed before pack_free for the same reason the shatter cache is: the
       indices it holds are about to stop meaning anything. */
    grass_free();
    grass_crush_free();
    /* The ground's static buffers: their key would rebuild them on the next map anyway,
       but the names belong to this mission's context like every other buffer here. */
    terrain_surface_free();
    ground_static_free();
    tcache_free();
    clear_blend_free();
    /* The sea's field, land textures and soft-coast sheets (water_mod.h): kept, they are
       a dead copy the next mission adds its own beside. */
    water_mission_free();
    /* The ground tracks hold no pack index, but they do hold a texture, and a texture
       name outliving the context that made it is how a later mission draws somebody
       else's art. */
    treadmark_free();
    /* THE TREES, THE BUSHES, THE SKY AND THE GROUND PATCHES, which game_boot loads
       afresh for every mission and nothing used to give back: each mission stacked a new
       set of their textures on the old ones, about 60 MB of live heap a mission, most of
       it the patches. tree3d_free had existed all along with no caller. The authored models and
       the Unity explosion are NOT here on purpose: their loaders run once per process and
       keep their textures for every later mission. */
    foliage3d_free();
    sky3d_free();
    mottle_free();
    shroud_free();
    pack_free(g_pack);

    gpu_prof_reset();
    /* Authored models and their appended torn-cap geometry live for the process.
       Preserve the matching rig indices while retiring mission physics. */
    g_m3Corpses.clear(); infdeath_reset(false);g_vehicleMgPending.clear();g_vehicleMgShots=0;
    if(g_tibGpuReset) g_tibGpuReset();
    g_wallPrevCells.clear();g_wallPrevValid=false;
    g_orderQ.clear();
    g_muzzleGeom.clear(); g_cartDimw.clear(); g_cartZoff.clear();
    g_objects.clear(); ++g_liveryObjectRevision;
    g_riders.clear();
    g_cargoLinks.clear();
    g_selected.clear();
    g_orderMarks.clear();
    g_marks.clear();
    g_anim.clear();
    /* The soldiers' pose cache holds one frame at a time, but its blocks are sized by this
       mission's crowd; they go back with the soldiers, so the next mission starts empty. */
    m3_pose_free();
    g_unitAim.clear();
    g_animPicks.clear();
    g_spriteMisses.clear();
    g_fallbackTypes.clear();
    g_terrainMissSeen.clear();
    g_fbSeen.clear();
    g_gateShroudBuf.clear();
    /* THE CHAT AND THE FEED BELONG TO THE MATCH THAT SAID THEM. Lines age by engine tick
       and the next match's clock starts again, so a line spoken at tick 8000 of the last
       match read as 8000 ticks YOUNGER than anything said in the new one and sat on the
       screen for nine minutes of it; the first online playtest saw the previous room's
       conversation over a fresh match, on the host only, because the joiners had started
       new processes and the host had not. Only the editor and a slot load cleared these. */
    feed_reset();

    harvestfx_reset();
    g_engineFrame = -1;
    g_windFrame = -1;
    g_flightFloor.clear();
    ant3d::live.clear(); ant3d::dead.clear(); ant3d::lastTick=-1;
    g_tickAlpha = 0.0f;
    g_smoothMove = 0;
    g_smoothPos.clear();     /* last tick's positions belong to the last mission */
    g_stageSmooth.clear();
    g_c3dReady = false;      /* re-resolve the cursor models against the next pack */

    /* THE DYING AND THE RUBBLE BELONG TO THE MISSION THAT DID THEM, and until now only
       ONE of these nine calls was here. game_load_slot has had the whole set since it was
       written (see the block beside its own shatter_reset), and the note on g_dmgCache
       claims "game_shutdown clears it through here" -- which was simply not true: grep
       gave dmg_reset exactly one caller and it was in game_load_slot.
       Reported: "When winning a skirmish map, and starting a new match, it starts
       when the last one ended, instead of starting a fresh map."

       MEASURED, on a win followed by a change of map: thirteen pieces and 155 triangles of
       the Construction Yard the player had just destroyed on SCM01EA were still in the
       live pool at SCM07EA's first frame, and DRAWN -- grey slabs, a red panel and a
       girder lying on a beach that had never had a building on it. They aged out only
       when their own linger timer expired, three to five seconds into the new match.
       The vanish sweep did the same thing with units: three phantom UNITDEATH lines at
       the OLD map's coordinates, reported against the new one, on match two's first dump.

       WHY THE SHATTER'S OWN GUARD DID NOT CATCH IT, and this is the part worth keeping:
       shatter_step's defence is `if (frame < g_shatLastTick) clear the pool`, which assumes
       a new mission restarts the clock. The ENGINE's Frame global does not restart -- match
       two boots at whatever frame match one stopped at and counts on from there (measured:
       0, then 300, then 600). So that arm is dead code on exactly the path it was written
       for, and neither side cleared the pool. The two defects composed, which is why this
       reached the project owner. */
    g_bldCellInit = false;   /* the footprint map is the LAST map's until this is false */
    g_vanished.clear();
    g_unitPrevPos.clear();
    g_unitPrevHouse.clear();
    g_unitPrev.clear();
    g_handDoor.clear();      /* the Hand of Nod gates, and the soldiers they last saw */
    g_handPrevInf.clear();
    g_handPrevValid = false;
    shatter_reset();
    ebld_reset();            /* the remastered buildings' pieces, for the same reason */
    evhc_reset();            /* and the remastered vehicles' motion and wrecks */
    vehicle_budget_reset();
    eplc_reset();            /* and the structures going up part by part */
    dmg_reset();
    efx_mesh_reset();
    g_deathFirstFrame.clear();

    g_shroudFetchedFrame = -2;
    g_shroudOk = false;
    g_shroudLastMs = 0.0;
    g_mapX = g_mapY = 0; g_mapW = g_mapH = 64; g_theater = 0;
    g_gridW = g_gridH = 64;            /* the world grid follows the pack; none is loaded */
    shroud_set_world_grid(65, 65);
    g_camX = g_camZ = 0.0f;
    g_viewApplied = false;
    g_viewValid = false;
    g_mouseScrC = g_mouseScrR = -1.0f;
    g_nFallback = g_nMesh = g_nSprite = g_nInvisible = g_nComposed = 0;
    g_nClumpModel = 0;
    g_nNoCartType = g_nVShadow = 0;
    g_autoplayFails = 0;
    g_scriptFails = 0;
    g_clip_to_map = true;
    g_clamp_camera = true;
    g_cursorOn = true;

    /* The OS pointer was hidden for the DOS cursor. Give it back, or the menu that
       comes next is navigated blind. */
    SDL_ShowCursor(SDL_ENABLE);

    /* Nothing is running now. game_boot stamps the next mission's own first stage. */
    g_bootStage = "between missions (menu, movies, briefing)";
    memledger_shutdown_note();   /* a test switch: what this mission left behind (memledger_gl.h) */
}
