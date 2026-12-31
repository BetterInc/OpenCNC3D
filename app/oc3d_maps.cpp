/* oc3d_maps.cpp -- part of the program in opencnc3d.cpp.
 *  The maps and missions that are installed: Special Ops, user maps, skirmish maps, saved games. */
#include "oc3d_internal.h"
#include "map_import.h"
#include "../game/brain_path.h"

namespace oc3d {

std::vector<SpecOp> g_specops;
std::vector<DO_Mission> g_specopsRows;
std::vector<SpecOp> g_skirmish;
std::vector<SK_Map> g_skirmishMaps;

/* THE TITLES THE MISSION FILES DO NOT CARRY.
 *
 * Fifteen of the twenty-eight Special Ops scenarios ship a [Basic] Name= and are read
 * straight out of the file. The other thirteen do not, and the first pass showed their
 * scenario code instead. Real names are wanted here, and these are what the evidence
 * supports -- each row says WHY, so a wrong one can be argued with rather than trusted.
 *
 * PROVEN FROM THE CARTRIDGE'S OWN TEXT BANK at ROM 0x960A4D..0x960EB2, which holds four
 * console-exclusive briefings in plain ASCII, and from its Special Ops roster, the pointer
 * array at ROM 0x21B260: {SCG30EA, SCG90EA, SCB21EA, SCB22EB}, two missions for each side.
 * The cartridge numbers them per side; its menu strings are "SPECIAL OPS 1" and "SPECIAL
 * OPS 2" (ROM 0x22384C), so GDI has a 1 and a 2 and so does Nod:
 *   SCG30EA  the mission INI's [Briefing] is the SAME TEXT as the bank's GDI briefing at
 *            0x960C89 ("Nod is experimenting on civilians using Tiberium ... take out the
 *            SAM sites ... the Obelisk ... the BioResearch"). Exact match, so this is the
 *            first console GDI mission and nothing else.
 *   SCB22EB  the ROM carries a briefing keyed to it -- the symbol table at 0x1B7ED0 lists
 *            TXT_SCB22EB_1..9, and only four scenarios in the whole ROM have such symbols.
 *            The bank's Nod briefing at 0x960A4D is a commando sent to lift nuclear
 *            components from a crate while the other troops raid a village as a diversion;
 *            SCB22EB's own layout is ten village buildings, eight civilians and a commando
 *            summoned by trigger rather than placed. Matched on content. It is Nod's second.
 *   SCG99EA  the cartridge's SCG90EA, GDI's second, installed under the ROM's own key for
 *            its text because the code SCG90EA is the renderer's Test Map here. Its INI
 *            opens "Scenario 99 control for house GoodGuy" and names Brief=GDI90, whose
 *            briefing script loads TXT_SCG99EA_1..9: the bank's fourth briefing ("Our top
 *            Commando has been intercepted ... get an engineer into it at all costs"). The
 *            layout agrees: a Nod base of four Obelisks and twelve SAM sites round a
 *            Technology Center whose trigger wins the mission when it is captured and loses
 *            it when it is destroyed. The engine names scg90ea beside scg30ea as an N64
 *            mission (scenarioini.cpp, the build-level rule).
 *
 * BY SCENARIO-CODE CONVENTION, which the C&C community uses consistently for the five
 * PlayStation-era extra missions and which the cartridge reuses:
 *   SCG60EA/61EA/62EA  GDI Special Ops one, two and three
 *   SCB60EA/61EA       Nod Special Ops one and two
 * The cartridge's own menu strings for these are literally "SPECIAL OPS 1" and
 * "SPECIAL OPS 2" (ROM 0x22384C), so the wording here is the cartridge's, not ours.
 *
 * NOT MISSIONS AT ALL, and saying so is more use than inventing a title:
 *   SCG73EA  the ROM's own table at 0x223B00 labels it DYNAMIC
 *   SCB70EA  the same table at 0x223B60 labels it STATIC
 *   SCG32EA  byte-for-byte the same layout as SCG73EA -- 142 structures, 20 village
 *            buildings, 60 civilians, ten commandos and ten engineers. A kitchen-sink map.
 *   SCG71EB  Brief=GDI3, Win=BOMBAWAY: GDI 3's briefing and flow on a different layout
 *   SCG72EA  Brief=GDI1, Action=LANDING, Win=CONSYARD, Percent=0: the same for GDI 1
 *
 * NOD'S FIRST, SCB21EA, is the roster's third entry. Its INI's own Name= is "Eviction
 * Notice", the title the 1996 Covert Operations disc gave its scenario 21, but the copy
 * installed here is the cartridge's DESERT map and the engine treats a desert scenario 21
 * as the N64 one (dllinterface.cpp). So it is filed with the cartridge's extras as Nod's
 * "N64 Special Ops 1", beside GDI's two, and that title overrides its Name= (see
 * SPECOP_TITLE_OVERRIDES). */
static const struct { const char* scen; const char* name; } SPECOP_TITLES[] = {
    /* The Funpark missions carry no Name= either; 1995 never showed them in a list,
       only played them in order behind the funpark switch, so they are numbered. */
    { "SCJ01EA", "Funpark 1" },
    { "SCJ02EA", "Funpark 2" },
    { "SCJ03EA", "Funpark 3" },
    { "SCJ04EA", "Funpark 4" },
    { "SCJ05EA", "Funpark 5" },
    { "SCG30EA", "N64 Special Ops 1" },
    { "SCB21EA", "N64 Special Ops 1" },
    { "SCG99EA", "N64 Special Ops 2" },
    { "SCB22EB", "N64 Special Ops 2" },
    { "SCG60EA", "Special Ops 1" },
    { "SCG61EA", "Special Ops 2" },
    { "SCG62EA", "Special Ops 3" },
    { "SCB60EA", "Special Ops 1" },
    { "SCB61EA", "Special Ops 2" },
    { "SCG32EA", "Test Map: Dynamic" },
    { "SCG73EA", "Test Map: Dynamic" },
    { "SCB70EA", "Test Map: Static" },
    { "SCG71EB", "GDI 3 Variant" },
    { "SCG72EA", "GDI 1 Variant" },
};

/* The rows whose table title wins over the file's own Name=: the cartridge mission whose
   INI still carries the Covert Operations disc's title for the same scenario number. */
static const char* const SPECOP_TITLE_OVERRIDES[] = { "SCB21EA" };

static bool specop_title_overrides(const char* scen)
{
    for (size_t i = 0; i < sizeof SPECOP_TITLE_OVERRIDES / sizeof SPECOP_TITLE_OVERRIDES[0]; i++)
        if (!strcmp(SPECOP_TITLE_OVERRIDES[i], scen)) return true;
    return false;
}

static const char* specop_title(const char* scen)
{
    for (size_t i = 0; i < sizeof SPECOP_TITLES / sizeof SPECOP_TITLES[0]; i++)
        if (!strcmp(SPECOP_TITLES[i].scen, scen))
            return SPECOP_TITLES[i].name;
    return NULL;
}


static const char* const SPECOP_COVERT[] = {
    "SCG22EA", "SCG23EA", "SCG36EA", "SCG38EA", "SCG40EA", "SCG41EA", "SCG50EA",
    "SCB20EA", "SCB30EA", "SCB31EA", "SCB32EA", "SCB33EA", "SCB35EA",
    "SCB37EA"
};
static const char* const SPECOP_TEST[] = {
    "SCG32EA", "SCG71EB", "SCG72EA", "SCG73EA", "SCG74EA", "SCB70EA", "SCG90EA"
};

static int specop_group(const char* scen)
{
    size_t i;
    if (scen[2] == 'J') return SPECOP_G_FUNPARK;
    for (i = 0; i < sizeof SPECOP_COVERT / sizeof SPECOP_COVERT[0]; i++)
        if (!strcmp(SPECOP_COVERT[i], scen)) return SPECOP_G_COVERT;
    for (i = 0; i < sizeof SPECOP_TEST / sizeof SPECOP_TEST[0]; i++)
        if (!strcmp(SPECOP_TEST[i], scen)) return SPECOP_G_TEST;
    return SPECOP_G_N64;
}

/* THE TEST MAP. GDI 1's terrain with a different object layout and a full build list,
   so it has no pack of its own and borrows SCG01EA's. It used to be a main menu button
   of its own; it is the last row of this list now. Offered only when its INI and the
   pack it borrows are both installed, the rule every other row follows. Its code is the
   cartridge's code for GDI's second N64 Special Ops mission, which is therefore
   installed as SCG99EA. */
#define SPECOP_TESTMAP_PACK "SCG01EA.pack"
#define SPECOP_TESTMAP_NAME "Test Map"

/* GDI'S SECOND N64 SPECIAL OPS, under the code it is installed as (see SPECOP_TITLES).
   The probe below stops short of the 90s, so it is added by name, and placed straight
   after GDI's first so the section reads in the cartridge's order. */
#define SPECOP_GDI_N64_2      "SCG99EA"
#define SPECOP_GDI_N64_2_PACK "SCG99EA.pack"
#define SPECOP_GDI_N64_1      "SCG30EA"

static std::string specop_ini_name(const char* dir, const char* scen)
{
    char path[1024];
    snprintf(path, sizeof path, "%s%s.INI", dir ? dir : "missions/", scen);
    FILE* f = fopen(path, "rb"); if (!f) return std::string();
    char line[1024]; bool basic = false; std::string out;
    while (fgets(line, sizeof line, f)) {
        char* p = line; while (*p == ' ' || *p == '\t') ++p;
        if (*p == '[') { basic = !strncasecmp(p, "[Basic]", 7); continue; }
        if (!basic || strncasecmp(p, "Name", 4)) continue;
        p += 4; while (*p == ' ' || *p == '\t') ++p;
        if (*p++ != '=') continue;
        while (*p == ' ' || *p == '\t') ++p;
        char* end = strpbrk(p, "\r\n;"); if (end) *end = 0;
        out = p;
        while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
        break;
    }
    fclose(f); return out;
}

/* GENERATED, not read off the directory. The scenario code space is small and fully
   known -- SC[GB] nn [EW] [ABC] -- so the list is built by probing every name in it,
   which needs nothing but fopen. A readdir would have been shorter and would have
   dragged dirent.h into the one program that also has to compile for Windows 98 with a
   freestanding mingw; there is no reason to spend the portability on 840 fopens of a
   file that is not there. It also fixes the order by construction: ascending within a
   section, the same on every machine.

   The list is then FILED into five sections, each under a heading row, in this order:
   GDI COVERT OPERATIONS, GDI SPECIAL OPS, NOD COVERT OPERATIONS, NOD SPECIAL OPS, TEST
   MAPS. A section with nothing in it gets no heading. The Test Map is appended to the
   last section after every probed row, so it is the last row whatever else is
   installed. g_specops and g_specopsRows stay one to one, headings included, so the
   index the list screen hands back reads the same entry in both. */
static void specops_add_row(std::vector<SpecOp>& out, const char* dir, const char* code,
                            const char* pack, const char* fixed_name)
{
    char path[512];
    FILE* f;
    snprintf(path, sizeof path, "%s%s.INI", dir && *dir ? dir : "missions/", code);
    f = fopen(path, "rb");
    if (!f) return;
    fclose(f);
    /* No pack, no row: a mission the player can select and cannot play is worse than
       one that is not offered. */
    f = fopen(pack, "rb");
    if (!f) return;
    fclose(f);
    SpecOp so;
    so.scen = code;
    so.pack = pack;
    so.name = fixed_name ? std::string(fixed_name) : specop_ini_name(dir, code);
    /* The file's own Name= wins; the table only fills the gaps, except for the rows
       SPECOP_TITLE_OVERRIDES names. */
    if (so.name.empty() || (!fixed_name && specop_title_overrides(code))) {
        const char* t = specop_title(code);
        if (t) so.name = t;
    }
    so.group = specop_group(code);
    out.push_back(so);
}

const char* theater_donor_pack(const char* path);
void specops_scan(const char* dir)
{
    static const char SIDE[2] = { 'G', 'B' };
    static const char WEST[2] = { 'E', 'W' };
    int s, n, w, v;
    std::vector<SpecOp> found;

    g_specops.clear();
    g_specopsRows.clear();
    for (s = 0; s < 2; s++)
        for (n = 20; n < 90; n++)      /* 01..15 is the campaign, 90+ is the harness */
            for (w = 0; w < 2; w++)
                for (v = 0; v < 3; v++) {
                    char code[16], pack[24];
                    snprintf(code, sizeof code, "SC%c%02d%c%c", SIDE[s], n, WEST[w],
                             (char)('A' + v));
                    snprintf(pack, sizeof pack, "%s.pack", code);
                    specops_add_row(found, dir, code, pack, NULL);
                }
    {
        std::vector<SpecOp> second;
        specops_add_row(second, dir, SPECOP_GDI_N64_2, SPECOP_GDI_N64_2_PACK, NULL);
        if (!second.empty()) {
            size_t at = found.size();
            for (size_t i = 0; i < found.size(); i++)
                if (found[i].scen == SPECOP_GDI_N64_1) { at = i + 1; break; }
            found.insert(found.begin() + (std::vector<SpecOp>::difference_type)at, second[0]);
        }
    }
    /* THE FUNPARK MISSIONS. No pack of their own: each borrows its theater's (GDI 1's for
       the four temperate ones, Nod 1's for the desert SCJ02EA) and is re-skinned from its
       own .BIN and .HGT, the way a user map is. */
    for (n = 1; n <= 5; n++) {
        char code[16], ini[1024];
        snprintf(code, sizeof code, "SCJ%02dEA", n);
        snprintf(ini, sizeof ini, "%s%s.INI", dir && *dir ? dir : "missions/", code);
        const size_t before = found.size();
        specops_add_row(found, dir, code, theater_donor_pack(ini), NULL);
        if (found.size() > before) found.back().borrowed = 1;
    }
    specops_add_row(found, dir, SPECOP_TESTMAP_SCEN, SPECOP_TESTMAP_PACK,
                    SPECOP_TESTMAP_NAME);

    /* File them. The probe order above is GDI then Nod, ascending, with GDI's second N64
       mission placed after its first, so within a section the rows are already in order
       and only the membership is tested. */
    static const struct { const char* heading; int nod; int group; } SECTION[] = {
        { "GDI COVERT OPERATIONS", 0, SPECOP_G_COVERT },
        { "GDI SPECIAL OPS",       0, SPECOP_G_N64 },
        { "NOD COVERT OPERATIONS", 1, SPECOP_G_COVERT },
        { "NOD SPECIAL OPS",       1, SPECOP_G_N64 },
        { "FUNPARK",              -1, SPECOP_G_FUNPARK },
        { "TEST MAPS",            -1, SPECOP_G_TEST },
    };
    for (size_t k = 0; k < sizeof SECTION / sizeof SECTION[0]; k++) {
        bool any = false;
        for (size_t i = 0; i < found.size(); i++) {
            const int nod = found[i].scen[2] == 'B' ? 1 : 0;
            if (found[i].group != SECTION[k].group) continue;
            if (SECTION[k].nod >= 0 && nod != SECTION[k].nod) continue;
            if (!any) {
                SpecOp h;
                h.name = SECTION[k].heading;
                h.header = 1;
                h.group = SECTION[k].group;
                g_specops.push_back(h);
                any = true;
            }
            g_specops.push_back(found[i]);
        }
    }

    /* Built after the list is complete, because these point into its strings. */
    int missions = 0;
    for (size_t i = 0; i < g_specops.size(); i++) {
        DO_Mission r;
        memset(&r, 0, sizeof r);
        r.scen = g_specops[i].scen.c_str();
        r.name = g_specops[i].name.empty() ? NULL : g_specops[i].name.c_str();
        r.nod = (unsigned char)(g_specops[i].scen.size() > 2 && g_specops[i].scen[2] == 'B'
                                    ? 1 : 0);
        r.header = (unsigned char)(g_specops[i].header ? 1 : 0);
        if (!r.header) missions++;
        g_specopsRows.push_back(r);
    }
    printf("APP|specops|%d missions|%d rows\n", missions, (int)g_specops.size());
    fflush(stdout);
}


/* ------------------------------------------------------------------------------------
 *  USER MAPS -- the ones made in the editor.
 *
 *  Only the SINGLEPLAYER ones. A multiplayer map has no briefing and no objective, so
 *  offering it here would start a game nobody can win; those belong in the Skirmish map
 *  list, on its own tab.
 *
 *  PROBED, not read off the directory, for the same reason specops_scan is: this program
 *  has to compile for Windows 98 against a freestanding mingw, and dirent.h is not worth
 *  spending that on. The editor writes into a small known name space (USER00..USER99)
 *  precisely so this side can find them with nothing but fopen.
 *
 *  A user map carries no baked pack. It does not need one: a pack's terrain atlas is the
 *  whole THEATER's tile bank, so the map borrows a pack of its own theater and is
 *  re-skinned from its own .BIN and .HGT at boot -- which is exactly what the editor
 *  does when it makes a blank map.
 * ---------------------------------------------------------------------------------- */

/* Where the user's own maps start in g_skirmish: everything from here on is
   theirs, and the lobby's USER MAPS tab shows exactly those. */
/* WHERE THE MISSIONS ARE, remembered once.
 *
 * opt.dir is REWRITTEN when a user map is chosen, because that map lives in user_maps/.
 * Reading the mission root back out of opt.dir afterwards would therefore give
 * ".../user_maps/user_maps/" on the second visit. Every scan and every launch asks this
 * instead. */
static char g_baseDir[512] = "";

const char* base_dir(const char* fallback)
{
    if (!g_baseDir[0])
        snprintf(g_baseDir, sizeof g_baseDir, "%s",
                 fallback && *fallback ? fallback : "missions/");
    return g_baseDir;
}

/* ------------------------------------------------------------------------------ *
 *  LOADING A SAVED GAME FROM OUTSIDE THE MISSION IT WAS SAVED IN.
 *
 *  A slot records which scenario and which .pack it was saved from, and the campaign
 *  position at the time (game/dossave.h). A process can only load a slot into the
 *  mission it booted, so the shell boots THAT mission and asks game_boot to load the
 *  slot the moment the world is up (GameOpts::load_slot1). Two callers: the main menu's
 *  Load Mission, and a pause-dialog load that named another mission's slot
 *  (GAME_EXIT_LOADSLOT). Returns 1 when the slot could be described, 0 when the index
 *  no longer has it.
 *
 *  A user map's slot is booted the way User Maps boots it: the record's pack is the
 *  borrowed theater pack, the INI lives in user_maps/, and the pack is re-skinned from
 *  the map's own .BIN. The scenario name says which kind it is (USERnn).
 * ------------------------------------------------------------------------------ */
/* The Red Alert module is running (--module ra3d): set once, by the argument pass. */
int g_ra3dPreview = 0;

/* The importer always files into the matching game's private map folder. */
const char* g_importMap = NULL;
const char* g_importUi = NULL;
const char* g_importShots = NULL;
int g_importCatalog = 0;
const char* g_importTdDir = NULL;
const char* g_importRaDir = NULL;

static void import_ui_info(const mapimport::Info& in, DMS_MapImportInfo* out)
{
    memset(out, 0, sizeof *out);
    snprintf(out->name, sizeof out->name, "%s", in.name.c_str());
    snprintf(out->game, sizeof out->game, "%s", in.game.c_str());
    snprintf(out->kind, sizeof out->kind, "%s", in.recovered && in.bundle_count < 2 ? "MP: TERRAIN ONLY" : in.kind.c_str());
    snprintf(out->theater, sizeof out->theater, "%s", in.theater.c_str());
    snprintf(out->message, sizeof out->message, "%s", in.message.c_str());
    snprintf(out->scenario, sizeof out->scenario, "%s", in.scenario.c_str());
    out->width = in.width; out->height = in.height; out->starts = in.starts;
    out->preview_w = in.preview_width; out->preview_h = in.preview_height;
    if (in.preview_rgba.size() <= sizeof out->preview && !in.preview_rgba.empty())
        memcpy(out->preview, in.preview_rgba.data(), in.preview_rgba.size());
}

static int import_inspect(const char* path, DMS_MapImportInfo* out)
{
    mapimport::Info info;
    const bool ok = mapimport::inspect(path ? path : "", info);
    import_ui_info(info, out);
    return ok ? 1 : 0;
}

int import_run(const char* path, DMS_MapImportInfo* out,
                      void (*progress)(void*, int, const char*), void* context)
{
    mapimport::Info info;
    const std::string td = g_importTdDir ? g_importTdDir
        : "missions/user_maps/";
    const std::string ra = g_importRaDir ? g_importRaDir : "ra3d/missions/user_maps/";
    const bool ok = mapimport::run(path ? path : "", td, ra, info, progress, context);
    import_ui_info(info, out);
    printf("MAPIMPORT|%s|%s|%s|%s|%s\n", ok ? "ok" : "failed", info.game.c_str(),
           info.kind.c_str(), info.scenario.c_str(), info.message.c_str());
    for (const mapimport::ImportedMap& map : info.imported_maps)
        printf("MAPIMPORT|item|%s|%s|%s|%s\n", map.red_alert ? "Red Alert" : "Tiberian Dawn",
               map.multiplayer ? "Multiplayer" : "Singleplayer", map.scenario.c_str(), map.name.c_str());
    fflush(stdout);
    return ok ? 1 : 0;
}

const DMS_MapImportHooks IMPORT_HOOKS = { import_inspect, import_run };

/* Scenario IDs cross save and network records. Only native-safe file stems enter
   these catalogs; imports receive their own collision-free eight-character ID. */
std::vector<std::string> usermap_codes(const char* dir)
{
    std::vector<std::string> codes;
    if (DIR* d = opendir(dir)) {
        while (struct dirent* e = readdir(d)) {
            const char* dot = strrchr(e->d_name, '.');
            if (!dot || strcasecmp(dot, ".INI")) continue;
            const std::string code(e->d_name, dot - e->d_name);
            if (code.empty() || code.size() > 8) continue;
            if (code.compare(0, 4, "USER") && code.compare(0, 3, "IMP")) continue;
            bool safe = true;
            for (unsigned char c : code)
                if (!isalnum(c) && c != '_') safe = false;
            if (!safe) continue;
            const std::string path = std::string(dir) + e->d_name;
            struct stat st;
            if (stat(path.c_str(), &st) || !S_ISREG(st.st_mode)) continue;
            codes.push_back(code);
        }
        closedir(d);
    }
    std::sort(codes.begin(), codes.end());
    codes.erase(std::unique(codes.begin(), codes.end()), codes.end());
    return codes;
}
bool ra_ant_scenario(const char* scen);

/* Set by load_slot_prepare when it refused a slot because another kind of build wrote it
   (dossave.h ds_slot_loadable), so its caller shows the player the sentence. */
bool g_loadWidthRefused = false;
/* The engine for that module. On Linux opencnc3d_find_ra_brain() looks in the
   working directory and then beside the executable. The Windows module's
   ra3d/RedAlert.dll is the data package's copy, not the brain this process loads. */
#if defined(_WIN32)
#define OPENCNC3D_RA_BRAIN "ra3d/RedAlert.dll"
#elif !defined(__linux__)
#define OPENCNC3D_RA_BRAIN "ra3d/RedAlert.dylib"
#endif

const char* ra_brain_path(void)
{
#if defined(__linux__)
    return opencnc3d_find_ra_brain();
#else
    return OPENCNC3D_RA_BRAIN;
#endif
}

int load_slot_prepare(GameOpts* opt, int slot)
{
    DS_Slot tab[DS_SLOTS];
    static char lscen[16], lpack[24], ldir[512];
    g_loadWidthRefused = false;
    if (slot < 0 || slot >= DS_SLOTS) return 0;
    ds_read_index(tab);
    if (!tab[slot].used) {
        fprintf(stderr, "load: slot %d is empty\n", slot);
        return 0;
    }
    /* Never the other game's slot: its mission name may well be one this game has too. */
    if (!ds_slot_mine(&tab[slot])) {
        fprintf(stderr, "load: slot %d was saved by %s\n", slot,
                tab[slot].game == DS_GAME_RA ? "Red Alert" : "Tiberian Dawn");
        return 0;
    }
    /* Nor a save another kind of build wrote: no mission is booted for a payload this
       engine cannot read. The slot stays as it is. */
    if (!ds_slot_loadable(slot, DS_HOST_WIN64)) {
        unsigned int word = 0;
        ds_payload_word(slot, &word);
        printf("LOAD|slot=%d|REFUSED %s|word=0x%08x|%s\n", slot,
               ds_width_label(DS_HOST_WIN64), word, ds_width_refusal(DS_HOST_WIN64));
        fflush(stdout);
        g_loadWidthRefused = true;
        return 0;
    }
    snprintf(lscen, sizeof lscen, "%s", tab[slot].scen);
    snprintf(lpack, sizeof lpack, "%s", tab[slot].pack);
    opt->scen = lscen;
    opt->pack = lpack;
    opt->skirmish = 0;
    opt->reskin = 0;
    if (g_ra3dPreview) {
        /* A Red Alert slot boots its mission through the Red Alert engine and data, as
           Start New Game does (the side follows from the mission's name), and the engine's
           payload then replaces the world it booted. */
        opt->ra3d = 1;
        opt->dylib = ra_brain_path();
        opt->content = "ra3d/data";
        opt->dir = !strncmp(lscen, "IMP", 3) ? "ra3d/missions/user_maps/" : "ra3d/missions/";
        opt->dosdata = "ra3d/audio";
        opt->build = tab[slot].build;
        opt->load_slot1 = slot + 1;
        g_camp.active = tab[slot].camp_active;
        g_camp.ants = ra_ant_scenario(lscen);
        g_camp.side = tab[slot].camp_side;
        g_camp.scenario = tab[slot].camp_scenario;
        g_camp.dir = tab[slot].camp_dir ? (char)tab[slot].camp_dir : 'E';
        g_camp.var = tab[slot].camp_var ? (char)tab[slot].camp_var : 'A';
        printf("APP|load|slot=%d|scen=%s|pack=%s|dir=%s|campaign=%d/%d/%d|game=ra3d\n", slot,
               lscen, lpack, opt->dir, g_camp.active, g_camp.side, g_camp.scenario);
        fflush(stdout);
        return 1;
    }
    opt->dir = base_dir(opt->dir);
    if (!strncmp(lscen, "USER", 4) || !strncmp(lscen, "IMP", 3)) {
        snprintf(ldir, sizeof ldir, "%suser_maps/", base_dir(opt->dir));
        opt->dir = ldir;
        opt->reskin = 1;
    }
    /* A Funpark mission plays on a borrowed pack, which the slot names, re-skinned from
       its own .BIN and .HGT; and its chain carries on after a load. */
    const bool funpark = lscen[2] == 'J';
    if (funpark) opt->reskin = 1;
    opt->build = tab[slot].build;
    opt->load_slot1 = slot + 1;
    g_camp.active = tab[slot].camp_active;
    g_camp.ants = funpark ? 1 : 0;
    g_camp.side = tab[slot].camp_side;
    g_camp.scenario = tab[slot].camp_scenario;
    g_camp.dir = tab[slot].camp_dir ? (char)tab[slot].camp_dir : 'E';
    g_camp.var = tab[slot].camp_var ? (char)tab[slot].camp_var : 'A';
    printf("APP|load|slot=%d|scen=%s|pack=%s|dir=%s|campaign=%d/%d/%d\n", slot, lscen,
           lpack, opt->dir, g_camp.active, g_camp.side, g_camp.scenario);
    fflush(stdout);
    return 1;
}

size_t g_skirmishUserFrom = 0;

std::vector<SpecOp>     g_usermaps;
std::vector<DO_Mission> g_usermapRows;

/* ONE INI KEY, MATCHED WHOLE. `p` must hold the key, then optional blanks, then '='.
   Answers the value after the '=', or NULL. A prefix compare with a hand-counted length
   is how one key quietly starts answering for another: cut OpenCNC3DKind to its first
   nine letters and OpenCNC3DSmooth=1 reads as a map kind. Letter case is ignored, as
   the engine's own INI reader ignores it. */
const char* ini_value(const char* p, const char* key)
{
    const size_t n = strlen(key);
    if (strncasecmp(p, key, n) != 0) return NULL;
    p += n;
    while (*p == ' ' || *p == '\t') p++;
    return *p == '=' ? p + 1 : NULL;
}

/* The map keys this program owns, and the spelling maps saved by earlier builds carry,
   which is read only when a map has no key of the first kind. The editor writes only
   the first. */
static const char kKeyKind[]           = "OpenCNC3DKind";
static const char kKeyKindEarlier[]    = "CNC3DKind";
static const char kKeyTheater[]        = "OpenCNC3DTheater";
static const char kKeyTheaterEarlier[] = "CNC3DTheater";

/* [BASIC] OpenCNC3DKind, written by the editor. Absent means singleplayer, which is the
   right default for a map made before the switch existed. */
bool usermap_is_multi(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char line[512];
    int inBasic = 0, multi = -1, earlier = -1;
    while (fgets(line, sizeof line, f)) {
        const char* p = line;
        const char* v;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { inBasic = !strncasecmp(p, "[BASIC]", 7); continue; }
        if (!inBasic) continue;
        if ((v = ini_value(p, kKeyKind))) {
            multi = !strncasecmp(v, "Multi", 5);
            break;
        }
        if ((v = ini_value(p, kKeyKindEarlier))) earlier = !strncasecmp(v, "Multi", 5);
    }
    fclose(f);
    return multi >= 0 ? multi != 0 : earlier == 1;
}

/* Which pack a user map borrows: its theater's, from any mission that ships one. */
/* strcasestr is not in mingw's headers, and this program has to build there. One
   needle, uppercase, against a line uppercased as it is scanned. */
static bool line_has_word(const char* line, const char* upperWord)
{
    const size_t n = strlen(upperWord);
    for (const char* p = line; *p; p++) {
        size_t i = 0;
        while (i < n && p[i] && toupper((unsigned char)p[i]) == upperWord[i]) i++;
        if (i == n) return true;
    }
    return false;
}

/* IS THIS A BIG MAP? A 128-wide map is written as [MAP] Version=1 (the brain's own
   Read_Binary_Big format) and its Width/Height exceed 64. Such a map CANNOT borrow a
   donor pack: a donor is a 64x64 bake and the renderer takes its grid dims from the
   pack header, so the map would draw as a quarter of itself. */
static bool usermap_is_big(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char line[512];
    int inMap = 0, big = 0;
    while (fgets(line, sizeof line, f)) {
        const char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '[') { inMap = !strncasecmp(p, "[MAP]", 5); continue; }
        if (!inMap) continue;
        if (!strncasecmp(p, "Version=", 8) && atoi(p + 8) >= 1) { big = 1; break; }
        if (!strncasecmp(p, "Width=", 6)  && atoi(p + 6) > 64)  { big = 1; break; }
        if (!strncasecmp(p, "Height=", 7) && atoi(p + 7) > 64)  { big = 1; break; }
    }
    fclose(f);
    return big != 0;
}

