/* eyes_settings.cpp -- command line, saved games and game_boot.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"
#include "fatal_guard.h"
#include "map_import_ground.h"

int run_script(const char* path, SDL_Window* win, int fbw, int fbh)
{
    FILE* f = !strcmp(path, "-") ? stdin : fopen(path, "r");
    if (!f) { fprintf(stderr, "script: cannot open %s\n", path); return 1; }
    char line[512];
    int nline = 0;
    printf("SCRIPT|begin %s (%dx%d)\n", path, fbw, fbh);
    while (fgets(line, sizeof(line), f)) {
        nline++;
        const bool more = script_line(line, win, fbw, fbh);
        /* THE SAME ONE-MEMCMP CHECK THE LIVE LOOP MAKES, once a line instead of once a
           frame, because a script has no frames. A no-op unless a path was named. */
        opt_settings_sync();
        if (f == stdin) fflush(stdout);   /* the sender waits for the answer */
        if (!more) break;
    }
    if (f != stdin) fclose(f);
    printf("SCRIPT|end %s: %d lines, %d failures\n", path, nline, g_scriptFails);
    return g_scriptFails ? 1 : 0;
}

int s_netMode = 0;
const char* s_netAddr = NULL;
int s_netPort = NM_PORT_DEFAULT;
int s_netPlayers = 2;
int s_camHudOn = 0;

int ai_level_from_name(const char* value)
{
    if (!value) return -1;
    if (!strcasecmp(value, "easy") || !strcmp(value, "0")) return 0;
    if (!strcasecmp(value, "normal") || !strcmp(value, "1")) return 1;
    if (!strcasecmp(value, "hard") || !strcmp(value, "2")) return 2;
    if (!strcasecmp(value, "expert") || !strcmp(value, "3")) return 3;
    return -1;
}

int g_cliNoSky=0,g_cliNoContact=0;

/* The argument chain, cut in three between two of its arms. -1: no arm here took argv[i].
   0: one did. 2: one did and refused it, which is game_parse_args' own `return 2`. */
GAME_SPLIT_NOINLINE int game_parse_args_a(const int argc, char** const argv,
        const char*& dylib, const char*& dir, const char*& content, const char*& scen,
        const char*& packarg, int& build, const char*& shot, const char*& script, bool& radar_off,
        bool& picktest, int& reskin, int& skirmish, int& side, int& ai_count, int& credits,
        int& mp_tiberium, int& mp_crates, int& mp_super, int& mp_aitake, int& mp_shortgame,
        int& mp_gun_game, int& rally, int& rally_laps, int& mp_units, int& edit, int& ra3d,
        int& seed, int& shroud_regrow, int& ctf, int& ai_difficulty, int (&ai_levels)[8],
        int (&countries)[8], int (&colours)[8], int (&start_wp)[8], int& i)
{
        if (!strcmp(argv[i], "--dylib") && i + 1 < argc)        dylib = argv[++i];
        else if (!strcmp(argv[i], "--ra3d"))                    ra3d = 1;
        else if (!strcmp(argv[i], "--dir") && i + 1 < argc)     dir = argv[++i];
        else if (!strcmp(argv[i], "--content") && i + 1 < argc) content = argv[++i];
        else if (!strcmp(argv[i], "--scen") && i + 1 < argc)    scen = argv[++i];
        else if (!strcmp(argv[i], "--pack") && i + 1 < argc)    packarg = argv[++i];
        else if (!strcmp(argv[i], "--build") && i + 1 < argc)   build = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--edit"))                    { edit = 1; g_sbOn = false; }
        else if (!strcmp(argv[i], "--uitest"))                  { edit = 1; g_sbOn = false; g_uitest = 1; }
        else if (!strcmp(argv[i], "--undotest"))                { edit = 1; g_sbOn = false; g_undotest = 1; }
        else if (!strcmp(argv[i], "--painttest"))               { edit = 1; g_sbOn = false; g_painttest = 1; }
        else if (!strcmp(argv[i], "--elevtest"))                { edit = 1; g_sbOn = false; g_elevtest = 1; }
        else if (!strcmp(argv[i], "--scripttest"))              { edit = 1; g_sbOn = false; g_scripttest = 1; }
        /* --editmode N opens straight into a mode, so a screenshot can show one
           without a human clicking the tab. */
        else if (!strcmp(argv[i], "--editmode") && i + 1 < argc) g_editModeArg = atoi(argv[++i]);
        /* --reskin: treat the pack as BORROWED and repaint it from this scenario's own
           .BIN and .HGT. It is what the User Maps menu passes. */
        else if (!strcmp(argv[i], "--reskin"))                  reskin = 1;
        /* --camfree YAW PITCH HEIGHT: engage the editor's free camera at a given pose,
           in degrees and cells. Exists so a shot can be taken from a pose a script verb
           could not reliably reach. */
        else if (!strcmp(argv[i], "--camfree") && i + 3 < argc) {
            g_camFreeYaw   = (float)atof(argv[++i]);
            g_camFreePitch = (float)atof(argv[++i]);
            g_camFreeY     = (float)atof(argv[++i]);
            g_camFreeOn    = 1;
        }
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc)    shot = argv[++i];
        else if (!strcmp(argv[i], "--script") && i + 1 < argc)  script = argv[++i];
        /* --showwindow: watch a SCRIPTED run. See the note where script implies hidden. */
        else if (!strcmp(argv[i], "--showwindow"))              g_scriptShowWindow = 1;
        else if (!strcmp(argv[i], "--skirmish"))                skirmish = 1;
        /* --rally: the skirmish is a Rally race (rally_mod.h); its map is a course */
        else if (!strcmp(argv[i], "--rally"))                   rally = 1;
        /* --laps N: a Rally circuit's laps, 1..9 (the lobby's Match Rules give it a room) */
        else if (!strcmp(argv[i], "--laps") && i + 1 < argc)    rally_laps = atoi(argv[++i]);
        /* A NETWORK MATCH. --host [port] waits for --players - 1 joiners; --join ADDR
           [port] joins. Both are a skirmish underneath, with the humans in seats 0..N-1
           and --ai computers after them (0 is allowed, and two humans with no computers
           is the smallest match).

           --players IS THE HOST'S AND ONLY THE HOST'S. A joiner is told how many people
           are in the match by the handshake and has no say, exactly as it has no say
           about the map or the credits. Passing it to a joiner is accepted and ignored
           rather than refused, because the alternative is a player who cannot join a
           four-way by typing the same command line as everybody else. */
        else if (!strcmp(argv[i], "--host")) {
            s_netMode = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') s_netPort = atoi(argv[++i]);
        }
        else if (!strcmp(argv[i], "--players") && i + 1 < argc) {
            s_netPlayers = atoi(argv[++i]);
            if (s_netPlayers < 2) s_netPlayers = 2;
            if (s_netPlayers > NM_MAX_SEATS) s_netPlayers = NM_MAX_SEATS;
        }
        else if (!strcmp(argv[i], "--join") && i + 1 < argc) {
            s_netMode = 2;
            s_netAddr = argv[++i];
            if (i + 1 < argc && argv[i + 1][0] != '-') s_netPort = atoi(argv[++i]);
        }
        else if (!strcmp(argv[i], "--side") && i + 1 < argc) {
            const char* v = argv[++i];
            /* gdi / nod, and for Red Alert allies / soviet: no Tiberian Dawn side starts
               with an s */
            side = (*v == 'n' || *v == 'N' || *v == '1' || *v == 's' || *v == 'S') ? 1 : 0;
        }
        /* SKIRMISH SEATS from the command line, seat order, human first:
           --countries greece,ussr,england (Red Alert only: a name or its HousesType number)
           and --colours 1,2,3 (either game: the number its lobby gives a colour, 0..7,
           Tiberian Dawn's PlayerColorType and Red Alert's PALETTE.CPS row). The lobby
           fills both itself; these exist so a script can set up any match a menu could. */
        else if (!strcmp(argv[i], "--countries") && i + 1 < argc) {
            const char* v = argv[++i];
            int w = 0;
            while (*v && w < 8) {
                char tok[16];
                int n = 0;
                while (*v && *v != ',' && n < 15) tok[n++] = *v++;
                tok[n] = 0;
                while (*v && *v != ',') v++;
                if (*v == ',') v++;
                countries[w++] = ra_country_from_name(tok);
            }
        }
        else if (!strcmp(argv[i], "--colours") && i + 1 < argc) {
            const char* v = argv[++i];
            int w = 0;
            while (*v && w < 8) {
                colours[w++] = atoi(v);
                while (*v && *v != ',') v++;
                if (*v == ',') v++;
            }
        }
        else if (!strcmp(argv[i], "--seed") && i + 1 < argc)    seed = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--shroudregrow"))            shroud_regrow = 1;
        else if (!strcmp(argv[i], "--ctf"))                     ctf = 1;
        /* Both games use fair skill profiles, separately selectable per roster seat. */
        else if (!strcmp(argv[i], "--difficulty") && i + 1 < argc) {
            const char* v = argv[++i];
            const int level = ai_level_from_name(v);
            if (level < 0) {
                fprintf(stderr, "--difficulty requires easy, normal, hard or expert\n");
                return 2;
            }
            ai_difficulty = level + 1;
        }
        else if (!strcmp(argv[i], "--ai-levels") && i + 1 < argc) {
            const char* v = argv[++i];
            int seat = 0;
            while (*v && seat < 8) {
                char token[16];
                int length = 0;
                while (*v && *v != ',') {
                    if (length >= 15) { fprintf(stderr, "invalid --ai-levels value\n"); return 2; }
                    token[length++] = *v++;
                }
                token[length] = 0;
                const int level = ai_level_from_name(token);
                if (level < 0) { fprintf(stderr, "invalid --ai-levels value '%s'\n", token); return 2; }
                ai_levels[seat++] = level;
                if (*v == ',') {
                    ++v;
                    if (!*v) { fprintf(stderr, "--ai-levels has an empty seat\n"); return 2; }
                }
            }
            if (*v || !seat) { fprintf(stderr, "--ai-levels accepts one to eight roster levels\n"); return 2; }
        }
        else if (!strcmp(argv[i], "--ai") && i + 1 < argc)      ai_count = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--credits") && i + 1 < argc) credits = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--notiberium"))              mp_tiberium = 0;
        else if (!strcmp(argv[i], "--regrowth") && i + 1 < argc)
            mp_tiberium = std::max(0, std::min(NM_MAX_REGROWTH, atoi(argv[++i])));
        else if (!strcmp(argv[i], "--crates"))                  mp_crates = 1;
        else if (!strcmp(argv[i], "--aitakeover"))              mp_aitake = 1;
        else if (!strcmp(argv[i], "--shortgame"))               mp_shortgame = 1;
        else if (!strcmp(argv[i], "--gungame"))                 mp_gun_game = 1;
        else if (!strcmp(argv[i], "--unitcount") && i + 1 < argc) mp_units = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--nosuper"))                 mp_super = 0;
        else if (!strcmp(argv[i], "--starts") && i + 1 < argc) {
            /* "0,3" and so on: one waypoint index per player, human first; -1 is Random.
               All eight seats, so a seventh and eighth player can be left on Random too. */
            const char* v = argv[++i];
            int w = 0;
            while (*v && w < 8) {
                start_wp[w++] = atoi(v);
                while (*v && *v != ',') v++;
                if (*v == ',') v++;
            }
        }
        else if (!strcmp(argv[i], "--camhud"))                  s_camHudOn = 1;
        else if (!strcmp(argv[i], "--picktest"))                picktest = true;
        else if (!strcmp(argv[i], "--nominimap"))               radar_off = true;
        /* --noshade: draw the terrain unlit, the way this build looked before the
           console's own per-vertex terrain light was recovered from the ROM. Kept
           because the light darkens flat ground to 160/255 (a third), and measured
           against the project owner's own cartridge footage our grass then reads slightly darker
           than the console's while our WATER is separately much too bright -- so the
           absolute level is worth an A/B by the person holding the cartridge. The
           relative shading is not in doubt; it is the cartridge's own arithmetic. */
        else if (!strcmp(argv[i], "--noshade"))                  g_terrainShade = false;
        /* --nocmtint: draw the terrain with the light but WITHOUT the CM tint layer,
           i.e. the plain modulate this build drew before the tint was recovered. The
           one-flag A/B for the warm shadow, and the control side of the gate. */
        else if (!strcmp(argv[i], "--nocmtint"))                 g_cmTint = false;
        else return -1;
    return 0;
}

