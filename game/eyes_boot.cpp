/* eyes_boot.cpp -- starting the engine and a skirmish.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"
#include "brain_path.h"

void png_chunk(std::vector<unsigned char>& out, const char* tag,
                      const unsigned char* data, size_t len)
{
    put_be32(out, (uint32_t)len);
    size_t crcstart = out.size();
    out.insert(out.end(), tag, tag + 4);
    if (len) out.insert(out.end(), data, data + len);
    uint32_t crc = (uint32_t)crc32(0L, &out[crcstart], (uInt)(out.size() - crcstart));
    put_be32(out, crc);
}

bool write_png(const char* path, int w, int h, const unsigned char* rgb)
{
    std::vector<unsigned char> raw;
    raw.reserve((size_t)h * (1 + (size_t)w * 3));
    for (int y = 0; y < h; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), rgb + (size_t)y * w * 3, rgb + (size_t)(y + 1) * w * 3);
    }
    uLongf clen = compressBound((uLong)raw.size());
    std::vector<unsigned char> comp(clen);
    if (compress2(&comp[0], &clen, &raw[0], (uLong)raw.size(), 6) != Z_OK)
        return false;
    comp.resize(clen);

    std::vector<unsigned char> out;
    const unsigned char sig[8] = {137, 'P', 'N', 'G', '\r', '\n', 26, '\n'};
    out.insert(out.end(), sig, sig + 8);
    unsigned char ihdr[13];
    ihdr[0] = (unsigned char)(w >> 24); ihdr[1] = (unsigned char)(w >> 16);
    ihdr[2] = (unsigned char)(w >> 8);  ihdr[3] = (unsigned char)w;
    ihdr[4] = (unsigned char)(h >> 24); ihdr[5] = (unsigned char)(h >> 16);
    ihdr[6] = (unsigned char)(h >> 8);  ihdr[7] = (unsigned char)h;
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    png_chunk(out, "IHDR", ihdr, 13);
    png_chunk(out, "IDAT", &comp[0], comp.size());
    png_chunk(out, "IEND", NULL, 0);

    FILE* f = fopen(path, "wb");
    if (!f) return false;
    size_t wrote = fwrite(&out[0], 1, out.size(), f);
    fclose(f);
    return wrote == out.size();
}

bool grab_and_write(const char* path, int w, int h)
{
    std::vector<unsigned char> pix((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, &pix[0]);
    std::vector<unsigned char> flip((size_t)w * h * 3);
    for (int y = 0; y < h; y++)
        memcpy(&flip[(size_t)y * w * 3], &pix[(size_t)(h - 1 - y) * w * 3], (size_t)w * 3);
    return write_png(path, w, h, &flip[0]);
}

/* WHERE THE BRAIN IS. Moved wholesale into game/brain_path.h, because the
   lobby had grown a SECOND, worse copy of this search and the disagreement between the
   two stopped a Windows player joining a Mac host. OPENCNC3D_BRAIN_LIB and find_brain's body
   both live there now; the header carries the account. */
const char* find_brain(const char* explicitPath)
{
    return opencnc3d_find_brain(explicitPath);
}

/* A country from a name (any case, "ussr", "greece" ...) or from its number; -1 if neither. */
int ra_country_from_name(const char* name)
{
    if (!name || !*name) return -1;
    if (name[0] >= '0' && name[0] <= '9') {
        const int n = atoi(name);
        return (n >= 0 && n < RA_HOUSE_COUNTRIES) ? n : -1;
    }
    for (int c = 0; c < RA_HOUSE_COUNTRIES; c++)
        if (!strcasecmp(name, RA_COUNTRY_NAME[c])) return c;
    return -1;
}

bool arm_skirmish(const GameOpts* o)
{
    if (!BrainSetMP || !BrainSetAIDifficulties || !BrainAIPolicy || !BrainAIStateHash) {
        fprintf(stderr, "skirmish: this brain lacks multiplayer or fair AI policy exports; "
                        "update both game libraries before starting Skirmish.\n");
        return false;
    }

    /* WHICH SEATS PLAY. A match from the lobby says so seat by seat (GameOpts::seat_mode):
       an Empty or Blocked seat is not handed to the engine, a BOT seat is a computer wherever
       it sits, and everything else is a person. rows[] maps the engine's roster row back
       to the WIRE seat, because the lockstep names seats and the engine names rows, and
       the two stop agreeing the moment a seat is skipped. With no modes said -- a
       skirmish, or the command line's own handshake -- the roster is the prefix it always
       was: humans first, computers after, row k is seat k. */
    const bool net = nm_active() != 0;
    int rows[8];
    int players = 0, humans = 0;
    bool modes = false;
    /* A SKIRMISH FROM THE LOBBY SAYS ITS SEATS TOO (the AI Players gauge is
       gone and a seat can be BLOCKed in the middle), so the modes count in every kind of
       game; only the command line's own --ai, which never writes seat_mode, is the
       prefix rule. */
    for (int i = 0; i < 8; i++) if (o->seat_mode[i]) modes = true;
    if (modes) {
        /* nm_seats() is the last MATCH's setup and is stale or zero outside one; a
           skirmish walks all eight, and the app writes BLOCK past the roster. */
        const int seats = net ? (nm_seats() > 8 ? 8 : nm_seats()) : 8;
        for (int i = 0; i < seats; i++) {
            if (o->seat_mode[i] == NM_SEAT_BLOCK || o->seat_mode[i] == NM_SEAT_OPEN) continue;
            rows[players++] = i;
            if (o->seat_mode[i] != NM_SEAT_BOT) humans++;
        }
    } else {
        humans = net ? nm_humans() : 1;
        const int ai = net ? ((o->ai_count < 0) ? 0 : (o->ai_count > 6 ? 6 : o->ai_count))
                           : ((o->ai_count < 1) ? 1 : (o->ai_count > 7 ? 7 : o->ai_count));
        players = ai + humans;
        for (int i = 0; i < players; i++) rows[i] = i;
    }
    if (players < 2) {
        fprintf(stderr, "skirmish: the seat table leaves %d player(s); a match needs two\n", players);
        return false;
    }
    const NmSetup* agreed = net ? nm_setup() : nullptr;
    /* GUN GAME COMES TWO WAYS: a LAN room that agreed to it, or a local skirmish that
       asked for it (g_gunLocal, which game_boot settles from the match options). Either
       may seat computer players, which the engine plays itself. A relayed room never
       plays it, and Red Alert never does. */
    const bool localGun = !net && g_gunLocal;
    const bool gun = !rly_will_race(o, false) && ((agreed && agreed->gun_game) || localGun);
    if (gun && (o->ra3d || (net && nm_is_relayed()) ||
                !BrainSetGunGame || !BrainGunOffer || !BrainGunChoose || !BrainGunChrono || !BrainGunHash
                || !BrainGunStanding || !BrainGunDodge)) {
        fprintf(stderr, "Gun Game requires an updated Tiberian Dawn brain and a LAN room that is not relayed.\n");
        return false;
    }
    g_matchRows = players > 8 ? 8 : players;

    CNCMultiplayerOptionsStruct opts;
    memset(&opts, 0, sizeof(opts));
    opts.MPlayerCount = players;
    opts.MPlayerBases = o->bases ? 1 : 0;
    opts.MPlayerCredits = o->credits;
    opts.MPlayerTiberium = gun ? 0 : o->tiberium;
    opts.MPlayerGoodies = o->crates ? 1 : 0;
    opts.MPlayerGhosts = 1;
    opts.MPlayerSolo = 1;
    opts.MPlayerUnitCount = o->unit_count;
    opts.EnableSuperweapons = o->superweapons ? true : false;
    opts.ModernBalance = false;
    /* Red Alert's "Shroud Regrows": ground nobody is watching goes back under the shroud. */
    opts.MPlayerShadowRegrow = o->shroud_regrow ? true : false;
    /* Red Alert's capture the flag. Nothing turns it on for Tiberian Dawn. */
    opts.CaptureTheFlag = o->ctf ? true : false;
    /* The early win rule ends a match when a house has no building and no MCV left.
       It is only safe with bases ON: with bases off nobody ever has either, so every
       house is declared dead about a second into the match. */
    opts.DestroyStructures = o->bases ? true : false;
    /* A RALLY IS NEVER DECIDED BY IT: no house in a race has a building or an MCV, so the
       rule would end the race a second after it started. The race names its own winner
       (rally_mod.h). */
    if (rly_will_race(o, false)) opts.DestroyStructures = false;
    /* SHORT GAME: the lobby's box, straight through to the engine's own defeat test. */
    opts.ShortGame = o->short_game ? true : false;
    if (gun) {
        opts.MPlayerBases = opts.MPlayerCredits = opts.MPlayerTiberium = 0;
        opts.MPlayerGoodies = opts.MPlayerGhosts = opts.MPlayerUnitCount = 0;
        opts.EnableSuperweapons = opts.CaptureTheFlag = opts.DestroyStructures = opts.ShortGame = false;
    }

    /* THE ROSTER IS HEAP, NOT STACK, AND THE REASON IS ITS SIZE RATHER THAN ITS LIFETIME.
       CNCPlayerInfoStruct carries ActionWithSelected[MAX_EXPORT_CELLS], one byte a cell,
       so the struct is 16,886 bytes and eight of them are 135,088: a 132 KB stack frame
       for a roster of at most eight names. That is survivable at the export ABI's current
       128-cell stride and stops being survivable the moment that stride follows the map:
       at 256 the array is about 520 KB, and at 1024 it is 8.39 MB against a default 8 MB
       main thread stack, which is not a truncation but a smashed stack in a function that
       reads as harmless. Heap now, so the widening is a constant and not an incident. */
    std::vector<CNCPlayerInfoStruct> roster(8);
    CNCPlayerInfoStruct* const list = roster.data();
    memset(list, 0, sizeof(CNCPlayerInfoStruct) * roster.size());
    for (int k = 0; k < players; k++) {
        const int i = rows[k];                       /* the WIRE seat this row plays */
        CNCPlayerInfoStruct& p = list[k];
        const bool human = modes ? (o->seat_mode[i] != NM_SEAT_BOT) : (i < humans);
        /* Tiberian Dawn's side is 0 or 1; Red Alert's engine takes the seat's country. */
        const int house = o->ra3d
            ? ((o->player_house[i] >= 0 && o->player_house[i] < RA_HOUSE_COUNTRIES)
                   ? o->player_house[i] : RA_HOUSE_GREECE)
            : (o->player_house[i] ? 1 : 0);
        const int team = gun ? i : o->player_team[i];
        /* THE NAME THE PLAYER TYPED: the engine copies it into MPlayerNames[] and onto
           the house, which is what the MAP button's player list reads, and what the
           1995 defeat line prints. Empty keeps the old wording. */
        if (o->player_name[i][0])
            snprintf(p.Name, sizeof p.Name, "%s", o->player_name[i]);
        else
            snprintf(p.Name, sizeof p.Name, "%s", human ? "PLAYER" : "COMPUTER");
        /* THE LOBBY'S OWN FACTION FOR THIS SEAT (26 Aug 2026, the project owner's request). It used to
           be "the opposite side, for every computer, always", and the reason given was
           that the cartridge carries two house texture sets and no more.
           THE ART CONSTRAINT IS UNCHANGED and it is now the player's to accept: two seats
           on the same side field two identical looking armies, because obj_side picks the
           texture set and house_colour picks GDI gold or Nod red off the same field. The
           roster's colours name players in the LOBBY and nowhere else, which is what its
           footer row says. What has changed is that the lobby asks instead of deciding.
           HOUSE_GOOD is 0 and HOUSE_BAD is 1 (defines.h:661-662). */
        p.House = (unsigned char)house;
        /* THE LOBBY'S OWN COLOUR FOR THIS SEAT (26 Aug 2026, the project owner's request: "make sure
           theres a colorpicker for each player as well"). It used to be the SEAT INDEX,
           which was only ever right by accident: the lobby's swatch table was a different
           set of colours in a different order from the engine's, so seat 1 was drawn RED
           on the screen and played BLUE-GREY in the match. That is tolerable while nobody
           can choose; it is indefensible the moment they can. Both sides now speak
           PlayerColorType (defines.h:705-720) and the number means one thing.
           IT MUST BE DISTINCT PER SEAT, and the lobby guarantees that by construction --
           its eight entries are a permutation of 0..7 at every moment -- because
           GlyphX_Assign_Houses keeps a color_used[] table (dllinterface.cpp:987) and two
           houses claiming one slot is not a state the engine expects. Clamped rather than
           trusted anyway: a caller that never set the field would otherwise hand every
           seat colour 0. */
        {
            int colour = o->player_colour[i];
            if (colour < 0 || colour > 7)
                colour = i & 7;
            /* EXCEPT IN RED ALERT, where the lobby's number is a PALETTE.CPS row and the
               library's enum swaps grey and blue (ra_library_colour). Handed over unturned,
               the grey square played blue and the blue square played grey. Turning a
               permutation by a swap keeps it a permutation. */
            if (o->ra3d)
                colour = ra_library_colour(colour);
            p.ColorIndex = (unsigned char)colour;
        }
        p.GlyphxPlayerID = (unsigned long long)i;   /* the human is 0, see the header above */
        /* IN A MATCH THE LOCAL HUMAN IS STILL ID 0, WHICHEVER SEAT IT SITS IN, and that is
           what lets this renderer's 62 "player 0" call sites stay as they are. The id is a
           per machine lookup key from the host to the engine and nothing in the simulation
           reads it: the order wire names the HOUSE, stamped by the drain from the context
           the id resolved to. So the host gives seat 0 the id 0 and seat 1 the id 1, the
           joiner gives seat 1 the id 0 and seat 0 the id 1, and the roster ORDER, which is
           what the simulation does read, is identical on both. G138 advances its two
           instances under two different contexts to prove the simulation does not care. */
        /* EVERY SEAT NEEDS ITS OWN ID, and with eight of them the old expression stopped
           giving them one: it handed 1 to EVERY non-local human, so in a four player
           match three seats shared an id and Set_Player_Context resolved all three to
           whichever house the engine found first. Local seat 0, everybody else i + 1,
           which is unique on this machine and is all the id has to be. */
        if (net) p.GlyphxPlayerID = (i == nm_seat()) ? 0ULL : (unsigned long long)(i + 1);
        /* AND THE SAME PAIR, KEPT, so every later reader asks by the id this row was
           given rather than by its position. See g_matchId. */
        if (k < 8) { g_matchId[k] = p.GlyphxPlayerID;
                     g_matchFaction[k] = o->ra3d ? ra_country_soviet(house) : house;
                     g_matchHouse[k] = house; }
        /* AND THE SAME PAIR AGAIN, for the seat and the person: see g_matchSeat. */
        if (k < 8) { g_matchSeat[k] = i; g_matchHuman[k] = human ? 1 : 0; }
        /* A GUN GAME'S SEAT NAMES, which the HUD falls back on where the room names no
           one (a computer's seat), and for a local game its colours and the human's seat
           too, which a LAN match takes from the room. The human is the seat with id 0. */
        if (gun && i < 8) {
            snprintf(g_gunLocalName[i], sizeof g_gunLocalName[i], "%s", p.Name);
            if (localGun) {
                g_netSeatColour[i] = p.ColorIndex;
                if (p.GlyphxPlayerID == 0) g_gunLocalSeat = i;
            }
        }
        /* THE TEAM IS THE FIELD THAT DOES THE WORK. CNC_Set_Multiplayer_Data copies it to
           MPlayerTeamIDs (dllinterface.cpp:759) and GlyphX_Assign_Houses then calls
           Make_Ally for every pair that shares one (:1044-1058). Equality is all it
           compares, so the numbers mean nothing on their own; the lobby's default of one
           team per seat is a free-for-all and any two seats sharing a number are allies
           for the whole match. */
        p.Team = team;
        /* AN UNPICKED START IS THE ENGINE'S TO DEAL: RANDOM_START_POSITION
           makes GlyphX_Assign_Houses shuffle the unclaimed starts on the synchronised
           stream, so the deal is the same on every peer. It used to fall back to the
           seat index, which made "nobody picked" indistinguishable from "seat i". */
        p.StartLocationIndex = (o->start_wp[i] >= 0) ? o->start_wp[i] : OPENCNC3D_START_RANDOM;
        p.IsAI = !human;
        /* AllyFlags: the same alliance as a bitmask over the LOBBY's seat indices, self
           included. Say plainly what it is worth: the engine does NOT read this field on
           the way in. It is an OUTPUT -- Get_Player_Info_State fills it from
           HouseClass::Get_Ally_Flags on the way out (dllinterface.cpp:5735) -- and the
           mask it returns is over HousesType, not over seats. It is set here because it
           is the ABI's own statement of who is allied with whom and leaving a field of
           the struct we fill unset is how the next reader learns the wrong thing. Team
           above is what actually forms the alliance, and skirmish_report_teams reads the
           engine's answer back rather than trusting either. */
        unsigned int allies = 0;
        for (int j = 0; j < players; j++)
            if ((gun ? rows[j] : o->player_team[rows[j]]) == team)
                allies |= (1u << j);
        p.AllyFlags = allies;
    }

    unsigned char levels[8];
    for (int i = 0; i < 8; ++i) levels[i] = 1;
    for (int k = 0; k < players && k < 8; ++k) {
        const int seat = rows[k];
        levels[k] = o->ai_levels[seat] < 4 ? o->ai_levels[seat] : 1;
    }
    BrainSetAIDifficulties(levels, players);
    if (!BrainSetMP(1, opts, players, list, 8)) {
        fprintf(stderr, "skirmish: CNC_Set_Multiplayer_Data refused %d player(s)\n", players);
        return false;
    }
    if (gun) {
        BrainSetGunGame(true, (int)(2 * SPEED_HZ_TABLE[agreed ? agreed->speed : game_speed_setting()]));
        g_gunHadUnit = true;
        if (localGun) fprintf(stderr, "skirmish: Gun Game, %d player(s), %d computer\n", players, players - humans);
    }
    if (o->ra3d)
        fprintf(stderr, "skirmish: %d player(s), Red Alert, human plays %s, %d credits, "
                        "bases %s, ore grows %s, shroud regrows %s, tech level %d, seed %d\n",
                players, o->side ? "the Soviets" : "the Allies", o->credits,
                o->bases ? "on" : "off", o->tiberium ? "on" : "off",
                o->shroud_regrow ? "on" : "off", o->build, o->seed);
    else
    fprintf(stderr, "skirmish: %d player(s), human plays %s, %d credits, bases %s, "
                    "tiberium %s\n",
            players, o->side ? "Nod" : "GDI", o->credits,
            o->bases ? "on" : "off", o->tiberium ? "on" : "off");
    /* ONE LINE PER SEAT, so what the screen showed and what the engine was handed can be
       compared by a script instead of by eye. This is the handoff itself, printed after
       the call that accepted it. seat= is the WIRE seat the row plays (rows[]), which is
       the lobby's own numbering: with seat 4 BLOCKed the lines read 0,1,2,3,5. */
    for (int i = 0; i < players; i++)
        fprintf(stderr, "skirmish: seat=%d|name=%s|house=%s|team=%d|colour=%d|ai=%d|"
                        "start=%d|allies=0x%02X|difficulty=%s\n",
                rows[i], list[i].Name,
                o->ra3d ? (list[i].House < RA_HOUSE_COUNTRIES ? RA_COUNTRY_NAME[list[i].House] : "?")
                        : (list[i].House ? "Nod" : "GDI"),
                list[i].Team + 1,
                (int)list[i].ColorIndex, list[i].IsAI ? 1 : 0,
                list[i].StartLocationIndex, (unsigned)list[i].AllyFlags,
                list[i].IsAI ? (levels[i] == 0 ? "Easy" : levels[i] == 2 ? "Hard" : levels[i] == 3 ? "Expert" : "Normal") : "Human");
    /* AND THE COLOURS AS A SET, because "every seat got the colour the screen showed" and
       "no two seats got the same colour" are two different assertions and only the second
       one can be made from the whole list at once. The engine cannot make it for us:
       GlyphX_Assign_Houses marks color_used[] and moves on, so a duplicate is a silent
       overwrite there rather than a refusal. */
    {
        int seen[8], dup = 0;
        for (int i = 0; i < 8; i++) seen[i] = 0;
        for (int i = 0; i < players; i++) {
            const int c = list[i].ColorIndex;
            if (c < 0 || c > 7 || seen[c]) dup++;
            else seen[c] = 1;
        }
        fprintf(stderr, "skirmish: colours|");
        for (int i = 0; i < players; i++)
            fprintf(stderr, "%d%s", (int)list[i].ColorIndex, i + 1 < players ? "," : "");
        fprintf(stderr, "|duplicates=%d\n", dup);
    }
    return true;
}