/* THE PACK A USER MAP PLAYS ON. Its OWN bake wins whenever one exists -- that is the
   only thing a big map can use, and even for a 64 map its own bake carries its real
   terrain colours instead of a donor's. Otherwise it borrows the donor of its
   theater, which is what every user map did before any of them could be baked. */
static const char* usermap_donor_pack(const char* dir, const char* scen);
static const char* usermap_pack(const char* dir, const char* scen)
{
    static char own[64];
    snprintf(own, sizeof own, "%s.pack", scen);
    FILE* f = fopen(own, "rb");
    if (f) { fclose(f); return own; }
    return usermap_donor_pack(dir, scen);
}

const char* theater_donor_pack(const char* path);
static const char* usermap_donor_pack(const char* dir, const char* scen)
{
    char path[512];
    snprintf(path, sizeof path, "%suser_maps/%s.INI", dir && *dir ? dir : "missions/", scen);
    return theater_donor_pack(path);
}

/* THE PACK A SCENARIO OF THIS THEATER CAN BORROW, from its INI's [MAP] Theater=. A user
   map asks it, and so does a mission that ships no pack of its own (the Funpark ones). */
const char* theater_donor_pack(const char* path)
{
    /* [MAP] Theater=, which is a different section to [BASIC] and reading it from the
       wrong one is a known trap in this engine. */
    FILE* f = fopen(path, "rb");
    /* 0 temperate, 1 desert, 2 winter, 3 snow -- the editor's own order. Keying on
       DESERT alone sent every WINTER user map out with the temperate pack. A
       OpenCNC3DTheater= line wins over Theater=: snow maps tell the TD brain WINTER and
       carry their real look in the OpenCNC3D key. The key's earlier spelling ranks
       between the two. */
    int th = 0, inMap = 0, rank = 0;   /* 0 none yet, 1 Theater=, 2 earlier, 3 ours */
    if (f) {
        char line[512];
        while (fgets(line, sizeof line, f)) {
            const char* p = line;
            const char* v;
            int r;
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '[') { inMap = !strncasecmp(p, "[MAP]", 5); continue; }
            if (!inMap) continue;
            if      ((v = ini_value(p, kKeyTheater)))        r = 3;
            else if ((v = ini_value(p, kKeyTheaterEarlier))) r = 2;
            else if ((v = ini_value(p, "Theater")))          r = 1;
            else continue;
            if (r < rank) continue;
            rank = r;
            if      (line_has_word(v, "DESERT")) th = 1;
            else if (line_has_word(v, "WINTER")) th = 2;
            else if (line_has_word(v, "SNOW"))   th = 3;
            else if (line_has_word(v, "SAND"))   th = 4;
            else                                 th = 0;
            if (r == 3) break;
        }
        fclose(f);
    }
    static const char* const PACKS[5] = { "SCG01EA.pack", "SCB01EA.pack",
                                          "SCW01EA.pack", "SCS01EA.pack",
                                          "SCA01EA.pack" };
    return PACKS[th];
}

