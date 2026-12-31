/* eyes_livery.cpp -- house colours on models and sprites.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int g_meshSpecPass = 0;

/* Where a house texel sits on the cartridge's body ramp. An exact hit on KEY_BAND answers
   for 76.0% of the pack's house texels. The rest are the building accents, which have no
   ramp entry of their own and take the step their GDI colour is nearest in luminance --
   so an accent stays a shade of the PLAYER's colour instead of reverting to the faction's,
   which is the point of the exercise. Returning -1 here instead would leave every accent
   on the side, which is what the DOS game itself does. */
int livery_ramp_k(int r, int g, int b)
{
    for (int k = 0; k < 16; k++)
        if (KEY_BAND[k][0] == r && KEY_BAND[k][1] == g && KEY_BAND[k][2] == b)
            return k;
    const int lum = (r * 299 + g * 587 + b * 114) / 1000;
    int best = 0, bd = 1 << 20;
    for (int k = 0; k < 16; k++) {
        const int kl = (KEY_BAND[k][0] * 299 + KEY_BAND[k][1] * 587
                        + KEY_BAND[k][2] * 114) / 1000;
        const int d = (lum > kl) ? (lum - kl) : (kl - lum);
        if (d < bd) { bd = d; best = k; }
    }
    return best;
}

int g_matchRows = 0;
unsigned long long g_matchId[8];
int g_matchSeat[8];
int g_matchHuman[8];
unsigned g_surrSeats = 0;
int g_matchFaction[8];
int g_matchHouse[8];
int g_gunLocalSeat = 0;
char g_gunLocalName[8][16];

int gun_game_result_seat(const EventCallbackStruct& event)
{
    if (!gun_game_match()) return -1;
    int winner = -1;
    for (int i = 0; i < event.GameOver.MultiPlayerTotalPlayers
                 && i < GAME_OVER_MULTIPLAYER_MAX_PLAYERS_TRACKED; ++i) {
        const auto& row = event.GameOver.MultiPlayerPlayersData[i];
        /* a computer player can win: the row is matched by its id, so an unfilled row
           (never a winner) cannot be taken for one */
        if (!row.IsWinner) continue;
        if (winner >= 0) return -1;
        for (int r = 0; r < g_matchRows; ++r)
            if (g_matchId[r] == row.GlyphXPlayerID) { winner = g_matchSeat[r]; break; }
    }
    return winner;
}

void livery_resolve(int players)
{
    g_liveryOf.clear();
    g_liveryFactionOf.clear();
    g_gunSeatOfHouse.clear();
    const bool gun = gun_game_match();
    if (!BrainGetState || (!g_teamColours && !gun)) return;
    if (players < 1) players = 1;
    if (players > 8) players = 8;
    static unsigned char buf[sizeof(CNCPlayerInfoStruct) + 64];
    for (int s = players - 1; s >= 0; s--) {
        /* BY THE ID THE ROW WAS GIVEN, not by its position: in a match those are not the
           same number and the difference is a house with no livery, wearing the fallback
           colour for the whole game. See g_matchId. */
        const unsigned long long pid = (s < g_matchRows) ? g_matchId[s] : (unsigned long long)s;
        memset(buf, 0, sizeof(buf));
        if (!BrainGetState(GAME_STATE_PLAYER_INFO, pid, buf,
                           (unsigned int)sizeof(buf)))
            continue;
        const CNCPlayerInfoStruct& pi = *(const CNCPlayerInfoStruct*)buf;
        const int house  = (int)pi.House - 4;     /* HOUSE_MULTI1 == 4 */
        const int colour = (int)pi.ColorIndex;
        if (house < 0 || house > 7) continue;
        char name[16];
        snprintf(name, sizeof name, "Multi%d", house + 1);
        if (gun && s < g_matchRows) g_gunSeatOfHouse[name] = g_matchSeat[s];
        if (!g_teamColours || colour < 0 || colour >= LIVERY_COUNT) continue;
        g_liveryOf[name] = colour;
        if (s < g_matchRows) g_liveryFactionOf[name] = g_matchFaction[s] == 1 ? 2u : 1u;
        fprintf(stderr, "TEAMCOLOUR|seat=%d|house=%s|colour=%d|%s\n",
                s, name, colour, LIVERY_NAME[colour]);
        /* AND THE PAINT: step 2 of that livery's ramp, the body tone the radar, the rally
           flag, the Classic sprite and the lobby's square are all filled from, so a script
           can hold the square a seat picked against what its army wears. */
        fprintf(stderr, "TEAMCOLOUR|paint|seat=%d|house=%s|colour=%d|body=%d,%d,%d\n",
                s, name, colour, LIVERY_BAND[colour][2][0], LIVERY_BAND[colour][2][1],
                LIVERY_BAND[colour][2][2]);
    }
}

SbRosterRow g_rosterRow[SB_ROSTER_MAX];
int g_rosterN = 0;
int g_rosterFrame = -2;
int g_rosterSeats = 0;

