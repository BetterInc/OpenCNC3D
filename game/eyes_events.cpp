/* eyes_events.cpp -- window, key and mouse events.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

GAME_SPLIT_NOINLINE void game_loop_scripted_input(int& exit_reason, double& start_ms,
        bool& running, int& frame_count, double& autoesc_ms, bool& autoesc_sent,
        double& autoabort_ms, double& autoleave_dialog_ms, double& gameover_ms, int& gameover_frame,
        const double& camflip_ms, double& next_flip_ms, int& pressKeyFrame,
        int (&pressKeyBefore)[5], const float& mscaleX, const float& mscaleY)
{
        /* --camflip: push a REAL C keydown on a timer, so the camera toggle can be
           watched (or tested) with nobody at the keyboard. It goes through the same
           handler a hand's C does; nothing is special-cased, which is the point. */
        if (camflip_ms > 0.0 && (double)SDL_GetTicks() - start_ms >= next_flip_ms) {
            SDL_Event k;
            memset(&k, 0, sizeof(k));
            k.type = SDL_KEYDOWN;
            k.key.state = SDL_PRESSED;
            k.key.keysym.sym = SDLK_c;
            k.key.keysym.scancode = SDL_SCANCODE_C;
            SDL_PushEvent(&k);
            next_flip_ms += camflip_ms;
        }

        /* --presskey: the key, once, and three frames later what it opened. Every
           surface a key can open is compared against itself before the press, so a key
           that does nothing reads all five unchanged. */
        if (pressKeyFrame >= 0) {
            const int now[5] = { fxp_is_open() ? 1 : 0, g_optOpen ? 1 : 0, g_cxOpen ? 1 : 0,
                                 g_freeCam ? 1 : 0, g_chatEntry ? 1 : 0 };
            if (pressKeyFrame == 0 && (double)SDL_GetTicks() - start_ms >= 1000.0) {
                const SDL_Keycode key = SDL_GetKeyFromName(g_pressKey);
                if (key == SDLK_UNKNOWN) {
                    printf("PRESSKEY|%s|FAIL|SDL knows no key by that name\n", g_pressKey);
                    pressKeyFrame = -2;
                } else {
                    SDL_Event k;
                    memset(&k, 0, sizeof(k));
                    k.type = SDL_KEYDOWN;
                    k.key.state = SDL_PRESSED;
                    k.key.keysym.sym = key;
                    k.key.keysym.scancode = SDL_GetScancodeFromKey(key);
                    SDL_PushEvent(&k);
                    memcpy(pressKeyBefore, now, sizeof now);
                    pressKeyFrame = frame_count > 0 ? frame_count : 1;
                }
            } else if (pressKeyFrame > 0 && frame_count >= pressKeyFrame + 3) {
                int changed = 0;
                for (int s = 0; s < 5; s++) changed += (now[s] != pressKeyBefore[s]);
                printf("PRESSKEY|%s|cooked=%d|panel=%d>%d|dialog=%d>%d|database=%d>%d"
                       "|freecam=%d>%d|chat=%d>%d|changed=%d\n", g_pressKey, FXP_COOKED,
                       pressKeyBefore[0], now[0], pressKeyBefore[1], now[1],
                       pressKeyBefore[2], now[2], pressKeyBefore[3], now[3],
                       pressKeyBefore[4], now[4], changed);
                fflush(stdout);
                pressKeyFrame = -2;
            }
        }

        /* Do_Win/Do_Lose's dwell: 3 seconds of the announcement plus the EVA line,
           then the loop returns the verdict and the shell takes over (win movie,
           score, map -- or the lose movie and a retry). CountDownTimer.Set(3s) in
           scenario.cpp, transcribed. */
        if (g_gameOver.valid && gameover_ms < 0.0) {
            /* The reveal is armed in ev_cb, where the verdict actually arrives. */
            gameover_ms = (double)SDL_GetTicks();
            gameover_frame = frame_count;
        }
        /* The dwell starts when the BANNER does. Without this the reveal would eat the
           announcement's own three seconds and the words would flash past. */
        if (g_gameOver.valid && gameover_ms >= 0.0 && !verdict_banner_due()) {
            gameover_ms = (double)SDL_GetTicks();
            gameover_frame = frame_count;
        }
        if (gameover_ms >= 0.0 && (double)SDL_GetTicks() - gameover_ms >= 3000.0 &&
            g_playFromEditor) {
            /* A playtest's verdict returns to the editor, with the result said as a
               toast rather than as the end of the program. The local dwell state is
               reset here because the loop survives -- nothing else will reset it. */
            const bool won = g_gameOver.win;
            gameover_ms = -1.0;
            g_gameOver.valid = false;
            edit_request_edit();
            edit_toast(won ? EUI_GREEN : EUI_DANGER,
                       won ? "PLAYTEST: MISSION ACCOMPLISHED" : "PLAYTEST: MISSION FAILED",
                       "back in the editor; the map is as you saved it");
            printf("GAMEOVER|playtest|%s|back-to-editor\n", won ? "won" : "lost");
            fflush(stdout);
        }
        if (gameover_ms >= 0.0 && (double)SDL_GetTicks() - gameover_ms >= 3000.0) {
            running = false;
            exit_reason = g_gameOver.win ? GAME_EXIT_WON : GAME_EXIT_LOST;
            /* The proof that the announcement was actually ON SCREEN, not just
               reached: how many frames were drawn, and for how long. A one-frame
               flash (the bug the project owner hit) reads as frames=1. */
            printf("GAMEOVER|dwell|frames=%d|ms=%.0f\n",
                   frame_count - gameover_frame,
                   (double)SDL_GetTicks() - gameover_ms);
            fflush(stdout);
        }

        if (autoesc_ms > 0.0 && !autoesc_sent &&
            (double)SDL_GetTicks() - start_ms >= autoesc_ms) {
            SDL_Event esc;
            memset(&esc, 0, sizeof(esc));
            esc.type = SDL_KEYDOWN;
            esc.key.state = SDL_PRESSED;
            esc.key.keysym.sym = SDLK_ESCAPE;
            esc.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
            SDL_PushEvent(&esc);
            autoesc_sent = true;
            g_autoLeave = 1;
            fprintf(stderr, "autoesc: pushed a real ESCAPE keydown at %.2fs\n",
                    ((double)SDL_GetTicks() - start_ms) / 1000.0);
        }

        /* --autorestate: Restate first, then the box's own button, and only then the
           departure below. Each step waits for the page it needs, so a slow movie or a
           missing rectangle cannot make two clicks land on one page. */
        if (g_autorestate && g_autoLeave == 1 && g_optOpen && g_autorestateStep < 3) {
            if (g_autorestateStep == 0 && g_optState.page == DOPT_PAGE_OPTIONS) {
                if (dopt_item_disabled(&g_optState, DOPT_RESTATE)) {
                    printf("RESTATE|disabled|no briefing text and no movie for %s\n",
                           g_bootScen);
                    fflush(stdout);
                    g_autorestateStep = 3;
                } else {
                    opt_push_abort_click(mscaleX, mscaleY, DOPT_RESTATE, "Restate");
                    g_autorestateStep = 1;
                }
            } else if (g_autorestateStep == 1 && g_optState.page == DOPT_PAGE_RESTATE) {
                int li;
                printf("RESTATE|open|lines=%d|video=%d|box=%d,%d %dx%d\n",
                       g_optState.brlines, g_optState.rvideo, g_optState.rx,
                       g_optState.ry, g_optState.rw, g_optState.rh);
                for (li = 0; dopt_brief_line(&g_optState, li); li++)
                    printf("RESTATE|line|%s\n", dopt_brief_line(&g_optState, li));
                fflush(stdout);
                opt_push_abort_click(mscaleX, mscaleY, DOPT_R_LEFT,
                                     g_optState.rvideo ? "Video" : "OK");
                g_autorestateStep = 2;
            } else if (g_autorestateStep == 1 && g_optState.page == DOPT_PAGE_OPTIONS
                       && !g_briefText[0]) {
                /* no text: the click went straight to the movie, no box was shown */
                g_autorestateStep = 2;
            } else if (g_autorestateStep == 2 && g_optState.page == DOPT_PAGE_OPTIONS) {
                g_autorestateStep = 3;      /* OK put the pause page back */
            }
        }

        /* --autosave, the same shape as --autorestate above. */
        if (g_autosave && g_autoLeave == 1 && g_optOpen && g_autosaveStep < 3) {
            if (g_autosaveStep == 0 && g_optState.page == DOPT_PAGE_OPTIONS) {
                if (dopt_item_disabled(&g_optState, DOPT_SAVE)) {
                    printf("AUTOSAVE|disabled\n");
                    fflush(stdout);
                    g_autosaveStep = 3;
                } else {
                    opt_push_abort_click(mscaleX, mscaleY, DOPT_SAVE, "Save Mission");
                    g_autosaveStep = 1;
                }
            } else if (g_autosaveStep == 1 && g_optState.page == DOPT_PAGE_SLOTS) {
                SDL_Event k;
                printf("AUTOSAVE|dialog|rows=%d|sel=%d|descr=%s\n", g_optState.sl.nrows,
                       g_optState.sl.sel, dopt_slot_descr(&g_optState));
                fflush(stdout);
                memset(&k, 0, sizeof k);
                k.type = SDL_KEYDOWN;
                k.key.state = SDL_PRESSED;
                k.key.keysym.sym = SDLK_RETURN;
                k.key.keysym.scancode = SDL_SCANCODE_RETURN;
                SDL_PushEvent(&k);
                g_autosaveStep = 2;
            } else if (g_autosaveStep == 2) {
                g_autosaveStep = 3;
            }
        }

        /* --autoload, the same shape as --autorestate above. */
        if (g_autoload && g_autoLeave == 1 && g_optOpen && g_autoloadStep < 3) {
            if (g_autoloadStep == 0 && g_optState.page == DOPT_PAGE_OPTIONS) {
                if (dopt_item_disabled(&g_optState, DOPT_LOAD)) {
                    printf("AUTOLOAD|disabled|no slots to load\n");
                    fflush(stdout);
                    g_autoloadStep = 3;
                } else {
                    opt_push_abort_click(mscaleX, mscaleY, DOPT_LOAD, "Load Mission");
                    g_autoloadStep = 1;
                }
            } else if (g_autoloadStep == 1 && g_optState.page == DOPT_PAGE_SLOTS) {
                SDL_Event k;
                int ri;
                printf("AUTOLOAD|dialog|rows=%d|sel=%d\n", g_optState.sl.nrows,
                       g_optState.sl.sel);
                for (ri = 0; dopt_slot_row_text(&g_optState, ri); ri++)
                    printf("AUTOLOAD|row|%d|slot=%d|%s%s\n", ri, g_optState.sl.rows[ri].slot,
                           dopt_slot_row_text(&g_optState, ri),
                           g_optState.sl.rows[ri].disabled ? "|unloadable" : "");
                fflush(stdout);
                memset(&k, 0, sizeof k);
                k.type = SDL_KEYDOWN;
                k.key.state = SDL_PRESSED;
                k.key.keysym.sym = SDLK_RETURN;
                k.key.keysym.scancode = SDL_SCANCODE_RETURN;
                SDL_PushEvent(&k);
                g_autoloadStep = 2;
            } else if (g_autoloadStep == 2) {
                g_autoloadStep = 3;
            }
        }

        /* The second half of a scripted departure: the dialog is up, so click Abort.
           Under --autoabort it dwells first, and the dwell is the point: ticks that
           accumulate while the dialog sits open are the proof the world did NOT
           pause. Clicking on the next frame proves only that Abort works. */
        if (g_autoLeave == 1 && g_optOpen && (!g_autorestate || g_autorestateStep >= 3)
            && (!g_autoload || g_autoloadStep >= 3) && (!g_autosave || g_autosaveStep >= 3)) {
            double now_ms = (double)SDL_GetTicks();
            if (autoleave_dialog_ms < 0.0) {
                autoleave_dialog_ms = now_ms;
                if (autoabort_ms > 0.0)
                    fprintf(stderr, "autoleave: dialog open, dwelling %.1fs before "
                            "Abort so the pause itself is on trial\n",
                            autoabort_ms / 1000.0);
            }
            if (now_ms - autoleave_dialog_ms >= autoabort_ms) {
                opt_push_abort_click(mscaleX, mscaleY, DOPT_ABORT, "Abort Mission");
                g_autoLeave = 2;
            }
        }

        /* THE THIRD STEP, new because the mission no longer ends on that click. Abort
           now raises the confirmation the 1995 dialog raises, so a scripted departure has
           to answer it. The dwell stays on step 1 above, where it belongs: it is there to
           prove the world does not tick while the dialog is open, and the confirmation is
           part of the same paused stretch.

           Without this, --autoesc and --autoplay stop at an open message box and never
           leave, which is exactly how G13 caught this: aborted=0 with the dialog still up. */
        if (g_autoLeave == 2 && g_optOpen
            && g_optState.page == DOPT_PAGE_CONFIRM) {
            opt_push_abort_click(mscaleX, mscaleY, DOPT_CF_ABORT, "Abort (confirmation)");
            g_autoLeave = 3;
        }
}