void usermaps_scan(const char* dir)
{
    g_usermaps.clear();
    g_usermapRows.clear();
    const std::string userdir = std::string(dir && *dir ? dir : "missions/") + "user_maps/";
    for (const std::string& stem : usermap_codes(userdir.c_str())) {
        const char* code = stem.c_str();
        char path[1024];
        snprintf(path, sizeof path, "%s%s.INI", userdir.c_str(), code);
        FILE* f = fopen(path, "rb");
        if (!f) continue;
        fclose(f);
        if (usermap_is_multi(path)) continue;      /* skirmish's, not this list's */
        SpecOp so;
        so.scen = code;
        so.pack = usermap_pack(dir, code);
        {   /* the map's own Name=, if it has one */
            char nm[128];
            snprintf(nm, sizeof nm, "%suser_maps/", dir && *dir ? dir : "missions/");
            so.name = specop_ini_name(nm, code);
        }
        g_usermaps.push_back(so);
    }
    for (size_t i = 0; i < g_usermaps.size(); i++) {
        DO_Mission r;
        /* CLEARED FIRST, exactly as the Special Ops rows are. DO_Mission grew a
           `header` field for the faction headings that list draws; this builder was
           never given it, so every user map row carried whatever was on the stack.
           A non-zero byte there makes the row a heading: unselectable by mouse and
           keyboard, and drawn through the heading path, so the screen opens with
           nothing on it that can be played. It read as "the USER MAPS list is
           empty", and it came and went with the stack, which is why the same folder
           could work once and not the next time. */
        memset(&r, 0, sizeof r);
        r.scen = g_usermaps[i].scen.c_str();
        r.name = g_usermaps[i].name.empty() ? NULL : g_usermaps[i].name.c_str();
        printf("APP|usermap|%s|%s\n", r.scen, r.name ? r.name : r.scen);
        r.nod = 0;
        g_usermapRows.push_back(r);
    }
    printf("APP|usermaps|%d singleplayer maps\n", (int)g_usermaps.size());
    fflush(stdout);
}