int sb_roster_fetch(SbRosterRow* out, int max)
{
    if (!out || max <= 0) return 0;
    if (g_rosterSeats > 0 && BrainGetState
        && (g_engineFrame != g_rosterFrame || g_rosterN == 0)) {
        static unsigned char pbuf[sizeof(CNCPlayerInfoStruct) + 64];
        static unsigned char sbuf[1 << 16];
        SbRosterRow tmp[SB_ROSTER_MAX];
        const int seats = g_rosterSeats > SB_ROSTER_MAX ? SB_ROSTER_MAX : g_rosterSeats;
        int n = 0, i, j;
        g_rosterFrame = g_engineFrame;
        for (int s = seats - 1; s >= 0; s--) {
            /* THE ID THIS ROW WAS BUILT WITH. Walking 0..n-1 asked about a player who
               does not exist on this machine, so in a match the list quietly lost a row
               (and, before the names were carried through at all, showed PLAYER for the
               one that survived). See g_matchId. */
            const unsigned long long pid =
                (s < g_matchRows) ? g_matchId[s] : (unsigned long long)s;
            memset(pbuf, 0, sizeof pbuf);
            if (!BrainGetState(GAME_STATE_PLAYER_INFO, pid, pbuf,
                               (unsigned int)sizeof pbuf))
                continue;
            {
                const CNCPlayerInfoStruct& pi = *(const CNCPlayerInfoStruct*)pbuf;
                SbRosterRow& r = tmp[n++];
                memset(&r, 0, sizeof r);
                snprintf(r.name, sizeof r.name, "%s", pi.Name);
                /* Red Alert's row is the PALETTE.CPS row its lobby showed, not the
                   library's number for it (ra_library_colour), as the debrief's is. */
                r.colour   = g_raModule ? ra_library_colour((int)pi.ColorIndex)
                                        : (int)pi.ColorIndex;
                r.house    = (int)pi.House;
                /* DEFEATED OR RESIGNED READ THE SAME HERE, because to everyone else
                   they are the same thing: that commander is watching. The engine only
                   knows the first, and under AI Takeover it does not even know that --
                   the house is alive and belongs to the computer. */
                {
                    const int wseat = (s < 8) ? g_matchSeat[s] : s;
                    r.defeated = (pi.IsDefeated
                                  || (wseat >= 0 && wseat < 8
                                      && (g_surrSeats & (1u << wseat)))) ? 1 : 0;
                }
            }
            memset(sbuf, 0, sizeof(CNCSidebarStruct));
            if (BrainGetState(GAME_STATE_SIDEBAR, pid, sbuf,
                              (unsigned int)sizeof sbuf)) {
                const CNCSidebarStruct& sd = *(const CNCSidebarStruct*)sbuf;
                tmp[n - 1].kills = (int)sd.UnitsKilled + (int)sd.BuildingsKilled;
            }
        }
        /* Insertion sort into house order. n is at most eight and this runs at most once
           per engine frame, so the simplest correct thing is the right one. */
        for (i = 0; i < n; i++) {
            SbRosterRow key = tmp[i];
            for (j = i - 1; j >= 0 && tmp[j].house > key.house; j--)
                tmp[j + 1] = tmp[j];
            tmp[j + 1] = key;
        }
        for (i = 0; i < n; i++) g_rosterRow[i] = tmp[i];
        g_rosterN = n;
    }
    {
        const int n = g_rosterN > max ? max : g_rosterN;
        for (int i = 0; i < n; i++) out[i] = g_rosterRow[i];
        return n;
    }
}

void livery_recolour(const unsigned char* gdi, int m8, int colour, unsigned char* out)
{
    static double Lk[8];
    static bool lkReady = false;
    if (!lkReady) {
        for (int k = 0; k < 8; k++)
            Lk[k] = livery_lum(KEY_BAND[k][0], KEY_BAND[k][1], KEY_BAND[k][2]);
        lkReady = true;
    }
    const double L = livery_lum(gdi[0], gdi[1], gdi[2]);
    const unsigned char (*R)[3] = LIVERY_BAND[colour];
    double c[3];
    if (L >= Lk[0]) {
        const double f = livery_rd(L / Lk[0]);
        for (int q = 0; q < 3; q++) {
            const double v = livery_rd((double)R[0][q] * f);
            c[q] = v < 255.0 ? v : 255.0;
        }
    } else if (L <= Lk[7]) {
        const double f = livery_rd(L / (Lk[7] > 1.0 ? Lk[7] : 1.0));
        for (int q = 0; q < 3; q++) c[q] = livery_rd((double)R[7][q] * f);
    } else {
        int k = 0;
        while (k < 6 && L < Lk[k + 1]) k++;
        const double num = livery_rd(L - Lk[k]);
        const double den = livery_rd(Lk[k + 1] - Lk[k]);
        const double t = livery_rd(num / den);
        for (int q = 0; q < 3; q++) {
            const double step = (double)R[k + 1][q] - (double)R[k][q];   /* exact */
            const double off = livery_rd(step * t);
            c[q] = livery_rd((double)R[k][q] + off);
        }
    }
    const double Lc = livery_lum(c[0], c[1], c[2]);
    for (int q = 0; q < 3; q++) {
        const double dv = livery_rd(c[q] - Lc);
        const double sv = livery_rd(dv * LIVERY_GRADE_SAT);
        c[q] = livery_rd(Lc + sv);
    }
    const double m = livery_rd((double)m8 / 255.0);
    const double keep = livery_rd(1.0 - m);
    for (int q = 0; q < 3; q++) {
        const double a = livery_rd((double)gdi[q] * keep);
        const double b = livery_rd(c[q] * m);
        const double s = livery_rd(a + b);
        const double v = floor(livery_rd(s + 0.5));
        out[q] = (unsigned char)(v < 0.0 ? 0.0 : v > 255.0 ? 255.0 : v);
    }
}

bool g_liveryLive = false;
unsigned long long g_liveryWantedHits=0,g_liveryWantedVerified=0,g_liveryWantedBad=0;

void livery_wanted(bool* want)
{
    for (int c = 0; c < LIVERY_COUNT; c++) want[c] = false;
    if (g_raModule) {
        static bool cached[LIVERY_COUNT]={};
        static unsigned frame=~0u;
        static unsigned long long revision=~0ull;
        static size_t count=~size_t(0);
        const int mode=livery_wanted_cache_mode();
        const bool hit=mode && frame==g_drawFrameSerial && revision==g_liveryObjectRevision
            && count==g_objects.size();
        if(hit) {
            g_liveryWantedHits++;
            if(mode==2) {
                livery_wanted_objects(want);g_liveryWantedVerified++;
                if(memcmp(want,cached,sizeof cached))g_liveryWantedBad++;
            } else memcpy(want,cached,sizeof cached);
        } else {
            livery_wanted_objects(want);
            if(mode) {
                memcpy(cached,want,sizeof cached);frame=g_drawFrameSerial;
                revision=g_liveryObjectRevision;count=g_objects.size();
            }
        }
    }
    for (std::map<std::string, int>::const_iterator it = g_liveryOf.begin();
         it != g_liveryOf.end(); ++it)
        if (it->second >= 0 && it->second < LIVERY_COUNT) want[it->second] = true;
}

