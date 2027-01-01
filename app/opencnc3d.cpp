/* ====================================================================================
 *  opencnc3d.cpp -- THE PROGRAM.
 *
 *  One process, one SDL window, one GL context, and a state machine on top:
 *
 *      MENU  --Start New Game-->  GAME  --ESC-->  MENU  --Exit Game-->  done
 *
 *  Neither screen owns the window. The menu borrows it through dosmenu_shell.h; the
 *  tactical renderer borrows it through cnc_game.h. Both draw into the same back
 *  buffer, and each one sets the GL state it needs at the top of its own frame
 *  rather than trusting what the other left behind. That single rule is what makes
 *  the handoff work in both directions; see the note at the top of dosmenu_shell.c
 *  for what specifically goes wrong without it.
 *
 *  The window is created at the TACTICAL size (1280x720 by default). The menu is a
 *  fixed 320x200 DOS plate, so it is presented letterboxed at the largest whole
 *  number scale that fits, which is 3x in a 1280x720 window. Nothing is resampled,
 *  nothing is stretched, and the window never changes size under the player.
 *
 *  --harness N drives the whole thing with no hands: it clicks Start with real SDL
 *  events, plays N engine ticks, walks out, and does it again, writing a PNG at
 *  every transition. That is the proof, and it is in the shipping binary rather
 *  than in a test build, so it cannot rot.
 * ==================================================================================== */

/* The rest of the program is in the oc3d_*.cpp files beside this one: see oc3d_internal.h. */
#include "oc3d_internal.h"
#include "../game/brain_path.h"

using namespace oc3d;

static const char* state_name(AppState s)
{
    switch (s) {
    case APP_MENU: return "MENU";
    case APP_SIDESELECT: return "SIDESELECT";
    case APP_BRIEF: return "BRIEF";
    case APP_GAME: return "GAME";
    case APP_WINLOSE: return "WINLOSE";
    case APP_SCORE: return "SCORE";
    case APP_MAPSEL: return "MAPSEL";
    default: return "DONE";
    }
}

#include "gpu_prime.h"
#include "deck_mod.h"
#include "hdr_present.h"

int main(int argc, char** argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    opencnc3d_prefer_discrete_gpu();
    std::set_terminate(opencnc3d_terminate_handler);
    /* --langget CODE: fetch a language pack (game/lang_mod.h) into this install and exit,
       printing its progress; no window. The way to test a pack without the Settings box. */
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--langget")) return game_lang_fetch_cli(argv[i + 1]);
    /* --userdircarrytest BASE: the per-user folder's carry-over, run inside BASE and
       nowhere else, then exit (userdir_carry_test). Before anything below can ask SDL
       for the real per-user folder. */
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], "--userdircarrytest")) return userdir_carry_test(argv[i + 1]);
#if defined(_WIN32) && defined(OPENCNC3D_DIAGNOSTIC_APP)
    /* Double-click behaves like the normal frontend in its installed data folder.
       Only this entry enables structured diagnostics; the renderer is shared. */
    char* diagnosticBase=SDL_GetBasePath();
    if(diagnosticBase){
        const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,diagnosticBase,-1,NULL,0);
        if(n>0){std::vector<wchar_t> wide((size_t)n);if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,diagnosticBase,-1,wide.data(),n)>0)_wchdir(wide.data());}
        SDL_free(diagnosticBase);
    }
    fprintf(stderr,"OPENCNC3D|diagnostics|1\n"); /* retained, entry-specific artifact marker */
    const int diagnosticStarted=game_diagnostics_begin();
    atexit(game_diagnostics_end);
    if(diagnosticStarted){
        /* Raw game stdout can contain local paths or multiplayer identity. It is
           deliberately excluded from the structured, shareable report. */
        freopen("NUL","w",stdout);freopen("NUL","w",stderr);
    } else if(argc==1&&!fs_background_only()) {
        MessageBoxW(NULL,L"Performance logging could not start. Neither the game Logs folder nor your local OpenCNC3D Logs folder is writable. The game will still run normally.",L"OpenCNC3D Diagnostics",MB_OK|MB_ICONWARNING);
    }
    game_diagnostics_phase(1,0);
#endif

    const bool direct_ra = shell_direct_ra_install(argc, argv);

#if defined(_WIN32) && defined(OPENCNC3D_DIAGNOSTIC_APP)
    /* The dedicated entry owns structured logging above. */
#elif defined(_WIN32)
    /* THE LOG THE READ-ME HAS ALWAYS ASKED FOR, and which nothing wrote until v0.6.0.
     *
     * The Windows READ-ME's troubleshooting section says "Send opencnc3d-log.txt" and lists
     * the lines worth looking at first (GL_RENDERER, GL_MULTITEX, GL_GOT depth,
     * LoadLibrary errors). No such file was ever created, so every Windows bug report
     * arrived with no log -- including the one that prompted this: a player whose game
     * closes the moment a mission starts, on hardware nobody here can reproduce, with
     * nothing to send but a photograph.
     *
     * The Windows executable is linked CONSOLE subsystem on purpose, so the diagnostics
     * do reach a console when the game is started from a command prompt. What they do
     * not survive is the ordinary way people start it: a double-clicked console program
     * gets a console window that disappears with the process, which is why the early
     * reports were photographs. A file beside the executable is the copy that can be
     * attached to a report.
     *
     * ONE FILE, ONE FILE DESCRIPTION. Both C streams have to end up sharing a single
     * open file description, or they share nothing but a name. Opening the same path
     * twice gives two descriptions with two independent write offsets: the "a" stream
     * always writes at end of file while the "w" stream writes forward from zero
     * through its own cursor, which is at or behind that end, so each stderr line
     * lands on top of whatever stdout appended and every stdout diagnostic is eaten.
     * freopen for stderr and then a descriptor alias for stdout gives one description,
     * one offset, and the two halves interleaved in the order they were printed.
     *
     * Failure here is deliberately silent and non-fatal: if the folder is read-only (an
     * unzipped-in-place download can be), the game must still start. Logging is a
     * convenience, never a precondition. The alias is likewise attempted and not
     * insisted on; if it fails, stdout keeps going to the console it already had rather
     * than to a file it would corrupt.
     *
     * Not with --remote: the program that plays the game reads the answers from stdout. */
    bool remote = false;
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--remote")) remote = true;
    if (!remote) {
        /* THE FOLDER BESIDE THE EXECUTABLE IS TRIED FIRST AND IS NO LONGER THE ONLY PLACE.
           A download unzipped into Program Files, or left on a read-only share, cannot be
           written to. The note above accepted that and moved on, and the cost of accepting
           it is paid by the next crash report: the READ-ME asks the player to send
           opencnc3d-log.txt, they cannot find one, and there is nothing to work from. The
           per-user directory the saves already use is always writable, so there is now
           always a log. The path is printed either way, so a player can be told where to
           look instead of being asked to guess. */
        /* AND THE LAST SESSION'S LOG IS KEPT before this one is opened over it: see
           game/log_keep.h. The rotation runs in whichever folder the log then opens in. */
        char logpath[1024];
        const char* logdir = app_log_dir_override();
        g_logKept = 1;
        log_keep_rotate(logdir ? logdir : "", LOG_KEEP_GAME_LOG, LOG_KEEP_GAME_PREVIOUS,
                        LOG_KEEP_CRASH_PREFIX, LOG_KEEP_CRASH_KEEP, &g_logKeep);
        lk_join(logpath, sizeof logpath, logdir ? logdir : "", LOG_KEEP_GAME_LOG);
        FILE* lf = freopen(logpath, "w", stderr);
        if (!lf && !logdir) {
            /* SDL_GetPrefPath does not require SDL_Init, which has not run at this point. */
            char* pref = SDL_GetPrefPath(OPENCNC3D_PREF_ORG, OPENCNC3D_PREF_APP);
            if (pref) {
                log_keep_rotate(pref, LOG_KEEP_GAME_LOG, LOG_KEEP_GAME_PREVIOUS,
                                LOG_KEEP_CRASH_PREFIX, LOG_KEEP_CRASH_KEEP, &g_logKeep);
                snprintf(logpath, sizeof logpath, "%sopencnc3d-log.txt", pref);
                SDL_free(pref);
                lf = freopen(logpath, "w", stderr);
            }
        }
        if (lf) {
            setvbuf(stderr, NULL, _IONBF, 0);   /* a crash must not eat the buffer */
            fflush(stdout);
            if (_dup2(_fileno(stderr), _fileno(stdout)) == 0)
                setvbuf(stdout, NULL, _IONBF, 0);
            fprintf(stderr, "OpenCNC3D %s -- log opened at %s\n", OPENCNC3D_BUILD, logpath);
            app_log_opened();
        } else {
            /* Still not fatal, because logging is a convenience and never a precondition.
               But say so, rather than leaving the absence to be discovered later. */
            fprintf(stdout, "OpenCNC3D %s -- NO LOG: could not write opencnc3d-log.txt beside the "
                            "game or in the per-user folder\n", OPENCNC3D_BUILD);
        }
    }
#else
    /* THE SAME LOG ON A MAC, for the same reason: a game started from Finder (the .app,
       or the launcher it execs) has /dev/null for a standard output and every NET|,
       LOBBY| and GL line vanishes, which is how the first real-network test (5 Sep
       2026) arrived as two screenshots and no lines. Only a /dev/null-like standard
       output is redirected: a terminal keeps its lines, and a pipe or a file (the gate
       suite reads stdout through one) is left exactly alone. Same file as Windows,
       under the per-user folder the saves already use; the path is the first line. */
    {
        struct stat sb;
        const int r = fstat(fileno(stdout), &sb);
        if (r != 0 || (S_ISCHR(sb.st_mode) && !isatty(fileno(stdout)))) {
            const char* logdir = app_log_dir_override();
            char* pref = logdir ? NULL : SDL_GetPrefPath(OPENCNC3D_PREF_ORG, OPENCNC3D_PREF_APP);
            if (pref || logdir) {
                char logpath[1024];
                /* the last session's log is kept first (game/log_keep.h) */
                g_logKept = 1;
                log_keep_rotate(logdir ? logdir : pref, LOG_KEEP_GAME_LOG, LOG_KEEP_GAME_PREVIOUS,
                                LOG_KEEP_CRASH_PREFIX, LOG_KEEP_CRASH_KEEP, &g_logKeep);
                lk_join(logpath, sizeof logpath, logdir ? logdir : pref, LOG_KEEP_GAME_LOG);
                if (pref) SDL_free(pref);
                FILE* lf = freopen(logpath, "w", stderr);
                if (lf) {
                    setvbuf(stderr, NULL, _IONBF, 0);
                    fflush(stdout);
                    if (dup2(fileno(stderr), fileno(stdout)) >= 0)
                        setvbuf(stdout, NULL, _IONBF, 0);
                    fprintf(stderr, "OpenCNC3D %s -- log opened at %s\n", OPENCNC3D_BUILD, logpath);
                    app_log_opened();
                }
            }
        }
    }