/* RED ALERT'S USER MAPS: the scenario files (.INI or .MPR) in ra3d/missions/user_maps/,
   each row named by its file. The list is shown even when empty, because the empty screen
   is the one that says where they go. */
static std::vector<std::string> g_raUsermapNames;
std::vector<DO_Mission>  g_raUsermaps;
void ra_usermaps_scan(void)
{
    g_usermaps.clear(); g_usermapRows.clear();
    g_raUsermapNames.clear(); g_raUsermaps.clear();
    const char* dir = "ra3d/missions/user_maps/";
    for (const std::string& code : usermap_codes(dir)) {
        const std::string path = std::string(dir) + code + ".INI";
        if (usermap_is_multi(path.c_str())) continue;
        SpecOp m; m.scen = code;
        m.name = specop_ini_name(dir, code.c_str());
        g_usermaps.push_back(m);
    }
    for (size_t i = 0; i < g_usermaps.size(); ++i) {
        DO_Mission row = {};
        row.scen = g_usermaps[i].scen.c_str();
        row.name = g_usermaps[i].name.empty() ? NULL : g_usermaps[i].name.c_str();
        g_usermapRows.push_back(row);
        g_raUsermaps.push_back(row);
        printf("APP|ra-usermap|%s|%s\n", row.scen, row.name ? row.name : row.scen);
    }
    printf("APP|ra-usermaps|%d singleplayer maps\n", (int)g_usermaps.size());
    fflush(stdout);
}