int g_skirmishTeamsOk = -1;

int game_skirmish_teams_ok(void) { return g_skirmishTeamsOk; }

void skirmish_report_teams(const GameOpts* o)
{
    static unsigned char buf[sizeof(CNCPlayerInfoStruct) + 64];
    memset(buf, 0, sizeof(buf));
    g_skirmishTeamsOk = 0;
    if (!BrainGetState(GAME_STATE_PLAYER_INFO, 0, buf, (unsigned int)sizeof(buf))) {
        fprintf(stderr, "skirmish: allies unreadable (no player info)\n");
        return;
    }
    const CNCPlayerInfoStruct& info = *(const CNCPlayerInfoStruct*)buf;
    unsigned int f = info.AllyFlags;
    /* Red Alert's multiplayer houses are also allied with its civilians (HOUSE_NEUTRAL),
       which no seat chose, so only its eight multiplayer houses (HOUSE_MULTI1, 12, and
       up) are counted. Tiberian Dawn's mask is read whole, as it always was. */
    if (o->ra3d) f &= ~((1u << 12) - 1u);
    int bits = 0;
    for (int b = 0; b < 32; b++)
        if (f & (1u << b))
            bits++;
    /* How many seats the LOBBY said would share the human's team, self included. The two
       numbers agreeing is the test; they are printed side by side so a script can assert
       it without knowing anything about HousesType. */
    const int players = (o->ai_count < 1) ? 2 : ((o->ai_count > 7 ? 7 : o->ai_count) + 1);
    int asked = 0;
    bool modes = false;
    for (int j = 0; j < 8; j++) if (o->seat_mode[j]) modes = true;
    if (modes) {
        /* Seat by seat, skipping a BLOCKed one: the roster is not a prefix any more. */
        for (int j = 0; j < 8; j++)
            if (o->seat_mode[j] != NM_SEAT_BLOCK && o->seat_mode[j] != NM_SEAT_OPEN
                && o->player_team[j] == o->player_team[0])
                asked++;
    } else {
        for (int j = 0; j < players; j++)
            if (o->player_team[j] == o->player_team[0])
                asked++;
    }
    g_skirmishTeamsOk = (bits == asked) ? 1 : 0;
    fprintf(stderr, "skirmish: engine allies for the human = 0x%02X, %d house(s); "
                    "the lobby asked for %d\n",
            f, bits, asked);
    fprintf(stderr, "skirmish: teams|lobby=%d|engine=%d|%s\n", asked, bits,
            g_skirmishTeamsOk ? "agree" : "DISAGREE");
}

/* Open the view on the local player's own base rather than on the middle of the map.
   In a multiplayer game the scenario's own opening view is the map's home waypoint, which
   is nowhere near any player's start, so the match would open on unexplored ground with
   the player's units off screen. The engine works each player's start position out for
   itself and reports it as the home cell of the player info block. */
bool skirmish_open_camera(void)
{
    /* The engine wants the buffer to be STRICTLY LARGER than the struct plus 32 bytes and
       answers false rather than explaining when it is not, so the slack is deliberate. An
       exact sized buffer here simply returns false and the camera silently stays put. */
    static unsigned char buf[sizeof(CNCPlayerInfoStruct) + 64];
    memset(buf, 0, sizeof(buf));
    if (!BrainGetState(GAME_STATE_PLAYER_INFO, 0, buf, (unsigned int)sizeof(buf)))
        return false;
    const CNCPlayerInfoStruct& info = *(const CNCPlayerInfoStruct*)buf;
    if (info.HomeCellX == 0 && info.HomeCellY == 0)
        return false;
    g_camX = (float)info.HomeCellX + 0.5f;
    g_camZ = (float)info.HomeCellY + 0.5f;
    /* Claim the one-shot so the scenario's own opening view cannot take it back. */
    g_viewApplied = true;
    fprintf(stderr, "camera: opened on the player's start cell %d,%d\n",
            (int)info.HomeCellX, (int)info.HomeCellY);
    return true;
}

bool g_brainLoaded = false;

/* Rescue inherits Discovery's surviving base. Keep the engine's own record ABI.
   Direct chapter selection uses Discovery's original initial base when no prior
   victory exists, so Rescue cannot begin with an empty player and instant defeat. */