#endif

    /* Background probes read settings but do not migrate or arm implicit saves.
       Explicit --visualscfg/--gfxsave and gfxsave actions remain opt-ins. */
    if (!fs_background_only()) {
        const int carried = settings_carry_over();
        if (carried) printf("APP|settings|copied=%d\n", carried);
    }

    DMS_Config mcfg;
    memset(&mcfg, 0, sizeof mcfg);
    mcfg.pack = "dosmenu.pack";
    /* THE BUILD NUMBER GOES ON THE MENU, in the corner the 1995 engine already used for
       it: menus.cpp:814-820 prints its version bottom right of the dialog in 6 point
       green with a full shadow, and dm_draw_version reproduces that exactly. So this is
       the console's own plate carrying our number rather than a label stuck on top.
       it is there so anyone can always tell which build they are running, which means a
       build made from anything other than the released commit must SAY so: OPENCNC3D_BUILD
       is "v0.5.1" for a release and "v0.5.1+3a1f2c-dirty" for anything else. */
    mcfg.version = "OpenCNC3D " OPENCNC3D_BUILD;
    /* init.cpp:1054 starts THEME_MAP1 before Select_Game, so the menu has music from
       the moment it appears. A theme BASE NAME, not a path: MAP1 lives in TRANSIT.MIX
       rather than SCORES.MIX and the bank is the thing that knows that. */
    mcfg.music = "MAP1";
    /* The movies play because they are there, not because a flag asked for them:
       init.cpp:796 plays the Westwood logo before Main_Menu and init.cpp:1199 plays
       the intro from inside it, with no option involved. --logo/--intro override the
       paths and --no-logo turns the first one off for anyone who has seen it enough
       times. A missing file is not an error: mov_play says so on stderr and the flow
       carries on, so a build with no movies folder still boots to the menu.
       The movies are an optional download, so "no movies folder" is an ordinary install.
       intro_file is the movie the Intro & Sneak Peek button would play in this folder.
       The automated runs below set mcfg.intro to NULL so that nothing plays, which says
       nothing about the folder, so whether the button is live is decided from
       intro_file after the flags are read (mcfg.intro_missing). */
    mcfg.logo = "dosdata/movies/LOGO.VQA";
    mcfg.intro = "dosdata/movies/INTRO2.VQA";
    const char* intro_file = mcfg.intro;
    if (direct_ra) shell_select_ra(mcfg, intro_file);

    /* The shell's own flags are stripped out; everything else is handed to the game
       verbatim, so every existing command line still means what it meant. */
    static char* gargv[256];
    int gargc = 0;
    gargv[gargc++] = argv[0];
    for (int i = 1; i < argc && gargc < 250; i++) {
        if (!strcmp(argv[i], "--menupack") && i + 1 < argc)      mcfg.pack = argv[++i];
        else if (!strcmp(argv[i], "--music") && i + 1 < argc)    mcfg.music = argv[++i];
        else if (!strcmp(argv[i], "--logo") && i + 1 < argc)     mcfg.logo = argv[++i];
        else if (!strcmp(argv[i], "--intro") && i + 1 < argc)    intro_file = mcfg.intro = argv[++i];
        else if (!strcmp(argv[i], "--no-logo"))                  mcfg.logo = NULL;
        else if (!strcmp(argv[i], "--no-movies"))                intro_file = mcfg.logo = mcfg.intro = NULL;
        else if (!strcmp(argv[i], "--skirmishcfg") && i + 1 < argc) g_skirmishCfg = argv[++i];
        else if (!strcmp(argv[i], "--controlscfg") && i + 1 < argc) g_controlsCfg = argv[++i];
        else if (!strcmp(argv[i], "--harness") && i + 1 < argc)  g_harnessTicks = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--harnesswin") && i + 1 < argc) g_harnessWin = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--raside") && i + 1 < argc) {
            const char* side = argv[++i];
            g_raHarnessSide = (!strcmp(side, "soviet") || !strcmp(side, "1")) ? 1 : 0;
        }
        /* --rascen SCU07EA: the Red Alert harness boots this scenario by name instead of
           the side's first mission, so any mission or multiplayer map's 3D scene can be
           checked headless. The side select still runs (pick it with --raside). */
        else if (!strcmp(argv[i], "--rascen") && i + 1 < argc) {
            snprintf(g_raScen, sizeof g_raScen, "%s", argv[++i]);
        }
        else if (!strcmp(argv[i], "--raskirmish") && i + 1 < argc) {
            snprintf(g_raSkirmishScen, sizeof g_raSkirmishScen, "%s", argv[++i]);
        }
        else if (!strcmp(argv[i], "--rarounds") && i + 1 < argc) {
            g_raSkirmishRounds = atoi(argv[++i]);
        }
        else if (!strcmp(argv[i], "--hidden"))                   g_hiddenWin = 1;
        else if (!strcmp(argv[i], "--remote"))                   g_remotePlay = 1;
        /* Handled HERE and not forwarded, because this is the file that creates the
           window. The standalone cnc_eyes takes the same flag through its own parser. */
        else if (!strcmp(argv[i], "--fullscreen"))               fs_start_fullscreen = 1;
        /* CLASSIC: the picture this project shipped before the chain existed.
           Handled here and NOT forwarded, because whether a run starts enhanced is
           the shell's decision and the library's default has to stay classic. */
        else if (!strcmp(argv[i], "--classic"))                  g_wantClassic = 1;
        else if (!strcmp(argv[i], "--module") && i + 1 < argc) {
            const char* module = argv[++i];
            if (!strcmp(module, "ra3d")) {
                shell_select_ra(mcfg, intro_file);
            } else {
                fprintf(stderr, "unknown module: %s\n", module);
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--flowrounds") && i + 1 < argc) {
            g_flowRounds = atoi(argv[++i]);
            if (g_flowRounds < 1) g_flowRounds = 1;
        }
        else if (!strcmp(argv[i], "--raflowstart") && i + 1 < argc) {
            g_raFlowStart = atoi(argv[++i]);
            if (g_raFlowStart < 1 || g_raFlowStart > 14) {
                fprintf(stderr, "--raflowstart needs a Red Alert mission number 1..14\n");
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--raflowrealwin") || !strcmp(argv[i], "--flowrealwin")) {
            g_raFlowRealWin = 1;
        }
        else if (!strcmp(argv[i], "--flowstart") && i + 1 < argc) {
            const char* fs = argv[++i];
            g_tdFlowStart = atoi(fs);
            while (*fs >= '0' && *fs <= '9') fs++;
            g_tdFlowVar = *fs ? (char)toupper((unsigned char)*fs) : 'A';
            if (g_tdFlowStart < 1 || g_tdFlowStart > 15 || g_tdFlowVar < 'A' || g_tdFlowVar > 'C'
                || fs[*fs ? 1 : 0]) {
                fprintf(stderr, "--flowstart needs a Tiberian Dawn mission number 1..15, "
                                "optionally with its variant A..C (4B)\n");
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--flowtarget") && i + 1 < argc) {
            camp_autopilot_target = atoi(argv[++i]);
            if (camp_autopilot_target < 1 || camp_autopilot_target > 4) {
                fprintf(stderr, "--flowtarget needs a Nod ending target 1..4\n");
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--flowside") && i + 1 < argc) {
            const char* w = argv[++i];
            camp_autopilot_side = (!strcmp(w, "nod") || !strcmp(w, "NOD") ||
                                   !strcmp(w, "soviet") || !strcmp(w, "SOVIET")
                                   || !strcmp(w, "1")) ? 1 : 0;
        }
        else if (!strcmp(argv[i], "--flowtest") && i + 1 < argc) {
            /* THESE FIVE BELONG TO --flowtest AND A NEW ARM MUST NOT STEAL THEM. Read the
               same warning on --lobbyplay below: it is written there because somebody
               split that arm, and this one was split the same way by a
               `} else if (--matchshot)` inserted after the line above. Everything under
               it moved into the new arm, so --flowtest stopped setting camp_autopilot,
               the campaign flow sat at the side select waiting for a hand that never
               came, and G14 hung for its full five minute watchdog. Add an arm AFTER the
               closing brace of this one. */
            g_flowTest = atoi(argv[++i]);
            g_hiddenWin = 1;
            g_movieBound = 24;
            camp_autopilot = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        }
        /* --matchshot: draw the end-of-match debrief from a made-up table and photograph
           it. Hidden and on autopilot for the same reasons --flowtest is: nobody is
           watching and nobody is going to press anything. */
        else if (!strcmp(argv[i], "--matchshot")) {
            g_matchShot = 1;
            g_hiddenWin = 1;
            g_movieBound = 24;
            camp_autopilot = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        }
        /* --visualsshot FILE: open the MENU's Visuals screen at boot, draw one frame
           into FILE, and quit. The menu had no headless entry point of any kind before
           this, which is the reason its Visuals button could be born broken and stay
           broken with a green suite: G42 drives the PAUSE route and cannot fail on it.
           Gate G57 uses this. Implies --hidden and no movies, like --flowtest. */
        /* --visualsfirst: open the menu's Visuals screen ONCE at boot and then carry on
           normally. It exists to reproduce, in a gate, the exact sequence that lost
           the 3D cursors: touch that screen at menu time, then play a
           mission. Unlike --visualsshot it does not shoot and does not exit. G59. */
        else if (!strcmp(argv[i], "--visualsfirst"))             g_visualsFirst = 1;
        else if (!strcmp(argv[i], "--lobbyplay") && i + 1 < argc) {
            g_lobbyPlay = atoi(argv[++i]);
            if (g_lobbyPlay < 1) g_lobbyPlay = 1;
            /* THESE FIVE BELONG TO --lobbyplay AND A NEW ARM MUST NOT STEAL THEM. On
               5 Sep 2026 a `} else if (--mpplay)` was inserted after the two lines above,
               which left the rest of this arm inside the NEW one: --lobbyplay stopped
               hiding its window, stopped skipping the movies, and -- the part that
               mattered -- stopped installing its probe script, so it drove nothing and sat
               in the lobby waiting for a hand that never came. G87 went red and stayed red
               through two commits. If you add an arm here, add it AFTER the closing brace
               of this one and read what you are splitting. */
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
            memset(&g_lobbyProbe, 0, sizeof g_lobbyProbe);
            g_lobbyProbe.script = LOBBY_SCRIPT;
            g_lobbyProbe.steps = (int)(sizeof LOBBY_SCRIPT / sizeof LOBBY_SCRIPT[0]);
        } else if ((!strcmp(argv[i], "--mphost") || !strcmp(argv[i], "--mpjoin"))
                   && i + 1 < argc) {
            const int host = !strcmp(argv[i], "--mphost");
            const int t = atoi(argv[++i]);
            if (host) g_mpHost = t < 1 ? 1 : t; else g_mpJoin = t < 1 ? 1 : t;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--mpmap") && i + 1 < argc) {
            g_mpMap = argv[++i];
        } else if (!strcmp(argv[i], "--mpbots") && i + 1 < argc) {
            g_mpBots = atoi(argv[++i]);
        } else if (!strcmp(argv[i], "--mpmyseat") && i + 1 < argc) {
            const char* v = argv[++i];
            g_mpMyHouse = atoi(v);
            const char* c = strchr(v, ',');
            g_mpMyColour = c ? atoi(c + 1) : -1;
        } else if (!strcmp(argv[i], "--mprelay") && i + 1 < argc) {
            /* HOST or HOST:PORT, split here because every other address this program
               takes on the command line is written that way. */
            static char relaybuf[128];
            const char* a = argv[++i];
            const char* c = strrchr(a, ':');
            if (c && c[1]) {
                size_t n = (size_t)(c - a);
                if (n > sizeof relaybuf - 1) n = sizeof relaybuf - 1;
                memcpy(relaybuf, a, n);
                relaybuf[n] = '\0';
                g_mpRelayPort = (unsigned short)atoi(c + 1);
            } else {
                snprintf(relaybuf, sizeof relaybuf, "%s", a);
            }
            g_mpRelay = relaybuf;
        } else if (!strcmp(argv[i], "--mplist") && i + 1 < argc) {
            /* WHERE THE PUBLIC GAME LIST LIVES. There is a built-in address; this points
               the game at another one, which is how it is developed and gated against a
               stand-in with no service to stand up. A plain-HTTP address is refused
               unless it is this machine, because a direct row carries a host's own
               address and that goes where they were told and nowhere else. */
            if (!mb_set_url(argv[++i])) {
                fprintf(stderr, "MPLIST|FAIL|refused '%s': the game list must be https, "
                                "or on this machine\n", argv[i]);
                return 2;
            }
        } else if (!strcmp(argv[i], "--mpfromlist")) {
            g_mpFromList = 1;
        } else if (!strcmp(argv[i], "--mpscreenstart")) {
            g_mpScreenStart = 1;
        } else if (!strcmp(argv[i], "--mppublic")) {
            g_mpPublic = 1;
        } else if (!strcmp(argv[i], "--mpclickhost")) {
            g_mpClickHost = 1;
        } else if (!strcmp(argv[i], "--mproom") && i + 1 < argc) {
            g_mpRoom = argv[++i];
        } else if (!strcmp(argv[i], "--mppass") && i + 1 < argc) {
            g_mpPass = argv[++i];
        } else if (!strcmp(argv[i], "--mpwait") && i + 1 < argc) {
            g_mpWaitMs = atoi(argv[++i]) * 1000;
            if (g_mpWaitMs < 30000) g_mpWaitMs = 30000;
        } else if (!strcmp(argv[i], "--mpname") && i + 1 < argc) {
            g_mpName = argv[++i];
        } else if (!strcmp(argv[i], "--mpplay") && i + 1 < argc) {
            g_mpPlay = atoi(argv[++i]);
            if (g_mpPlay < 1) g_mpPlay = 1;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
            memset(&g_lobbyProbe, 0, sizeof g_lobbyProbe);
            g_lobbyProbe.script = LOBBY_SCRIPT;
            g_lobbyProbe.steps = (int)(sizeof LOBBY_SCRIPT / sizeof LOBBY_SCRIPT[0]);
        }
        else if (!strcmp(argv[i], "--lobbyhost") && i + 1 < argc) {
            /* SECONDS on the command line, milliseconds in here, and a floor of one
               second so a typo cannot open a room that is shut before the joiner's
               first packet arrives and then blame the joiner for it. */
            g_lobbyHostMs = atoi(argv[++i]) * 1000;
            if (g_lobbyHostMs < 1000) g_lobbyHostMs = 1000;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--lobbyjoin") && i + 1 < argc) {
            g_lobbyJoinMs = atoi(argv[++i]) * 1000;
            if (g_lobbyJoinMs < 1000) g_lobbyJoinMs = 1000;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        }
        else if (!strcmp(argv[i], "--lobbyshot") && i + 1 < argc) {
            g_lobbyShot = argv[++i];
        }
        else if (!strcmp(argv[i], "--specopsshot") && i + 1 < argc) {
            g_specopsShot = argv[++i];
        }
        else if (!strcmp(argv[i], "--harnessscen") && i + 1 < argc) {
            g_harnessScen = argv[++i];
        }
        else if (!strcmp(argv[i], "--importmap-catalog")) g_importCatalog = 1;
        else if (!strcmp(argv[i], "--importmap") && i + 1 < argc) {
            g_importMap = argv[++i];
        }
        else if (!strcmp(argv[i], "--importmap-ui") && i + 1 < argc) {
            g_importUi = argv[++i]; g_hiddenWin = 1;
            mcfg.logo = NULL; mcfg.intro = NULL;
        }
        else if (!strcmp(argv[i], "--importmap-shotdir") && i + 1 < argc) g_importShots = argv[++i];
        else if (!strcmp(argv[i], "--importmap-td-dir") && i + 1 < argc) g_importTdDir = argv[++i];
        else if (!strcmp(argv[i], "--importmap-ra-dir") && i + 1 < argc) g_importRaDir = argv[++i];
        else if (!strcmp(argv[i], "--harnessusermap") && i + 1 < argc) {
            g_harnessUserMap = argv[++i];
        }
        else if (!strcmp(argv[i], "--harnessload")) {
            g_harnessLoad = 1;
        } else if (!strcmp(argv[i], "--mpaddr")) {
            /* ITS OWN ARM, closed before the next `else if`. Twice now a new flag has been
               written INSIDE a neighbour's arm and quietly stolen its behaviour; the cost
               both times was a gate that hung for its whole watchdog. */
            g_mpAddrTest = 1;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--mpshot") && i + 1 < argc) {
            g_mpShot = argv[++i];
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--mpclick")) {
            /* ITS OWN ARM. See the note on --mpaddr above about what writing a new flag
               inside a neighbour's arm has cost twice. */
            g_mpClickTest = 1;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--mpsort")) {
            /* Its own arm, for the same reason. */
            g_mpSortTest = 1;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--mpsortclick")) {
            g_mpSortClick = 1;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--mpprefs") && i + 1 < argc) {
            g_mpPrefsPath = argv[++i];
        } else if (!strcmp(argv[i], "--mpprefsread") && i + 1 < argc) {
            g_mpPrefsRead = argv[++i];
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--mpping")) {
            g_mpPing = 1;
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        } else if (!strcmp(argv[i], "--mppingdirect") && i + 1 < argc) {
            g_mpPingDirectLog = argv[++i];
        } else if (!strcmp(argv[i], "--mppingrelayed") && i + 1 < argc) {
            g_mpPingRelayedLog = argv[++i];
        } else if (!strcmp(argv[i], "--mppingshot") && i + 1 < argc) {
            g_mpPingShot = argv[++i];
        }
        else if (!strcmp(argv[i], "--loadmenushot") && i + 1 < argc) {
            g_loadMenuShot = argv[++i];
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        }
        else if (!strcmp(argv[i], "--bootfailshot") && i + 1 < argc) {
            g_bootFailShot = argv[++i];
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        }
        else if (!strcmp(argv[i], "--visualsshot") && i + 1 < argc) {
            g_visualsShot = argv[++i];
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        }
        else if (!strcmp(argv[i], "--crashnoticeshot") && i + 1 < argc)
            g_crashNoticeShot = argv[++i];
        else if (!strcmp(argv[i], "--menushot") && i + 1 < argc) {
            g_menuShot = argv[++i];
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        }
        else if (!strcmp(argv[i], "--menubench") && i + 1 < argc) {
            g_menuBench = atof(argv[++i]);
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.intro = NULL;
        }
        else if (!strcmp(argv[i], "--menubenchdir") && i + 1 < argc) g_menuBenchDir = argv[++i];
        else if (!strcmp(argv[i], "--introshot") && i + 1 < argc) {
            g_introShot = argv[++i];
            g_hiddenWin = 1;
            mcfg.logo = NULL;
            mcfg.movie_shotdir = g_introShot;
            mcfg.movie_stop_after = 21;
        }
        else if (!strcmp(argv[i], "--famefile") && i + 1 < argc) camp_fame_file = argv[++i];
        else if (!strcmp(argv[i], "--rounds") && i + 1 < argc)   g_harnessRounds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shotdir") && i + 1 < argc)  g_shotDir = argv[++i];
        else gargv[gargc++] = argv[i];
    }
    /* INTRO & SNEAK PEEK IS LIVE ONLY WHEN ITS MOVIE IS IN THE FOLDER (see intro_file
       above). --no-movies counts as absent: the player asked for none. */
    {
        FILE* probe = intro_file ? fopen(intro_file, "rb") : NULL;
        mcfg.intro_missing = probe ? 0 : 1;
        if (probe) fclose(probe);
    }

    if (g_importMap) {
        DMS_MapImportInfo info;
        return import_run(g_importMap, &info, NULL, NULL) ? 0 : 1;
    }

    /* --harness N means "N engine ticks per visit", so it IS --playticks N. Said
       once here rather than asking the caller to keep two numbers in step. */
    char tickbuf[32];
    if (g_harnessTicks > 0 && gargc < 250) {
        snprintf(tickbuf, sizeof tickbuf, "%d", g_harnessTicks);
        gargv[gargc++] = (char*)"--playticks";
        gargv[gargc++] = tickbuf;
    }
    /* --lobbyplay N carries its own tick count the same way, and deliberately does NOT
       go through g_harnessTicks: that flag means "drive the menu through Special Ops
       into the Test Map and measure the handoff", which is a different route through
       this file. */
    else if ((g_mpHost > 0 || g_mpJoin > 0) && gargc < 250) {
        snprintf(tickbuf, sizeof tickbuf, "%d", g_mpHost > 0 ? g_mpHost : g_mpJoin);
        gargv[gargc++] = (char*)"--playticks";
        gargv[gargc++] = tickbuf;
    }
    else if (g_lobbyPlay > 0 && gargc < 250) {
        snprintf(tickbuf, sizeof tickbuf, "%d", g_lobbyPlay);
        gargv[gargc++] = (char*)"--playticks";
        gargv[gargc++] = tickbuf;
    }

    GameOpts opt;
    memset(&opt, 0, sizeof opt);
    /* Red Alert's own F5 defaults, before the arg pass gives the dials their values. */
    if (g_ra3dPreview) game_use_red_alert_dials();
    if (game_parse_args(gargc, gargv, &opt))
        return 2;
    const char* fx_cfg = g_ra3dPreview ? "ra3d-fx.cfg" : "opencnc3d-fx.cfg";
    if (g_ra3dPreview) {
        if (opt.dosdata && !strcmp(opt.dosdata, "dosdata"))
            opt.dosdata = "ra3d/audio";
        /* Menu-time dialogs open before game_boot chooses the mission theater.
           Start them with Red Alert's own art instead of TD's sidebar pack. */
        if (opt.dospack && !strcmp(opt.dospack, "dossidebar.pack"))
            opt.dospack = "ra3d/sidebar-snow.pack";
        game_set_n64_unavailable(1);
    }

    if (g_importCatalog) {
        if (g_ra3dPreview) { ra_usermaps_scan(); ra_lobby_scan(); }
        else { usermaps_scan(base_dir(opt.dir)); skirmish_scan(base_dir(opt.dir)); }
        int bad = 0;
        for (size_t i = g_skirmishUserFrom; i < g_skirmish.size(); ++i) {
            const unsigned fingerprint = mp_scen_hash(lobby_mission_dir(base_dir(opt.dir)), g_skirmish[i].scen.c_str());
            printf("MAPIMPORT|catalog|%s|multiplayer|hash=%08x\n", g_skirmish[i].scen.c_str(), fingerprint);
            if (!fingerprint) ++bad;
        }
        printf("MAPIMPORT|catalog|%s|single=%zu|multi=%zu|errors=%d\n",
               g_ra3dPreview ? "ra3d" : "dawn3d", g_usermaps.size(),
               g_skirmish.size() - g_skirmishUserFrom, bad);
        return bad ? 1 : 0;
    }

    /* Before anything can host or join. See mp_install_map_hasher. */
    mp_install_map_hasher(lobby_mission_dir(base_dir(opt.dir)));

    /* AND DO NOT BECOME THE ACTIVE APPLICATION. A hidden window is not enough on macOS:
       SDL gives the process the Regular activation policy, so it takes the menu bar and
       the keyboard focus the moment it starts. Must be set BEFORE SDL_Init. */
    if (shell_automated() || fs_background_only()) {
        SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }

    /* WHERE SAVES LIVE. The same per-user directory the hall of fame already uses, so a
       player's two kinds of persistent state sit together and neither lands in whatever
       folder the game happened to be launched from. A NULL from SDL degrades to "no
       persistence" rather than guessing, exactly as camp_fame_path does. --savedir, parsed
       by the renderer's own arg pass, overrides it and is what a gate uses. */
    /* RED ALERT'S SAVES ARE ITS OWN. Its mission names are Tiberian Dawn's (both have an
       SCG01EA), and one game's payload in the other's engine is the wrong world, so the
       module keeps its slots in a ra3d/ folder inside the per-user one and every record it
       writes says which game wrote it (game/dossave.h). Tiberian Dawn's saves stay
       exactly where they always were. */
    if (g_ra3dPreview)
        ds_set_game(DS_GAME_RA);
    if (!ds_get_dir()[0]) {
        char* pref = SDL_GetPrefPath(OPENCNC3D_PREF_ORG, OPENCNC3D_PREF_APP);
        if (pref) {
            /* Before anything reads the index or the hall of fame: see
               userdir_carry_over. Only here, where the saves are the per-user ones; a
               --savedir run is pointed somewhere else on purpose. It runs before the
               choice of game below and carries BOTH games' files, so whichever game a
               player starts first finds the other's saves already there too. */
            char carriedFrom[1200];
            const int carried = userdir_carry_over(pref, carriedFrom, sizeof carriedFrom);
            printf("APP|userdir|copied=%d|from=%s\n", carried, carriedFrom);
            if (g_ra3dPreview) {
                char radir[1024];
                snprintf(radir, sizeof radir, "%sra3d", pref);
                carry_mkdir(radir);
                snprintf(radir, sizeof radir, "%sra3d/", pref);
                const int moved = ra_saves_carry_over(pref, radir);
                if (moved) printf("APP|userdir|ra-saves-copied=%d\n", moved);
                ds_set_dir(radir);
            } else {
                ds_set_dir(pref);
            }
            SDL_free(pref);
        } else {
            fprintf(stderr, "saves: SDL_GetPrefPath gave nothing; this session cannot "
                            "save or load.\n");
        }
    }
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);

    /* Hidden for EVERY automated run, for the reason cnc_eyes hides its own: a window
       nobody is looking at should not steal focus from whoever is working. This used to
       name --harness alone, which left the campaign-flow, movie and lobby gates opening
       real windows. See shell_automated. */
    Uint32 flags = SDL_WINDOW_OPENGL;
    /* THE DISPLAY MODE THE PLAYER CHOSE, read off the preset before the window exists
      : windowed with a size, borderless at the desktop's size, or a true
       fullscreen mode. --fullscreen still decides when there is no preset yet. An
       automated run keeps its hidden window and takes no mode at all: a hidden window is
       never given the display's size, and a fullscreen one would measure the wrong thing. */
    int dispMode = FS_MODE_BORDERLESS, dispW = 0, dispH = 0;
    /* Both modules use the current OpenCNC3D presentation, including display size. */
    const char* display_cfg = fx_cfg;
    int displayShared = 0;   /* Red Alert's window from Tiberian Dawn's file */
    if (g_ra3dPreview) {
        FILE* shared = fopen("opencnc3d-fx.cfg", "r");
        if (shared) { fclose(shared); display_cfg = "opencnc3d-fx.cfg"; displayShared = 1; }
    }
    const int havePreset = game_display_wanted(display_cfg, &dispMode, &dispW, &dispH);
    /* A Deck in Gaming Mode has no desktop to be a window on: it fills all 800 lines. */
    if (!havePreset && !fs_start_fullscreen && !deck_running()) dispMode = FS_MODE_WINDOWED;
    /* A WINDOWED SIZE IS RESOLVED AND CLAMPED BEFORE THE WINDOW IS BORN, on display 0,
       which is where a centred window is born. A preset's 0x0 under WINDOWED is the
       Resolution list's Desktop entry and means the desktop's usable room; a saved size
       larger than that room (a mode the driver lists above the panel, or a size chosen
       on another display) is shrunk to it, and says so. Done in every run, hidden ones
       included, so the clamp can be read from an automated run; only the hidden window
       itself keeps its default size. */
    if (havePreset && dispMode == FS_MODE_WINDOWED) {
        if (dispW <= 0 || dispH <= 0)
            fs_usable_size(0, &dispW, &dispH);
        if (dispW > 0 && dispH > 0)
            fs_clamp_windowed(0, &dispW, &dispH);
    }
    if (shell_automated() || fs_background_only() || g_remotePlay) {
        flags |= SDL_WINDOW_HIDDEN;
    } else {
        flags |= fs_initial_flags(dispMode);
        if (dispMode == FS_MODE_WINDOWED && dispW > 0 && dispH > 0) { opt.w = dispW; opt.h = dispH; }
    }
    /* THE DISPLAY'S REAL RESOLUTION, from the hidpi dial (off unless the player turned it
       on): two pixels a point on a Retina panel instead of a half-resolution picture the
       system magnifies. The game and the menus already convert the pointer from points to
       pixels, and the HUD keeps its physical size. Read from the same file as the display
       mode, so for Red Alert it is Tiberian Dawn's whenever that exists: one setting for
       both games. A player's run only, like the display mode above: an automated run keeps
       the 1:1 window its pictures were measured on. What the dial asked for is worked out
       and printed in every run all the same, so a hidden run can show the decision. */
    {
        const char* hidpiFrom = "";
        const int hidpiWanted = game_hidpi_wanted(display_cfg, displayShared, &hidpiFrom);
        const int hidpiApplied = hidpiWanted && !shell_automated() && !fs_background_only();
        if (hidpiApplied) flags |= SDL_WINDOW_ALLOW_HIGHDPI;
        fprintf(stderr, "DISPLAY|hidpi|wanted=%d|applied=%d|from=%s\n",
                hidpiWanted, hidpiApplied, hidpiFrom);
    }
#if defined(OPENCNC3D_DIAGNOSTIC_APP)
    const char* appWindowTitle="OpenCNC3D Diagnostics";
#else
    const char* appWindowTitle="OpenCNC3D";
#endif
    SDL_Window* win = SDL_CreateWindow(appWindowTitle, SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, opt.w, opt.h, flags);
    if (!win) { fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError()); return 1; }
    fs_set_change_handler(win, game_display_changed);
    /* Exclusive fullscreen begins only after the preferred display mode is installed.
       The constructor size must not become the mode used for Desktop. */
    if (!shell_automated() && !fs_background_only() && dispMode == FS_MODE_FULLSCREEN)
        fs_apply_mode(win, dispMode, dispW, dispH);
    /* A WINDOWED WINDOW IS BORN INSIDE THE USABLE ROOM, frame and all. Centred by SDL it
       is centred on the whole display, and a window as tall as the room then hides its
       last rows behind the task bar or the Dock, which is where the map scrolls south. */
    if (!shell_automated() && !fs_background_only() && !g_remotePlay && dispMode == FS_MODE_WINDOWED)
        fs_place_windowed(win, opt.w, opt.h);
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {game_diagnostics_phase(9,1); fprintf(stderr, "SDL_GL_CreateContext: %s\n", SDL_GetError()); return 1; }
    game_diagnostics_graphics();
    SDL_GL_MakeCurrent(win, ctx);
    if (g_remotePlay && !remote_play_start(win)) return 1;
    fprintf(stderr, "GL_VERSION  = %s\nGL_RENDERER = %s\n",
            glGetString(GL_VERSION), glGetString(GL_RENDERER));
    if (!shell_automated() && !fs_background_only()) game_hdr_setup(deck_running());

    /* THE GAME STARTS ENHANCED. Not the library and not the gates: see the note over
       game_visuals_default_enhanced in cnc_game.h. --classic opts out, and the Visuals
       screen in either menu switches it live. */
    if (g_ra3dPreview)
        /* Red Alert: Classic or Enhanced, Enhanced on C&C's own F5 values (opencnc3d-fx.cfg
           in the game folder, when C&C has saved one); an automated run starts Classic */
        game_visuals_default_ra(fx_cfg, "opencnc3d-fx.cfg", shell_automated());
    else if (!g_wantClassic)
        game_visuals_default_enhanced(fx_cfg);
    /* Keep the dialog's display dial in step with the window we created. With no preset
       startup remains windowed; the compiled visual default is borderless. This only
       sets the live dial and never creates a settings file just for launching. */
    if (!shell_automated() && !fs_background_only()) {
        const int actualMode = fs_window_mode(win);
        int actualW = dispW, actualH = dispH;
        if (actualMode == FS_MODE_WINDOWED) SDL_GetWindowSize(win, &actualW, &actualH);
        game_display_started(actualMode, actualW, actualH);
    }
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

    /* SOUND, for the whole program: one bank, one mixer, one device, created before
       the menu and destroyed after it. The menu, the movies and the tactical view all
       push into this and none of them opens a device of its own.
       Under --harness there is no device: the harness runs in CI and on machines with
       no sound card, and it must measure pixels, not speakers. --audiowav still works
       there, because that path renders the mix to a file instead. */
    AudioBootOpts ab;
    memset(&ab, 0, sizeof ab);
    ab.dosdata = opt.dosdata;
    ab.wav = opt.audiowav;
    ab.music_vol255 = opt.musicvol;
    ab.sound_vol255 = opt.soundvol;
    /* EVERY AUTOMATED ENTRY POINT IS SILENT, not just the two that were listed here.
       The rule is the project owner's, 26 Aug 2026, and this is the second time it has been asked
       for: "every time you launch the eyes to test something, music still blasts
       through the speakers. We already agreed that shouldnt happen on tests."
       --harness and --flowtest were covered; --lobbyshot, --lobbyplay and
       --visualsshot were not, and all three are hidden, scripted, gate-driven runs
       that opened a real device and played the menu theme at whoever was sitting
       there. A full gate suite opened four of them.

       --audiowav still wins, because that path renders the mix to a FILE rather than
       to a device and is how the audio gates measure anything at all.

       IF YOU ADD ANOTHER AUTOMATED ENTRY POINT, ADD IT HERE. The renderer's own rule
       (cnc_eyes.cpp: --script, --shot and --picktest are silent) is the same idea;
       the operator should never have to ask for this a third time. */
    const int automated = shell_automated();
    dms_skirmish_remember(g_skirmishCfg ? g_skirmishCfg
        : (!automated && !fs_background_only())
            ? (g_ra3dPreview ? "ra3d-skirmish.cfg" : "opencnc3d-skirmish.cfg") : NULL);
    ab.silent = opt.nosound || (automated && !opt.audiowav);
    CncAudio* au = audio_boot(&ab);
    mcfg.au = au;
    game_set_audio(au);
    /* WHICH MOVIES AND MUSIC THIS FOLDER HAS, in one line. Both are optional downloads,
       and file presence is the only switch: nothing reads a setting, a missing movie is
       skipped and a missing score is silence. movies= counts the .VQA files the game
       looks in; music= counts the themes in the score table whose file the audio bank
       has, out of the table's size. */
    {
        const char* mdir = g_ra3dPreview ? "ra3d/movies" : "dosdata/movies";
        int nmov = 0, nhave = 0;
        if (DIR* d = opendir(mdir)) {
            while (struct dirent* e = readdir(d)) {
                const size_t n = strlen(e->d_name);
                if (n > 4 && !strcasecmp(e->d_name + n - 4, ".VQA"))
                    nmov++;
            }
            closedir(d);
        }
        const int ntheme = cnc_music_theme_count(au);
        SndBank* bank = au ? cnc_audio_bank(au) : NULL;
        for (int i = 0; bank && i < ntheme; i++) {
            const ThemeEntry* t = cnc_music_theme(au, i);
            char nm[48];
            if (!t || !t->name) continue;
            snprintf(nm, sizeof nm, "%s.AUD", t->name);
            if (bank_has(bank, nm)) { nhave++; continue; }
            snprintf(nm, sizeof nm, "%s.VAR", t->name);
            if (bank_has(bank, nm)) nhave++;
        }
        printf("MEDIA|movies=%d|music=%d/%d\n", nmov, nhave, ntheme);
        fflush(stdout);
    }
    /* And the movie player, for Restate's Video button. */
    g_lentPlayer.win = win;
    g_lentPlayer.au = au;
    game_set_movie_player(shell_play_movie, NULL);

    /* THE PLAYER'S GAME CONTROLS COME BACK, and only for a player. Speed, scroll rate and
       the three volumes are read from the working folder here and rewritten when the
       pause dialog closes on a change; game_controls_remember in cnc_game.h has the
       account of why this is a call and not a default.

       `automated` is reused rather than restated because it already names every entry
       point a gate drives, and a remembered SPEED is the engine's tick rate: no gate may
       inherit one from a file somebody left in the run folder. It sits after
       game_set_audio because restoring the volumes pushes them at the mixer.
       A bare background player probe still reads these settings; the restore
       routine keeps its save path empty so no implicit write can follow. */
    if (g_controlsCfg) game_controls_remember(g_controlsCfg);
    else if (!automated) {
        const char* controls = g_ra3dPreview ? "ra3d-controls.cfg" : "opencnc3d-controls.cfg";
        if (fs_background_only()) game_controls_load_readonly(controls);
        else game_controls_remember(controls);
    }
    /* AND THE PLAYER'S PRESET IS WRITTEN BACK FROM THE PAUSE MENU TOO. Until this call
       existed, only the main menu's Visuals screen and the F5 panel ever wrote
       opencnc3d-fx.cfg, so a Swapped Mouse Buttons set from the in-mission pause dialog was
       lost on quit. It sits AFTER game_visuals_default_enhanced has loaded that file. */
    if (!automated && !fs_background_only())
        game_visuals_remember(fx_cfg);

    /* --visualsshot: the menu's Visuals screen, one frame, then out. Placed here on
       purpose -- after the GL context and the audio boot, but BEFORE the menu shell
       opens -- because the screen under test needs a context and nothing else. It
       reports the preset file's state on the way out, which is the half a picture
       cannot show: closing this screen without moving a dial must write nothing. */
    if (g_visualsFirst && !g_visualsShot) {
        /* Open it, close it, keep going. The point is the SIDE EFFECT on everything that
           runs afterwards, not anything about the screen itself. */
        game_visuals_open(win, opt.dospack, "");   /* one frame, no file, then close */
        fprintf(stderr, "visuals: opened and closed at menu time (--visualsfirst)\n");
    }
    if (g_loadMenuShot) {
        const int sl = game_load_menu_open(win, opt.dospack, g_loadMenuShot);
        printf("LOADMENUSHOT|file=%s|slot=%d\n", g_loadMenuShot, sl);
        fflush(stdout);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 0;
    }
    if (g_bootFailShot) {
        /* A REAL boot attempt through the real refusal path, so the box carries the
           sentence a player would read and not a stand-in. A start that succeeds is
           reported as refused=0 and shut down again; the box is drawn only for a
           refusal, since that is the only time a player sees it. */
        const int booted = game_boot(win, &opt);
        if (booted) {
            game_shutdown();
        } else {
            game_notice_open(win, opt.dospack, "Unable to start mission",
                             game_boot_refusal(), g_bootFailShot);
        }
        printf("BOOTFAILSHOT|file=%s|refused=%d|%s\n", g_bootFailShot, booted ? 0 : 1,
               game_boot_refusal());
        fflush(stdout);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 0;
    }
    if (g_visualsShot) {
        const char* cfg = fx_cfg;
        FILE* pre = fopen(cfg, "rb");
        long presz = -1;
        if (pre) { fseek(pre, 0, SEEK_END); presz = ftell(pre); fclose(pre); }
        const int rc = game_visuals_open(win, opt.dospack, g_visualsShot);
        FILE* post = fopen(cfg, "rb");
        long postsz = -1;
        if (post) { fseek(post, 0, SEEK_END); postsz = ftell(post); fclose(post); }
        printf("VISUALSSHOT|file=%s|rc=%d|cfg_before=%ld|cfg_after=%ld|cfg_written=%d\n",
               g_visualsShot, rc, presz, postsz, (presz != postsz) ? 1 : 0);
        fflush(stdout);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 0;
    }

    DMS menu;
    char err[256];
    dms_before_swap = picture_before_swap;
    if (!dms_open(&menu, win, &mcfg, err, sizeof err)) {
        fprintf(stderr, "menu: %s\n", err);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    g_debriefMenu = &menu;
    if (g_menuShot) {
        (void)app_crash_notice(win, opt.dospack);   /* the picture only; nothing waits */
        dms_redraw(&menu);
        /* Red Alert's Enhanced menu as the player first sees it: Special Ops greyed when
           nothing is installed, and the footer and pointer layer a drawn frame sets up. */
        if (g_ra3dPreview) { ra_menu_flags(&menu); dms_draw(&menu); }
        const int wrote = dms_write_shot(&menu, g_menuShot);
        printf("MENUSHOT|module=%s|theme=%s|playing=%d|file=%s\n",
               g_ra3dPreview ? "ra3d" : "opencnc3d", cnc_music_current(au),
               cnc_music_playing(au), g_menuShot);
        fflush(stdout);
        dms_close(&menu);
        game_set_audio(NULL);
        audio_boot_shutdown(au);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return wrote ? 0 : 1;
    }
    if (g_menuBench > 0) {
        const unsigned idle_ms = (unsigned)(g_menuBench * 1000.0);
        const unsigned hover_ms = idle_ms / 2 > 1000 ? idle_ms / 2 : 1000;
        if (g_ra3dPreview) ra_menu_flags(&menu);
        dms_menubench(idle_ms, hover_ms, DM_SKIRMISH, g_menuBenchDir);
        const int rc = dms_run(&menu);
        printf("MENUBENCH|done|module=%s|enhanced=%d|rc=%d\n", g_ra3dPreview ? "ra3d" : "opencnc3d",
               dms_enhanced_menu(&menu), rc);
        fflush(stdout);
        dms_close(&menu);
        game_set_audio(NULL);
        audio_boot_shutdown(au);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return rc == DMS_CANCEL ? 0 : 1;
    }
    if (g_introShot) {
        const int played = dms_intro(&menu);
        printf("INTROSHOT|module=%s|played=%d|dir=%s\n",
               g_ra3dPreview ? "ra3d" : "opencnc3d", played, g_introShot);
        fflush(stdout);
        dms_close(&menu);
        game_set_audio(NULL);
        audio_boot_shutdown(au);
        SDL_GL_DeleteContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return played ? 0 : 1;
    }

    /* --lobbyshot: the skirmish lobby, driven end to end, then out. Placed here on
       purpose -- after the menu shell exists, because the lobby borrows its window, its
       surface and its letterbox, and before anything else, because nothing else is
       involved. The script below touches EVERY control the screen has, in the order a
       player would, and the settings block it prints at the end is the same one the
       renderer would be handed. */
    if (g_mpAddrTest) return selftest_mp_addr(win, ctx, menu);

    if (g_mpSortTest) return selftest_mp_sort(win, ctx, menu);

    if (g_mpPrefsRead) return selftest_mp_prefs_read(win, ctx, menu);

    if (g_mpSortClick) return selftest_mp_sort_click(win, ctx, menu);

    if (g_mpPing) return selftest_mp_ping(win, ctx, menu);

    if (g_mpClickTest) return selftest_mp_click(win, ctx, menu, opt);

    if (g_mpShot) return selftest_mp_shot(menu, opt);
    if (g_importUi) return selftest_import_ui(win, menu, opt);
    if (g_specopsShot) return selftest_specops_shot(win, ctx, menu, opt, au);
    if (g_lobbyShot) return selftest_lobby_shot(win, ctx, menu, opt, au);

    if (g_lobbyHostMs > 0 || g_lobbyJoinMs > 0) return selftest_lobby_seats(win, ctx, menu, opt, au);

    /* The campaign screens (side select, score, map). A missing campaign.pack
       degrades loudly: Start New Game then says what is missing and stays put. */
    Camp camp;
    int camp_ok = camp_open(&camp, win, au,
                            g_ra3dPreview ? "ra3d/campaign.pack" : "campaign.pack",
                            mcfg.pack, err, sizeof err);
    if (!camp_ok)
        fprintf(stderr, "campaign: %s\n", err);

    if (g_matchShot) return selftest_match_shot(win, camp);

    int rc = 0;
    int round = 0;
    unsigned long long menu_digest = 0;   /* the menu before any mission ever ran */
    AppState state = APP_MENU;

    /* THE MOVIES, and under the harness they are a gate rather than a courtesy.
     *
     * A movie is the only screen that borrows the window without going through the
     * menu's present or the renderer's, so it is the easiest place to leave GL in a
     * state the next screen draws through.
     *
     * The pristine digest is therefore taken BEFORE the movies run, from a menu frame
     * drawn on a context nothing has touched yet. The old order took it AFTER them,
     * which meant any GL damage a movie caused was baked into the reference itself
     * and the later comparisons proved nothing about the movies at all: menu1 was
     * "corrupted menu equals corrupted menu, PASS". Now menu1 must equal a menu the
     * movies never had a chance to poison, so movie-induced corruption fails the
     * round trip on its own.
     *
     * Bounded to 24 frames under the harness so it costs the gate a few seconds. */
    if (g_harnessTicks > 0) {
        menu.cfg.movie_shotdir = g_shotDir;
        menu.cfg.movie_stop_after = 24;
        g_movieBound = 24;   /* and the in-mission one Restate's Video can play */

        menu.mx = DM_SCREEN_W / 2;
        menu.my = DM_SCREEN_H / 2;
        menu.st.pressed = -1;
        menu.st.selected = DM_SPECIAL;
        ra_menu_flags(&menu);
        dms_redraw(&menu);
        dms_draw(&menu);
        gl_probe(win, "pristine-menu-frame");
        double ink0 = 0.0;
        menu_digest = frame_digest(win, &ink0);
        shot(win, "h_menu0.png");
        printf("HARNESS|menu0|ink=%.4f|digest=%016llx (pristine, before any movie)\n",
               ink0, menu_digest);
        if (ink0 < 0.05) {
            printf("HARNESS|FAIL|menu0 is blank (ink %.4f) before any movie ran\n", ink0);
            g_harnessFails++;
        }
        SDL_GL_SwapWindow(win);
    }
    if (mcfg.logo && !dms_logo(&menu))
        state = APP_DONE;
    if (g_harnessTicks > 0 && state != APP_DONE && mcfg.intro) {
        /* Exactly the call the Intro button makes, so this proves the button. */
        if (!dms_intro(&menu))
            state = APP_DONE;
        printf("HARNESS|movies|logo and intro played, shots in %s\n", g_shotDir);
        fflush(stdout);
    }

    while (state != APP_DONE) {
        printf("APP|state|%s\n", state_name(state));
        fflush(stdout);

        if (state == APP_MENU) {
            game_diagnostics_phase(2,0);
            /* the last session's crash, once, before the first menu (see app_crash_notice) */
            if (app_crash_notice(win, opt.dospack) == -2) { state = APP_DONE; continue; }
            /* --raskirmish: the Red Alert skirmish, started once through the call a
               skirmish screen makes; when the match ends the shell carries on as usual. */
            if (g_ra3dPreview && g_raSkirmishScen[0]) {
                RaSkirmish rs;
                ra_skirmish_defaults(&rs);
                ra_skirmish_maps("ra3d/");
                rs.map = -1;
                for (int i = 0; i < (int)g_raSkMaps.size(); i++)
                    if (g_raSkMaps[i].scen == g_raSkirmishScen) rs.map = i;
                /* Once, unless --rarounds asked for more: each round plays it again. */
                if (round + 1 >= g_raSkirmishRounds) g_raSkirmishScen[0] = 0;
                rs.players = opt.ai_count + 1 < 2 ? 2 : opt.ai_count + 1 > 8 ? 8 : opt.ai_count + 1;
                if (opt.side) {
                    /* The person plays the USSR and the computers take the Allied countries,
                       then Ukraine, each in its own colour. */
                    static const int against[7] = { 3, 5, 6, 7, 0, 1, 4 };
                    rs.seat[0].country = rs.seat[0].colour = 2;
                    for (int i = 1; i < 8; i++)
                        rs.seat[i].country = rs.seat[i].colour = against[i - 1];
                }
                rs.credits = opt.credits;
                rs.tech = opt.build > 1 ? opt.build : 10;
                rs.ore = opt.tiberium;
                rs.crates = opt.crates;
                rs.bases = opt.bases;
                rs.shroud_regrow = opt.shroud_regrow;
                rs.short_game = opt.short_game;
                rs.superweapons = opt.superweapons;
                rs.units = opt.unit_count;
                rs.seed = opt.seed;
                rs.ctf = opt.ctf;
                rs.ai_difficulty = opt.ai_difficulty > 0 ? opt.ai_difficulty - 1 : 1;
                for (int i = 0; i < 8; i++) rs.seat[i].level = opt.ai_levels[i] <= 3 ? opt.ai_levels[i] : rs.ai_difficulty;
                if (!ra_skirmish_apply(&opt, &rs)) {
                    printf("APP|raskirmish|REFUSED|map=%d|players=%d\n", rs.map, rs.players);
                    fflush(stdout);
                    g_harnessFails++;
                    state = APP_DONE;
                    continue;
                }
                g_camp.active = 0;
                g_raSkirmishRan = 1;
                state = APP_GAME;
                continue;
            }
            if (g_flowTest && round > 0 && !g_camp.active) {
                printf("FLOWTEST|campaign-ended|%d missions booted and final result handled\n",
                       round);
                fflush(stdout);
                state = APP_DONE;
                continue;
            }
            if (g_harnessTicks > 0) {
                /* Prove the menu is on the glass BEFORE anything is clicked. Round 1
                   is drawn on a context two movies have just used, round 2+ on one a
                   mission has just finished using; each must match the pre-movie
                   pristine digest taken above. */
                char name[64];
                /* The pointer goes back to the middle before the proof shot, so the
                   only thing that could differ between visit 1 and visit 3 is the
                   handoff itself. */
                menu.mx = DM_SCREEN_W / 2;
                menu.my = DM_SCREEN_H / 2;
                menu.st.pressed = -1;
                menu.st.selected = DM_SPECIAL;
                ra_menu_flags(&menu);
                dms_redraw(&menu);
                dms_draw(&menu);
                gl_probe(win, "after-menu-frame");
                double ink = 0.0;
                const unsigned long long dig = frame_digest(win, &ink);
                snprintf(name, sizeof name, "h_menu%d.png", round + 1);
                shot(win, name);
                printf("HARNESS|menu%d|ink=%.4f|digest=%016llx\n", round + 1, ink, dig);
                if (ink < 0.05) {
                    printf("HARNESS|FAIL|menu%d is blank (ink %.4f): the plate did not "
                           "survive the handoff\n", round + 1, ink);
                    g_harnessFails++;
                }
                if (menu_digest == 0) {
                    menu_digest = dig;                  /* only if menu0 could not read back */
                } else if (dig != menu_digest) {
                    printf("HARNESS|FAIL|menu%d differs from the pristine pre-movie menu "
                           "(%016llx vs %016llx): a movie or a mission left GL state "
                           "behind that the menu is drawing through\n",
                           round + 1, dig, menu_digest);
                    g_harnessFails++;
                }
                SDL_GL_SwapWindow(win);

                if (round >= g_harnessRounds) {
                    state = APP_DONE;
                    continue;
                }
                /* The Test Map is the last row of the Special Ops list now, so the
                   route is the button and then the list: this click, and the two keys
                   pushed where the list opens. Under --harnessload the button is Load
                   Mission and the answer is RETURN on its dialog, pushed now so the
                   dialog's own loop finds it waiting. */
                int bx, by, bw, bh;
                if (g_ra3dPreview && !g_harnessLoad && !g_harnessScen && !g_harnessUserMap) {
                    dms_item_window_rect(&menu, DM_START, &bx, &by, &bw, &bh);
                    printf("HARNESS|click|RA START at window rect %d,%d %dx%d\n",
                           bx, by, bw, bh);
                    harness_click(bx + bw / 2, by + bh / 2);
                } else if (g_harnessUserMap && round == 0) {
                    dms_item_window_rect(&menu, DM_USERMAPS, &bx, &by, &bw, &bh);
                    printf("HARNESS|click|USER MAPS at window rect %d,%d %dx%d\n",
                           bx, by, bw, bh);
                    harness_click(bx + bw / 2, by + bh / 2);
                } else if (g_harnessLoad) {
                    dms_item_window_rect(&menu, DM_LOAD, &bx, &by, &bw, &bh);
                    printf("HARNESS|click|LOAD MISSION at window rect %d,%d %dx%d\n",
                           bx, by, bw, bh);
                    harness_click(bx + bw / 2, by + bh / 2);
                } else if(g_ra3dPreview && ra_ant_scenario(g_harnessScen)) {
                    if(!dms_ant_speaker_rect(&menu,&bx,&by,&bw,&bh)){fprintf(stderr,"Ant speaker unavailable\n");return 2;}
                    SDL_SetModState(KMOD_LSHIFT);
                    printf("HARNESS|click|SHIFT SPEAKER at window rect %d,%d %dx%d\n",bx,by,bw,bh);
                    harness_click(bx+bw/2,by+bh/2);
                } else {
                    dms_item_window_rect(&menu, DM_SPECIAL, &bx, &by, &bw, &bh);
                    printf("HARNESS|click|SPECIAL OPS at window rect %d,%d %dx%d\n", bx, by, bw, bh);
                    harness_click(bx + bw / 2, by + bh / 2);
                }
            }

            static bool mpplay_clicked = false;
            if ((g_mpPlay || g_mpHost || g_mpJoin) && round == 0 && !mpplay_clicked) {
                /* ONCE, and the flag is why. --lobbyplay can guard on `round == 0` alone
                   because pressing Play leaves the menu for a game and the round moves on;
                   leaving the MULTIPLAYER screen comes straight back to the menu with the
                   round unchanged, so the same guard clicks it again for ever. That is a
                   harness that never ends, and it looks exactly like the freeze it was
                   written to find -- which is worth the two lines to not be fooled by. */
                mpplay_clicked = true;
                /* the rects only exist after a draw laid the menu out */
                menu.mx = DM_SCREEN_W / 2;
                menu.my = DM_SCREEN_H / 2;
                menu.st.pressed = -1;
                menu.st.selected = DM_MULTIPLAYER;
                dms_redraw(&menu);
                dms_draw(&menu);
                {
                    /* The menu, off the back buffer, before the swap: the reference the
                       multiplayer picture must DIFFER from. */
                    char path[512];
                    int w = 0, h = 0;
                    SDL_GL_GetDrawableSize(win, &w, &h);
                    snprintf(path, sizeof path, "%s/mpplay_menu.png", g_shotDir);
                    if (game_grab_png(path, w, h))
                        printf("MPPLAY|grab|menu|%s|%dx%d\n", path, w, h);
                }
                SDL_GL_SwapWindow(win);
                {
                    int bx, by, bw, bh;
                    dms_item_window_rect(&menu, DM_MULTIPLAYER, &bx, &by, &bw, &bh);
                    printf("MPPLAY|click|%s at %d,%d\n", dm_item_label(DM_MULTIPLAYER),
                           bx + bw / 2, by + bh / 2);
                    fflush(stdout);
                    dms_mp_autoleave((unsigned)g_mpPlay, mpplay_grab, win);
                    harness_click(bx + bw / 2, by + bh / 2);
                }
            }

            if (g_lobbyPlay && round == 0) {
                /* the rects only exist after a draw laid the menu out */
                menu.mx = DM_SCREEN_W / 2;
                menu.my = DM_SCREEN_H / 2;
                menu.st.pressed = -1;
                menu.st.selected = DM_SKIRMISH;
                dms_redraw(&menu);
                dms_draw(&menu);
                SDL_GL_SwapWindow(win);
                int bx, by, bw, bh;
                dms_item_window_rect(&menu, DM_SKIRMISH, &bx, &by, &bw, &bh);
                printf("LOBBYPLAY|click|%s at %d,%d\n", dm_item_label(DM_SKIRMISH),
                       bx + bw / 2, by + bh / 2);
                fflush(stdout);
                harness_click(bx + bw / 2, by + bh / 2);
            }

            if (g_flowTest && round == 0 && !g_camp.active) {
                /* the rects only exist after a draw laid the menu out */
                menu.mx = DM_SCREEN_W / 2;
                menu.my = DM_SCREEN_H / 2;
                menu.st.pressed = -1;
                menu.st.selected = DM_START;
                dms_redraw(&menu);
                dms_draw(&menu);
                SDL_GL_SwapWindow(win);
                int bx, by, bw, bh;
                dms_item_window_rect(&menu, DM_START, &bx, &by, &bw, &bh);
                printf("FLOWTEST|click|START at %d,%d\n", bx + bw / 2, by + bh / 2);
                fflush(stdout);
                harness_click(bx + bw / 2, by + bh / 2);
            }
            /* STRAIGHT BACK TO THE BROWSER after a network match, without the main
               menu flashing past on the way. Consumed here so a second visit behaves
               normally. */
            int choice;
            if (g_backToBrowser) {
                g_backToBrowser = 0;
                choice = DM_MULTIPLAYER;
                printf("APP|menu|after-match|to-multiplayer\n");
            } else {
                ra_menu_flags(&menu);
                /* WHICH MENU IS ON SCREEN, said once per visit. A picture cannot settle it on
                   its own: a build that drew the 1995 menu in every mode would draw the same
                   picture in every mode too. G378 refuses anything but the Enhanced one. */
                printf("APP|menu|style=%s\n", dms_enhanced_menu(&menu) ? "enhanced" : "1995");
                choice = dms_run(&menu);
                if(g_harnessTicks>0)SDL_SetModState(KMOD_NONE);
            }
            printf("APP|menu|choice=%d\n", choice);
            game_log_commit();
            if (choice == DMS_QUIT || choice == DM_EXIT) {
                state = APP_DONE;
            } else if (g_ra3dPreview && choice != DM_USERMAPS && choice != DM_SPECIAL && choice != DMS_ANTS && choice != DM_VISUALS
                       && choice != DM_INTRO && choice != DM_START
                       && !(choice == DM_LOAD && em_route_ready(EM_ROUTE_SAVES))
                       && !(choice == DM_MULTIPLAYER && em_route_ready(EM_ROUTE_NETWORK))) {
                /* RED ALERT'S ROUTES, under the Enhanced menu and the 1996 one alike. Each
                   opens its screen once its engine side is connected (em_set_route_ready);
                   until then the button answers with a notice saying what it waits for.
                   User Maps lists Red Alert's own folder, and an empty one says where
                   scenario files go. The 1996 menu used to have an arm of its own here that
                   answered Load, Skirmish, Multiplayer and User Maps with an
                   operating-system message box ("still being connected") after all three
                   routes were in, and players met it under Classic. The menus are Enhanced
                   in every graphics mode now (game_enhanced_menu_enabled), and the 1996
                   menu is drawn only for scripted runs (OPENCNC3D_MENU_1995); the screens
                   these buttons open draw in whichever style the menu is in, so one arm
                   serves both. */
                const int route = choice == DM_LOAD ? EM_ROUTE_SAVES
                                : choice == DM_SKIRMISH ? EM_ROUTE_SKIRMISH
                                : choice == DM_MULTIPLAYER ? EM_ROUTE_NETWORK
                                : choice == DM_USERMAPS ? EM_ROUTE_USERMAPS : -1;
                int pick = DMS_CANCEL;
                if (choice == DM_SKIRMISH && em_route_ready(EM_ROUTE_SKIRMISH)) {
                    /* RED ALERT'S SKIRMISH: the shared lobby with Red Alert's 24 maps and
                       its countries (sk_set_red_alert), its answers turned into the match
                       by ra_skirmish_apply. */
                    ra_skirmish_maps("ra3d/");
                    std::vector<SK_Map> skmaps(g_raSkMaps.size());
                    for (size_t i = 0; i < g_raSkMaps.size(); i++) {
                        memset(&skmaps[i], 0, sizeof skmaps[i]);
                        skmaps[i].user = g_raSkMaps[i].user ? 1 : 0;
                        skmaps[i].scen = g_raSkMaps[i].scen.c_str();
                        skmaps[i].name = g_raSkMaps[i].name.c_str();
                        skmaps[i].theater = g_raSkMaps[i].theater.c_str();
                        skmaps[i].w = (short)g_raSkMaps[i].w;
                        skmaps[i].h = (short)g_raSkMaps[i].h;
                        skmaps[i].starts = (short)g_raSkMaps[i].starts;
                        ra_sk_map_starts(&skmaps[i], g_raSkMaps[i]);
                    }
                    SK_Lobby lob;
                    memset(&lob, 0, sizeof lob);
                    /* --lobbyplay: the lobby pressed as a hand presses it: the map
                       picker opened and closed, then Play on the defaults (every seat
                       its own country on the first map); a picture of each frame into
                       --shotdir */
                    DMS_LobbyProbe raProbe;
                    memset(&raProbe, 0, sizeof raProbe);
                    raProbe.script = ENHANCED_LOBBY_SCRIPT;
                    raProbe.steps = (int)(sizeof ENHANCED_LOBBY_SCRIPT / sizeof ENHANCED_LOBBY_SCRIPT[0]);
                    raProbe.shotdir = g_shotDir;
                    /* Red Alert's lobby opens in Free for All, its only mode so far; the Game
                       Mode dropdown shows the others greyed */
                    dms_lobby_set_gun_game(0);
                    dms_lobby_set_rally(0);
                    int r = dms_lobby(&menu, skmaps.empty() ? NULL : &skmaps[0],
                                      (int)skmaps.size(), NULL, &lob,
                                      g_lobbyPlay ? &raProbe : NULL);
                    if (r == DMS_QUIT) { state = APP_DONE; continue; }
                    if (r != DMS_CANCEL && lob.map >= 0 && lob.map < (int)g_raSkMaps.size()) {
                        RaSkirmish rs;
                        ra_skirmish_defaults(&rs);
                        rs.map = lob.map;
                        rs.players = g_raSkMaps[lob.map].starts;
                        for (int i = 0; i < 8; i++) {
                            rs.seat[i].country = lob.country[i];
                            rs.seat[i].colour = lob.colour[i];
                            rs.seat[i].team = lob.team[i];
                            rs.seat[i].level = lob.ai_levels[i];
                            rs.seat[i].ai = lob.mode[i] == NM_SEAT_BOT;
                            rs.seat[i].mode = lob.mode[i];
                            rs.seat[i].start = lob.start_wp[i];
                        }
                        rs.tech = lob.build;
                        rs.credits = lob.credits;
                        rs.ore = lob.tiberium;
                        rs.crates = lob.crates;
                        rs.bases = lob.bases;
                        rs.short_game = lob.shortgame;
                        rs.superweapons = lob.superweapons;
                        rs.units = lob.unit_count;
                        rs.shroud_regrow = lob.shroud;
                        rs.ctf = lob.ctf;
                        rs.ai_difficulty = lob.ai_difficulty;
                        lobby_report_seats(&lob);
                        if (ra_skirmish_apply(&opt, &rs)) {
                            g_camp.active = 0;   /* a skirmish is not the campaign */
                            state = APP_GAME;
                        } else if (game_notice_open(win, opt.dospack, "NOTICE",
                                       "This skirmish cannot start: the map seats fewer players, "
                                       "or two players share a colour.", NULL) == -2) {
                            state = APP_DONE;
                        }
                    }
                    continue;
                }
                if (choice == DM_USERMAPS) {
                    ra_usermaps_scan();
                    pick = dms_special(&menu, g_raUsermaps.empty() ? NULL : &g_raUsermaps[0],
                                       (int)g_raUsermaps.size());
                    if (pick == DMS_QUIT) { state = APP_DONE; continue; }
                }
                if (route >= 0 && (choice != DM_USERMAPS || pick >= 0) && !em_route_ready(route)) {
                    printf("APP|menu|ra-route-notice|%s\n", dm_item_label(choice));
                    fflush(stdout);
                    char noticeshot[512] = "";
                    if (g_harnessTicks > 0 && g_shotDir)
                        snprintf(noticeshot, sizeof noticeshot, "%s/h_notice_%d.png", g_shotDir, choice);
                    if (game_notice_open(win, opt.dospack, "NOTICE", em_route_notice(route),
                                         noticeshot[0] ? noticeshot : NULL) == -2)
                        state = APP_DONE;
                }
            } else if (choice == DM_SPECIAL || (g_ra3dPreview && choice == DMS_ANTS)) {
                /* Every entry below leaves skirmish OFF. The option persists across the
                   menu the way opt.pack does, and a mission started after a skirmish
                   would otherwise still be a skirmish.
                   AND EVERY ENTRY BELOW READS THE MISSION FOLDER, not user_maps/. A user
                   map moves opt.dir into user_maps/ and turns the re-skin on, and both
                   persist the same way: a Special Ops mission started after a user map
                   was looked for as missions/user_maps/SCG22EA.INI and refused as
                   missing, on every row of the list. */
                opt.skirmish = 0;
                opt.dir = g_ra3dPreview ? "ra3d/missions/" : base_dir(opt.dir);
                opt.reskin = 0;
                /* SPECIAL OPS. The list is built here rather than in the menu module
                   because this is the layer that may read a directory; dosops.c only
                   renders and hit-tests what it is handed. The Test Map is its last
                   row (see SPECOP_TESTMAP_SCEN), which is how the harness reaches it. */
                const bool ant_menu=g_ra3dPreview && choice==DMS_ANTS;
                if (ant_menu) ra_ants_scan();
                else if (g_ra3dPreview) ra_expansions_scan();
                else specops_scan(base_dir(opt.dir));
                if (g_specops.empty()) {
                    fprintf(stderr, "menu: no Special Ops missions found in '%s' -- the "
                                    "mission INIs and their packs have to be installed "
                                    "alongside the campaign's\n",
                            opt.dir ? opt.dir : "missions/");
                } else {
                    if (g_harnessTicks > 0) {
                        /* THE HARNESS PLAYS THE TEST MAP, which is the last row. The
                           two keys a hand would press: END to the last mission, RETURN
                           to play it. Pushed as events so the list's own loop handles
                           them, the same rule as harness_click on the menu. With
                           --harnessscen it walks to that row instead: HOME, then DOWN
                           once per mission row above it. */
                        SDL_Event k;
                        int downs = -1;
                        memset(&k, 0, sizeof k);
                        k.type = SDL_KEYDOWN;
                        k.key.state = SDL_PRESSED;
                        if (g_harnessScen) {
                            int n = 0, family = 0;
                            /* THE ENHANCED LIST IS TWO TABS, in both games: Covert Ops and
                               Special Ops here (group 0 and 1), Counterstrike and Aftermath
                               in Red Alert, and DOWN walks one tab only. So the harness
                               picks the row's tab first and counts only that tab's rows.
                               Tiberian Dawn's TEST MAPS (group 2) are drawn in neither
                               tab, so a row there is walked to over the whole list, as
                               before. */
                            bool tabs = !ant_menu && dms_enhanced_menu(&menu);
                            int tab = 0;
                            if (tabs) {
                                for (const SpecOp& row : g_specops)
                                    if (row.scen == g_harnessScen) family = row.group;
                                if (!g_ra3dPreview && family == SPECOP_G_TEST) tabs = false;
                                /* Funpark is the third tab (enhanced_menu.cpp ops_tabs) */
                                tab = !g_ra3dPreview && family == SPECOP_G_FUNPARK ? 2
                                    : family ? 1 : 0;
                            }
                            if (tabs) {
                                /* LEFT steps one tab back, RIGHT one on; two LEFTs reach
                                   the first tab from wherever the list opened */
                                k.key.keysym.sym = SDLK_LEFT;
                                SDL_PushEvent(&k);
                                SDL_PushEvent(&k);
                                k.key.keysym.sym = SDLK_RIGHT;
                                for (int t = 0; t < tab; t++) SDL_PushEvent(&k);
                            }
                            for (size_t i = 0; i < g_specops.size(); i++) {
                                if (g_specops[i].header) continue;
                                if (tabs && g_specops[i].group != family) continue;
                                if (g_specops[i].scen == g_harnessScen) { downs = n; break; }
                                n++;
                            }
                        }
                        if (downs >= 0) {
                            int d;
                            k.key.keysym.sym = SDLK_HOME;
                            SDL_PushEvent(&k);
                            k.key.keysym.sym = SDLK_DOWN;
                            for (d = 0; d < downs; d++) SDL_PushEvent(&k);
                            printf("HARNESS|keys|HOME, DOWN x%d, RETURN on the Special Ops "
                                   "list (%s)\n", downs, g_harnessScen);
                        } else {
                            k.key.keysym.sym = SDLK_END;
                            SDL_PushEvent(&k);
                            printf("HARNESS|keys|END RETURN on the Special Ops list\n");
                        }
                        k.key.keysym.sym = SDLK_RETURN;
                        SDL_PushEvent(&k);
                        fflush(stdout);
                    }
                    const int pick = dms_special(&menu, &g_specopsRows[0],
                                                 (int)g_specopsRows.size());
                    if (pick == DMS_QUIT) {
                        state = APP_DONE;          /* the window was closed */
                    } else if (pick == DMS_CANCEL) {
                        /* Backed out of the list. Fall through and the main menu is
                           drawn again on the next pass. This arm exists so that
                           "Cancel" can never be mistaken for "close the program", which
                           is what it was doing while both were -1. */
                    } else if (pick >= 0 && !g_specops[pick].header) {
                        /* Scenario and pack move TOGETHER, so neither can be left over
                           from a previous mission: every row names its own pack, and the
                           Test Map names the one it borrows (SCG01EA's). Setting only
                           the scenario once put GDI 1's object layout on whatever
                           terrain the last mission had loaded.
                           COPIED, not pointed at: opt.scen outlives this screen (the
                           mission may be restarted from the pause dialog), and the next
                           visit to the list clears g_specops and frees the string it
                           would have been pointing into. */
                        static char pickscen[16], pickpack[24];
                        snprintf(pickscen, sizeof pickscen, "%s",
                                 g_specops[pick].scen.c_str());
                        snprintf(pickpack, sizeof pickpack, "%s",
                                 g_specops[pick].pack.c_str());
                        opt.scen = pickscen;
                        opt.pack = pickpack;
                        /* a borrowed pack is re-skinned from the mission's own ground */
                        opt.reskin = g_specops[pick].borrowed ? 1 : 0;
                        if (g_ra3dPreview) ra_engine_opts(&opt, pickscen);
                        /* Not the campaign, and it has to be said: a campaign left
                           flagged active took the next mission's verdict as a campaign
                           verdict, played a win movie, scored it and advanced. */
                        g_camp.active = 0;
                        g_camp.ants=ant_menu?1:0;
                        if(ant_menu){g_camp.active=1;g_camp.side=0;g_camp.scenario=atoi(pickscen+3);g_camp.dir='E';g_camp.var='A';}
                        printf("APP|%s|play|%s|%s\n", ant_menu?"ants":"specops", pickscen, pickpack);
                        fflush(stdout);
                        state = ant_menu ? APP_BRIEF : APP_GAME;
                        /* A Funpark row goes through the side plate first, as 1995's
                           switch did, and then into the chain from this mission. */
                        if (!g_ra3dPreview && g_specops[pick].group == SPECOP_G_FUNPARK) {
                            g_funparkStart = atoi(pickscen + 3);
                            state = APP_SIDESELECT;
                        }
                    }
                }
            } else if (choice == DM_USERMAPS) {
                for (;;) {
                    if (g_ra3dPreview) ra_usermaps_scan();
                    else usermaps_scan(base_dir(opt.dir));
                    if (g_harnessTicks > 0 && g_harnessUserMap) {
                        SDL_Event k = {};
                        k.type = SDL_KEYDOWN; k.key.state = SDL_PRESSED;
                        int downs = 0;
                        for (size_t i = 0; i < g_usermaps.size(); ++i) {
                            if (g_usermaps[i].scen == g_harnessUserMap) { downs = (int)i; break; }
                        }
                        k.key.keysym.sym = SDLK_HOME; SDL_PushEvent(&k);
                        k.key.keysym.sym = SDLK_DOWN;
                        for (int d = 0; d < downs; ++d) SDL_PushEvent(&k);
                        k.key.keysym.sym = SDLK_RETURN; SDL_PushEvent(&k);
                        printf("HARNESS|keys|HOME, DOWN x%d, RETURN on the User Maps list (%s)\n",
                               downs, g_harnessUserMap);
                    }
                    const int pick = dms_usermaps(&menu,
                        g_usermapRows.empty() ? NULL : g_usermapRows.data(), (int)g_usermapRows.size());
                    if (pick == DMS_IMPORT) {
                        const int result = dms_import_map(&menu, &IMPORT_HOOKS);
                        if (result == DMS_QUIT) { state = APP_DONE; break; }
                        continue;
                    }
                    if (pick == DMS_QUIT) { state = APP_DONE; break; }
                    if (pick < 0 || pick >= (int)g_usermaps.size()) break;
                    static char uscen[16], upack[64], udir[1024];
                    snprintf(uscen, sizeof uscen, "%s", g_usermaps[pick].scen.c_str());
                    if (g_ra3dPreview) {
                        ra_engine_opts(&opt, uscen);
                        opt.dir = "ra3d/missions/user_maps/";
                    } else {
                        snprintf(upack, sizeof upack, "%s", g_usermaps[pick].pack.c_str());
                        snprintf(udir, sizeof udir, "%suser_maps/", base_dir(opt.dir));
                        opt.scen = uscen; opt.pack = upack; opt.dir = udir; opt.reskin = 1;
                    }
                    opt.skirmish = 0; opt.load_slot1 = 0;
                    g_camp.active = 0; g_camp.ants = 0;
                    printf("APP|usermap|play|%s|game=%s|dir=%s\n", uscen,
                           g_ra3dPreview ? "ra3d" : "dawn3d", opt.dir);
                    fflush(stdout);
                    state = APP_GAME;
                    break;
                }
            } else if (choice == DM_SKIRMISH) {
                /* SKIRMISH. ONE screen, not two: the campaign's side plate followed by
                   the plain map list has been replaced by the lobby, so picking a side,
                   an opponent count, a map and the match options is one act. The plate
                   itself is untouched and the campaign still opens with it.
                   Every control on the lobby writes a field the engine reads; see
                   menu/doslobby.h for the ones that are deliberately not drawn. */
                skirmish_scan(base_dir(opt.dir));
                /* AN EMPTY LIST STILL OPENS THE SCREEN, and until now it did not.
                   This arm printed one line to stderr and fell straight back to the
                   menu, so a player whose install is missing its SCM packs pressed
                   Skirmish, watched the button click, and got nothing. The button
                   was working; the game simply had nowhere to say so. The lobby
                   draws its own empty state, and its Play button is dead while the
                   list is empty (sk_item_disabled, SK_I_PLAY), so opening it risks
                   nothing and is the only place a player can be told anything at
                   all. The line below stays: it is the half that can name the
                   FOLDER, and it is what opencnc3d-log.txt carries. */
                if (g_skirmish.empty())
                    fprintf(stderr, "menu: no skirmish maps found in '%s' -- the SCM "
                                    "mission INIs and their packs have to be installed "
                                    "alongside the campaign's\n",
                            opt.dir ? opt.dir : "missions/");
                {
                    SK_Lobby lob;
                    memset(&lob, 0, sizeof lob);
                    SK_Prev* prev = skirmish_previews();
                    const bool enhancedLobby = dms_enhanced_menu(&menu);
                    static std::vector<DMS_LobbyStep> modeSteps;
                    if (g_lobbyPlay && enhancedLobby) {
                        modeSteps = enhanced_lobby_script_in_mode(opt.rally ? SK_MODE_RALLY
                                                                  : opt.gun_game ? SK_MODE_GUN_GAME
                                                                  : SK_MODE_FFA);
                        g_lobbyProbe.script = modeSteps.data();
                        g_lobbyProbe.steps = (int)modeSteps.size();
                        g_lobbyProbe.shotdir = g_shotDir;
                    }
                    /* &v[0] on an empty vector is undefined and the list is now
                       allowed to be empty; sk_init takes a null list with count 0. */
                    /* THE LOBBY OPENS IN FREE FOR ALL; the player picks Gun Game or Rally
                       with its Game Mode dropdown. An automated run (--lobbyplay with
                       --gungame or --rally) seeds that mode instead. */
                    dms_lobby_set_gun_game(g_lobbyPlay && !enhancedLobby && opt.gun_game && !opt.rally);
                    dms_lobby_set_rally(g_lobbyPlay && !enhancedLobby && opt.rally);
                    int r = dms_lobby(&menu,
                                      g_skirmishMaps.empty()
                                          ? NULL : &g_skirmishMaps[0],
                                      (int)g_skirmishMaps.size(), prev, &lob,
                                      g_lobbyPlay ? &g_lobbyProbe : NULL);
                    if (r == DMS_QUIT) {
                        state = APP_DONE;
                    } else if (r == DMS_CANCEL) {
                        /* Backed out. The main menu is drawn again next pass; this arm
                           exists so Cancel can never be mistaken for "close the
                           program", which is what it was doing while both were -1. */
                    } else if (lob.map >= 0 && lob.map < (int)g_skirmish.size()) {
                        /* COPIED, not pointed at: opt.scen outlives this screen because
                           the match can be restarted from the pause dialog, and the next
                           visit to the lobby frees what it would point into. */
                        static char skscen[16], skpack[24];
                        snprintf(skscen, sizeof skscen, "%s",
                                 g_skirmish[lob.map].scen.c_str());
                        snprintf(skpack, sizeof skpack, "%s",
                                 g_skirmish[lob.map].pack.c_str());
                        opt.scen = skscen;
                        opt.pack = skpack;
                        /* A USER MAP lives in user_maps/ and its pack is BORROWED, so it
                           has to be re-skinned from its own .BIN. An official one is
                           read from the mission folder as before -- opt.dir is reset
                           either way, because the previous screen may have moved it. */
                        {
                            static char skdir[512];
                            const bool isUser = (size_t)lob.map >= g_skirmishUserFrom;
                            snprintf(skdir, sizeof skdir, "%s%s", base_dir(opt.dir),
                                     isUser ? "user_maps/" : "");
                            opt.dir = skdir;
                            opt.reskin = isUser ? 1 : 0;
                        }
                        opt.skirmish = 1;
                        skirmish_apply(&opt, &lob);
                        g_camp.active = 0;   /* a skirmish is not the campaign */
                        state = APP_GAME;
                    }
                }
            } else if (choice == DM_START) {
                if (g_ra3dPreview) {
                    /* Select the campaign before opening its own first mission. */
                    opt.ra3d = 1;
                    opt.dylib = ra_brain_path();
                    opt.content = "ra3d/data";
                    opt.dir = "ra3d/missions/";
                    opt.dosdata = "ra3d/audio";
                    opt.skirmish = 0;
                    opt.reskin = 0;
                    state = APP_SIDESELECT;
                    continue;
                }
                /* the campaign, likewise, from the mission folder and not re-skinned,
                   whatever a user map or a skirmish left in these */
                opt.skirmish = 0;
                opt.dir = base_dir(opt.dir);
                opt.reskin = 0;
                if (camp_ok) {
                    state = APP_SIDESELECT;
                } else {
                    fprintf(stderr, "menu: Start New Game needs campaign.pack "
                                    "(run game/bake_campaign.py)\n");
                }
            } else if (choice == DM_MULTIPLAYER) {
                /* MULTIPLAYER. The screen is menu/dosmp.c and the loop that drives it is
                   dms_multiplayer; this arm owns the ROUND TRIP, because pressing SET UP
                   MATCH bounces out to the skirmish lobby and comes back with the state
                   intact. mp lives across the whole visit for exactly that reason: the
                   game's name, its passcode and an open lobby with people already sitting
                   in it must all survive a trip through another screen. */
                static MP_State mp;
                static bool mp_ready = false;
                static SK_Lobby mplob;
                static bool mp_have_setup = false;
                if (!mp_ready) {
                    mp_init(&mp);
                    /* THE LIST'S SORT, ITS HIDE BOXES AND THE PLAYER'S NAME COME BACK, and
                       only for a player, for the reason the controls file gives: no gate
                       may inherit an order from a file somebody left in the run folder.
                       Beside the game, like opencnc3d-controls.cfg, and never packaged. */
                    if (!automated && !fs_background_only())
                        dms_mp_remember("opencnc3d-multiplayer.cfg", &mp);
                    mp_ready = true;
                }

                /* A ROOM THIS PLAYER HOSTS OPENS IN FREE FOR ALL, and the host changes the
                   mode with the room's Game Mode dropdown, which reaches every joiner on
                   the next push. An automated run (--mpplay --rally) opens a Rally room. */
                const bool mp_seed_rally = g_mpPlay && opt.rally && !g_ra3dPreview;
                lobby_scan(base_dir(opt.dir));
                for (;;) {
                    NmSetup ns;
                    NmSetup* nsp = NULL;
                    unsigned abi = 0, scen = 0;
                    /* A ROOM KEPT FROM ANOTHER MODE whose map the opening mode does not list
                       opens again on that mode's default (a course after a Rally, when the
                       next room opens in Free for All). Asked on every pass: after a match
                       the room kept is the one just played, which the browser may have
                       joined in another mode (it lists every room), and the next HOST opens
                       it in Free for All below. */
                    if (!g_mpHost && !g_mpJoin && mp_have_setup && mplob.map >= 0
                        && mplob.map < (int)g_skirmishMaps.size()
                        && !sk_map_fits_mode(&g_skirmishMaps[mplob.map], mp_seed_rally))
                        mp_have_setup = false;
                    /* THE SEATS THE LAST START CLOSED GO BACK TO OPEN. The room the last
                       match left behind is the one the next room is built from, and the
                       START had blocked every seat nobody was sitting in; a host who left
                       them open wants them open again. A seat the host blocked by hand
                       is not in this set and stays blocked. Once, then forgotten, so a
                       block the host makes on the screen after this is not undone. */
                    for (int k = 0; k < NM_MAX_SEATS; k++)
                        if (mplob.mode[k] == NM_SEAT_BLOCK && dms_lobby_seat_auto_closed(k))
                            mplob.mode[k] = NM_SEAT_OPEN;
                    dms_lobby_auto_closed_clear();
                    /* THE ROOM OPENS ON A DEFAULT MATCH (there is no SET UP
                       MATCH; HOST goes straight to the multiplayer game screen, where the
                       map and every rule are set and pushed to the wire as they change).
                       The default is the lobby's own: the first map and its own rules. */
                    if (!mp_have_setup && !g_skirmishMaps.empty()) {
                        SK_State tmp;
                        sk_init(&tmp, &g_skirmishMaps[0], (int)g_skirmishMaps.size(), NULL);
                        sk_set_rally(&tmp, mp_seed_rally && !g_mpHost && !g_mpJoin);
                        sk_result(&tmp, &mplob);
                        if (g_ra3dPreview) ra_lobby_defaults(&mplob, NULL);
                        mp_have_setup = (mplob.map >= 0);
                    }
                    /* the room a host opens is in Free for All (a Rally for --mpplay --rally);
                       a joiner adopts the host's */
                    if (!g_mpHost && !g_mpJoin) {
                        mplob.gun_game = 0;
                        mplob.rally_laps = mp_seed_rally ? (mplob.rally_laps > 0 ? mplob.rally_laps
                                                                                 : SK_LAPS_DEFAULT) : 0;
                    }
                    if (mp_have_setup && mplob.map >= 0
                        && mplob.map < (int)g_skirmish.size()) {
                        nsp = mp_build_setup(&ns, &mplob, &mp, lobby_mission_dir(base_dir(opt.dir)), &scen);
                        snprintf(mp.mapname, sizeof mp.mapname, "%s",
                                 g_skirmish[mplob.map].scen.c_str());
                    }
                    abi = mp_brain_abi(lobby_brain(opt.dylib));
                    int r = DMS_CANCEL;
                    if (g_mpHost || g_mpJoin) {
                        /* THE HEADLESS LOBBY. Every call here is one the screens make;
                           the only thing missing is the drawing. */
                        const unsigned t0 = SDL_GetTicks();
                        int started = 0;
                        /* --mpscreenstart: the room is full and ready and START is the
                           lobby screen's to press, not this loop's. */
                        int handed = 0;
                        /* Zero means "not yet", and the first pass therefore publishes at
                           once rather than after a beat's silence. */
                        unsigned lastBeat = 0;
                        const int idx = mp_map_index(g_mpMap);
                        if (idx < 0) { fprintf(stderr, "MPLOBBY|FAIL|no %s\n", g_mpMap); state = APP_DONE; break; }
                        if (g_mpHost) {
                            SK_State tmp;
                            NmSetup hs;
                            unsigned hscen = 0;
                            sk_init(&tmp, g_skirmishMaps.empty() ? NULL : &g_skirmishMaps[0],
                                    (int)g_skirmishMaps.size(), NULL);
                            tmp.sel = idx;
                            sk_result(&tmp, &mplob);
                            mplob.tiberium = opt.tiberium;
                            /* A Red Alert room opens on Red Alert's match, with the command
                               line's rules. */
                            if (g_ra3dPreview) ra_lobby_defaults(&mplob, &opt);
                            else if (!g_mpRelay) mplob.gun_game = opt.gun_game;
                            /* A COURSE NAMED ON THE COMMAND LINE IS A RALLY ROOM, with --laps
                               when given, as choosing Rally in the room would make it */
                            if (!g_ra3dPreview && g_skirmishMaps[idx].course != SK_COURSE_NONE) {
                                mplob.gun_game = 0;
                                mplob.rally_laps = opt.rally_laps > 0 ? opt.rally_laps : SK_LAPS_DEFAULT;
                            } else {
                                mplob.rally_laps = 0;
                            }
                            mplob.ai_difficulty = opt.ai_difficulty > 0 ? opt.ai_difficulty - 1 : 1;
                            memcpy(mplob.ai_levels, opt.ai_levels, sizeof mplob.ai_levels);
                            /* THE ROOM IS AS WIDE AS THE MAP SEATS, left that way on
                               purpose: START waits for the people who are
                               HERE and nm_lobby_start closes the seats nobody took. This
                               used to block every seat past the joiner's or the room never
                               started, which was the fault and not the fix. */
                            /* ARMED BEFORE THE DOOR, because the door takes the request
                               and disarms it as its first statement. A host draws an id
                               that fits a room code; the host id is 0 because it IS the
                               host. */
                            if (g_mpRelay) {
                                const unsigned long rid = rc_draw_host_id();
                                if (rid == 0ul) {
                                    fprintf(stderr, "MPLOBBY|FAIL|host|no random number for a room code\n");
                                    state = APP_DONE; break;
                                }
                                nm_relay_next(g_mpRelay, g_mpRelayPort, rid, 0ul);
                            }
                            if (!mp_build_setup(&hs, &mplob, &mp, lobby_mission_dir(base_dir(opt.dir)), &hscen)
                                || !nm_lobby_host(NM_PORT_DEFAULT, &hs, abi, hscen, 2, g_mpName, g_mpPass)) {
                                fprintf(stderr, "MPLOBBY|FAIL|host|%s\n", nm_lobby_error());
                                state = APP_DONE; break;
                            }
                            /* --mpbots N: the last N seats of the room are computers, which
                               is what the room screen's BOT on a seat does. */
                            if (g_mpBots > 0) {
                                NmSetup bs = *nm_lobby_setup();
                                for (int k = bs.seats - 1, n = 0; k >= 2 && n < g_mpBots; k--, n++)
                                    bs.mode[k] = NM_SEAT_BOT;
                                nm_lobby_set_setup(&bs);
                                for (int k = 0; k < NM_MAX_SEATS; k++)
                                    mplob.mode[k] = nm_lobby_setup()->mode[k];
                            }
                            printf("MPLOBBY|host|open|%s\n", hs.scenario); fflush(stdout);
                            /* THE ROOM'S OWN CODE, read back off the network rather than
                               kept a second time here, so the two cannot drift. It is the
                               only thing a joiner needs. */
                            if (nm_is_relayed() && nm_room_code()[0]) {
                                printf("MPLOBBY|host|room=%s\n", nm_room_code()); fflush(stdout);
                            }
                            /* THE ADVERT, only when a person is expected: G205's joiner
                               comes by address and the gate keeps its silence. A relayed
                               room never advertises, because the LAN browser would carry
                               a port that nothing is listening on. */
                            if (g_mpWaitMs > 30000 && !nm_is_relayed()) nb_announce_open();
                        } else {
                            const unsigned jscen = mp_scen_hash(lobby_mission_dir(base_dir(opt.dir)), g_mpMap);
                            /* A ROOM CODE REPLACES THE ADDRESS, it does not accompany it:
                               a relayed joiner has nothing to resolve, because the code
                               names who to ask the relay for. */
                            const char* jaddr = "127.0.0.1";
                            /* AND WHICH PORT, because a direct row off the list names one
                               and it is not always the default: the line below used to
                               pass NM_PORT_DEFAULT whatever the row said, which is right
                               for a room code (there is no port at all) and wrong for
                               every direct row hosted anywhere else. */
                            unsigned short jport = NM_PORT_DEFAULT;
                            char jaddrbuf[MB_ADDR_MAX];
                            char picked[MB_ROOM_MAX];
                            /* PICK A GAME OUT OF THE PUBLIC LIST, which is the whole point
                               of there being one. Without this the list could only ever be
                               driven by a hand on a screen, and the one path that most
                               needs a gate would be the one path nothing could reach. */
                            if (g_mpFromList) {
                                MB_Row found[MB_MAX_ROWS];
                                int n, k, got = -1, waited;
                                mb_forget();
                                mb_refresh();
                                for (waited = 0; waited < 15000; waited += 50) {
                                    const int ph = mb_phase();
                                    if (ph == MB_READY || ph == MB_FAILED) break;
                                    SDL_Delay(50);
                                }
                                if (mb_phase() != MB_READY) {
                                    fprintf(stderr, "MPLOBBY|FAIL|join|the game list: %s\n",
                                            mb_error());
                                    state = APP_DONE; break;
                                }
                                n = mb_rows(found, MB_MAX_ROWS);
                                for (k = 0; k < n; k++) {
                                    /* The same judgement the screen makes: a full game and
                                       a game built against another order wire are both
                                       there to be seen and neither is there to be joined. */
                                    /* EITHER KIND OF ROW, which is what the list carries
                                       and what the screen's own JOIN has always handled.
                                       This loop took relayed rows only, so a direct game
                                       could be published and drawn and never joined from
                                       here -- and the one arrangement that needs no relay
                                       at all, and so is the only one a gate can run
                                       offline, was the one it refused. */
                                    if (found[k].relay ? !found[k].room[0]
                                                       : !found[k].addr[0]) continue;
                                    if (found[k].players_now >= found[k].players_max) continue;
                                    if (abi != 0 && found[k].abi != 0 && found[k].abi != abi)
                                        continue;
                                    got = k;
                                    break;
                                }
                                if (got < 0) {
                                    fprintf(stderr, "MPLOBBY|FAIL|join|no game in the list "
                                                    "this build can join (%d listed)\n", n);
                                    state = APP_DONE; break;
                                }
                                if (found[got].relay) {
                                    snprintf(picked, sizeof picked, "%s", found[got].room);
                                    g_mpRoom = picked;
                                    printf("MPLOBBY|join|from-list|%s|%s\n",
                                           found[got].name, picked);
                                } else {
                                    snprintf(jaddrbuf, sizeof jaddrbuf, "%s", found[got].addr);
                                    jaddr = jaddrbuf;
                                    if (found[got].port) jport = found[got].port;
                                    printf("MPLOBBY|join|from-list|%s|%s:%u\n",
                                           found[got].name, jaddr, (unsigned)jport);
                                }
                                fflush(stdout);
                            }
                            if (g_mpRoom) {
                                unsigned long room = 0ul;
                                if (!rc_decode(g_mpRoom, &room)) {
                                    fprintf(stderr, "MPLOBBY|FAIL|join|'%s' is not a room code. "
                                            "They look like #K7M-3QX.\n", g_mpRoom);
                                    state = APP_DONE; break;
                                }
                                nm_relay_next(g_mpRelay ? g_mpRelay : NM_RELAY_HOST,
                                              g_mpRelayPort, rc_draw_peer_id(), room);
                                jaddr = NULL;
                            }
                            if (!nm_lobby_join(jaddr, jport, abi, jscen, g_mpPass)) {
                                fprintf(stderr, "MPLOBBY|FAIL|join|%s\n", nm_lobby_error());
                                state = APP_DONE; break;
                            }
                            printf("MPLOBBY|join|asked\n"); fflush(stdout);
                        }
                        while (SDL_GetTicks() - t0 < (unsigned)g_mpWaitMs) {
                            const int ls = nm_lobby_poll();
                            /* AND NOT WHILE A PRESSED START IS IN THE AIR. Both lobby
                               screens learned this guard and this door did not, which is
                               the door the relayed gates drive: from the press until the
                               match begins netmatch seats nobody, so every row still
                               offered is a door that will not open. */
                            const bool mpOpen = !nm_lobby_start_pending() && !nm_lobby_starting();
                            if (g_mpHost && mpOpen && g_mpWaitMs > 30000 && !nm_is_relayed())
                                /* With the room's order wire and map fingerprint, as the
                                   screen's own advert carries them, so a browser can tell a
                                   Red Alert room from a Tiberian Dawn one before it asks. */
                                nb_announce(nm_lobby_name(), nm_lobby_setup()->scenario, NULL,
                                            NM_PORT_DEFAULT,
                                            nm_lobby_filled(), nm_lobby_wanted(),
                                            nm_lobby_locked(), nm_abi(), nm_scen(), nm_build());
                            /* AND ONTO THE PUBLIC LIST, for a relayed room. The screen
                               does this from its own lobby; this path has no screen, so
                               it says the same thing here. It is what lets a whole
                               relayed game be opened, listed, found and joined without a
                               hand on the machine, which is the only way any of it can be
                               gated. */
                            const int pubRelayed = nm_is_relayed() && nm_room_code()[0];
                            if (g_mpHost && mpOpen && (pubRelayed || g_mpPublic)
                                && (lastBeat == 0
                                    || SDL_GetTicks() - lastBeat > MB_BEAT_MS)) {
                                MB_Row pub;
                                lastBeat = SDL_GetTicks();
                                memset(&pub, 0, sizeof pub);
                                snprintf(pub.name, sizeof pub.name, "%s", nm_lobby_name());
                                snprintf(pub.scenario, sizeof pub.scenario, "%s",
                                         nm_lobby_setup()->scenario);
                                snprintf(pub.map, sizeof pub.map, "%s",
                                         nm_lobby_setup()->scenario);
                                /* ONE OF THE TWO, NEVER BOTH: a relayed row carries a code
                                   and no address, a direct one a port the list pairs with
                                   the address it saw the beat come from. */
                                if (pubRelayed)
                                    snprintf(pub.room, sizeof pub.room, "%s", nm_room_code());
                                else
                                    pub.port = NM_PORT_DEFAULT;
                                pub.relay = pubRelayed ? 1 : 0;
                                pub.players_now = nm_lobby_filled();
                                pub.players_max = nm_lobby_wanted();
                                pub.locked = nm_lobby_locked();
                                pub.abi = nm_abi();
                                pub.scen = nm_scen();
                                mb_publish(&pub);
                            }
                            if (ls == NM_LOBBY_STARTED) { started = 1; break; }
                            if (ls == NM_LOBBY_REFUSED || ls == NM_LOBBY_FAILED) {
                                fprintf(stderr, "MPLOBBY|FAIL|%s\n", nm_lobby_error()); break;
                            }
                            if (g_mpHost) {
                                /* THE PEOPLE WHO ARE HERE, the same rule the screen's
                                   START now uses: an eight seat room does not wait for
                                   six players who are never coming. */
                                /* AND PRESSED AS OFTEN AS IT IS TRUE, which costs nothing:
                                   nm_lobby_start holds the press until every seat's round
                                   trip is in and ignores a press while one is held. The
                                   wait for the measurement used to live HERE, as a grace
                                   this loop counted for itself, which fixed this door and
                                   left both screens starting rooms on a lookahead nobody
                                   had measured. It lives behind the button now. */
                                /* A room with computers in it is "ready" with nobody
                                   but the host, so with --mpbots the headless host also
                                   waits for its joiner to sit down. */
                                if (nm_lobby_all_ready() && (g_mpBots == 0 || nm_lobby_filled() >= 2)) {
                                    if (g_mpScreenStart) { handed = 1; break; }
                                    nm_lobby_start();
                                }
                            } else if (nm_lobby_seat() >= 0 && !nm_lobby_my_ready()) {
                                /* --mpmyseat HOUSE,COLOUR: this joiner asks for its own
                                   row first, the request the room screen sends. Once. */
                                static int asked = 0;
                                if (g_mpMyHouse >= 0 && !asked) {
                                    asked = 1;
                                    nm_lobby_set_my_seat(g_mpMyHouse, nm_lobby_seat(),
                                                         g_mpMyColour, -1);
                                    printf("MPLOBBY|join|seat=%d|asked house=%d colour=%d\n",
                                           nm_lobby_seat(), g_mpMyHouse, g_mpMyColour);
                                    SDL_Delay(400);
                                    continue;
                                }
                                nm_lobby_set_ready(1);
                                printf("MPLOBBY|join|seat=%d|ready\n", nm_lobby_seat()); fflush(stdout);
                            }
                            SDL_Delay(10);
                        }
                        if (handed) {
                            /* THE ROOM IS THE SCREEN'S NOW. Nothing above pressed START, so
                               the lobby screen below is the only thing that can, and its
                               button is the door under test. */
                            printf("MPLOBBY|host|screen-start|seated=%d\n", nm_lobby_filled());
                            fflush(stdout);
                            r = DMS_MP_LOBBY;
                        } else {
                            if (!started) {
                                fprintf(stderr, "MPLOBBY|FAIL|the room never started in %d s\n", g_mpWaitMs / 1000);
                                if (g_mpWaitMs > 30000 && !nm_is_relayed()) nb_announce_close();
                                mb_unpublish();
                                nm_lobby_cancel(); state = APP_DONE; break;
                            }
                            /* A GAME THAT HAS STARTED IS NOT AN OPEN GAME. Leaving it listed
                               offers every browser a row that refuses everyone who clicks it. */
                            mb_unpublish();
                            /* BOTH SIDES BOOT FROM THE SETUP THE ROOM AGREED ON, including
                               the host. Letting the host boot from its own screen instead was
                               the first desync this gate caught: the screen's AI count was its
                               default while the setup on the wire said two humans and no
                               computers, so the host made three players and the joiner two,
                               and frame 0 already differed. There is one description of a
                               match and it is the one that travelled. */
                            if (!mp_lobby_from_match(&mplob)) {
                                fprintf(stderr, "MPLOBBY|FAIL|the agreed map is not here\n");
                                nm_lobby_cancel(); state = APP_DONE; break;
                            }
                            printf("MPLOBBY|started|seat=%d|host=%d|map=%s\n", nm_lobby_seat(),
                                   nm_lobby_is_host(), g_skirmish[mplob.map].scen.c_str());
                            fflush(stdout);
                            mp_have_setup = true;
                            /* r, not a goto: DMS_MP_PLAY falls through every arm below to the
                               mp_play label on its own, and a goto from here would jump over
                               the declarations those arms make -- which C++ refuses and which
                               is the right refusal. */
                            r = DMS_MP_PLAY;
                        }
                    } else {
                        r = dms_multiplayer(&menu, &mp, nsp, abi, scen);
                    }
                    {
                        if (g_mpPlay) {
                            /* The surface, for the record, then out: a harness that came
                               back to the menu and sat there waiting for a hand would
                               look exactly like the freeze it exists to catch. */
                            char path[512];
                            snprintf(path, sizeof path, "%s/mpplay_surface.png", g_shotDir);
                            dms_write_shot(&menu, path);
                            state = APP_DONE;
                            break;
                        }
                        if (r == DMS_QUIT) { state = APP_DONE; break; }
                        if (r == DMS_CANCEL) break;
                        if (r == DMS_MP_LOBBY) {
                            /* A ROOM IS OPEN. The lobby screen is the waiting room: the
                               same map list, the same rules, the same roster, refused for
                               a joiner everywhere except its own seat. */
                            SK_Prev* prev = skirmish_previews();
                            const int net = nm_lobby_is_host() ? 1 : 2;
                            /* --mpscreenstart: the one scripted press, on the host only. */
                            DMS_LobbyProbe sprobe;
                            const int scripted = g_mpScreenStart && g_mpHost && net == 1;
                            memset(&sprobe, 0, sizeof sprobe);
                            if (scripted) {
                                int k;
                                memset(g_mpScreenScript, 0, sizeof g_mpScreenScript);
                                g_mpScreenScript[0].item = SK_I_PLAY;
                                g_mpScreenScript[0].fx = 500;
                                g_mpScreenScript[0].fy = 500;
                                for (k = 1; k <= MP_SCREEN_IDLE; k++)
                                    g_mpScreenScript[k].key = SDLK_F13;
                                g_mpScreenScript[MP_SCREEN_IDLE + 1].key = SDLK_ESCAPE;
                                sprobe.script = g_mpScreenScript;
                                sprobe.steps = MP_SCREEN_IDLE + 2;
                            }
                            const int lr = dms_lobby_net(&menu,
                                                         g_skirmishMaps.empty()
                                                             ? NULL : &g_skirmishMaps[0],
                                                         (int)g_skirmishMaps.size(), prev,
                                                         &mplob, scripted ? &sprobe : NULL,
                                                         net);
                            if (lr == DMS_QUIT) { state = APP_DONE; break; }
                            if (scripted && lr != DMS_MP_PLAY) {
                                fprintf(stderr, "MPLOBBY|FAIL|START GAME on the lobby screen "
                                                "never started the room (rc=%d)\n", lr);
                                nm_lobby_cancel(); state = APP_DONE; break;
                            }
                            if (scripted) {
                                printf("MPLOBBY|started|seat=%d|host=%d|door=screen\n",
                                       nm_lobby_seat(), nm_lobby_is_host());
                                fflush(stdout);
                            }
                            if (lr == DMS_MP_PLAY) {
                                mp_have_setup = true;
                                goto mp_play;
                            }
                            /* Cancelled or refused: the room is closed, back to the tabs,
                               and a refusal or a timeout goes with it onto the browser's
                               status line, by name. A plain CANCEL leaves no error. */
                            if (nm_lobby_error() && nm_lobby_error()[0])
                                snprintf(mp.status, sizeof mp.status, "%s", nm_lobby_error());
                            continue;
                        }
                        if (r == DMS_MP_PLAY) {
                        mp_play:
                            /* A RED ALERT ROOM STARTS ON THE ROOM'S OWN SETUP, the one the
                               wire holds, on host and joiner alike: its countries, rules
                               and seed are what every peer agreed, where the screen's own
                               answer carries no seed. */
                            if (g_ra3dPreview && nm_active()) {
                                SK_Lobby agreed;
                                if (mp_lobby_from_match(&agreed)) mplob = agreed;
                            }
                            /* The lobby armed the match. Everything the engine needs is
                               already decided, so this is the skirmish path with the net
                               match already live: net_match_prepare sees nm_active() and
                               leaves the handshake alone -- and boot_brain throws the
                               lockstep switch itself on that path (net_arm_lockstep). */
                            if (!nm_active() || mplob.map < 0
                                || mplob.map >= (int)g_skirmish.size()) {
                                /* Two refusals, both of which used to be undefined
                                   behaviour: a play with no live match would boot with
                                   net_mode set and no address; a play with no map would
                                   index g_skirmish past its end. */
                                fprintf(stderr, "menu: refusing to start a match with %s\n",
                                        nm_active() ? "no map chosen" : "no room open");
                                nm_lobby_cancel();
                                nb_announce_close();
                                continue;
                            }
                            static char mpscen[16], mppack[64], mpdir[1024];
                            snprintf(mpscen, sizeof mpscen, "%s",
                                     g_skirmish[mplob.map].scen.c_str());
                            snprintf(mppack, sizeof mppack, "%s",
                                     g_skirmish[mplob.map].pack.c_str());
                            const bool userMap = (size_t)mplob.map >= g_skirmishUserFrom;
                            snprintf(mpdir, sizeof mpdir, "%s%s", base_dir(opt.dir),
                                     userMap ? "user_maps/" : "");
                            if (!g_ra3dPreview) {
                                opt.scen = mpscen;
                                opt.pack = mppack;
                                opt.dir = mpdir;
                            }
                            opt.reskin = !g_ra3dPreview && userMap ? 1 : 0;
                            opt.skirmish = 1;
                            opt.net_mode = nm_lobby_is_host() ? 1 : 2;
                            opt.net_players = nm_lobby_wanted();
                            if (g_ra3dPreview) ra_lobby_apply(&opt, &mplob);
                            else skirmish_apply(&opt, &mplob);
                            /* THIS MACHINE'S OWN SEAT. skirmish_apply takes the side from
                               the roster's seat 0, which is the HOST's; a joiner is in
                               another seat and plays that seat's house, exactly as the
                               command-line handshake sets it (net_match_prepare's joiner
                               arm). Without this every joiner booted as seat 0's house
                               and two peers ran two different matches from tick one. */
                            if (!nm_lobby_is_host() && nm_lobby_setup()
                                && nm_lobby_seat() >= 0 && nm_lobby_seat() < NM_MAX_SEATS)
                                opt.side = g_ra3dPreview
                                    ? ra_sk_country_soviet(nm_lobby_setup()->house[nm_lobby_seat()])
                                    : nm_lobby_setup()->house[nm_lobby_seat()];
                            g_camp.active = 0;
                            state = APP_GAME;
                            break;
                        }
                    }
                }
            } else if (choice == DM_VISUALS) {
                /* The screen itself lives in the renderer: it is the same dialog the
                   pause menu walks to, so there is one Visuals page in the program and
                   not two that can drift. */
                if (game_visuals_open(win, opt.dospack, NULL))
                    state = APP_DONE;
            } else if (choice == DM_LOAD) {
                /* LOAD MISSION. The slot dialog is the renderer's (the same one the
                   pause menu opens), run on this window; the slot it names is booted
                   through load_slot_prepare, which is also what a pause-dialog load of
                   another mission's slot goes through. */
                if (g_harnessTicks > 0 && g_harnessLoad) {
                    /* RETURN on the dialog loads its first row, the newest save. Pushed
                       HERE, after the menu loop has returned, because that loop drains
                       the whole queue before it acts on a click and would have eaten a
                       key pushed beside it. */
                    SDL_Event k;
                    memset(&k, 0, sizeof k);
                    k.type = SDL_KEYDOWN;
                    k.key.state = SDL_PRESSED;
                    k.key.keysym.sym = SDLK_RETURN;
                    SDL_PushEvent(&k);
                    printf("HARNESS|keys|RETURN on the Load Mission dialog\n");
                    fflush(stdout);
                }
                const int sl = game_load_menu_open(win, opt.dospack, NULL);
                if (sl == -2) {
                    state = APP_DONE;                 /* the window was closed */
                } else if (sl >= 0) {
                    if (load_slot_prepare(&opt, sl)) {
                        state = APP_GAME;
                    } else if (g_loadWidthRefused) {
                        /* A save another kind of build wrote: the player is told why, and
                           the menu comes back with nothing booted. An automated run draws
                           the same notice once, into its shot folder (--shotdir, the
                           working folder by default), so the box a player gets is seen
                           and not only logged, and then ends, since its next pass would
                           choose the same row. */
                        if (g_harnessTicks > 0 && g_harnessLoad) {
                            char path[512];
                            path[0] = 0;
                            if (g_shotDir)
                                snprintf(path, sizeof path, "%s/h_loadrefused%d.png",
                                         g_shotDir, round + 1);
                            const int drawn = game_notice_open(win, opt.dospack, DS_WIDTH_CAPTION,
                                                               ds_width_refusal(DS_HOST_WIN64),
                                                               path);
                            printf("HARNESS|load|refused|notice=%s|shot=%s\n",
                                   drawn == 0 ? "drawn" : "not drawn", path[0] ? path : "none");
                            printf("HARNESS|load|refused|the run ends without a mission\n");
                            fflush(stdout);
                            state = APP_DONE;
                        } else if (!shell_automated()
                                   && game_notice_open(win, opt.dospack, DS_WIDTH_CAPTION,
                                                       ds_width_refusal(DS_HOST_WIN64),
                                                       NULL) == -2) {
                            state = APP_DONE;
                        }
                    }
                }
            } else {
                /* Anything else the DOS menu drew and this build has not built puts
                   you back where you were rather than pretending. */
                fprintf(stderr, "menu: %s is not implemented yet\n", dm_item_label(choice));
            }
            continue;
        }

        /* ---- the campaign screens ------------------------------------------------ */
        if (state == APP_SIDESELECT) {
            int side;
            if (g_ra3dPreview) {
                char path[512];
                char difficulty_path[512];
                const char* side_shot = NULL;
                const char* difficulty_shot = NULL;
                if (g_harnessTicks > 0 && g_shotDir) {
                    snprintf(path, sizeof path, "%s/h_side%d.png", g_shotDir, round + 1);
                    side_shot = path;
                    snprintf(difficulty_path, sizeof difficulty_path, "%s/h_difficulty%d.png",
                             g_shotDir, round + 1);
                    difficulty_shot = difficulty_path;
                }
                const int auto_side = g_flowTest > 0 ? camp_autopilot_side
                                    : (g_harnessTicks > 0 ? g_raHarnessSide : -1);
                if (dms_enhanced_menu(&menu)) {
                    /* Enhanced: side and difficulty in one box (dms_ra_enh_side). */
                    int difficulty = 1;
                    side = dms_ra_enh_side(&menu, auto_side,
                            g_harnessTicks > 0 || g_flowTest > 0 ? 1 : -1, side_shot, &difficulty);
                    if (side == DMS_CANCEL) { state = APP_MENU; continue; }
                    if (side >= 0) opt.ra_difficulty = difficulty + 1;
                } else {
                const int difficulty = dms_ra_choose_difficulty(&menu,
                        g_harnessTicks > 0 || g_flowTest > 0 ? 1 : -1,
                        difficulty_shot);
                if (difficulty == DMS_CANCEL) { state = APP_MENU; continue; }
                if (difficulty < 0) { state = APP_DONE; continue; }
                opt.ra_difficulty = difficulty + 1;
                side = dms_ra_choose_side(&menu, auto_side, side_shot);
                if (side == DMS_CANCEL) { state = APP_MENU; continue; }
                }
            } else {
                /* Original CHOOSE TV/static screen in both Classic and Enhanced. A harness
                   run of a Funpark row has no hand to press it, so the plate's own
                   autopilot clicks the side --flowside names (GDI by default). */
                const int keep = camp_autopilot;
                if (g_funparkStart && g_harnessTicks > 0) camp_autopilot = 1;
                side = camp_side_select(&camp);
                camp_autopilot = keep;
            }
            if (side < 0) { g_funparkStart = 0; state = APP_DONE; continue; }
            if (!g_ra3dPreview && g_funparkStart) {
                /* THE FUNPARK CHAIN, from the mission the row asked for. Choose_Side
                   played no briefing in Funpark mode (intro.cpp), so neither does this. */
                g_camp.active = 1;
                g_camp.ants = 1;
                g_camp.side = side;
                g_camp.scenario = g_funparkStart;
                g_camp.dir = 'E';
                g_camp.var = 'A';
                g_funparkStart = 0;
                printf("CAMPAIGN|funpark|side=%s|from=%d\n", side ? "NOD" : "GDI",
                       g_camp.scenario);
                fflush(stdout);
                state = APP_BRIEF;
                continue;
            }
            g_camp.active = 1;
            g_camp.ants = 0;
            g_camp.side = side;
            g_camp.scenario = g_flowTest > 0 ? (g_ra3dPreview ? g_raFlowStart
                                                : (side && g_tdFlowStart > 13 ? 13 : g_tdFlowStart))
                                             : 1;
            g_camp.dir = 'E';
            g_camp.var = g_flowTest > 0 && !g_ra3dPreview ? g_tdFlowVar : 'A';
            /* Choose_Side itself plays the scenario-1 briefing (intro.cpp): GDI1
               for GDI; NOD1PRE for Nod (that movie is on the Nod disc and is a
               registered gap until CD-2's set is staged). */
            if (!g_ra3dPreview &&
                !camp_movie(win, au, side ? "NOD1PRE" : "GDI1")) {
                state = APP_DONE; continue;
            }
            state = APP_BRIEF;
            continue;
        }

        if (state == APP_BRIEF) {
            static char scen[12];
            camp_scen_name(scen, sizeof scen);
            if (g_ra3dPreview && g_raScen[0]) {
                snprintf(scen, sizeof scen, "%s", g_raScen);
                g_raScen[0] = 0;
            }
            char intro[16], brief[16], action[16];
            camp_ini_movies(opt.dir, scen, intro, brief, action, sizeof intro);
            printf("CAMPAIGN|brief|%s|intro=%s|brief=%s|action=%s\n",
                   scen, intro, brief, action);
            fflush(stdout);
            /* Start_Scenario's exact exceptions (scenario.cpp): the intro plays
               unless this is Nod scenario 1; the mission briefing plays unless this is GDI
               scenario 1 (Choose_Side already played both sides' first briefing). */
            int ok = 1;
            if (g_ra3dPreview) {
                ok = ok && camp_movie(win, au, intro);
                ok = ok && camp_movie(win, au, brief);
            } else if (g_camp.ants) {
                /* Funpark mode (scenario.cpp Start_Scenario): no intro, the mission briefing
                   and the action movie, whichever mission of the five it is. */
                ok = ok && camp_movie(win, au, brief);
            } else {
                if (g_camp.scenario != 1 || g_camp.side == 0)
                    ok = ok && camp_movie(win, au, intro);
                if (g_camp.scenario > 1 || g_camp.side == 1)
                    ok = ok && camp_movie(win, au, brief);
            }
            ok = ok && camp_movie(win, au, action);
            if (!ok) { state = APP_DONE; continue; }
            /* The final briefing movie restores the music bus for the mission,
               but the menu's INTRO theme may still own that bus until game_boot
               chooses a tactical track. Stop that source before the transition. */
            if (g_ra3dPreview) cnc_music_stop(au);

            static char packname[48];
            snprintf(packname, sizeof packname, "%s", g_ra3dPreview ?
                     "ra3d/SCG01EA.pack" : "");
            /* A Red Alert mission converted for the 3D modes carries its own scene,
               ra3d/3d/<SCEN>.pack (tools/ra3d/bake-3d-mission.py): its own terrain on
               Red Alert's own snow bank and its heights. Every other mission keeps the
               shared placeholder, and the renderer keeps those in Classic. */
            if (g_ra3dPreview) {
                char own[48];
                snprintf(own, sizeof own, "ra3d/3d/%s.pack", scen);
                FILE* pf = fopen(own, "rb");
                if (pf) {
                    fclose(pf);
                    snprintf(packname, sizeof packname, "%s", own);
                }
            }
            if (!g_ra3dPreview)
                snprintf(packname, sizeof packname, "%s.pack", scen);
            /* A Funpark mission ships no pack: it borrows its theater's and is re-skinned
               from its own .BIN and .HGT, as its Special Ops row does. Every other
               campaign mission plays its own pack as it is. */
            if (!g_ra3dPreview) {
                opt.reskin = 0;
                if (g_camp.ants) {
                    char ini[1024];
                    opt.dir = base_dir(opt.dir);
                    snprintf(ini, sizeof ini, "%s%s.INI", opt.dir, scen);
                    snprintf(packname, sizeof packname, "%s", theater_donor_pack(ini));
                    opt.reskin = 1;
                }
            }
            opt.scen = scen;
            opt.pack = packname;
            if (g_ra3dPreview)
                printf("RA3D|start|%s|original mission|scene=%s\n", scen, packname);
            state = APP_GAME;
            continue;
        }

        /* ---- APP_GAME ------------------------------------------------------------ */
        round++;
        printf("APP|game|round=%d\n", round);
        fflush(stdout);

        if (g_harnessTicks > 0)
            printf("HARNESS|rss|round=%d|before-boot=%ld KiB|footprint=%ld KiB|resident=%ld KiB\n",
                   round, heap_kib(), phys_kib(), res_kib());

        opt.forcewin_ticks = g_flowTest ? g_flowTest : (g_harnessTicks > 0 ? g_harnessWin : 0);
        opt.forcewin_real = g_flowTest > 0 && g_raFlowRealWin;
        /* THE CAMPAIGN POSITION GOES DOWN WITH THE MISSION, so a save made in it
           records where the campaign has got to, and comes back up after the mission
           so a load can move it. Both calls existed for as long as the save layer has;
           neither was made, and every slot recorded a campaign of nothing. */
        game_set_campaign(g_camp.active, g_camp.side, g_camp.scenario, g_camp.dir,
                          g_camp.var);
        game_diagnostics_phase(4,0);
        if (!game_boot(win, &opt)) {
            game_diagnostics_phase(9,2);
            /* A REFUSED START SAYS WHY, in the log for the harness and on the glass for
               the player. Before this the menu simply came back, which reads as a Play
               button that does nothing, and the report that describes it cannot be
               worked. The sentence is the boot path's own (game_boot_refusal); the
               shell only carries it. Automated runs never open a window that waits for
               a hand, which is the same rule every other modal on this shell obeys. */
            const char* why = game_boot_refusal();
            fprintf(stderr, "app: the mission failed to start; back to the menu\n");
            printf("BOOTFAIL|%s|%s\n", opt.scen ? opt.scen : "", why);
            fflush(stdout);
            g_harnessFails++;
            opt.load_slot1 = 0;
            if (!shell_automated()) {
                if (game_notice_open(win, opt.dospack, "Unable to start mission", why,
                                     NULL) == -2) {
                    state = APP_DONE;
                    continue;
                }
            }
            state = APP_MENU;
            continue;
        }
        /* Consumed by the boot. A Restart from the pause dialog boots the scenario
           again from the beginning, which is what 1995's Do_Restart does. */
        opt.load_slot1 = 0;

        if (g_harnessTicks > 0)
            printf("HARNESS|rss|round=%d|after-boot=%ld KiB|footprint=%ld KiB|resident=%ld KiB\n",
                   round, heap_kib(), phys_kib(), res_kib());

        /* A LOBBY MATCH GIVEN --script IS PLAYED BY THE SCRIPT, not by the tick bound. A
           match that only ticks gives no orders, so the world hashes it compares belong to
           two worlds nobody touched, and agreeing proves only that both sides booted the
           same map. game_run_script is the function the command-line net gates play their
           scripts through, so an order given here crosses the same wire a click does, and
           the script's own quit ends the match. */
        const int reason = ((g_mpHost || g_mpJoin || g_ra3dPreview) && opt.script)
                               ? (game_run_script(win, &opt) ? GAME_EXIT_ERROR : GAME_EXIT_MENU)
                               : game_loop(win, &opt);
        printf("APP|game|round=%d|reason=%d\n", round, reason);
        game_log_commit();
        {
            /* The other half of the campaign position: a slot loaded in the mission
               carries the position it was saved at, and the verdict below must judge
               that campaign, not the one this round was started as. */
            int ca = 0, cs = 0, cn = 0, cd = 0, cv = 0;
            game_get_campaign(&ca, &cs, &cn, &cd, &cv);
            g_camp.active = ca;
            g_camp.side = cs;
            g_camp.scenario = cn;
            g_camp.dir = cd ? (char)cd : 'E';
            g_camp.var = cv ? (char)cv : 'A';
        }
        if (g_mpHost || g_mpJoin) {
            /* The match the room armed has been played for its tick bound. Coming back to
               the menu and waiting for a hand is what --mpplay's first draft did, and it
               looks exactly like a hang to the gate that is timing it. */
            /* AND THE MATCH IS CLOSED BEFORE THE PROCESS STOPS. The `continue` below jumps
               over game_shutdown, which is the one place that closes the match down, so
               this door left without saying goodbye to anybody: the other peers waited out
               the full thirty second silence instead of being told, and the line that says
               what the match cost and how often a stuck turn had to be asked for and
               answered was never printed on the door every relayed run uses. */
            /* A MATCH THAT BROKE ENDS ON ITS DEBRIEF ON THIS DOOR TOO, drawn once and
               passed, the way a scripted Red Alert skirmish's is. A player's lobby match
               reaches the debrief through game_loop's NETLOST; this door plays the match
               through the script runner instead and used to leave before any screen, so
               the one screen a broken match changes had no automated way in. The table is
               taken inside game_shutdown, which also says goodbye, so the nm_shutdown
               below is then a no-op.
               A MATCH THAT REACHED A VERDICT ENDS ON IT TOO, as a lobby match a player
               fights to its end does (game_loop's WON and LOST): a scripted match whose
               house is destroyed is then the way to photograph a real board. */
            const GameOverInfo* verdict = game_over_info();
            if (game_net_fail()[0] || (verdict && verdict->valid)) {
                static MatchStats ms;
                game_shutdown();
                ms = *game_match_stats();
                camp_autopilot = 1;
                g_debriefNoWait = 1;
                g_camp.active = 0;
                app_match_score(&camp, &ms);
            }
            nm_shutdown();
            printf("MPLOBBY|done|reason=%d\n", reason);
            fflush(stdout);
            state = APP_DONE;
            continue;
        }
        if (g_harnessTicks > 0)
            printf("HARNESS|rss|round=%d|after-loop=%ld KiB|footprint=%ld KiB|resident=%ld KiB\n",
                   round, heap_kib(), phys_kib(), res_kib());

        if (g_harnessTicks > 0) {
            /* One more frame, read back, THEN swapped: the PNG is provably this
               frame and not the one before it. */
            char name[64];
            game_draw(win);
            gl_probe(win, "after-game-frame");
            double ink = 0.0;
            const unsigned long long dig = frame_digest(win, &ink);
            snprintf(name, sizeof name, "h_game%d.png", round);
            shot(win, name);
            printf("HARNESS|game%d|ink=%.4f|digest=%016llx\n", round, ink, dig);
            if (ink < 0.05 && g_harnessWin > 0 && reason == GAME_EXIT_WON) {
                /* --harnesswin ended the round on a verdict, and the frame after a verdict
                   is its banner on black: that is the screen working, not a blank one. */
                printf("HARNESS|game%d|verdict banner (ink %.4f), the round was won by "
                       "--harnesswin\n", round, ink);
            } else if (ink < 0.05) {
                printf("HARNESS|FAIL|game%d is blank (ink %.4f)\n", round, ink);
                g_harnessFails++;
            }
            SDL_GL_SwapWindow(win);
        }

        /* The verdict must outlive game_shutdown (it wipes per-mission state, and
           the movie/score/map screens run after it). */
        GameOverInfo gover = *game_over_info();
        /* And so must the match's table, for exactly the same reason and one more: the
           renderer fills it INSIDE game_shutdown, at the last moment the engine still
           holds the numbers, so this copy has to be taken after that call rather than
           before it. */
        /* Static: the match's timeline makes the table too large for a thread's stack. */
        static MatchStats mstats;

        /* How long the mission's teardown took, on disk: it hands back every texture,
           buffer and render target the mission made, and a driver that stops in that
           release is otherwise told apart from one that stops later only by guesswork. */
        const Uint32 teardownT0 = SDL_GetTicks();
        /* A MISSION LEFT BY CLOSING THE PROGRAM IS ALREADY ON THE WAY OUT, so the watch
           over the way out starts here and covers this teardown too: it is the largest
           release of GL resources the program makes, and nothing else watches it (the
           mission's own watcher is switched off inside it). Not for a scripted Red Alert
           skirmish, which may go on to another round after its debrief. */
        if (reason == GAME_EXIT_APP && !(g_raSkirmishRan && opt.script)) {
            game_exit_watch();
            game_exit_step("mission-teardown");
        }
        game_shutdown();
        printf("APP|teardown|round=%d|ms=%u\n", round, (unsigned)(SDL_GetTicks() - teardownT0));
        game_log_commit();
        mstats = *game_match_stats();

        /* THE SAMPLE THE LIMIT IS ASSERTED ON IS TAKEN HERE, AFTER THE TEARDOWN, and it
           used to be taken before it, the moment game_loop returned. The question this
           gate asks is "what did the process KEEP once the mission was torn down", and a
           sample taken with the mission still fully loaded answers a different one: it
           carries every allocation the match itself was holding, which varies with how
           the match went, and buries the thing being looked for under that variation.
           The block's own comment claimed the shutdown position all along. */
        if (g_harnessTicks > 0) {
            const long kept = heap_kib();
            printf("HARNESS|rss|round=%d|after-shutdown=%ld KiB|footprint=%ld KiB"
                   "|resident=%ld KiB\n", round, kept, phys_kib(), res_kib());
            if (round >= 1 && round <= RSS_MAX_ROUNDS)
                g_rssAfterRound[round - 1] = kept;
            /* Printed, not asserted on: one cycle against the one before it is inside its
               own noise either way round. The assertion is the trend across the whole
               run, at the end of this function. */
            if (round >= 2 && round <= RSS_MAX_ROUNDS)
                printf("HARNESS|rss|round=%d|growth=%ld KiB over round %d (live heap)\n",
                       round, kept - g_rssAfterRound[round - 2], round - 1);
        }

        if (g_flowTest && round >= g_flowRounds) {
            printf("FLOWTEST|complete|%d missions booted and returned through the "
                   "full flow\n", round);
            fflush(stdout);
            state = APP_DONE;
        }
        else if (g_raSkirmishRan && opt.script) {
            /* A scripted --raskirmish run ends with its match, through the debrief: the
               script is the player. Another round plays the match again when the harness
               asked for rounds (see the --raskirmish route). */
            printf("APP|raskirmish|done|reason=%d\n", reason);
            fflush(stdout);
            g_camp.active = 0;
            g_debriefNoWait = 1;
            if (!app_match_score(&camp, &mstats)) state = APP_DONE;
            else state = g_raSkirmishScen[0] ? APP_MENU : APP_DONE;
        }
        else if (g_lobbyPlay) {
            /* THE ONE THING A SCREENSHOT CANNOT SHOW: whether the teams the drop down
               set actually formed inside the brain. game_skirmish_teams_ok compares the
               engine's own Get_Ally_Flags against the seats the lobby put on the human's
               team; a disagreement fails the RUN, so the gate that already drives this
               route catches it without needing to know what an ally flag is. */
            const int tok = game_skirmish_teams_ok();
            printf("LOBBYPLAY|teams|%s\n",
                   tok > 0 ? "the alliance the lobby asked for is the one the engine built"
                           : (tok == 0 ? "MISMATCH between the lobby and the engine"
                                       : "no skirmish was started"));
            if (tok <= 0) rc = 1;
            printf("LOBBYPLAY|complete|the match the lobby described booted and "
                   "returned\n");
            fflush(stdout);
            /* AND IT ENDS ON ITS DEBRIEF, drawn once into the shot folder, the way a
               scripted Red Alert skirmish's does: the one automated way to see the board
               and the graph of a real Tiberian Dawn skirmish against computers. */
            g_debriefNoWait = 1;
            g_camp.active = 0;
            (void)app_match_score(&camp, &mstats);
            state = APP_DONE;
        }
        else if (reason == GAME_EXIT_APP) { state = APP_DONE; }
        else if (reason == GAME_EXIT_ERROR) { rc = 1; state = APP_DONE; }
        else if (reason == GAME_EXIT_NETLOST) {
            /* A MATCH THAT BROKE STILL ENDS ON THE DEBRIEF. Until 7 Sep 2026 a desync or
               a peer that went quiet came back as GAME_EXIT_ERROR and took this branch's
               neighbour: rc = 1 and APP_DONE, which is the application closing. The
               player had been playing for twenty minutes, the window vanished off the
               desktop, and the only account of it was a line in a log file they have to
               be told how to find. It reads as a crash because it is indistinguishable
               from one.

               Same screen as every other ending, with the reason on it, and then the
               menu -- so the next thing a player does is host another game rather than
               find the icon again. rc stays 0: the game did not fail, a match did. */
            /* The line itself is printed by the renderer, at the point the decision is
               made, so cnc_eyes and opencnc3d say the same thing once each rather than the
               app saying it a second time. */
            g_camp.active = 0;
            if (!app_match_score(&camp, &mstats))
                state = APP_DONE;
            else
                state = APP_MENU;
        }
        else if (reason == GAME_EXIT_LOADSLOT) {
            /* LOAD MISSION named another mission's slot: boot that mission with the
               slot to load, exactly as the main menu's Load Mission does. */
            const int sl = game_pending_load_slot();
            if (sl >= 0 && load_slot_prepare(&opt, sl)) {
                state = APP_GAME;
            } else {
                fprintf(stderr, "app: the slot to load (%d) could not be described; back "
                                "to the menu\n", sl);
                /* (the pause dialog refuses such a slot before it leaves the mission, so
                   this is only a slot whose payload changed in between) */
                g_camp.active = 0;
                state = APP_MENU;
                if (g_loadWidthRefused && !shell_automated()
                    && game_notice_open(win, opt.dospack, DS_WIDTH_CAPTION,
                                        ds_width_refusal(DS_HOST_WIN64), NULL) == -2)
                    state = APP_DONE;
            }
        }
        else if (reason == GAME_EXIT_RESTART) {
            /* RESTART MISSION. Straight back into APP_GAME with the same opt and the
               same g_camp, so a restarted campaign mission is still a campaign mission
               and still knows which one it is. Never APP_BRIEF: 1995's Do_Restart calls
               Start_Scenario with briefing = false (scenario.cpp:728), and a player who
               has just asked to start over does not want the mission briefing again.

               There is no new teardown here and none is needed. game_shutdown has
               already run by this point, and booting the same scenario name again is
               byte for byte the sequence the campaign runs between mission one and
               mission two: CNC_Start_Custom_Instance begins with Clear_Scenario
               (dllinterface.cpp:1413) and then re-reads the INI. */
            printf("RESTART|boot|scen=%s\n", opt.scen ? opt.scen : "");
            fflush(stdout);
            state = APP_GAME;
        }
        else if ((reason == GAME_EXIT_WON || reason == GAME_EXIT_LOST) && g_camp.active) {
            /* Do_Win / Do_Lose, the after-mission half. */
            if (!camp_movie(win, au, gover.movie) ||
                !camp_movie(win, au, gover.movie2) ||
                !camp_movie(win, au, gover.movie3) ||
                !camp_movie(win, au, gover.movie4)) {
                state = APP_DONE; continue;
            }
            if (reason == GAME_EXIT_LOST) {
                /* DOS confirms a replay; this build goes straight back into the
                   briefing chain for the same scenario (registered simplification). */
                printf("CAMPAIGN|retry|scenario=%d\n", g_camp.scenario);
                fflush(stdout);
                state = APP_BRIEF;
                continue;
            }
            if (!g_ra3dPreview && g_camp.ants) {
                /* Funpark (scenario.cpp Do_Win): no score screen and no map in Funpark
                   mode, straight on to the next mission; the fifth ends the chain. */
                if (g_camp.scenario >= SPECOP_FUNPARK_LAST) {
                    printf("CAMPAIGN|complete|FUNPARK\n");
                    g_camp.active = 0;
                    g_camp.ants = 0;
                    state = APP_MENU;
                } else {
                    g_camp.scenario++;
                    g_camp.var = 'A';
                    printf("CAMPAIGN|funpark|next=%d\n", g_camp.scenario);
                    state = APP_BRIEF;
                }
                fflush(stdout);
                continue;
            }
            const RaCampaignFlags ra_flags = g_ra3dPreview
                ? ra_campaign_flags(opt.dir, opt.scen) : RaCampaignFlags{0, 0, 0, 0};
            CampScore cs;
            memset(&cs, 0, sizeof cs);
            cs.score = gover.score;
            cs.leadership = gover.leadership;
            cs.efficiency = gover.efficiency;
            cs.base_points = gover.base_points;
            cs.nod_killed = gover.nod_killed;
            cs.gdi_killed = gover.gdi_killed;
            cs.civ_killed = gover.civ_killed;
            cs.nod_bldg = gover.nod_bldg;
            cs.gdi_bldg = gover.gdi_bldg;
            cs.civ_bldg = gover.civ_bldg;
            cs.credits = gover.credits;
            cs.minutes = gover.minutes;   /* the TIME clock on the score screen */
            cs.win = 1;
            if (!ra_flags.skip_score &&
                (g_ra3dPreview
                     ? camp_ra_score(&camp, &cs, g_camp.side, g_camp.scenario)
                     : camp_score(&camp, &cs, g_camp.side, g_camp.scenario)) < 0) {
                state = APP_DONE;
                continue;
            }
            if (!camp_movie(win, au, gover.after_score_movie)) {
                state = APP_DONE;
                continue;
            }
            if(g_ra3dPreview && g_camp.ants) {
                if(ra_flags.one_time || g_camp.scenario>=4){
                    printf("CAMPAIGN|complete|ANTS\n");g_camp.active=0;g_camp.ants=0;state=APP_MENU;
                } else {g_camp.scenario++;g_camp.var='A';state=APP_BRIEF;}
                continue;
            }
            /* RA's campaign endings are data-driven: both sides finish at 14.
               TD retains its historical 15/13 campaign boundary. */
            const int last = g_ra3dPreview ? 14 : (g_camp.side ? 13 : 15);
            if (!g_ra3dPreview && g_camp.scenario >= last) {
                /* THE REST OF THE 1995 ENDING (ending.cpp GDI_Ending, Nod_Ending). The
                   engine has named the movies either side of the score (GDIFINA or
                   GDIFINB, then GDIEND1 or GDIEND2; NODFINAL after it) and they have
                   played above. Nod then picks a target over the satellite picture and
                   sees that city fall (NODEND1..4). Both sides then get the Red Alert
                   teaser TRAILER behind the ATTRACT2 still when that movie exists (no
                   disc this project reads carries it), the still again, and the
                   Command & Conquer 2 teaser CC2TEASE. */
                if (g_camp.side) {
                    const int target = camp_nod_target(&camp);
                    if (target < 0) { state = APP_DONE; continue; }
                    char nodend[16];
                    snprintf(nodend, sizeof nodend, "NODEND%d", target);
                    if (!camp_movie(win, au, nodend)) { state = APP_DONE; continue; }
                }
                FILE* trailer = fopen("dosdata/movies/TRAILER.VQA", "rb");
                if (trailer) {
                    fclose(trailer);
                    if (camp_attract(&camp) < 0 || !camp_movie(win, au, "TRAILER")) {
                        state = APP_DONE;
                        continue;
                    }
                }
                if (camp_attract(&camp) < 0 || !camp_movie(win, au, "CC2TEASE")) {
                    state = APP_DONE;
                    continue;
                }
            }
            if (ra_flags.end_game || ra_flags.one_time || g_camp.scenario >= last) {
                printf("CAMPAIGN|complete|%s\n", g_ra3dPreview
                       ? (g_camp.side ? "SOVIET" : "ALLIED")
                       : (g_camp.side ? "NOD" : "GDI"));
                fflush(stdout);
                g_camp.active = 0;
                state = APP_MENU;
                continue;
            }
            if (ra_flags.skip_map) {
                g_camp.var = 'B';
                printf("CAMPAIGN|continue|%s|part=B\n", opt.scen ? opt.scen : "");
                fflush(stdout);
                state = APP_BRIEF;
                continue;
            }
            /* Original TD scenario.cpp skips mission 7 when the commando destroyed
               the airstrip (StructType 11). The callback carried it, but the shell
               discarded the field while taking over campaign progression. */
            const int map_row = camp_map_row(g_ra3dPreview, g_camp.side,
                                             g_camp.scenario, gover.sabotaged_structure);
            if (map_row != g_camp.scenario) {
                g_camp.scenario = map_row;
                printf("CAMPAIGN|sabotage|airstrip|skip=7|next=8\n");
            }
            char dir = g_ra3dPreview ? g_camp.dir : 'E', var = 'A';
            if ((g_ra3dPreview
                     ? camp_ra_mapsel(&camp, g_camp.side, g_camp.scenario, &dir, &var)
                     : camp_mapsel(&camp, g_camp.side, g_camp.scenario, &dir, &var)) < 0) {
                state = APP_DONE;
                continue;
            }
            g_camp.dir = dir;
            g_camp.var = var;
            g_camp.scenario++;
            state = APP_BRIEF;
        }
        else if (reason == GAME_EXIT_WON || reason == GAME_EXIT_LOST) {
            /* A MATCH ENDS ON ITS OWN SCREEN. Same plate, same medallion, same music as
               the campaign's, with a table of what every commander did instead of a
               tally against a designer's par. The Test Map has no table and still just
               goes back to the menu. */
            g_camp.active = 0;
            if (!app_match_score(&camp, &mstats))
                state = APP_DONE;
            else
                state = APP_MENU;
        }
        else {
            /* ANY other way out of a mission -- Abort from the pause dialog above all --
               ends the campaign run. This used to fall through with g_camp.active still
               set, so the campaign stayed "active" for the rest of the session and the
               next mission's verdict, Test Map included, was processed as a campaign
               verdict. */
            g_camp.active = 0;
            /* LEAVE MATCH comes out this door, and a commander who sat and watched the
               rest of a match has as much right to the debrief as one who was still
               standing at the end of it. The table is empty for a campaign abort, and
               app_match_score answers at once when it is. */
            if (!app_match_score(&camp, &mstats))
                state = APP_DONE;
            state = APP_MENU;
        }
    }
    /* THE WAY OUT, each step named and on disk before it runs, and watched on Windows
       (game_exit_step, game_exit_watch). A freeze on leaving the game, on a virtual
       machine's GL driver, left logs that stopped after the sound closed with nothing to
       say which of the steps below never returned.

       THE WINDOW IS HIDDEN BEFORE THE GL CONTEXT IS RELEASED. SDL_DestroyWindow hides it
       anyway, and in doing so leaves full screen (and puts back the desktop's display mode
       after an exclusive one), so this moves that same work ahead of the context's release
       rather than adding any. What it changes is what a player is left with when a driver
       stops inside the release: the desktop, instead of a full-screen picture that holds
       the display and reads as the whole machine having frozen. */
    game_exit_watch();
    game_exit_step("menu");
    camp_close(&camp);

    game_diagnostics_phase(8,0);
    game_diagnostics_end();
    dms_close(&menu);
    game_exit_step("audio");
    game_set_audio(NULL);
    audio_boot_shutdown(au);
    game_exit_step("hide-window");
    SDL_HideWindow(win);
    game_exit_step("gl-context");
    SDL_GL_DeleteContext(ctx);
    game_exit_step("window");
    SDL_DestroyWindow(win);
    game_exit_step("sdl-quit");
    SDL_Quit();
    game_exit_step("process-exit");

    /* THE LEAK ASSERTION IS A TREND ACROSS THE WHOLE RUN, NOT ONE ROUND AGAINST THE ONE
       BEFORE IT, and that is the second half of why this gate used to go red at random.
       One boot/shutdown cycle's live heap moves by several MB in either direction for
       reasons that have nothing to do with leaking -- how much audio was buffered when
       the sample was taken, how much the screenshot path happened to be holding -- so a
       single difference is a coin toss. Measured on this build, per-cycle differences ran
       from -6876 to +6135 KiB with no leak in the code at all.

       So the early rounds are averaged and the late rounds are averaged, and the gate
       asks how far the floor moved between them. Measured over sixteen-round runs of two
       builds, one carrying the three pack leaks and one with them freed:

           leaking    +16003   +23433 KiB
           clean        -114     +954   -2473 KiB

       THE ROUND COUNT IS THE MEASUREMENT, and eight rounds was not enough. At eight the
       same clean build drifted -1817, +1497 and +6762 KiB over three runs, and the top of
       that spread sits inside the range a leaking build gives, so no limit in it could
       tell the two apart. The noise does not grow with the round count and a leak does:
       by sixteen rounds the clean spread is about 3 MB wide while a leak of roughly 2 MB
       a mission has moved 16 MB or more. A third of the rounds at each end, so the two
       samples are independent and the middle is thrown away; it needs six rounds to mean
       anything and says so rather than asserting on two. */
    if (g_harnessTicks > 0 && round >= 6 && round <= RSS_MAX_ROUNDS) {
        const int k = round / 3;
        long early = 0, late = 0;
        for (int i = 0; i < k; i++) early += g_rssAfterRound[i];
        for (int i = round - k; i < round; i++) late += g_rssAfterRound[i];
        early /= k;
        late  /= k;
        printf("HARNESS|rss|trend|first %d round(s) %ld KiB -> last %d round(s) %ld KiB"
               "|drift=%ld KiB over %d cycles (live heap, limit %d)\n",
               k, early, k, late, late - early, round, RSS_GROWTH_LIMIT_KIB);
        if (late - early > RSS_GROWTH_LIMIT_KIB) {
            printf("HARNESS|FAIL|the live heap after a mission is torn down is %ld KiB "
                   "higher at the end of %d boot/shutdown cycles than at the start "
                   "(limit %ld KiB): something a mission allocates is not being given "
                   "back\n", late - early, round, (long)RSS_GROWTH_LIMIT_KIB);
            g_harnessFails++;
        }
    } else if (g_harnessTicks > 0 && round < 6) {
        printf("HARNESS|rss|trend|not asserted: %d round(s) is too few, six are needed "
               "for the early and late averages to mean anything\n", round);
    }

    if (g_harnessTicks > 0) {
        printf("HARNESS|end|%d round(s), %d failure(s)\n", round, g_harnessFails);
        if (g_harnessFails) rc = 1;
    }
    return rc;
}