/* The events that never reach the handler chain. True is the poll loop's `continue`. */
GAME_SPLIT_NOINLINE bool game_loop_event_filter(SDL_Window* const win, int& mouseC,
        int& mouseR, int& dw, int& dh, const float& mscaleX, const float& mscaleY,
        const int& dwFull, const int& dhFull, int& ptOxPts, int& ptOyPts, int& ptContained,
        SDL_Event& e)
{
            if ((e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT)
                || (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST))
                g_gunHeldChoice = -1;
            if (g_gunLaunch.active) {
                if (e.type == SDL_KEYDOWN && !e.key.repeat) gun_game_launch_key(e.key.keysym.sym);
                if (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT
                    || e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEWHEEL)
                    return true;
            }
            /* THE DATABASE PAGE IS MODAL, and the capture is here rather than woven into
               the branches below because "modal" has to mean every key, not the ones
               somebody remembered. A hotkey that queues a Mammoth Tank while the player
               is reading about Mammoth Tanks is the whole class of bug this closes.
               The MOUSE is not captured here: the tab strip stays live above the page,
               so the left button goes through sb_click first and the page takes what is
               left. See the left-button branch below. */
            if (g_cxOpen) {
                if (game_enhanced_menu_enabled()) em_sound_event(&e, win);
                /* NO !e.key.repeat HERE. codex_key answers true for every key, which is
                   the whole point of a modal page; letting auto-repeat through means a
                   HELD hotkey still reaches the game's own handlers while the page is
                   up, which is the same bug as not capturing it at all. */
                if (e.type == SDL_KEYDOWN && codex_key(e.key.keysym.sym))
                    return true;
                if (e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT) return true;
                if (e.type == SDL_MOUSEWHEEL) { codex_wheel(e.wheel.y); return true; }
            }
            if (ptContained) {
                /* Inside the viewport the event is the game's, shifted into its frame;
                   outside it belongs to the editor chrome, which is hover-live but
                   INERT: the one control that still acts is the play button, which now
                   reads STOP. ESC anywhere goes home. */
                const float gwPts = (float)dw / (mscaleX > 0 ? mscaleX : 1.0f);
                const float ghPts = (float)dh / (mscaleY > 0 ? mscaleY : 1.0f);
                if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE &&
                    !g_optOpen) {
                    edit_request_edit();
                    return true;
                }
                if (e.type == SDL_MOUSEMOTION) {
                    const float fx = (float)e.motion.x, fy = (float)e.motion.y;
                    const bool in = fx >= ptOxPts && fx < ptOxPts + gwPts &&
                                    fy >= ptOyPts && fy < ptOyPts + ghPts;
                    if (!in) {
                        /* chrome hover: buttons light, nothing acts but STOP */
                        eui_hover(fx * mscaleX, fy * mscaleY, dwFull, dhFull);
                        /* AND THE GAME'S POINTER IS NOWHERE, which is the same answer
                           the window leave gives when the hand leaves the window. It
                           used to be left standing at whatever the last report inside
                           the viewport was, and that is a scroll trigger if the report
                           landed in a strip: the map then panned for as long as the
                           pointer was over the panel, and whether it did depended on
                           nothing but how fast the hand crossed the seam. A pointer out
                           here is answered by the wall rule in the pan block or it is
                           not answered at all. */
                        mouseC = mouseR = -1;
                        g_mouseScrC = g_mouseScrR = -1.0f;
                        return true;
                    }
                    /* inside the game: the game's cursor is the only pointer */
                    g_euiHotKind = 0;
                    g_euiHotArg = -1;
                    g_euiMouseX = -1.0f;
                    g_euiMouseY = -1.0f;
                    e.motion.x -= (int)ptOxPts;
                    e.motion.y -= (int)ptOyPts;
                } else if (e.type == SDL_MOUSEBUTTONDOWN ||
                           e.type == SDL_MOUSEBUTTONUP) {
                    const float fx = (float)e.button.x, fy = (float)e.button.y;
                    const bool in = fx >= ptOxPts && fx < ptOxPts + gwPts &&
                                    fy >= ptOyPts && fy < ptOyPts + ghPts;
                    if (!in) {
                        if (e.type == SDL_MOUSEBUTTONDOWN &&
                            e.button.button == SDL_BUTTON_LEFT && !g_optOpen) {
                            int parg = -1;
                            const int phit = eui_hit(fx * mscaleX, fy * mscaleY,
                                                     dwFull, dhFull, &parg);
                            if (phit == EUI_PLAY) edit_request_edit();
                        }
                        return true;
                    }
                    e.button.x -= (int)ptOxPts;
                    e.button.y -= (int)ptOyPts;
                } else if (e.type == SDL_MOUSEWHEEL) {
                    int mwx = 0, mwy = 0;
                    SDL_GetMouseState(&mwx, &mwy);
                    const bool in = (float)mwx >= ptOxPts &&
                                    (float)mwx < ptOxPts + gwPts &&
                                    (float)mwy >= ptOyPts &&
                                    (float)mwy < ptOyPts + ghPts;
                    if (!in) return true;
                }
            }
            /* Under --autoplay the real mouse is not a player. See AP_WHICH. */
            if (g_autoplay) {
                if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) &&
                    e.button.which != AP_WHICH) return true;
                if (e.type == SDL_MOUSEMOTION && e.motion.which != AP_WHICH) return true;
                if (e.type == SDL_MOUSEWHEEL) return true;
            }
            /* THE MOUSE SCHEME AND THE MAP DRAG BUTTON, and this is the ONE place a
               physical button is turned into the job it does. Every reader below takes
               the button off this event, so one exchange here reaches the map click, the
               band, the order, the radar and the build sidebar together and nothing
               downstream has to learn the settings exist.
                 - LEFT-HANDED exchanges the left and right buttons.
                 - THE DRAG BUTTON: a side button chosen to drag the map arrives below as
                   the middle button, which is the one the grab code answers, and the
                   middle button itself then grabs nothing (its press is dropped; its
                   release is kept, so a drag begun before the change can still end). The
                   right button chosen to drag is latched on its press, further down.
               (The Modern scheme changes no button: it changes what the right button's
               click does, and is handed to ui_rbtn_down and ui_lbtn_release there.)
               FIVE THINGS ARE HELD BACK, each for its own reason:
                 - a controller's click carries PAD_WHICH and always means the 1995 thing,
                   since A and B are not a left and a right hand;
                 - a synthetic press carries AP_WHICH, so a scripted plan keeps the
                   buttons it asked for whatever a cfg lying in the folder has set;
                 - the pause dialog reads no button but the left one, so a swap there
                   would only make its single button unreachable;
                 - the tuning panel is an instrument, not the game;
                 - the editor reads the held-button MASK as well as the event -- the
                   terrain stroke, the team-order drag and the zone paint all do. A mask
                   that cannot be exchanged alongside would give a stroke that begins
                   under one button and continues under the other.
               A rally reads its fire and item buttons for itself (rally_mod.h) and keeps
               the exchange but not the drag button.
               The editor chrome outside a playtest viewport needs no mention: those
               events have already been dealt with and skipped above this line.
               THE SCRIPT VERBS NEED NO MENTION EITHER. They call the ui_ functions
               directly and never build an SDL event, so a gate that clicks "left" cannot
               reach this statement and the suite cannot turn into a function of a
               player's setting. */
            if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) &&
                e.button.which != AP_WHICH && e.button.which != PAD_WHICH &&
                !g_optOpen && !g_editOn && !fxp_is_open()) {
                if (fx_mouse_scheme(&g_fx) == FX_MOUSE_LEFTHANDED) {
                    if (e.button.button == SDL_BUTTON_LEFT)
                        e.button.button = SDL_BUTTON_RIGHT;
                    else if (e.button.button == SDL_BUTTON_RIGHT)
                        e.button.button = SDL_BUTTON_LEFT;
                }
                const int grab = fx_grab_button(&g_fx);
                if (grab != FX_GRAB_MIDDLE && !rly_owns_input()) {
                    const Uint8 side = grab == FX_GRAB_SIDE1 ? SDL_BUTTON_X1
                                     : grab == FX_GRAB_SIDE2 ? SDL_BUTTON_X2 : 0;
                    if (side && e.button.button == side)
                        e.button.button = SDL_BUTTON_MIDDLE;
                    else if (e.button.button == SDL_BUTTON_MIDDLE && e.type == SDL_MOUSEBUTTONDOWN)
                        return true;
                }
            }
            /* AN OPEN GUN GAME ABILITY GAME takes the buttons, the wheel and Escape, and a
               keyboard game takes every key; a mouse game leaves the other keys to the
               game so the unit keeps moving. Pointer moves are seen and passed on.
               A DIALOG OR THE CHAT LINE OPENED OVER IT (a key the game left alone) takes
               the input back at once, as it is drawn on top; ga_frame then closes the
               game, which is hidden under it, without counting a try. */
            if (ga_open() && !g_optOpen && !g_chatEntry && !g_cxOpen) {
                bool taken = false;
                if (e.type == SDL_MOUSEMOTION)
                    taken = ga_input(0, e.motion.x * mscaleX, e.motion.y * mscaleY, 0, 0, 0, false);
                else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP)
                    taken = ga_input(e.type == SDL_MOUSEBUTTONDOWN ? 1 : 2, e.button.x * mscaleX, e.button.y * mscaleY,
                                     e.button.button, 0, 0, false) || true;
                else if (e.type == SDL_MOUSEWHEEL)
                    taken = ga_input(3, g_mouseScrC, g_mouseScrR, 0, e.wheel.y > 0 ? 1 : e.wheel.y < 0 ? -1 : 0, 0, false) || true;
                else if (e.type == SDL_KEYDOWN)
                    taken = ga_input(4, g_mouseScrC, g_mouseScrR, 0, 0, e.key.keysym.sym, e.key.repeat != 0);
                else if ((e.type == SDL_KEYUP || e.type == SDL_TEXTINPUT) && ga_takes_keys())
                    taken = true;
                if (taken) return true;
            }
    return false;
}

GAME_SPLIT_NOINLINE void game_loop_ev_options(SDL_Window* const win, const GameOpts* const o,
        int& exit_reason, bool& running, bool& sim_over, int& mouseC, int& mouseR,
        const float& mscaleX, const float& mscaleY, SDL_Event& e)
{
                if (g_optEnhanced) em_sound_event(&e, win);
                int act = DOPT_ACT_NONE, dx, dy;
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
                    case SDLK_BACKSPACE: k = DOPT_KEY_BACKSPACE; break;
                    default: break;
                    }
                    if (k) act = em_opt_key(&g_optState, k);
                } else if (e.type == SDL_TEXTINPUT) {
                    /* The save dialog's description field. Every other page ignores
                       typing, and dopt_text knows which page it is on. */
                    dopt_text(&g_optState, e.text.text);
                } else if (e.type == SDL_MOUSEMOTION) {
                    opt_to_dos((int)(e.motion.x * mscaleX), (int)(e.motion.y * mscaleY),
                               &dx, &dy);
                    mouseC = (int)(e.motion.x * mscaleX);
                    mouseR = (int)(e.motion.y * mscaleY);
                    /* keep the one true pointer position fresh: the dialog's cursor
                       IS the game cursor now, drawn from g_mouseScrC/R */
                    g_mouseScrC = (float)mouseC;
                    g_mouseScrR = (float)mouseR;
                    act = em_opt_motion(&g_optState, dx, dy);
                } else if (e.type == SDL_MOUSEBUTTONDOWN &&
                           e.button.button == SDL_BUTTON_LEFT) {
                    opt_to_dos((int)(e.button.x * mscaleX), (int)(e.button.y * mscaleY),
                               &dx, &dy);
                    act = em_opt_press(&g_optState, dx, dy);
                } else if (e.type == SDL_MOUSEBUTTONUP &&
                           e.button.button == SDL_BUTTON_LEFT) {
                    opt_to_dos((int)(e.button.x * mscaleX), (int)(e.button.y * mscaleY),
                               &dx, &dy);
                    act = em_opt_release(&g_optState, dx, dy);
                } else if (e.type == SDL_MOUSEWHEEL) {
                    /* The wheel over the Advanced column or the jukebox list. It needs no
                       pointer position: dopt_scroll moves whichever page is showing, and
                       while this dialog is up it owns every event anyway, so there is
                       nothing else on screen the wheel could have been meant for. */
                    opt_scroll(-e.wheel.y);
                }

                /* The pointer override goes down with the dialog, on every door out of
                   it, including ESC (which arrives here as DOPT_ACT_RESUME) and a save
                   or load that fails and therefore does NOT close. See cur_lock. */
                if (act == DOPT_ACT_RESUME) {
                    g_optOpen = false;
                    cur_unlock();
                    printf("OPTIONS|resume\n");
                    fflush(stdout);
                } else if (act == DOPT_ACT_SAVE) {
                    if (opt_do_save()) { g_optOpen = false; cur_unlock(); }
                } else if (act == DOPT_ACT_LOAD) {
                    if (opt_do_load()) {
                        g_optOpen = false;
                        cur_unlock();
                        if (g_pendingLoadSlot >= 0) {
                            /* another mission's slot: out through the shell */
                            running = false;
                            exit_reason = GAME_EXIT_LOADSLOT;
                        }
                    }
                } else if (act == DOPT_ACT_DELETE) {
                    opt_do_delete();
                } else if (act == DOPT_ACT_VIDEO) {
                    /* RESTATE'S VIDEO. goptions.cpp:375-390: the dialog ends, the
                       briefing movie plays (the requirement if its file exists, else the
                       action movie), and the game is drawn again underneath. The
                       world stays paused for the length of the movie exactly as it
                       was for the dialog: nothing here ticks the brain. The dialog is
                       closed BEFORE the movie so that a player who closes the window
                       during it leaves through the ordinary door. */
                    const char* mv = brief_video_name();
                    g_optOpen = false;
                    cur_unlock();
                    if (g_moviePlay && mv[0]) {
                        gls_foreign_begin("movie");
                        stuck_arm(false);       /* (a movie draws no frame of the mission) */
                        const int r = g_moviePlay(g_movieUser, mv);
                        stuck_arm(true);
                        gls_forget_foreign();   /* the movie drew in another translation unit */
                        printf("OPTIONS|restate|video|%s|%s|frame=%d\n", mv,
                               r ? "played" : "window-closed", g_engineFrame);
                        fflush(stdout);
                        if (!r) { running = false; exit_reason = GAME_EXIT_APP; }
                        else {
                            /* The movie turned the OS pointer off; the mission draws
                               its own and expects the host's hidden, which is how
                               game_boot leaves it. */
                            SDL_ShowCursor(SDL_DISABLE);
                            if (g_autorestateShot) g_grabNextFrame = true;
                        }
                    } else {
                        printf("OPTIONS|restate|video|none|no player or no file\n");
                        fflush(stdout);
                    }
                    if (g_autorestate && g_autorestateStep == 2) {
                        /* The departure carries on: reopen the dialog for Abort. */
                        SDL_Event esc;
                        memset(&esc, 0, sizeof esc);
                        esc.type = SDL_KEYDOWN;
                        esc.key.state = SDL_PRESSED;
                        esc.key.keysym.sym = SDLK_ESCAPE;
                        esc.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
                        SDL_PushEvent(&esc);
                        g_autorestateStep = 3;
                    }
                } else if (act == DOPT_ACT_CHEAT_WIN || act == DOPT_ACT_CHEAT_LOSE) {
                    /* INSTANT WIN / INSTANT LOSE from the cheat page. The dialog closes
                       because the mission is about to end and the cheat page is the
                       wrong thing to be looking at while it does.

                       The sim_over guard is the abort arm's, for the abort arm's
                       reason: a scenario that has already been decided must not have a
                       second verdict flagged over the top of the win chain that is
                       already running.

                       Nothing else happens here. Flag_To_Win / Flag_To_Lose only raise
                       the engine's own flag; HouseClass::AI ends the mission on a later
                       tick and takes the ordinary route out through the score screen,
                       which is the entire point of using them rather than forcing an
                       exit_reason from the outside. */
                    const bool wantwin = (act == DOPT_ACT_CHEAT_WIN);
                    g_optOpen = false;
                    cur_unlock();
                    if (nm_active()) {
                        printf("CHEAT|verdict|%s|REFUSED, this is a network match\n",
                               wantwin ? "win" : "lose");
                    } else if (sim_over) {
                        printf("CHEAT|verdict|%s|IGNORED, this scenario is already decided\n",
                               wantwin ? "win" : "lose");
                    } else if (!BrainForceVerdict) {
                        printf("CHEAT|verdict|%s|NO EXPORT (old TiberianDawn build)\n",
                               wantwin ? "win" : "lose");
                    } else {
                        const bool got = BrainForceVerdict(0, wantwin);
                        printf("CHEAT|verdict|%s|flagged=%d|frame=%d\n",
                               wantwin ? "win" : "lose", got ? 1 : 0, g_engineFrame);
                    }
                    fflush(stdout);
                } else if (act == DOPT_ACT_SURRENDER) {
                    /* RESIGN. The match carries on without this player's house; they stay
                       and watch, and the button becomes LEAVE MATCH next time. */
                    g_optOpen = false;
                    cur_unlock();
                    surrender_request(o);
                } else if (act == DOPT_ACT_LEAVE) {
                    /* A SPECTATOR WALKS OUT. Same door the abort takes, and
                       game_shutdown says goodbye to the peers on the way through it. */
                    g_optOpen = false;
                    cur_unlock();
                    running = false;
                    exit_reason = GAME_EXIT_MENU;
                    printf("OPTIONS|leave-match|frame=%d\n", g_engineFrame);
                    fflush(stdout);
                } else if (act == DOPT_ACT_ABORT) {
                    g_optOpen = false;
                    cur_unlock();
                    /* Abort cannot overwrite a verdict. The scenario is already
                       decided; leaving by this door would hand the shell
                       GAME_EXIT_MENU and skip the whole win chain. */
                    if (!sim_over) {
                        if (g_playFromEditor) {
                            /* A playtest's abort goes HOME. The service point picks
                               the request up next frame and reboots the editor on the
                               same map, in this same window, same process. */
                            edit_request_edit();
                        } else {
                            running = false;
                            exit_reason = GAME_EXIT_MENU;
                        }
                    }
                    printf("OPTIONS|abort|frame=%d%s\n", g_engineFrame,
                           g_playFromEditor ? "|to-editor" : "");
                    fflush(stdout);
                } else if (act == DOPT_ACT_RESTART) {
                    /* Restart Mission. Same door as Abort, different answer: the shell
                       boots the same scenario again rather than going to the menu. The
                       sim_over guard is the abort arm's, for the same reason: a decided
                       scenario must not be restarted out from under its own win chain. */
                    g_optOpen = false;
                    cur_unlock();
                    if (!sim_over) {
                        if (g_playFromEditor) {
                            /* Restart a playtest = play the saved map again. The
                               req-1 path's edit_save is a no-op here (the editor is
                               not active), so this is purely the reboot. */
                            g_editPlayReq = 1;
                        } else {
                            running = false;
                            exit_reason = GAME_EXIT_RESTART;
                        }
                    }
                    printf("OPTIONS|restart|frame=%d%s\n", g_engineFrame,
                           g_playFromEditor ? "|replay" : "");
                    fflush(stdout);
                } else if (act == DOPT_ACT_EXIT) {
                    g_optOpen = false;
                    cur_unlock();
                    running = false;
                    exit_reason = GAME_EXIT_APP;
                    printf("OPTIONS|exit\n");
                    fflush(stdout);
                }
                opt_sync_textinput();
}