bool ra_prepare_carryover(const char* scen,int build,const char* content) {
    if(!g_raModule || strcmp(scen,"SCA02EA"))return true;
    if(!BrainRestoreCarryover || !BrainCaptureCarryover)return false;
    if(g_raCarryover.empty()) {
        if(!BrainStartRAMission(1,0,0,build,"SPAIN","GAME_NORMAL",content,0,"SCA01EA.INI"))return false;
        BrainCaptureCarryover();
        printf("RAANTS|carryover|direct-selection uses original Discovery base\n");
    }
    for(size_t i=0;i<g_raCarryover.size();i++)g_raCarryover[i].Next=i+1<g_raCarryover.size()?&g_raCarryover[i+1]:NULL;
    BrainRestoreCarryover(g_raCarryover.empty()?NULL:&g_raCarryover[0]);
    printf("RAANTS|carryover|restored=%zu\n",g_raCarryover.size());
    return !g_raCarryover.empty();
}

bool boot_brain(const char* dylib, const char* content, const char* dir,
                       const char* scen, int build, const GameOpts* o)
{
    const bool skirmish = (o != NULL && o->skirmish != 0);
    g_skirmishRunning = skirmish;
    match_timeline_reset();
    if(!o || !o->ra3d || strncmp(scen,"SCA0",4) || !strcmp(scen,"SCA01EA"))g_raCarryover.clear();
    /* A new scenario means new houses, and a house is constructed with the build list
       locked, so what we believe we told the engine has to go back to that. Without this
       the first tick of the SECOND mission would flip the build list. */
    g_cheatTechSent = 0;
    g_cheatFogSent = 1;
    g_cheatInvulnSent = 0;
    /* A MATCH BOOTS WITH EVERY CHEAT OFF, whatever was toggled before joining. The
       refusals in cheat_show and the script verbs stop a switch being SET during a match;
       this stops one set in a skirmish beforehand from acting in it. Keyed on the
       options' net_mode and not nm_active(), because this runs above both
       net_match_prepare call sites and the match is not live yet on the CLI path. The
       fog memory goes too, or the next single-player mission would see the switch as
       already applied and never restore the fog the player left off. */
    if (o != NULL && o->net_mode != 0) {
        dopt_cheats_defaults(&g_cheats);
        g_cheatsInit = true;
        g_cheatsArmed = false;
        g_cheatFogApplied = -1;
    }
    /* Build Anywhere belongs in this list for the same reason as the three above, and
       for a sharper one: DisplayClass::Init_Clear zeroes the house mask on every
       scenario start, so if the shadow still said 1 the switch would never be re-sent
       and the cheat would look enabled in the menu while doing nothing from mission two
       onward. Left out of this block when the switch was added. */
    g_cheatBuildAnySent = 0;

    if (g_brainLoaded) {
        /* Second mission and later: the library, the symbols and the rules are
           already in place. Re-arm the scenario and re-read the map. */
        /* The lobby does not survive Clear_Scenario, so a second skirmish has to be
           armed again exactly like the first. */
        g_bootStage = "CNC_Start_Custom_Instance (arm the lobby, read the scenario)";
        if (o && o->net_mode && !nm_active()) {
            static GameOpts netopts;
            if (!net_match_prepare(o, &netopts)) return false;
            o = &netopts;
            /* A Red Alert joiner plays the host's tech level. */
            if (o->ra3d && o->build > 0) build = o->build;
        } else if (o && o->net_mode && nm_active()) {
            /* THE LOBBY'S MATCH. The handshake is done; the switch still has to be
               thrown, and it was not. */
            if (!net_arm_from_lobby(o)) return false;
        }
        if (skirmish && !arm_skirmish(o))
            return false;
        /* A Rally, or explicitly not one, before the scenario is read (rally_mod.h) */
        if (!rly_arm(o, skirmish))
            return false;
        char ra_mission[32];
        snprintf(ra_mission, sizeof ra_mission, "%s.INI", scen ? scen : "");
        ra_match_difficulty(o, skirmish);
        if (o && o->ra3d && BrainSetSeed) BrainSetSeed(o->seed);
        /* A Red Alert campaign mission starts through the campaign entry; a Red Alert
           skirmish is a multiplayer map started as one, the same call Tiberian Dawn's
           skirmish makes, with the match already armed above. */
        if(!ra_prepare_carryover(scen,build,content))return false;
        funpark_arm(o && o->ra3d, skirmish, scen);
        const bool started = o && o->ra3d && !skirmish && strncmp(scen, "IMP", 3)
            ? (BrainStartRAMission && BrainStartRAMission(atoi(scen+3), 0, 0, build,
                  scen && scen[2] == 'U' ? "USSR" : scen && scen[2] == 'A' ? "SPAIN" : "GREECE", "GAME_NORMAL",
                  content, 0, ra_mission))
            : BrainStart(content, dir, scen, build, skirmish);
        if (!started) {
            fprintf(stderr, "CNC_Start_Custom_Instance FAILED on restart "
                            "(content=%s dir=%s scen=%s mp=%d)\n",
                    content, dir, scen, (int)skirmish);
            boot_refuse("The engine refused to start mission %s (content %s, missions %s)",
                        scen, content, dir);
            return false;
        }
        funpark_report(o && o->ra3d, scen);
        static CNCMapDataStruct remap;
        memset(&remap, 0, sizeof(remap));
        if (BrainGetState(GAME_STATE_STATIC_MAP, 0, (unsigned char*)&remap, sizeof(remap))) {
            g_theater = (int)remap.Theater;
            g_mapX = remap.MapCellX;
            g_mapY = remap.MapCellY;
            g_mapW = remap.MapCellWidth;
            g_mapH = remap.MapCellHeight;
            g_playX = remap.OriginalMapCellX;
            g_playY = remap.OriginalMapCellY;
            g_playW = remap.OriginalMapCellWidth;
            g_playH = remap.OriginalMapCellHeight;
            /* THE SECOND MISSION GETS ITS OWN TERRAIN DECORATION. Without this the
               list from mission one survives into mission two, which draws wrecks on
               cells that do not carry the template and misses the ones that do. */
            wreck_scan(remap);
        }
        fprintf(stderr, "brain: restarted on %s -- MAP theater=%d origin=%d,%d size=%dx%d\n",
                scen, g_theater, g_mapX, g_mapY, g_mapW, g_mapH);
        shroud_init(g_mapX, g_mapY, g_mapW, g_mapH);
        g_efxCellHidden = shroud_cell_hidden;
        g_efxDeadFootprint = g_raModule ? ra3d_dead_footprint : dead_footprint_at;
        g_efxDeadHouse = dead_house_at;
        g_efxGroundY = terrain_y;  /* effects stand on the PK9 heightfield */
        g_efxMuzzleAt = efx_muzzle_at;   /* and a cannon flash stands at the gun */
        g_shroudGroundY = shroud_ground_y;
        g_camX = (float)g_mapX + (float)g_mapW * 0.5f;
        g_camZ = (float)g_mapY + (float)g_mapH * 0.5f;
        g_viewApplied = false;     /* the NEXT mission's VIEW| recentres afresh */
        if (skirmish) {
            skirmish_open_camera();
            skirmish_report_teams(o);
        }
        return true;
    }

    void* hnd = dlopen(dylib, RTLD_NOW);
    if (!hnd) {
        /* dlerror() answers ONCE and clears itself, so it is read into a local before
           anything else can ask. On Windows the shim behind it reports GetLastError
           and says out loud when 126 means a dependency rather than the file. */
        const char* why = dlerror();
        fprintf(stderr, "dlopen FAILED: %s\n", why ? why : "(no reason given)");
        boot_refuse("The engine library %s could not be loaded: %s", dylib,
                    why ? why : "no reason was given");
        return false;
    }
    fprintf(stderr, "brain: %s\n", dylib);
    BrainInit     = (CNC_Init_t)dlsym(hnd, "CNC_Init");
    BrainConfig   = (CNC_Config_t)dlsym(hnd, "CNC_Config");
    BrainStart    = (CNC_Start_Custom_t)dlsym(hnd, "CNC_Start_Custom_Instance");
    BrainStartRAMission = (CNC_Start_RA_Mission_t)dlsym(hnd, "CNC_Start_Instance_Variation");
    BrainRestoreCarryover=(void (*)(const CarryoverObjectStruct*))dlsym(hnd,"CNC_Restore_Carryover_Objects");
    BrainCaptureCarryover=(void (*)(void))dlsym(hnd,"OpenCNC3D_Capture_Carryover_Objects");
    BrainSetSeed = (void (*)(int))dlsym(hnd, "OpenCNC3D_Set_Seed");
    BrainSetComputerDifficulty = (void (*)(int))dlsym(hnd, "OpenCNC3D_Set_Computer_Difficulty");
    BrainSetAIDifficulties = (void (*)(const unsigned char*, int))dlsym(hnd, "OpenCNC3D_Set_AI_Difficulties");
    BrainAIPolicy = (unsigned int (*)(void))dlsym(hnd, "OpenCNC3D_AI_Policy");
    BrainAIStateHash = (unsigned int (*)(void))dlsym(hnd, "OpenCNC3D_AI_State_Hash");
    BrainSetGunGame = (decltype(BrainSetGunGame))dlsym(hnd, "OpenCNC3D_Set_Gun_Game");
    BrainGunChrono = (decltype(BrainGunChrono))dlsym(hnd, "OpenCNC3D_Gun_Game_Chrono");
    BrainGunOffer = (decltype(BrainGunOffer))dlsym(hnd, "OpenCNC3D_Gun_Game_Offer");
    BrainGunChoose = (decltype(BrainGunChoose))dlsym(hnd, "OpenCNC3D_Gun_Game_Choose");
    BrainGunHash = (decltype(BrainGunHash))dlsym(hnd, "OpenCNC3D_Gun_Game_Hash");
    BrainGunStanding = (decltype(BrainGunStanding))dlsym(hnd, "OpenCNC3D_Gun_Game_Standing");
    BrainGunDodge = (decltype(BrainGunDodge))dlsym(hnd, "OpenCNC3D_Gun_Game_Dodge");
    BrainGaHeld = (decltype(BrainGaHeld))dlsym(hnd, "OpenCNC3D_Gun_Ability_Held");
    BrainGaUse = (decltype(BrainGaUse))dlsym(hnd, "OpenCNC3D_Gun_Ability_Use");
    BrainGaFlags = (decltype(BrainGaFlags))dlsym(hnd, "OpenCNC3D_Gun_Object_Flags");
    BrainGaEffects = (decltype(BrainGaEffects))dlsym(hnd, "OpenCNC3D_Gun_Effects");
    BrainGaTimers = (decltype(BrainGaTimers))dlsym(hnd, "OpenCNC3D_Gun_Player_Timers");
    BrainGaGrant = (decltype(BrainGaGrant))dlsym(hnd, "OpenCNC3D_Gun_Ability_Grant");
    fprintf(stderr, "brain: Gun Game abilities %s (held %d use %d flags %d effects %d timers %d grant %d)\n",
            BrainGaHeld && BrainGaUse ? "available" : "not in this brain",
            BrainGaHeld != nullptr, BrainGaUse != nullptr, BrainGaFlags != nullptr,
            BrainGaEffects != nullptr, BrainGaTimers != nullptr, BrainGaGrant != nullptr);
    BrainAIDiagnostics = (int (*)(char*, int))dlsym(hnd, "OpenCNC3D_AI_Diagnostics");
    BrainAddModPath = (CNC_Add_Mod_Path_t)dlsym(hnd, "CNC_Add_Mod_Path");
    BrainSetCampaignDifficulty = (OpenCNC3D_SetCampaignDifficulty_t)
        dlsym(hnd, "OpenCNC3D_Set_Campaign_Difficulty");
    /* Optional, and warned about rather than fatal like every other symbol this loader
       can live without: a brain without it simply cannot play a skirmish. */
    BrainSetMP    = (CNC_Set_MP_t)dlsym(hnd, "CNC_Set_Multiplayer_Data");
    BrainGetState = (CNC_Get_State_t)dlsym(hnd, "CNC_Get_Game_State");
    BrainBuildPotential = (int (*)(uint64, OpenCNC3D_BuildPotentialEntry*, int))
        dlsym(hnd, "OpenCNC3D_Get_Build_Potential");
    BrainAdvance  = (CNC_Advance_t)dlsym(hnd, "CNC_Advance_Instance");
    BrainDump     = (OpenCNC3D_Dump_t)dlsym(hnd, "OpenCNC3D_Dump_Objects");
    BrainDumpBuffer=(int (*)(char*,int,int))dlsym(hnd,"OpenCNC3D_Dump_Objects_Buffer_v1");
    BrainSidebar  = (CNC_Sidebar_t)dlsym(hnd, "CNC_Handle_Sidebar_Request");
    BrainSuperWeapon = (CNC_SuperWeapon_t)dlsym(hnd, "CNC_Handle_SuperWeapon_Request");
    BrainStructureReq = (CNC_Structure_t)dlsym(hnd, "CNC_Handle_Structure_Request");
    BrainDebug         = (CNC_Debug_t)dlsym(hnd, "CNC_Handle_Debug_Request");
    BrainSetInvincible = (OpenCNC3D_SetInvincible_t)dlsym(hnd, "OpenCNC3D_Set_Invincible");
    BrainSetBuildAnywhere = (OpenCNC3D_SetBuildAnywhere_t)dlsym(hnd, "OpenCNC3D_Set_Build_Anywhere");
    BrainSetFreeInfantry = (OpenCNC3D_SetFreeInfantry_t)dlsym(hnd, "OpenCNC3D_Set_Free_Infantry");
    BrainSetFunparkSide = (OpenCNC3D_SetFunparkSide_t)dlsym(hnd, "OpenCNC3D_Set_Funpark_Side");
    BrainFunparkState = (OpenCNC3D_FunparkState_t)dlsym(hnd, "OpenCNC3D_Funpark_State");
    BrainSetFastShells = (OpenCNC3D_SetFastShells_t)dlsym(hnd, "OpenCNC3D_Set_Fast_Shells");
    BrainSetWallFill = (OpenCNC3D_SetWallFill_t)dlsym(hnd, "OpenCNC3D_Set_Wall_Fill");
    BrainGapRadius = (OpenCNC3D_GapRadius_t)dlsym(hnd, "OpenCNC3D_Gap_Radius");
    BrainWeaponRange = (OpenCNC3D_WeaponRange_t)dlsym(hnd, "OpenCNC3D_Weapon_Range");
    g_wallFillSent = -1;
    BrainForceVerdict = (OpenCNC3D_ForceVerdict_t)dlsym(hnd, "OpenCNC3D_Force_Verdict");
    BrainPlayerToAI   = (OpenCNC3D_PlayerToAI_t)dlsym(hnd, "OpenCNC3D_Player_To_AI");
    BrainPlayerIsAI   = (OpenCNC3D_PlayerIsAI_t)dlsym(hnd, "OpenCNC3D_Player_Is_AI");
    BrainPlayerBlowup = (OpenCNC3D_PlayerBlowup_t)dlsym(hnd, "OpenCNC3D_Player_Blowup");
    BrainProximityOk = (OpenCNC3D_ProximityOk_t)dlsym(hnd, "OpenCNC3D_Proximity_Ok");
    BrainGrantSupers   = (OpenCNC3D_GrantSupers_t)dlsym(hnd, "OpenCNC3D_Grant_Superweapons");
    BrainSetRally      = (OpenCNC3D_SetRally_t)dlsym(hnd, "OpenCNC3D_Set_Rally");
    BrainGetRally      = (OpenCNC3D_GetRally_t)dlsym(hnd, "OpenCNC3D_Get_Rally");
    BrainSetLockstep   = (OpenCNC3D_SetLockstep_t)dlsym(hnd, "OpenCNC3D_Set_Lockstep");
    BrainDrainEvents   = (OpenCNC3D_DrainEvents_t)dlsym(hnd, "OpenCNC3D_Drain_Events");
    BrainPostEvent     = (OpenCNC3D_PostEvent_t)dlsym(hnd, "OpenCNC3D_Post_Event");
    BrainEventABI      = (OpenCNC3D_EventABI_t)dlsym(hnd, "OpenCNC3D_Event_ABI");
    /* The Rally race mode's exports (rally_mod.h). All optional to the game; a Rally
       match refuses to start, by name, when any of them is missing. */
    rly_resolve(hnd);
    /* OPTIONAL: a brain older than Enhanced scripting simply cannot run an Enhanced map,
       which the loader says once here rather than failing per rule at 15 Hz. */
    BrainSpringTrigger = (OpenCNC3D_SpringTrigger_t)dlsym(hnd, "OpenCNC3D_Spring_Trigger");
    BrainSpawnAnim = (OpenCNC3D_SpawnAnim_t)dlsym(hnd, "OpenCNC3D_Spawn_Anim");
    BrainForceFire = (OpenCNC3D_ForceFire_t)dlsym(hnd, "OpenCNC3D_Force_Fire");
    BrainHurtObject = (OpenCNC3D_HurtObject_t)dlsym(hnd, "OpenCNC3D_Hurt_Object");
    BrainSellUnit = (OpenCNC3D_SellUnit_t)dlsym(hnd, "OpenCNC3D_Sell_Unit");
    BrainStoreOre = (OpenCNC3D_StoreOre_t)dlsym(hnd, "OpenCNC3D_Store_Ore");
    BrainTriggerInfo   = (OpenCNC3D_TriggerInfo_t)dlsym(hnd, "OpenCNC3D_Trigger_Info");
    if (!BrainSpringTrigger)
        fprintf(stderr, "WARNING: OpenCNC3D_Spring_Trigger is not exported by this brain; "
                        "maps with Enhanced scripting will run their native rules only.\n");
    /* the play interface */
    BrainInput       = (CNC_Handle_Input_t)dlsym(hnd, "CNC_Handle_Input");
    BrainSelect      = (CNC_Select_Object_t)dlsym(hnd, "CNC_Select_Object");
    BrainBandSelect  = (CNC_Select_Object_t)dlsym(hnd, "OpenCNC3D_Select_In_Band");
    BrainFireVisDump = (int (*)(void))dlsym(hnd, "OpenCNC3D_Dump_Fire_Visibility");
    g_shroudFireState = (shroud_firestate_fn)dlsym(hnd, "OpenCNC3D_Get_Fire_Visibility");
    BrainClearSel    = (CNC_Clear_Sel_t)dlsym(hnd, "CNC_Clear_Object_Selection");
    BrainBandDone    = (bool (*)(uint64, int))dlsym(hnd, "OpenCNC3D_Band_Done");
    BrainBandWouldTake = (CNC_Select_Object_t)dlsym(hnd, "OpenCNC3D_Band_Would_Take");
    BrainBandBegin   = (bool (*)(uint64))dlsym(hnd, "OpenCNC3D_Band_Begin");
    BrainUnitReq     = (CNC_Unit_Request_t)dlsym(hnd, "CNC_Handle_Unit_Request");
    BrainCtrlGroup   = (CNC_CtrlGroup_t)dlsym(hnd, "CNC_Handle_ControlGroup_Request");
    if (!BrainCtrlGroup)
        fprintf(stderr, "WARNING: CNC_Handle_ControlGroup_Request is not exported by this "
                        "brain; the number keys cannot recall control groups.\n");
    /* OPTIONAL, and warned about rather than fatal, the same as every other symbol this
       loader can live without: a brain that predates the export simply cannot be saved. */
    BrainSaveLoad    = (CNC_SaveLoad_t)dlsym(hnd, "CNC_Save_Load");
    BrainLoadRefusal = (int (*)(unsigned int*, unsigned int*))dlsym(hnd, "OpenCNC3D_Load_Refusal");
    if (!BrainSaveLoad)
        fprintf(stderr, "WARNING: CNC_Save_Load is not exported by this brain; "
                        "the game cannot be saved or loaded.\n");
    BrainCellToPixel = (OpenCNC3D_Cell_To_Pixel_t)dlsym(hnd, "OpenCNC3D_Cell_To_Pixel");
    BrainGetView     = (OpenCNC3D_Get_View_t)dlsym(hnd, "OpenCNC3D_Get_View");
    BrainDumpSel     = (OpenCNC3D_Dump_Sel_t)dlsym(hnd, "OpenCNC3D_Dump_Selection");
    BrainSelInfo     = (OpenCNC3D_Sel_Info_t)dlsym(hnd, "OpenCNC3D_Sel_Info");
    BrainProbe       = (OpenCNC3D_Probe_t)dlsym(hnd, "OpenCNC3D_Probe_Object_At");
    if (!BrainInit || !BrainConfig || !BrainStart || !BrainGetState || !BrainAdvance) {
        /* Name the entry points that are missing, so a library of the wrong kind (an
           unpatched engine, or one built for another project) is told apart from a
           truncated one. */
        char missing[160] = "";
        if (!BrainInit)     strncat(missing, " CNC_Init", sizeof missing - strlen(missing) - 1);
        if (!BrainConfig)   strncat(missing, " CNC_Config", sizeof missing - strlen(missing) - 1);
        if (!BrainStart)    strncat(missing, " CNC_Start_Custom_Instance", sizeof missing - strlen(missing) - 1);
        if (!BrainGetState) strncat(missing, " CNC_Get_Game_State", sizeof missing - strlen(missing) - 1);
        if (!BrainAdvance)  strncat(missing, " CNC_Advance_Instance", sizeof missing - strlen(missing) - 1);
        fprintf(stderr, "dlsym FAILED:%s\n", missing);
        boot_refuse("The engine library %s is not the game's engine: it has no%s", dylib,
                    missing);
        return false;
    }

    /* ---- ASK THE BRAIN WHAT SHAPE IT IS, INSTEAD OF ASSUMING ------------------------
     *
     * Two things travel across this seam as raw engine numbers rather than per-axis
     * pairs, and both are wrong the moment a brain with a different cell stride is
     * loaded. A building's PlacementList is a list of CELL DELTAS against the engine's
     * own MAP_CELL_W; the script and autoplay paths compose a CELL the same way. The
     * classic brain's MAP_CELL_W is 128 and this file spelled that as a literal in four
     * places, which was right while there was one brain and silently wrong afterwards.
     *
     * The struct sizes matter for a harder reason. The host compiles its own copy of
     * every fetch struct from a header, and a brain compiled with different sizing
     * writes past the end of a buffer the host sized from its own copy. Nothing
     * negotiates that today: the two only agree because both happen to define the same
     * macros. So the sizes are CHECKED, and a mismatch is said out loud rather than
     * discovered as a corrupted heap. It is not fatal here on purpose -- refusing to
     * boot would take the game away from a player over a fault they cannot act on --
     * but it is impossible to miss in a log.
     *
     * A brain that does not export this is a classic brain, and 128 is right for it.
     */
    {
        /* The host's header has no OpenCNC3DAbiFactsStruct in it (the export is the XL
           brain's), so this is the host's own mirror of it. Plain ints, in the order the
           brain fills them: brain/xl/tiberiandawn/dllinterface.h. */
        struct C3DAbiFacts {
            int AbiVersion;
            int MapStride;
            int MaxExportCells;
            int MaxHouses;
            int MaxPlayers;
            int SizeofMapData;
            int SizeofPlayerInfo;
            int SizeofShroudEntry;
        };
        typedef void (*C3DAbiFacts_t)(struct C3DAbiFacts*);
        C3DAbiFacts_t Facts = (C3DAbiFacts_t)dlsym(hnd, "OpenCNC3D_ABI_Facts");
        if (Facts) {
            struct C3DAbiFacts f;
            memset(&f, 0, sizeof(f));
            Facts(&f);
            g_brainStride = (f.MapStride >= 16) ? f.MapStride : 128;
            fprintf(stderr, "brain: abi %d, stride %d, export cells %d, houses %d, "
                            "players %d\n",
                    f.AbiVersion, f.MapStride, f.MaxExportCells, f.MaxHouses, f.MaxPlayers);
            /* THE STRUCT SIZES SHOULD NOW MATCH, AND THIS SAYS SO WHEN THEY DO NOT.
             *
             * They did not used to. The host set _MAX_FNAME/_MAX_EXT to 256/256 while
             * the brain took 255/8 from its own wwstd.h, so off Windows the host's
             * CNCMapDataStruct was 249 bytes the longer and StaticCells sat at 548 here
             * against 299 there. That was survivable only while nothing past
             * ScenarioName was read, and it stopped being survivable the moment the
             * terrain decoration was. The macros at the top of this file now mirror
             * wwstd.h's own platform guard, so both sides lay the struct out the same
             * way and every arm below is a real anomaly rather than an expected one.
             *
             * A brain STRUCT BIGGER THAN THE HOST'S is still the dangerous direction,
             * because the buffer the host hands over is sized from the host's copy and
             * the brain fills to its own. Then it really is writing off the end.
             *
             * The per-field proof for the one struct that is read past ScenarioName is
             * not here: wreck_scan locates that array in the returned buffer, compares
             * it with the offset this build compiled, and prints both every run. */
            const int hostMap = (int)sizeof(CNCMapDataStruct);
            const int hostPlayer = (int)sizeof(CNCPlayerInfoStruct);
            const int hostShroud = (int)sizeof(CNCShroudEntryStruct);
            if (f.SizeofMapData > hostMap || f.SizeofPlayerInfo > hostPlayer
                || f.SizeofShroudEntry != hostShroud) {
                fprintf(stderr,
                        "*** ABI MISMATCH, AND IN THE DANGEROUS DIRECTION: this brain "
                        "fills a struct larger than the buffer this build allocates for "
                        "it, so a state fetch writes off the end.\n"
                        "***   CNCMapDataStruct    brain %d, host %d\n"
                        "***   CNCPlayerInfoStruct brain %d, host %d\n"
                        "***   CNCShroudEntry      brain %d, host %d\n"
                        "*** Rebuild both from one tree.\n",
                        f.SizeofMapData, hostMap,
                        f.SizeofPlayerInfo, hostPlayer,
                        f.SizeofShroudEntry, hostShroud);
            } else if (f.SizeofMapData != hostMap || f.SizeofPlayerInfo != hostPlayer) {
                fprintf(stderr,
                        "brain: struct sizes differ and the host's are the larger "
                        "(map %d vs %d, player %d vs %d). NOT EXPECTED any more: the two "
                        "sides are meant to agree exactly. Nothing writes off the end, "
                        "but any field past the first differing one reads skewed -- "
                        "watch the STATICCELLS line for the one field that matters.\n",
                        f.SizeofMapData, hostMap, f.SizeofPlayerInfo, hostPlayer);
            }
        } else {
            g_brainStride = 128;
        }
        sb_set_brain_stride(g_brainStride);
    }
    if (!BrainDump)
        fprintf(stderr, "WARNING: OpenCNC3D_Dump_Objects not exported; no objects will be drawn.\n");
    if (!BrainSidebar)
        fprintf(stderr, "WARNING: CNC_Handle_Sidebar_Request not exported; the sidebar "
                        "will render but nothing can be built.\n");
    if (!BrainInput || !BrainSelect || !BrainClearSel)
        fprintf(stderr, "WARNING: the input exports are missing; the map will render but "
                        "nothing can be selected or ordered.\n");
    if (!BrainCellToPixel)
        fprintf(stderr, "NOTE: OpenCNC3D_Cell_To_Pixel not exported; falling back to computing "
                        "engine input pixels from OpenCNC3D_Get_View.\n");

    /* CNC_Init. In the 1995 program this is startup; here it runs at MISSION START, which
       is where a player reported the game closing. If it dies inside, the stage below is
       what the log will carry. */
    g_bootStage = "CNC_Init (brain init)";
    if (o && o->ra3d && BrainAddModPath) {
        /* CNC_Init mounts CONQUER.MIX before mission start installs content.
           Register the RA archive directory now, ahead of the shared TD
           folder, or the engine caches TD's same-named archive for this run. */
        BrainAddModPath(content);
        /* Imported scenarios live in missions/user_maps, but the shared native
           RULES/AFTRMATH/TUTORIAL INIs remain in missions. HEADLESS startup
           tolerates missing rules, leaving unit health/sight at zero. Mount the
           sibling of the RA data folder before initialization even on a cold
           custom-map launch (also supports absolute installed content paths). */
        /* The requested mission directory takes precedence over shared mission
           files. Otherwise a custom SCG/SCU scenario is silently replaced by the
           installed campaign file of the same name. The RA archive directory
           stays first; shared rules remain a fallback before CNC_Init. */
        BrainAddModPath(dir);
        char rules_dir[4096];
        snprintf(rules_dir, sizeof rules_dir, "%s/../missions/", content);
        if (dir_exists(rules_dir)) BrainAddModPath(rules_dir);
        else if (dir_exists("ra3d/missions")) BrainAddModPath("ra3d/missions/");
    }
    BrainInit(o && o->ra3d ? "-HEADLESS" : "", ev_cb);
    g_bootStage = "CNC_Config (brain rules)";
    CNCRulesDataStruct rules;
    memset(&rules, 0, sizeof(rules));
    for (int i = 0; i < 3; i++) {
        rules.Difficulties[i].FirepowerBias = 1.0f;
        rules.Difficulties[i].GroundspeedBias = 1.0f;
        rules.Difficulties[i].AirspeedBias = 1.0f;
        rules.Difficulties[i].ArmorBias = 1.0f;
        rules.Difficulties[i].ROFBias = 1.0f;
        rules.Difficulties[i].CostBias = 1.0f;
        rules.Difficulties[i].BuildSpeedBias = 1.0f;
        rules.Difficulties[i].RepairDelay = 0.02f;
        rules.Difficulties[i].BuildDelay = 0.03f;
        rules.Difficulties[i].IsBuildSlowdown = false;
        rules.Difficulties[i].IsWallDestroyer = true;
        rules.Difficulties[i].IsContentScan = true;
    }
    /* RA's RULES.INI already populated Rule.Diff during CNC_Init. The generic
       all-ones remaster settings would erase its original handicap curves. */
    if (!o || !o->ra3d)
        BrainConfig(rules);
    if (o && o->ra3d && o->ra_difficulty) {
        if (!BrainSetCampaignDifficulty) {
            boot_refuse("The Red Alert engine needs rebuilding for campaign difficulty");
            return false;
        }
        BrainSetCampaignDifficulty(o->ra_difficulty - 1);
        fprintf(stderr, "RA3D|difficulty|choice=%d|rules=original\n",
                o->ra_difficulty - 1);
    }

    /* THE SAME WORDS AS THE RESTART PATH ABOVE, and on the same side of the same guard.
       arm_skirmish is one function with two callers, so a fault inside it must not be
       named one thing on the first mission of a process and another on the second.
       Which of the two paths ran is already in the log without help from here: a first
       boot prints "brain: <library>", a restart prints "brain: restarted on ...".
       BEFORE the guard, because arm_skirmish is part of what this covers, and it runs on
       through CNC_Start_Custom_Instance, which is where the scenario is actually read. */
    g_bootStage = "CNC_Start_Custom_Instance (arm the lobby, read the scenario)";
    if (o && o->net_mode && !nm_active()) {
        static GameOpts netopts;
        if (!net_match_prepare(o, &netopts)) return false;
        o = &netopts;
        /* A Red Alert joiner plays the host's tech level. */
        if (o->ra3d && o->build > 0) build = o->build;
    } else if (o && o->net_mode && nm_active()) {
        /* THE LOBBY'S MATCH: see the sibling site above. */
        if (!net_arm_from_lobby(o)) return false;
    }
    if (skirmish && !arm_skirmish(o))
        return false;
    /* A Rally, or explicitly not one, before the scenario is read (rally_mod.h) */
    if (!rly_arm(o, skirmish))
        return false;
    char ra_mission[32];
    snprintf(ra_mission, sizeof ra_mission, "%s.INI", scen ? scen : "");
    ra_match_difficulty(o, skirmish);
    if (o && o->ra3d && BrainSetSeed) BrainSetSeed(o->seed);
    /* See the restart path above: a Red Alert skirmish is a multiplayer map. */
    if(!ra_prepare_carryover(scen,build,content))return false;
    funpark_arm(o && o->ra3d, skirmish, scen);
    const bool started = o && o->ra3d && !skirmish && strncmp(scen, "IMP", 3)
        ? (BrainStartRAMission && BrainStartRAMission(atoi(scen+3), 0, 0, build,
              scen && scen[2] == 'U' ? "USSR" : scen && scen[2] == 'A' ? "SPAIN" : "GREECE", "GAME_NORMAL",
              content, 0, ra_mission))
        : BrainStart(content, dir, scen, build, skirmish);
    if (!started) {
        fprintf(stderr, "CNC_Start_Custom_Instance FAILED (content=%s dir=%s scen=%s mp=%d)\n",
                content, dir, scen, (int)skirmish);
        boot_refuse("The engine refused to start mission %s (content %s, missions %s)",
                    scen, content, dir);
        return false;
    }
    funpark_report(o && o->ra3d, scen);

    static CNCMapDataStruct mapdata;
    memset(&mapdata, 0, sizeof(mapdata));
    if (BrainGetState(GAME_STATE_STATIC_MAP, 0, (unsigned char*)&mapdata, sizeof(mapdata))) {
        g_theater = (int)mapdata.Theater;
        g_mapX = mapdata.MapCellX;
        g_mapY = mapdata.MapCellY;
        g_mapW = mapdata.MapCellWidth;
        g_mapH = mapdata.MapCellHeight;
        g_playX = mapdata.OriginalMapCellX;
        g_playY = mapdata.OriginalMapCellY;
        g_playW = mapdata.OriginalMapCellWidth;
        g_playH = mapdata.OriginalMapCellHeight;
        /* THE ONLY READ THIS FILE MAKES PAST ScenarioName, and the one that made the
           macro pair at the top of the file matter. It checks the layout before it
           believes a byte of it; see wreck_mod.h. */
        wreck_scan(mapdata);
    }
    fprintf(stderr, "MAP theater=%d origin=%d,%d size=%dx%d\n",
            g_theater, g_mapX, g_mapY, g_mapW, g_mapH);
    /* The shroud grid geometry is a pure function of this rect; compute it once. */
    shroud_init(g_mapX, g_mapY, g_mapW, g_mapH);
    /* Effects predate the shroud pass: hand them the same cull the objects use so
       an explosion in unexplored land cannot flash above the black. */
    g_efxCellHidden = shroud_cell_hidden;
    g_efxDeadFootprint = g_raModule ? ra3d_dead_footprint : dead_footprint_at;
    g_efxDeadHouse = dead_house_at;
    g_efxGroundY = terrain_y;      /* effects stand on the PK9 heightfield */
    g_efxMuzzleAt = efx_muzzle_at;     /* and a cannon flash stands at the gun */
    g_shroudGroundY = shroud_ground_y;  /* the blanket drapes over land AND water */
    g_camX = (float)g_mapX + (float)g_mapW * 0.5f;
    g_camZ = (float)g_mapY + (float)g_mapH * 0.5f;
    if (skirmish) {
        skirmish_open_camera();
        skirmish_report_teams(o);
    }
    g_brainLoaded = true;
    return true;
}