/* Faction use is resolved once per colour, including every live owner in the engine
   snapshot, not just the camera. A captured building takes its receiving house's
   colour and ActLike. A sidecar texture needs only the actually used atlas family. */
unsigned livery_colour_factions(int colour)
{
    unsigned flags = 0;
    /* The lobby-to-engine house join persists after the last live unit dies, so a
       lazily resident wreck keeps its owner's faction too. */
    for (const auto& seat : g_liveryOf) {
        const auto faction = g_liveryFactionOf.find(seat.first);
        if (seat.second == colour && faction != g_liveryFactionOf.end()) flags |= faction->second;
    }
    for (const SimObject& o : g_objects)
        if (livery_of_house(o.house) == colour) flags |= obj_side(o) == 1 ? 2u : 1u;
    return flags;
}

bool g_ebldLetGo = false;
bool g_liveryAtUpload = false;

/* One texture's livery in colour c, if it has one to build: 1 built, 0 not. */
int livery_build_one(PackTex& tx, int c, std::vector<unsigned char>& out, long* npx,
                            bool faction)
{
    const int slot = team_livery_slot(c);
    if (c < 0 || c >= LIVERY_COUNT || (!faction && slot < 2)) return 0;
    if (faction && tx.gl_faction[c]) return 0;
    if (!faction && slot >= 2 && slot <= 8 && tx.gl_extra[slot - 2]) return 0;
    if (faction && tx.faction.empty()) return 0;
    /* A RED ALERT BUILDING TEXTURE WHOSE DECODES WERE LET GO once its liveries were
       painted (ebld_mod.h livery_copies_release, only while memory is short) is decoded
       again from its file, by the same code that decoded it for its upload, so a colour
       first seen afterwards is painted from the same texels; livery_build_range lets the
       decode go again once the colours are painted. A file that cannot be read back, or
       no room for the decode, leaves the colour in its side's look, as a sheet with no
       room does below. */
    if (tx.gdi.empty() && tx.redecodable && !ebld_redecode_painted(tx)) return 0;
    /* a remastered building's masked texture keeps its GDI look and its mask and no Nod
       decode (ebld_mod.h); every other texture needs both decodes */
    const bool masked = !tx.mask.empty() && tx.mask.size() * 4 == tx.gdi.size();
    if (!masked && (tx.nod.empty() || tx.gdi.size() != tx.nod.size())) return 0;
    /* (painted already off the frame: the masked rule and the bleed below are skipped) */
    bool prePainted = false;
    for (size_t k = 0; masked && !faction && !prePainted && k < g_liveryPre.size(); k++)
        if (g_liveryPre[k].tx == &tx && g_liveryPre[k].colour == c
            && g_liveryPre[k].px.size() == tx.gdi.size()) {
            out.swap(g_liveryPre[k].px);
            *npx += g_liveryPre[k].n;
            prePainted = true;
        }
    /* START FROM THE GDI DECODE, not the base one: only its texels are on the
       ramp KEY_BAND names, and every texel the two tables agree on is left
       untouched, which is 98.94% of the sheet. Alpha is never written, so a
       cut-out border stays a cut-out border. */
    if (!prePainted) out = tx.gdi;
    if (faction)
        for (const LiveryFactionTexel& q : tx.faction)
            memcpy(&out[(size_t)q.pixel * 4], q.rgba, 4);
    /* A REMASTERED BUILDING'S TEXTURE carries its own mask and is painted by the
       lab's rule (livery_recolour above); every other texture takes the loop
       below, unchanged. Alpha is never written on either path. */
    size_t fp = 0;
    for (size_t p = 0, q = 0; masked && !prePainted && p + 3 < out.size(); p += 4, q++) {
        int m = tx.mask[q];
        if (faction && fp < tx.faction.size() && tx.faction[fp].pixel == q)
            m = tx.faction[fp++].mask;
        if (!m || (faction && c == 0)) continue;  /* the approved Gold atlas is identity */
        unsigned char paint[4]; memcpy(paint, &out[p], 4);
        livery_recolour(paint, m, c, &out[p]);
        (*npx)++;
    }
    for (size_t p = 0; !masked && p + 3 < out.size(); p += 4) {
        if (tx.nod[p]     == tx.gdi[p]
         && tx.nod[p + 1] == tx.gdi[p + 1]
         && tx.nod[p + 2] == tx.gdi[p + 2])
            continue;
        const int k = livery_ramp_k(tx.gdi[p], tx.gdi[p + 1], tx.gdi[p + 2]);
        out[p]     = LIVERY_BAND[c][k][0];
        out[p + 1] = LIVERY_BAND[c][k][1];
        out[p + 2] = LIVERY_BAND[c][k][2];
        (*npx)++;
    }
    /* The same bleed the two shipped decodes get, for the same reason, and it
       has to happen HERE because the copy this was built from was taken before
       theirs. */
    if (!prePainted) fx_bleed_rgba(&out[0], tx.w, tx.h, 4);
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    if (tx.mips) {
        /* a remastered building's atlas is mipmapped (gl_upload_mips), its liveries too */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl_upload_mips(&out[0], tx.w, tx.h);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, fx_filter_mode(GL_NEAREST));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, fx_filter_mode(GL_NEAREST));
        fx_filter_note(id, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tx.w, tx.h, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &out[0]);
    }
    if (faction) tx.gl_faction[c] = id;
    else tx.gl_extra[slot - 2] = id;
    if (tx.redecodable && !g_liveryAtUpload) memledger_add("late_liveries", 1, MEMLEDGER_COUNT);
    if (tx.redecoded) memledger_add("redecode_liveries", 1, MEMLEDGER_COUNT);
    return 1;
}