/* True is the poll loop's `break`. */
GAME_SPLIT_NOINLINE bool game_loop_ev_keydown(const GameOpts* const o, int& exit_reason,
        bool& running, int& tick_count, bool& sim_over, int& dw, int& dh, SDL_Event& e)
{
                /* CONTROL GROUPS COME FIRST, AND OFF THE SCANCODE RATHER THAN THE KEYSYM.
                   SDL_SCANCODE_1..9 then 0 are PHYSICAL top-row positions and are
                   contiguous in exactly that order, so slot = sc - SDL_SCANCODE_1 gives
                   key '1' slot 0 through key '9' slot 8 and key '0' slot 9, which is the
                   DOS binding. Reading the keysym instead would break every layout whose
                   unshifted top row is not digits: on AZERTY those keys report the
                   accented letters and a `case SDLK_1` would simply never fire.

                   The modifier grammar is the 1995 one, tested in the 1995 order so CTRL
                   beats ALT beats SHIFT (conquer.cpp:478-489). */
                {
                    const SDL_Scancode sc = e.key.keysym.scancode;
                    if (gun_game_wasd_pan() && (sc == SDL_SCANCODE_W || sc == SDL_SCANCODE_A
                        || sc == SDL_SCANCODE_S || sc == SDL_SCANCODE_D)) return false;
                    if (!sim_over && !g_optOpen && !fxp_is_open()
                        && sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0) {
                        const SDL_Keymod km = SDL_GetModState();
                        int act = 0;
                        if (km & KMOD_SHIFT) act = 1;
                        if (km & KMOD_ALT)   act = 3;
                        if (km & KMOD_CTRL)  act = 2;
                        ui_group_key((int)(sc - SDL_SCANCODE_1), act,
                                     fx_mouse_scheme(&g_fx) == FX_MOUSE_MODERN,
                                     SDL_GetTicks(), dw, dh, e.key.repeat != 0);
                        return true;
                    }
                }
                /* THE COMMAND KEYS, the Gun Game's own keys and the editor's chords, in
                   kb_key's order; whatever it leaves is a fixed key, below. */
                if (kb_key(e.key.keysym.sym, e.key.keysym.mod, e.key.repeat != 0, dw, dh,
                           sim_over)) { /* answered */ }
                else switch (e.key.keysym.sym) {
                /* The announcement is not interruptible. scenario.cpp:434's dwell
                   loop reads no keyboard at all, so ESC during MISSION ACCOMPLISHED
                   must not open the Options dialog and must not replace the verdict
                   with GAME_EXIT_MENU. Closing the WINDOW still works: SDL_QUIT is
                   handled above and is deliberately left alone. */
                case SDLK_ESCAPE:
                    /* In the editor ESC cancels, the way it does in the browser one:
                       drop a drag, then disarm, and only leave when there is nothing
                       left to cancel. It must never open the pause dialog -- see
                       opt_show. */
                    if (g_editOn) {
                        if (g_editDragObj >= 0) {
                            g_editDragObj = -1;
                            fprintf(stderr, "edit: move cancelled\n");
                        } else if (g_editArmed >= 0) {
                            g_editArmed = -1;
                            fprintf(stderr, "edit: disarmed\n");
                        } else if (g_editTool != TOOL_PLACE) {
                            g_editTool = TOOL_PLACE;
                            fprintf(stderr, "edit: tool PLACE\n");
                        } else if (g_editDirty &&
                                   !(g_editQuitAsked &&
                                     g_editFrame - g_editQuitAskedAt
                                         <= EUI_TOAST_FRAMES)) {
                            /* THE LAST RUNG IS THE ONE THAT LEAVES, so it is the one
                               that has to ask. ESC drops a drag, then disarms, then
                               returns to PLACE, and the fourth press in a row quit
                               outright -- every edit since the last save gone, on the
                               same key that had just been pressed three times to cancel
                               something else.
                               A dirty map costs two presses now, and the second counts
                               only while the warning the first put on screen is still
                               there: the question and the answer are visible together,
                               and a stale arm cannot quit later.
                               A save target always exists, so the offer is real: Ctrl+S
                               and Cmd+S write the map that is open, and a map made here
                               already carries its own slot. */
                            g_editQuitAsked = true;
                            g_editQuitAskedAt = g_editFrame;
                            edit_toast(EUI_DANGER, "UNSAVED CHANGES",
                                       "ESC again to quit, or Ctrl+S to save first");
                        } else {
                            running = false; exit_reason = GAME_EXIT_APP;
                        }
                        break;
                    }
                    if (!sim_over) opt_show(o->scen);
                    break;
                /* THE CHEAT MENU, on the star key. Both of them: the one over 8 needs
                   shift on most layouts and the keypad has its own, and a testing switch
                   nobody can reach is no use. */
                case SDLK_ASTERISK:
                case SDLK_KP_MULTIPLY: if (!sim_over) cheat_show(o->scen); break;
                case SDLK_SPACE:
                    /* THE NEXT GRAPHICS MODE is a command key (FXK_NEXTMODE, Space by
                       default) and kb_key has already answered it outside the editor.
                       IN THE EDITOR, which keeps its own picture, the old answer stands:
                       SPACE does not run the sim, Ctrl+P plays the map. */
                    if (g_editOn)
                        fprintf(stderr, "edit: SPACE does not run the sim here -- "
                                "Ctrl+P plays this map\n");
                    break;
                case SDLK_BACKQUOTE: g_grid = !g_grid; break;
                case SDLK_n:
                    /* Pin the no-go overlay on. It shows itself while something is armed
                       either way; the pin is for looking at the map BEFORE choosing what
                       to place. */
                    if (g_editOn) {
                        g_nogoPin = !g_nogoPin;
                        edit_toast(g_nogoPin ? EUI_GOLD : EUI_FAINT,
                                   g_nogoPin ? "NO-GO PINNED ON" : "NO-GO UNPINNED",
                                   g_nogoPin ? "" : "it still shows while something "
                                                    "is armed");
                    }
                    break;
                /* LIVE SHADOW TUNING. [ and ] resize every shadow in the game, ; and '
                   slide them along the north-east diagonal, and \ prints the pair. These
                   exist because the two numbers are ART CALLS, not correctness: the
                   cartridge's shadow quads are authored per model and do not match the
                   hulls (BGGY 1.22x, TRAN 0.40x), so somebody has to LOOK at them and
                   decide. Relaunching with a flag to compare two sizes is no way to make
                   that decision, and the project owner does not write code. Both take effect on the
                   next frame, on every shadow at once: vehicles, aircraft, buildings,
                   walls, trees and infantry. */
                case SDLK_LEFTBRACKET:
                case SDLK_RIGHTBRACKET: {
                    g_shadowScale += (e.key.keysym.sym == SDLK_RIGHTBRACKET) ? 0.05f : -0.05f;
                    if (g_shadowScale < 0.10f) g_shadowScale = 0.10f;
                    if (g_shadowScale > 2.00f) g_shadowScale = 2.00f;
                    fprintf(stderr, "SHADOW|scale=%.2f|nudge=%.0f\n",
                            g_shadowScale, g_shadowNudge);
                    break;
                }
                case SDLK_SEMICOLON:
                case SDLK_QUOTE: {
                    g_shadowNudge += (e.key.keysym.sym == SDLK_QUOTE) ? 4.0f : -4.0f;
                    if (g_shadowNudge < -128.0f) g_shadowNudge = -128.0f;
                    if (g_shadowNudge >  128.0f) g_shadowNudge =  128.0f;
                    fprintf(stderr, "SHADOW|scale=%.2f|nudge=%.0f\n",
                            g_shadowScale, g_shadowNudge);
                    break;
                }
                /* SDLK_0 used to sit beside this and print the same report. It cannot be
                   reached any more: the scancode arm at the top of this handler takes the
                   whole top row for control groups and breaks before the switch. The
                   backslash keeps the report. */
                case SDLK_BACKSLASH:
                    fprintf(stderr, "SHADOW|scale=%.2f|nudge=%.0f  "
                                    "(to keep these: --shadowscale %.2f --shadownudge %.0f)\n",
                            g_shadowScale, g_shadowNudge, g_shadowScale, g_shadowNudge);
                    fprintf(stderr, "EFFECTS|blast=%.2f|trail=%.2f|debris=%.2f|smoke=%.2f  "
                                    "(to keep these: --blastscale %.2f --trailscale %.2f "
                                    "--chunkscale %.2f --smokescale %.2f)\n",
                            g_efxBlastScale, g_efxTrailScale, g_efxChunkScale,
                            g_efxSmokeScale,
                            g_efxBlastScale, g_efxTrailScale, g_efxChunkScale,
                            g_efxSmokeScale);
                    break;
                /* THE EFFECT DIALS, on number keys so three groups fit under the
                   fingers: 1/2 the blast, 3/4 the trails, 5/6 the debris meshes,
                   7/8 all three together, 0 prints them. NEXT SPAWN, not next frame:
                   a particle's half-extent is fixed at birth on the console too, so
                   explosions already on screen keep their size and the next one comes
                   out at the new dial. That is why --efxloop exists. */
                /* THE EFFECTS DIALS MOVED OFF THE NUMBER ROW, 24 Aug 2026.
                   They were on 1..9, which is where the 1995 game puts control groups and
                   where players asked for them. These are a tuning affordance with a
                   command line behind them (--blastscale and friends) and a launcher that
                   sets them; control groups are the thing anybody actually presses a digit
                   for in an RTS. So the dials yield the number row and take F1..F4, which
                   nothing in this build used: the only F key bound anywhere was F5, in
                   fx_panel.h. SHIFT lowers instead of raising, which is why the pairs
                   collapse from eight keys to four. F6 resets; every one of them
                   reports. F7 is the editor's script feed and is NOT in this list --
                   putting it here, which is what a one-line insertion did, silently
                   swallowed F1..F4 into the feed's handler and left all four effects
                   dials unreachable. A case label is not a comment. */
                case SDLK_F1: case SDLK_F2:
                case SDLK_F3: case SDLK_F4:
                case SDLK_F6: {
                    const SDL_Keycode k = e.key.keysym.sym;
                    const bool up = !(SDL_GetModState() & KMOD_SHIFT);
                    const float d = up ? 0.10f : -0.10f;
                    const bool all = (k == SDLK_F6);
                    if (all) {
                        /* 9 resets everything to the cartridge's own values, which is
                           the only way back once four dials have been moved. */
                        g_efxBlastScale = g_efxTrailScale = 1.0f;
                        g_efxSmokeScale = g_efxChunkScale = 1.0f;
                    } else {
                        if (k == SDLK_F1) g_efxBlastScale += d;
                        if (k == SDLK_F2) g_efxTrailScale += d;
                        if (k == SDLK_F3) g_efxChunkScale += d;
                        if (k == SDLK_F4) g_efxSmokeScale += d;
                    }
                    float* dials[4] = { &g_efxBlastScale, &g_efxTrailScale,
                                        &g_efxChunkScale, &g_efxSmokeScale };
                    for (int q = 0; q < 4; q++) {
                        if (*dials[q] < 0.10f) *dials[q] = 0.10f;
                        if (*dials[q] > 5.00f) *dials[q] = 5.00f;
                    }
                    fprintf(stderr,
                            "EFFECTS|blast=%.2f|trail=%.2f|debris=%.2f|smoke=%.2f%s\n",
                            g_efxBlastScale, g_efxTrailScale, g_efxChunkScale,
                            g_efxSmokeScale, all ? "  (reset)" : "");
                    break;
                }
                case SDLK_F8:
                    /* The camera readout. Off by default: it is a debug instrument and it
                       sits on top of the OPTIONS and DATABASE tabs. */
                    g_camHud = !g_camHud;
                    fprintf(stderr, "camera readout: %s\n", g_camHud ? "on" : "off");
                    break;
                case SDLK_F7:
                    /* The script feed. Only meaningful once something has armed it, so
                       pressing it in a plain playthrough says why rather than nothing. */
                    if (!g_feedOn)
                        fprintf(stderr, "script feed: not armed -- it comes on when you "
                                        "play a mission out of the editor\n");
                    else {
                        g_feedShow = !g_feedShow;
                        fprintf(stderr, "script feed: %s\n", g_feedShow ? "on" : "off");
                    }
                    break;
                /* RETURN OPENS THE CHAT LINE, in a match and nowhere else. It is free:
                   ALT+Return is fullscreen and is taken above this chain, and plain
                   Return reached no case here. chat_open refuses when another modal owns
                   the keyboard, so this cannot steal it from the options dialog. */
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    chat_open();
                    break;
                case SDLK_TAB:
                    if (!sim_over) {
                        cheat_tick();
                        if (edit_sim_frozen()) { /* the editor's world does not move */ } else
                        if (perf_trace_brain_advance()) {
                            g_simTicks++; tick_count++; perf_trace_refresh_objects();
                        }
                    }
                    break;
                /* THE CAMERA TOGGLE (C by default) is a command key, answered by kb_key.
                   Nothing is reloaded and nothing is restarted: the mission keeps ticking
                   and the selection survives, so the two cameras can be flipped between
                   while watching the same moment of the same battle. */
                case SDLK_0:
                    if (g_editOn && (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI))) {
                        g_uiZoom = 1.0f;
                        fprintf(stderr, "edit: panel zoom reset to 1.0\n");
                    }
                    break;
                /* PANEL ZOOM shares these keys with the camera zoom, and takes them only
                   with a modifier held. g_uiZoom existed from the day the panel started
                   scaling and nothing could write it, so if the automatic size was wrong
                   for a display there was no way to say so. */
                case SDLK_EQUALS:
                case SDLK_PLUS:
                case SDLK_KP_PLUS:
                    if (g_editOn && (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI))) {
                        g_uiZoom += 0.1f;
                        if (g_uiZoom > 1.8f) g_uiZoom = 1.8f;
                        fprintf(stderr, "edit: panel zoom %.1f\n", g_uiZoom);
                    } else zoom_step(+1);
                    break;
                case SDLK_MINUS:
                case SDLK_KP_MINUS:
                    if (g_editOn && (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI))) {
                        g_uiZoom -= 0.1f;
                        if (g_uiZoom < 0.6f) g_uiZoom = 0.6f;
                        fprintf(stderr, "edit: panel zoom %.1f\n", g_uiZoom);
                    } else zoom_step(-1);
                    break;
                /* THE COMMAND KEYS ARE NOT IN THIS SWITCH ANY MORE: kb_key answers them
                   from the player's own table (fx_input.h has the list and the defaults,
                   which are the bindings this switch used to carry). What follows of them
                   here is what each key also means elsewhere: the editor's Ctrl+S save,
                   Ctrl+Y and Ctrl+Z redo and undo. Their history, briefly, because the
                   defaults still carry it: S stop, X scatter and G guard are the GPL
                   engine's own KeyStop, KeyScatter and KeyGuard (options.cpp:91-93), with Z
                   kept as a second guard key; H is its KeyBase; A arms attack-move, a key
                   the engine spends on the multiplayer ally toggle this build has no use
                   for; D rebuilds the last thing built, chosen because the engine's table
                   leaves it free. X was once a second stop, which contradicted the engine
                   and cost scatter its key. The grid toggle moved from G to backquote. */
                case SDLK_s:
                    if (g_editOn && (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI))) edit_save();
                    break;
                /* Ctrl+P plays what is on screen and comes back again. In a game it does
                   nothing, so the key is free there. */
                case SDLK_p:
                    if (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI)) {
                        if (g_editOn) edit_request_play();
                        else          edit_request_edit();
                    }
                    break;
                case SDLK_y:
                    /* Ctrl/Cmd+Y is the other redo. It sits here on its own: putting it
                       between SDLK_g and SDLK_z broke their fallthrough and G quietly
                       stopped meaning guard. */
                    if (g_editOn && (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI)))
                        edit_redo();
                    break;
                /* Q, E, C, X AND Z IN A GUN GAME (crate, ability, dodge, chronoshift) are
                   answered by kb_key ahead of any binding; the editor's fly camera reads E
                   as a held key, not an event, and never reaches here while it flies. */
                case SDLK_z:
                    if (g_editOn && (SDL_GetModState() & (KMOD_CTRL | KMOD_GUI))) {
                        if (SDL_GetModState() & KMOD_SHIFT) edit_redo();
                        else                                edit_undo();
                    }
                    break;
                default: break;
                }
    return false;
}