void report_coverage(void)
{
    /* Keep the stderr summary from splitting a buffered script receipt in a combined log. */
    fflush(stdout);
    fprintf(stderr, "draw: %d meshes, %d sprites, %d fallback boxes, "
                    "%d invisible terrain, %d composed clumps, "
                    "%d absent-from-cartridge, %d vehicle shadows\n",
            g_nMesh, g_nSprite, g_nFallback, g_nInvisible, g_nComposed,
            g_nNoCartType, g_nVShadow);
    if (g_nClumpModel > 0)
        fprintf(stderr, "clumps: %d drawn whole from their own models\n", g_nClumpModel);
    if (g_nTreeLit + g_nTreeLitCut + g_nTreeNrm + g_nTreeNrmCut
        + g_nTreeSun + g_nTreeSunCut + g_nTreeRefl + g_nTreeReflCut > 0)
        fprintf(stderr, "trees: last frame submitted %d of %d lit, %d of %d into the "
                        "ground normals, %d of %d into the sun map and %d of %d into "
                        "the water reflection; the rest stood outside the box the pass "
                        "in question draws into\n",
                g_nTreeLit,  g_nTreeLit  + g_nTreeLitCut,
                g_nTreeNrm,  g_nTreeNrm  + g_nTreeNrmCut,
                g_nTreeSun,  g_nTreeSun  + g_nTreeSunCut,
                g_nTreeRefl, g_nTreeRefl + g_nTreeReflCut);
    if (g_castBoxSunOn || g_castBoxReflOn)
        fprintf(stderr, "       the boxes those two drew into, in cells: sun %s"
                        "%.1f..%.1f x %.1f..%.1f, reflection %s%.1f..%.1f x %.1f..%.1f "
                        "(a box wider than the map is not a broken test, it is a pass "
                        "that really does need every caster)\n",
                g_castBoxSunOn ? "" : "none, ",
                g_castBoxSun[0], g_castBoxSun[1], g_castBoxSun[2], g_castBoxSun[3],
                g_castBoxReflOn ? "" : "none, ",
                g_castBoxRefl[0], g_castBoxRefl[1], g_castBoxRefl[2], g_castBoxRefl[3]);
    if (!g_fallbackTypes.empty()) {
        fprintf(stderr, "      fallback types:");
        for (std::map<std::string, int>::iterator it = g_fallbackTypes.begin();
             it != g_fallbackTypes.end(); ++it)
            fprintf(stderr, " %s x%d", it->first.c_str(), it->second);
        fprintf(stderr, "\n");
    }
    if (!g_spriteMisses.empty()) {
        fprintf(stderr, "      INFANTRY TYPES WITH NO SPRITE SET (drawn as E1):");
        for (std::map<std::string, int>::iterator it = g_spriteMisses.begin();
             it != g_spriteMisses.end(); ++it)
            fprintf(stderr, " %s x%d", it->first.c_str(), it->second);
        fprintf(stderr, "\n");
    }
}