/* Build only seated player colours. Gold reuses the approved Gold texture; light blue
   gets its own sheet rather than the faction-dependent campaign Nod decode. Sparse
   faction overrides are built only where a seated Nod house can use them. */
void livery_build(void)
{
    if (!g_teamColours || (!g_raModule && g_liveryOf.empty())) return;
    bool want[LIVERY_COUNT];
    livery_wanted(want);
    std::vector<unsigned char> out;
    for (int c = g_raModule ? 2 : 0; c < LIVERY_COUNT; c++) {
        if (!want[c]) continue;
        int ntex = 0;
        long npx = 0;
        const unsigned factions = g_raModule ? 1u : livery_colour_factions(c);
        const bool factionWanted = (factions & 2u) != 0;
        const bool genericWanted = (factions & 1u) != 0;
        for (size_t i = 0; i < g_pack.tex.size(); i++) {
            if (c != 0 && (g_pack.tex[i].faction.empty() || genericWanted || !factionWanted))
                ntex += livery_build_one(g_pack.tex[i], c, out, &npx);
            if (factionWanted)
                ntex += livery_build_one(g_pack.tex[i], c, out, &npx, true);
        }
        fprintf(stderr, "TEAMCOLOUR|livery|colour=%d|%s|textures=%d|texels=%ld\n",
                c, LIVERY_NAME[c], ntex, npx);
    }
    g_liveryLive = true;
}

/* The same, for pack textures [a, b) uploaded after livery_build ran (see g_liveryLive):
   the remastered buildings' textures, which arrive the first time one is drawn.
   A SHEET THERE IS NO ROOM FOR IS LEFT UNBUILT: its colour wears the side's own look,
   which is where livery_texture falls back for any colour without a sheet, and the game
   goes on. Copying a 2048 atlas to paint it asks for 16 MB in one piece, which is among
   the largest requests made in play and so among the first refused when memory runs
   short. OPENCNC3D_LIVERY_ALLOC_OK=0 refuses every one, to test that path. */
void livery_build_range(size_t a, size_t b)
{
    if (!g_liveryLive || !g_teamColours || (!g_raModule && g_liveryOf.empty())) return;
    bool want[LIVERY_COUNT];
    livery_wanted(want);
    std::vector<unsigned char> out;
    try {
        if (!mesh_perf_switch("OPENCNC3D_LIVERY_ALLOC_OK")) throw std::bad_alloc();
        for (int c = g_raModule ? 2 : 0; c < LIVERY_COUNT; c++) {
            if (!want[c]) continue;
            int ntex = 0;
            long npx = 0;
            const unsigned factions = g_raModule ? 1u : livery_colour_factions(c);
            const bool factionWanted = (factions & 2u) != 0;
            const bool genericWanted = (factions & 1u) != 0;
            for (size_t i = a; i < b && i < g_pack.tex.size(); i++) {
                if (c != 0 && (g_pack.tex[i].faction.empty() || genericWanted || !factionWanted))
                    ntex += livery_build_one(g_pack.tex[i], c, out, &npx);
                if (factionWanted)
                    ntex += livery_build_one(g_pack.tex[i], c, out, &npx, true);
            }
            if (ntex)
                fprintf(stderr, "livery: colour=%d|%s|late textures=%d|texels=%ld\n",
                        c, LIVERY_NAME[c], ntex, npx);
        }
    } catch (const std::bad_alloc&) {
        /* (said once: Red Alert asks again on every frame a structure is drawn) */
        static bool said = false;
        if (!said) {
            said = true;
            fprintf(stderr, "livery: no memory left to paint textures %zu..%zu; a colour "
                            "without its sheet wears its side's look\n", a, b);
            address_space_note("livery");
        }
    }
    /* (while Red Alert's buildings let their decodes go, a texture decoded again above lets
       the decode go again now its colours are painted, as does one that kept its decodes
       while a colour was unpainted) */
    if (g_raModule && g_ebldLetGo)
        for (size_t i = a; i < b && i < g_pack.tex.size(); i++)
            if (g_pack.tex[i].redecodable && !g_pack.tex[i].gdi.empty())
                livery_copies_release(g_pack.tex[i], want);
}

/* THE SAME PLAYER LIVERIES FOR THE 1995 INFANTRY SHEETS, which livery_build above cannot
   reach: a man is a billboard out of dosinfantry.pack and the loop up there walks the
   MISSION pack. That asymmetry is the whole of the symptom this fixes -- two seats on the
   same side fielded pixel-identical riflemen while their tanks and their buildings
   already wore their own colour.

   THE BAND IS AN INDEX RANGE, WHICH IS WHY THIS IS EXACT AND THE MESH VERSION IS NOT.
   The 1995 uniform is palette entries 176..191 and nothing else (house.cpp:2186 remaps
   that range and only that range), the pack keeps its frames as 8-bit indices, and the
   pack's own palette holds the identity gold there -- entry 176+k is (244,212,120),
   (220,188,104), (196,168,92) ... which is LIVERY_BAND row 0 entry for entry. So step k
   is known outright and there is no nearest-luminance guess of the kind livery_ramp_k has
   to make for the building accents.

   AND IT IS THE SAME COLOUR THE MESHES GET. LIVERY_BAND is one table, and the cartridge's
   GDI body ramp is the DOS gold ramp quantised to RGBA5551 (DOS 176 is (244,212,120)
   against the ROM's (246,213,123)), so a red seat's rifleman and a red seat's tank come
   out of the same sixteen colours rather than out of two tables that resemble each other.

   ONLY THE STRIPS THAT ARE A UNIFORM GET A COPY: row 0 of every anim whose two house rows
   point at different strips. A type whose rows agree is not wearing one, and repainting it
   would be wrong, not merely wasteful -- the civilians and the three named characters have
   texels in 176..191 as skin and clothing, which the 1995 game did not remap either, and
   recolouring those would turn a fleeing civilian into a soldier. The rows are compared
   slot by slot, so a type that shares one anim and varies another is handled per anim.

   COST, measured on the shipping pack: 102 of its 397 strips qualify, 1.43 M texels, so
   5.5 MB on the card per colour and at most 33 MB with all six in play. That is thirty
   times what the mesh liveries cost and it is why this is a desktop-only feature; the
   fixed-function tier keeps the pack's own two colourways. */