GAME_SPLIT_NOINLINE int game_parse_args_b(const int argc, char** const argv,
        const char*& camarg, const char*& cameos, const char*& dospack, const char*& dosinf,
        const char*& dosmake, const char*& efxpack, const char*& efxenhpack,
        const char*& verdictpack, const char*& dostib, const char*& tib3d, const char*& models3d,
        const char*& sky3d, const char*& mottle, int& texset, int& enhanced_player,
        const char*& doscrate, const char*& smudge, const char*& dosdata, const char*& audiowav,
        int& nosound, int& musicvol, int& soundvol, int& musicvol_set, bool& radar_strict,
        bool& radar_force, int& shot_ticks, int& fbw, int& fbh, int& sizeGiven, int& i)
{
        if (0) { }
        /* --noflatpads: draw the terrain WITHOUT the building pads, i.e. the raw ROM
           heights, so the sunk-apron case can be shown side by side with the fix. */
        else if (!strcmp(argv[i], "--noflatpads"))               g_flatPads = false;
        /* --noflash: draw without the blush, for the A/B on the one thing that is hard
           to see in a still. */
        else if (!strcmp(argv[i], "--noflash"))                  g_flashOn = false;
        else if (!strcmp(argv[i], "--nolaser"))                  g_laserOn = false;
        /* --nospriteshadow: the sun pass without the billboard casters, for the A/B. */
        else if (!strcmp(argv[i], "--nospriteshadow"))           g_spriteShadowOn = false;
        /* --savedir PATH: where SAVEGAME.nnn and OPENCNC.IDX live. The shell hands down
           SDL_GetPrefPath's answer by default; a gate points this at a scratch directory
           so it never touches the player's saves. */
        else if (!strcmp(argv[i], "--savedir") && i + 1 < argc) ds_set_dir(argv[++i]);
        /* --noedgearrow: the screen-edge scroll arrows off, for the A/B. */
        else if (!strcmp(argv[i], "--noedgearrow"))            { g_c3dEdgeArrow = false; g_edgeArrows = false; }
        else if (!strcmp(argv[i], "--noscrollsmooth"))           g_camClockSmooth = false;
        /* --nodoors: the transports without their door models, for the A/B. */
        else if (!strcmp(argv[i], "--nodoors"))                  g_doorsDraw = false;
        else if (!strcmp(argv[i], "--noteamcolours"))            g_teamColours = false;
        /* --notexbook: the structures' texture-book lights off, for the A/B. */
        else if (!strcmp(argv[i], "--nodamageart"))            g_damageArt = false;
        /* --noemitters: the cartridge's per-building particle chains off, for the A/B. */
        else if (!strcmp(argv[i], "--noemitters"))             g_dmgEmit = false;
        /* --nodmgsmoke: the DAMAGED arm only, so an A/B of one dying building's plume is
           not swamped by every healthy chain on the map going quiet at the same time. */
        else if (!strcmp(argv[i], "--nodmgsmoke"))             g_dmgSmoke = false;
        else if (!strcmp(argv[i], "--notooltips"))             g_sbTips = false;
        else if (!strcmp(argv[i], "--noqueue"))                g_sbQueueOn = false;
        else if (!strcmp(argv[i], "--norallymark"))            g_rallyMarksOn = false;
        else if (!strcmp(argv[i], "--notexbook"))                g_texbookOn = false;
        else if (!strcmp(argv[i], "--dosradar"))                radar_strict = true;
        /* The old default, kept as an opt-in: show the radar whether or not the player
           has earned it. Gates that photograph the radar want this; players do not. */
        else if (!strcmp(argv[i], "--forceradar"))              radar_force = true;
        else if (!strcmp(argv[i], "--nosidebar"))               g_sbOn = false;
        /* --edit takes the right-hand edge for the editor panel, so the game's own
           sidebar stands down. Ctrl+P hands it back for the duration of a playtest. */
        else if (!strcmp(argv[i], "--noshroud"))                { g_shroudOn = 0; g_shroudCLIOff = true; }
        else if (!strcmp(argv[i], "--norim"))                   g_shroudRimOn = 0;   /* the map's edge ring uncovered: the gate's trap */
        else if (!strcmp(argv[i], "--hardshroud"))              g_shroudSoft = 0;
        else if (!strcmp(argv[i], "--clumptrees"))              g_clumpTrees = true;
        else if (!strcmp(argv[i], "--noclumptrees"))            g_clumpTrees = false;
        else if (!strcmp(argv[i], "--nohb"))                    g_hbOn = 0;
        else if (!strcmp(argv[i], "--cameos") && i + 1 < argc)  cameos = argv[++i];
        else if (!strcmp(argv[i], "--dospack") && i + 1 < argc) dospack = argv[++i];
        else if (!strcmp(argv[i], "--dosinf") && i + 1 < argc)  dosinf = argv[++i];
        else if (!strcmp(argv[i], "--nodosinf"))                dosinf = NULL;
        else if (!strcmp(argv[i], "--dosmake") && i + 1 < argc) dosmake = argv[++i];
        else if (!strcmp(argv[i], "--nodosmake"))               dosmake = NULL;
        else if (!strcmp(argv[i], "--efx") && i + 1 < argc)     efxpack = argv[++i];
        else if (!strcmp(argv[i], "--verdict") && i + 1 < argc) verdictpack = argv[++i];
        else if (!strcmp(argv[i], "--dostib") && i + 1 < argc)  dostib = argv[++i];
        else if (!strcmp(argv[i], "--tib3d") && i + 1 < argc)   tib3d = argv[++i];
        /* THE TERRAIN ART SET, and it is an explicit opt-in for the same reason
           --dosinf is one. game_visuals_default_enhanced applies the preference for the
           PLAYER; this instrument never does, so every gate keeps the cartridge's own
           ground whatever a preset carries. Without this there was no way to render the
           picture a player actually sees, which is what a look has to be judged on. */
        else if (!strcmp(argv[i], "--texset") && i + 1 < argc)  texset = atoi(argv[++i]);
        /* THE PLAYER'S ENHANCED PICTURE, not just the post chain. --gfx turns the chain
           on and applies the filter, and that is ALL it does, because this program is a
           measuring instrument: the terrain art, the infantry art, the 640x480 sidebar,
           the UI scale and the soft decal edge are applied for the player by
           game_visuals_default_enhanced and by the Visuals dialog, and never here.
           So a screenshot taken with --gfx is the Enhanced CHAIN over the console's
           sprites, sidebar and hard decal edges -- which is not the picture anybody
           plays, and is not what a look should be judged on. This flag applies the same
           set that function does. Opt-in, so no gate reaches it. */
        else if (!strcmp(argv[i], "--enhanced")) { enhanced_player = 1; g_fx.enabled = 1; }
        else if (!strcmp(argv[i], "--notib3d"))                 tib3d = NULL;
        else if (!strcmp(argv[i], "--efxenh") && i + 1 < argc)  efxenhpack = argv[++i];
        else if (!strcmp(argv[i], "--noefxenh"))                efxenhpack = NULL;
        else if (!strcmp(argv[i], "--models3d") && i + 1 < argc) models3d = argv[++i];
        else if (!strcmp(argv[i], "--mottle") && i + 1 < argc)   mottle = argv[++i];
        else if (!strcmp(argv[i], "--foliage") && i + 1 < argc)  g_folPath = argv[++i];
        else if (!strcmp(argv[i], "--rocks") && i + 1 < argc)  { g_rockPath = argv[++i]; g_rockPathGiven = true; }
        else if (!strcmp(argv[i], "--doscrate") && i + 1 < argc) doscrate = argv[++i];
        else if (!strcmp(argv[i], "--smudge") && i + 1 < argc)  smudge = argv[++i];
        else if (!strcmp(argv[i], "--nosmudge"))                g_smOn = false;
        else if (!strcmp(argv[i], "--nobibenh"))                g_beOn = false;
        else if (!strcmp(argv[i], "--nodecalenh"))              g_deOn = false;
        /* the remastered aprons by their three passes alone, without reading the ground */
        else if (!strcmp(argv[i], "--nobibhue"))                g_beHue = false;
        /* THE GROUND TRACKS OFF, for the A/B, and for the same reason --noshade,
           --nocmtint and --novshadow exist: a measuring instrument has to be able to
           render the frame WITHOUT a feature in order to say what the feature did. It
           is also the one-line answer to a bug report that might be this pass, since it
           draws over ground every other pass has already finished with. Nothing else
           turns it off from the command line; the dial does the rest. */
        else if (!strcmp(argv[i], "--notracks"))                g_fx.tmark_on = 0;
        else if (!strcmp(argv[i], "--nomodel3d"))               { g_fx.m3_on = 0; g_fx.m3inf_on = 0; g_fx.einf_on = 0; }
        else if (!strcmp(argv[i], "--noeinf"))                  g_fx.einf_on = 0;
        else if (!strcmp(argv[i], "--noecur"))                  g_ecurDraw = false;
        /* The fixed cartridge buildings off, for the A/B: Enhanced then draws the
           cartridge's own building models, as it did before they existed. */
        else if (!strcmp(argv[i], "--non64fix"))                g_n64fixOn = false;
        /* The remastered buildings off, for the A/B: Enhanced then draws, damages and
           shatters those types the way it did before they existed. */
        else if (!strcmp(argv[i], "--noebld"))                  g_ebldOn = false;
        else if (!strcmp(argv[i], "--noebldshare"))             g_ebldShareOn = false;
        else if (!strcmp(argv[i], "--eboomlab"))                g_ebldBoomLab = true;
        /* the remastered crates, field overlays and P04 wreck off (ebld_terr.h), for the
           A/B: Enhanced then draws the cartridge's meshes of them */
        else if (!strcmp(argv[i], "--noeterr"))                 g_eterrOn = false;
        /* the blossom trees' ground stain alone off (ebld_terr.h) */
        else if (!strcmp(argv[i], "--noeterrstain"))            g_eterrStainOn = false;
        else if (!strcmp(argv[i], "--notreewind"))              g_meshSwayOn = false;
        else if (!strcmp(argv[i], "--notreefire"))              g_etreeOn = false;
        /* the remastered buildings' own normals and self-lit class in the light pass's
           normal target (ebld_mod.h), off: the A/B for that alone */
        else if (!strcmp(argv[i], "--noebldnormals"))           g_ebldNrmOn = false;
        else if (!strcmp(argv[i], "--noeplc"))                  g_eplcOn = false;
        else if (!strcmp(argv[i], "--noevhc"))                  g_evhcOn = false;
        else if (!strcmp(argv[i], "--noevhcnormals"))           g_evhcNrmOn = false;
        else if (!strcmp(argv[i], "--noevhcspec"))              g_evhcSpecOn = false;
        else if (!strcmp(argv[i], "--novehiclelights"))         g_evhcLampsOn = false;
        else if (!strcmp(argv[i], "--noharvlift"))              g_evhcHarvLiftOn = false;
        else if (!strcmp(argv[i], "--nouvfx"))                  { g_fx.uvfx_on = 0; }
        else if (!strcmp(argv[i], "--nohdr"))                   g_fx.hdr_on = 0;
        else if (!strcmp(argv[i], "--nosky"))                   { g_cliNoSky=1; g_fx.m3_env=0; }
        else if (!strcmp(argv[i], "--nocontact"))               { g_cliNoContact=1; g_fx.contact_on=0; }
        else if (!strcmp(argv[i], "--relight"))                 g_fx.relight_on = 1;
        else if (!strcmp(argv[i], "--norelight"))               g_fx.relight_on = 0;
        else if (!strcmp(argv[i], "--sky") && i + 1 < argc)      sky3d = argv[++i];
        else if (!strcmp(argv[i], "--dosdata") && i + 1 < argc) dosdata = argv[++i];
        /* --lang CODE: the language pack to speak and write in (lang_mod.h), as Settings
           would choose it; used only if the pack is complete on the disk */
        else if (!strcmp(argv[i], "--lang") && i + 1 < argc)
            snprintf(g_langCode, sizeof g_langCode, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--audiowav") && i + 1 < argc) audiowav = argv[++i];
        else if (!strcmp(argv[i], "--nosound"))                 nosound = 1;
        else if (!strcmp(argv[i], "--audiodevicetest"))         g_audioDeviceTest = 1;
        else if (!strcmp(argv[i], "--dumpsound"))               g_dumpsound = true;
        else if (!strcmp(argv[i], "--theme") && i + 1 < argc)   g_theme = argv[++i];
        else if (!strcmp(argv[i], "--musicvol") && i + 1 < argc) { musicvol = atoi(argv[++i]); musicvol_set = 1; }
        else if (!strcmp(argv[i], "--soundvol") && i + 1 < argc) soundvol = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--ticks") && i + 1 < argc)   shot_ticks = atoi(argv[++i]);
        /* --trace N: play N ticks headless and report which rules fired and when.
           A rule that never fires is invisible in play; this is where it shows up. */
        else if (!strcmp(argv[i], "--trace") && i + 1 < argc) {
            g_traceTicks = atoi(argv[++i]);
            if (shot_ticks < g_traceTicks) shot_ticks = g_traceTicks;
        }
        else if (!strcmp(argv[i], "--w") && i + 1 < argc)       { fbw = atoi(argv[++i]); sizeGiven = 1; }
        else if (!strcmp(argv[i], "--h") && i + 1 < argc)       { fbh = atoi(argv[++i]); sizeGiven = 1; }
        else if (!strcmp(argv[i], "--zoom") && i + 1 < argc) {
            g_startZoomCLI = true;
            g_zoom = g_startZoom = (float)atof(argv[++i]);
        }
        else if (!strcmp(argv[i], "--oldcam"))                  g_camMode = CAM_ORTHO;
        else if (!strcmp(argv[i], "--n64cam"))                  g_camMode = CAM_N64;
        else if (!strcmp(argv[i], "--dist") && i + 1 < argc) {
            g_startDistCLI = true;
            g_dist = g_startDist = (float)atof(argv[++i]);
        }
        else if (!strcmp(argv[i], "--cam") && i + 1 < argc)     { camarg = argv[++i]; }
        else if (!strcmp(argv[i], "--run") && i + 1 < argc)     g_run_seconds = atof(argv[++i]);
        /* --speed N: the Game Controls speed (0 slowest .. 6 fastest, 4 Normal), as if the
           slider had been set, for measuring the tick rate a setting gives */
        else if (!strcmp(argv[i], "--speed") && i + 1 < argc) {
            dopt_settings_init(&g_optState.set);
            g_optState.set.speed = atoi(argv[++i]);
            g_optSeeded = true;
        }
        else if (!strcmp(argv[i], "--playticks") && i + 1 < argc) g_playTicks = atoi(argv[++i]);
        /* --nodeathshed turns off the SHATTER TOO, and that is a clean refusal rather
           than a half-state: the shatter launches each piece at the tick the shed would
           have dropped it, so a shed-less shatter would draw the whole building AND its
           pieces at once. --noshatter is the A/B that keeps the shed and drops only the
           flying pieces, which is also exactly what Win98 ships. */
        else if (!strcmp(argv[i], "--nodeathshed")) { g_deathShed = false; g_shatter = false; }
        else if (!strcmp(argv[i], "--noshatter"))   g_shatter = false;
        else if (!strcmp(argv[i], "--autoesc") && i + 1 < argc) g_autoesc = atof(argv[++i]);
        else if (!strcmp(argv[i], "--autoabort") && i + 1 < argc) g_autoabort = atof(argv[++i]);
        else if (!strcmp(argv[i], "--camflip") && i + 1 < argc) g_camflip = atof(argv[++i]);
        else if (!strcmp(argv[i], "--presskey") && i + 1 < argc) g_pressKey = argv[++i];
        else if (!strcmp(argv[i], "--nopips"))                  g_pipOn = false;
        else return -1;
    return 0;
}

GAME_SPLIT_NOINLINE int game_parse_args_c(const int argc, char** const argv, bool& dumpobj,
        const char*& posetest, int& i)
{
        if (0) { }
        else if (!strcmp(argv[i], "--autoplay"))                g_autoplay = true;
        else if (!strcmp(argv[i], "--autorestate"))             g_autorestate = true;
        else if (!strcmp(argv[i], "--autoload"))                g_autoload = true;
        else if (!strcmp(argv[i], "--autosave"))                g_autosave = true;
        else if (!strcmp(argv[i], "--autorestateshot") && i + 1 < argc) g_autorestateShot = argv[++i];
        else if (!strcmp(argv[i], "--edgeplay"))                g_edgePlay = true;
        else if (!strcmp(argv[i], "--hidpi"))                   g_hiDpi = 1;
        else if (!strcmp(argv[i], "--nohidpi"))                 g_hiDpiOff = 1;
        else if (!strcmp(argv[i], "--noclip"))                  g_clip_to_map = false;
        else if (!strcmp(argv[i], "--grid"))                    g_grid = true;
        else if (!strcmp(argv[i], "--dumpobj"))                 dumpobj = true;
        else if (!strcmp(argv[i], "--dumpanim"))                g_dumpanim = true;
        else if (!strcmp(argv[i], "--mscale") && i + 1 < argc)  MODEL_SCALE = 1.0f / (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--faceoff") && i + 1 < argc) {
            /* --faceoff is a measuring instrument: it must set the RAW yaw for every
               mesh, so it routes through the legacy single-bias path. --faceoff 0 =
               authored pose, exactly. */
            g_faceBias = (float)atof(argv[++i]);
            g_nofacefix = true;
        }
        else if (!strcmp(argv[i], "--nofacefix"))               g_nofacefix = true;
        else if (!strcmp(argv[i], "--dumpfacing"))              g_dumpfacing = true;
        else if (!strcmp(argv[i], "--posetest") && i + 1 < argc) posetest = argv[++i];
        else if (!strcmp(argv[i], "--turtest") && i + 1 < argc)  g_turTest = atoi(argv[++i]);
        /* --treadtest N: hold every running track at phase N/16 instead of taking it
           from how far the vehicle has driven, so a still screenshot can show the track
           at a known point of its cycle. */
        else if (!strcmp(argv[i], "--treadtest") && i + 1 < argc) g_treadTest = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--diamonds"))                g_diamonds = true;
        else if (!strcmp(argv[i], "--ordermarks"))              g_orderMarksOn = true;
        else if (!strcmp(argv[i], "--noordermarks"))            g_orderMarksOn = false;
        else if (!strcmp(argv[i], "--noobjshroud"))             g_objShroud = false;
        else if (!strcmp(argv[i], "--nosprshadow"))             g_sprShadow = false;
        /* TIER 2 presentation. --gfx alone switches the chain on with the shipped
           defaults; --gfx FILE loads a tuned preset written by the F5 panel's SAVE.
           Either way F5 opens the panel and every dial is live from there. */
        else if (!strcmp(argv[i], "--gfx")) {
            g_fx.enabled = 1;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                const char* preset = argv[++i];
                /* A PRESET THAT IS NOT THERE IS SAID OUT LOUD. fx_load returns 0 when it
                   cannot open the file and the return used to be dropped, so
                   `--gfx NOSUCHFILE.cfg` printed nothing at all, emitted no FX|preset
                   line and exited 0. Gate G52 measures infantry shadows against
                   gfx_lowsun.cfg -- at the default 52 degree sun a man's shadow is a few
                   pixels -- and nothing copied that file into a run folder until 20 Aug
                   2026, so on a fresh folder G52 quietly measured the DEFAULT sun and
                   still reported a number. Rule 7: a run that did not do what it was
                   asked has to say so.

                   Only this branch. `--gfx` with no filename still means "enhanced with
                   the shipped defaults" and is silent, as does the menu path in
                   game_visuals_default_enhanced(), where no saved preset yet is the
                   normal first run rather than a mistake. */
                g_fxDisplayPresetLoaded = fx_load(&g_fx, preset) != 0;
                if (!g_fxDisplayPresetLoaded)
                    fprintf(stderr, "FX|preset|MISSING %s: cannot open it, so this run "
                                    "uses the shipped defaults and NOT the preset it was "
                                    "given\n", preset);
                fxp_set_save_path(preset);
                /* AND IT MUST SURVIVE THE MENU. The shipping binary starts Enhanced by
                   calling game_visuals_default_enhanced("opencnc3d-fx.cfg") AFTER these
                   arguments are parsed, and that used to load the working folder's own
                   cfg straight over the top of whatever --gfx had just been given. A play
                   folder has an opencnc3d-fx.cfg beside the binary from the first time SAVE
                   is pressed, so from then on a named preset was silently discarded every
                   time. This flag is how the later call knows to leave it alone. */
                g_fxPresetNamed = true;
            }
            fx_filter_set(g_fx.bilinear);
        }
        else if (!strcmp(argv[i], "--fullscreen"))              fs_start_fullscreen = 1;
        else if (!strcmp(argv[i], "--confine"))                 g_confinePointer = 1;
        else if (!strcmp(argv[i], "--noconfine"))               g_confinePointer = 0;
        else if (!strcmp(argv[i], "--confinetest"))             g_confineTest = 1;
        else if (!strcmp(argv[i], "--nosmoothmove"))            g_smoothMoveOpt = false;
        /* --movesmooth N: how many tick samples the movement filter averages. 5 is the
           default and cancels the engine's own pixel-quantisation ripple exactly at the
           common speeds; 1 turns the filter off and leaves the plain between-ticks lerp;
           larger is smoother and lags further behind. the project owner's dial, because smoothness
           against trail is a judgement about how the game FEELS and not a fact. */
        else if (!strcmp(argv[i], "--movesmooth") && i + 1 < argc) {
            g_smoothTaps = atoi(argv[++i]);
            if (g_smoothTaps < 1) g_smoothTaps = 1;
            if (g_smoothTaps > SMOOTH_MAX - 1) g_smoothTaps = SMOOTH_MAX - 1;
        }
        else if (!strcmp(argv[i], "--nobilfix"))                fx_bilfix_on = 0;
        /* --grassonaprons: the Enhanced grass grows on the buildings' aprons again, as it
           did before they were claimed ground (grass_field.h, crush_apron_rects), and Red
           Alert's grass clumps and bushes may stand on them again (foliage3d_mark). A
           control for the gate that holds the claim, never a player's option. */
        else if (!strcmp(argv[i], "--grassonaprons"))           g_crushApronOn = false;
        else if (!strcmp(argv[i], "--nocellframe"))             hud640_cell_frame_on = 0;
        /* --resize W H: create the window at --w/--h and then RESIZE it, so the drawable
           the renderer measures every frame stops matching the size it was asked for.
           That is precisely the condition fullscreen creates, and it is the only way to
           reproduce it without a window taking over the whole display -- which matters,
           because a gate that seizes the screen cannot be run while somebody is playing.
           Gate G37 uses it. */
        else if (!strcmp(argv[i], "--resize") && i + 2 < argc) {
            g_resizeW = atoi(argv[++i]); g_resizeH = atoi(argv[++i]);
        }
#if defined(OPENCNC3D_COOKED) && OPENCNC3D_COOKED
        else if (!strcmp(argv[i], "--gfxpanel")) { g_fx.enabled = 1; fprintf(stderr, "FX|panel|unavailable in a cooked build\n"); }
#else
        else if (!strcmp(argv[i], "--gfxpanel")) { g_fx.enabled = 1; fxp_toggle(); }
#endif
        else if (!strcmp(argv[i], "--gfxshadowdump") && i + 1 < argc)
            g_fxShadowDump = argv[++i];
        else if (!strcmp(argv[i], "--gfxsave") && i + 1 < argc)
            fxp_set_save_path(argv[++i]);
        else if (!strcmp(argv[i], "--visualscfg") && i + 1 < argc) {
            /* THE PRESET THIS RUN REMEMBERS, named explicitly rather than picked up by
               standing in a folder. It LOADS and it REMEMBERS, because a setting written
               and never read back is not persistence. */
            const char* vp = argv[++i];
            FILE* vf = fopen(vp, "r");
            g_fxDisplayPresetLoaded = false;
            if (vf) { fclose(vf); g_fxDisplayPresetLoaded = fx_load(&g_fx, vp) != 0; }
            game_visuals_remember(vp);
        }
        else if (!strcmp(argv[i], "--novshadow"))               g_vehShadow = false;
        else if (!strcmp(argv[i], "--vsync") && i + 1 < argc) { g_vsyncMode = atoi(argv[++i]); g_vsyncCLI = true; }
        else if (!strcmp(argv[i], "--oldband"))                 g_bandWorld = false;
        else if (!strcmp(argv[i], "--shadownudge") && i + 1 < argc)
            g_shadowNudge = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--shadowscale") && i + 1 < argc)
            g_shadowScale = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--efxscale") && i + 1 < argc) {
            /* Sets all four at once; the specific flags after it override a group. */
            g_efxBlastScale = g_efxTrailScale = g_efxSmokeScale = g_efxChunkScale =
                (float)atof(argv[++i]);
        }
        else if (!strcmp(argv[i], "--smokescale") && i + 1 < argc)
            g_efxSmokeScale = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--nocannonflash"))           g_cannonFlash = false;
        else if (!strcmp(argv[i], "--cursordepth"))             g_c3dOnTop = false;
        else if (!strcmp(argv[i], "--nocursorshadow"))          g_c3dShadow = false;
        else if (!strcmp(argv[i], "--curshadowalpha") && i + 1 < argc)
            g_c3dShadowAlpha = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--curshadowoff") && i + 1 < argc)
            g_c3dShadowOff = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--blastscale") && i + 1 < argc)
            g_efxBlastScale = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--trailscale") && i + 1 < argc)
            g_efxTrailScale = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--chunkscale") && i + 1 < argc)
            g_efxChunkScale = (float)atof(argv[++i]);
        else if (!strcmp(argv[i], "--efxloop")) {
            /* The tuning range: keep setting off explosions near the camera so the
               dials can be judged on a moving picture instead of one lucky frame. */
            g_efxLoop = (i + 1 < argc && argv[i + 1][0] != '-')
                      ? atoi(argv[++i]) : 45;
            if (g_efxLoop < 5) g_efxLoop = 5;
        }
        /* Which anim the tuning range sets off, by engine AnimType (default 2, FRAG1), so
           any effect can be shot on its own: 58 is the landing-zone smoke, 34 the cannon
           flash, 50..57 the chain gun's facings. */
        else if (!strcmp(argv[i], "--efxlooptype") && i + 1 < argc)
            g_efxLoopType = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--measure"))                 g_measure = true;
        else if (!strcmp(argv[i], "--legacy"))                  { g_legacy = true; MODEL_SCALE = 1.0f / 512.0f; }
        else if (!strcmp(argv[i], "-v"))                        g_verbose = true;
        else {
            fprintf(stderr,
                "usage: cnc_eyes [--scen NAME] [--pack FILE.pack] [--dylib P] [--dir P]\n"
                "                [--content P] [--build N] [--shot OUT.png --ticks N]\n"
                "                [--w N] [--h N] [--zoom N] [--cam X,Y] [--run SECONDS]\n"
                "                [--oldcam|--n64cam] [--dist LEPTONS] [--camflip SECONDS]\n"
                "                [--noclip] [--grid] [--nominimap] [--autoesc SECONDS]\n"
                "                [--autoabort SECONDS: dwell in the pause dialog first]\n"
                "                [--autoplay] [--edgeplay] [--hidpi] [-v]\n"
                "  --script F    run a camera/picking script headless (F = - for stdin);\n"
                "                commands: cam X Z | zoom N|min|max | zoomin N | zoomout N |\n"
                "                dist LEPTONS | cammode n64|old|toggle |\n"
                "                pan DCOL DROW | edge L|R|U|D FRAMES | drag C1 R1 C2 R2 |\n"
                "                click C R | shiftclick C R | clickcell CX CY |\n"
                "                clickobj TYPE [N] | minimap C R | minimapcell CX CY |\n                mmclick CX CY [r] | lclickcell CX CY | save SLOT [DESC] | load SLOT | slots |\n"
                "                select | deselect | tick N | shot FILE | unprojtest |\n"
                "                minimapon | minimapoff | state | echo TEXT | quit |\n"
                "                options | optclick LABEL | optslider LABEL FRACTION\n"
                "                optscroll N (the Advanced page's wheel, N rows, +down)\n"
                "                opttex|optinf|optpersp [open|close|hover N|pick N]\n"
                "                optres [open|close|hover N|pick N|scroll D|bar upper|lower|\n"
                "                       inject DW DH UW UH W1xH1,...] (the Resolution list)\n"
                "  --picktest    verify the screen<->world inverse numerically, in BOTH\n"
                "                camera modes, and exit\n"
                "  --noconfine   MULTI-DISPLAY desktops: by default, while the window is\n"
                "                genuinely fullscreen, the pointer is kept inside it so the\n"
                "                edge strip cannot be crossed onto the next screen\n"
                "                mid-scroll; this turns that off. Never on in an automated\n"
                "                run. (--confine, the old opt-in, is still accepted.)\n"
                "  --confinetest walk that decision table and exit; it proves the\n"
                "                refusals, never the pointer\n"
                "  --n64cam      start on the camera recovered from the N64 ROM (default):\n"
                "                perspective, 50 deg vertical FOV, yaw 0, pitch coupled to\n"
                "                distance over 2400..3800 leptons\n"
                "  --oldcam      start on the renderer's old orthographic 45/26.565 guess\n"
                "  --dist N      N64 camera distance in leptons (2400..4200, start 4200;\n"
                "                Enhanced also allows 1920..2400)\n"
                "  --camflip N   press C for you every N seconds, hands-free A/B\n"
                "  --nominimap   suppress the radar overlay (for pixel diagnostics)\n"
                "  --nosidebar   suppress the build sidebar\n"
                "  --cameos F    cameo+font pack (default cameos.pack, see bake_cameos.py)\n"
                "  --efx F       N64 effect-texture pack (default efx.pack, see bake_efx.py)\n"
                "  --efxenh F    remastered effect art for Enhanced (default efx_enh.pack);\n"
                "                --noefxenh keeps the cartridge's art under Enhanced too\n"
                "  --verdict F   N64 MISSION ACCOMPLISHED/FAILED banners (default verdict.pack,\n"
                "                see game/bake_verdict.py)\n"
                "  --dospack F   the 1995 MS-DOS sidebar art (default dossidebar.pack)\n"
                "  --dosinf F    the 1995 MS-DOS infantry sprites (default\n"
                "                dosinfantry.pack; missing file = N64 art, loudly)\n"
                "  --nodosinf    keep the N64 infantry billboards\n"
                "  --texset N    terrain art: 0 the cartridge bank, 1 the 1995 DOS\n"
                "  --enhanced    the PLAYER's Enhanced picture, not just the post\n"
                "                chain: terrain and infantry art, the 640x480\n"
                "                sidebar and the soft decal edge as well\n"
                "                art, 2 Remastered. Left alone unless asked for, so\n"
                "                every gate keeps the cartridge ground\n"
                "  --dosmake F   OPT-IN: the 1995 MAKE.SHP scaffold instead of the\n"
                "                default N64 section-by-section construction\n"
                "  --dosdata D   the 1995 MS-DOS sound archives: SOUNDS.MIX, SPEECH.MIX,\n"
                "                SCORES.MIX, ZOUNDS.MIX (default dosdata)\n"
                "  --audiowav F  open no sound device; render the mix into F as a WAV,\n"
                "                clocked off the SIM, so a --script run is reproducible\n"
                "  --nosound     no device, no recording, no noise\n"
                "  --audiodevicetest  TEST ONLY: ask for a sound device even though the\n"
                "                run is automated; refused unless SDL_AUDIODRIVER is set\n"
                "  --camhud      show the camera readout from the start (F8 toggles it).\n"
                "                Off by default: it is a debug instrument and it draws\n"
                "                over the sidebar's OPTIONS and DATABASE tabs\n"
                "  --gungame    host a Tiberian Dawn LAN Gun Game (with --host, --ai 0)\n"
                "  --host [PORT] host a network match on PORT (default 17421) and wait\n"
                "                for --players - 1 people to join\n"
                "  --join A [P]  join the match hosted at address A on port P\n"
                "  --rally       with --skirmish: the match is a Rally race on a course map\n"
                "                (SCM70EA and on; any other map plays as usual). In a\n"
                "                --host/--join match every peer passes it or none does;\n"
                "                script verbs rallyauto on|off,\n"
                "                rallykeys KEYS TICKS, rallyaim CX CY, rallypick N,\n"
                "                rallyclick C R, rallyuntil PHASE MAXTICKS, rallyalpha A,\n"
                "                rallydebug OP A B C, rallychoice retry|end, rallylaps,\n"
                "                rallypredict on|off, rallydrive KEYS TICKS FRAMES,\n"
                "                rallystate, expectrally FIELD OP VALUE\n"
                "  --laps N      a Rally circuit's laps, 1 to 9 (default 3); a network\n"
                "                match races the host's\n"
                "  --players N   how many PEOPLE are in the match, 2 to 8. The host says\n"
                "                so and every joiner is told; passing it to a joiner is\n"
                "                ignored. --ai N adds computers after the people, and the\n"
                "                two together cannot pass 8 seats\n"
                "  --dumpsound   print every sound and speech event the brain raises,\n"
                "                with its index, position and whether the disc had it\n"
                "  --theme NAME  open the mission on this score track instead of AOI\n"
                "                (the playlist then carries on from it as usual)\n"
                "  --musicvol N  score volume 0..255, the 1995 Game Controls slider\n"
                "  --soundvol N  effects volume 0..255, the other one\n"
                "  --dosradar    obey the 1995 rule that the radar hole stays black until\n"
                "                the player owns a Comm Center; the default plots it anyway\n"
                "  sidebar script verbs: sidebar [TAG] | build NAME | hold NAME |\n"
                "                cancelbuild NAME | ready NAME [MAXTICKS] | startplace NAME |\n"
                "                place X Y | place auto | cancelplace | hover X Y |\n"
                "                sbitem NAME | sbclick C R | sbrclick C R | placemap |\n"
                "                objdump | aidump\n"
                "  --difficulty easy|normal|hard|expert  default computer skill, both games\n"
                "  --ai-levels normal,easy,hard,expert  skill per roster seat (humans ignored)\n"
                "  play script verbs (the same calls the mouse makes):\n"
                "                lclick C R | lshiftclick C R | lclickobj TYPE [N] |\n"
                "                band C0 R0 C1 R1 | shiftband ... | bandoff |\n"
                "                lgesture C0 R0 C1 R1 [s] | lgesture cell CX CY DC DR [s] |\n"
                "                groupdump | groupdigits 0|1 | spydump | spyinfo 0|1 |\n"
                "                rclick C R [c|a|ca] | order CELLX CELLY [c|a|ca] |\n"
                "                orderobj TYPE [N] | stop | guard | scatter | base |\n"
                "                rebuild | dbltapobj TYPE [N] | seldump | player |\n"
                "                expectsel N | expectcell TYPE N CX CY |\n"
                "                watch TYPE N TICKS\n"
                "  --mscale N    N model units per cell (default 1024)\n"
                "  --faceoff N   add N DirType units (256 = full turn) to every facing\n"
                "                (implies --nofacefix so 0 shows the raw authored pose)\n"
                "  --nofacefix   pre-audit facing behaviour: one global mesh bias, sprite\n"
                "                rows read as clockwise/east-half (draws east-movers west)\n"
                "  --dumpfacing  print FACEDUMP lines (type, engine facing, chosen strip\n"
                "                row or mesh yaw, drawn compass dir) for every techno\n"
                "  --posetest T  ignore the mission; draw type T eight times, one per facing\n"
                "  --diamonds    overlay engine footprint (cyan), drawn mesh box (magenta),\n"
                "                and the draw anchor (yellow cross)\n"
                "  --measure     print per-type placement error in cells to stdout\n"
                "  --dumpanim    print the sprite strip, facing and walk frame chosen for\n"
                "                every infantryman drawn, alongside his sim mission\n"
                "  --fullscreen  start filling the screen (CMD+F / ALT+ENTER toggles it)\n"
                "  --resize W H  create at --w/--h then resize, so the drawable stops\n"
                "                matching what was asked for (the fullscreen condition)\n"
                "  --gfx [FILE]  TIER 2 presentation on (sun shadows, occlusion, dynamic\n"
                "                light, bloom, grade, VI gamma, supersampling, CRT).\n"
                "                FILE is a preset written by the tuning panel's SAVE button.\n"
                "  --gfxsave F   where the tuning panel's SAVE writes (default opencnc3d-fx.cfg)\n"
                "  --legacy      reproduce the pre-fix draw: top-left cell, 1/512, no rotation\n"
                "keys: C SWITCHES CAMERA (N64 perspective <-> old orthographic) live,\n"
                "      arrows pan (screen directions), +/- and wheel zoom,\n"
                "      middle-drag or screen edges to scroll, click the radar to jump,\n"
                "      LEFT click selects, and with a selection it MOVES or ATTACKS\n"
                "        (clicking your own unit selects it instead); LEFT drag band\n"
                "        selects; SHIFT adds; CTRL force fire, ALT force move,\n"
                "      RIGHT click cancels: leaves placement/repair/sell, else deselects,\n"
                "      S stop, X scatter, G/Z guard, H jumps to your Construction Yard,\n"
                "      D rebuilds the last thing built, DOUBLE-CLICK a unit to take every\n"
                "        one of its type in view, M radar on/off, ` grid, SPACE pause,\n"
                "      TAB step,\n"
                FXP_F5_HELP
                "      CMD+F (Mac) or ALT+ENTER (Windows) fills the screen,\n"
                "      ESC quit\n");
            return 2;
        }
    return 0;
}