/* One line per infantryman actually drawn, so the animation can be checked against the
   brain's own state rather than against a screenshot alone. Machine-readable on stdout.
   ANIM|id|type|house|mission|cellX,cellY|leptonX,leptonY|face|strip|oct|stage|frame|phase */
void report_anim(void)
{
    printf("ANIM-BEGIN frame=%d drawn=%zu\n", g_engineFrame, g_animPicks.size());
    size_t k = 0;
    for (size_t i = 0; i < g_objects.size() && k < g_animPicks.size(); i++) {
        const SimObject& o = g_objects[i];
        if (o.kind != K_INFANTRY || !visible(o))
            continue;
        const AnimPick& a = g_animPicks[k++];
        printf("ANIM|%d|%s|%s|%s|%d,%d|%d,%d|%d|%s|%d|%d|%d|%.3f\n",
               a.id, o.type, o.house, o.mission, o.cx, o.cy, o.lx, o.ly, o.face,
               a.set, a.oct, a.stage, a.frame, a.phase);
    }
    printf("ANIM-END\n");
}

bool  g_camDrag    = false;
Uint8 g_camDragBtn = 0;
float g_camDragC   = 0.0f, g_camDragR = 0.0f;

void cam_drag_begin(Uint8 btn, float c, float r)
{
    if (g_camDrag) return;                       /* the first button keeps it */
    /* ...AND SO DOES A LIVE PUSH. The right button no longer takes a cam_drag, so the
       flag above stopped covering it; without this line a middle press made during a
       push would start a second thing moving the view. */
    if (g_rbPush) return;
    g_camDrag = true; g_camDragBtn = btn;
    g_camDragC = c;   g_camDragR = r;
}

