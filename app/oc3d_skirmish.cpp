/* oc3d_skirmish.cpp -- part of the program in opencnc3d.cpp.
 *  A lobby's answers turned into a match, in both games. */
#include "oc3d_internal.h"
#include "../game/brain_path.h"

namespace oc3d {

/* The lobby's word for an unpicked start on the wire and the engine's are one number. */
static_assert(SK_START_RANDOM == OPENCNC3D_START_RANDOM, "doslobby.h and cnc_game.h disagree on RANDOM");

void lobby_report_seats(const SK_Lobby* lob)
{
    /* ALL EIGHT, not ai_count + 1: with a BLOCKed seat in the middle (mode 3) the seats
       in play are not a prefix, and a gate filters them by mode. */
    const int players = 8;
    for (int i = 0; i < players; i++)
        printf("APP|lobby|player=%d|house=%s|team=%d|colour=%d|mode=%d|start=%d|difficulty=%s\n", i,
               lob->house[i] ? "Nod" : "GDI", lob->team[i] + 1, lob->colour[i],
               lob->mode[i], lob->start_wp[i],
               lob->mode[i] == SK_SEAT_BOT ? sk_level_name(lob->ai_levels[i]) : "-");
    int seen[8], dup = 0;
    for (int i = 0; i < 8; i++) seen[i] = 0;
    for (int i = 0; i < 8; i++) {
        const int c = lob->colour[i];
        if (c < 0 || c >= 8 || seen[c]) dup++;
        else seen[c] = 1;
    }
    printf("APP|lobby|colours=%d,%d,%d,%d,%d,%d,%d,%d|duplicates=%d\n",
           lob->colour[0], lob->colour[1], lob->colour[2], lob->colour[3],
           lob->colour[4], lob->colour[5], lob->colour[6], lob->colour[7], dup);
}

/* The lobby's answer, into the options block the renderer reads. Every field the screen
   offers is copied; nothing is inferred and nothing is left over from a previous match. */
/* THE BRAIN'S ORDER-WIRE HASH, read WITHOUT starting a game.
   Two peers whose engines lay an order out differently cannot exchange one, and the
   handshake refuses that pair by name. But the handshake now happens in the LOBBY, before
   any mission is booted, so the number has to be available before the brain is running.
   OpenCNC3D_Event_ABI is a plain export that touches no game state, so opening the library and
   calling one function is enough and costs a few milliseconds once.

   RETURNS 0 IF IT CANNOT BE READ, AND ZERO IS NOW A REFUSAL RATHER THAN A PASS. It used
   to mean "could not compute one", and the check was skipped: two builds that had each
   failed to read their own engine compared 0 against 0, matched, and played with the
   compatibility check silently off. The handshake now refuses a zero on either side, on
   its own reason, ahead of the mismatch and the map. A build with no readable brain still
   OPENS the multiplayer screen; what it can no longer do is be seated. */
unsigned mp_brain_abi(const char* dylib)
{
    static unsigned cached = 0;
    static bool tried = false;
    /* AND THIS BUILD'S NAME, folded into the word every room is compared by. The game
       list greys a room whose word differs, so a room of another build is greyed before
       anybody presses JOIN, and the host refuses it by name if somebody does (see
       nm_set_build). Named here, before the word is built, so no caller can reach the
       word before the name is set. */
    nm_set_build(OPENCNC3D_BUILD);
    if (tried) return nm_abi_with_build(cached);
    tried = true;
    /* NO PATH GIVEN (the launcher and the .app pass none): ask the ONE search the game
       itself uses. This function used to carry its own list of three hardcoded ".dylib"
       names, which is why a Windows build found nothing, announced an order-wire hash of
       0, and was refused by every Mac host as an incompatible engine -- while two Windows
       builds, both announcing 0, matched each other and switched the check off. The list
       lives in game/brain_path.h now and that header carries the whole account. */
    if (!dylib || !*dylib)
        dylib = opencnc3d_find_brain(NULL);
    if (dylib && *dylib) {
        void* h = dlopen(dylib, RTLD_LAZY | RTLD_LOCAL);
        if (h) {
            typedef int (*abifn)(unsigned*, int);
            abifn fn = (abifn)dlsym(h, "OpenCNC3D_Event_ABI");
            if (fn) {
                unsigned slots[32];
                memset(slots, 0, sizeof slots);
                const int n = fn(slots, 32);
                typedef unsigned (*policyfn)(void);
                policyfn policy = (policyfn)dlsym(h, "OpenCNC3D_AI_Policy");
                if (n > 10 && policy) cached = (slots[10] ^ policy()) * 16777619u;
            }
            dlclose(h);
        }
    }
    if (!cached) {
        fprintf(stderr, "menu: could not read the brain's order-wire layout from '%s'; "
                        "games will not be checked for engine compatibility\n",
                dylib ? dylib : "(none)");
    }
    return nm_abi_with_build(cached);
}

/* The index of a skirmish map by its scenario name, or -1. */
int mp_map_index(const char* scen)
{
    for (int i = 0; i < (int)g_skirmish.size(); i++)
        if (g_skirmish[i].scen == scen) return i;
    return -1;
}

/* The scenario's own bytes, the .INI and the .BIN, hashed the same way the renderer
   hashes them so the two agree. 0 means the files could not be read. */
unsigned mp_scen_hash(const char* dir, const char* scen)
{
    static const char* const EXT[2] = { ".INI", ".BIN" };
    /* Red Alert's loose rules files sit in the missions folder itself, not beside an
       imported map, so they are read from the folder as given. */
    const std::string rulesDir(dir ? dir : "");
    std::string importedDir;
    if (scen && (!strncmp(scen, "IMP", 3) || !strncmp(scen, "USER", 4))) {
        importedDir = std::string(dir ? dir : "");
        if (importedDir.find("user_maps/") == std::string::npos) importedDir += "user_maps/";
        dir = importedDir.c_str();
    }
    unsigned h = 2166136261u;
    int got = 0, i;
    if (!scen || !*scen) return 0u;
    for (i = 0; i < 2; i++) {
        char path[1024];
        unsigned char buf[8192];
        size_t n;
        FILE* f;
        snprintf(path, sizeof path, "%s%s%s", dir ? dir : "", scen, EXT[i]);
        f = fopen(path, "rb");
        if (!f) continue;
        for (n = 0; EXT[i][n]; n++) { h ^= (unsigned char)EXT[i][n]; h *= 16777619u; }
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
            size_t k;
            for (k = 0; k < n; k++) { h ^= buf[k]; h *= 16777619u; }
        }
        fclose(f);
        got++;
    }
    /* AND RED ALERT'S RULES FILES, which set every unit's cost, strength and speed: two
       copies that differ build different armies from the same map, so they are part of
       what a match starts from, exactly as the renderer's own fingerprint counts them
       (net_rules_fold in cnc_eyes.cpp, the same bytes in the same order). */
    if (got && g_ra3dPreview) {
        static const char* const RULES[2] = { "RULES.INI", "AFTRMATH.INI" };
        for (i = 0; i < 2; i++) {
            char path[1024];
            unsigned char buf[8192];
            size_t n;
            FILE* f;
            snprintf(path, sizeof path, "%s%s", rulesDir.c_str(), RULES[i]);
            f = fopen(path, "rb");
            if (!f) continue;
            for (n = 0; RULES[i][n]; n++) { h ^= (unsigned char)RULES[i][n]; h *= 16777619u; }
            while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
                size_t k;
                for (k = 0; k < n; k++) { h ^= buf[k]; h *= 16777619u; }
            }
            fclose(f);
        }
    }
    return got ? (h ? h : 1u) : 0u;
}