/* EVERYTHING THE LOBBY PRINTS ABOUT ONE MAP, out of its INI in a single pass, and
   SECTION AWARE, which the mission list's Name= reader is not:
   Theater lives in [MAP] and not in [Basic], and reading it from the wrong section is a
   known trap in this engine (display.cpp:1291).

   THE START COUNT IS THE ONE THAT NEEDS CARE. Create_Units (scenarioini.cpp:1446-1476)
   reads [Waypoints], COMPACTS the valid ones, and then indexes the compacted list, so a
   gap makes index n mean waypoint n+1. The number of players a map can seat is
   therefore the length of the CONTIGUOUS run from 0, capped at MAX_PLAYERS (6), and not
   the number of waypoints it happens to carry: on SCM04EA a naive count says 7 and the
   seventh is an interior marker, not a start. */
static void skirmish_map_facts(const char* dir, const char* scen, SpecOp* out)
{
    char path[512];
    snprintf(path, sizeof path, "%s%s.INI", dir && *dir ? dir : "missions/", scen);
    FILE* f = fopen(path, "rb");
    if (!f) return;

    enum { S_NONE, S_BASIC, S_MAP, S_WAY, S_RALLY } sec = S_NONE;
    bool way[26];
    for (int i = 0; i < 26; i++) way[i] = false;
    int theaterRank = 0;   /* 0 none yet, 1 Theater=, 2 earlier, 3 ours */

    char line[256];
    while (fgets(line, sizeof line, f)) {
        char* nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        char* trimmed = line;
        while (*trimmed == ' ' || *trimmed == '\t') ++trimmed;
        if (trimmed != line) memmove(line, trimmed, strlen(trimmed) + 1);
        if (line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            if (!strncasecmp(line, "[Basic]", 7))          sec = S_BASIC;
            else if (!strncasecmp(line, "[MAP]", 5))       sec = S_MAP;
            else if (!strncasecmp(line, "[Waypoints]", 11)) sec = S_WAY;
            else if (!strncasecmp(line, "[Rally]", 7)) {
                /* A COURSE, and the same test the game makes before it races one
                   (game/rally_mod.h, rly_scen_is_course) */
                sec = S_RALLY;
                if (out->course == SK_COURSE_NONE) out->course = SK_COURSE_RUN;
            }
            else                                        sec = S_NONE;
            continue;
        }
        if (sec == S_RALLY) {
            const char* v = ini_value(line, "Loop");
            if (v && atoi(v) != 0) out->course = SK_COURSE_CIRCUIT;
            continue;
        }
        if (sec == S_BASIC && ini_value(line, "Name")) {
            out->name = ini_value(line, "Name");
            /* Some INIs carry a trailing space on this row. */
            while (!out->name.empty() && (out->name[out->name.size() - 1] == ' ' ||
                                          out->name[out->name.size() - 1] == '\t'))
                out->name.erase(out->name.size() - 1);
        } else if (sec == S_MAP) {
            /* OpenCNC3DTheater= wins for display: a SNOW map says Theater=WINTER to the
               engine, and the lobby should say what the player will actually see. The
               key's earlier spelling ranks between the two. */
            const char* v;
            if ((v = ini_value(line, kKeyTheater))) {
                out->theater = v; theaterRank = 3;
            } else if ((v = ini_value(line, kKeyTheaterEarlier))) {
                if (theaterRank < 2) { out->theater = v; theaterRank = 2; }
            } else if ((v = ini_value(line, "Theater"))) {
                if (theaterRank < 1) { out->theater = v; theaterRank = 1; }
            }
            else if (ini_value(line, "Width"))   out->w = atoi(ini_value(line, "Width"));
            else if (ini_value(line, "Height"))  out->h = atoi(ini_value(line, "Height"));
            else if (ini_value(line, "X"))       out->mx = atoi(ini_value(line, "X"));
            else if (ini_value(line, "Y"))       out->my = atoi(ini_value(line, "Y"));
            else if (ini_value(line, "Version")) out->version = atoi(ini_value(line, "Version"));
        } else if (sec == S_WAY) {
            char* eq = strchr(line, '=');
            if (!eq) continue;
            *eq = 0;
            const int idx = atoi(line);
            const int cell = atoi(eq + 1);
            if (idx >= 0 && idx < 26 && cell >= 0) way[idx] = true;
            if (idx >= 0 && idx < 8 && cell >= 0) out->startCell[idx] = cell;
        }
    }
    fclose(f);

    int run = 0;
    if (scen && !strncmp(scen, "IMP", 3)) {
        /* Native custom maps compact unset slots. Import validation has already
           rejected duplicate/out-of-bounds multiplayer starts. */
        for (int i = 0; i < 8; ++i) if (way[i]) ++run;
    } else {
        while (run < 26 && way[run]) run++;
    }
    if (run > 8) run = 8;          /* MAX_PLAYERS with the 8-player patch */
    out->starts = run;
}