void cam_drag_to(float c, float r, int fbw, int fbh)
{
    if (!g_camDrag) return;
    /* grab-and-drag: the ground point under the pointer stays under the pointer.
       pan_drag does that exactly, so it does not matter whether SDL delivers the motion
       as one jump or a hundred. No clamp here: the frame's own clamp_camera runs before
       anything is drawn, and the script verbs clamp for themselves. */
    /* THE DRAG'S SPEED SCALES THE GROUND OFFSET, NEVER THE SCREEN POINT. pan_drag works
       out the exact ground offset between the two pixels; the gain multiplies that
       offset. Scaling the pixel instead would hand screen_to_world a point that can lie
       off the screen or above the horizon under the perspective camera, where it has no
       answer. At the default gain of exactly 1 this is pan_drag itself. */
    if (g_grabGain == 1.0f) {
        pan_drag(g_camDragC, g_camDragR, c, r, fbw, fbh);
    } else {
        const float x0 = g_camX, z0 = g_camZ;
        pan_drag(g_camDragC, g_camDragR, c, r, fbw, fbh);
        g_camX = x0 + (g_camX - x0) * g_grabGain;
        g_camZ = z0 + (g_camZ - z0) * g_grabGain;
    }
    g_camDragC = c; g_camDragR = r;
}

bool  g_rbDown  = false;
bool  g_rbMoved = false;
bool  g_rbNoPan = false;
float g_rbDownC = 0.0f, g_rbDownR = 0.0f;
float g_rbPushC = 0.0f, g_rbPushR = 0.0f;

/* WHERE THE PRESS LANDED DECIDES WHETHER IT MAY PAN AT ALL, latched on the press rather
   than asked again later, so a gesture that starts on the radar and ends over the map
   behaves the same the whole way through.

   THE LEFT BUTTON IS DOWN: THIS PRESS IS THE CANCEL, AND IT IS THE CANCEL NOW. That is
   the first thing asked, ahead of everything else here, and it is the one case where
   deferring the click to the release would LOSE it rather than merely delay it. A marquee
   is drawn by holding the left button and MOVING, so a right press made to abandon one is
   guaranteed to travel while it is held: a rule that reads travel as a pan would swallow
   exactly the cancel that is hardest to do without. The two gestures never have to be
   told apart, because they cannot overlap -- nobody grabs the view with the right button
   while the left one is still down drawing a box -- so while the left button is held the
   whole drag-or-click machine is skipped. The press goes straight down the ladder at the
   pixel it landed on, which is what it did before any of this existed, and it is SPENT:
   it cannot become a pan, and its release does nothing at all. `band` is the marquee and
   `lpress` is the left press that has not yet travelled far enough to raise one; either
   of them means a hand is on the left button, and both are the same two pointers the
   ladder's own third rung reads. THE LADDER IS STILL ENTERED AT THE TOP: a press that
   lands on the radar or on the build column is taken by those rungs first, exactly as it
   is today, so over chrome the band lives on and only the map kills it. Reordering the
   ladder is not this change's business. The reverse order is NOT this case and is
   deliberately not special-cased: a left press made while the right button is already
   panning does exactly what it has always done while the MIDDLE button is panning,
   because after this change both buttons run the one grab.

   THE RADAR AND THE BUILD COLUMN ARE REFUSED, and the reason is arithmetic, not taste.
   pan_drag unprojects two screen pixels onto the ground plane; under the radar plate and
   under the column there is no ground beneath the pointer to grab, so the anchor would be
   whatever terrain happens to be drawn behind the HUD and the map would leap. A press
   there therefore stays a CLICK whatever the pointer does afterwards, and it is delivered
   at the point it went down, so the radar still navigates to the cell that was pressed
   and a build plate still gets the press that landed on it. Scrubbing the radar under a
   held right button would be a good thing to have and is NOT this: it is a different
   gesture and it is not built. The radar interior is inside sb_over_panel on both HUDs,
   so that test alone would do; minimap_hit is asked as well because the plate is the one
   piece of chrome whose right button already had a job of its own. */
/* ---- THE MODERN MOUSE SCHEME (fx_input.h, FX_MOUSE_MODERN) -----------------------
   Applied only where the SDL handler calls in with the scheme, never by reading the
   setting here: every script verb calls these functions with the Classic scheme unless it
   names another, so no gate becomes a function of a player's settings file.

   WHAT A CLICK IS POINTED AT, asked exactly as ui_click_action asks it (the same pick,
   the same Target_Coord substitution, the same engine pixels and the engine's own
   Best_Object_Action probe), so a Modern click and a Classic one cannot disagree about
   what is under the pointer. */
void click_probe(float col, float row, int fbw, int fbh,
                        int* probe, bool* onObject, bool* ours)
{
    if (ga_mirrored()) col = ga_mirror_col(col, fbw, fbh);
    const PickInfo p = pick_at(col, row, fbw, fbh);
    int tx = p.cellX, ty = p.cellY, px, py;
    *probe = -1; *onObject = false; *ours = false;
    const SimObject* aim = NULL;
    if (p.index >= 0 && g_objects[p.index].kind != K_TERRAIN) {
        const SimObject& o = g_objects[p.index];
        tx = o.tcx; ty = o.tcy;
        *ours = is_players(o);
        *onObject = true;
        aim = &o;
    }
    if ((*onObject || p.onMap) && BrainProbe && engine_pixels_for_object(aim, tx, ty, &px, &py))
        *probe = BrainProbe(px, py);
}

/* MODERN'S RIGHT CLICK: an ORDER, the half of the 1995 left click that commands, where
   Classic's right click cancels. What stays the 1995 ladder (ui_right_press): a mode being
   left (placement, a band, an armed attack-move or superweapon, power, repair and sell,
   which StarCraft's right button cancels too), the build column and the unit card. The
   radar orders when something is selected and jumps otherwise, the way its left button
   does. With nothing selected, or the pointer on one of the player's own units (the
   engine's SELECT answer: there is no follow order to give), it does nothing at all. The
   order itself is ui_click_action's, so force fire, force move, the Shift queue and a
   factory's rally point behave as they do on the left button. It fires on the RELEASE,
   because a right press that travels is still the push or the drag. */
void ui_right_modern(float mc, float mr, int dw, int dh, bool* lpress, bool* band,
                            SDL_Keymod km)
{
    float rwx, rwz;
    if (minimap_hit(mc, mr, dw, dh, &rwx, &rwz)) {
        if (!minimap_order(rwx, rwz)) {
            g_camX = rwx; g_camZ = rwz;
            printf("MINIMAP|jump|by=right|to=%.2f,%.2f\n", rwx, rwz);
        }
        return;
    }
    if (click_mode_active() || (band && *band) || (lpress && *lpress)
        || uc_over(mc, mr, dw, dh) || sb_over_panel(mc, mr, dw, dh)) {
        ui_right_press(mc, mr, dw, dh, lpress, band);
        return;
    }
    if (g_selCount == 0) { printf("MOUSE|modern|right|nothing selected: no order\n"); return; }
    int probe; bool onObject, ours;
    click_probe(mc, mr, dw, dh, &probe, &onObject, &ours);
    const bool force = (km & (KMOD_CTRL | KMOD_ALT)) != 0;
    const bool selecting = probe >= 0
        ? (probe == CUR_ACTION_SELECT || probe == CUR_ACTION_TOGGLE_SELECT) : ours;
    if (selecting && !force) {
        printf("MOUSE|modern|right|own unit: no order|probe=%d\n", probe);
        return;
    }
    /* ACTION_NONE: nothing the selection could be told to do there (a unit's own cell, a
       building selected). The 1995 left click sends it anyway and the engine ignores it;
       here the click is simply not an order. */
    if (probe == CUR_ACTION_NONE && !force) {
        printf("MOUSE|modern|right|nothing to order here\n");
        return;
    }
    printf("MOUSE|modern|right|order|probe=%d\n", probe);
    ui_click_action(mc, mr, dw, dh, (km & KMOD_SHIFT) != 0,
                    (km & KMOD_CTRL) != 0, (km & KMOD_ALT) != 0);
}

bool g_rbModern = false;
bool g_rbGrab   = false;

void ui_rbtn_down(float mc, float mr, int fbw, int fbh, bool* lpress, bool* band,
                         bool modern, bool grab)
{
    float rwx, rwz;
    if ((band && *band) || (lpress && *lpress)) {
        const int b0 = (band && *band) ? 1 : 0;
        g_rbDown = g_rbMoved = g_rbNoPan = g_rbPush = false;   /* spent before it began */
        ui_right_press(mc, mr, fbw, fbh, lpress, band);
        printf("RBTN|down|at=%.0f,%.0f|left button down: click now|band=%d->%d\n",
               mc, mr, b0, (band && *band) ? 1 : 0);
        return;
    }
    g_rbDown  = true;
    g_rbMoved = false;
    g_rbModern = modern;
    g_rbGrab   = grab;
    g_rbDownC = mc; g_rbDownR = mr;
    g_rbNoPan = sb_over_panel(mc, mr, fbw, fbh) ||
                minimap_hit(mc, mr, fbw, fbh, &rwx, &rwz);
    printf("RBTN|down|at=%.0f,%.0f|nopan=%d|thresh=%d\n",
           mc, mr, g_rbNoPan ? 1 : 0, rdrag_px());
}

/* ONCE A DRAG, ALWAYS A DRAG. The test is against the press point and the answer LATCHES:
   a hand that drags out and comes back to where it started has still dragged, and firing
   the cancel ladder on that release would lose the selection at the end of a pan. */