/* The editor panel's `switch (ehit)`, cut in three at two `break`s. True: a case here took it. */
GAME_SPLIT_NOINLINE bool game_loop_ev_edit_hit_a(const int& mc, const int& mr, int& earg,
        const int& ehit)
{
                        switch (ehit) {
                            case EUI_ITEM:
                                if (g_editMode == 1) {
                                    const int tid = g_terrList[g_terrGroup][earg];
                                    g_terrArmed = (g_terrArmed == tid) ? -1 : tid;
                                    fprintf(stderr, "edit: terrain %s\n",
                                            g_terrArmed < 0 ? "disarmed"
                                                            : EDIT_TEMPLATES[tid].name);
                                } else {
                                    g_editArmed = (g_editArmed == earg) ? -1 : earg;
                                }
                                break;
                            case EUI_TABC:
                                if (g_editMode == 1) {
                                    if (g_terrGroup != earg) { g_terrGroup = earg; g_terrScroll = 0; }
                                } else if (g_editTab != earg) {
                                    g_editTab = earg; g_editScroll = 0;
                                }
                                break;
                            case EUI_OWNER: g_editOwner = earg; break;
                            case EUI_RADAR:
                                /* jump the camera to that cell (the editor encodes
                                   radar clicks as cy * g_gridW + cx; see edit_mod.h) */
                                g_camX = (float)(earg % g_gridW) + 0.5f;
                                g_camZ = (float)(earg / g_gridW) + 0.5f;
                                break;
                            case EUI_SAVE: edit_save(); break;
                            case EUI_PLAY: edit_request_play(); break;
                            case EUI_MODE: edit_set_mode(earg); break;
                            case EUI_ACT:
                                if (earg == 0) {
                                    if (!edit_can_undo())
                                        edit_toast(EUI_FAINT, "NOTHING TO UNDO", "");
                                    else edit_undo();
                                } else if (earg == 1) {
                                    if (!edit_can_redo())
                                        edit_toast(EUI_FAINT, "NOTHING TO REDO", "");
                                    else edit_redo();
                                } else {
                                    edit_revert();
                                }
                                break;
                            case EUI_MENUBTN:
                                g_euiMenuOpen = !g_euiMenuOpen;
                                break;
                            case EUI_MENUITEM:
                                /* BY WHAT THE ROW IS, never by where it sits. This was a
                                   switch on the row number, so inserting one entry
                                   reassigned every action below it in silence. See
                                   EuiMenuId in edit_mod.h. */
                                g_euiMenuOpen = false;
                                switch (eui_menu_id(earg)) {
                                    case EMENU_NEW:  g_euiModal = MODAL_NEW;  break;
                                    case EMENU_OPEN: g_euiModal = MODAL_OPEN;
                                            g_mapListBuilt = false;
                                            g_mapListSel = -1;
                                            g_mapListScroll = 0;   break;
                                    case EMENU_SAVE:   edit_save();          break;
                                    case EMENU_SAVEAS: edit_saveas_open();   break;
                                    case EMENU_PLAY:   edit_request_play();  break;
                                    case EMENU_CHECK: edit_check_run();
                                            g_checkScroll = 0;
                                            g_euiModal = MODAL_CHECK;
                                            break;
                                    case EMENU_KIND: g_mapIsMulti = !g_mapIsMulti;
                                            fprintf(stderr, "edit: this map is now %s\n",
                                                    g_mapIsMulti ? "MULTIPLAYER"
                                                                 : "SINGLEPLAYER");
                                            break;
                                    case EMENU_REVERT: edit_revert();        break;
                                    default: break;
                                }
                                break;
                            case EUI_MODALOPT:
                                if (earg < 10)       g_newSize    = earg;
                                else if (earg < 20)  g_newTheater = earg - 10;
                                else if (earg < 30)  g_newMulti   = earg - 20;
                                else if (earg < 40) {
                                    g_mapListTab = earg - 30;
                                    g_mapListScroll = 0;
                                } else {
                                    const int idx = edit_maplist_at(g_mapListScroll
                                                                    + earg - 40);
                                    if (idx >= 0) g_mapListSel = idx;
                                }
                                break;
                            case EUI_MODALBTN:
                                if (g_euiModal == MODAL_CHECK) {
                                    g_euiModal = MODAL_NONE;
                                    break;
                                }
                                if (earg == 0) {
                                    /* CANCEL. A name being typed goes with the dialog
                                       it belongs to. */
                                    if (g_numKind == NAME_MAP) {
                                        eui_num_close();
                                        SDL_StopTextInput();
                                    }
                                    g_euiModal = MODAL_NONE;
                                } else if (g_euiModal == MODAL_NEW) {
                                    g_euiModal = MODAL_NONE;
                                    edit_request_new();
                                } else if (g_euiModal == MODAL_SAVEAS) {
                                    /* Exactly what Enter does -- a blank name is refused
                                       there and refused here, and the dialog stays up. */
                                    eui_rename_commit();
                                    if (g_numKind == NUM_NONE) SDL_StopTextInput();
                                } else {
                                    if (g_mapListSel >= 0) {
                                        g_euiModal = MODAL_NONE;
                                        edit_request_open(g_mapList[g_mapListSel].scen,
                                                          g_mapList[g_mapListSel].dir);
                                    } else {
                                        fprintf(stderr, "edit: pick a map first\n");
                                    }
                                }
                                break;
                            case EUI_VIEW: {
                                int n = 0;
                                const EuiToggle* T = eui_toggles(&n);
                                if (earg >= 0 && earg < n) {
                                    const bool now = !eui_toggle_get(&T[earg]);
                                    eui_toggle_set(&T[earg], now);
                                    fprintf(stderr, "edit: %s %s\n", T[earg].label,
                                            now ? "on" : "off");
                                }
                                break;
                            }
                            case EUI_RENAME:
                                if (eui_open_rename()) SDL_StartTextInput();
                                break;
                            case EUI_ENHZONEPIN:
                                g_wireFrom = earg;         /* the clause index */
                                g_wireKind = WIRE_ENHZONE;
                                g_enhClause = earg;
                                g_wireX = (float)mc;
                                g_wireY = (float)mr;
                                break;
                            case EUI_CARRIERPIN:
                                g_wireFrom = earg;
                                g_wireKind = WIRE_CARRIER;
                                g_enhSel = earg;
                                g_wireX = (float)mc;
                                g_wireY = (float)mr;
                                break;
                            case EUI_CARRIERBOX: {
                                /* a plain click on a carrier selects its trigger, so
                                   flipping to RULES lands on it */
                                int carriers[64];
                                const int nc = enh_carrier_list(carriers, 64);
                                if (earg >= 0 && earg < nc) g_trigSel = carriers[earg];
                                break;
                            }
                            case EUI_RULEPIN:
                            case EUI_WATCHPIN:
                            case EUI_ZONEPIN:
                                /* Start a wire. It follows the pointer until the button
                                   comes up; where it lands decides what happens. The
                                   pin it left decides what it is FOR. */
                                g_wireFrom = earg;
                                g_wireKind = (ehit == EUI_WATCHPIN) ? WIRE_WATCH
                                           : (ehit == EUI_ZONEPIN)  ? WIRE_ZONE
                                                                    : WIRE_TEAM;
                                g_trigSel = earg;
                                g_wireX = (float)mc;
                                g_wireY = (float)mr;
                                break;
                            case EUI_WIRETEAM:
                                /* Clicking the team box itself just selects it, so the
                                   panel's TEAMS view edits that team next. */
                                g_teamSel = earg;
                                g_teamOrder = 0;
                                g_teamMember = 0;
                                break;
                            case EUI_SCRIPTNODE:
                                g_trigSel = (g_trigSel == earg) ? -1 : earg;
                                /* And go and look at it, so the card and the ground it
                                   talks about are the same thing. */
                                if (g_trigSel >= 0) edit_look_at_rule(g_trigSel);
                                break;
                            case EUI_POPITEM:
                                eui_pop_apply(earg);
                                break;
                            default: return false;
                        }
    return true;
}