int game_parse_args(int argc, char** argv, GameOpts* out)
{
    /* the crash lines first: both programs come here before SDL or a window exists */
    crash_stage_install();
    /* TIER 2. The dials get their shipped values BEFORE argv is read, so --gfx
       overrides a default instead of a default overriding --gfx. Note the master
       switch in fx_defaults is OFF: nothing on the gate path passes --gfx and nothing
       on the gate path presses F5, so every existing gate keeps drawing the picture
       it has always drawn.
       Red Alert's Enhanced HUD/tree/grass feature defaults when --ra3d is present; the
       shared visual values still come from fx_defaults. */
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "--ra3d")) fx_red_alert_dials(1);
    fx_defaults(&g_fx);

    /* THE SHIPPED LAYOUT FIRST, THE DEV TREE SECOND, and this is what lets the game be
       double-clicked with no arguments at all.
       Every other data default here is already a bare name resolved against the working
       directory -- cameos.pack, dossidebar.pack, efx.pack and the rest -- so a package
       that has them beside the binary just works. These two were the exceptions: they
       pointed into `../brain/`, which exists in the development tree and in no release.
       That single fact is why every shipped build has needed a launcher script to pass
       `--dir` and `--content`, and why the project owner ended up looking at four .bat files and
       asking which one was the game.
       Probed rather than switched on a build flag, so one binary serves both layouts. */
    const char* dylib   = NULL;   /* NULL -> probe, see find_brain() */
    const char* dir     = dir_exists("missions")     ? "missions/"
                                                     : "../brain/missions/";
    const char* content = dir_exists("content")      ? "content/"
                                                     : "../brain/stubcontent/";
    const char* scen    = "SCB01EA";
    const char* packarg = NULL;
    const char* camarg  = NULL;
    bool dumpobj = false;
    const char* posetest = NULL;
    int build           = 1;
    const char* shot    = NULL;
    const char* script  = NULL;
    const char* cameos  = "cameos.pack";
    const char* dospack = "dossidebar.pack";
    const char* dosinf  = "dosinfantry.pack";   /* --nodosinf keeps the N64 art */
    /* Construction default is the N64 look (mesh assembles section by section, no
       pack needed). --dosmake FILE opts into the 1995 MAKE.SHP scaffold instead. */
    const char* dosmake = NULL;
    const char* efxpack = "efx.pack";
    const char* efxenhpack = "efx_enh.pack";   /* the remastered art, Enhanced only */
    const char* verdictpack = "verdict.pack";
    const char* dostib  = "dostib.pack";  /* the cartridge's real tiberium art */
    const char* tib3d   = "tib3d.pack";   /* solid crystals, Enhanced only     */
    /* The authored vehicle art set. A DIRECTORY rather than a file: a model is
       installed by dropping models3d/<TYPE>.c3m into it, and nothing has to be
       registered anywhere for the renderer to find it. */
    const char* models3d = "";            /* authored vehicles, Enhanced only   */
    const char* sky3d   = "sky.pack";     /* the sky they are lit by            */
    /* Ground variation on plain terrain, Enhanced only. Named like the other art packs
       so a folder that has one picks it up with nothing passed; a folder without one is
       silent and behaves exactly as it did. */
    const char* mottle  = "mottle.pack";
    int texset = -1;                      /* --texset: <0 leaves the cartridge's */
    int enhanced_player = 0;              /* --enhanced: the whole player picture */
    const char* doscrate = "doscrate.pack"; /* the two bonus-crate overlays    */
    const char* smudge  = "smudge.pack";  /* scorch marks, craters, building aprons */
    const char* dosdata = "dosdata";   /* the 1995 sound archives                */
    const char* audiowav = NULL;       /* record the mix instead of playing it   */
    int nosound = 0;
    int musicvol = 255, soundvol = 255; /* the 1995 Game Controls sliders, 0..255 */
    int musicvol_set = 0;   /* did the caller name a music volume? see the script block */

    bool radar_off = false, radar_strict = false, radar_force = false;
    bool picktest       = false;
    int shot_ticks      = 0;
    int fbw = 1280, fbh = 720;
    int sizeGiven = 0;   /* --w/--h were passed, so do not choose a default */
    int reskin = 0;
    /* SKIRMISH, off unless asked for. The defaults are the 1995 lobby's own: bases on,
       tiberium on, crates off, superweapons on, and a tech level that opens the whole
       build list, because a skirmish has no campaign to unlock it. */
    int skirmish = 0, side = 0, ai_count = 1, credits = 5000;
    int mp_tiberium = 1, mp_crates = 0, mp_super = 1, mp_bases = 1;
    /* Both of these are lobby checkboxes with no command line behind them, which left
       the two things they change -- what happens to a house whose player walks out, and
       whether a defenceless base is finished -- reachable only by two people and a
       screen. The gates need them from a script. */
    int mp_aitake = 0, mp_shortgame = 0, mp_gun_game = 0;
    int rally = 0, rally_laps = 0;
    /* MEASURED ACROSS EVERY SHIPPED SKIRMISH MAP AND BOTH START POSITIONS, not chosen.
       The engine scatters the escort within about four cells of the MCV, and any unit that
       lands inside the 3x3 Construction Yard pad makes the player's first click do nothing.
       Sweeping the nine maps at both starts: 0 leaves 17 of 18 starts deployable, 1 leaves
       10, 2 leaves 9, 5 leaves 4, and 6 or more leaves NONE. There is no universally safe
       value and no map-side fix, so the default is the measured best and the rest is made
       legible instead: the cursor shows a refused deploy and the order mark no longer
       claims the click was accepted. */
    int mp_units = 0;
    int edit = 0;
    int ra3d = 0;
    int seed = 0, shroud_regrow = 0, ctf = 0, ai_difficulty = 0;
    int ai_levels[8];
    for (int w = 0; w < 8; ++w) ai_levels[w] = -1;
    int countries[8], colours[8];
    for (int w = 0; w < 8; w++) countries[w] = colours[w] = -1;
    int start_wp[8];
    /* SEAT ORDER BY DEFAULT: seat w starts on start w unless --start says otherwise. This
       is the command line's rule and it is what every skirmish gate's world is built on;
       -1 ("unpicked, deal it at random") is the LOBBY's word and arrives only from there.
       Defaulting to -1 here moved both bases in every scripted skirmish
       and G135's eight-thousand-tick fight never happened. */
    for (int w = 0; w < 8; w++) start_wp[w] = w;

    for (int i = 1; i < argc; i++) {
        { const int r = game_parse_args_a(argc, argv, dylib, dir, content, scen, packarg, build,
                shot, script, radar_off, picktest, reskin, skirmish, side, ai_count, credits,
                mp_tiberium, mp_crates, mp_super, mp_aitake, mp_shortgame, mp_gun_game, rally,
                rally_laps, mp_units, edit, ra3d, seed, shroud_regrow, ctf, ai_difficulty,
                ai_levels, countries, colours, start_wp,
                i); if (r >= 0) { if (r) return r; continue; } }
        { const int r = game_parse_args_b(argc, argv, camarg, cameos, dospack, dosinf, dosmake,
                efxpack, efxenhpack, verdictpack, dostib, tib3d, models3d, sky3d, mottle, texset,
                enhanced_player, doscrate, smudge, dosdata, audiowav, nosound, musicvol, soundvol,
                musicvol_set, radar_strict, radar_force, shot_ticks, fbw, fbh, sizeGiven,
                i); if (r >= 0) { if (r) return r; continue; } }
        { const int r = game_parse_args_c(argc, argv, dumpobj, posetest, i); if (r) return r; }
    }

    /* Everything argv decided, handed over in one struct. Nothing below this line
       reads argv again, and that is exactly what lets a SECOND mission start from a
       menu click instead of from a second process. */
    out->dylib = dylib;   out->dir = dir;       out->content = content;
    out->ra3d = ra3d;
    out->scen = scen;     out->pack = packarg;  out->cam = camarg;
    out->edit = edit;
    out->cameos = cameos; out->dospack = dospack;
    out->dosinf = dosinf; out->dosmake = dosmake; out->efx = efxpack;
    out->efxEnh = efxenhpack;
    out->verdict = verdictpack;
    out->dostib = dostib;
    out->tib3d = tib3d;
    out->models3d = models3d;
    out->mottle = mottle;
    out->sky3d = sky3d;
    out->texset = texset;
    out->enhanced = enhanced_player;
    out->doscrate = doscrate;
    out->smudge = smudge;
    out->build = build;   out->ticks = shot_ticks;
    out->w = fbw;         out->h = fbh;
    out->reskin = reskin;
    g_sizeGiven = sizeGiven;
    out->shot = shot;     out->script = script; out->posetest = posetest;
    out->dosdata = dosdata; out->audiowav = audiowav; out->nosound = nosound;
    /* A SCRIPTED RUN IS AUTOMATED BY DEFINITION, so it does not open a window in the
       operator's face and it does not start playing music at them.

       Reported: "Every time you test a build / start the game, during your work
       on the game, the game immediately starts playing music (because thats what the game
       does when you open a mission). This is really annoying. Also the window takes over
       the entire work session."

       He is describing the gate suite and every ad-hoc --script run. Neither had any
       reason to be seen or heard: a script drives the game through its own verbs, and
       when it needs pixels it takes a `shot`, which reads the framebuffer. Only
       `--shot FILE` on the COMMAND LINE hid the window before, which is not the form
       almost anything uses -- a script full of `shot` lines did not count. So roughly 120
       windows opened and 120 tracks started per suite run.

       SOUND EFFECTS STAY ON. Two gates assert the SOUND| line, and silencing everything
       would break them; it is the MUSIC that plays unbidden on every mission boot. A
       caller who wants silence still has --nosound.

       --showwindow is the escape, for actually watching a scripted run. */
    if (script && !g_scriptShowWindow) {
        out->hidden = 1;
        /* AND SILENT, UNLESS THE CALLER NAMED A VOLUME. The five gates that MEASURE the
           score pass --musicvol explicitly and must keep their music: G10 asserts the
           playlist advances and writes a .wav to check the two 1995 sliders drive
           separate buses, and it went to tracks=1 the moment this silenced it blindly.
           Quiet is the default; measuring the audio is the exception, and it says so. */
        if (!musicvol_set)
            musicvol = 0;
    }
    out->musicvol = musicvol; out->soundvol = soundvol;
    out->dumpobj = dumpobj ? 1 : 0;
    out->picktest = picktest ? 1 : 0;
    out->radar_off = radar_off ? 1 : 0;
    out->radar_strict = radar_strict ? 1 : 0;
    out->radar_force  = radar_force ? 1 : 0;
    out->skirmish = skirmish;
    out->side = side;
    out->ai_count = ai_count;
    out->credits = credits;
    out->tiberium = mp_tiberium;
    out->crates = mp_crates;
    out->ai_takeover = mp_aitake;
    out->short_game = mp_shortgame;
    out->gun_game = mp_gun_game;
    out->rally = rally;
    out->rally_laps = rally_laps < 0 ? 0 : (rally_laps > RALLY_LAPS_MAX ? RALLY_LAPS_MAX : rally_laps);
    out->superweapons = mp_super;
    out->bases = mp_bases;
    out->unit_count = mp_units;
    out->net_mode = s_netMode;
    out->net_addr = s_netAddr;
    out->net_port = s_netPort;
    out->net_players = s_netPlayers;
    g_camHud = s_camHudOn;
    if (s_netMode) out->skirmish = 1;   /* a match is a skirmish with two humans in it */
    /* EIGHT, not six. The local array, the struct and the roster have all been eight
       long since the 8-player brain patch; this loop was the one place still stopping at
       Tiberian Dawn's original MAX_PLAYERS, so seats 7 and 8 were handed the zero the
       memset left rather than the waypoint they asked for. It never showed because
       CNC_Set_Multiplayer_Data's own "temp fix for custom maps" (dllinterface.cpp:765)
       rewrites a duplicate zero to the player index, which happens to be the right
       answer. It stopped being invisible the day the lobby began seating eight players
       by default, so it is fixed here rather than left to that. */
    for (int w = 0; w < 8; w++) out->start_wp[w] = start_wp[w];
    /* WHO EACH SEAT IS, for the command line path. The lobby overwrites all of it; this
       is --skirmish with no lobby behind it, and the defaults are the lobby's own: the
       human takes --side, every computer takes the other side, everybody is on their own
       team, and everybody wears their own colour. The zero a memset leaves would put all
       eight on team 0, which is an eight way alliance and a match with nobody to fight,
       and all eight on colour 0, which is eight houses claiming one remap slot. */
    for (int w = 0; w < 8; w++) {
        out->player_house[w] = (w == 0) ? (side ? 1 : 0) : (side ? 0 : 1);
        out->player_team[w] = w;
        out->player_colour[w] = w;
    }
    /* RED ALERT'S SEATS ARE COUNTRIES. The human takes Greece for the Allies or the USSR
       for the Soviets, and the computers take the other side's countries in turn, each in
       its own colour; --countries overrides any seat. */
    if (ra3d) {
        static const int allies[6] = { RA_HOUSE_GREECE, RA_HOUSE_ENGLAND, RA_HOUSE_GERMANY,
                                       RA_HOUSE_FRANCE, RA_HOUSE_TURKEY, RA_HOUSE_SPAIN };
        static const int soviets[2] = { RA_HOUSE_USSR, RA_HOUSE_UKRAINE };
        for (int w = 0; w < 8; w++) {
            if (w == 0)
                out->player_house[w] = side ? RA_HOUSE_USSR : RA_HOUSE_GREECE;
            else
                out->player_house[w] = side ? allies[(w - 1) % 6] : soviets[(w - 1) % 2];
            if (countries[w] >= 0) out->player_house[w] = countries[w];
        }
    }
    /* --colours overrides any seat's colour in either game, so a script can start a match
       in exactly the colours a lobby could have picked. */
    for (int w = 0; w < 8; w++)
        if (colours[w] >= 0 && colours[w] <= 7) out->player_colour[w] = colours[w];
    /* The side of the human seat follows its country in a Red Alert match. */
    if (ra3d && out->player_house[0] >= 0) out->side = ra_country_soviet(out->player_house[0]);
    out->seed = seed;
    out->shroud_regrow = shroud_regrow;
    out->ctf = ctf;
    out->ai_difficulty = ai_difficulty;
    for (int w = 0; w < 8; ++w)
        out->ai_levels[w] = (unsigned char)(ai_levels[w] >= 0 ? ai_levels[w] : ai_difficulty > 0 ? ai_difficulty - 1 : 1);
    /* A skirmish has no campaign behind it, so the tech level has to be opened here or
       the build list stops at whatever the map's own BuildLevel says, which on the retail
       skirmish maps is 1. */
    if (skirmish && build <= 1) out->build = ra3d ? 10 : 7;
    return 0;
}