void ui_rbtn_move(float mc, float mr, int fbw, int fbh)
{
    if (!g_rbDown || g_rbNoPan) return;
    if (!g_rbMoved) {
        const float t = (float)rdrag_px();
        if (fabsf(mc - g_rbDownC) <= t && fabsf(mr - g_rbDownR) <= t) return;
        g_rbMoved = true;
        /* IT ARMS A PUSH, NOT A GRAB, and the difference is the whole of this change. A
           grab is incremental: the ground under the pointer stays under the pointer and
           the view stops the moment the hand does. A push is positional: the view keeps
           travelling for as long as the hand is held out, at a speed set by how far out
           it is. The old grab is not kept as a fallback: with the switch OFF the right
           button never moves the camera at all.
           ONE DRAG AT A TIME STILL HOLDS: a grab already running (the middle button)
           keeps the view and the push declines.
           THE PRESS IS STILL SPENT EITHER WAY. Whether the push arms or not, g_rbMoved
           has latched, so the release fires no cancel. */
        /* THE RIGHT BUTTON AS THE MAP DRAG BUTTON grabs from the press point instead,
           exactly as the middle button does; the push is not armed. */
        if (g_rbGrab) cam_drag_begin(SDL_BUTTON_RIGHT, g_rbDownC, g_rbDownR);
        g_rbPush = !g_rbGrab && rpush_active() && !g_camDrag;
        printf("RBTN|drag|begin|from=%.0f,%.0f|push=%d|grabowner=%d\n",
               g_rbDownC, g_rbDownR, g_rbPush ? 1 : 0, (int)g_camDragBtn);
        /* its own line: gates read the one above anchored at its end */
        if (g_rbGrab)
            printf("RBTN|grab|%s\n", (g_camDrag && g_camDragBtn == SDL_BUTTON_RIGHT)
                                       ? "the right button drags the map" : "declined");
    }
    if (g_camDrag && g_camDragBtn == SDL_BUTTON_RIGHT) cam_drag_to(mc, mr, fbw, fbh);
    /* The push reads where the pointer IS, so the last motion is kept even on the frames
       where nothing is spent. */
    g_rbPushC = mc; g_rbPushR = mr;
    (void)fbw; (void)fbh;
}

/* No coordinates: the click is delivered where the button went DOWN. That is what makes
   the deferral cost nothing but time -- the ladder sees the pixel it would have seen. A
   press already spent by ui_rbtn_down (the left button was down) left g_rbDown false, so
   this returns without delivering the ladder a second time. */
void ui_rbtn_up(int fbw, int fbh, bool* lpress, bool* band, SDL_Keymod km)
{
    const bool was = g_rbDown, moved = g_rbMoved, modern = g_rbModern;
    g_rbDown = g_rbMoved = g_rbNoPan = g_rbPush = g_rbModern = g_rbGrab = false;
    cam_drag_end(SDL_BUTTON_RIGHT);
    if (!was) return;
    if (moved) { printf("RBTN|up|drag|no click\n"); return; }
    printf("RBTN|up|click|at=%.0f,%.0f%s\n", g_rbDownC, g_rbDownR, modern ? "|modern" : "");
    if (modern) ui_right_modern(g_rbDownC, g_rbDownR, fbw, fbh, lpress, band, km);
    else        ui_right_press(g_rbDownC, g_rbDownR, fbw, fbh, lpress, band);
}

/* THE LEFT BUTTON COMES UP over the map, from a press the map took. `band` is whether the
   press travelled past lband_px on its way; (pc, pr) is where it went down and (mc, mr)
   where it came up. One function for the SDL loop and the lgesture script verb, so a
   script proves the hand's path and not a copy of it. */
void ui_lbtn_release(float pc, float pr, float mc, float mr, int fbw, int fbh,
                            bool band, bool dbl, SDL_Keymod km, bool modern)
{
    const bool add = (km & KMOD_SHIFT) != 0;
    if (band) {
        ui_band_select(pc, pr, mc, mr, fbw, fbh, add);
        return;
    }
    /* THE ORDER BUTTON. Select or move/attack, decided by the engine's own
       Best_Object_Action -- see ui_click_action.
       A DOUBLE TAP TAKES EVERY UNIT OF THAT TYPE IN VIEW, tried first and allowed to
       decline. ui_select_same_type answers false for anything that is not one of the
       player's own mobile units, so a fast double click on bare ground still issues BOTH
       move orders instead of losing the second one. CTRL and ALT are excluded outright:
       force fire and force move are orders by definition, and eating a rapid pair of them
       would be the same lost-order bug wearing a modifier. */
    const bool force = (km & (KMOD_CTRL | KMOD_ALT)) != 0;
    if (!dbl || force || !ui_select_same_type(mc, mr, fbw, fbh, add)) {
        /* THE MODERN SCHEME'S LEFT BUTTON SELECTS AND NEVER ORDERS: the object under
           the pointer is taken, empty ground drops the selection, and the order is the
           right button's (ui_right_modern). A mode the pointer is in (placement, an
           armed attack-move or special, repair, sell, power) still owns the click, and
           Ctrl and Alt still force fire and force move, both inside ui_click_action. */
        ui_click_action(mc, mr, fbw, fbh, add,
                        (km & KMOD_CTRL) != 0, (km & KMOD_ALT) != 0, modern && !force);
    }
}

/* mx/my are window pixels; outside the window means no scroll, matching what SDL
   reports when the pointer leaves.

   THE SCREEN EDGE SCROLLS. THE SIDEBAR'S INNER EDGE DOES NOT. All four strips are
   measured against the WINDOW, and east is [fbw-edge_px(), fbw), which lies ON the bar
   for as long as the bar is deployed and is exempted from the panel veto in
   edge_scroll_allowed for exactly that reason.

   THERE USED TO BE A SECOND EAST STRIP measured against the TACTICAL VIEW,
   [tacRight-edge_px(), tacRight), the columns immediately left of the bar and therefore
   on the map. It was added first, because a window-only strip sat wholly under the bar
   where the panel guard refused and right-edge scrolling was dead; the veto exemption
   is what actually fixed that, and the map-side strip outlived the problem it was for.
   It was removed after play testing the v0.6.5 build: with both strips live,
   moving the pointer off the map and onto the sidebar to press a button dragged the map
   east on the way in, because the last twelve columns of the map are a scroll trigger
   and the sidebar is what lies beyond them. Scrolling now answers the SCREEN edge and
   nothing else, which is also the only edge a player thinks of as an edge.

   The two used to coincide when no bar was drawn, and that is still how --nosidebar
   behaves: sb_tactical_right returns fbw there, so the map's right edge and the window's
   right edge are the same twelve columns and east scrolling is unchanged.

   TWO STRIPS ARE STILL NOT THE WHOLE GESTURE, and the live loop supplies the rest. A
   hand thrown at the right-hand wall does not stop on a twelve point strip: in a window
   it carries the pointer straight out of the window, SDL reports the leave, and the
   tracked position becomes "nowhere". See edge_push_from_outside, which is what turns
   that into "pressed against the east wall" instead of into nothing.

   NEITHER ONE ALONE IS ENOUGH, and each was shipped alone once. A strip measured only
   against the window sits wholly underneath the bar, where the panel guard refuses to
   scroll, so right edge scrolling was dead at every window size and in both HUDs. A
   strip measured only against the map cannot answer the gesture players actually make:
   a pointer thrown at the physical right edge of the window stops on the sidebar, PAST
   the map-side strip, and nothing happens. Two strips, plus one veto exemption for the
   second of them in edge_scroll_allowed, and both reaches work.

   The two coincide when no bar is drawn: sb_tactical_right returns fbw and the second
   test adds nothing.

   Left, top and bottom keep the window as their reference too. Nothing overlaps them on
   the DOS bar. The 640x480 HUD is the exception: its three window-pinned plates sit in a
   tab row along the TOP of the window, so they lie across the whole of the top strip and
   across the first rows of the left one, and edge_scroll_allowed is where that is
   answered. The unit card is the other overlap on that HUD: pinned to the bottom-left
   corner, it lies across the bottom strip for its width and the left strip for its
   height whenever anything is selected, and both strips scroll through it for the same
   reason the plates do not stop the top one.

   On the width. The 1995 engine scrolled from a single pixel column, the last column of
   the seen buffer. Twelve is ours: one pixel is a fair target at 320x200 and an
   unhittable one at desktop widths. Twelve POINTS is what it always meant and what it
   now measures. */
/* Returns the way it moved the view, 0..7 from north round to north-west in the order of
   MOUSE_N..MOUSE_NW, or -1 when the pointer is in no strip. The direction is the STRIPS'
   and not the pointer's angle from the screen centre, which is how 1995 chose it
   (scroll.cpp:122-147): the arrow must point the way this view actually goes. */
int edge_scroll(int mx, int my, int fbw, int fbh, float dt)
{
    if (mx < 0 || my < 0 || mx >= fbw || my >= fbh) return -1;
    const int   ep = edge_px();
    float dc = 0.0f, dr = 0.0f;
    if (mx < ep)                 dc = -1.0f;
    else if (mx >= fbw - ep)     dc = 1.0f;
    if (my < ep)                 dr = -1.0f;
    else if (my >= fbh - ep)     dr = 1.0f;
    if (dc == 0.0f && dr == 0.0f) return -1;
    /* the eight ways, indexed [row + 1][column + 1] */
    static const int DIR[3][3] = { { 7, 0, 1 }, { 6, -1, 2 }, { 5, 4, 3 } };
    const int dir = DIR[(int)dr + 1][(int)dc + 1];
    if (dc != 0.0f && dr != 0.0f) { dc *= 0.70710678f; dr *= 0.70710678f; }
    const float step = EDGE_SPEED * scroll_fit(fbh) * dt;
    pan_screen_px(dc * step, dr * step, fbw, fbh);
    return dir;
}

bool   g_camClockSmooth = true;
double g_camDtAvg = -1.0;
ScrollProbe g_sprobe;

void sprobe_init(void)
{
    const char* e = SDL_getenv("OPENCNC3D_SCROLLPROBE");
    if (!e || !*e) return;
    ScrollProbe& p = g_sprobe;
    if (sscanf(e, "%d,%d,%d,%d,%d", &p.x, &p.y, &p.from, &p.frames, &p.mode) < 4) {
        fprintf(stderr, "SCROLLPROBE|bad|wants X,Y,FROM,FRAMES[,MODE]\n");
        return;
    }
    p.on = p.frames > 0;
    const char* c = SDL_getenv("OPENCNC3D_SCROLLPROBE_CLOCK");
    while (c && *c && p.nclock < 64) {
        char* end = NULL;
        const double ms = strtod(c, &end);
        if (end == c) break;
        if (ms > 0.0) p.clock[p.nclock++] = ms;
        c = (*end == ',') ? end + 1 : end;
    }
    const char* d = SDL_getenv("OPENCNC3D_SCROLLPROBE_DUMP");
    if (d && *d) snprintf(p.dump, sizeof p.dump, "%s", d);
    const char* cm = SDL_getenv("OPENCNC3D_SCROLLPROBE_CAM");
    if (cm && sscanf(cm, "%f,%f", &p.camX, &p.camZ) == 2) p.haveCam = true;
    fprintf(stderr, "SCROLLPROBE|armed|at=%d,%d|from=%d|frames=%d|mode=%d|clock=%d\n",
            p.x, p.y, p.from, p.frames, p.mode, p.nclock);
}

/* The loop's clock for this frame: the real one, or the next virtual frame time. */
double sprobe_now(double real)
{
    ScrollProbe& p = g_sprobe;
    if (!p.on || p.nclock == 0) return real;
    if (p.vnow < 0.0) { p.vnow = real; p.lastDt = p.clock[0]; return floor(p.vnow); }
    p.lastDt = p.clock[p.iclock];
    p.iclock = (p.iclock + 1) % p.nclock;
    p.vnow += p.lastDt;
    return floor(p.vnow);
}

/* ONE PUSH STEP. Framebuffer pixels per second times the caller's dt, spent through
   pan_screen_px exactly as edge_scroll spends EDGE_SPEED, so both gestures move the view
   by the same machinery and the SCROLL RATE slider drives both.

   THE SHAPE. A flat spot PUSH_DEAD of the screen wide either side of centre in which
   nothing moves at all, then a linear ramp to full speed at the screen edge. Each axis is
   answered on its own, so a corner pushes diagonally without a special case.

   THE LATCH DIES HERE WHEN THE GESTURE LOSES ITS RIGHT TO EXIST. Opening the pause dialog,
   the cheat page or the tuning panel sets a flag and never touches the button, so a latch
   left standing scrolled the map with nothing held down. It is CLEARED and not merely
   skipped, so the release that eventually arrives finds nothing latched and delivers no
   cancel either. Returns true when it actually spent something. */