void dosinf_livery_build(void)
{
    if (!g_dosinfOn || !g_teamColours || g_liveryOf.empty()) { g_dosIdx.clear(); return; }

    bool want[LIVERY_COUNT];
    for (int c = 0; c < LIVERY_COUNT; c++) want[c] = false;
    if (g_raModule) {
        for (size_t i = 0; i < g_objects.size(); i++) {
            int c = g_objects[i].remap;
            if (c == 5) c = 6; else if (c == 6) c = 5;
            if (c >= 0 && c < LIVERY_COUNT) want[c] = true;
        }
    }
    for (std::map<std::string, int>::const_iterator it = g_liveryOf.begin();
         it != g_liveryOf.end(); ++it)
        if (it->second >= 1 && it->second < LIVERY_COUNT) want[it->second] = true;

    /* Which strips are a uniform, by the two house rows disagreeing. */
    std::vector<unsigned char> uniform(g_dosStrips.size(), 0);
    for (std::map<std::string, DosInfType>::const_iterator it = g_dosInfTypes.begin();
         it != g_dosInfTypes.end(); ++it)
        for (int a = 0; a < DA_COUNT; a++) {
            const int gr = it->second.strip[SPRH_GDI][a];
            const int nr = it->second.strip[SPRH_NOD][a];
            if (gr >= 0 && nr >= 0 && gr != nr && gr < (int)uniform.size())
                uniform[gr] = 1;
        }

    std::vector<unsigned char> rgba;
    for (int c = g_raModule ? 2 : 1; c < LIVERY_COUNT; c++) {
        if (!want[c]) continue;
        const int ci = dos_livery_index(c);
        int ntex = 0;
        long npx = 0;
        for (size_t i = 0; i < g_dosStrips.size(); i++) {
            if (!uniform[i] || i >= g_dosIdx.size() || g_dosIdx[i].empty()) continue;
            DosStrip& s = g_dosStrips[i];
            const std::vector<unsigned char>& idx = g_dosIdx[i];
            if ((size_t)s.texw * (size_t)s.texh != idx.size()) continue;
            if (s.gl_extra[ci]) {
                glDeleteTextures(1, &s.gl_extra[ci]);
                s.gl_extra[ci] = 0;
            }
            rgba.resize(idx.size() * 4);
            for (size_t p = 0; p < idx.size(); p++) {
                const unsigned v = idx[p];
                unsigned char* px = &rgba[p * 4];
                if (v == 0 || v == 4) {        /* transparent, and the DOS ghost shadow */
                    px[0] = px[1] = px[2] = px[3] = 0;
                } else if (v >= 176 && v <= 191) {
                    px[0] = LIVERY_BAND[c][v - 176][0];
                    px[1] = LIVERY_BAND[c][v - 176][1];
                    px[2] = LIVERY_BAND[c][v - 176][2];
                    px[3] = 255;
                    npx++;
                } else {
                    px[0] = g_dosPal8[v * 3];
                    px[1] = g_dosPal8[v * 3 + 1];
                    px[2] = g_dosPal8[v * 3 + 2];
                    px[3] = 255;
                }
            }
            /* The same bleed, the same GL_NEAREST, the same GL_CLAMP and the same absence
               from the bilinear register that dosinf_load gives the sheet this was copied
               from. A soldier who filtered differently from his own gold twin would read
               as a different piece of art rather than as the same man in another uniform. */
            fx_bleed_rgba(&rgba[0], s.texw, s.texh, 4);
            GLuint id = 0;
            glGenTextures(1, &id);
            glBindTexture(GL_TEXTURE_2D, id);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s.texw, s.texh, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, &rgba[0]);
            s.gl_extra[ci] = id;
            ntex++;
        }
        fprintf(stderr, "TEAMCOLOUR|dosinf|colour=%d|%s|strips=%d|texels=%ld\n",
                c, LIVERY_NAME[c], ntex, npx);
    }
    g_dosIdx.clear();       /* the 8-bit source has done its job; 4.7 MB back */
}

/* Cartridge combat strips use the same paired-decode livery as their standing
   rows. Build only seated palettes, reuse one sheet per Gold strip and release the
   temporary source images on every boot, including campaigns. */
void n64inf_livery_build(void)
{
    if (!g_raModule && g_teamColours && !g_liveryOf.empty()) {
        bool want[LIVERY_COUNT]; livery_wanted(want);
        std::vector<unsigned char> out;
        for (const auto& item : g_n64InfTypes) for (int a = 0; a < N64A_COUNT; a++) {
            const int gr = item.second.strip[SPRH_GDI][a], nr = item.second.strip[SPRH_NOD][a];
            if (gr < 0 || nr < 0 || gr == nr || gr >= (int)g_n64Strips.size() || nr >= (int)g_n64Strips.size()) continue;
            N64InfStrip& g = g_n64Strips[gr]; const N64InfStrip& n = g_n64Strips[nr];
            if (g.texw != n.texw || g.texh != n.texh || g.frames != n.frames || g.facings != n.facings
                || g.fw != n.fw || g.fh != n.fh || g.rgba.size() != n.rgba.size() || g.rgba.empty()) continue;
            bool alpha = true;
            for (size_t q = 3; q < g.rgba.size(); q += 4)
                if (g.rgba[q] != n.rgba[q]) { alpha = false; break; }
            if (!alpha) continue;
            PackTex tx; tx.w = g.texw; tx.h = g.texh; tx.gdi = g.rgba; tx.nod = n.rgba;
            memset(tx.gl_extra, 0, sizeof tx.gl_extra);
            for (int c = 1; c < LIVERY_COUNT; c++) if (want[c]) {
                const int i = dos_livery_index(c);
                if (g.gl_livery[i]) continue;
                long px = 0;
                if (livery_build_one(tx, c, out, &px)) g.gl_livery[i] = tx.gl_extra[team_livery_slot(c)-2];
            }
        }
    }
    for (N64InfStrip& s : g_n64Strips) std::vector<unsigned char>().swap(s.rgba);
}