/* THE HASHER netmatch ASKS THROUGH, and the one place the mission directory is parked
   for it. netmatch cannot open a file, so it cannot answer "have I got this map, and is
   my copy the host's copy" without being handed a way to look; this is that way. Zero
   from mp_scen_hash means neither the .INI nor the .BIN is there, which is exactly the
   "I do not have that map" the joiner needs to be told in words instead of finding out
   on the first frame that reads a cell. */
static char g_mpMissionDir[1024];

static unsigned mp_map_hash_hook(const char* scenario, void* user)
{
    (void)user;
    return mp_scen_hash(g_mpMissionDir, scenario);
}

/* Installed once, from main, before any room can be opened or joined. Both ends use it:
   a joiner to answer the WELCOME's map, a host to keep the fingerprint it advertises and
   refuses against following the map it actually has selected. */
void mp_install_map_hasher(const char* missiondir)
{
    snprintf(g_mpMissionDir, sizeof g_mpMissionDir, "%s", missiondir ? missiondir : "");
    nm_set_map_hasher(mp_map_hash_hook, NULL);
}

/* THE SEED A RED ALERT ROOM HOSTED BY THIS PROCESS OFFERS, drawn once and then kept, so
   the setup the room keeps re-sending does not change under the people in it (a changed
   setup clears every ready light). Never zero, which on the wire means "none agreed". */
static unsigned ra_room_seed(void)
{
    static unsigned seed = 0;
    if (!seed) {
        const Uint64 pc = SDL_GetPerformanceCounter();
        seed = ((unsigned)pc ^ (unsigned)(pc >> 32) ^ SDL_GetTicks() * 2654435761u) & 0x7FFFFFFFu;
        if (!seed) seed = 1;
    }
    return seed;
}

/* Pack what the skirmish lobby answered into the wire's own setup, which is what a joiner
   adopts wholesale. The roster is people first and computers after, exactly as
   net_match_prepare builds it for the command line, so the two paths cannot disagree.
   IN THE RED ALERT MODULE the room says it plays Red Alert, each seat's house is its
   country, and Red Alert's own rules and the seed go with it. */