GAME_SPLIT_NOINLINE bool game_loop_ev_edit_hit_b(int& dw, int& dh, int& earg,
        const int& ehit)
{
                        switch (ehit) {
                            case EUI_SCRIPTROW: {
                                /* A row that has a PICKER opens it; the click-to-cycle
                                   below survives only for the rows that are genuinely a
                                   toggle or a stepper. */
                                if (eui_open_row_popup(earg, dw, dh)) break;
                                if (eui_open_num_edit(earg)) {
                                    SDL_StartTextInput();
                                    break;
                                }
                                /* A row that needs a selection, clicked with none, used
                                   to do NOTHING -- the audit's "silent no-op" list. Say
                                   what is missing instead. */
                                if (earg >= 2) {
                                    const bool sel =
                                        (g_scriptView == 2) ? (g_enhSel >= 0)
                                      : (g_scriptView == 1) ? (g_teamSel >= 0)
                                                            : (g_trigSel >= 0);
                                    if (!sel) {
                                        edit_toast(EUI_FAINT,
                                                   g_scriptView == 2 ? "PICK A RULE FIRST"
                                                 : g_scriptView == 1 ? "PICK A TEAM FIRST"
                                                                     : "PICK A RULE FIRST",
                                                   "click a card on the left");
                                        break;
                                    }
                                }
                                const bool back = (SDL_GetModState() & KMOD_SHIFT) != 0;
                                /* Every path below can change what the mission does, so
                                   the last trace stops being evidence here. */
                                if (earg >= 2 || earg == 0 || earg == 1)
                                    edit_trace_invalidate();
                                if (g_scriptView == 2) { edit_enh_row(earg, back); break; }
                                if (g_scriptView == 1) { edit_team_row(earg, back); break; }
                                if (earg == 0) {
                                    EditTrigger t;
                                    memset(&t, 0, sizeof t);
                                    edit_new_trigger_name(t.name, sizeof t.name);
                                    t.event = 11;      /* Time -- the commonest by far */
                                    t.action = 4;      /* Create Team                  */
                                    t.data = 50;       /* five minutes                 */
                                    snprintf(t.house, sizeof t.house, "BadGuy");
                                    snprintf(t.team, sizeof t.team, "None");
                                    g_triggers.push_back(t);
                                    g_trigSel = (int)g_triggers.size() - 1;
                                    g_trigDirty = true;
                                    edit_scroll_to_rule(g_trigSel, dw, dh);
                                    edit_toast(EUI_GOLD, "RULE ADDED",
                                               "its card is on the left -- wire it up");
                                } else if (earg == 1) {
                                    if (g_trigSel >= 0 &&
                                        g_trigSel < (int)g_triggers.size()) {
                                        char nm[8];
                                        snprintf(nm, sizeof nm, "%s",
                                                 g_triggers[g_trigSel].name);
                                        /* THE ZONE TABLE HOLDS INDICES, so erasing a
                                           rule renumbers every rule after it and every
                                           cell that pointed past the gap now names the
                                           wrong rule. [CellTriggers] is written from
                                           those indices, so the file came out attaching
                                           regions to whichever rule slid into the slot.
                                           The Enhanced delete already did this; the
                                           native one never had. */
                                        int moved = 0, dropped = 0;
                                        for (int c = 0; c < g_gridW * g_gridH; c++) {
                                            if (g_cellTrig[c] == g_trigSel) {
                                                g_cellTrig[c] = -1; dropped++;
                                            } else if (g_cellTrig[c] > g_trigSel) {
                                                g_cellTrig[c]--; moved++;
                                            }
                                        }
                                        if (dropped || moved) g_zoneDirty = true;
                                        g_triggers.erase(g_triggers.begin() + g_trigSel);
                                        g_trigSel = -1;
                                        g_trigDirty = true;
                                        if (dropped) {
                                            char sub[96];
                                            snprintf(sub, sizeof sub,
                                                     "%s -- its %d zone cell%s went too",
                                                     nm, dropped,
                                                     dropped == 1 ? "" : "s");
                                            edit_toast(EUI_DANGER, "RULE DELETED", sub);
                                        } else
                                        edit_toast(EUI_DANGER, "RULE DELETED", nm);
                                    } else {
                                        edit_toast(EUI_FAINT, "PICK A RULE FIRST", "");
                                    }
                                } else if (earg == 8) {
                                    if (g_trigSel < 0) {
                                        edit_toast(EUI_FAINT, "PICK A RULE FIRST",
                                                   "a zone belongs to one rule");
                                    } else {
                                        g_zonePaint = !g_zonePaint;
                                        if (g_zonePaint) g_tagMode = false;
                                        const int ev = g_triggers[g_trigSel].event;
                                        if (g_zonePaint && !trig_event_reads_zone(ev))
                                            edit_toast(EUI_DANGER,
                                                       "THIS EVENT IGNORES ZONES",
                                                       "only Player Enters is cell-routed"
                                                       " -- painting will not make it fire");
                                        else
                                            edit_toast(EUI_GREEN,
                                                       g_zonePaint ? "PAINTING ZONE"
                                                                   : "ZONE PAINTING OFF",
                                                       g_zonePaint
                                                         ? "click the map; right-click erases"
                                                         : "");
                                    }
                                } else if (earg == 9) {
                                    g_zoneBrush = g_zoneBrush % 3 + 1;
                                } else if (earg == 10) {
                                    if (g_trigSel < 0) {
                                        edit_toast(EUI_FAINT, "PICK A RULE FIRST",
                                                   "a tag attaches one rule to an object");
                                    } else {
                                        g_tagMode = !g_tagMode;
                                        if (g_tagMode) g_zonePaint = false;
                                        const int ev = g_triggers[g_trigSel].event;
                                        if (g_tagMode && !trig_event_reads_tag(ev))
                                            edit_toast(EUI_DANGER,
                                                       "THIS EVENT IGNORES TAGS",
                                                       "it is house-routed -- a tagged "
                                                       "object will not make it fire");
                                        else
                                            edit_toast(EUI_GREEN,
                                                       g_tagMode ? "TAGGING OBJECTS"
                                                                 : "TAGGING OFF",
                                                       g_tagMode
                                                         ? "click objects; right-click untags"
                                                         : "");
                                    }
                                } else if (g_trigSel >= 0) {
                                    EditTrigger& t = g_triggers[g_trigSel];
                                    if (earg == 2) {
                                        t.event = (t.event + (back ? TRIG_EVENT_N - 1 : 1))
                                                % TRIG_EVENT_N;
                                    } else if (earg == 3) {
                                        t.action = (t.action + (back ? TRIG_ACTION_N - 1 : 1))
                                                 % TRIG_ACTION_N;
                                    } else if (earg == 4) {
                                        if (!trig_event_has_data(t.event)) {
                                            edit_toast(EUI_FAINT, "THIS EVENT HAS NO "
                                                       "PARAMETER",
                                                       TRIG_EVENT_HUMAN[t.event]);
                                        } else if (t.event == 16) {
                                            /* Built It: the parameter is a StructType
                                               index, so it steps building by building
                                               rather than by one. */
                                            t.data += back ? -1 : 1;
                                            if (t.data < 0) t.data = EDIT_STRUCT_N - 1;
                                            if (t.data >= EDIT_STRUCT_N) t.data = 0;
                                        } else {
                                            /* Time is tenths of a minute, so a step is
                                               30 seconds -- a useful nudge, not 6s. */
                                            const int step = (t.event == 11) ? 5 : 1;
                                            t.data += back ? -step : step;
                                            if (t.data < 0) t.data = 0;
                                        }
                                    } else if (earg == 5) {
                                        static const char* H[4] = { "GoodGuy", "BadGuy",
                                                                    "Neutral", "None" };
                                        int cur = 3;
                                        for (int k = 0; k < 4; k++)
                                            if (!strcasecmp(t.house, H[k])) cur = k;
                                        cur = (cur + (back ? 3 : 1)) % 4;
                                        snprintf(t.house, sizeof t.house, "%s", H[cur]);
                                    } else if (earg == 6) {
                                        /* Cycle through the teams this mission actually
                                           has, plus None. Typing a name that no team
                                           carries is the classic way to write a rule
                                           that silently never fires. */
                                        if (!trig_action_has_team(t.action)) {
                                            edit_toast(EUI_FAINT, "THIS ACTION HAS NO TEAM",
                                                       TRIG_ACTION_HUMAN[t.action]);
                                        } else if (g_teams.empty()) {
                                            edit_toast(EUI_FAINT, "NO TEAMS YET",
                                                       "make one in the TEAMS view");
                                        } else {
                                            const int n = (int)g_teams.size() + 1;
                                            int cur = edit_team_by_name(t.team);
                                            cur = (cur < 0) ? n - 1 : cur;
                                            cur = (cur + (back ? n - 1 : 1)) % n;
                                            snprintf(t.team, sizeof t.team, "%s",
                                                     cur == n - 1 ? "None"
                                                                  : g_teams[cur].name);
                                        }
                                    } else if (earg == 7) {
                                        t.persist = (t.persist + (back ? 2 : 1)) % 3;
                                    }
                                    g_trigDirty = true;
                                }
                                break;
                            }
                            default: return false;
                        }
    return true;
}

GAME_SPLIT_NOINLINE void game_loop_ev_edit_hit_c(int& dw, int& dh, const int& mc,
        const int& mr, int& earg, const int& ehit)
{
                        switch (ehit) {
                            case EUI_SCRIPTVIEW:
                                g_scriptView = earg;
                                g_zonePaint = false;
                                g_tagMode = false;
                                g_enhPaint = false;
                                g_wireFrom = -1;
                                eui_pop_close();
                                eui_num_close();
                                g_scriptScroll = 0.0f;
                                g_scriptRowOff = 0;
                                break;
                            case EUI_CHECK:
                                edit_check_run();
                                g_checkScroll = 0;
                                g_euiModal = MODAL_CHECK;
                                break;
                            case EUI_TRACE:
                                /* Shift picks the length instead of running it: five
                                   minutes, twenty, an hour. A trace is the only control
                                   in this panel whose cost is measured in seconds, so it
                                   is worth being able to ask for a short one. */
                                if (SDL_GetModState() & KMOD_SHIFT) {
                                    g_editTraceMin = g_editTraceMin == 5  ? 20
                                                   : g_editTraceMin == 20 ? 60 : 5;
                                    char sub[64];
                                    snprintf(sub, sizeof sub, "%d mission-minutes",
                                             g_editTraceMin);
                                    edit_toast(EUI_GREEN, "TRACE LENGTH", sub);
                                } else {
                                    edit_toast(EUI_GREEN, "TRACING...",
                                               "the mission runs with nothing drawn");
                                    edit_request_trace();
                                }
                                break;
                            case EUI_ENHCARD:
                                g_enhSel = (g_enhSel == earg) ? -1 : earg;
                                g_enhClause = (g_enhSel >= 0 &&
                                               g_enh[g_enhSel].nclause) ? 0 : -1;
                                g_enhPaint = false;
                                break;
                            case EUI_ENHCLAUSE:
                                g_enhClause = (g_enhClause == earg) ? -1 : earg;
                                break;
                            case EUI_ENHCHIP:
                                edit_trace_invalidate();
                                if (g_enhSel >= 0 && g_enhSel < (int)g_enh.size()) {
                                    EnhRule& R = g_enh[g_enhSel];
                                    if (earg < R.nclause) {
                                        g_enhClause = earg;
                                    } else if (earg == R.nclause &&
                                               R.nclause < ENH_CLAUSE_MAX) {
                                        memset(&R.clause[R.nclause], 0,
                                               sizeof R.clause[0]);
                                        R.clause[R.nclause].kind = ENH_TIME;
                                        R.clause[R.nclause].num = 50;
                                        g_enhClause = R.nclause;
                                        R.nclause++;
                                        g_enhDirty = true;
                                        edit_toast(EUI_GOLD, "CONDITION ADDED",
                                                   R.all ? "it must ALSO hold"
                                                         : "it is another way to fire");
                                    } else if (R.nclause >= ENH_CLAUSE_MAX) {
                                        edit_toast(EUI_FAINT,
                                                   "EIGHT CONDITIONS IS THE LIMIT",
                                                   "split the rule and join it with a "
                                                   "counter");
                                    }
                                }
                                break;
                            case EUI_TEAMCARD:
                                g_teamSel = (g_teamSel == earg) ? -1 : earg;
                                g_teamOrder = -1;
                                g_teamMember = 0;
                                break;
                            case EUI_TEAMORDER:
                                if (g_teamSel >= 0 &&
                                    earg == g_teams[g_teamSel].nmission) {
                                    /* the "+ add order" chip: append, select, and open
                                       the order picker right away so the next click is
                                       already choosing WHAT the order does */
                                    EditTeam& T = g_teams[g_teamSel];
                                    if (T.nmission < TEAM_MISSION_MAX) {
                                        T.mis[T.nmission].mission = 5;   /* Move */
                                        T.mis[T.nmission].arg = 0;
                                        g_teamOrder = T.nmission;
                                        T.nmission++;
                                        g_teamDirty = true;
                                        edit_trace_invalidate();
                                        eui_open_row_popup(8, dw, dh);
                                    }
                                    break;
                                }
                                /* a press only ARMS the chip: travel makes it a drag,
                                   release without travel makes it the click it was */
                                g_ordPress = earg;
                                g_ordPressY = (float)mr;
                                g_ordDrag = false;
                                break;
                            case EUI_TEAMSLOT:
                                if (g_teamSel >= 0 && g_teamSel < (int)g_teams.size()) {
                                    EditTeam& T = g_teams[g_teamSel];
                                    if (earg < T.nclass) {
                                        g_teamMember = earg;
                                    } else if (earg == T.nclass &&
                                               T.nclass < TEAM_CLASS_MAX) {
                                        snprintf(T.cls[T.nclass].code,
                                                 sizeof T.cls[0].code, "E1");
                                        T.cls[T.nclass].num = 1;
                                        g_teamMember = T.nclass;
                                        T.nclass++;
                                        g_teamDirty = true;
                                        edit_toast(EUI_GOLD, "MEMBER ADDED",
                                                   "set its type and count below");
                                    } else if (T.nclass >= TEAM_CLASS_MAX) {
                                        edit_toast(EUI_FAINT, "FIVE CLASSES IS THE LIMIT",
                                                   "the engine drops the sixth silently");
                                    }
                                }
                                break;
                            case EUI_TEAMFLAG:
                                if (g_teamSel >= 0 && g_teamSel < (int)g_teams.size()) {
                                    EditTeam& T = g_teams[g_teamSel];
                                    int& f = T.*(EUI_TEAM_FLAGS[earg].field);
                                    f = !f;
                                    g_teamDirty = true;
                                    char hd[48];
                                    snprintf(hd, sizeof hd, "%s %s",
                                             EUI_TEAM_FLAGS[earg].label, f ? "ON" : "OFF");
                                    edit_toast(f ? EUI_GREEN : EUI_FAINT, hd,
                                               EUI_TEAM_FLAGS[earg].help);
                                }
                                break;
                            case EUI_START: {
                                const int w = eui_start_slot(earg);
                                if (w >= 0)
                                    g_waypointArmed = (g_waypointArmed == w) ? -1 : w;
                                break;
                            }
                            case EUI_ELEVRUNG:  g_elevTierSel = earg; break;
                            case EUI_ELEVTOOL:  g_elevTool    = earg;
                                                g_terrArmed   = -1;   break;
                            case EUI_CLIFFITEM:
                                /* the worst-case tool: hand-stamp a slope piece */
                                g_terrArmed = (g_terrArmed == earg) ? -1 : earg;
                                break;
                            case EUI_ELEVBRUSH: g_elevBrush   = earg + 1; break;
                            /* THE TWO ELEVATION PAGES. Switching disarms a stamped
                               cliff piece for the same reason picking an elevation
                               tool does: the map click routes on the arm, so leaving
                               one live would mean the other page's click stamped art. */
                            case EUI_SBRPAGE:
                                g_sbrPage   = earg;
                                g_terrArmed = -1;
                                break;
                            case EUI_SBRTOOL:
                                g_sbrTool   = earg;
                                g_terrArmed = -1;
                                g_sbrWhy[0] = 0;
                                break;
                            case EUI_SBRSLIDER: {
                                /* The press sets the value AND takes the drag, so a
                                   slider can be swept rather than only clicked. The
                                   release drops it, beside the strokes. */
                                EuiLayout SL; eui_layout(dw, dh, &SL);
                                eui_sbr_slider_drag(&SL, earg, (float)mc);
                                g_sbrDragSlider = earg;
                                break;
                            }
                            case EUI_ELEVGATE:  elev_convert(); break;
                            /* The two halves of the heightmap row: the button imports
                               what is armed, the chip looks again and steps on. */
                            case EUI_ELEVIMPORT: elev_import_selected(); break;
                            case EUI_ELEVNEXT:   elev_import_cycle();    break;
                            /* And the row under them, which is also the second button
                               on the conversion gate's card: read the ground off the
                               cliff art the map already carries. It warns before it
                               replaces relief, which is why one function and not two. */
                            case EUI_ELEVAUTO:   ah_button();            break;
                            case EUI_TOOL:
                                if (earg == TOOL_COUNT) {
                                    edit_frame_map();        /* the camera action */
                                } else {
                                    g_editTool = earg;
                                    if (earg != TOOL_PLACE) g_editArmed = -1;
                                    fprintf(stderr, "edit: tool %s\n", TOOL_NAME[earg]);
                                }
                                break;
                            default:
                                /* A dead click with the picker open CLOSES it and does
                                   nothing else -- the menu contract. */
                                if (g_popKind != POP_NONE) eui_pop_close();
                                break;
                        }
}