/* Which livery this object draws through. The two-livery answer -- 1 GDI, 0 everyone else
   -- is still exactly what a campaign gets, and still what any object whose house has no
   player colour gets. */
int mesh_house(const SimObject& o)
{
    /* RA's remap is exported per object, including country colours and captures.
       Its grey and blue rows are the reverse of C&C's PlayerColorType order. */
    if (g_raModule && o.remap >= 0 && o.remap < LIVERY_COUNT)
        return livery_slot(o.remap == 5 ? 6 : o.remap == 6 ? 5 : o.remap);
    const int c = livery_of_house(o.house);
    if (c >= 0) return team_livery_slot(c) | ((!g_raModule && obj_side(o) == 1) ? 16 : 0);
    return obj_is_gdi(o);
}

void house_colour(const SimObject& o, float* r, float* g, float* b)
{
    /* Neutral and civilian stay keyed on the house itself: a skirmish never creates them,
       and their side field is not a faction. */
    if (!strcmp(o.house, "Neutral")) { *r = 0.78f; *g = 0.76f; *b = 0.70f; return; }
    /* THE PLAYER'S OWN COLOUR WHERE THERE IS ONE. Step 2 of the ramp, because that is the
       entry the lobby's swatch table is built on (doslobby.c SK_PLAYER_COLOUR, the "band
       178" column), so the rally flag on the field and the square on the setup screen are
       ONE colour rather than two that resemble each other. Outside a skirmish the lookup
       misses and the side test below answers exactly as it always has. */
    {
        const int c = livery_of_house(o.house);
        if (c >= 0) {
            *r = (float)LIVERY_BAND[c][2][0] / 255.0f;
            *g = (float)LIVERY_BAND[c][2][1] / 255.0f;
            *b = (float)LIVERY_BAND[c][2][2] / 255.0f;
            return;
        }
    }
    const int side = obj_side(o);
    if (side == 0) { *r = 0.95f; *g = 0.82f; *b = 0.30f; return; }
    if (side == 1) { *r = 0.86f; *g = 0.20f; *b = 0.16f; return; }
    if (side == 2) { *r = 0.78f; *g = 0.76f; *b = 0.70f; return; }
    *r = 0.55f; *g = 0.55f; *b = 0.90f;
}

void soldier_seat_cloth(int seat, float* cloth)
{
    static float cache[LIVERY_COUNT][3];
    static bool have[LIVERY_COUNT];
    if (seat < 0 || seat >= LIVERY_COUNT) return;
    if (!have[seat]) {
        const float wl[3] = { 0.2126f, 0.7152f, 0.0722f };
        float mean[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } }, wsum = 0.0f;
        const int rows[2] = { 0, seat };
        for (int k = 0; k < 8; k++) wsum += SOLDIER_RAMP_USE[k];
        for (int r = 0; r < 2; r++)
            for (int k = 0; k < 8; k++)
                for (int i = 0; i < 3; i++) {
                    const float s = (float)LIVERY_BAND[rows[r]][k][i] / 255.0f;
                    const float lin = s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
                    mean[r][i] += lin * SOLDIER_RAMP_USE[k] / wsum;
                }
        const float lg = wl[0] * mean[0][0] + wl[1] * mean[0][1] + wl[2] * mean[0][2];
        for (int i = 0; i < 3; i++) cache[seat][i] = mean[1][i] * M3_CLOTH_REF / lg;
        have[seat] = true;
    }
    for (int i = 0; i < 3; i++) cloth[i] = cache[seat][i];
}

void soldier_colours(const SimObject& o, float* team, float* cloth, float* amt, float* key,
                            bool enhanced)
{
    house_colour(o, &team[0], &team[1], &team[2]);
    cloth[0] = cloth[1] = cloth[2] = 1.0f;
    *amt = 0.0f;
    *key = 0.0f;
    /* Red Alert: every side's uniform in its own colour, as its sprites remap it; a model
       whose cloth mask is empty (a civilian, the Spy, the Engineer) keeps its paint */
    if (g_raModule) {
        ra_infantry_colours(o.remap, o.type, enhanced, ra_infantry_campaign_palette(),
                            team, cloth, amt);
        return;
    }
    const int side = obj_side(o);
    if (side != 0 && side != 1) return;              /* neutral, civilian: house colour, own paint */
    const int seat = livery_of_house(o.house);
    if (seat < 0)
        for (int i = 0; i < 3; i++) team[i] = SOLDIER_TEAM[side][i];
    for (int i = 0; i < 3; i++) cloth[i] = SOLDIER_CLOTH[side][i];
    *amt = SOLDIER_CLOTH_AMT[side];
    /* A SKIRMISH SEAT'S REMASTERED SOLDIERS WEAR THE SEAT'S COLOUR, as the 1995 sprites
       do: their uniform is the remap ramp, palette entries 176..191. The remastered
       soldiers carry no team mask on the body, only the cloth mask, so the side's cloth
       alone left every seat's soldiers in GDI tan or Nod black: measured, a red seat's
       Minigunner and Engineer showed no red at all and could not be told from an orange
       seat's. Gold is the colour the uniform was painted in and keeps the paint; every
       other seat's cloth is soldier_seat_cloth's. The 1995 remap touched only the ramp,
       so the Engineer's white vest stayed white on every seat; his cloth mask covers the
       vest, and the key (the shader's uClothKey) keeps the mask's neutral paint, measured
       to keep the vest pale where it would otherwise take the seat's colour. The other 3D
       soldier set (not the remastered one) has a team mask on its plates and keeps the
       side's cloth, as before. */
    if (!enhanced) return;
    if (seat > 0 && seat < LIVERY_COUNT) {
        soldier_seat_cloth(seat, cloth);
        *amt = 1.0f;
        *key = 1.0f;
    } else if (seat == 0)
        *amt = 0.0f;
}