/* AN IMPORTED MAP'S PICTURE: the importer's <code>.preview.ppm (binary P6, the playable
   rectangle), read once and kept for the life of the program, so the lobby's SK_Map can
   point into it. NULL when the file is missing or is not a plain P6 the importer wrote. */
const unsigned char* usermap_picture(const std::string& path, short* w, short* h)
{
    static std::map<std::string, std::vector<unsigned char> > cache;
    static std::map<std::string, std::pair<int, int> > dims;
    *w = *h = 0;
    std::map<std::string, std::vector<unsigned char> >::iterator it = cache.find(path);
    if (it == cache.end()) {
        std::vector<unsigned char> rgba;
        int pw = 0, ph = 0, maxv = 0;
        FILE* f = fopen(path.c_str(), "rb");
        if (f) {
            char magic[3] = {0};
            if (fscanf(f, "%2s %d %d %d", magic, &pw, &ph, &maxv) == 4 && !strcmp(magic, "P6")
                && pw > 0 && ph > 0 && pw <= 512 && ph <= 512 && maxv == 255 && fgetc(f) != EOF) {
                std::vector<unsigned char> rgb((size_t)pw * ph * 3);
                if (fread(rgb.data(), 1, rgb.size(), f) == rgb.size()) {
                    rgba.resize((size_t)pw * ph * 4);
                    for (size_t k = 0; k < (size_t)pw * ph; k++) {
                        rgba[k * 4] = rgb[k * 3]; rgba[k * 4 + 1] = rgb[k * 3 + 1];
                        rgba[k * 4 + 2] = rgb[k * 3 + 2]; rgba[k * 4 + 3] = 255;
                    }
                }
            }
            fclose(f);
        }
        if (rgba.empty()) pw = ph = 0;
        it = cache.insert(std::make_pair(path, rgba)).first;
        dims[path] = std::make_pair(pw, ph);
    }
    if (it->second.empty()) return NULL;
    *w = (short)dims[path].first; *h = (short)dims[path].second;
    return it->second.data();
}