GAME_SPLIT_NOINLINE void game_loop_ev_mousedown(const GameOpts* const o, bool& sim_over,
        bool& lpress, bool& ldouble, int& pressC, int& pressR, int& dw, int& dh,
        const float& mscaleX, const float& mscaleY, SDL_Event& e)
{
                const int mc = (int)(e.button.x * mscaleX);
                const int mr = (int)(e.button.y * mscaleY);
                if (g_autoplay && g_verbose)
                    fprintf(stderr, "APEV|down|btn=%d|which=%u|at=%d,%d|lpress=%d|band=%d\n",
                            e.button.button, (unsigned)e.button.which, mc, mr,
                            lpress ? 1 : 0, g_bandOn ? 1 : 0);
                if (e.button.button == SDL_BUTTON_MIDDLE) {
                    /* Declines while the right button is already panning: whichever
                       button started the drag keeps it until it is released. */
                    cam_drag_begin(SDL_BUTTON_MIDDLE, (float)mc, (float)mr);
                } else if (e.button.button == SDL_BUTTON_LEFT) {
                    if (!g_cxOpen && !g_chatEntry && !g_optOpen && !sim_over
                        && gun_game_reward_click(mc, mr, dw, dh)) return;
                    if (!g_cxOpen && !g_chatEntry && gun_game_hud(dw, dh, mc, mr)) {
                        g_mouseScrC = mc;
                        g_mouseScrR = mr;
                        return;
                    }
                    float wx, wz;
                    /* THE PAGE TAKES THE LEFT BUTTON, except on the tab strip. sb_click
                       runs first so OPTIONS and DATABASE keep working while the page is
                       up -- the DATABASE plate is how the player gets back out -- and
                       everything else on the screen belongs to the page. Nothing falls
                       through to the map: a modal that still gives orders is not one. */
                    if (g_cxOpen) {
                        if (sb_click((float)mc, (float)mr, dw, dh, false)) {
                            if (sb_take_options_request()) opt_show(o->scen);
                            if (sb_take_database_request()) codex_toggle();
                        } else {
                            codex_click((float)mc, (float)mr, dw, dh);
                        }
                        return;
                    }
                    /* The editor takes the left button before the game does: its panel
                       is drawn over everything, and a click on the map is a placement,
                       not an order. eui_hit answers with one of its own controls, or
                       EUI_MAP to say the click belongs to the world. */
                    int earg = -1;
                    const int ehit = g_editOn
                        ? eui_hit((float)mc, (float)mr, dw, dh, &earg) : EUI_MAP;
                    /* Every click on the panel, in the log. "I cannot click on anything"
                       is a report that cannot be acted on without knowing whether the
                       click arrived at all, and this is the cheapest way to know. */
                    if (g_editOn)
                        fprintf(stderr, "edit: click at %d,%d (window %d,%d, frame %dx%d)"
                                " -> hit %d arg %d\n", mc, mr, e.button.x, e.button.y,
                                dw, dh, ehit, earg);
                    if (g_editOn && ehit != EUI_MAP) {
                        /* A click while a number is being typed commits it first --
                           losing what is on screen to a stray click would be worse. */
                        /* NAME_MAP is exempt: it is a MODAL dialog with its own SAVE
                           and CANCEL, and auto-committing it on the way to CANCEL would
                           save the very map the click was refusing to save. */
                        if (g_numKind != NUM_NONE && g_numKind != NAME_MAP &&
                            !(ehit == EUI_SCRIPTROW && earg == g_numRow) &&
                            ehit != EUI_RENAME) {
                            if (eui_num_is_name()) eui_rename_commit();
                            else                   eui_num_commit();
                            SDL_StopTextInput();
                        }
                        if (!game_loop_ev_edit_hit_a(mc, mr, earg, ehit)
                            && !game_loop_ev_edit_hit_b(dw, dh, earg, ehit))
                            game_loop_ev_edit_hit_c(dw, dh, mc, mr, earg, ehit);
                    } else if (g_editOn && g_editOverMap && g_editMode == 4 &&
                               (g_enhPaint || g_zonePaint) &&
                               (SDL_GetModState() & KMOD_SHIFT)) {
                        /* SHIFT+press anchors a rectangle; release fills it. */
                        g_marqOn = true;
                        g_marqX = g_editCellX;
                        g_marqY = g_editCellY;
                    } else if (g_editOn && g_editOverMap && g_editMode == 4 &&
                               g_enhPaint) {
                        enh_paint_zone(g_editCellX, g_editCellY, false);
                    } else if (g_editOn && g_editOverMap && g_editMode == 4 &&
                               g_zonePaint) {
                        edit_paint_zone(g_editCellX, g_editCellY, false);
                    } else if (g_editOn && g_editOverMap && g_editMode == 4 &&
                               g_tagMode && g_trigSel >= 0) {
                        const int k = edit_object_at(g_editCellX, g_editCellY);
                        if (k < 0) {
                            edit_toast(EUI_FAINT, "NOTHING THERE", "");
                        } else {
                            EditSnap before = edit_snapshot("tag");
                            edit_set_object_trigger(k, g_triggers[g_trigSel].name);
                            edit_commit(before);
                            g_trigDirty = true;
                            char sub[96];
                            snprintf(sub, sizeof sub, "%s now carries %s",
                                     g_objects[k].type, g_triggers[g_trigSel].name);
                            edit_toast(EUI_GOLD, "TAGGED", sub);
                        }
                    } else if (g_editOn && g_editOverMap && g_editMode == 3) {
                        if (g_waypointArmed >= 0)
                            edit_place_waypoint(g_waypointArmed, g_editCellX, g_editCellY);
                        else
                            fprintf(stderr, "edit: pick a waypoint from the panel first\n");
                    } else if (g_editOn && g_editOverMap && g_editMode == 2) {
                        /* An armed CLIFF PIECE stamps through the terrain stroke --
                           same drag, same one-undo-per-stroke. Otherwise the click
                           is the elevation stroke as before. */
                        if (g_terrArmed >= 0 && eui_is_slope(g_terrArmed))
                            edit_stroke_begin(g_editCellX, g_editCellY);
                        else if (g_sbrPage == 1)
                            sbr_stroke_begin(g_editCellX, g_editCellY);
                        else
                            elev_stroke_begin(g_editCellX / 2, g_editCellY / 2);
                    } else if (g_editOn && g_editOverMap && g_editMode == 1) {
                        if (g_terrArmed >= 0) {
                            /* A crossing has to land whole, so bridges are click-only:
                               dragging one would chain bridges across dry ground. */
                            if (edit_is_crossing(g_terrArmed)) {
                                char why[160] = {0};
                                int bx = -1, by = -1;
                                if (edit_crossing_fits(g_terrArmed, g_editCellX,
                                                       g_editCellY, why, sizeof why,
                                                       &bx, &by)) {
                                    edit_stamp_template(g_terrArmed, g_editCellX,
                                                        g_editCellY, true);
                                } else {
                                    fprintf(stderr, "edit: %s refused at %d,%d -- %s "
                                            "(%d,%d is not water)\n",
                                            EDIT_TEMPLATES[g_terrArmed].name,
                                            g_editCellX, g_editCellY, why, bx, by);
                                }
                            }
                            else
                                edit_stroke_begin(g_editCellX, g_editCellY);
                        } else {
                            fprintf(stderr, "edit: nothing armed -- pick a tile from the "
                                    "palette first\n");
                        }
                    } else if (g_editOn && g_editOverMap) {
                        switch (g_editTool) {
                            case TOOL_ERASE: edit_erase_at(g_editCellX, g_editCellY); break;
                            case TOOL_PICK:  edit_pick_at(g_editCellX, g_editCellY);  break;
                            case TOOL_MOVE:
                                /* Press picks the object up; the release puts it down. */
                                g_editDragObj = edit_object_at(g_editCellX, g_editCellY);
                                g_editDragCX = g_editCellX; g_editDragCY = g_editCellY;
                                if (g_editDragObj < 0)
                                    fprintf(stderr, "edit: nothing at %d,%d to move\n",
                                            g_editCellX, g_editCellY);
                                break;
                            default:
                                if (g_editArmed >= 0) edit_place(g_editCellX, g_editCellY);
                                else fprintf(stderr, "edit: nothing armed -- pick a cameo "
                                             "from the palette first\n");
                                break;
                        }
                    } else if (uc_click((float)mc, (float)mr, dw, dh)) {
                        /* consumed by the unit card: a group tab, a smaller cameo, or
                           its bezel. It answers before the band can start. */
                    } else if (minimap_hit((float)mc, (float)mr, dw, dh, &wx, &wz)) {
                        /* LEFT ON THE RADAR IS THE ORDER, the same as everywhere else on
                           this build's left button. With nothing selected there is no
                           order in the press and it is the radar jump it always was.
                           The Modern scheme's left button never orders, so there it is
                           always the jump; its right button gives the radar order. */
                        if ((fx_mouse_scheme(&g_fx) == FX_MOUSE_MODERN && e.button.which != PAD_WHICH)
                            || !minimap_order(wx, wz)) {
                            g_camX = wx; g_camZ = wz;     /* radar jump */
                            camera_centre_on_map(dw, dh);
                        }
                    } else if (sb_click((float)mc, (float)mr, dw, dh, false)) {
                        /* consumed by the build sidebar. The OPTIONS plate cannot call
                           the pause dialog from inside cnc_sidebar.h -- dosopt_gl.h is
                           included hundreds of lines later -- so it raises a request and
                           the two call sites drain it. */
                        if (sb_take_options_request())
                            opt_show(o->scen);
                        if (sb_take_database_request())
                            codex_toggle();
                    } else if (sb_placing()) {
                        /* placement mode: a click on the map puts the building down */
                        ui_left_click((float)mc, (float)mr, dw, dh, false);
                    } else {
                        /* A press on the map is the start of a possible band. Nothing is
                           selected yet: that is decided on release, by how far the mouse
                           travelled. */
                        lpress = true;
                        ldouble = (e.button.clicks >= 2);
                        pressC = mc; pressR = mr;
                        g_bandOn = false;
                        g_bandHeld = false;
                        band_anchor((float)mc, (float)mr, dw, dh);
                    }
                } else if (e.button.button == SDL_BUTTON_RIGHT) {
                    /* In the editor the right button is LOOK, not an order. Relative
                       mouse mode means the pointer stops at the screen edge without the
                       look stopping with it, which is what Unreal does. */
                    if (g_editOn && g_editMode == 4 && g_tagMode && g_editOverMap) {
                        const int k = edit_object_at(g_editCellX, g_editCellY);
                        if (k >= 0) {
                            EditSnap before = edit_snapshot("untag");
                            edit_set_object_trigger(k, "None");
                            edit_commit(before);
                            g_trigDirty = true;
                            edit_toast(EUI_DIM, "UNTAGGED", g_objects[k].type);
                        }
                    } else if (g_editOn && g_editMode == 4 && g_enhPaint && g_editOverMap) {
                        enh_paint_zone(g_editCellX, g_editCellY, true);
                    } else if (g_editOn && g_editMode == 4 && g_zonePaint && g_editOverMap) {
                        edit_paint_zone(g_editCellX, g_editCellY, true);
                    } else if (g_editOn && g_editMode == 3 && g_editOverMap) {
                        /* Right-click clears the start under the pointer -- the one
                           gesture that does not need a slot armed first. */
                        for (int w = 0; w < EDIT_WAYPT_COUNT; w++)
                            if (g_waypoint[w] == g_editCellY * g_gridW + g_editCellX) {
                                edit_clear_waypoint(w);
                                break;
                            }
                    } else if (g_editOn
                               || (g_freeCam && !sb_over_panel((float)mc, (float)mr, dw, dh))) {
                        /* the editor's look, and F5's free cam borrows it; over the
                           sidebar the right button keeps its own meaning */
                        g_camLook = true;
                        SDL_SetRelativeMouseMode(SDL_TRUE);
                    } else {
                        /* NOT THE LADDER YET, unless the left button is down. Whether
                           this press is a click or the start of a pan is not known until
                           it moves or comes up, so it is latched here and resolved in
                           ui_rbtn_move / ui_rbtn_up -- except over an in-flight marquee,
                           which ui_rbtn_down cancels on the spot with these same two
                           pointers. In the EDITOR none of this runs: the branches above
                           take the right button for look and for the zone and waypoint
                           erases, and the editor owns its own camera. */
                        ui_rbtn_down((float)mc, (float)mr, dw, dh, &lpress, &g_bandOn,
                                     fx_mouse_scheme(&g_fx) == FX_MOUSE_MODERN && e.button.which != PAD_WHICH,
                                     fx_grab_button(&g_fx) == FX_GRAB_RIGHT && e.button.which != PAD_WHICH);
                    }
                }
}