int g_camMode = CAM_N64;
float g_camAtYFree = -1.0e9f;

float cam_ground_y(float wx, float wz)
{
    static float kx = 1e30f, kz = 1e30f, kc = 1e30f, kv = 0.0f;
    static int   kw = -1, kh = -1;
    const float centre = terrain_y(wx, wz);
    if (wx == kx && wz == kz && centre == kc && g_gridW == kw && g_gridH == kh) return kv;
    const float loX = 0.0f, loZ = 0.0f;
    const float hiX = (float)g_gridW - 0.001f, hiZ = (float)g_gridH - 0.001f;
    double sum = 0.0, wsum = 0.0;
    const int n = (int)(CAM_GROUND_R / CAM_GROUND_STEP);
    for (int j = -n + 1; j <= n - 1; j++) {
        const float dz = (float)j * CAM_GROUND_STEP;
        const double wzt = 1.0 - fabs((double)dz) / CAM_GROUND_R;
        float sz = wz + dz; sz = sz < loZ ? loZ : sz > hiZ ? hiZ : sz;
        for (int i = -n + 1; i <= n - 1; i++) {
            const float dx = (float)i * CAM_GROUND_STEP;
            const double w = wzt * (1.0 - fabs((double)dx) / CAM_GROUND_R);
            float sx = wx + dx; sx = sx < loX ? loX : sx > hiX ? hiX : sx;
            sum += w * (double)terrain_y(sx, sz);
            wsum += w;
        }
    }
    kx = wx; kz = wz; kc = centre; kw = g_gridW; kh = g_gridH;
    kv = wsum > 0.0 ? (float)(sum / wsum) : centre;
    return kv;
}

float g_dist = N64_DIST_DEF;
float g_zoom = 0.0f;
bool g_startDistCLI = false, g_startZoomCLI = false;
float g_startDist = N64_DIST_DEF, g_startZoom = 0.0f;
float g_camYaw   = 0.0f;
float g_camPitchFree = -1.0f;

float n64_pitch(void)         /* radians, positive = looking down */
{
    if (g_camPitchFree >= 0.0f) return g_camPitchFree;
    /* THE ISOMETRIC TILT: a fixed angle from the dial, floored just above half the field
       of view so the horizon never crosses the screen (a frame with sky in it has no
       ground under its top corners: the terrain cull gives up and every cell draws, and
       the camera cage collapses to the map's centre). 0 keeps the console's own lerp. */
    if (cam_option_active() && g_fx.iso_pitch > 0.0f) {
        float deg = g_fx.iso_pitch;
        const float floorDeg = cam_fovy_deg() * 0.5f + 2.0f;
        if (deg < floorDeg) deg = floorDeg;
        return deg * (float)M_PI / 180.0f;
    }
    /* NORMALISED ON THE CARTRIDGE'S RANGE AND CLAMPED TO IT. The two pitches are the
       ROM's endpoints, so out in OUR extra range the lerp would be extrapolating a tilt
       the console never had. It holds at N64_PITCH_AT_FAR instead, which makes the extra
       range a pure dolly back. For every distance the cartridge itself allowed t is
       already <= 1, so this returns exactly the bits it always returned. */
    float t = (g_dist - N64_DIST_MIN) / (N64_DIST_MAX - N64_DIST_MIN);
    if (t > 1.0f) t = 1.0f;
    if (t < 0.0f) t = 0.0f;       /* Enhanced's closer range: hold the nearest tilt */
    return N64_PITCH_AT_NEAR + (N64_PITCH_AT_FAR - N64_PITCH_AT_NEAR) * t;
}

double g_run_seconds = 0.0;
double g_autoesc = 0.0;
double g_autoabort = 0.0;
bool   g_autoplay = false;
bool g_autorestate = false;
int  g_autorestateStep = 0;
const char* g_autorestateShot = NULL;
bool g_grabNextFrame = false;
bool g_autoload = false;
int  g_autoloadStep = 0;
bool g_autosave = false;
int  g_autosaveStep = 0;
double g_camflip = 0.0;
const char* g_pressKey = NULL;
int g_playTicks = 0;
int g_resizeW = 0, g_resizeH = 0;
int g_confinePointer = 1;
int g_confineTest = 0;
int g_audioDeviceTest = 0;
int g_autoplayFails = 0;
bool g_edgePlay = false;
int  g_edgePlayFails = 0;
int  g_hiDpi = 0;
int  g_hiDpiOff = 0;

/* One line of a file, without its line ending: -1 when it is not the hidpi row, else the
   value it gives. *old is set to 1 for an unmarked "hidpi 1" (the old default). */
int hidpi_line_value(const char* text, size_t n, int* old)
{
    char line[512];
    if (n > sizeof line - 1) n = sizeof line - 1;
    memcpy(line, text, n);
    line[n] = 0;
    char* h = strchr(line, '#'); if (h) *h = 0;
    char key[64], val[64];
    if (old) *old = 0;
    if (sscanf(line, "%63s %63s", key, val) != 2 || strcmp(key, "hidpi")) return -1;
    if (atoi(val) && !h) { if (old) *old = 1; return FX_HIDPI_DEFAULT; }
    return atoi(val) ? 1 : 0;
}