unsigned char g_campSave[5] = { 0, 0, 0, 0, 0 };

void game_set_campaign(int active, int side, int scenario, int dir, int var)
{
    g_campSave[0] = (unsigned char)active;
    g_campSave[1] = (unsigned char)side;
    g_campSave[2] = (unsigned char)scenario;
    g_campSave[3] = (unsigned char)dir;
    g_campSave[4] = (unsigned char)var;
}

void game_set_movie_player(int (*play)(void* user, const char* name), void* user)
{
    g_moviePlay = play;
    g_movieUser = user;
}

void game_get_campaign(int* active, int* side, int* scenario, int* dir, int* var)
{
    if (active)   *active   = g_campSave[0];
    if (side)     *side     = g_campSave[1];
    if (scenario) *scenario = g_campSave[2];
    if (dir)      *dir      = g_campSave[3];
    if (var)      *var      = g_campSave[4];
}

const char* enh_sidecar_path(int slot)
{
    static char p[1200];
    snprintf(p, sizeof p, "%s.enh", ds_payload_path(slot));
    return p;
}

void enh_save_state(int slot)
{
    if (g_enh.empty() && g_enhCounter.empty()) {
        remove(enh_sidecar_path(slot));      /* a stale one would be a lie */
        return;
    }
    FILE* f = fopen(enh_sidecar_path(slot), "wb");
    if (!f) {
        fprintf(stderr, "enhanced: could not write %s -- this save will forget which "
                        "rules have already fired\n", enh_sidecar_path(slot));
        return;
    }
    fprintf(f, "tick0 %d\n", g_enhTick0);
    for (size_t i = 0; i < g_enh.size(); i++)
        fprintf(f, "rule %s %d %d %d\n", g_enh[i].name, g_enh[i].was ? 1 : 0,
                g_enh[i].spent ? 1 : 0, g_enh[i].firedAt);
    for (size_t i = 0; i < g_enhCounter.size(); i++)
        fprintf(f, "counter %s %d\n", g_enhCounter[i].name, g_enhCounter[i].value);
    fclose(f);
}

void enh_load_state(int slot)
{
    enh_reset_runtime();
    FILE* f = fopen(enh_sidecar_path(slot), "rb");
    if (!f) return;
    char line[256];
    int rules = 0, counters = 0;
    while (fgets(line, sizeof line, f)) {
        char kind[16], name[24];
        int a = 0, b = 0, c = 0;
        if (sscanf(line, "%15s", kind) != 1) continue;
        if (!strcmp(kind, "tick0")) {
            sscanf(line, "%*s %d", &g_enhTick0);
        } else if (!strcmp(kind, "rule")) {
            if (sscanf(line, "%*s %23s %d %d %d", name, &a, &b, &c) != 4) continue;
            const int r = enh_rule_by_name(name);
            if (r < 0) continue;             /* the map was edited since the save */
            g_enh[r].was = (unsigned char)(a != 0);
            g_enh[r].spent = (unsigned char)(b != 0);
            g_enh[r].firedAt = c;
            rules++;
        } else if (!strcmp(kind, "counter")) {
            if (sscanf(line, "%*s %23s %d", name, &a) != 2) continue;
            g_enhCounter[enh_counter_index(name, true)].value = a;
            counters++;
        }
    }
    fclose(f);
    if (rules || counters)
        fprintf(stderr, "enhanced: restored %d rule%s and %d counter%s from the save\n",
                rules, rules == 1 ? "" : "s", counters, counters == 1 ? "" : "s");
}

int game_save_slot(int slot, const char* descr)
{
    DS_Slot tab[DS_SLOTS];
    DS_Slot r;
    FILE* f;

    if (!BrainSaveLoad) {
        printf("SAVE|slot=%d|REFUSED no CNC_Save_Load in this brain\n", slot);
        fflush(stdout);
        return 0;
    }
    /* SAVING A SKIRMISH IS REFUSED, and it is refused here rather than left to fail
       later. The engine writes the file happily; the problem is reading it back. The
       load call takes the game mode as an argument and USES IT TO SET the mode rather
       than to check it, and the save file itself does not record which mode it was made
       in. So a skirmish reloaded through the single player path comes back as a single
       player game: the computer opponent stops thinking, and the sidebar switches to a
       build list that was never filled. That fails silently, which is worse than not
       offering it. */
    if (g_skirmishRunning) {
        printf("SAVE|slot=%d|REFUSED a skirmish cannot be saved yet\n", slot);
        fflush(stdout);
        return 0;
    }
    if (slot < 0 || slot >= DS_SLOTS || !ds_get_dir()[0]) {
        printf("SAVE|slot=%d|REFUSED no save directory\n", slot);
        fflush(stdout);
        return 0;
    }
    /* NEVER OVER THE OTHER GAME'S SAVE. Each module saves in a folder of its own, so this
       only bites when one folder is shared on purpose (a --savedir handed to both); the
       slot dialog lists this game's slots only, and its empty row could then name a
       number the other game is using. */
    ds_read_index(tab);
    if (tab[slot].used && !ds_slot_mine(&tab[slot])) {
        printf("SAVE|slot=%d|REFUSED it holds a %s save\n", slot,
               tab[slot].game == DS_GAME_RA ? "Red Alert" : "Tiberian Dawn");
        fflush(stdout);
        return 0;
    }
    if (!BrainSaveLoad(true, ds_payload_path(slot), NULL)) {
        printf("SAVE|slot=%d|REFUSED the engine declined\n", slot);
        fflush(stdout);
        return 0;
    }

    memset(&r, 0, sizeof r);
    r.used = 1;
    r.slot = slot;
    snprintf(r.descr, sizeof r.descr, "%s", (descr && *descr) ? descr : g_bootScen);
    snprintf(r.scen, sizeof r.scen, "%s", g_bootScen);
    snprintf(r.pack, sizeof r.pack, "%s", g_bootPack);
    r.camp_active = g_campSave[0];
    r.camp_side = g_campSave[1];
    r.camp_scenario = g_campSave[2];
    r.camp_dir = g_campSave[3];
    r.camp_var = g_campSave[4];
    r.build = (unsigned char)g_bootBuild;
    r.cam_mode = (unsigned char)g_camMode;
    r.camx_m = (int)(g_camX * 1000.0f);
    r.camz_m = (int)(g_camZ * 1000.0f);
    r.dist_m = (int)(g_dist * 1000.0f);
    r.zoom_m = (int)(g_zoom * 1000.0f);
    r.music = g_au ? cnc_music_index(g_au) : -1;
    r.frame = g_engineFrame;
    r.game = (unsigned char)ds_get_game();
    r.bytes = 0;
    f = fopen(ds_payload_path(slot), "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        r.bytes = (unsigned int)ftell(f);
        fclose(f);
    }

    enh_save_state(slot);

    ds_read_index(tab);
    tab[slot] = r;
    ds_write_index(tab);

    printf("SAVE|slot=%d|%s|bytes=%u|frame=%d|scen=%s|%s\n",
           slot, r.descr, r.bytes, r.frame, r.scen, ds_payload_path(slot));
    /* The save format this build writes, for a gate that has to make an older one. */
    if (BrainLoadRefusal) {
        unsigned int expected = 0;
        BrainLoadRefusal(NULL, &expected);
        printf("SAVEFMT|slot=%d|version=%u\n", slot, expected);
    }
    fflush(stdout);
    return 1;
}