NmSetup* mp_build_setup(NmSetup* out, const SK_Lobby* lob, const MP_State* mp,
                               const char* missiondir, unsigned* scen_out)
{
    int i;
    memset(out, 0, sizeof *out);
    if (lob->map < 0 || lob->map >= (int)g_skirmish.size()) return NULL;
    snprintf(out->scenario, sizeof out->scenario, "%s",
             g_skirmish[lob->map].scen.c_str());
    out->credits = lob->credits;
    out->tiberium = lob->tiberium;
    out->crates = lob->crates;
    snprintf(out->name[0], sizeof out->name[0], "%s", nm_player_name());
    out->aitake = lob->aitake;
    out->shortgame = lob->shortgame;
    out->gun_game = !g_ra3dPreview && lob->gun_game;
    out->rally_laps = g_ra3dPreview ? 0 : lob->rally_laps;
    out->superweapons = lob->superweapons;
    out->bases = lob->bases;
    out->unit_count = lob->unit_count;
    out->build = lob->build;
    out->ai_difficulty = lob->ai_difficulty;
    if (g_ra3dPreview) {
        out->game = 1;
        out->shroud = lob->shroud ? 1 : 0;
        out->ctf = lob->ctf ? 1 : 0;
        out->ai_difficulty = lob->ai_difficulty < 0 ? 0 : lob->ai_difficulty > 3 ? 3 : lob->ai_difficulty;
        out->seed = lob->seed ? lob->seed : ra_room_seed();
    }
    out->speed = lob->speed;
    /* THE ROOM IS AS WIDE AS THE MAP HAS STARTS (no player count on the host
       tab), and every seat in it carries the mode the lobby screen last gave it. A fresh
       lobby says 0 (HUMAN) for every seat, which netmatch reads as "open until somebody
       sits down"; seats past the room are BLOCKED, not bots: they are not in the match
       and nobody waits on them. A map whose starts are not known opens all eight. */
    {
        int starts = (lob->map < (int)g_skirmishMaps.size()) ? g_skirmishMaps[lob->map].starts : 0;
        if (starts <= 0) starts = NM_MAX_SEATS;
        if (starts < 2) starts = 2;
        if (starts > NM_MAX_SEATS) starts = NM_MAX_SEATS;
        out->seats = starts;
    }
    (void)mp;
    out->humans = 0;
    for (i = 0; i < NM_MAX_SEATS; i++) {
        /* A Red Alert room carries the seat's COUNTRY (SK_Lobby.country) where Tiberian
           Dawn's carries the side. */
        out->house[i] = (unsigned char)(g_ra3dPreview
                                            ? ((lob->country[i] >= 0 && lob->country[i] <= 7) ? lob->country[i] : 1)
                                            : (lob->house[i] ? 1 : 0));
        out->colour[i] = (unsigned char)((lob->colour[i] < 0 || lob->colour[i] > 7)
                                             ? (i & 7) : lob->colour[i]);
        out->team[i] = (unsigned char)lob->team[i];
        out->ai_levels[i] = lob->ai_levels[i] <= 3 ? lob->ai_levels[i] : 1;
        out->start[i] = (unsigned char)((lob->start_wp[i] >= 0) ? lob->start_wp[i]
                                                                  : OPENCNC3D_START_RANDOM);
        /* A SKIRMISH ANSWER BECOMING A ROOM: this is the one place SET UP MATCH's screen
           (and the headless host's) hands over, and a hosted room starts EMPTY, so a
           skirmish's computers become open seats; a BLOCK carries. Without this every
           seat of the room is a computer and no joiner can sit. */
        out->mode[i] = (unsigned char)((i == 0) ? NM_SEAT_HUMAN
                                     : (i < out->seats
                                            ? (lob->mode[i] == NM_SEAT_BOT ? NM_SEAT_OPEN
                                                                            : lob->mode[i])
                                            : NM_SEAT_BLOCK));
        out->is_ai[i] = (unsigned char)(out->mode[i] == NM_SEAT_BOT ? 1 : 0);
        if (out->mode[i] == NM_SEAT_HUMAN || out->mode[i] == NM_SEAT_OPEN) out->humans++;
    }
    if (scen_out) *scen_out = mp_scen_hash(missiondir, out->scenario);
    return out;
}