bool rpush_step(float mc, float mr, int fbw, int fbh, float dt)
{
    if (!g_rbPush) return false;
    if (g_optOpen || fxp_is_open() || g_editOn || g_cxOpen || ga_open() || g_gunLaunch.active) {
        g_rbDown = g_rbMoved = g_rbNoPan = g_rbPush = false;
        printf("RPUSH|dropped|dialog\n");
        return false;
    }
    if (fbw <= 0 || fbh <= 0) return false;
    /* -1,-1 is this file's own "no hand in the window" sentinel, not a pixel off the left
       edge, so it must not read as a hard push west.

       THE PAIR, NOT EITHER HALF, AND THAT DISTINCTION IS THE WHOLE WEST AND NORTH PUSH.
       This read `mc < 0.0f || mr < 0.0f`, which threw away every genuine coordinate off
       the left or top of the window as well as the sentinel. Past the RIGHT edge the
       coordinate is large and positive and the push worked, so the fault was invisible
       in one half of the gesture and total in the other: measured, a held push past the
       right edge travelled 3.64 and the same push past the left travelled 0.0000.
       All three places that raise the sentinel set BOTH members together
       (`mouseC = mouseR = -1`), so the pair is the honest test.
       What this still declines is a pointer at exactly minus one in BOTH axes, one pixel
       out past the top left corner. That is one position out of the whole plane and it
       reads as the sentinel by construction; it is accepted rather than bought back with
       a second flag. */
    if (mc == -1.0f && mr == -1.0f) return false;
    {
        /* THE ORIGIN IS WHERE THE HAND WENT DOWN, NOT THE MIDDLE OF THE SCREEN, and that
           is a correction to the first build rather than a refinement of it. Measured
           against the screen centre, a press in a corner starts ALREADY at full
           deflection and the map leaves at top speed the instant the button goes down,
           which is exactly what a player reported. Anchoring on the press point means
           every gesture starts from rest wherever it begins, and the push answers how
           far the hand has TRAVELLED rather than where on the glass it happens to be.

           FULL SPEED IS AT THE WINDOW EDGE THE HAND IS GOING TOWARDS, whatever the press
           point. The reach used to be a fixed half window, so a press in the outer part
           of the screen could never reach full speed towards the near edge: measured at
           1920x1080, a press at row 900 pushed to the bottom row managed about a quarter
           of the speed of a centred press. Now the reach on each axis is the distance
           from the press to the edge in the direction of travel, so pushing to the edge
           is full speed from anywhere, and a centred press feels exactly as it did. The
           floor of 15 percent of the window keeps a press right against an edge from
           turning the ramp into a switch. */
        const float dzx = (float)fbw * PUSH_DEAD, dzy = (float)fbh * PUSH_DEAD;
        const float dx = mc - g_rbDownC, dy = mr - g_rbDownR;
        const float floorx = (float)fbw * 0.15f, floory = (float)fbh * 0.15f;
        float hx = dx < 0.0f ? g_rbDownC : (float)fbw - 1.0f - g_rbDownC;
        float hy = dy < 0.0f ? g_rbDownR : (float)fbh - 1.0f - g_rbDownR;
        if (hx < floorx) hx = floorx;
        if (hy < floory) hy = floory;
        float tx = 0.0f, ty = 0.0f;
        if (hx > dzx && fabsf(dx) > dzx) tx = (fabsf(dx) - dzx) / (hx - dzx);
        if (hy > dzy && fabsf(dy) > dzy) ty = (fabsf(dy) - dzy) / (hy - dzy);
        if (tx > 1.0f) tx = 1.0f;
        if (ty > 1.0f) ty = 1.0f;
        if (dx < 0.0f) tx = -tx;
        if (dy < 0.0f) ty = -ty;
        if (tx == 0.0f && ty == 0.0f) return false;
        const float step = PUSH_SPEED * scroll_fit(fbh) * dt;
        pan_screen_px(tx * step, ty * step, fbw, fbh);
        return true;
    }
}

/* THE ONE EDGE-SCROLL GUARD, asked by the live loop and by the script runner alike.
   The two used to disagree: the script verb called edge_scroll raw while the live loop
   refused whenever the pointer was over the sidebar or over the tuning panel. The
   harness therefore scrolled from a pixel no player could scroll from, which is how a
   fault that reproduced by hand every single time survived a whole suite of green
   gates. Anything that wants to edge-scroll asks this first. */
bool edge_scroll_allowed(int mx, int my, int fbw, int fbh)
{
    /* A HELD SELECTION BOX SCROLLS AT EVERY SCREEN EDGE. The vetoes below keep the map
       still under a pointer reaching for a control, and a pointer dragging a box is not
       reaching for anything: the box is anchored to the ground (band_track) and stretches
       to follow the map. 1995 froze the edge scroll for the length of a band instead
       (ScrollClass::AI, scroll.cpp:94 in both games); following the map is the modern
       behaviour, chosen on purpose. */
    if (band_held() && mx >= 0 && my >= 0 && mx < fbw && my < fbh) return true;
    if (fxp_over_panel((float)mx, fbh)) return false;
    /* THE UNIT CARD GETS NO VETO HERE, and it used to have one. The card is pinned to
       the window's bottom-left corner, so a veto over its rectangle killed the bottom
       strip across the card's width, the left strip across its height and the corner
       between them, for as long as anything was selected: measured as exactly the
       card's rectangle at every window size tried, 640x480 through 1920x1080. The
       strips answer the SCREEN edge, the rule the east strip and the 640x480 tab
       plates below already follow, and the corner of the window is a screen edge.

       Nothing the card does passes through this guard. A press on it is taken by
       uc_click at the head of the press ladders before the map is asked, so the tabs,
       the smaller cameos and the main cameo keep working with the veto gone; the right
       button, the wheel and the cursor ask uc_over in their own ladders. THE PRICE IS
       NAMED: the lower edge_px() rows of the tab row and the first edge_px() columns
       of tab 1 pan the map while hovered, the way the DOS MAP button's last columns
       and the tab plates' first rows do. */
    /* THE WINDOW'S LAST edge_px() COLUMNS ARE EXEMPT FROM THE PANEL VETO, because that
       strip IS a scroll trigger now and the veto would cancel the one gesture it was
       added for: the bar covers those columns, so sb_over_panel refuses there every
       time and the physical right edge goes dead again.

       THE WINDOW-PINNED PLATES KEEP THEIR VETO, which is why this is sb_chrome_hit and
       not a blanket exemption. OPTIONS, CREDITS and the SIDEBAR handle are hit-tested
       against the window rather than against the bar, and the handle is the only way to
       bring a hidden 640x480 drawer back; panning the map out from under a pointer
       reaching for that plate would be a worse fault than the one being fixed. On the
       DOS bar, which has no plates, sb_chrome_hit answers SBH_NONE and the strip is
       exempt over its whole height.

       WHAT THIS DOES NOT PROTECT is a bar control that reaches into the last edge_px()
       columns. At a DOS zoom of 3 the strip covers DOS x 316..319 while the MAP button
       ends at 317 (dosbar.h:104-105), so its last two DOS columns pan while hovered.
       That is 2 columns of a 20-wide button, it shrinks as the zoom rises, clicks are
       unaffected, and that overlap is accepted rather than bought back by narrowing the
       strip.

       THIS GUARD IS ONLY EVER ASKED ABOUT A POINTER THAT IS IN THE WINDOW. A pointer
       that has been pushed OUT of the window has no control under it and gets no veto:
       see edge_push_from_outside and the one caller of it. */
    const int ep = edge_px();
    /* The south screen strip must stay usable where the sidebar reaches the
       window bottom, just as the east strip does. Checking only its centre
       missed the dead zone in TD Classic/N64 and every RA HUD. Button presses
       still use the sidebar hit tests; this exemption changes hover panning. */
    if (my >= fbh - ep && my < fbh && mx >= 0 && mx < fbw)
        return true;
    /* A CORNER OF THE WINDOW ALWAYS SCROLLS, diagonally, whatever plate lies under it.
       The plate vetoes below are tested strip by strip, and the top right corner is the
       one place two of them meet over the same plate: on both Enhanced HUDs the SIDEBAR
       handle is pinned there, so the east strip refused it as a window plate and the top
       strip refused it as the handle, and a pointer pushed into that corner scrolled
       nowhere at all. Under a fullscreen window that is where a hand thrown up and right
       stops, so the diagonal was simply missing.

       1995 kept its corners even where it kept a no-scroll region: with IsScrollMod set,
       row 0 refuses under the EVA plates but its outermost columns at each end still
       scroll (scroll.cpp:100-101). 1996 has no no-scroll region at all. THE PRICE
       IS THE HANDLE'S OWN CORNER: the last edge_px() columns of its top edge_px() rows
       pan the map while hovered. A press there still reaches the handle, and the rest of
       the plate keeps its veto. */
    if ((mx < ep || mx >= fbw - ep) && (my < ep || my >= fbh - ep)
        && mx >= 0 && mx < fbw && my >= 0 && my < fbh)
        return true;
    if (mx >= fbw - ep && mx < fbw)
        return sb_chrome_hit((float)mx, (float)my, fbw, fbh) == SBH_NONE;
    /* THE OTHER THREE STRIPS GET THE SAME EXEMPTION, for the two plates that are not the
       drawer handle. The symptom was that the map could not be scrolled upwards along
       most of the top edge of the window.

       WHAT WAS MEASURED, on the 640x480 HUD at 1280x960, where the whole-number zoom is 2
       and the bar is 320 wide. The three plates share a 34 row tab band that starts at
       window row 0, and the top strip is 12 rows, so the band covers the strip whole. The
       top edge scrolled only over x 320..639, one quarter of the window's width, and
       refused over OPTIONS at x 0..319, over CREDITS at x 640..959 and over the bar
       beyond that. The left strip was dead for its first 34 rows for the same reason. The
       DOS bar has no plates, sb_chrome_hit answers SBH_NONE there, and its top edge
       scrolled across the whole map: that run is the control the fixed numbers are
       measured against.

       IT DEPENDS ON THE WINDOW SIZE, which is why it could be missed. g_dbY0 centres the
       bar in whatever height is left over, so at a size that letterboxes the band starts
       BELOW the strip and the top edge works. It bites where the bar fills the height
       exactly, which is the size the launchers ask for.

       THIS DEPARTS FROM 1995 ON PURPOSE, the way the east strip above does. scroll.cpp
       has exactly one no-scroll region and it is this one: with IsScrollMod set, row 0 is
       refused under the two EVA plates, leaving three columns scrolling at each extreme
       end (scroll.cpp:100-101). Scrolling here answers the SCREEN edge and nothing else,
       which is the same rule that took the sidebar's inner east strip back out, and the
       top of the window is a screen edge.

       THE DRAWER HANDLE KEEPS ITS VETO, exactly as it does in the east strip, because a
       hidden 640x480 drawer's only way back is that plate. THE PRICE IS NAMED RATHER THAN
       HIDDEN: with the drawer deployed those columns are the bar anyway and the veto
       costs nothing, but with the drawer hidden the map reaches the window edge and the
       handle alone holds the last bar-width columns of the top strip dead, measured as
       x 960..1279 at 1280x960 before the corner rule above gave back its last edge_px()
       columns. That is accepted, the way the DOS MAP button's two columns above are.

       THE SOUTH STRIP IS NOT IN THIS TEST, and its absence is deliberate rather than an
       oversight. A plate can only reach the bottom edge if g_dbH <= 24 + 2*th - fbh,
       which no reachable geometry satisfies; measured clear on both HUDs at 1280x960. A
       clause that cannot fire is untestable by construction, so it is left out rather
       than written and never exercised. */
    if (mx < ep || my < ep) {
        const SbHit ch = sb_chrome_hit((float)mx, (float)my, fbw, fbh);
        /* SBH_DATABASE JOINS THE TWO IT WAS ADDED BESIDE. The exemption is a list of the
           window-pinned plates that are not the drawer handle, and a fourth plate landed
           in the top strip without being added to it -- so the top edge went dead over
           the DATABASE plate exactly as it had over OPTIONS and CREDITS before this
           clause existed. The handle's veto is the only one that stays, because a hidden
           drawer's only way back is that plate; the codex has ESC and its own plate. */
        if (ch == SBH_OPTIONS || ch == SBH_CREDITS || ch == SBH_DATABASE) return true;
        /* Red Alert's original sidebar reaches the window top. Its topmost
           strip contains no button, so it must not block northward panning. */
        if (g_dos2dRa && my < ep && ch == SBH_NONE) return true;
    }
    return !sb_over_panel((float)mx, (float)my, fbw, fbh);
}