/* The skirmish maps, found the same way the mission list is found: by looking for the
   files rather than by keeping a table that can go stale. A map with no pack is left out
   for the same reason a mission with no pack is: an entry the player can pick and cannot
   play is worse than one that is not offered.
   SCM is the naming the 1995 discs use for a multiplayer map, and it is kept because the
   scenario code is what the engine is handed. */
void skirmish_scan(const char* dir)
{
    int n, v;

    g_skirmish.clear();
    g_skirmishMaps.clear();
    for (n = 1; n < 99; n++)
        for (v = 0; v < 3; v++) {
            char code[16], path[512];
            FILE* f;
            snprintf(code, sizeof code, "SCM%02dE%c", n, (char)('A' + v));
            snprintf(path, sizeof path, "%s%s.INI", dir && *dir ? dir : "missions/", code);
            f = fopen(path, "rb");
            if (!f) continue;
            fclose(f);
            snprintf(path, sizeof path, "%s.pack", code);
            f = fopen(path, "rb");
            if (!f) continue;
            fclose(f);
            SpecOp so;
            so.scen = code;
            so.pack = std::string(code) + ".pack";
            skirmish_map_facts(dir, code, &so);
            g_skirmish.push_back(so);
        }
    /* THE USER'S OWN MULTIPLAYER MAPS, appended so the tab has something to show. Only
       the multiplayer ones: a singleplayer map has one start position and would seat a
       skirmish nobody else can join. They keep their own tab, so a long official list
       never buries them. */
    {
        const size_t official = g_skirmish.size();
        const std::string userdir = std::string(dir && *dir ? dir : "missions/") + "user_maps/";
        for (const std::string& stem : usermap_codes(userdir.c_str())) {
            const char* code = stem.c_str();
            char path[1024], udir[1024];
            snprintf(udir, sizeof udir, "%s", userdir.c_str());
            snprintf(path, sizeof path, "%s%s.INI", udir, code);
            FILE* f = fopen(path, "rb");
            if (!f) continue;
            fclose(f);
            SpecOp so;
            so.scen = code;
            so.name = specop_ini_name(udir, code);
            skirmish_map_facts(udir, code, &so);
            /* SEATS DECIDE, NOT THE FLAG. This used to admit only maps tagged
               OpenCNC3DKind=Multi, and the comment above says why: a map with one start
               would seat a skirmish nobody can join. But the reason is the START
               COUNT, and now that the editor places up to eight of them on any map,
               the count is measurable -- so measure it. the project owner built a 128x128 map
               with eight starts, left the kind at the dialog's default, and watched
               it never appear here. */
            if (so.starts < 2) continue;
            /* Imported singleplayer missions retain their mission waypoints; those
               markers must never turn a scripted mission into a skirmish. */
            if (!strncmp(code, "IMP", 3) && !usermap_is_multi(path)) continue;
            /* A map's OWN bake is better -- it carries real per-cell terrain colours,
               which the radar uses -- but it is NOT required, and demanding it was a
               mistake that hid the project owner's own maps from this list. A borrowed donor pack
               is only a source of ART: edit_reskin_from_bin grows the world to the
               document's own size and repaints every cell from its .BIN, so a
               128x128 map on a 64x64 donor comes up whole (measured: 16384 of 16384
               cells repainted from a 4096-cell pack). Nobody should have to know the
               word "bake" to play a map they just drew. */
            so.pack = usermap_pack(dir, code);
            g_skirmish.push_back(so);
        }
        g_skirmishUserFrom = official;
    }

    /* Built after the list is complete, because these point into its strings. */
    for (size_t i = 0; i < g_skirmish.size(); i++) {
        SK_Map r;
        memset(&r, 0, sizeof r);
        r.user = (unsigned char)(i >= g_skirmishUserFrom ? 1 : 0);
        r.scen = g_skirmish[i].scen.c_str();
        r.name = g_skirmish[i].name.empty() ? NULL : g_skirmish[i].name.c_str();
        r.theater = g_skirmish[i].theater.empty() ? NULL : g_skirmish[i].theater.c_str();
        r.w = (short)g_skirmish[i].w;
        r.h = (short)g_skirmish[i].h;
        r.starts = (short)g_skirmish[i].starts;
        r.course = (unsigned char)g_skirmish[i].course;
        /* The starts' cells, for a preview drawn without a baked picture: y*128+x when the
           map says Version=1, y*64+x otherwise, the engine's own rule for the two formats.
           Taken in the engine's order (compacted for a native custom map, a contiguous run
           otherwise), so marker n is the start a seat picking n gets. */
        {
            const SpecOp& so = g_skirmish[i];
            const int stride = so.version == 1 ? 128 : 64;
            r.x = (short)so.mx; r.y = (short)so.my;
            int n = 0;
            for (int k = 0; k < 8 && n < r.starts; k++) {
                if (so.startCell[k] < 0) { if (strncmp(so.scen.c_str(), "IMP", 3)) break; continue; }
                r.start_x[n] = (short)(so.startCell[k] % stride);
                r.start_y[n] = (short)(so.startCell[k] / stride);
                n++;
            }
            r.start_cells = (unsigned char)n;
        }
        if (r.user) {
            const std::string pic = std::string(dir && *dir ? dir : "missions/") + "user_maps/"
                                  + g_skirmish[i].scen + ".preview.ppm";
            r.pic = usermap_picture(pic, &r.pic_w, &r.pic_h);
        }
        g_skirmishMaps.push_back(r);
        printf("APP|skirmish|%s|%s|%s|%dx%d|%d starts%s\n", r.scen,
               r.name ? r.name : "-", r.theater ? r.theater : "-", r.w, r.h, r.starts,
               r.course == SK_COURSE_CIRCUIT ? "|rally circuit"
               : r.course == SK_COURSE_RUN ? "|rally course" : "");
    }
    printf("APP|skirmish|%d maps\n", (int)g_skirmish.size());
    fflush(stdout);
}