/* A SAVE FROM THE OTHER KIND OF BUILD IS REFUSED BEFORE ANYTHING IS TOUCHED (dossave.h,
   the save width word): its payload is the engine's memory at the other build's pointer
   and long widths, which this engine cannot read, and a 64-bit Windows engine would refuse
   it only after its own load had begun. Asked by every load path before the engine is
   called and before a running mission is left for another one: here, the pause dialog's
   Load (opt_do_load) and the shell's (load_slot_prepare). Says so in one LOAD line with the
   word and the sentence a player is shown. */
bool slot_width_refused(int slot)
{
    unsigned int word = 0;
    if (ds_slot_loadable(slot, DS_HOST_WIN64)) return false;
    ds_payload_word(slot, &word);
    printf("LOAD|slot=%d|REFUSED %s|word=0x%08x|%s\n", slot, ds_width_label(DS_HOST_WIN64),
           word, ds_width_refusal(DS_HOST_WIN64));
    fflush(stdout);
    return true;
}

int game_load_slot(int slot)
{
    DS_Slot tab[DS_SLOTS];

    g_loadFormatRefused = false;

    if (!BrainSaveLoad) {
        printf("LOAD|slot=%d|REFUSED no CNC_Save_Load in this brain\n", slot);
        fflush(stdout);
        return 0;
    }
    /* And loading INTO a skirmish is refused for the same reason: the mode is an
       argument to the load, so this path would quietly convert the running match. */
    if (g_skirmishRunning) {
        printf("LOAD|slot=%d|REFUSED a skirmish cannot be loaded yet\n", slot);
        fflush(stdout);
        return 0;
    }
    if (slot < 0 || slot >= DS_SLOTS) { printf("LOAD|slot=%d|REFUSED out of range\n", slot); fflush(stdout); return 0; }
    ds_read_index(tab);
    if (!tab[slot].used) {
        printf("LOAD|slot=%d|REFUSED empty\n", slot);
        fflush(stdout);
        return 0;
    }
    /* THE GAME HAS TO MATCH, before the mission does: both games have an SCG01EA, and one
       game's payload in the other's engine is the wrong world entirely. */
    if (!ds_slot_mine(&tab[slot])) {
        printf("LOAD|slot=%d|REFUSED saved by %s\n", slot,
               tab[slot].game == DS_GAME_RA ? "Red Alert" : "Tiberian Dawn");
        fflush(stdout);
        return 0;
    }
    /* AND THE KIND OF BUILD, which the payload's first word names. */
    if (slot_width_refused(slot)) return 0;
    /* THE MISSION HAS TO MATCH. The engine's payload restores the world, but the terrain
       heightfield, the models and the tiberium art come from the .pack this process booted
       with -- so loading a slot saved in a different mission would put the right objects on
       the wrong ground. The shell's Load Mission entry re-boots into the recorded scenario
       and then calls this; from the pause dialog the mission is by definition the same. */
    if (g_bootScen[0] && strcmp(tab[slot].scen, g_bootScen) != 0) {
        printf("LOAD|slot=%d|REFUSED saved in %s, running %s\n",
               slot, tab[slot].scen, g_bootScen);
        fflush(stdout);
        return 0;
    }
    /* The one line that says the payload reached the engine, so a gate can prove a refused
       slot never did. */
    printf("LOAD|slot=%d|to-engine\n", slot);
    fflush(stdout);
    if (!BrainSaveLoad(false, ds_payload_path(slot), "GAME_NORMAL")) {
        /* The literal string is mandatory: dllinterface.cpp returns false for anything
           that is not "GAME_NORMAL" or the multiplayer name. */
        unsigned int found = 0, expected = 0;
        if (BrainLoadRefusal && BrainLoadRefusal(&found, &expected) == 1) {
            /* A SAVE IN ANOTHER FORMAT. The engine's save version is a sum of its class
               sizes, so any build whose saved classes grew writes a version this one
               refuses. The engine has put back everything it read before refusing, so
               the running mission, if there is one, carries on and can still be saved. */
            g_loadFormatRefused = true;
            printf("LOAD|slot=%d|REFUSED another save format|found=%u|expected=%u|%s\n",
                   slot, found, expected, LOAD_FORMAT_REFUSAL);
        } else {
            printf("LOAD|slot=%d|REFUSED the engine declined\n", slot);
        }
        fflush(stdout);
        return 0;
    }

    /* ---- and now the renderer's own side, which is the part that is easy to get wrong.
       A load is a DISCONTINUITY: anything here that works by diffing this tick against the
       last one has to be told, or it will read the jump as an event. */
    g_viewApplied = true;          /* or the scenario's one-shot VIEW| yanks the camera */
    /* The campaign position the slot was saved at, so the shell reads it back after
       the mission and a won mission carries on from where the save left it. */
    g_campSave[0] = tab[slot].camp_active;
    g_campSave[1] = tab[slot].camp_side;
    g_campSave[2] = tab[slot].camp_scenario;
    g_campSave[3] = tab[slot].camp_dir;
    g_campSave[4] = tab[slot].camp_var;
    g_camMode = (int)tab[slot].cam_mode;
    g_camX = (float)tab[slot].camx_m / 1000.0f;
    g_camZ = (float)tab[slot].camz_m / 1000.0f;
    g_dist = (float)tab[slot].dist_m / 1000.0f;
    g_zoom = (float)tab[slot].zoom_m / 1000.0f;

    shroud_free();
    shroud_init(g_mapX, g_mapY, g_mapW, g_mapH);
    g_shroudFetchedFrame = -2;     /* the cached snapshot belongs to the old timeline */
    /* and so may Red Alert's templates: a bridge blown in one timeline stands in the other */
    if (g_raModule) g_raMapStale = true;

    g_m3Corpses.clear();infdeath_reset(false);g_vehicleMgPending.clear();g_vehicleMgShots=0;g_orderQ.clear();
    sb_queue_clear();g_wallPrevCells.clear();g_wallPrevValid=false;
    mesh_batch_clear();g_terrainShadowKey.clear();
    if(g_tibGpuReset)g_tibGpuReset();
    efx_pool_clear();              /* particles in flight belong to the abandoned one too */

    /* The vanished-unit tracker diffs consecutive dumps to find deaths. Leaving it armed
       across a load would spawn a burst of wreckage for every unit that "disappeared". */
    g_bldCellInit = false;
    g_vanished.clear();
    g_unitPrevPos.clear();
    g_unitPrevHouse.clear();
    g_unitPrev.clear();
    g_handDoor.clear();      /* the Hand of Nod gates, and the soldiers they last saw */
    g_handPrevInf.clear();
    g_handPrevValid = false;
    /* The shatter's mesh cache is keyed by INDEX into g_pack, which pack_free is about
       to invalidate, and its live pool holds those indices too. Neither may survive a
       mission. g_deathFirstFrame is cleared for the same reason: engine frames restart. */
    shatter_reset();
    /* The remastered buildings' entries (ebld_mod.h) hold the abandoned timeline's frames,
       positions and pieces in flight, so they go with the shatter's. */
    ebld_reset();
    evhc_reset();
    vehicle_budget_reset();
    eplc_reset();
    /* The tread marks and the claimed footprints belong to the timeline just abandoned,
       and the recorded tick queue is keyed on g_engineFrame, which restarts. Both go.
       The static geometry does NOT: the terrain and the play rectangle are the same, and
       rebuilding a 20 MB buffer on a load would be a visible stall for no reason. */
    grass_crush_reset();
    /* The ground tracks go with them, and for the same two reasons: they are a record
       of a battle in a timeline that has just been abandoned, and every point in them
       is stamped with an engine frame number that is about to restart. */
    treadmark_reset();
    dmg_reset();
    efx_mesh_reset();
    g_deathFirstFrame.clear();

    /* The engine cancelled placement its side; keep our own latches in step. */
    g_sbPowerOn=false;g_ehProgress.clear();
    g_sbRepairOn = false;
    g_sbSellOn = false;
    sb_cancel_placement();
    /* The loaded world's bank is a new baseline for the credit tick, not a change. */
    g_cashPrev = -1;
    funds_cue_reset();

    refresh_objects();             /* rebuilds objects, walls, riders, tiberium, pads */

    sync_selection_from_brain();
    /* And the half of the mission's state the engine's save does not hold: which
       Enhanced rules have already fired, and what the counters have reached. Without
       this the ambush you already survived arrives again on every reload. */
    enh_load_state(slot);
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

    if (g_au && tab[slot].music >= 0)
        cnc_music_play_index(g_au, tab[slot].music);

    printf("LOAD|slot=%d|frame=%d|scen=%s|objects=%d\n",
           slot, g_engineFrame, tab[slot].scen, (int)g_objects.size());
    fflush(stdout);
    return 1;
}

int g_pendingLoadSlot = -1;
bool g_optTextInput = false;

int opt_slot_rows(void* user, DOPT_SlotRow* out, int max)
{
    DS_Slot tab[DS_SLOTS];
    int order[DS_SLOTS];
    int i, j, n = 0;
    (void)user;
    ds_read_index(tab);
    for (i = 0; i < DS_SLOTS; i++)
        if (ds_slot_mine(&tab[i])) order[n++] = i;
    /* newest first; equal times fall back to the engine frame, then the number */
    for (i = 1; i < n; i++) {
        const int k = order[i];
        j = i;
        while (j > 0) {
            const DS_Slot* a = &tab[order[j - 1]];
            const DS_Slot* b = &tab[k];
            const bool older = (a->mtime < b->mtime)
                            || (a->mtime == b->mtime && a->frame < b->frame)
                            || (a->mtime == b->mtime && a->frame == b->frame && a->slot > b->slot);
            if (!older) break;
            order[j] = order[j - 1];
            j--;
        }
        order[j] = k;
    }
    if (n > max) n = max;
    for (i = 0; i < n; i++) {
        const DS_Slot* r = &tab[order[i]];
        /* A slot this build cannot load carries what it is in place of its side, and is
           greyed in Load Mission (dossave.h ds_slot_loadable). It stays in the list. */
        const int loadable = ds_slot_loadable(r->slot, DS_HOST_WIN64);
        out[i].slot = r->slot;
        out[i].disabled = !loadable;
        snprintf(out[i].text, sizeof out[i].text, "(%s) %s",
                 !loadable ? ds_width_label(DS_HOST_WIN64)
                 : r->game == DS_GAME_RA ? ((r->scen[2] == 'U') ? "Soviet" : "Allies")
                                         : ((r->scen[2] == 'B') ? "NOD" : "GDI"),
                 r->descr);
    }
    return n;
}

/* Returns true when the dialog should close: the load happened here, or it has been
   handed to the shell. The mission ends in the second case; the caller reads
   g_pendingLoadSlot through game_pending_load_slot after game_loop returns. */
bool opt_do_load(void)
{
    DS_Slot tab[DS_SLOTS];
    const int sl = dopt_slot_pick(&g_optState);
    if (sl < 0 || sl >= DS_SLOTS) return false;
    ds_read_index(tab);
    if (!tab[sl].used) {
        printf("LOAD|slot=%d|REFUSED empty\n", sl);
        fflush(stdout);
        return false;
    }
    if (!ds_slot_mine(&tab[sl]))
        return game_load_slot(sl) != 0;   /* refuses it, and says which game saved it */
    /* A save from the other kind of build: refused here, before either branch below, so
       the running mission is neither replaced in place nor left for the shell. The player
       is told why over the slot list, and OK goes back to it. */
    if (slot_width_refused(sl)) {
        dopt_open_page_notice(&g_optState, DS_WIDTH_CAPTION, ds_width_refusal(DS_HOST_WIN64));
        printf("NOTICE|open|caption=%s|lines=%d|text=%s\n", g_optState.ncaption,
               g_optState.brlines, ds_width_refusal(DS_HOST_WIN64));
        fflush(stdout);
        return false;
    }
    if (!g_bootScen[0] || !strcmp(tab[sl].scen, g_bootScen)) {
        if (game_load_slot(sl)) return true;
        /* A save in another format: the engine refused it and put everything back, so the
           mission carries on. Say why over the slot list, as for the width above. */
        if (g_loadFormatRefused) {
            dopt_open_page_notice(&g_optState, LOAD_FORMAT_CAPTION, LOAD_FORMAT_REFUSAL);
            printf("NOTICE|open|caption=%s|lines=%d|text=%s\n", g_optState.ncaption,
                   g_optState.brlines, LOAD_FORMAT_REFUSAL);
            fflush(stdout);
        }
        return false;
    }
    /* Another mission's slot: the shell boots that mission and loads it there. */
    g_pendingLoadSlot = sl;
    printf("LOAD|slot=%d|saved in %s, running %s: handing over to the shell\n",
           sl, tab[sl].scen, g_bootScen);
    fflush(stdout);
    return true;
}

bool opt_do_delete(void)
{
    const int sl = dopt_slot_pick(&g_optState);
    const int ok = ds_delete(sl);
    printf("DELETE|slot=%d|%s\n", sl, ok ? "removed" : "REFUSED");
    fflush(stdout);
    dopt_slots_reload(&g_optState);
    return ok != 0;
}

int game_pending_load_slot(void)
{
    const int sl = g_pendingLoadSlot;
    g_pendingLoadSlot = -1;
    return sl;
}

int game_slot_list(DS_Slot* out, int max)
{
    DS_Slot tab[DS_SLOTS];
    int i, n = 0;
    ds_read_index(tab);
    for (i = 0; i < DS_SLOTS && n < max; i++)
        if (ds_slot_mine(&tab[i])) out[n++] = tab[i];
    return n;
}

/* WHERE THE CRASH CAME FROM, on Windows: the return addresses of the thread that faulted,
   nearest first, as module+offset (the names the watchdog's STUCK lines use). An uncaught
   std::bad_alloc reaches here through std::terminate and abort without the stack being
   unwound, so the allocation that was refused and the code that asked for it are on it;
   the offsets are read against the unstripped program of the same build with addr2line.
   RtlCaptureStackBackTrace walks the unwind tables of each image and allocates nothing. */
void crash_stack_note(void)
{
#ifdef _WIN32
    enum { FRAMES = 28 };
    void* frames[FRAMES];
    const USHORT n = RtlCaptureStackBackTrace(1, FRAMES, frames, NULL);
    char line[1600], where[200];
    size_t used = 0;
    line[0] = 0;
    for (USHORT i = 0; i < n; i++) {
        stuck_where((uintptr_t)frames[i], where, sizeof where);
        const int k = snprintf(line + used, sizeof line - used, "%s%s", i ? " " : "",
                               where[0] ? where : "?");
        if (k < 0 || (size_t)k >= sizeof line - used) break;
        used += (size_t)k;
    }
    if (n) fprintf(stderr, "FATAL|stack|nearest first: %s\n", line);
#endif
}

void crash_stage_handler(int sig)
{
    /* stderr is unbuffered on both binaries, and is aliased to the log file on Windows. */
    fprintf(stderr, "\nFATAL: signal %d while: %s\n", sig, g_bootStage ? g_bootStage : "?");
    address_space_note("FATAL");
    crash_stack_note();
    fflush(stderr);
    signal(sig, SIG_DFL);
    raise(sig);
}

void crash_stage_install(void)
{
    fatal_out_refresh();   /* standard error may have been pointed at the log since */
    static bool done = false;
    if (done) return;
    done = true;
    fatal_guard_install();
    signal(SIGSEGV, crash_stage_handler);
    signal(SIGABRT, crash_stage_handler);
    signal(SIGILL,  crash_stage_handler);
    signal(SIGFPE,  crash_stage_handler);
}

