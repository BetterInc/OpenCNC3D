/* oc3d_options.cpp -- part of the program in opencnc3d.cpp.
 *  What the command line asked for, the test hooks those flags drive, and the lobby scripts. */
#include "oc3d_internal.h"

namespace oc3d {

/* --flowtest support, declared before the campaign helpers that read them; the
   full description sits with the flag parsing below. */
int  g_flowTest = 0;
/* --matchshot: draw the end-of-match debrief from a made-up table and photograph it.
   The screen is otherwise reachable only by playing a match to its finish, which no gate
   can do in a second, and a screen no gate can see is a screen that rots. */
int  g_matchShot = 0;
/* CONTINUE, on the end-of-match screen, goes back where the match came from. A network
   match came from the multiplayer browser and that is where the player wants to be: the
   list of games, ready to join another one. A Skirmish came from the main menu. Set by
   the debrief, consumed by the menu loop on its next pass. */
int  g_backToBrowser = 0;
/* --flowrounds N: how many missions the hands-off flow walks before it stops. The
   default 2 is the old behaviour and proves the LOOP closes (menu -> mission -> win ->
   score -> map -> next mission). Set it to 15 (GDI) or 13 (Nod) to walk the WHOLE
   campaign, which is the only check that every mission in the chain has a pack, a
   .INI, a .BIN and a map-selection row -- 32 of the 36 had never been booted
   once. */
int  g_flowRounds = 2;
int  g_movieBound = 0;
/* ---------------------------------------------------------------------------------- *
 *  The harness.
 *
 *  It does not call dm_hit_test, it does not call game_boot behind the state
 *  machine's back, and it does not count "no crash" as a pass. It pushes the same
 *  SDL_MOUSEBUTTONDOWN/UP pair a hand would produce, on the pixel rectangle the menu
 *  itself says the Start button occupies, and then reads what came out.
 * ---------------------------------------------------------------------------------- */

const char* g_skirmishCfg = NULL; /* explicit private preference path for a harness */
const char* g_controlsCfg = NULL; /* explicit isolated/session preference path */
int  g_harnessTicks = 0;      /* --harness N: engine ticks per visit  */
/* --harnesswin N: under the harness, every mission is won at tick N, the verdict the
   campaign-flow driver fabricates (--flowtest), so a chain of missions started from the
   list can be walked; 0, the default, leaves each round to end on the tick bound. */
int  g_harnessWin = 0;
int  g_harnessRounds = 2;     /* how many times to enter the game     */
const char* g_shotDir = ".";

int  g_harnessFails = 0;

/* --hidden: run with the window never shown, for a measuring run WITH a real audio
   device (the harness is hidden too, but it is also silent, and some measurements --
   the movie tail drain -- only exist when a device is pulling). A visible window
   steals focus, and whoever was typing skips the logo and clicks through the menu
   without meaning to; that is a measured fact, not a guess. */
int  g_hiddenWin = 0;
int  g_remotePlay = 0;   /* --remote: driven over standard input, menu/remote_play.h */
const char* g_visualsShot = NULL;   /* --visualsshot FILE; see the parse below */
const char* g_menuShot = NULL;      /* --menushot FILE; actual menu and theme */
/* --menubench SECONDS [--menubenchdir DIR]: hold the real main menu idle for that long, then
   with a stand-in pointer on the Skirmish button for half as long (at least a second), and
   print one MENUBENCH line per leg: passes, frames a second, how often the panel was drawn
   in software and sent to the card, time asleep and the swap interval. It measures the
   menu's pacing and its redraw-on-change, which a single --menushot frame cannot. Implies
   --hidden and no movies. */
double g_menuBench = 0;
const char* g_menuBenchDir = NULL;
const char* g_introShot = NULL;     /* --introshot DIR; first RA movie frames */
/* --loadmenushot FILE: the main menu's Load Mission dialog, one frame, then out. The
   same instrument --visualsshot is, for the same reason: the screen needs a context
   and nothing else, and a picture is the only proof it draws. */
const char* g_loadMenuShot = NULL;
/* --bootfailshot FILE: attempt the mission start the command line describes, and when
   it is refused, draw the "Unable to start mission" box once, write it, and exit. The
   instrument for the refusal box, the way --loadmenushot is for the slot dialog: the
   box is what a player sees when a mission will not start, and a picture is the only
   proof it draws. The usual way to make the start refuse is a --dylib that does not
   exist. */
const char* g_bootFailShot = NULL;
/* --lobbyshot DIR: open the SKIRMISH LOBBY at boot, drive every control on it with
   synthetic clicks on the rectangles the module itself reports, write a PNG of each
   frame, print the settings block that came out, and quit. It exists because a lobby is
   a screen made almost entirely of controls, and the only two questions worth asking
   about it -- does every label land inside its own box, and does every control write the
   field it claims to -- are both answerable without a human, and neither is answerable
   by "it did not crash". Implies --hidden and no movies. */
const char* g_lobbyShot = NULL;
/* --specopsshot DIR: open the SPECIAL OPS list at boot, write a PNG of its first page
   and one of its last, print every heading in the order it is drawn, and quit. It
   exists so the list's filing can be asserted from outside: which sections are there,
   in what order, and that the Test Map is the last row. */
const char* g_specopsShot = NULL;
/* --harnessscen CODE: the Special Ops row the harness plays instead of the Test Map.
   HOME and then DOWN once per mission row above it, so the list is walked the way a
   hand walks it; a code that is not in the list falls back to END, the Test Map. */
const char* g_harnessScen = NULL;
/* --harnessload: the harness clicks LOAD MISSION instead of SPECIAL OPS and answers the
   slot dialog with RETURN, which loads its first row, the newest save. The mission that
   boots is whichever the slot was saved in, so this is the one route that proves the
   menu's Load Mission end to end: the dialog, the record, the boot and the load. */
int g_harnessLoad = 0;
/* --harnessusermap CODE: the harness's FIRST round plays that user map through the
   USER MAPS list, and every later round goes to Special Ops as before. It exists because
   the one thing a user map does to the shell that outlives it (opt.dir moved into
   user_maps/, the re-skin on) could only be reached by a hand playing one mission and
   then another. */
const char* g_harnessUserMap = NULL;
/* --mpshot FILE: draw the MULTIPLAYER screen and write it, with no network and no
   clicking. It exists for the same reason --lobbyshot does: a screen made of labels is
   checked by arithmetic and by eye, and neither can happen if the only way to reach it is
   to have a second computer on the desk. */
const char* g_mpShot = NULL;
/* --mpaddr: drive the multiplayer screen's own logic for the typed-address path, with no
   window, no network and no second process. What it covers is exactly what changed when
   that field was added -- the two focus chains, the Tab walk, the enablement rules and the
   host:port grammar -- and every one of those is a pure function of state, which is the
   kind of thing a screenshot answers badly and a call answers exactly. */
int g_mpAddrTest = 0;
/* --mpclick: drive the multiplayer screen with synthetic clicks through its real SDL
   loop. --mpaddr asks the screen's pure functions directly and --mpshot draws a state it
   was handed; neither presses anything, so "a row highlights, and clicking it and JOIN
   reaches a lobby" was a claim about this screen that nothing in the tree could check. */
int g_mpClickTest = 0;
/* --mpsort: the game list's order, identity, filters and scroll, asked of the screen's
   pure functions with no network. Sorting and a refill ten times a second are exactly
   where a selection quietly lands on another game, which a call answers exactly and a
   screenshot cannot. */
int g_mpSortTest = 0;
/* --mpsortclick: the same list driven through the real screen loop against a game list on
   this machine, which the caller has seeded with rows. */
int g_mpSortClick = 0;
/* --mpprefs PATH: have --mpsortclick remember the list's settings in PATH, as a player's
   launch remembers them beside the game. --mpprefsread PATH: read PATH the way a player's
   launch does, print what came back, and quit. The two together are a relaunch. */
const char* g_mpPrefsPath = NULL;
const char* g_mpPrefsRead = NULL;
/* --mpping: THE PING COLUMN, measured for real, through the real screen loop against a game
   list, a relay stand-in and two headless rooms on this machine, all started by the
   caller. --mprelay names the stand-in and must be on this machine.
   --mppingdirect PATH / --mppingrelayed PATH: the two rooms' logs, read to count the probes
   each room answered and when. --mppingshot PREFIX: write the live list as pictures. */
int g_mpPing = 0;
const char* g_mpPingDirectLog = NULL;
const char* g_mpPingRelayedLog = NULL;
const char* g_mpPingShot = NULL;
/* --mppublic: put a room that is NOT relayed on the public list, at the address it
   answers on. The screen asks for this with a box that says what it costs; on the command
   line the flag itself is the deliberate act. Without it this path lists relayed rooms
   only, which for a while was written down as the command line already being able to do
   both and was never true. */
int g_mpPublic = 0;
/* --mpclickhost: add the HOST leg to --mpclick. Opt-in and not the default, because
   pressing HOST with INTERNET GAME ticked ARMS A RELAY, and the screen dials the built-in
   one rather than anything --mprelay names, so this leg reaches a public server somebody
   else pays for. Everything else --mpclick does stays on this machine. */
int g_mpClickHost = 0;
/* --lobbyplay N: the same script, but on the REAL route -- click Multiplayer Game on
   the menu, drive the lobby, press Play, and let the state machine boot the match the
   lobby just described for N ticks. --lobbyshot proves the screen; this proves the
   WIRING, because the only thing that can answer "does pressing Play get exactly that
   match" is the engine's own report of the lobby it was handed. */
int g_lobbyPlay = 0;
/* --mpplay MS: click MULTIPLAYER on the menu and let the REAL screen run for MS
   milliseconds, with its network live, then leave. --mpshot proves the labels fit; this
   proves the PATH -- the click, nb_browse_open, and the poll that runs ten times a second
   against a network that may have nothing on it. That path had no gate, and a freeze on it
   reached a release. */
int g_mpPlay = 0;
/* --mphost TICKS / --mpjoin TICKS: THE LOBBY PATH, END TO END, WITH NO HANDS. One process
   opens a room on the real lobby state machine with the shipped skirmish map, the other
   joins it at 127.0.0.1, readies, the host starts, both boot the match the lobby armed
   and play TICKS engine ticks in lockstep, printing the world hash netmatch already
   prints. Given --script as well, a side plays that script instead of the tick bound, so
   the match has orders in it and the hashes compare two worlds that were actually
   played. It exists because the lobby path had no gate at all, and shipped with the
   brain's lockstep switch never thrown -- G199 proves eight peers through the
   command-line handshake, which is a different door into the same engine. */
int g_mpHost = 0, g_mpJoin = 0;
/* --mpmap SCEN: the map the headless room opens on (and the joiner fingerprints), SCM01EA
   unless said. --mpbots N: the host makes the room's last N seats computers.
   --mpmyseat HOUSE,COLOUR: the joiner asks for its own row before it readies, as the room
   screen does; in a Red Alert room HOUSE is a country (0..7). */
const char* g_mpMap = "SCM01EA";
int g_mpBots = 0;
int g_mpMyHouse = -1, g_mpMyColour = -1;
/* --mpscreenstart, beside --mphost: THE SAME HEADLESS ROOM, BUT START IS THE LOBBY SCREEN'S
   OWN BUTTON. The headless host presses START from this file, which is not the door a
   person uses. With this flag the host waits only until the room is full and everyone in
   it is ready, then hands the room to the real lobby screen and clicks START GAME on the
   first frame the button can take it: the quickest hand there is, and so the moment a
   room has had the least chance to measure its link. The match that follows boots from
   what the screen hands back, exactly as a player's does, so NETSYNC on both sides checks
   that path as well. A tail of idle frames and an ESCAPE end a room that never starts,
   and that failure is said by name rather than left to a watchdog. */
int g_mpScreenStart = 0;
/* --mpwait SECONDS / --mpname NAME: the same headless room, but ADVERTISED on
   the LAN and held open this long, so a person on another machine can find it in the
   browser and join it while the host end is driven from a shell. Without --mpwait the
   room is G205's: thirty seconds, no advert, a joiner at 127.0.0.1.
   Without --mpname the room has no name of its own and netmatch gives it the product's
   default, exactly as the multiplayer screen does for an empty name field. It used to be
   named "G205" here, which meant a headless room opened by a second front end was named
   as a gate's room rather than as that front end's, and the one gate that reads the name
   a front end's room carries could never see the product's default on this route. */
int g_mpWaitMs = 30000;
const char* g_mpName = NULL;
/* --mprelay HOST[:PORT] / --mproom #CODE / --mppass WORD: THE SAME HEADLESS ROOM, RUN
   THROUGH A RELAY. Until these existed the relayed path had exactly one door, the two
   click handlers on the multiplayer screen, so the only way to play a relayed match was
   by hand and nothing could gate it. The blocking doors cannot stand in: nm_host and
   nm_join refuse to be relayed because they have no passcode check, and a room with no
   door does not belong on the internet.
   --mprelay also names the server, which matters for more than convenience: the compiled
   in address is one machine in one country, and the lookahead a room agrees is measured
   off the round trip. A relay far enough away is the only way a single machine can
   reproduce a slow link, and a slow link is the one condition under which the lookahead
   rises above the built-in default at all. */
const char*    g_mpRelay = NULL;
unsigned short g_mpRelayPort = NM_RELAY_PORT;
const char*    g_mpRoom = NULL;
/* --mpfromlist: the joiner takes the first game it can join out of the public list,
   instead of being told a code. It is how the browser is driven with no hand on it. */
int            g_mpFromList = 0;
const char*    g_mpPass = NULL;
/* --lobbyhost SECONDS / --lobbyjoin SECONDS: THE JOINER'S OWN ROW, ON THE
   REAL SCREEN, AGAINST A REAL HOST.

   Between them these two close the one hole the other lobby routes leave. --mphost and
   --mpjoin drive the lobby STATE MACHINE and draw no screen at all; --lobbyshot drives the
   real SCREEN and opens no socket. Neither can see the thing a joiner does that nobody
   else does: reach into its OWN row and change it, which is a click on a screen that has
   to become a packet. There was no gate on that at all, and three separate faults on that
   row were found by playing rather than by testing -- a joiner drawn with its own
   defaults instead of the host's,
   a row that was refused because it was somebody else's, and finally a colour and a start
   that could not be changed AT ALL because the send was read after the room was copied
   over the click it was meant to notice.

   --lobbyhost opens a room and holds it for SECONDS. It never presses START: what is under
   test is what the ROOM ends up holding, so the host's whole job is to be a real host,
   apply what arrives under its own rules, and say what its setup now says. --lobbyjoin
   joins that room at 127.0.0.1, waits up to SECONDS to be seated, and then opens the REAL
   lobby screen as a joiner with a script that opens its own row's drop down and picks a
   colour and a start position on it. Both ends print LOBBYSEAT| lines, and the assertion
   is the comparison between them: what the joiner asked for on its screen, and what the
   host's own setup holds afterwards. A pick that never left the joiner is exactly the
   shape of that comparison failing. */
int g_lobbyHostMs = 0, g_lobbyJoinMs = 0;
/* THE ROOM --lobbyhost OPENS, AND THE TWO PICKS --lobbyjoin MAKES ON ITS OWN ROW.

   FOUR SEATS, NOT THE MAP'S EIGHT, and that is a measurement rather than a preference.
   netmatch's lobby_apply_seat refuses a colour that another seat in the room already
   holds, and a room as wide as SCM01EA's eight starts deals seats 0..7 the colours 0..7 --
   so there is no free colour left for anybody to ask for, and this would measure a
   refusal working rather than a pick arriving. A four seat room is what a host blocking
   the other four makes, and it leaves colours 4..7 spoken for by nobody. Starts need no
   such care: every seat's is RANDOM until somebody picks one.

   NEITHER PICK IS A DEFAULT. Seat 1 is dealt colour 1 and no start at all, so colour 5 and
   the fourth start cannot be the values that row would have had anyway -- which is the
   whole point of reading them off the far end of a wire. */
/* THE SCRIPT'S LENGTH, which is also its clock: dms_lobby runs exactly one step per frame
   and a scripted lobby's frame is at least 16 ms however fast the display refreshes (the
   menu's pace keeps that floor while a probe script runs), so the steps between the last pick
   and the ESCAPE that leaves are how long the screen is left running for the room to
   answer. Four picks, then a settle, then the way out. The room polls ten times a second
   and the wire is loopback, so ~700 ms is roughly seven chances to be told; anything that
   needs more than that is a fault and should read as one. */

/* A SK_Lobby FROM THE MATCH THE LOBBY AGREED ON, which is what a joiner has to boot with:
   the same mapping dms_lobby_net_sync makes on the screen, made once more here for the
   headless path that never draws one. Returns 0 when the setup names a map this machine
   does not have. */
int mp_lobby_from_match(SK_Lobby* out)
{
    const NmSetup* ns = nm_lobby_setup();
    int i;
    if (!ns || !ns->scenario[0]) return 0;
    memset(out, 0, sizeof *out);
    out->map = -1;
    for (i = 0; i < (int)g_skirmish.size(); i++)
        if (g_skirmish[i].scen == ns->scenario) { out->map = i; break; }
    if (out->map < 0) return 0;
    out->credits = ns->credits;
    out->superweapons = ns->superweapons ? 1 : 0;
    out->crates = ns->crates ? 1 : 0;
    out->bases = ns->bases ? 1 : 0;
    out->tiberium = ns->tiberium;
    out->unit_count = ns->unit_count;
    out->build = ns->build;
    out->ai_difficulty = ns->ai_difficulty;
    out->side = ns->house[0] ? 1 : 0;
    out->gun_game = ns->gun_game;
    out->rally_laps = ns->rally_laps;
    out->speed = ns->speed;
    /* A Red Alert room's own rules and seed; its houses are countries. */
    if (ns->game) {
        out->aitake = ns->aitake ? 1 : 0;
        out->shortgame = ns->shortgame ? 1 : 0;
        out->shroud = ns->shroud ? 1 : 0;
        out->ctf = ns->ctf ? 1 : 0;
        out->ai_difficulty = ns->ai_difficulty;
        out->seed = ns->seed;
        out->side = ra_sk_country_soviet(ns->house[0]);
    }
    {
        int bots = 0, any = 0;
        for (i = 0; i < NM_MAX_SEATS; i++) {
            /* A Red Alert room's house is the country; the side follows from it. */
            out->house[i] = ns->game ? ra_sk_country_soviet(ns->house[i]) : (ns->house[i] ? 1 : 0);
            if (ns->game) out->country[i] = ns->house[i];
            out->team[i] = ns->team[i];
            out->ai_levels[i] = ns->ai_levels[i];
            out->colour[i] = ns->colour[i];
            /* Map the wire's RANDOM back to unpicked, and resolve NOTHING here: this
               runs on every peer independently, and a local draw is exactly the desync
               the whole match is built to avoid. The engine deals it. */
            out->start_wp[i] = (ns->start[i] == OPENCNC3D_START_RANDOM) ? -1 : ns->start[i];
            out->mode[i] = ns->mode[i];
            snprintf(out->name[i], sizeof out->name[i], "%s", ns->name[i]);
            if (ns->mode[i]) any = 1;
            if (ns->mode[i] == NM_SEAT_BOT) bots++;
        }
        /* The computers are the BOT seats, wherever they sit; a setup with no modes
           (an older peer) is the prefix arithmetic it always was. */
        out->ai_count = any ? bots : (ns->seats > ns->humans ? ns->seats - ns->humans : 0);
    }
    return 1;
}

/* THE THREE PICTURES --mpplay LEAVES IN g_shotDir, and why there are three.
   mpplay_menu.png    the back buffer with the main menu on it, just before the click
   mpplay_screen.png  the back buffer on the multiplayer screen's leave frame -- what
                      the WINDOW shows
   mpplay_surface.png the 8-bit surface the screen drew into -- what --mpshot shows
   A screen that draws and never uploads makes the second identical to the first while
   the third looks perfect. That is the bug this reached a release with, and the reason
   the gate compares the window to the menu rather than trusting any surface. */
void mpplay_grab(void* user)
{
    SDL_Window* win = (SDL_Window*)user;
    char path[512];
    int w = 0, h = 0;
    SDL_GL_GetDrawableSize(win, &w, &h);
    snprintf(path, sizeof path, "%s/mpplay_screen.png", g_shotDir);
    if (!game_grab_png(path, w, h))
        fprintf(stderr, "MPPLAY|FAIL|could not write %s\n", path);
    else
        printf("MPPLAY|grab|screen|%s|%dx%d\n", path, w, h);
    fflush(stdout);
}

/* IS SOMETHING OTHER THAN A HAND DRIVING THIS RUN? The shell's half of the list the
   renderer keeps in confine_automated, and it decides the same two things here: the
   window is hidden and the mixer is silent.

   A TEST RUN MUST NOT TAKE THE SCREEN OR THE SPEAKERS. The sound half of that was already
   right here; the WINDOW half was not. It hid only under --harness, while the suite drives
   this binary with --flowtest, --lobbyplay, --lobbyshot and --visualsshot, so the
   campaign-flow, movie and lobby gates each opened a real window that took the focus.
   IF YOU ADD AN AUTOMATED ENTRY POINT, ADD IT HERE, and to confine_automated in
   cnc_eyes.cpp. */
int shell_automated(void)
{
    return g_harnessTicks > 0 || g_flowTest > 0 || g_lobbyPlay > 0 || g_mpPlay > 0
        || g_mpHost > 0 || g_mpJoin > 0
        || g_lobbyHostMs > 0 || g_lobbyJoinMs > 0
        || g_lobbyShot != NULL || g_visualsShot != NULL || g_menuShot != NULL
        || g_introShot != NULL
        || g_hiddenWin != 0
        || g_importUi != NULL
        || g_specopsShot != NULL || g_loadMenuShot != NULL || g_bootFailShot != NULL
        || g_mpShot != NULL || g_mpAddrTest || g_mpClickTest
        || g_mpSortTest || g_mpSortClick || g_mpPrefsRead != NULL;
}

/* The script both harness routes drive, in one place so the two cannot disagree about
   what was clicked. It touches every control the screen has, in the order a player
   would reach them. */
const DMS_LobbyStep LOBBY_SCRIPT[] = {
    /* The mouse half. */
    { SK_I_NOD,      500, 500, 0 },   /* the latched side pair             */
    /* THE MAP PICKER: the list is a window behind CHANGE MAP. Open it,
       take the FOURTH official row (my = 45 + 119 * 235 / 1000 = 72, row 3, SCM04EA on
       the staged tree, six starts), OK. Then open it again, walk both tabs, highlight
       the second row and ESCAPE: the run must still end on map 3, which is what proves
       that Escape and Cancel discard. If the picker ever stopped being modal that Escape
       would leave the lobby and the run would end with no settings block. */
    { SK_I_CHANGEMAP,  500, 500, 0 },
    { SK_I_PICK_LIST,  500, 235, 0 },
    { SK_I_PICK_OK,    500, 500, 0 },
    { SK_I_CHANGEMAP,  500, 500, 0 },
    { SK_I_PICK_TAB1,  500, 500, 0 },
    { SK_I_PICK_TAB0,  500, 500, 0 },
    { SK_I_PICK_LIST,  500, 100, 0 },   /* the second row, abandoned */
    { 0, 0, 0, SDLK_ESCAPE },           /* shuts the picker, NOT the lobby */
    { SK_I_BUILD,    420, 500, 0 },   /* about half travel                 */
    { SK_I_CREDITS,  250, 500, 0 },   /* a quarter, snapped to 500         */
    { SK_I_UNITS,   1000, 500, 0 },   /* the fourth gauge, hard right: 10  */
    /* CRATES BEFORE SUPERWEAPONS, and the order is load-bearing rather than tidy: a
       disabled control does not take the focus (sk_press), so the mouse half has to end
       on Superweapons for the Space below to toggle the box it says it toggles. Putting
       crates last would hand Space the crate box and undo it. */
    { SK_I_CRATES,   100, 500, 0 },   /* a live check box, switched ON     */
    { SK_I_SUPER,    100, 500, 0 },   /* the other live one, switched off  */
    { SK_I_BASES,    100, 500, 0 },   /* locked: it must say why           */
    /* The keyboard half, from wherever the mouse left the focus, which is Superweapons.
       TRACED against sk_next_item rather than assumed, because the account that stood here
       described a walk this script does not take: Space toggles Superweapons back on, the
       first UP stops on REGROWTH RATE (a live button that cycles the rate, so the walk
       stops there; it was a locked box before), the second UP steps over the locked Bases
       box and the Game Speed gauge (a network room's only, disabled in a skirmish) onto
       UNIT COUNT, LEFT nudges Unit Count down an eighth of its travel from 10 to 9, and
       three more UPs reach Credits, Tech Level and the CHANGE MAP button (the AI Players
       gauge is gone), with DOWN coming back to Tech Level. A control that becomes live
       between Superweapons and Unit Count adds one UP here, or LEFT lands on it and the
       gate reads 10. No Space lands on the button, so the picker never opens from this
       half; the arrows cannot change the map any more, because the list lives in the
       picker. Page Up and Page Down are not driven by this half, and Escape is driven by
       the drop down steps below. */
    { 0, 0, 0, SDLK_SPACE },
    { 0, 0, 0, SDLK_UP },             /* Regrowth Rate, live               */
    { 0, 0, 0, SDLK_UP },             /* over Bases and Game Speed         */
    { 0, 0, 0, SDLK_LEFT },           /* an eighth of the unit gauge       */
    { 0, 0, 0, SDLK_UP },
    { 0, 0, 0, SDLK_UP },
    { 0, 0, 0, SDLK_UP },             /* CHANGE MAP has the focus          */
    { 0, 0, 0, SDLK_DOWN },           /* back to Tech Level                */
    /* THE ROSTER AND ITS DROP DOWN, last because the script selects its explicit opponents after the map. Every step here is deliberately a NON-DEFAULT answer, so
       a value that arrives at the engine cannot be the one it would have had anyway:
         - COMPUTER 4 is BLOCKED through its SEAT row, a hole in the MIDDLE of the roster
           (seats 0..3 and 5 play), which proves fewer opponents than the map seats still
           works with no gauge, and that the engine is handed the seats around the hole;
         - COMPUTER 1 is put on Nod, the SAME side as this script's human, which the old
           lobby could not express at all;
         - and on team 1, which is the human's team, which is an alliance where the
           default is a free-for-all.
       Enter accepts the player edit and shuts the drop down. If it ever stopped being modal that Escape would
       leave the lobby instead, and the run would end with rc=DMS_CANCEL and no settings
       block at all -- so this step is its own assertion. */
    { SK_ROW_ITEM(2),500,500,0 }, { SK_I_POP_BOT,500,500,0 }, {0,0,0,SDLK_RETURN},
    { SK_ROW_ITEM(3),500,500,0 }, { SK_I_POP_BOT,500,500,0 }, {0,0,0,SDLK_RETURN},
    { SK_ROW_ITEM(5),500,500,0 }, { SK_I_POP_BOT,500,500,0 }, {0,0,0,SDLK_RETURN},
    { SK_ROW_ITEM(4), 500, 500, 0 },  /* open COMPUTER 4's drop down       */
    { SK_I_POP_BLOCK, 500, 500, 0 },  /* BLOCK it                          */
    { 0, 0, 0, SDLK_RETURN },
    { SK_ROW_ITEM(1), 500, 500, 0 },  /* open COMPUTER 1's drop down       */
    { SK_I_POP_NOD,  500, 500, 0 },   /* faction: the human's own side     */
    { SK_TEAM_ITEM(0), 500, 500, 0 }, /* team 1: allied with the human     */
    /* THE START PICKER: COMPUTER 1 takes start 4, a start it would never have been dealt
       by seat order, so the number that reaches the engine cannot be the default. */
    { SK_START_ITEM(3), 500, 500, 0 },
    /* THE COLOUR PICKER, and the two steps are the two halves of the project owner's rule.
       First the square the PLAYER is wearing, which on any row but the player's own is
       locked: it must change nothing and say why. If that lock ever broke, the human's
       colour would move as a side effect of a change to a computer, and the assignment
       table this run prints at the end would show it.
       Then colour 2, which by the seat-order default belongs to COMPUTER 2, so the swap
       rule runs for real against a seat that is on screen: COMPUTER 2 has to move to the
       lowest free colour and all eight assignments have to stay distinct. */
    { SK_COLOUR_ITEM(0), 500, 500, 0 },  /* locked: PLAYER's own          */
    { SK_COLOUR_ITEM(2), 500, 500, 0 },  /* takes it off COMPUTER 2       */
    { 0, 0, 0, SDLK_RETURN },         /* shuts the box, NOT the lobby      */
    /* AND THE HUMAN TAKES A COLOUR AN AI IS ALREADY WEARING, which is the case the project owner
       named in his own words: "If the player picks a color already used by an ai
       opponent, that opponents color should automatically change to another." COMPUTER 3
       still holds colour 3, so PLAYER asking for it must push COMPUTER 3 off rather than
       the two of them sharing. */
    { SK_ROW_ITEM(0), 500, 500, 0 },  /* open PLAYER's own drop down       */
    { SK_COLOUR_ITEM(3), 500, 500, 0 },
    /* THE START RULE, both halves: the start COMPUTER 1 holds is refused to PLAYER and
       must change nothing (the settings block shows seat 1 still on it), then PLAYER
       takes start 1, which nobody holds. Seat 2 picks none and stays -1: the engine deals
       it a start, which is the fourth item on the request. */
    { SK_START_ITEM(3), 500, 500, 0 },   /* refused: COMPUTER 1 holds it   */
    { SK_START_ITEM(0), 500, 500, 0 },   /* PLAYER takes start 1           */
    { 0, 0, 0, SDLK_RETURN },
    /* The side pair again, on the side that is already lit, so it changes nothing and
       redraws the one line that has to change: with a computer now set by hand, "every
       computer plays Nod" is no longer true and the screen has to say the real split. */
    { SK_I_NOD,      500, 500, 0 },
    /* Mixed behavior levels through the actual roster cells, on BOTH sides of the
       blocked seat4. Seat1 Expert, seat2 Hard, seat3 Easy, seat5 Normal. */
    { SK_I_LEVEL0+1, 500, 500, 0 }, { SK_I_LEVEL0+1, 500, 500, 0 },
    { SK_I_LEVEL0+2, 500, 500, 0 },
    { SK_I_LEVEL0+3, 500, 500, 0 }, { SK_I_LEVEL0+3, 500, 500, 0 }, { SK_I_LEVEL0+3, 500, 500, 0 },
    { SK_I_LEVEL0+5, 500, 500, 0 }, { SK_I_LEVEL0+5, 500, 500, 0 }, { SK_I_LEVEL0+5, 500, 500, 0 }, { SK_I_LEVEL0+5, 500, 500, 0 },
    { 0, 0, 0, SDLK_RETURN }          /* Enter is Play                     */
};
/* Enhanced uses Player Setup field dropdowns before their choices are visible. Both
   games drive this same popup-aware mixed-level trace through their actual controls. */
const DMS_LobbyStep ENHANCED_LOBBY_SCRIPT[] = {
    { SK_I_CHANGEMAP, 500, 500, 0 }, { SK_I_PICK_CANCEL, 500, 500, 0 },
    /* Explicit fixture bots: ordinary fresh games now start with one AI. */
    {SK_ROW_ITEM(2),500,500,0}, {-10,500,500,0}, {SK_I_POP_BOT,500,500,0}, {EM_SK_DONE,500,500,0},
    {SK_ROW_ITEM(3),500,500,0}, {-10,500,500,0}, {SK_I_POP_BOT,500,500,0}, {EM_SK_DONE,500,500,0},
    {SK_ROW_ITEM(5),500,500,0}, {-10,500,500,0}, {SK_I_POP_BOT,500,500,0}, {EM_SK_DONE,500,500,0},
    {SK_ROW_ITEM(6),500,500,0}, {-10,500,500,0}, {SK_I_POP_BOT,500,500,0}, {EM_SK_DONE,500,500,0},
    {SK_ROW_ITEM(7),500,500,0}, {-10,500,500,0}, {SK_I_POP_BOT,500,500,0}, {EM_SK_DONE,500,500,0},
    { SK_ROW_ITEM(4), 500, 500, 0 }, { -10, 500, 500, 0 },
    { SK_I_POP_BLOCK, 500, 500, 0 }, { EM_SK_DONE, 500, 500, 0 },
    { SK_I_LEVEL0+1, 500, 500, 0 }, { SK_I_LEVEL0+1, 500, 500, 0 },
    { SK_I_LEVEL0+2, 500, 500, 0 },
    { SK_I_LEVEL0+3, 500, 500, 0 }, { SK_I_LEVEL0+3, 500, 500, 0 }, { SK_I_LEVEL0+3, 500, 500, 0 },
    { SK_I_LEVEL0+5, 500, 500, 0 }, { SK_I_LEVEL0+5, 500, 500, 0 }, { SK_I_LEVEL0+5, 500, 500, 0 }, { SK_I_LEVEL0+5, 500, 500, 0 },
    { SK_I_PLAY, 500, 500, 0 } };
/* THE SAME SCRIPT IN ANOTHER MODE, chosen the way a hand chooses it: the Game Mode dropdown
   opened (EM_SK_MODE_DROP) and the mode's row pressed, then the script above. --lobbyplay
   with --gungame or --rally runs this, so the mode reaches the match through the lobby's
   own control and not through a seed. */
std::vector<DMS_LobbyStep> enhanced_lobby_script_in_mode(int mode)
{
    std::vector<DMS_LobbyStep> steps;
    if (mode != SK_MODE_FFA) {
        steps.push_back({ EM_SK_MODE_DROP, 500, 500, 0 });
        steps.push_back({ EM_SK_MODE_BASE + mode, 500, 500, 0 });
    }
    steps.insert(steps.end(), ENHANCED_LOBBY_SCRIPT,
                 ENHANCED_LOBBY_SCRIPT + sizeof ENHANCED_LOBBY_SCRIPT / sizeof ENHANCED_LOBBY_SCRIPT[0]);
    return steps;
}
DMS_LobbyProbe g_lobbyProbe;
/* --mpscreenstart's script, filled in once: START GAME, then MP_SCREEN_IDLE frames of a
   key the lobby does not translate, then ESCAPE. A room that starts leaves the screen long
   before the tail runs out; one that never starts is walked out of rather than held open
   for ever. The tail is sized to outlast the longest a START can legitimately take before
   the match is armed: the round trip wait, a far relay's acknowledgements, and margin. */
DMS_LobbyStep g_mpScreenScript[MP_SCREEN_IDLE + 2];
int  g_visualsFirst = 0;            /* --visualsfirst; see the parse below */
int  g_wantClassic = 0;   /* --classic: the picture before the chain */

}  // namespace oc3d