/* THE MAP PREVIEWS, loaded once for the life of the program and lent to every visit to
   the lobby. Optional, like every other pack here: without it the lobby's panel says it
   has no picture and every control on the screen still works. The reason it could not be
   loaded is printed once rather than swallowed, because "the panel is empty" and "the
   pack is not installed" are different problems and only one of them is a bug. */
SK_Prev* skirmish_previews(void)
{
    static SK_Prev* prev = NULL;
    static int tried = 0;
    if (!tried) {
        char why[128];
        tried = 1;
        prev = sk_prev_load("mappreview.pack", why, sizeof why);
        if (!prev)
            fprintf(stderr, "lobby: mappreview.pack: %s -- the preview panel will be "
                            "empty (python3 tools/bake_map_previews.py makes it)\n", why);
    }
    return prev;
}

/* ONE LINE PER SEAT, from the SCREEN's side of the handoff, in ONE function because two
   routes print it: --lobbyshot never boots a match and prints this alone, and the real
   route prints it on the way into the engine, which then prints its own matching line
   per seat inside arm_skirmish. A script asserts the two agree rather than asserting
   that the lobby talked to itself.

   colour= is the PlayerColorType the square on the screen was filled from and the number
   that becomes CNCPlayerInfoStruct::ColorIndex, so "the colour you clicked is the colour
   the engine was handed" is one grep and a compare. It is printed as the index and never
   as a name: this screen has no names for colours, by ruling, and inventing one for a log
   line would put back exactly the thing the ruling removed.
   The eight-entry line after it is the UNIQUENESS proof, all eight seats whatever the
   opponent count, because a duplicate that only appears when the AI gauge is dragged up
   is still a duplicate. */

}  // namespace oc3d