void skirmish_apply(GameOpts* opt, const SK_Lobby* lob)
{
    opt->side = lob->side;
    opt->ai_count = lob->ai_count;
    opt->build = lob->build;
    opt->credits = lob->credits;
    opt->tiberium = lob->tiberium;
    opt->crates = lob->crates;
    opt->ai_takeover = lob->aitake;
    opt->short_game = lob->shortgame;
    opt->gun_game = lob->gun_game;
    /* A RALLY'S LAPS; a lobby in any other mode leaves the next match no Rally to ask for */
    opt->rally_laps = lob->rally_laps;
    opt->rally = lob->rally_laps > 0 ? 1 : 0;
    opt->superweapons = lob->superweapons;
    opt->bases = lob->bases;
    opt->unit_count = lob->unit_count;
    opt->ai_difficulty = (lob->ai_difficulty >= 0 && lob->ai_difficulty <= 3 ? lob->ai_difficulty : 1) + 1;
    for (int i = 0; i < 8; i++) opt->start_wp[i] = lob->start_wp[i];
    /* WHO EACH SEAT IS, carried the same way everything else on this screen is: by value,
       every entry, nothing inferred. The lobby's team is zero based and so is the field;
       only the PRINT adds one, because the roster prints teams from 1. */
    for (int i = 0; i < 8; i++) {
        opt->player_house[i] = lob->house[i] ? 1 : 0;
        opt->player_team[i] = lob->team[i];
        opt->ai_levels[i] = lob->ai_levels[i] <= 3 ? lob->ai_levels[i] : 1;
        opt->seat_mode[i] = lob->mode[i];
        /* The colour index the SQUARE on the screen was filled from, which is the same
           index the engine calls that colour. All eight are copied even when fewer seats
           are in play: the lobby keeps the eight a permutation of 0..7, and a reader
           checking that no two players share one has to see all eight to do it. */
        opt->player_colour[i] = lob->colour[i];
        snprintf(opt->player_name[i], sizeof opt->player_name[i], "%s", lob->name[i]);
    }
    printf("APP|lobby|side=%s|ai=%d|build=%d|credits=%d|bases=%d|tiberium=%d|crates=%d|"
           "super=%d|units=%d|start0=%d|laps=%d\n",
           lob->side ? "Nod" : "GDI", lob->ai_count, lob->build, lob->credits,
           lob->bases, lob->tiberium, lob->crates, lob->superweapons, lob->unit_count,
           lob->start_wp[0], lob->rally_laps);
    lobby_report_seats(lob);
    fflush(stdout);
}

/* ==== RED ALERT'S SKIRMISH ==================================================================
 *
 * Everything a Red Alert skirmish screen needs, and the one call that turns its answers into
 * a match. The screen itself is not here: it fills a RaSkirmish (start from
 * ra_skirmish_defaults), hands it to ra_skirmish_apply with the GameOpts the shell boots
 * from, and moves to APP_GAME. Nothing in Tiberian Dawn's lobby path changes.
 *
 * THE MAP LIST is ra3d/skirmish-maps.txt, written beside a picture of every map in
 * ra3d/previews/ by tools/ra3d/bake-ra-map-previews.py: the disc's 24 multiplayer maps with
 * their names, theaters, playable rectangles and start positions. Without the list the
 * mission folder's own SCMnnEA.INI files are read for the same facts and the pictures are
 * simply absent.
 *
 * THE SEATS ARE COUNTRIES. Red Alert's engine seats a country (HousesType) and takes its
 * side from it; its colours are PlayerColorType, eight of them; its tech level runs 1 to 10.
 * -------------------------------------------------------------------------------------------- */
const char* const RA_SK_COUNTRY[RA_SK_COUNTRIES] = {
    "Spain", "Greece", "USSR", "England", "Ukraine", "Germany", "France", "Turkey" };
/* 1 when the country plays the Soviet side. */
int ra_sk_country_soviet(int country) { return country == 2 || country == 4; }
/* Red Alert's eight player colours by their row of the disc's PALETTE.CPS remaps, the number
   every Red Alert lobby gives a colour, named for what the row shows and given as the RGB the
   radar paints that house in (game/cnc_eyes.cpp RA_RADAR_BAR). The engine library numbers
   grey and blue the other way round, and the renderer turns the row into the library's number
   as it seats the match (ra_library_colour in game/ra_infantry_colour.h). Each country's own
   1996 colour is the row with its number: Spain gold, Greece light blue, the USSR red,
   England green, Ukraine orange, Germany grey, France blue, Turkey brown. */
const char* const RA_SK_COLOUR[RA_SK_COLOURS] = {
    "Gold", "Light blue", "Red", "Green", "Orange", "Grey", "Blue", "Brown" };
static const unsigned char RA_SK_COLOUR_RGB[RA_SK_COLOURS][3] = {
    {144, 136, 76}, {104, 116, 160}, {176, 0, 0}, {120, 152, 100},
    {212, 120, 16}, {148, 124, 112}, {64, 132, 116}, {152, 76, 56} };

std::vector<RaSkMap> g_raSkMaps;