GAME_SPLIT_NOINLINE void game_loop_ev_mouseup(bool& lpress, bool& ldouble, int& pressC,
        int& pressR, int& dw, int& dh, const float& mscaleX, const float& mscaleY, SDL_Event& e)
{
                /* Unconditionally, before the lpress branch: a press that was consumed
                   by the sidebar never sets lpress, so releasing it has to be seen here
                   or the control would stay drawn held forever. */
                if (e.button.button == SDL_BUTTON_LEFT) sb_pointer_up();
                if (g_editOn && e.button.button == SDL_BUTTON_LEFT && g_marqOn) {
                    edit_update_hover((float)(e.button.x * mscaleX),
                                      (float)(e.button.y * mscaleY), dw, dh);
                    edit_marq_fill();
                }
                if (g_editOn && e.button.button == SDL_BUTTON_LEFT && g_ordPress >= 0) {
                    if (g_ordDrag) {
                        edit_trace_invalidate();
                        edit_toast(EUI_GOLD, "ORDER MOVED",
                                   "every Loop still points at the same order");
                    } else {
                        g_teamOrder = (g_teamOrder == g_ordPress) ? -1 : g_ordPress;
                    }
                    g_ordPress = -1;
                    g_ordDrag = false;
                }
                /* A WIRE LANDS. Where the button comes up decides what happens: on a
                   team, the rule now calls up that team; anywhere else, the link is
                   cleared, which is the same gesture a node editor uses to unplug. */
                if (g_editOn && e.button.button == SDL_BUTTON_LEFT && g_wireFrom >= 0) {
                    const int from = g_wireFrom;
                    const int kind = g_wireKind;
                    g_wireFrom = -1;
                    const float rx = (float)(e.button.x * mscaleX);
                    const float ry = (float)(e.button.y * mscaleY);
                    if (kind == WIRE_CARRIER) {
                        /* A carrier wire: lands on a carrier box, or asks. */
                        int arg = -1;
                        const int what2 = eui_hit(rx, ry, dw, dh, &arg);
                        if (from < (int)g_enh.size() && what2 == EUI_CARRIERBOX) {
                            int carriers[64];
                            const int nc = enh_carrier_list(carriers, 64);
                            if (arg >= 0 && arg < nc) {
                                snprintf(g_enh[from].carrier,
                                         sizeof g_enh[0].carrier, "%s",
                                         g_triggers[carriers[arg]].name);
                                g_enhDirty = true;
                                edit_trace_invalidate();
                                char sub[96];
                                snprintf(sub, sizeof sub, "%s fires %s -- %s",
                                         g_enh[from].name, g_enh[from].carrier,
                                         TRIG_ACTION_HUMAN[g_triggers[carriers[arg]].action]);
                                edit_toast(EUI_GOLD, "CONNECTED", sub);
                            }
                        } else if (from < (int)g_enh.size()) {
                            eui_pop_close();
                            g_popKind = POP_CARRIER;
                            g_popCtx = from;
                            g_popCur = -1;
                            int carriers[64];
                            const int nc = enh_carrier_list(carriers, 64);
                            for (int c = 0; c < nc; c++) {
                                if (!strcasecmp(g_triggers[carriers[c]].name,
                                                g_enh[from].carrier)) g_popCur = c;
                                eui_pop_add(g_triggers[carriers[c]].name,
                                            TRIG_ACTION_HUMAN[g_triggers[carriers[c]].action],
                                            c);
                            }
                            eui_pop_add("+ new carrier",
                                        "an engine action this rule will fire", -2);
                            g_popAX = rx;
                            g_popAY = ry;
                            g_popAW = 320.0f;
                        }
                    } else if (kind == WIRE_ENHZONE ||
                               (from < (int)g_triggers.size() && kind != WIRE_TEAM)) {
                        /* A WORLD target. Resolve the release point fresh -- a release
                           can arrive with no motion event before it -- and refuse a
                           drop that is really over the card column: g_editOverMap is
                           true even under a card, and tagging ground nobody can see
                           would be worse than doing nothing. */
                        EditTrigger& tr = g_triggers[from];
                        edit_update_hover(rx, ry, dw, dh);
                        EuiLayout WL;
                        eui_layout(dw, dh, &WL);
                        const float cardsRight = WL.railW + (24 + 300 + 30) * WL.s;
                        if (!g_editOverMap || rx < cardsRight) {
                            edit_toast(EUI_FAINT, "DROPPED ON NOTHING",
                                       kind == WIRE_WATCH
                                         ? "drop it on an object on the map"
                                         : "drop it on the ground");
                        } else if (kind == WIRE_WATCH) {
                            const int k = edit_object_at(g_editCellX, g_editCellY);
                            if (k < 0) {
                                edit_toast(EUI_FAINT, "NOTHING THERE",
                                           "drop it on a building or a unit");
                            } else {
                                const char* had = edit_trigger_for(g_objects[k]);
                                const bool off = had && !strcasecmp(had, tr.name);
                                EditSnap before = edit_snapshot(off ? "untag" : "tag");
                                edit_set_object_trigger(k, off ? "None" : tr.name);
                                edit_commit(before);
                                g_trigDirty = true;
                                edit_trace_invalidate();
                                char sub[96];
                                snprintf(sub, sizeof sub, "%s %s %s",
                                         tr.name, off ? "stops watching" : "now watches",
                                         g_objects[k].type);
                                edit_toast(off ? EUI_DIM : EUI_GOLD,
                                           off ? "UNWATCHED" : "WATCHING", sub);
                            }
                        } else if (kind == WIRE_ZONE) {
                            edit_paint_zone(g_editCellX, g_editCellY, false);
                            g_zonePaint = true;
                            g_tagMode = false;
                            edit_toast(EUI_GREEN, "REGION STARTED",
                                       "drag to grow it; shift-drag draws a rectangle; "
                                       "right-drag erases");
                        } else {   /* WIRE_ENHZONE */
                            enh_paint_zone(g_editCellX, g_editCellY, false);
                            g_enhPaint = true;
                            edit_toast(EUI_GREEN, "REGION STARTED",
                                       "drag to grow it; shift-drag draws a rectangle; "
                                       "right-drag erases");
                        }
                    } else if (from < (int)g_triggers.size()) {
                        EditTrigger& tr = g_triggers[from];
                        int arg = -1;
                        const int what2 = eui_hit(rx, ry, dw, dh, &arg);
                        if (what2 == EUI_WIRETEAM && arg >= 0 && arg < (int)g_teams.size()) {
                            snprintf(tr.team, sizeof tr.team, "%s", g_teams[arg].name);
                            g_trigDirty = true;
                            edit_trace_invalidate();
                            char sub[96];
                            snprintf(sub, sizeof sub, "%s now %s %s", tr.name,
                                     TRIG_ACTION_HUMAN[tr.action], g_teams[arg].name);
                            edit_toast(EUI_GOLD, "CONNECTED", sub);
                        } else {
                            /* Released on nothing: OFFER the targets instead of
                               guessing. This is the Blueprints gesture -- a wire into
                               space asks what you meant. */
                            eui_pop_close();
                            g_popKind = POP_TEAM;
                            g_popCtx = from;
                            g_popCur = edit_team_by_name(tr.team);
                            eui_pop_add("none", "no team", -1);
                            for (size_t k2 = 0; k2 < g_teams.size(); k2++) {
                                char roster[64];
                                eui_team_roster(g_teams[k2], roster, sizeof roster);
                                eui_pop_add(g_teams[k2].name, roster, (int)k2);
                            }
                            eui_pop_add("+ new team", "make one and connect it", -2);
                            g_popAX = rx;
                            g_popAY = ry;
                            g_popAW = 300.0f;
                        }
                    }
                }
                /* MOVE drops what it picked up. Release, not press, so the destination
                   is wherever the pointer ended up -- and so a press on an object that
                   turns into an orbit does not silently teleport it. */
                if (g_editOn && e.button.button == SDL_BUTTON_LEFT && g_editDragObj >= 0) {
                    if (g_editOverMap &&
                        (g_editCellX != g_editDragCX || g_editCellY != g_editDragCY))
                        edit_move_to(g_editDragObj, g_editCellX, g_editCellY);
                    g_editDragObj = -1;
                }
                if (g_editOn && e.button.button == SDL_BUTTON_LEFT) {
                    edit_stroke_end();
                    elev_stroke_end();
                    sbr_stroke_end();
                    g_sbrDragSlider = -1;
                }
                if ((g_editOn || g_freeCam) && e.button.button == SDL_BUTTON_RIGHT && g_camLook) {
                    g_camLook = false;
                    SDL_SetRelativeMouseMode(SDL_FALSE);
                }
                /* THE RIGHT BUTTON COMES UP, and only now is it known which of the two
                   things the press was. Ahead of the middle/left chain below rather than
                   inside it, because that chain is an if/else and the editor's own right
                   button releases have already been dealt with just above.
                   THE RELEASE ALWAYS CLEARS THE LATCH, editor or not. In the editor the
                   press was never latched -- the branches above take the button before
                   ui_rbtn_down is reached -- so the cancel is a no-op in every ordinary
                   case. It is here for the one order that is not ordinary: press on the
                   map, open the editor, let go. Without it that press stays latched under
                   a mode that will never deliver it, and closing the editor again would
                   leave the next bare mouse move panning the map with no button held. */
                if (e.button.button == SDL_BUTTON_RIGHT) {
                    if (g_editOn || g_freeCam) ui_rbtn_cancel();
                    else          ui_rbtn_up(dw, dh, &lpress, &g_bandOn, SDL_GetModState());
                }
                if (e.button.button == SDL_BUTTON_MIDDLE)
                    cam_drag_end(SDL_BUTTON_MIDDLE);
                else if (e.button.button == SDL_BUTTON_LEFT && lpress) {
                    const int mc = (int)(e.button.x * mscaleX);
                    const int mr = (int)(e.button.y * mscaleY);
                    /* A band lets go from where its pressed ground stands NOW, which is
                       the press pixel (held inside the view by band_anchor) unless the
                       camera moved while it was held. */
                    float bandC = (float)pressC, bandR = (float)pressR;
                    if (g_bandOn) {
                        band_track(dw, dh);   /* a no-op when the press found no ground */
                        bandC = g_bandC0; bandR = g_bandR0;
                    }
                    ui_lbtn_release(bandC, bandR, (float)mc, (float)mr,
                                    dw, dh, g_bandOn, ldouble, SDL_GetModState(),
                                    fx_mouse_scheme(&g_fx) == FX_MOUSE_MODERN && e.button.which != PAD_WHICH);
                    lpress = false;
                    ldouble = false;
                    g_bandOn = false;
                    g_bandHeld = false;
                }
}

GAME_SPLIT_NOINLINE void game_loop_ev_mousemotion(bool& mdrag, int& mouseC, int& mouseR,
        bool& lpress, int& pressC, int& pressR, bool& edgeArmed, bool& warpPending, int& dw,
        int& dh, const float& mscaleX, const float& mscaleY, SDL_Event& e)
{
                /* While looking, the motion IS the look and nothing else sees it: the
                   pointer is captured, so its absolute position is meaningless. */
                if ((g_editOn || g_freeCam) && g_camLook) {
                    edit_cam_look((float)e.motion.xrel, (float)e.motion.yrel);
                    return;
                }
                mouseC = (int)(e.motion.x * mscaleX);
                mouseR = (int)(e.motion.y * mscaleY);
                g_mouseScrC = (float)mouseC;
                g_mouseScrR = (float)mouseR;
                /* The editor tracks the pointer itself: it draws its own arrow over the
                   panel (the game's is drawn inside draw_frame, underneath it) and its
                   controls light up under the pointer. */
                if (g_editOn) eui_hover((float)mouseC, (float)mouseR, dw, dh);
                if (g_wireFrom >= 0) {
                    g_wireX = (float)mouseC;
                    g_wireY = (float)mouseR;
                }
                if (g_ordPress >= 0 && g_teamSel >= 0 &&
                    (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT))) {
                    EuiLayout OL;
                    eui_layout(dw, dh, &OL);
                    const float step = (30 + 8) * OL.s;
                    if (!g_ordDrag &&
                        fabsf((float)mouseR - g_ordPressY) > 8.0f * OL.s)
                        g_ordDrag = true;
                    if (g_ordDrag) {
                        EditTeam& T = g_teams[g_teamSel];
                        float x0, y0, w0, h0;
                        eui_team_order_rect(&OL, 0, &x0, &y0, &w0, &h0);
                        int want = (int)(((float)mouseR - y0) / step + 0.5f) - 0;
                        if (want < 0) want = 0;
                        if (want >= T.nmission) want = T.nmission - 1;
                        while (g_ordPress < want) {
                            edit_order_swap_adjacent(&T, g_ordPress);
                            g_ordPress++;
                            g_teamOrder = g_ordPress;
                            g_teamDirty = true;
                        }
                        while (g_ordPress > want) {
                            edit_order_swap_adjacent(&T, g_ordPress - 1);
                            g_ordPress--;
                            g_teamOrder = g_ordPress;
                            g_teamDirty = true;
                        }
                    }
                }
                /* A terrain stroke follows the pointer, one block per cell crossed. The
                   hover has already resolved the cell for this position. */
                if (g_editOn && g_strokeOn) {
                    edit_update_hover((float)mouseC, (float)mouseR, dw, dh);
                    if (g_editOverMap) edit_stroke_paint(g_editCellX, g_editCellY);
                }
                /* The elevation stroke, same contract. */
                if (g_editOn && g_elevStrokeOn &&
                    (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT))) {
                    edit_update_hover((float)mouseC, (float)mouseR, dw, dh);
                    if (g_editOverMap)
                        elev_stroke_move(g_editCellX / 2, g_editCellY / 2);
                }
                /* THE SMOOTH BRUSH ONLY MOVES ITS CENTRE HERE. The paint itself is
                   integrated at a fixed timestep in the frame loop, so a stroke that
                   sits still keeps working and one that sweeps fast does not skip the
                   ground between two motion events. */
                if (g_editOn && g_sbrOn &&
                    (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT))) {
                    edit_update_hover((float)mouseC, (float)mouseR, dw, dh);
                    if (g_editOverMap) sbr_stroke_hover(g_editCellX, g_editCellY);
                }
                if (g_editOn && g_sbrDragSlider >= 0 &&
                    (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON(SDL_BUTTON_LEFT))) {
                    EuiLayout SL; eui_layout(dw, dh, &SL);
                    eui_sbr_slider_drag(&SL, g_sbrDragSlider, (float)mouseC);
                }
                /* DRAG TO PAINT A ZONE, exactly as a terrain stroke follows the pointer.
                   A zone was one click per cell -- which is why "how do I drag the zone"
                   had no answer: there was no drag. Held left paints, held right
                   erases. */
                if (g_editOn && g_editMode == 4 && (g_zonePaint || g_enhPaint) &&
                    !g_marqOn) {
                    const Uint32 btn = SDL_GetMouseState(NULL, NULL);
                    const bool lb = (btn & SDL_BUTTON(SDL_BUTTON_LEFT))  != 0;
                    const bool rb = (btn & SDL_BUTTON(SDL_BUTTON_RIGHT)) != 0;
                    if (lb || rb) {
                        edit_update_hover((float)mouseC, (float)mouseR, dw, dh);
                        if (g_editOverMap) {
                            if (g_enhPaint) enh_paint_zone(g_editCellX, g_editCellY, rb);
                            else            edit_paint_zone(g_editCellX, g_editCellY, rb);
                        }
                    }
                }
                if (warpPending)
                    warpPending = false;   /* the park's own event: does not arm */
                else
                    edgeArmed = true;
                if (sb_placing()) {
                    int hx = -1, hy = -1;
                    if (!sb_over_panel((float)mouseC, (float)mouseR, dw, dh))
                        place_origin_at((float)mouseC, (float)mouseR, dw, dh, &hx, &hy);
                    sb_set_hover(hx, hy);
                }
                if (lpress) {
                    /* 1995's slop, so an order given on the move stays an order: the
                       band starts past lband_px and, once started, stays started. */
                    if (!g_bandOn &&
                        lband_travelled((float)pressC, (float)pressR,
                                        (float)mouseC, (float)mouseR, dh)) {
                        g_bandOn = true;
                        g_bandHeld = true;
                    }
                    if (g_bandOn) {
                        /* Only the pointer corner is written here, held inside the
                           tactical view. The press corner follows the ground it was
                           pressed on, every frame, in band_track. */
                        g_bandC1 = (float)mouseC; g_bandR1 = (float)mouseR;
                        band_clamp_pointer(&g_bandC1, &g_bandR1, dw, dh);
                        band_track(dw, dh);
                    }
                }
                /* THIS IS THE MOTION THAT DECIDES a held right button: past the
                   threshold it takes the camera, short of it the press is still a click.
                   A press spent by ui_rbtn_down over a marquee left nothing latched, so
                   this does nothing for it and the band above keeps the pointer to
                   itself. Turning the editor on with the button down abandons the gesture
                   rather than leaving it latched under a mode that has its own use for
                   the button. */
                if (!g_editOn) ui_rbtn_move((float)mouseC, (float)mouseR, dw, dh);
                else           ui_rbtn_cancel();
                if (mdrag && g_camDragBtn == SDL_BUTTON_MIDDLE)
                    cam_drag_to((float)mouseC, (float)mouseR, dw, dh);
}