int trace_run(const GameOpts* o, int ticks)
{
    if (!BrainTriggerInfo) {
        fprintf(stderr, "TRACE|FAIL|this brain does not export OpenCNC3D_Trigger_Info\n");
        return 1;
    }
    /* The names come from the FILE rather than the engine, because a trigger that has
       already gone by the time we look is exactly the case this is measuring. Nothing
       reads them in a play run, so the trace reads them itself. */
    {
        char ip[1024];
        snprintf(ip, sizeof ip, "%s%s%s.INI", o->dir ? o->dir : "",
                 (o->dir && *o->dir && o->dir[strlen(o->dir) - 1] != '/') ? "/" : "",
                 o->scen ? o->scen : "");
        edit_read_triggers(ip);
    }
    std::vector<TraceRow> rows;
    g_traceFired.clear();
    g_traceEnhFired.clear();
    g_traceRan = ticks;
    for (size_t i = 0; i < g_triggers.size(); i++) {
        TraceRow r;
        snprintf(r.name, sizeof r.name, "%s", g_triggers[i].name);
        r.persist = g_triggers[i].persist;
        r.event   = g_triggers[i].event;
        r.action  = g_triggers[i].action;
        r.firedAt = -1;
        rows.push_back(r);
    }
    fprintf(stderr, "TRACE|%s|%d native rules, %d Enhanced, %d ticks (%.1f minutes)\n",
            o->scen ? o->scen : "", (int)rows.size(), (int)g_enh.size(), ticks,
            ticks / 900.0f);

    int over = -1;
    for (int t = 0; t < ticks; t++) {
        if (!brain_advance(0)) { over = t; break; }
        g_simTicks++;
        refresh_objects();                 /* also drives the Enhanced evaluator */
        for (size_t i = 0; i < rows.size(); i++)
            if (rows[i].firedAt < 0 && !BrainTriggerInfo(rows[i].name, 0, 0, 0, 0)) {
                rows[i].firedAt = t;
                g_traceFired[std::string(rows[i].name)] = t;
            }
    }

    int fired = 0, never = 0, opaque = 0;
    for (size_t i = 0; i < rows.size(); i++) {
        const TraceRow& r = rows[i];
        if (r.persist == 2) {
            fprintf(stderr, "TRACE|  ?   |%-4s  %-14s -> %-18s  persistent, no signal\n",
                    r.name, TRIG_EVENT[r.event], TRIG_ACTION[r.action]);
            opaque++;
        } else if (r.firedAt >= 0) {
            fprintf(stderr, "TRACE| FIRED|%-4s  %-14s -> %-18s  at tick %d (%.1f min)%s\n",
                    r.name, TRIG_EVENT[r.event], TRIG_ACTION[r.action], r.firedAt,
                    r.firedAt / 900.0f,
                    r.persist == 1 ? "  [last of its attachments]" : "");
            fired++;
        } else {
            fprintf(stderr, "TRACE| NEVER|%-4s  %-14s -> %-18s  in %.1f minutes\n",
                    r.name, TRIG_EVENT[r.event], TRIG_ACTION[r.action], ticks / 900.0f);
            never++;
        }
    }
    for (size_t i = 0; i < g_enh.size(); i++) {
        const EnhRule& e = g_enh[i];
        if (e.firedAt >= 0)
            fprintf(stderr, "TRACE| FIRED|%-4s  ENHANCED, %s of %d -> %-8s at tick %d "
                            "(%.1f min)\n", e.name, e.all ? "ALL" : "ANY", e.nclause,
                    e.carrier, e.firedAt, e.firedAt / 900.0f);
        else
            fprintf(stderr, "TRACE| NEVER|%-4s  ENHANCED, %s of %d -> %-8s in %.1f "
                            "minutes\n", e.name, e.all ? "ALL" : "ANY", e.nclause,
                    e.carrier, ticks / 900.0f);
    }
    /* What the conditions were actually looking at when the run ended. A rule that never
       fired is a question -- "was my threshold wrong, or did the world never get there?"
       -- and this is the answer, without which the report only says the rule is dead. */
    if (!g_enh.empty()) {
        for (std::map<std::string, HouseStore>::const_iterator it = g_houseStore.begin();
             it != g_houseStore.end(); ++it)
            fprintf(stderr, "TRACE|WORLD|%-8s credits %-6d units %-3d buildings %d\n",
                    it->first.c_str(), it->second.credits, it->second.units,
                    it->second.buildings);
        for (size_t i = 0; i < g_enhCounter.size(); i++)
            fprintf(stderr, "TRACE|WORLD|counter %-8s %d\n", g_enhCounter[i].name,
                    g_enhCounter[i].value);
    }
    for (size_t i = 0; i < g_enh.size(); i++)
        if (g_enh[i].firedAt >= 0)
            g_traceEnhFired[std::string(g_enh[i].name)] = g_enh[i].firedAt;
    fprintf(stderr, "TRACE|TOTAL|%d fired, %d never fired, %d not traceable%s\n",
            fired, never, opaque,
            over >= 0 ? "  (the mission ended early)" : "");
    if (over >= 0)
        fprintf(stderr, "TRACE|ENDED|the scenario was decided at tick %d (%.1f min)\n",
                over, over / 900.0f);
    return 0;
}

/* Imported IDs do not encode the house. The native Player key still does. */
bool map_import_enemy_side(const GameOpts* o)
{
    if (!o || !o->scen || strncmp(o->scen, "IMP", 3))
        return o && o->scen && strlen(o->scen) > 2 &&
            (o->ra3d ? toupper((unsigned char)o->scen[2]) == 'U'
                      : toupper((unsigned char)o->scen[2]) == 'B');
    const std::string path = std::string(o->dir ? o->dir : "") + o->scen + ".INI";
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char line[512]; bool basic = false, soviet = false;
    while (fgets(line, sizeof line, f)) {
        char* p = line; while (*p == ' ' || *p == '\t') ++p;
        if (*p == '[') { basic = !strncasecmp(p, "[Basic]", 7); continue; }
        if (!basic || strncasecmp(p, "Player", 6)) continue;
        p += 6; while (*p == ' ' || *p == '\t') ++p;
        if (*p++ != '=') continue;
        while (*p == ' ' || *p == '\t') ++p;
        char* end = strpbrk(p, " \t\r\n;"); if (end) *end = 0;
        soviet = o->ra3d ? (!strcasecmp(p, "USSR") || !strcasecmp(p, "Ukraine"))
                         : !strcasecmp(p, "BadGuy");
    }
    fclose(f); return soviet;
}

/* game_boot in pieces: four runs of its lines that no `return` leaves (see game_parse_args_a). */
GAME_SPLIT_NOINLINE void game_boot_options(const GameOpts* const o)
{
    if (o) {
        snprintf(g_bootScen, sizeof g_bootScen, "%s", o->scen ? o->scen : "");
        snprintf(g_bootPack, sizeof g_bootPack, "%s", o->pack ? o->pack : "");
        g_bootBuild = o->build;
        g_editOn = (o->edit != 0);
        /* The briefing, for Restate. Read here, once per mission, from the same INI
           the engine is about to read and from MISSION.INI when that carries none. */
        brief_load(o->dir, o->scen, o->dosdata);
        g_autorestateStep = 0;
        g_autoloadStep = 0;
        g_autosaveStep = 0;
        g_shroudEditorOff = g_editOn ? 1 : 0;
        /* Enhanced rules are read whether this is a play or an edit: PLAYING is the whole
           point of them, and the editor needs them to show what the map already carries.
           Read before the engine boots, because a carrier is an ordinary trigger and the
           engine will have loaded it either way. */
        {
            char ep[1024];
            snprintf(ep, sizeof ep, "%s%s%s.INI", o->dir ? o->dir : "",
                     (o->dir && *o->dir && o->dir[strlen(o->dir) - 1] != '/') ? "/" : "",
                     o->scen ? o->scen : "");
            effects_lab_read(ep);
            enh_read(ep);
            enh_reset_runtime();
            g_enhTick0 = -1;
            g_enhWarned = false;
        }
        if (g_editOn) {
            edit_load_bin(o->dir, o->scen);
            /* A DIFFERENT DOCUMENT HAS ARRIVED, so the auto heightmap's report and its
               standing arm belong to a map that is no longer open. */
            ah_report_clear();
            {   /* the orders and triggers the editor cannot see, read before it can
                   overwrite the file that holds them */
                char ip[1024];
                snprintf(ip, sizeof ip, "%s%s%s.INI", o->dir ? o->dir : "",
                         (o->dir && *o->dir && o->dir[strlen(o->dir) - 1] != '/') ? "/" : "",
                         o->scen ? o->scen : "");
                edit_read_prior(ip);
                edit_read_kind(ip);
                edit_read_overlay_extra(ip);
                edit_read_waypoints(ip);
                edit_read_triggers(ip);
                edit_read_teams(ip);
                edit_read_zones(ip);
            }
            snprintf(g_editDir,  sizeof g_editDir,  "%s", o->dir  ? o->dir  : "");
            snprintf(g_editScen, sizeof g_editScen, "%s", o->scen ? o->scen : "");
            {   /* THE MAP'S DISPLAY NAME, out of [Basic] Name=. Read AFTER g_editScen is
                   set, and only after: a Name= that merely repeats the slot is the file
                   talking about itself rather than a name, and edit_read_title needs the
                   slot to tell those apart. */
                char ip[1024];
                snprintf(ip, sizeof ip, "%s%s%s.INI", o->dir ? o->dir : "",
                         (o->dir && *o->dir && o->dir[strlen(o->dir) - 1] != '/') ? "/" : "",
                         o->scen ? o->scen : "");
                edit_read_title(ip);
            }
            /* The undo history belongs to the map that is open, not to the process:
               Ctrl+P plays and comes back through here, and undoing across that
               boundary would restore objects into a different scenario. */
            g_undo.clear();
            g_redo.clear();
            g_editLoadedOk = false;   /* the baseline is the first snapshot pushed */
            /* HERE, not after refresh_objects(): that point runs BEFORE g_editOn is set,
               which is the same trap that silently disabled the REVERT baseline. */
            /* The drawers are NOT built here: the pack, and with it the theater whose
               bank decides which templates can be drawn, is not loaded yet. Cleared, and
               built on first use. */
            g_terrBuilt = false;
            /* 5 is SCRIPT with the team view showing, the same shorthand --uitest
               uses, so a shot of it needs no clicking. */
            if (g_editModeArg >= 0) {
                g_scriptView = (g_editModeArg == 5) ? 1 : (g_editModeArg == 6) ? 2 : 0;
                if (g_scriptView == 1 && !g_teams.empty()) { g_teamSel = 0; g_teamOrder = 0; }
                if (g_scriptView == 2 && !g_enh.empty())   { g_enhSel = 0;  g_enhClause = 0; }
                g_editMode = -1;
                edit_set_mode(g_editModeArg >= 5 ? 4 : g_editModeArg);
            }
        }
    }
    /* Each mission's verdict is its own; a stale one from the last mission must
       not end this one at tick 0. */
    memset(&g_gameOver, 0, sizeof(g_gameOver));
    g_gunWinnerSeat = -1;
    g_gunHeldChoice = -1;
    g_gunLaunch = {};
    g_gunRaLayerFrame = -1;
    g_gunRaLayers.clear();
    g_verdictSpoken = false;
    funds_cue_reset();
    g_simTicks = 0;
    /* The credit tick compares polls; the first poll of a new world is a baseline and
       not a change, or a mission that opens richer than the last one ended would trill. */
    g_cashPrev = -1;
    g_cashLastStep = 0;
    g_cashUp = g_cashDown = g_cashNoVoice = g_cashSilent = 0;
}

GAME_SPLIT_NOINLINE void game_boot_art(const GameOpts* const o)
{
    fx_lighting_select(&g_fx,fx_lighting_theater(g_pack.theater));
    /* Explicit inspection switches override automatic theater defaults. */
    if(g_cliNoSky)g_fx.m3_env=0;
    if(g_cliNoContact)g_fx.contact_on=0;
    /* Selecting the mission theater is initialization, not a preference edit. */
    opt_visuals_adopt();
    /* THE FIXED CARTRIDGE BUILDINGS go into the pack just loaded, before the liveries
       are built from it, so a seat's colour reaches their textures as well. Read from
       disc once per process; appended to every pack, because pack_free takes them away
       with the rest of it. Loaded whether or not Enhanced is on, for the reason the
       authored models are: the Visuals page can switch Enhanced on mid-mission. */
    boot_screen(0.05f);
    n64fix_load(o->models3d);
    n64fix_attach();
    /* AND THE REMASTERED BUILDINGS (ebld_mod.h), the same way and for the same reasons:
       read once, appended to every pack, loaded whether or not Enhanced is on. */
    ebld_load(o->models3d);
    /* the remastered cursors: read once, attached to each pack by c3d_init */
    boot_screen(0.06f);
    ecur_load(o->models3d);
    ecur_ra_load(o->models3d);
    ebld_attach();
    /* AND THE REMASTERED VEHICLES AND AIRCRAFT (evhc_mod.h), after the buildings, whose
       attach begins the pack's liveries afresh. */
    boot_screen(0.09f);
    evhc_load(o->models3d);
    evhc_load_gun_ra(o->models3d);
    evhc_attach();
    /* AND THE PLACEMENTS (ebld_place.h), last: each finds its building's triangles in the
       pack meshes the two above just made, and the Construction Yard its MCV's. */
    boot_screen(0.11f);
    eplc_load(o->models3d);
    eplc_attach();
    /* AND RED ALERT'S ATOM BOMB (ra3d_atom_mod.h): its blast's parts and textures, read
       once, appended to every pack like the models above. */
    ra3d_atom_load(o->models3d);
    ra3d_atom_attach();
    /* and its other effects with forms of their own (ra3d_efxm_mod.h) */
    ra3d_efxm_load(o->models3d);
    ra3d_efxm_attach_all();
    /* The Database tab caches a model's bounds by MESH INDEX, and the index of an
       appended fixed model depends on how many meshes this pack carries, so a cache
       kept from the last mission could frame one model by another's box. */
    g_cxBounds.clear();
    /* TEAM COLOURS, in the one place both halves are ready: the houses were assigned when
       the scenario was read, and the two decodes the extra liveries are built from only
       exist once the pack is loaded. The seat count is the lobby's, clamped the same way
       arm_skirmish clamps it, so the walk asks about exactly the seats that were seated. */
    if (o->skirmish && (g_teamColours || gun_game_match())) {
        /* The same count the roster uses, and for the same reason: "computers plus one"
           counts nobody in an all human room, so half the field went unpainted. */
        const int ge_ai = (o->ai_count < 1) ? 1 : (o->ai_count > 7 ? 7 : o->ai_count);
        livery_resolve(g_matchRows > 0 ? g_matchRows : (ge_ai + 1));
        if (g_teamColours) livery_build();
    } else if (g_raModule) {
        livery_build();
    } else if (!o->skirmish && funpark_livery_seat()) {
        livery_build();
    }

    /* THE 3D CURSOR SET IS RESOLVED FROM THE PACK WE JUST LOADED, so forget whatever was
       resolved from the last one. c3d_init() reads g_pack.type for CUR00..CUR0D, and
       c3d_have() runs it lazily and latches the answer in g_c3dReady FOR THE LIFETIME OF
       THE PROCESS. Nothing reset that flag anywhere, which is two bugs in one:
         - the one the project owner hit. The menu's Visuals screen draws a pointer, that asks
           c3d_have(), and at menu time g_pack is EMPTY. c3d_init resolved 0 of 14
           models, printed "keeping the 1995 DOS sprite everywhere", set the latch, and
           the mission that booted afterwards never got its console cursors back. The
           renderer's own gates could not see it: cnc_eyes never opens that screen, so
           there the first c3d_have() has always come after the pack.
         - a latent one nobody had hit yet. The shell plays mission after mission in ONE
           process and each loads its own pack, so a second mission was already using the
           first mission's cursor resolution. Correct only while every pack agrees.
       Clearing it HERE, next to the load, is what makes both go away, and it is the
       right place: the flag caches a fact about g_pack and this is where g_pack changes. */
    g_c3dReady = false;

    /* The 1995 DOS infantry sprites. Needs the GL context (uploads textures), so it
       sits here next to load_pack. A missing pack degrades loudly to the N64 art. */
    if (o->dosinf) {
        /* THE SKIRMISH TEST IS NOT REDUNDANT WITH THE ONE INSIDE livery_resolve:
           g_liveryOf is cleared only by livery_resolve, which itself runs only under
           this condition, so a campaign booted after a skirmish IN THE SAME PROCESS
           still holds the last match's seat colours. Without it the campaign boot would
           build every colour that match wore -- up to 612 textures and 33 MB -- for art
           no campaign house can ever draw, because GoodGuy, BadGuy and Neutral all miss
           livery_of_house. It is asked BEFORE the load as well as after, because the
           8-bit index the repaint reads is 4.7 MB that a campaign has no use for.
           The one campaign exception is a Funpark mission, whose Multi4 player wears
           light blue (funpark_livery_seat, run above on a map livery_reset emptied at
           the top of this boot, so a Multi4 entry here can only be that one). */
        const bool wantLivery = g_teamColours
            && (o->skirmish || (!g_raModule && g_liveryOf.count("Multi4")));
        dosinf_load(o->dosinf, wantLivery);
        /* The seats' colours were resolved above and the sprite sheets exist only now,
           so this is the single point at which a rifleman can be repainted into his
           player's colour. */
        if (wantLivery)
            dosinf_livery_build();
    }
    /* The cartridge infantry's firing, prone and crawling strips. Same GL-context rule,
       and loaded whichever art is chosen, since the art can be switched mid-mission. It
       sits beside the mission's packs; a missing one is a line on stderr and soldiers
       drawn in the cartridge art stand while they fight. */
    boot_screen(0.19f);
    n64inf_load("n64infantry.pack");
    n64inf_livery_build();
    /* Uniform source pairs are needed only during the boot's livery build.
       An editor can introduce a new house later; ordinary missions cannot.
       Clear only newly retained sprite pairs, preserving existing mesh pairs. */
    if (!o->edit) for (PackTex& tx : g_pack.tex) if (tx.uniformSource) {
        std::vector<unsigned char>().swap(tx.gdi);
        std::vector<unsigned char>().swap(tx.nod);
        tx.uniformSource = false;
    }

    /* The 1995 construction animations. Same GL-context rule; a missing pack
       degrades loudly to buildings popping in finished, exactly as before. */
    if (o->dosmake)
        dosmake_load(o->dosmake);

    /* The cartridge's particle-effect textures (see bake_efx.py). Needs the live GL
       context; a missing pack degrades to the old procedural billboards. */
    boot_screen(0.20f);
    efx_load_pack(o->efx);
    /* And the remastered art beside it, loaded whatever the mode: Enhanced can be turned on
       mid-game, and it only draws while it is (g_efxEnhOn). */
    if (o->efxEnh)
        efx_load_pack_enh(o->efxEnh);
    /* and, in a Red Alert mission, the sheets painted for its own effects beside it
       (ra3d_efxm_mod.h) */
    ra3d_efxm_sheets(o->models3d);
    ra3d_ore_dir(o->models3d);   /* (Red Alert's ore packs, read at their first frame) */

    /* A BORROWED PACK gets re-skinned here -- AFTER load_pack, which is the only point
       at which there is anything to repaint. The first version of this sat up in the
       editor's boot block and ran against an empty cell list, doing nothing at all and
       saying nothing about it. Everything downstream reads the terrain: the objects
       stand on it, the radar is coloured from it, picking marches down it. */
    if (o->reskin) {
        edit_reskin_from_bin(o->dir, o->scen);
        g_groundGen++;      /* new cells and heights in the same pack */
        /* The reskin zeroes the height range; read it back from the map's own heights
           now, so a click before the first frame is drawn already meets the right
           ground (draw_frame keeps it current after that). */
        terrain_range_refresh();
    }
    if (g_camFreeOn && g_editOn) {
        edit_cam_begin();
        g_camYaw = g_camFreeYaw * 0.0174533f;
        g_camPitchFree = g_camFreePitch * 0.0174533f;
        {
            float ex, ey, ez;
            edit_cam_eye(&ex, &ey, &ez);
            edit_cam_set_eye(ex, g_camFreeY, ez);
        }
        fprintf(stderr, "edit: free camera yaw %.0f pitch %.0f height %.0f\n",
                g_camFreeYaw, g_camFreePitch, g_camFreeY);
    }
    boot_screen(0.20f);
    verdict_load(o->verdict);   /* needs the live GL context: it uploads textures */
    dostib_load(o->dostib);
}