/* A whole file as bytes, line endings untouched. False when it cannot be read. */
bool hidpi_read_all(const char* path, std::string* out)
{
    out->clear();
    FILE* f = (path && *path) ? fopen(path, "rb") : NULL;
    if (!f) return false;
    char buf[8192];
    size_t got;
    while ((got = fread(buf, 1, sizeof buf, f)) > 0) out->append(buf, got);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

/* What a file's text says: its last hidpi row, or v without one. *found is 0 for no row,
   1 for a row, 2 for a row that holds the old default. */
int hidpi_text_value(const std::string& s, int v, int* found)
{
    if (found) *found = 0;
    size_t body, next;
    for (size_t at = 0; at < s.size(); at = next) {
        hidpi_line_bounds(s, at, &body, &next);
        int old = 0;
        const int r = hidpi_line_value(s.data() + at, body - at, &old);
        if (r >= 0) { v = r; if (found) *found = old ? 2 : 1; }
    }
    return v;
}

int hidpi_wanted_at_start(const char* script, bool automated)
{
    if (g_hiDpiOff) return 0;
    if (g_hiDpi) return 1;
    /* A bare renderer run, with no preset and so no Enhanced chain, keeps the window
       pixel for pixel the size it asked for: that is the run every measuring tool that
       counts pixels on a picture was written against. */
    if (!g_fx.enabled) return 0;
    /* AN AUTOMATED RUN (a script, a shot, any hidden window) keeps the 1:1 window too, as
       the app's automated runs do: a gate's picture must not change size with the display
       the machine happens to drive, and a saved preset that carries the dial on is no
       request to measure at 2x. Only a run that asks for it in so many words gets it:
       --hidpi, or a `gfx hidpi 1` line in its own script. Settings files the script
       loads are not read for it. */
    int v = automated ? 0 : (g_fx.hidpi ? 1 : 0);
    FILE* f = script ? fopen(script, "r") : NULL;
    if (f) {
        char line[600];
        while (fgets(line, sizeof line, f)) {
            char verb[32], a[512], b[64];
            const int n = sscanf(line, "%31s %511s %63s", verb, a, b);
            if (!automated && n >= 2 && !strcmp(verb, "gfxload")) v = hidpi_cfg_key(a, v);
            else if (n == 3 && !strcmp(verb, "gfx") && !strcmp(a, "hidpi")) v = atoi(b) ? 1 : 0;
        }
        fclose(f);
    }
    return v;
}

void push_motion(float col, float row, float sx, float sy)
{
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = SDL_MOUSEMOTION;
    e.motion.which = AP_WHICH;
    e.motion.x = (int)(col / (sx > 0.0f ? sx : 1.0f));
    e.motion.y = (int)(row / (sy > 0.0f ? sy : 1.0f));
    SDL_PushEvent(&e);
}

void push_button(Uint32 type, Uint8 button, float col, float row, float sx, float sy)
{
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.type = type;
    e.button.button = button;
    e.button.which = AP_WHICH;
    e.button.state = (type == SDL_MOUSEBUTTONDOWN) ? SDL_PRESSED : SDL_RELEASED;
    e.button.clicks = 1;
    e.button.x = (int)(col / (sx > 0.0f ? sx : 1.0f));
    e.button.y = (int)(row / (sy > 0.0f ? sy : 1.0f));
    SDL_PushEvent(&e);
}

bool g_clip_to_map = true;
bool g_grid = false;
bool g_clamp_camera = true;
float g_bbRight[3], g_bbUp[3];
float g_bbBuiltYaw = 0.0f, g_bbBuiltPitch = -1.0f;

void compute_billboard_basis(void)
{
    if (g_camMode == CAM_N64) {
        const float p = n64_pitch();
        g_bbBuiltYaw = g_camYaw; g_bbBuiltPitch = p;
        if (g_camYaw == 0.0f) {
            g_bbRight[0] = 1.0f;  g_bbRight[1] = 0.0f;     g_bbRight[2] = 0.0f;
            g_bbUp[0]    = 0.0f;  g_bbUp[1]    = cosf(p);  g_bbUp[2]    = -sinf(p);
            return;
        }
        /* YAWED: the same two vectors turned about the world's vertical. set_camera
           applies Ry(yaw) to the world before the pitch, so the camera's right in world
           terms is Ry(-yaw) of +X and its up is Ry(-yaw) of (0, cos p, -sin p); the
           CAM_ORTHO form below is this same algebra with its fixed yaw. The zero branch
           above is kept verbatim so Classic never moves by a bit. */
        const float y = g_camYaw;
        g_bbRight[0] = cosf(y);  g_bbRight[1] = 0.0f;    g_bbRight[2] = sinf(y);
        g_bbUp[0] = sinf(p) * sinf(y);
        g_bbUp[1] = cosf(p);
        g_bbUp[2] = -sinf(p) * cosf(y);
        return;
    }
    const float p = PITCH_DEG * (float)M_PI / 180.0f;
    const float y = YAW_DEG * (float)M_PI / 180.0f;
    g_bbRight[0] = cosf(y);  g_bbRight[1] = 0.0f;    g_bbRight[2] = sinf(y);
    g_bbUp[0] = sinf(p) * sinf(y);
    g_bbUp[1] = cosf(p);
    g_bbUp[2] = -sinf(p) * cosf(y);
}

/* Writes the row's yaw into the camera. Called every frame ahead of the clamp, so a
   picktest sweep or an editor release that zeroed g_camYaw cannot leave Isometric
   looking Classic, and called from the dialog, the panel and the gfx verb so a turn or
   a tilt is instant, before any pick. The editor's free camera owns the yaw while it is
   engaged (edit_cam_begin sets g_camAtYFree) and CAM_ORTHO has its own fixed yaw and
   ignores this one, so both are left alone. The billboard basis is the one cache of the
   pitch and the yaw (the field of view and the distance are read live by set_camera
   and the inverse), so it is rebuilt whenever the pair it was built from moved and not
   otherwise: under Classic this runs every frame and touches nothing. A stale basis
   puts the infantry cards and their pick silhouettes at odds with the drawn quads. */
void cam_apply_option(void)
{
    if (g_camMode != CAM_N64) return;
    if (g_camAtYFree > -1.0e8f) return;
    const float want = cam_option_yaw();
    if (g_camYaw != want) g_camYaw = want;
    const float p = n64_pitch();
    if (g_camYaw != g_bbBuiltYaw || p != g_bbBuiltPitch) compute_billboard_basis();
}