/* One polled event. True is the loop's own `break` out of the poll (the control group key). */
GAME_SPLIT_NOINLINE bool game_loop_event(SDL_Window* const win, const GameOpts* const o,
        int& exit_reason, bool& running, int& tick_count, bool& sim_over, bool& mdrag, int& mouseC,
        int& mouseR, bool& lpress, bool& ldouble, int& pressC, int& pressR, bool& edgeArmed,
        bool& warpPending, int& dw, int& dh, const float& mscaleX, const float& mscaleY,
        const int& dwFull, const int& dhFull, int& ptOxPts, int& ptOyPts, int& ptContained,
        SDL_Event& e)
{
            if (game_loop_event_filter(win, mouseC, mouseR, dw, dh, mscaleX, mscaleY, dwFull,
                    dhFull, ptOxPts, ptOyPts, ptContained, e)) return false;
            /* The two ways out are NOT the same any more. Closing the window means
               close the program; ESC means leave this mission, which under the shell
               puts the main menu back up. */
            hud_audio_event(e, dw, dh, mscaleX, mscaleY);
            if (e.type == SDL_QUIT) { running = false; exit_reason = GAME_EXIT_APP; }

            /* CMD+F / ALT+ENTER, before anything else looks at the keyboard, so no
               screen can accidentally claim it first. See fullscreen.h. */
            else if (fs_handle_event(&e)) { /* window resized, nothing else to do */ }

            /* THE F5 TUNING PANEL, and it comes before everything except closing the
               window. It takes F5 whether it is open or shut -- that is how it opens --
               and while it IS open it swallows every click and drag that lands on it,
               the same way the pause dialog does and for exactly the same reason: a
               click meant for a slider must not also order an attack on whatever
               happens to be underneath it. It returns 0 for anything it did not want,
               so the game keeps playing behind it and the dials can be judged on a
               moving picture, which is the whole point of the instrument. */
            else if (fxp_event(&e, dw, dh, mscaleX, mscaleY)) { /* consumed */ }

            /* WHILE THE PAUSE DIALOG IS UP it owns the input. Nothing reaches the
               camera, the sidebar or the selection, which is what a modal dialog is,
               and it is also what stops a click meant for a slider from ordering an
               attack on whatever is underneath it. */
            else if (g_optOpen) {
                game_loop_ev_options(win, o, exit_reason, running, sim_over, mouseC, mouseR,
                        mscaleX, mscaleY, e);
            }

            /* ---- THE EDITOR'S KEYBOARD, AHEAD OF THE GAME'S ------------------------------
               The browser editor's map key for key, so muscle memory carries over: V M I X
               pick a tool, 0 frames the playable rectangle, 1/2/3 pick a mode, Tab cycles
               the owning house, Delete removes what is under the pointer.

               It runs BEFORE the game's own switch because most of these letters already
               mean something in a C&C game -- X is stop, G is guard -- and inside an
               editor they have to mean the editor's thing. WASD is deliberately NOT taken:
               it pans the camera, in this editor and in the browser one. */
            else if (g_editOn && g_numKind != NUM_NONE && e.type == SDL_KEYDOWN) {
                const SDL_Keycode nk = e.key.keysym.sym;
                if (nk == SDLK_RETURN || nk == SDLK_KP_ENTER) {
                    if (eui_num_is_name()) eui_rename_commit();
                    else                   eui_num_commit();
                    if (g_numKind == NUM_NONE) SDL_StopTextInput();
                } else if (nk == SDLK_ESCAPE) {
                    /* The map name owns a DIALOG, so throwing the field away has to
                       throw the dialog away with it -- otherwise Escape leaves an empty
                       box on screen that no longer takes typing. */
                    if (g_numKind == NAME_MAP) g_euiModal = MODAL_NONE;
                    eui_num_close();
                    SDL_StopTextInput();
                } else if (nk == SDLK_BACKSPACE) {
                    const size_t bl = strlen(g_numBuf);
                    if (bl) g_numBuf[bl - 1] = 0;
                }
                /* everything else arrives as SDL_TEXTINPUT below */
            }
            else if (g_editOn && g_numKind != NUM_NONE && e.type == SDL_TEXTINPUT) {
                /* The filter and the cap live with the field in edit_mod.h, so the
                   keyboard and the gate verb that types for it cannot drift apart. */
                eui_num_type(e.text.text);
            }
            else if (g_editOn && e.type == SDL_KEYDOWN && !e.key.repeat &&
                     !(SDL_GetModState() & (KMOD_CTRL | KMOD_GUI)) &&
                     edit_key(e.key.keysym.sym)) {
                /* consumed by the editor */
            }
            /* ---- TYPING A LINE OWNS THE KEYBOARD ------------------------------------
               Ahead of the game's own switch on purpose. Every hotkey this game has --
               S, X, G, Z, H, D, M, A, the digits, SPACE -- lives inside that one branch,
               so intercepting here suppresses all of them with no per key work and no
               list to keep up to date. Escape throws the line away, Return sends it. */
            else if (g_chatEntry && (e.type == SDL_KEYDOWN || e.type == SDL_TEXTINPUT)) {
                if (e.type == SDL_TEXTINPUT) {
                    const char* t = e.text.text;
                    size_t used = strlen(g_chatBuf);
                    for (; *t; t++) {
                        /* Printable ASCII only: the font has no glyph for anything else,
                           and the wire carries what the font can draw. */
                        if ((unsigned char)*t < 0x20 || (unsigned char)*t > 0x7e) continue;
                        if (used + 1 >= sizeof g_chatBuf) break;
                        g_chatBuf[used++] = *t;
                    }
                    g_chatBuf[used] = '\0';
                } else if (e.key.keysym.sym == SDLK_RETURN
                           || e.key.keysym.sym == SDLK_KP_ENTER) {
                    chat_close(true);
                } else if (e.key.keysym.sym == SDLK_ESCAPE) {
                    chat_close(false);
                } else if (e.key.keysym.sym == SDLK_BACKSPACE) {
                    const size_t used = strlen(g_chatBuf);
                    if (used) g_chatBuf[used - 1] = '\0';
                }
                /* Everything else is swallowed rather than passed on. */
            }
            /* FREE CAM FLIES ON W A S D Q E, so those six stop being orders while it is on
               (S stop, A attack-move, D rebuild and the rest). The fly itself reads the
               polled keyboard further down; this only keeps the key from also acting.
               With Ctrl or Cmd held the key is the game's again. */
            else if (g_freeCam && e.type == SDL_KEYDOWN
                     && !(SDL_GetModState() & (KMOD_CTRL | KMOD_GUI))
                     && (e.key.keysym.scancode == SDL_SCANCODE_W
                         || e.key.keysym.scancode == SDL_SCANCODE_A
                         || e.key.keysym.scancode == SDL_SCANCODE_S
                         || e.key.keysym.scancode == SDL_SCANCODE_D
                         || e.key.keysym.scancode == SDL_SCANCODE_Q
                         || e.key.keysym.scancode == SDL_SCANCODE_E)) {
                /* flying */
            }
            /* A RALLY'S OWN ENTER AND ESCAPE: the deciding player's RACE AGAIN and END on
               the results, and keeping last race's vehicle on the chooser (rally_mod.h).
               Anywhere else they fall through to the game's own, below. */
            else if (e.type == SDL_KEYDOWN && !e.key.repeat && rly_key(e.key.keysym.sym)) {
                /* chosen */
            }
            /* A RALLY TAKES THE KEYBOARD, all but Escape, Return and the function keys, so
               no hotkey and no order fires under the driving keys; the driving itself reads
               the held keys further down (rally_mod.h). */
            else if (e.type == SDL_KEYDOWN && rly_swallows_key(e.key.keysym.sym)) {
                /* driving */
            }
            else if (e.type == SDL_KEYDOWN) {
                if (game_loop_ev_keydown(o, exit_reason, running, tick_count, sim_over, dw, dh,
                        e)) return true;
            } else if (e.type == SDL_MOUSEWHEEL) {
                int wheelx, wheely;
                SDL_GetMouseState(&wheelx, &wheely);
                /* The editor panel eats the wheel over itself -- scrolling the drawer,
                   or swallowing it so the camera does not lurch when the pointer is
                   over the sidebar but not over the grid. */
                /* Unreal's rule: the wheel is fly speed while the right button is
                   held, and zoom otherwise. */
                if ((g_editOn || g_freeCam) && g_camLook) {
                    g_camSpeed *= (e.wheel.y > 0) ? 1.25f : 0.8f;
                    if (g_camSpeed < 0.05f) g_camSpeed = 0.05f;
                    if (g_camSpeed > 6.0f)  g_camSpeed = 6.0f;
                    fprintf(stderr, "edit: fly speed %.2f cells/frame\n", g_camSpeed);
                } else if (eui_wheel((float)wheelx * mscaleX, (float)wheely * mscaleY, dw, dh,
                              e.wheel.y > 0 ? +1 : -1)) {
                    /* consumed */
                } else if (uc_over((float)wheelx * mscaleX, (float)wheely * mscaleY, dw, dh)) {
                    /* the unit card: nothing to scroll, and not the map's wheel either */
                } else if (sb_over_panel((float)wheelx * mscaleX, (float)wheely * mscaleY, dw, dh))
                    sb_scroll_at((float)wheelx * mscaleX, (float)wheely * mscaleY, dw, dh,
                                 e.wheel.y > 0 ? -1 : 1);
                else
                    zoom_step(e.wheel.y > 0 ? +1 : -1);
            } else if ((e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP)
                       && rly_owns_input()) {
                /* A RALLY: no press on the battlefield selects or orders anything. The
                   chooser takes the left button while vehicles are chosen, and the held
                   buttons are read as the fire and item controls (rally_mod.h). */
                rly_mouse_button(e.type == SDL_MOUSEBUTTONDOWN, e.button.button,
                                 (int)(e.button.x * mscaleX), (int)(e.button.y * mscaleY), dw, dh);
            } else if (e.type == SDL_MOUSEBUTTONDOWN) {
                game_loop_ev_mousedown(o, sim_over, lpress, ldouble, pressC, pressR, dw, dh,
                        mscaleX, mscaleY, e);
            } else if (e.type == SDL_MOUSEBUTTONUP) {
                game_loop_ev_mouseup(lpress, ldouble, pressC, pressR, dw, dh, mscaleX, mscaleY, e);
            } else if (e.type == SDL_MOUSEMOTION) {
                game_loop_ev_mousemotion(mdrag, mouseC, mouseR, lpress, pressC, pressR, edgeArmed,
                        warpPending, dw, dh, mscaleX, mscaleY, e);
            } else if (e.type == SDL_WINDOWEVENT &&
                       e.window.event == SDL_WINDOWEVENT_LEAVE) {
                /* The editor's own arrow is drawn from the last motion it saw, so
                   without this it stays painted on the chrome after the pointer has
                   left, with a stale control still lit under it. */
                g_euiMouseX = g_euiMouseY = -1.0f;
                g_euiHotKind = EUI_MAP; g_euiHotArg = -1;
                mouseC = mouseR = -1;
                g_mouseScrC = g_mouseScrR = -1.0f;   /* no hand in the window, no cursor */
            } else if (e.type == SDL_WINDOWEVENT &&
                       e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                /* DISARM THE EDGE WHENEVER THE GAME STOPS BEING THE ACTIVE WINDOW, and
                   let the next real mouse move arm it again, exactly as at mission start.
                   Without this, edge_push_from_outside hands the loop a live east push
                   the instant focus comes back to a game whose pointer was left parked
                   beside the window, and the map slides away before the hand has moved.
                   The frame by frame focus test in the pan block stops the scrolling
                   while the game is away; this is what stops it resuming by itself. */
                edgeArmed = false;
                /* AND DROP A HELD RIGHT BUTTON. The release lands in whatever window took
                   the focus, so without this the press stays latched and the first bare
                   mouse move after coming back pans the map with no button down. */
                ui_rbtn_cancel();
            }
    return false;
}