/* The facts of one map from its INI, for when there is no baked list. */
static void ra_sk_ini_facts(const char* dir, RaSkMap* m)
{
    char path[512];
    snprintf(path, sizeof path, "%s%s.INI", dir, m->scen.c_str());
    FILE* f = fopen(path, "rb");
    if (!f) return;
    int way[8];
    for (int i = 0; i < 8; i++) way[i] = -1;
    enum { S_NONE, S_BASIC, S_MAP, S_WAY } sec = S_NONE;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        char* trimmed = line;
        while (*trimmed == ' ' || *trimmed == '\t') ++trimmed;
        if (trimmed != line) memmove(line, trimmed, strlen(trimmed) + 1);
        if (line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            sec = !strncasecmp(line, "[Basic]", 7) ? S_BASIC : !strncasecmp(line, "[Map]", 5) ? S_MAP
                : !strncasecmp(line, "[Waypoints]", 11) ? S_WAY : S_NONE;
            continue;
        }
        const char* eq = strchr(line, '=');
        if (!eq) continue;
        if (sec == S_BASIC && ini_value(line, "Name")) m->name = ini_value(line, "Name");
        else if (sec == S_MAP && ini_value(line, "Theater")) m->theater = ini_value(line, "Theater");
        else if (sec == S_MAP && ini_value(line, "X")) m->x = atoi(ini_value(line, "X"));
        else if (sec == S_MAP && ini_value(line, "Y")) m->y = atoi(ini_value(line, "Y"));
        else if (sec == S_MAP && ini_value(line, "Width")) m->w = atoi(ini_value(line, "Width"));
        else if (sec == S_MAP && ini_value(line, "Height")) m->h = atoi(ini_value(line, "Height"));
        else if (sec == S_WAY && line[0] >= '0' && line[0] <= '9') {
            const int k = atoi(line);
            if (k >= 0 && k < 8) way[k] = atoi(eq + 1);
        }
    }
    fclose(f);
    /* The engine collects the waypoints that are set, in order, and start k is the k-th of
       them; Red Alert's starts are waypoints 0 to 7. */
    for (int i = 0; i < 8; i++)
        if (way[i] >= 0) m->start_cell.push_back(way[i]);
    m->starts = (int)m->start_cell.size();
}

/* Fill g_raSkMaps; answers how many maps it holds. `module` is the module folder, "ra3d/". */
int ra_skirmish_maps(const char* module)
{
    g_raSkMaps.clear();
    char path[512];
    snprintf(path, sizeof path, "%sskirmish-maps.txt", module);
    FILE* f = fopen(path, "rb");
    const int listed = f != NULL;
    if (f) {
        char line[1024];
        while (fgets(line, sizeof line, f)) {
            char* nl = strpbrk(line, "\r\n");
            if (nl) *nl = 0;
            if (!line[0] || line[0] == '#') continue;
            char* field[8];
            int n = 0;
            char* p = line;
            while (n < 8) {
                field[n++] = p;
                char* bar = strchr(p, '|');
                if (!bar) break;
                *bar = 0;
                p = bar + 1;
            }
            if (n < 7) continue;
            RaSkMap m;
            m.scen = field[0];
            m.name = field[1];
            m.theater = field[2];
            m.x = m.y = m.w = m.h = 0;
            sscanf(field[3], "%d,%d,%d,%d", &m.x, &m.y, &m.w, &m.h);
            m.starts = atoi(field[4]);
            m.preview = std::string(module) + field[5];
            for (char* c = field[6]; *c;) {
                int cx = 0, cy = 0;
                if (sscanf(c, "%d,%d", &cx, &cy) == 2) m.start_cell.push_back(cy * 128 + cx);
                char* semi = strchr(c, ';');
                if (!semi) break;
                c = semi + 1;
            }
            g_raSkMaps.push_back(m);
        }
        fclose(f);
    } else {
        char dir[512];
        snprintf(dir, sizeof dir, "%smissions/", module);
        for (int n = 1; n <= 24; n++) {
            RaSkMap m;
            char code[16];
            snprintf(code, sizeof code, "SCM%02dEA", n);
            m.scen = code;
            m.x = m.y = m.w = m.h = m.starts = 0;
            ra_sk_ini_facts(dir, &m);
            if (m.starts >= 2) g_raSkMaps.push_back(m);
        }
    }
    const std::string userdir = std::string(module) + "missions/user_maps/";
    for (const std::string& code : usermap_codes(userdir.c_str())) {
        const std::string ini = userdir + code + ".INI";
        if (!usermap_is_multi(ini.c_str())) continue;
        RaSkMap m;
        m.scen = code; m.x = m.y = m.w = m.h = m.starts = 0; m.user = true;
        m.pic = userdir + code + ".preview.ppm";
        ra_sk_ini_facts(userdir.c_str(), &m);
        if (m.starts >= 2) g_raSkMaps.push_back(m);
    }
    for (size_t i = 0; i < g_raSkMaps.size(); i++) {
        const RaSkMap& m = g_raSkMaps[i];
        printf("APP|raskirmish|map|%s|%s|%s|%dx%d|%d starts|preview=%s\n", m.scen.c_str(),
               m.name.c_str(), m.theater.c_str(), m.w, m.h, m.starts,
               m.preview.empty() ? "-" : m.preview.c_str());
    }
    printf("APP|raskirmish|%d maps|%s\n", (int)g_raSkMaps.size(),
           listed ? "listed" : "read from the INIs");
    fflush(stdout);
    return (int)g_raSkMaps.size();
}

/* The lobby's copy of where a map's starts are: the playable rectangle's corner and each
   start's cell, in engine order, so its preview can number them and colour each by the
   seat holding it. Both of Red Alert's lobbies (skirmish and network) fill their map list
   through this. */