GAME_SPLIT_NOINLINE void game_boot_art_enhanced(const GameOpts* const o,
        std::string& packpath)
{
    /* Enhanced only when it draws, but loaded unconditionally: the panel can turn
       the chain on mid-game and a load needs a live GL context, which this is. */
    /* WHICH TIBERIUM. The remastered Tiberium (a version 3 pack, art/remaster/resources)
       is approved in every theater, so while the default name is asked for, a mission loads
       TIB3D_RINGS_PACK when it is there, and the old tib3d.pack only as the fallback when
       it is not. A path given by hand (--tib3d) is used as it is. The colour dials' cached
       hue is measured from the sheet, so it is cleared for whichever sheet comes in. */
    const char* tibPath = o->tib3d;
    if (tibPath && !strcmp(tibPath, "tib3d.pack") && access(TIB3D_RINGS_PACK, R_OK) == 0)
        tibPath = TIB3D_RINGS_PACK;
    g_tibcolNative = -1.0f;
    g_tibcolDoneTex = 0;
    if (tibPath && tib3d_load(tibPath) && g_tib3dRings) {
        fprintf(stderr, "tiberium: rings rule colour, hue %.2f saturation %.2f while the dials are shipped\n",
                TIB3D_RINGS_HUE, TIB3D_RINGS_SAT);
    }
    /* Same footing as the two above and for the same reason: Enhanced only when it
       draws, loaded unconditionally because the panel can turn the chain on mid-game
       and an upload needs a live GL context. */
    /* BEFORE the models, because m3_load uploads and the first draw may follow it
       immediately; the cube has to exist by then. */
    boot_screen(0.20f);
    sky3d_load(o->sky3d);
    sky3d_load_freeglue_reflection("freeglue.pack");
    boot_screen(0.20f);
    m3_load(o->models3d);
    boot_screen(0.27f);
    ant3d_load(o->models3d);
    /* the Unity explosion beside the models, and its two hooks: the claim, which takes
       the anims it replaces away from the cartridge's recipes, and the pass the chain
       runs after its resolve. Loaded at its first use (boot_art.h), unless the switch
       asks for the start. */
    uvfx_defer(o->models3d);
    if (boot_art_retired_at_start()) uvfx_ensure();
    g_efxClaim = uvfx_claim;
    /* Red Alert's anims in Tiberian Dawn's numbers, where its effects start, one blast a
       dead building, and its projectiles left to its sprite pass (ra3d_effects_mod.h) */
    ra3d_efx_install();
    /* and its atom bomb's own blast (ra3d_atom_mod.h) */
    ra3d_atom_install();
    /* and its other effects of its own, which also reach the atom bomb's (ra3d_efxm_mod.h) */
    ra3d_efxm_install();
    /* a remastered building's death explosion, the lab's, emitted on the particle tick */
    g_efxBeforeIntegrate = ebld_boom_step;
    g_efxOnFire = uvfx_on_fire;
    /* the Obelisk's beam (laser_mod.h), kept from the shot's EFX|LINE for as long as it shows */
    g_efxOnLine = laser_on_line;
    g_uvRigidLaunch = evhc_msam_launch;
    g_efxBulletOffset = uvfx_launch_offset;
    g_efxBulletReplaced = evhc_ssml_replaces_bullet;
    g_efxSmokeReplaced = evhc_ssml_replaces_smoke;
    g_efxIsClaimed = uvfx_is_claimed;
    g_fxAfterResolve = uvfx_after_resolve;
    g_fxExplosionWant = explosion_bloom_want;
    g_fxExplosionDraw = explosion_bloom_draw;
    /* Loaded whether or not the switch that draws it is on, for the reason the packs
       above are: the panel has to be able to turn it on mid-run without a reload, and a
       missing pack has to be reported once at start rather than at the moment somebody
       ticks a box. Only where the mission's theater can draw them, which no switch can
       change mid-mission; the editor loads them whatever its map (boot_art.h). */
    const bool mottleTheater = g_editOn || boot_art_all_theaters() || mottle_theater_can_draw();
    if (o->mottle && *o->mottle && !mottleTheater) {
        printf("BOOTART|mottle|not loaded|theater=%s|this theater never draws it\n",
               g_raModule ? (ra2d_theater_letter_of(g_theater) == 'S' ? "RA_SNOW" : "RA_INTERIOR")
                          : g_pack.theater);
        fflush(stdout);
        memledger_bytes("mottle_gl", 0);
    }
    if (o->mottle && *o->mottle && mottleTheater) {
        const bool desertMottle = !g_raModule && (!strcmp(g_pack.theater, "DESERT")
                                                 || !strcmp(g_pack.theater, "SAND"));
        /* Keep an explicit --mottle override; the standard banks follow the theater.
           Never fall back to Temperate grass/moss when the Desert pack is missing. */
        const char* path = desertMottle && !strcmp(o->mottle, "mottle.pack")
                           ? "mottle_desert.pack" : o->mottle;
        if (!mottle_load(path)) fprintf(stderr, "mottle: unavailable for %s: %s\n", g_pack.theater, path);
    }
    /* The scattered bushes and grass clumps (foliage3d_mod.h), found beside the missions
       like the trees; a folder without the pack draws none and says nothing. */
    if (g_folPath && *g_folPath) {
        FILE* ff = fopen(g_folPath, "rb");
        if (ff) { fclose(ff);
            const bool desert=!strcmp(g_pack.theater,"DESERT") || !strcmp(g_pack.theater,"SAND");
            FILE* df=desert?fopen("foliage3d_DESERT.pack","rb"):NULL;
            if(df){fclose(df);foliage3d_load("foliage3d_DESERT.pack");}else foliage3d_load(g_folPath);
        }
    }
    /* The rocks after the foliage: their pack is appended to the foliage's models. */
    if (g_rockPath && *g_rockPath) {
        const char* rp = rock3d_path_for_theater();
        FILE* rf = fopen(rp, "rb");
        if (rf) { fclose(rf); rock3d_load(rp); }
    }
    boot_screen(0.35f);
    desert_details_load();
    /* --texset, applied here because g_pack is loaded by now and the answer depends on
       it. AND IT SAYS SO WHEN IT CANNOT BE HONOURED, which is the whole reason this
       block is more than one line: a pack older than CNC3DPKG carries no DOS terrain
       index at all (load_pack leaves terrainTexDos at -1 on any magic below 'G'), so
       terrain_texset_drawn falls straight back to the cartridge bank. The switch itself
       still logs that it moved, so the request looks answered, the ground is unchanged,
       and every screenshot taken that way is the cartridge's art under another name.
       Three rounds of previews went out that way before anybody looked at the pixels. */
    /* THE PLAYER'S ENHANCED PICTURE. The same set game_visuals_default_enhanced applies
       for the player, applied here because this program never calls that function: the
       chain alone leaves the console's infantry, the 1995 sidebar and the cartridge's
       hard decal edge in a shot that is meant to show what Enhanced looks like. */
    if (o->enhanced) {
        fx_filter_set(g_fx.bilinear);
        if (o->texset < 0)
            fx_texset_set((int)g_fx.texset);
        /* The Enhanced sheet is built on first draw; built now instead, so what this
           line and the check below report is what the ground will show. Not in the Red
           Alert module, which never draws the placeholder pack's ground (ra3d_terrain.h). */
        if (fx_texset_get() == FX_TEX_ENH && !g_raModule) terrain_enh_ensure();
        fx_infset_set((int)g_fx.infset);
        sb_set_hud_new(g_fx.new_hud != 0);
        sb_set_ui_scale(1 + (int)(g_fx.ui_scale + 0.5f));
        decal_set_soft(g_fx.decal_soft);
        fprintf(stderr, "FX|enhanced|the player's picture: terrain %s, infantry %s, "
                        "%s sidebar, decal edge %.2f, bilinear %s\n",
                fx_texset_name(terrain_texset_drawn()), fx_infset_name(fx_infset_get()),
                g_fx.new_hud ? "640x480" : "1995 DOS", g_fx.decal_soft,
                g_fx.bilinear ? "on" : "off");
    }
    if (o->texset >= 0) {
        fx_texset_set(o->texset);
        /* Asking for the cartridge art on the command line is the same choice the panel
           row makes, so it has the same consequence for the grass. */
        fx_grass_follow_texset();
        if (fx_texset_get() == FX_TEX_ENH && !g_raModule) terrain_enh_ensure();
        const int drawn = terrain_texset_drawn();
        if (drawn != o->texset && !g_raModule)
            fprintf(stderr, "FX|texset|ASKED FOR %s AND THIS PACK CANNOT DRAW IT: %s "
                            "is on the ground instead. %s carries no atlas for it "
                            "(pack magic %.8s; the DOS bank needs CNC3DPKG or later, "
                            "rebaked by tools/bakery/bake5.py; the Enhanced one needs "
                            "terrainenh_<THEATER>.pack, tools/bakery/pack_remaster_terrain.py)\n",
                    fx_texset_name(o->texset), fx_texset_name(drawn),
                    packpath.c_str(), g_pack.magic);
    }
    boot_screen(0.43f);
    doscrate_load(o->doscrate);
    smudge_load(o->smudge);
    /* The remastered aprons live beside the smudge pack, as bibenh.pack. */
    {
        std::string bp = o->smudge ? o->smudge : "smudge.pack";
        const size_t sl = bp.find_last_of("/\\");
        bp = (sl == std::string::npos ? std::string() : bp.substr(0, sl + 1)) + "bibenh.pack";
        bibenh_load(bp.c_str());
        /* and the remastered craters and scorch marks, as decalenh.pack: the sheets this
           mission's theater draws (ra3d_decal_sheets_wanted) */
        std::string dp = bp.substr(0, bp.size() - strlen("bibenh.pack")) + "decalenh.pack";
        decalenh_load(dp.c_str(), g_raModule,    /* (Red Alert's snow burns grey) */
                      ra3d_decal_sheets_wanted);
    }
}

GAME_SPLIT_NOINLINE void game_boot_cursor_camera_audio(const GameOpts* const o)
{

    /* The DOS cursor draws itself from the pack's MOUSE frames; the OS arrow would
       sit on top of it, so it goes away. If the pack predates the MOUSE shape the
       renderer still runs, with the OS arrow and a loud warning, because an old
       pack should degrade, not crash. */
    {
        char cerr[256];
        if (cur_init(g_dbPack, cerr, sizeof(cerr),
                     o->ra3d ? (g_theater == CNC_THEATER_WINTER ? 1
                               : g_theater == CNC_THEATER_NONE ? 3 : 2) : 0)) {
            SDL_ShowCursor(SDL_DISABLE);
        } else {
            g_cursorOn = false;
            fprintf(stderr, "WARNING: %s; falling back to the OS cursor\n", cerr);
        }
    }
    if (o->cam) {
        float cx = g_camX, cz = g_camZ;
        if (sscanf(o->cam, "%f,%f", &cx, &cz) == 2) {
            g_camX = cx; g_camZ = cz;
            g_viewApplied = true;    /* an explicit --cam outranks the scenario view */
        }
    }

    /* THE SCORE. In 1995 a mission opens on Act on Instinct and then walks the playlist
       in order: scenario.cpp:117, :143 and :174 all queue THEME_AOI as the scenario comes
       up, and conquer.cpp:1602 starts the next track whenever nothing is playing. The
       menu's MAP1 is stopped by starting this, which is what taking the score away from
       Select_Game and giving it to the mission looks like.

       SHUFFLE IS ON BY DEFAULT NOW (the project owner, 26 Aug 2026): "In the game have shuffle enabled
       by default as well (except for GDI1, which should always play Act on Instinct as
       the first track, then shuffle)." So every mission shuffles, and the OPENING track
       is shuffled too -- otherwise every mission still starts on AOI and only the second
       track ever differs, which is not what having shuffle on means.

       GDI1 IS THE EXCEPTION AND IS NAMED, not inferred: SCG01EA and SCG01EC are the first
       GDI mission and its alternate. Act on Instinct opening the first mission of the
       campaign is the game's signature, and losing it to a coin toss would be a worse
       game for a more consistent rule.

       --theme NAME still forces the opening track and outranks both, because it is the
       testing flag five audio gates steer with.
       If the opener is not on this disc the playlist picks the first track that is, and
       if there is no score at all it turns itself off and says so. */
    /* THE EDITOR IS A WORKBENCH, NOT A MISSION: no score, and anything the menu left
       playing stops here. Playtest boots with edit off and gets the full playlist below,
       the way the game starts. (From main, kept ahead of the shuffle rather than instead
       of it -- both arms are wanted.) */
    if (g_au && g_editOn) {
        cnc_music_stop(g_au);
        cnc_music_set_playlist(g_au, 0);
    } else if (g_au && o->ra3d) {
        /* Red Alert theme.cpp owns 39 tracks, with Allied and Soviet availability
           flags. The mission OPENS on its [Basic] Theme= (Start_Scenario hands it to
           Play_Movie, which queues it), or on THEME_FIRST when that says "No theme"
           (scenario.cpp: Queue_Song(THEME_FIRST)). Either goes straight to Play_Song,
           which never asks Is_Allowed, so the opener is not the side's: a Soviet mission
           opens on Bigfoot like an Allied one. Only the tracks after it are chosen by
           side, in table order (Next_Song, sequential while shuffle is off). An opener
           that is not on the disc gives way to the next track that is. */
        /* WHAT THE MENU WAS PLAYING ENDS HERE. A theme only gives way when the next one
           opens, so without the score installed Red Alert's menu INTRO (the one track the
           module carries) went on looping into every skirmish, listed nowhere in the
           jukebox and, once stopped, never to be started again. */
        cnc_music_stop(g_au);
        cnc_music_set_shuffle(g_au, 0);
        cnc_music_set_playlist(g_au, 1);
        int opening = g_theme ? cnc_music_find_theme(g_au, g_theme) : -1;
        if (opening < 0 && g_scenTheme[0]) opening = cnc_music_find_theme(g_au, g_scenTheme);
        if (opening < 0) opening = 0;   /* THEME_FIRST */
        if (!cnc_music_play_index(g_au, opening)) {
            opening = cnc_music_next_theme(g_au, opening);
            if (opening >= 0) cnc_music_play_index(g_au, opening);
        }
    } else if (g_au) {
        const bool gdi1 = (strncmp(g_bootScen, "SCG01", 5) == 0);
        cnc_music_stop(g_au);       /* the menu's theme ends here, as in Red Alert above */
        cnc_music_seed_shuffle(g_au, g_bootScen);
        cnc_music_set_shuffle(g_au, 1);
        const char* opener = g_theme ? g_theme : ((gdi1 || g_theme) ? "AOI" : NULL);
        /* A FUNPARK MISSION OPENS ON ITS OWN [Basic] Theme=, which all five set to the
           dinosaur score J1 (three by its title, "Untamed Land"): Start_Scenario's Funpark
           arm hands it to Play_Movie with the action movie, which queues it. Matched the
           way ThemeClass::From_Name matches, on the file name or a piece of the title. */
        int funparkTheme = -1;
        if (!opener && (g_bootScen[2] == 'J' || g_bootScen[2] == 'j') && g_scenTheme[0]) {
            for (int i = 0; i < cnc_music_theme_count(g_au) && funparkTheme < 0; i++) {
                const ThemeEntry* t = cnc_music_theme(g_au, i);
                if (!strcasecmp(t->name, g_scenTheme)
                    || (t->fullname && strstr(t->fullname, g_scenTheme)))
                    funparkTheme = i;
            }
            fprintf(stderr, "music: Funpark mission %s opens on %s (Theme=%s)\n", g_bootScen,
                    funparkTheme >= 0 ? cnc_music_theme(g_au, funparkTheme)->name : "the shuffle",
                    g_scenTheme);
        }
        int aoi;
        if (opener) {
            aoi = cnc_music_theme_index(opener);
        } else if (funparkTheme >= 0) {
            aoi = funparkTheme;
        } else {
            aoi = cnc_music_next_theme(g_au, -1);   /* shuffled, because shuffle is on */
        }
        cnc_music_set_playlist(g_au, 1);
        if (aoi < 0 || !cnc_music_play_index(g_au, aoi)) {
            const int first = cnc_music_next_theme(g_au, -1);
            if (first >= 0)
                cnc_music_play_index(g_au, first);
            else
                fprintf(stderr, "music: no score on this disc; the mission is silent\n");
        }
    }

    /* The pose test exists because DEFECT 5 cannot be checked on SCB01EA: the only objects
       the mission gives a non-zero facing are BGGY and JEEP, whose model-table slots are
       still unsolved, so they draw as fallback boxes. This lays one chosen mesh out eight
       times, one per compass point, on bare ground: if the rotation is right the row reads
       as one vehicle turning. */
    if (o->posetest) {
        g_objects.clear(); ++g_liveryObjectRevision;
        g_riders.clear();
        g_cargoLinks.clear();
        g_clip_to_map = false;
        g_clamp_camera = false;      /* the pose row is laid out off the tactical rect */
        sb_set_radar(false);
        for (int k = 0; k < 8; k++) {
            SimObject so;
            memset(&so, 0, sizeof(so));
            so.kind = K_UNIT;
            snprintf(so.type, sizeof(so.type), "%s", o->posetest);
            snprintf(so.house, sizeof(so.house), "%s", "BadGuy");
            /* The row has to lie along screen-horizontal or the eight poses are not
               directly comparable, and "screen-horizontal" is a different world direction
               in each mode: the (+x, +z) diagonal under CAM_ORTHO's 45 degree yaw, and
               plain +x under CAM_N64, whose yaw is zero. */
            so.cx = g_mapX + 4 + k * 2;
            so.cy = (g_camMode == CAM_N64) ? (g_mapY + 4) : (g_mapY + 4 + k * 2);
            so.wx = so.ex = (float)so.cx + 0.5f;
            so.wz = so.ez = (float)so.cy + 0.5f;
            so.fw = so.fh = 1;
            so.face = k * 32;                    /* N, NE, E, SE, S, SW, W, NW */
            /* --turtest N: every pose also aims its turret part N DirType units
               clockwise OFF the hull, so one screenshot shows hull and turret
               decoupled at all eight facings. -1 (default) = turret centred. */
            so.tface = (g_turTest >= 0) ? ((so.face + g_turTest) & 255) : -1;
            so.str = so.maxstr = 100;
            g_objects.push_back(so);
        }
        g_camX = (float)(g_mapX + 4 + 2 * 4);
        g_camZ = (g_camMode == CAM_N64) ? (float)(g_mapY + 4)
                                        : (float)(g_mapY + 4 + 2 * 4);
        fprintf(stderr, "posetest: %s at facings 0,32,...,224 (N,NE,E,SE,S,SW,W,NW)\n",
                o->posetest);
    }
}