void ra_sk_map_starts(SK_Map* r, const RaSkMap& m)
{
    r->x = (short)m.x;
    r->y = (short)m.y;
    const size_t n = m.start_cell.size() < 8 ? m.start_cell.size() : 8;
    for (size_t k = 0; k < n; k++) {
        r->start_x[k] = (short)(m.start_cell[k] % 128);
        r->start_y[k] = (short)(m.start_cell[k] / 128);
    }
    r->start_cells = (unsigned char)n;
    if (m.user && !m.pic.empty()) r->pic = usermap_picture(m.pic, &r->pic_w, &r->pic_h);
}

/* A one-against-one on the first map: the person plays Greece, the computer the USSR, each
   in its country's own colour, with 10000 credits, tech level 10, ore growing, bases on, no
   crates and superweapons on. A screen that adds seats finds the next countries already
   filled in, for all eight, each in its own colour. */
void ra_skirmish_defaults(RaSkirmish* s)
{
    static const int country[8] = { 1, 2, 3, 4, 5, 6, 7, 0 };
    memset(s, 0, sizeof *s);
    s->map = 0;
    s->players = 2;
    for (int i = 0; i < 8; i++) {
        s->seat[i].country = country[i];
        s->seat[i].colour = country[i];
        s->seat[i].team = i;
        s->seat[i].ai = i > 0;
        s->seat[i].mode = i > 0 ? NM_SEAT_BOT : NM_SEAT_HUMAN;
        s->seat[i].level = 1;
        s->seat[i].start = i;
    }
    s->credits = 10000;
    s->tech = 10;
    s->ore = 1;
    s->bases = 1;
    s->superweapons = 1;
    s->ai_difficulty = 1;
}

/* THE RED ALERT ENGINE AND ITS FOLDERS, for a match on map `scen`: the brain, the data,
   the mission folder and the map's own 3D scene when the module carries one (otherwise
   the placeholder the Classic picture runs on, the rule a campaign mission follows). The
   skirmish and the network room both start through this. */
void ra_engine_opts(GameOpts* opt, const char* scen)
{
    static char sbuf[16], pack[48];
    snprintf(sbuf, sizeof sbuf, "%s", scen ? scen : "");
    snprintf(pack, sizeof pack, "ra3d/3d/%s.pack", sbuf);
    FILE* pf = fopen(pack, "rb");
    if (pf) fclose(pf);
    else snprintf(pack, sizeof pack, "ra3d/SCG01EA.pack");
    opt->ra3d = 1;
    opt->dylib = ra_brain_path();
    opt->content = "ra3d/data";
    opt->dir = !strncmp(sbuf, "IMP", 3) ? "ra3d/missions/user_maps/" : "ra3d/missions/";
    opt->dosdata = "ra3d/audio";
    opt->reskin = 0;
    opt->scen = sbuf;
    opt->pack = pack;
}

/* Turn a filled RaSkirmish into the match the shell boots: the Red Alert engine, its folders,
   the map and its 3D scene, and every option. Answers 0, and changes nothing, when the
   choices cannot start a match (no such map, fewer than two seats, more seats than the map
   has starts, a country or colour out of range, two seats in one colour). */
int ra_skirmish_apply(GameOpts* opt, const RaSkirmish* s)
{
    if (s->map < 0 || s->map >= (int)g_raSkMaps.size()) return 0;
    const RaSkMap& m = g_raSkMaps[s->map];
    if (s->players < 2 || s->players > 8 || s->players > m.starts) return 0;
    unsigned used = 0;
    for (int i = 0; i < s->players; i++) {
        const RaSkSeat& p = s->seat[i];
        if (p.country < 0 || p.country >= RA_SK_COUNTRIES) return 0;
        if (p.colour < 0 || p.colour >= RA_SK_COLOURS || (used & (1u << p.colour))) return 0;
        if (p.start >= m.starts) return 0;
        used |= 1u << p.colour;
    }
    ra_engine_opts(opt, m.scen.c_str());
    const char* scen = opt->scen;
    const char* pack = opt->pack;
    opt->skirmish = 1;
    opt->side = ra_sk_country_soviet(s->seat[0].country);
    opt->ai_count = 0;
    for (int i = 0; i < s->players; i++) if (s->seat[i].mode == NM_SEAT_BOT) opt->ai_count++;
    opt->build = s->tech < 1 ? 1 : s->tech > 10 ? 10 : s->tech;
    opt->credits = s->credits;
    opt->tiberium = s->ore;
    opt->crates = s->crates ? 1 : 0;
    opt->bases = s->bases ? 1 : 0;
    opt->shroud_regrow = s->shroud_regrow ? 1 : 0;
    opt->short_game = s->short_game ? 1 : 0;
    opt->superweapons = s->superweapons ? 1 : 0;
    opt->unit_count = s->units;
    opt->ai_takeover = 0;
    opt->seed = s->seed;
    opt->ctf = s->ctf ? 1 : 0;
    opt->ai_difficulty = (s->ai_difficulty < 0 ? 0 : s->ai_difficulty > 3 ? 3 : s->ai_difficulty) + 1;
    for (int i = 0; i < 8; i++) {
        const RaSkSeat& p = s->seat[i];
        const int in = i < s->players;
        opt->player_house[i] = p.country;
        opt->player_team[i] = p.team;
        opt->ai_levels[i] = (unsigned char)(p.level >= 0 && p.level <= 3 ? p.level : 1);
        opt->player_colour[i] = p.colour;
        /* Seat by seat, so the engine roster is exactly these seats: the person, the
           computers, and every seat past them blocked. */
        opt->seat_mode[i] = !in ? NM_SEAT_BLOCK : p.mode;
        opt->start_wp[i] = p.start >= 0 ? p.start : OPENCNC3D_START_UNPICKED;
        snprintf(opt->player_name[i], sizeof opt->player_name[i], "%s", in ? p.name : "");
    }
    int active_players = 0;
    for (int i = 0; i < s->players; i++)
        if (opt->seat_mode[i] == NM_SEAT_HUMAN || opt->seat_mode[i] == NM_SEAT_BOT) active_players++;
    printf("APP|raskirmish|start|%s|players=%d|tech=%d|credits=%d|ore=%d|crates=%d|bases=%d|"
           "shroud=%d|short=%d|super=%d|units=%d|seed=%d|scene=%s|ctf=%d|difficulty=%d\n",
           scen, active_players, opt->build, s->credits, opt->tiberium, opt->crates, opt->bases,
           opt->shroud_regrow, opt->short_game, opt->superweapons, s->units, s->seed, pack,
           opt->ctf, opt->ai_difficulty - 1);
    for (int i = 0; i < s->players; i++) {
        if (opt->seat_mode[i] != NM_SEAT_HUMAN && opt->seat_mode[i] != NM_SEAT_BOT) continue;
        printf("APP|raskirmish|seat=%d|%s|country=%s|colour=%s (%d,%d,%d)|team=%d|start=%d\n",
               i, opt->seat_mode[i] == NM_SEAT_BOT ? "computer" : "person",
               RA_SK_COUNTRY[s->seat[i].country], RA_SK_COLOUR[s->seat[i].colour],
               RA_SK_COLOUR_RGB[s->seat[i].colour][0], RA_SK_COLOUR_RGB[s->seat[i].colour][1],
               RA_SK_COLOUR_RGB[s->seat[i].colour][2], s->seat[i].team + 1, s->seat[i].start);
    }
    fflush(stdout);
    return 1;
}

/* --raskirmish SCMnnEA: the Red Alert module starts that map's skirmish straight from the
   shell, from ra_skirmish_defaults and what the command line said (--ai N, --side soviet,
   --seed N, --credits N, --build N, --notiberium, --crates, --shroudregrow). It is the path a
   skirmish screen takes, driven headless. */
char g_raSkirmishScen[12];
int g_raSkirmishRan = 0;
/* --rarounds N: play the --raskirmish match N times in a row (one by default), each through
   the debrief, which is how its session table is driven. */
int g_raSkirmishRounds = 1;

/* ==== RED ALERT'S NETWORK ROOM ==============================================================
 *
 * The room is Tiberian Dawn's machinery (netmatch's lobby, the headless --mphost / --mpjoin
 * doors, the LAN browser, the relay), and these are what differ in the Red Alert module:
 * the map list, the folder the map fingerprint is read from, the brain whose order wire is
 * advertised, the opening match, and the start. The room's setup (mp_build_setup) says it
 * plays Red Alert, carries each seat's country, Red Alert's rules and the seed;
 * mp_lobby_from_match reads them back. A screen for the room fills an SK_Lobby the same
 * way the skirmish screen does: country[] holds each seat's country (house[] its side),
 * colour[] the eight colours, and shroud, ctf, ai_difficulty and seed the rest.
 * -------------------------------------------------------------------------------------------- */

/* The room's maps: g_skirmish and g_skirmishMaps filled with Red Alert's 24, so every
   function the room calls reads them. */
void ra_lobby_scan(void)
{
    ra_skirmish_maps("ra3d/");
    g_skirmish.clear();
    g_skirmishMaps.clear();
    for (size_t i = 0; i < g_raSkMaps.size(); i++) {
        const RaSkMap& m = g_raSkMaps[i];
        SpecOp so;
        GameOpts tmp;
        memset(&tmp, 0, sizeof tmp);
        ra_engine_opts(&tmp, m.scen.c_str());
        so.scen = m.scen;
        so.pack = tmp.pack;
        so.name = m.name;
        so.theater = m.theater;
        so.w = m.w;
        so.h = m.h;
        so.starts = m.starts;
        g_skirmish.push_back(so);
    }
    g_skirmishUserFrom = g_skirmish.size();
    for (size_t i = 0; i < g_raSkMaps.size(); ++i)
        if (g_raSkMaps[i].user) { g_skirmishUserFrom = i; break; }
    for (size_t i = 0; i < g_skirmish.size(); i++) {
        SK_Map r;
        memset(&r, 0, sizeof r);
        r.user = g_raSkMaps[i].user ? 1 : 0;
        r.scen = g_skirmish[i].scen.c_str();
        r.name = g_skirmish[i].name.c_str();
        r.theater = g_skirmish[i].theater.c_str();
        r.w = (short)g_skirmish[i].w;
        r.h = (short)g_skirmish[i].h;
        r.starts = (short)g_skirmish[i].starts;
        ra_sk_map_starts(&r, g_raSkMaps[i]);
        g_skirmishMaps.push_back(r);
    }
}