int game_boot(SDL_Window* win, const GameOpts* o)
{
    StartupBootScope startupBoot(o ? o->scen : NULL);
    crash_stage_install();
    g_bootStage = "game_boot entry";
    g_bootAutomated = (o && confine_automated(o)) ? 1 : 0;
    lowmem_mission_begin();   /* MEM|budget: the room this mission starts with */
    fatal_guard_tests();
    livery_reset();  /* no previous match's Multi colours in a new campaign/editor */
    g_bootRefusal[0] = 0;   /* this start's reason, not the last one's */
    g_dos2dRa = o && o->ra3d;
    /* a local skirmish asked for Gun Game: computer players, no room (arm_skirmish); never
       on a course, which is raced instead */
    g_gunOnCourse = o && rly_will_race(o, false);
    g_gunLocal = o && o->skirmish && o->gun_game && !o->ra3d && !o->net_mode && !nm_active() && !g_gunOnCourse;
    g_ga = GaHud();
    if (gun_game_match()) {
        /* the roster ships in evhc/gunra/ beside the models, a folder every module
           installer accepts; a play folder may still hold it at the top (the engine looks
           in the same two places, init.cpp) */
        if (access("evhc/gunra/GUNRA.MIX", R_OK) != 0 && access("GUNRA.MIX", R_OK) != 0) {
            boot_refuse("Gun Game's roster file %s is missing", "GUNRA.MIX");
            return 0;
        }
        const char* assets[] = {"gunra-sprites.pack", "gunra-cameos.pack"};
        for (const char* asset : assets) {
            if (access(asset, R_OK) == 0) continue;
            boot_refuse("Gun Game's roster file %s is missing", asset);
            return 0;
        }
    }
    g_raAudio = g_dos2dRa;
    g_raModule = g_dos2dRa;
    boot_screen_begin(win, o);
    /* (the sound engine took its language before the game was known: Red Alert's pack now) */
    lang_apply_audio();
    /* Red Alert's Enhanced dialogs come from its own kit in a renderer started on its own
       too; under the frontend, which chose the kit at the title, this changes nothing. */
    if (g_raModule && !em_red_alert()) em_set_red_alert("OpenCNC3D", "");
    /* Red Alert's mission names say the side: SCG.. Allied, SCU.. Soviet */
    if (g_raModule) em_set_mission_side(map_import_enemy_side(o));
    /* The saves this mission lists, writes and loads are its own game's (dossave.h). */
    ds_set_game(g_raModule ? DS_GAME_RA : DS_GAME_TD);
    /* and so the Enhanced pause page's Load, Save and Delete open the slot dialog, as they
       do under the frontend (shell_select_ra), rather than a notice that they cannot yet */
    if (g_raModule) em_set_route_ready(EM_ROUTE_SAVES, 1);
    /* The Soviet score for a Soviet mission, or in a skirmish for a Soviet country. */
    cnc_music_set_red_alert(g_au, g_raAudio && o && (o->skirmish ? o->side != 0
                                                     : map_import_enemy_side(o)) ? 2 :
                                  g_raAudio ? 1 : 0);
    game_boot_options(o);

    std::string packpath;
    if (o->pack) packpath = o->pack;
    else { packpath = o->scen; packpath += ".pack"; }

    /* THE ONE PRECHECK, and only one on purpose. The engine composes the mission file's
       name exactly as this does (directory and scenario glued with no separator, then
       .INI) and reads it as a plain file, so a name this cannot open is a name the engine
       cannot open either, and refusing here says which file rather than "the engine
       refused". The theater archive is deliberately NOT prechecked: the engine now
       survives a missing or damaged one, and a check that mirrored its Theater= rules
       imperfectly would refuse missions the engine plays. */
    g_bootStage = "boot_precheck (the mission file)";
    {
        char ini[1024];
        snprintf(ini, sizeof ini, "%s%s.INI", o->dir ? o->dir : "", o->scen ? o->scen : "");
        FILE* pf = fopen(ini, "rb");
        if (!pf) {
            boot_refuse("The mission file %s is missing", ini);
            g_bootStage = "boot_precheck refused this mission start (no mission is running)";
            return 0;
        }
        fclose(pf);
    }

    boot_screen(0.01f);
    g_bootStage = "boot_brain (load dylib, CNC_Init, start scenario)";
    if (!boot_brain(find_brain(o->dylib), o->content, o->dir, o->scen, o->build, o)) {
        /* Every refusal inside names itself; this is the floor under the ones that do
           not (a lobby that could not be armed, a skirmish the engine would not seat). */
        if (!g_bootRefusal[0])
            boot_refuse("The engine refused to start mission %s", o->scen ? o->scen : "");
        /* A REFUSED START IS NOT A RUNNING MISSION, and the breadcrumb has to stop
           naming the step that refused. game_shutdown clears the stage on the way out of
           a mission that ran, but no caller runs a shutdown after a boot that turned
           back, so the stage stayed pointed at this call for the rest of the session and
           a later crash line would have placed the fault inside it. The reason for the
           refusal has already been printed by whatever refused. */
        g_bootStage = "boot_brain refused this mission start (no mission is running)";
        return 0;
    }

    /* The audio engine outlives a mission (one device per process), so EVA's queue and
       its talking-now handle must be cleared here or the second mission of a session is
       mute: a stale handle reads as still-talking forever and every line is dropped as
       "someone is already speaking". */
    cnc_audio_reset_speech(g_au);

    /* Said AFTER the brain is open, because whether it can run them is a property of the
       brain and the answer is a dlsym away. A map tagged Enhanced whose rules cannot run
       is a mission with holes in it, and that has to be stated at load rather than
       discovered as an ambush that never came. */
    if (!g_editOn && (!g_enh.empty() || g_enhTagged)) {
        if (BrainSpringTrigger)
            fprintf(stderr, "enhanced: %s carries %d Enhanced rule%s\n",
                    o->scen ? o->scen : "", (int)g_enh.size(),
                    g_enh.size() == 1 ? "" : "s");
        else
            fprintf(stderr, "enhanced: *** %s NEEDS ENHANCED SCRIPTING AND THIS BRAIN "
                            "CANNOT RUN IT. %d rule%s will not fire; the mission will "
                            "play with holes in it. ***\n",
                    o->scen ? o->scen : "", (int)g_enh.size(),
                    g_enh.size() == 1 ? "" : "s");
    }

    /* The REAL framebuffer, not the requested one. The shell sized this window
       before any mission existed, and the auto-fit zoom below has to agree with the
       pixels it is actually going to draw into. */
    int fbw = o->w, fbh = o->h;
    SDL_GL_GetDrawableSize(win, &fbw, &fbh);

    set_cam_mode(g_camMode);          /* also builds the billboard basis for the pitch */
    set_dist(g_dist);
    boot_screen(0.03f);
    g_bootStage = "load_pack (the mission's art)";
    if (!load_pack(packpath.c_str(), g_pack)) {
        /* load_pack has already said on stderr exactly which read refused; the player's
           sentence only has to tell "not there" from "there but unreadable". */
        if (access(packpath.c_str(), R_OK) != 0)
            boot_refuse("The mission's art file %s is missing", packpath.c_str());
        else
            boot_refuse("The mission's art file %s is damaged or from another build",
                        packpath.c_str());
        g_bootStage = "load_pack refused this mission start (no mission is running)";
        return 0;
    }
    load_debug_pack(packpath.c_str());
    if (!map_import_ra_ground(o)) return 0;
    game_boot_art(o);
    game_boot_art_enhanced(o, packpath);

    /* THE LAST OF THE MISSION'S SET-UP, and load_pack has to stop taking the blame for
       it. The pack is home by here; what is left calls out again -- the sidebar and the
       DOS cursor upload their own textures, and the score opens the disc after that. */
    boot_screen(0.46f);
    g_bootStage = "sidebar, cursor and score";

    /* The sidebar needs a live GL context (it uploads the cameo and font textures), so
       it comes up here and not in boot_brain. Everything it is allowed to touch is in
       this one struct: two brain entry points and the renderer's own projection. */
    {
        SbHooks hk;
        memset(&hk, 0, sizeof(hk));
        g_scenLabel = (o && o->scen) ? o->scen : "SCRIPT";
        hk.GetState = BrainGetState;
        hk.SidebarReq = BrainSidebar;
        hk.SuperWeaponReq = BrainSuperWeapon;
        hk.Advance = BrainAdvance;
        hk.Dump = BrainDump;
        hk.WorldToScreen = world_to_screen;
        hk.TerrainCornerY = terrain_corner_y;
        hk.CellBlocker = place_blocker_name;
        hk.CellStructure = place_cell_structure;
        hk.GroundSeen = place_ground_seen;
        hk.OwnWallKind = place_own_wall_kind;
        hk.Layout = NULL;          /* the DOS layout depends on nothing but the window */
        hk.RadarPlot = dos_radar_plot;
        hk.RadarPlotRGBA = h6_radar_plot;
        hk.GunPlayers = gun_game_match() ? g_matchRows : 0;
        /* THE MAP BUTTON'S THIRD STATE, and the hook is deliberately left NULL in a
           campaign: sidebar.cpp:2635 and :2646 reach the player list only when GameToPlay
           is not GAME_NORMAL, and a null hook is that test made structural instead of
           repeated. The seat count is the lobby's, clamped exactly as arm_skirmish clamps
           it, and it is set OUTSIDE the team-colour test above because --noteamcolours
           turns paint off, not players. */
        /* HOW MANY PLAYERS ARE ACTUALLY IN IT, which arm_skirmish has already counted off
           the seat table. This used to be "computers plus one", which is right for a
           skirmish and wrong for every match: an all human room has no computers, so an
           eight player game drew a two row list. */
        g_rosterSeats = o->skirmish ? (g_matchRows > 0
                          ? g_matchRows
                          : (((o->ai_count < 1) ? 1 : (o->ai_count > 7 ? 7 : o->ai_count)) + 1))
                      : 0;
        g_rosterN = 0;
        g_rosterFrame = -2;
        hk.Roster = o->skirmish ? sb_roster_fetch : 0;
        hk.StructureReq = BrainStructureReq;
        hk.EffectTime=eh_effect_time;hk.OwnedBuilding=eh_owned_building;
        hk.BuildPotential=BrainBuildPotential;
        hk.Unselect = ui_unselect_for_targeting;
        hk.Speak = ui_speak_vox;
        hk.NoFunds = ui_no_funds;
        /* radar.cpp:348 picks the bezel by house; the scenario letter is the house. */
        /* radar.cpp:348 picks the bezel by house. In the campaign the scenario letter
           IS the house, which is why the name is read here. A skirmish map is named for
           neither side, so the side comes from the lobby instead. */
        if (o->skirmish) {
            hk.nod = o->side ? 1 : 0;
        } else {
            hk.nod = map_import_enemy_side(o) ? 1 : 0;
        }
        hk.mapX = g_mapX; hk.mapY = g_mapY; hk.mapW = g_mapW; hk.mapH = g_mapH;
        hk.playX = g_playX; hk.playY = g_playY; hk.playW = g_playW; hk.playH = g_playH;
        hk.SayCannotPlace = say_cannot_deploy;
        const char* sidebarPack = o->ra3d
            ? (g_theater == CNC_THEATER_WINTER ? "ra3d/sidebar-snow.pack"
               : g_theater == CNC_THEATER_NONE ? "ra3d/sidebar-interior.pack"
                                                 : "ra3d/sidebar-temperat.pack")
            : o->dospack;
        if (!sb_init(hk, o->cameos, sidebarPack)) {
            boot_refuse("The sidebar's art file %s could not be loaded",
                        o->dospack && *o->dospack ? o->dospack : "dossidebar.pack");
            g_bootStage = "sb_init refused this mission start (no mission is running)";
            return 0;
        }
        if (o->radar_strict) sb_force_radar(false);
        if (o->radar_force)  sb_force_radar(true);
        if (o->radar_off) sb_set_radar(false);
        sb_poll();
    }
    game_boot_cursor_camera_audio(o);
    /* A SLOT TO LOAD INTO THIS MISSION, when the shell booted it for that: the main
       menu's Load Mission, or a pause-dialog load of another mission's slot. The boot
       above is the same boot every mission gets, so the load lands on a world whose
       terrain, models and sidebar belong to the slot's own scenario, which is the one
       thing game_load_slot cannot supply itself. A load that fails is a mission start
       that failed: the player asked for the save, not for the mission from tick one. */
    if (o && o->load_slot1 > 0) {
        g_bootStage = "loading the saved game";
        if (!game_load_slot(o->load_slot1 - 1)) {
            fprintf(stderr, "load: slot %d could not be loaded into %s\n",
                    o->load_slot1 - 1, g_bootScen);
            if (g_loadFormatRefused)
                boot_refuse("%s", LOAD_FORMAT_REFUSAL);
            else
                boot_refuse("The saved game in slot %d could not be loaded into mission %s",
                            o->load_slot1 - 1, g_bootScen);
            g_bootStage = "the saved game refused to load (no mission is running)";
            game_shutdown();
            return 0;
        }
    }
    /* A RALLY'S OWN PICTURE: no sidebar and the Enhanced graphics for the match, handed
       back by game_shutdown, and the course's start and finish lines (rally_mod.h). */
    rly_boot(o);
    camera_startup_zoom(fbw, fbh, g_editOn);
    fprintf(stderr, "zoom: OLD camera range %.1f .. %.1f px/cell (start %.1f)\n",
            ZOOM_MIN, ZOOM_MAX, g_zoom);
    fprintf(stderr, "zoom: N64 camera range %.0f .. %.0f leptons -- the cartridge's own "
                    "far limit is %.0f and the last %.0f are OURS, a registered "
                    "deviation; under Enhanced the near limit is %.0f, also OURS (start %.0f, "
                    "%.1f px/cell horizontally at %d wide)\n",
            N64_DIST_MIN, DIST_MAX_OURS, N64_DIST_MAX, DIST_MAX_EXTRA, DIST_MIN_ENH, g_dist,
            (float)fbw * 256.0f / (2.0f * g_dist * tanf(cam_fovy_deg() * 0.5f * (float)M_PI / 180.0f)
                                   * cam_aspect(fbw, fbh)),
            fbw);
    fprintf(stderr, "camera: %s (press C in the live window to switch)\n", cam_mode_name());
    if (g_sb.GunPlayers) {
        g_fxpEnhancedLocked = true;
        g_gunGraphicsBeforeMatch = fx_mode_of(&g_fx);
        if (g_gunGraphicsBeforeMatch != FX_MODE_ENHANCED) {
            g_gunSavePath = g_fxpSavePath;
            g_fxpSavePath[0] = 0;
            gmw_switch_quiet(FX_MODE_ENHANCED);
        }
        printf("GUNGAME|graphics|enhanced\n");
    }
    /* Predictable shader compilation belongs to loading, before the first tactical
       frame. No simulation, animation sampling or draw is performed here. */
    /* Red Alert compiles what its 3D scene uses: its trees are 1996 sprites and its ground
       is drawn without the cliff relief, so those two programs would be work for nothing.
       The water program is the variant for whichever sea this mission has. */
    if(g_fx.enabled && (!g_raModule || !g_fx.dos_classic) && mesh_perf_switch("OPENCNC3D_PREWARM")) {
        const Uint64 start=SDL_GetPerformanceCounter();
        glPushAttrib(GL_TEXTURE_BIT|GL_ENABLE_BIT|GL_VIEWPORT_BIT);
        const bool ready=fx_boot();
        if(ready) {
            if(g_fx.tree3d && !g_raModule){tree3d_prog();tree3d_nrm_prog();}
            if(cliff_relief_on() && !g_raModule)cliff_pom_prog();
            if(g_fx.water_fx)water_prog_get();
            if(!g_m3.empty()){m3_prog();m3_nrm_prog();}
            if(g_fx.einf_blood)ir_decal_prog();
            str_class_prog();
        }
        glPopAttrib();
        printf("PERFWARM|shaders_ms=%.2f|draws=0\n",fprof_now_ms(start,SDL_GetPerformanceCounter()));
        if(ready)water_textures_prepare();
    }
    /* The mission is up. Anything that dies from here on is not a mission-start fault, and
       the stage must stop claiming that it is. */
    boot_screen(0.50f);
    g_bootStage = "mission running";
    stuck_arm(true, o);
    startupBoot.complete();
    return 1;
}

/* Numeric proof of the inverse transform. Needs no frame at all, and no window:
   it is arithmetic on the camera, printed. */
int game_run_picktest(const GameOpts* o)
{
    return unproject_test(o->w, o->h);
}