/* The room's map list for this module. */
void lobby_scan(const char* dir)
{
    if (g_ra3dPreview) ra_lobby_scan();
    else skirmish_scan(dir);
}

/* Where this module's mission files are, for the map's fingerprint. */
const char* lobby_mission_dir(const char* dir)
{
    return g_ra3dPreview ? "ra3d/missions/" : dir;
}

/* The brain whose order wire this module's rooms advertise and are judged by. */
const char* lobby_brain(const char* dylib)
{
    return g_ra3dPreview ? ra_brain_path() : dylib;
}

/* A RED ALERT ROOM'S OPENING MATCH, over what the lobby module's own defaults made: every
   seat a country in that country's colour (the host Greece, or the USSR with `o->side`),
   tech level 10, and the rules. With `o` the command line's rules are taken (a headless
   room); without it Red Alert's: 10000 credits, ore growing, bases on, superweapons on,
   normal computers. */
void ra_lobby_defaults(SK_Lobby* lob, const GameOpts* o)
{
    static const int allied[8] = { 1, 2, 3, 4, 5, 6, 7, 0 };
    static const int soviet[8] = { 2, 3, 5, 6, 7, 0, 1, 4 };
    const int* c = (o && o->side) ? soviet : allied;
    for (int i = 0; i < 8; i++) {
        lob->country[i] = c[i];
        lob->ai_levels[i] = o && o->ai_levels[i] <= 3 ? o->ai_levels[i] : 1;
        lob->house[i] = ra_sk_country_soviet(c[i]);
        lob->colour[i] = c[i];
    }
    lob->side = ra_sk_country_soviet(c[0]);
    lob->build = (o && o->build > 1) ? (o->build > 10 ? 10 : o->build) : 10;
    lob->credits = o ? o->credits : 10000;
    lob->tiberium = o ? o->tiberium : 1;
    lob->crates = o ? (o->crates ? 1 : 0) : 0;
    lob->bases = o ? (o->bases ? 1 : 0) : 1;
    lob->superweapons = o ? (o->superweapons ? 1 : 0) : 1;
    lob->unit_count = o ? o->unit_count : 0;
    lob->aitake = o ? (o->ai_takeover ? 1 : 0) : 0;
    lob->shortgame = o ? (o->short_game ? 1 : 0) : 0;
    lob->shroud = o ? (o->shroud_regrow ? 1 : 0) : 0;
    lob->ctf = o ? (o->ctf ? 1 : 0) : 0;
    lob->ai_difficulty = (o && o->ai_difficulty > 0) ? o->ai_difficulty - 1 : 1;
    lob->seed = (o && o->seed > 0) ? (unsigned)o->seed : 0u;
}

/* THE ROOM'S MATCH STARTED IN THE RED ALERT ENGINE: its folders and the map's scene, then
   every field the room agreed, with the houses as countries. */
void ra_lobby_apply(GameOpts* opt, const SK_Lobby* lob)
{
    if (lob->map >= 0 && lob->map < (int)g_skirmish.size())
        ra_engine_opts(opt, g_skirmish[lob->map].scen.c_str());
    skirmish_apply(opt, lob);
    for (int i = 0; i < 8; i++)
        opt->player_house[i] = (lob->country[i] >= 0 && lob->country[i] < RA_SK_COUNTRIES) ? lob->country[i] : 1;
    opt->side = ra_sk_country_soviet(opt->player_house[0]);
    opt->shroud_regrow = lob->shroud ? 1 : 0;
    opt->ctf = lob->ctf ? 1 : 0;
    opt->ai_difficulty = (lob->ai_difficulty < 0 ? 0 : lob->ai_difficulty > 3 ? 3 : lob->ai_difficulty) + 1;
    opt->seed = (int)lob->seed;
    printf("APP|raroom|start|%s|tech=%d|credits=%d|ore=%d|crates=%d|shroud=%d|ctf=%d|"
           "difficulty=%d|seed=%u|scene=%s\n", opt->scen ? opt->scen : "-", opt->build,
           opt->credits, opt->tiberium, opt->crates, opt->shroud_regrow, opt->ctf,
           opt->ai_difficulty - 1, lob->seed, opt->pack ? opt->pack : "-");
    for (int i = 0; i < 8; i++)
        if (lob->mode[i] != NM_SEAT_BLOCK && lob->mode[i] != NM_SEAT_OPEN)
            printf("APP|raroom|seat=%d|%s|country=%s|colour=%s\n", i,
                   lob->mode[i] == NM_SEAT_BOT ? "computer" : "person",
                   RA_SK_COUNTRY[opt->player_house[i]],
                   RA_SK_COLOUR[(lob->colour[i] >= 0 && lob->colour[i] < 8) ? lob->colour[i] : 0]);
    fflush(stdout);
}

}  // namespace oc3d
