/* eyes_sidebar.cpp -- the sidebar: state, queue and layout.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

int g_sbUiDiv = 1;
int g_sbStride = 128;
SbTex g_sbFont;
int g_sbFontCellW = 8, g_sbFontCellH = 11, g_sbFontCols = 47, g_sbFontFirst = 33;
bool g_sbHaveFont = false;

GLuint sb_upload(int w, int h, const unsigned char* rgba)
{
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    /* GL_NEAREST everywhere: this is pixel art and the Voodoo2 path will want point
       sampling too. No mipmaps, no anisotropy, no extensions. */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    /* NOT registered: UI art is never bilinear. See fx_filter.h. */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return id;
}

bool sb_load_cameos(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "sidebar: no cameo pack at %s (run bake_cameos.py); "
                        "falling back to text-only buttons\n", path);
        return false;
    }
    char magic[8];
    unsigned ver = 0, count = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "CNC3DCAM", 8) != 0) {
        fprintf(stderr, "sidebar: %s is not a cameo pack\n", path);
        fclose(f);
        return false;
    }
    if (fread(&ver, 4, 1, f) != 1 || fread(&count, 4, 1, f) != 1) { fclose(f); return false; }
    std::vector<unsigned char> buf;
    for (unsigned i = 0; i < count; i++) {
        SbTex t;
        memset(&t, 0, sizeof(t));
        unsigned d[4];
        if (fread(t.name, 1, 8, f) != 8 || fread(d, 4, 4, f) != 4) { fclose(f); return false; }
        t.name[8] = 0;
        t.w = (int)d[0]; t.h = (int)d[1]; t.uw = (int)d[2]; t.uh = (int)d[3];
        buf.resize((size_t)t.w * t.h * 4);
        if (fread(&buf[0], 1, buf.size(), f) != buf.size()) { fclose(f); return false; }
        t.gl = sb_upload(t.w, t.h, &buf[0]);
        g_sbCameo.push_back(t);
    }
    if (ver >= 2) {
        unsigned d[8];
        if (fread(d, 4, 8, f) == 8) {
            memset(&g_sbFont, 0, sizeof(g_sbFont));
            g_sbFont.w = (int)d[0]; g_sbFont.h = (int)d[1];
            g_sbFont.uw = (int)d[2]; g_sbFont.uh = (int)d[3];
            g_sbFontCellW = (int)d[4]; g_sbFontCellH = (int)d[5];
            g_sbFontCols = (int)d[6]; g_sbFontFirst = (int)d[7];
            buf.resize((size_t)g_sbFont.w * g_sbFont.h * 4);
            if (fread(&buf[0], 1, buf.size(), f) == buf.size()) {
                g_sbFont.gl = sb_upload(g_sbFont.w, g_sbFont.h, &buf[0]);
                g_sbHaveFont = true;
            }
        }
    }
    fclose(f);
    fprintf(stderr, "sidebar: %u cameos%s from %s\n", count,
            g_sbHaveFont ? " + FONT.SHP" : " (no font)", path);
    return true;
}

void sb_frame(float x0, float y0, float x1, float y1,
                     float r, float g, float b, float a)
{
    glDisable(GL_TEXTURE_2D);
    glColor4f(r, g, b, a);
    glBegin(GL_LINE_LOOP);
    glVertex2f(x0 + 0.5f, y0 + 0.5f); glVertex2f(x1 - 0.5f, y0 + 0.5f);
    glVertex2f(x1 - 0.5f, y1 - 0.5f); glVertex2f(x0 + 0.5f, y1 - 0.5f);
    glEnd();
}

/* C&C's own FONT.SHP, baked to white ink + black outline. GL_MODULATE keeps the outline
   black whatever the tint, because 0 * anything is 0.
   TWO THINGS THAT ARE NOT COSMETIC:
   the scale is snapped to a whole number and the quad corners to whole pixels, and the
   UVs are pulled in by a quarter texel. Without either, a 1.6x glyph sampled GL_NEAREST
   picks up the neighbouring cell of the atlas at its edges and "BUILD" comes out as
   "DLILD". Same hazard on the Voodoo2, where point sampling is the only option. */
float sb_text(float x, float y, const char* s, float scale,
                     float r, float g, float b)
{
    if (!g_sbHaveFont) return x;
    if (scale < 1.0f) scale = 1.0f;
    scale = floorf(scale + 0.5f);
    x = floorf(x); y = floorf(y);
    const float cw = (float)g_sbFontCellW * scale, ch = (float)g_sbFontCellH * scale;
    const float us = 1.0f / (float)g_sbFont.w, vs = 1.0f / (float)g_sbFont.h;
    const float eu = us * 0.25f, ev = vs * 0.25f;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_sbFont.gl);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(r, g, b, 1.0f);
    glBegin(GL_QUADS);
    for (const char* p = s; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
        if (c > ' ' && c >= g_sbFontFirst) {
            int idx = c - g_sbFontFirst;
            int col = idx % g_sbFontCols, row = idx / g_sbFontCols;
            float u0 = (float)(col * g_sbFontCellW) * us + eu;
            float v0 = (float)(row * g_sbFontCellH) * vs + ev;
            float u1 = u0 + (float)g_sbFontCellW * us - 2.0f * eu;
            float v1 = v0 + (float)g_sbFontCellH * vs - 2.0f * ev;
            glTexCoord2f(u0, v0); glVertex2f(x,      y);
            glTexCoord2f(u1, v0); glVertex2f(x + cw, y);
            glTexCoord2f(u1, v1); glVertex2f(x + cw, y + ch);
            glTexCoord2f(u0, v1); glVertex2f(x,      y + ch);
        }
        x += cw;
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    return x;
}

SbHooks g_sb;
bool g_sbOn = true;
bool g_sbReady = false;
bool g_sbPlacing = false;
int g_sbPlaceIdx = -1;
int g_sbPlaceBType = -1, g_sbPlaceBId = -1;
int g_sbHoverX = -1, g_sbHoverY = -1;
int g_sbLastPlaceX = -1, g_sbLastPlaceY = -1;
H6_Pack*   g_h6Pack = NULL;
bool       g_hudNew = false;
bool       g_sbRa = false;
int        g_hudNewWish = -1;
unsigned char g_h6Bar[H6_BAR_W * H6_MAX_BAR_H * 4];
int g_h6Rows = H6_ROWS;
unsigned char g_h6Cameo[H6_COLUMNS * H6_MAX_ROWS][H6_CAMEO_W * H6_CAMEO_H * 4];
unsigned char g_h6Radar[160 * 160 * 4];
H6_TdrCam* g_tdrCam = NULL;
int        g_tdrCamN = -1;

void h6_tdr_load(const char* path)
{
    FILE* f;
    char magic[8];
    unsigned int n, i;
    if (g_tdrCamN >= 0) return;
    g_tdrCamN = 0;
    f = fopen(path, "rb");
    if (!f) return;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "CNC3DTDR", 8) != 0
        || fread(&n, 4, 1, f) != 1 || n == 0 || n > 512) { fclose(f); return; }
    g_tdrCam = (H6_TdrCam*)calloc(n, sizeof(H6_TdrCam));
    if (!g_tdrCam) { fclose(f); return; }
    for (i = 0; i < n; i++) {
        unsigned int w, h;
        size_t bytes;
        if (fread(g_tdrCam[i].key, 1, 8, f) != 8
            || fread(&w, 4, 1, f) != 1 || fread(&h, 4, 1, f) != 1
            || w != H6_CAMEO_W || h != H6_CAMEO_H) break;
        bytes = (size_t)w * h * 4;
        g_tdrCam[i].rgba = (unsigned char*)malloc(bytes);
        if (!g_tdrCam[i].rgba || fread(g_tdrCam[i].rgba, 1, bytes, f) != bytes) break;
        g_tdrCam[i].key[8] = 0;
        g_tdrCamN++;
    }
    fclose(f);
    fprintf(stderr, "sidebar: %d true-colour cameos loaded from %s\n", g_tdrCamN, path);
}

/* THE SAME ART AS A TEXTURE, for the one caller that wants it that way.
 *
 * The cartridge cameo set is what the ROM's SIDEBAR carried, which is not the same thing as
 * what the console could build: it holds UI plates like BLNK and SLCT too, and MLRS, SSM and
 * CONC. Five of the true-colour keys have no record in it at all: A10, BARB, BOAT, LST and
 * WOOD. Four of those five
 * are types the map editor can place, and their palette tiles drew a captioned plate rather
 * than a picture only because the lookup asked one pack. Nothing here changes a tile that
 * already has cartridge art; this answers only where that set is silent.
 *
 * The upload is deferred to the first ask rather than done at load, because this set exists
 * for the HUD, which composites it in system memory and never needs a texture out of it. A
 * handful of keys are ever requested, so uploading fifty-three to serve four is waste.
 *
 * 64x48 art goes into a 64x64 texture with the used region declared, exactly as the
 * cartridge bake pads 32x25 into 32x32: a fixed-function 3dfx part wants power-of-two
 * dimensions, and a texture that only works on desktop GL is one the Win98 build cannot
 * draw. The 16 padding rows are cleared and never sampled, since v stops at 48/64.
 *
 * The cache is reserved to the pack's own count BEFORE anything goes into it, because a
 * caller holds the returned record while it draws and a reallocation would move it. A key
 * with no art is not cached: the walk it repeats is the same length as the one sb_cameo
 * already does per tile, and not caching it is what keeps the reserve a hard bound. */
const SbTex* sb_cameo_true(const char* name)
{
    static std::vector<SbTex> cache;
    if (!name || !name[0] || g_tdrCamN <= 0) return NULL;
    cache.reserve((size_t)g_tdrCamN);
    for (size_t i = 0; i < cache.size(); i++)
        if (!strcasecmp(cache[i].name, name)) return &cache[i];
    const unsigned char* px = h6_tdr_find(name);
    if (!px) return NULL;
    std::vector<unsigned char> pot((size_t)H6_CAMEO_W * H6_CAMEO_W * 4, 0);
    memcpy(&pot[0], px, (size_t)H6_CAMEO_W * H6_CAMEO_H * 4);
    SbTex t;
    memset(&t, 0, sizeof t);
    snprintf(t.name, sizeof t.name, "%s", name);
    t.w  = H6_CAMEO_W; t.h  = H6_CAMEO_W;
    t.uw = H6_CAMEO_W; t.uh = H6_CAMEO_H;
    t.gl = sb_upload(t.w, t.h, &pot[0]);
    cache.push_back(t);
    return &cache.back();
}

float g_h6Scale = 1.5f;
unsigned char g_h6Tab[H6_BAR_W * H6_TAB_H * 4];
GLuint     g_h6TexBar = 0, g_h6TexCred = 0, g_h6TexOpt = 0, g_h6TexSide = 0;
GLuint     g_h6TexDb = 0;
GLuint     g_gunClockTex = 0, g_gunRewardTex = 0;
DB_Pack*   g_dbPack = NULL;
DB_Pack*   g_ra95Pack = NULL;
DB_Pack*   g_h6CamPack = NULL;
DB_State   g_dbState;
DB_Surface g_dbSurf;
unsigned char g_dbScreen[DB_SCREEN_W * DB_SCREEN_H];
unsigned char g_dbCrop[SB_TEX_W * SB_TEX_H];
unsigned char g_dbRGBA[SB_TEX_W * SB_TEX_H * 4];
GLuint g_dbTex = 0;
unsigned char g_ra95Screen[640 * RA95_MAX_H];
unsigned char g_ra95Crop[160 * 200];
unsigned char g_ra95RGBA[160 * 200 * 4];
GLuint g_ra95Tex[RA95_CHUNKS + 2] = {0};
int g_ra95ExtraRows = 0;
int g_ra95Pad = 0;
int g_ra95Height = 400;
int g_ra95ViewW = 480;
int g_ra95ViewH = 400;
int g_ra95WorldScale = 1;
float g_ra95UiScale = 1.0f;
int   g_dbScale = 3;
int   g_tdWorldScale = 3, g_tdViewW = 240, g_tdViewH = 200;
bool  classic_large_now(void) { return classic_large(); }
float g_dbX0 = 240.0f, g_dbY0 = 0.0f, g_dbW = 240.0f, g_dbH = 600.0f;
int g_h6SlideX = 0;
int g_h6SlideTarget = 0;
int g_dbFbw = 0, g_dbFbh = 0;
int g_sbTop[DB_COLUMNS] = {0, 0};
bool g_sbRepairOn = false, g_sbSellOn = false, g_sbPowerOn = false;
bool g_sbRadarShown = true;
bool g_sbRadarForce = false;
bool g_sbRoster = false;
SbRosterRow g_sbRosterRow[SB_ROSTER_MAX];
int  g_sbRosterN = 0;
int g_sbSpectator = 0;
bool g_sbPowerForce = false;
int  g_sbPowerForceP = 0, g_sbPowerForceD = 0;
int g_sbDrawnDosPower = -2, g_sbDrawnDosIndex = -1;
int g_sbDrawnHudPower = -2;
int g_sbDrawnHudCount[3] = { 0, 0, 0 };
int  g_sbDrawnTimer = -2, g_sbDrawnTimerLight = 0;
char g_sbDrawnTimerText[24] = "";
float g_sbTimerFlashAt = -1.0f;
int   g_sbTimerLast = -1;

/* THE TEXT AND THE PLATE OF RED ALERT'S MISSION TIMER, or false while none runs.
   credits.cpp:118-176 prints TXT_TIME_FORMAT_HOURS "Time:%02d:%02d:%02d" when there are
   hours and TXT_TIME_FORMAT_NO_HOURS "Time:%02d:%02d" otherwise. tab.cpp:154-159 draws
   the plate LIT while Scen.MissionTimer < TICKS_PER_MINUTE * Rule.TimerWarning
   (RULES.INI [General] TimerWarning=2, so under two minutes: the brain's whole seconds
   are its ticks / 15, which makes "under 120 seconds" the same test exactly) or while
   Map.FlasherTimer runs. logic.cpp:263-296 sets that timer to 7 frames each time a
   spoken reminder plays, at 40, 30, 20, 10, 5, 4, 3, 2 and 1 minutes left. The brain
   exports no FlasherTimer, so the crossing is seen here, one tick after the brain saw
   it, and the plate lights for the same 7 frames on the engine's own clock. */
bool sb_mission_timer(char* text, size_t n, bool* light)
{
    static const int marks[] = { 1, 2, 3, 4, 5, 10, 20, 30, 40 };
    const int t = g_sbState.valid ? g_sbState.missionTimer : -1;
    const float now = g_sb.EffectTime ? g_sb.EffectTime() : 0.0f;
    if (t < 0) { g_sbTimerLast = -1; return false; }
    for (size_t k = 0; k < sizeof marks / sizeof marks[0]; k++)
        if (g_sbTimerLast >= marks[k] * 60 && t < marks[k] * 60)
            g_sbTimerFlashAt = now;
    g_sbTimerLast = t;
    if (t >= 3600)
        snprintf(text, n, "Time:%02d:%02d:%02d", t / 3600, (t / 60) % 60, t % 60);
    else
        snprintf(text, n, "Time:%02d:%02d", (t / 60) % 60, t % 60);
    *light = t < 2 * 60
          || (g_sbTimerFlashAt >= 0.0f && now >= g_sbTimerFlashAt
              && now - g_sbTimerFlashAt < 7.0f / 15.0f);
    return true;
}

void sb_poll(void)
{
    if (g_sbBuf.size() < (1u << 20)) g_sbBuf.resize(1u << 20);
    g_sbState.valid = false;
    g_sbState.missionTimer = -1;
    g_sbState.entry.clear();
    g_sbState.potential.clear();
    memset(&g_sbBuf[0], 0, 4096);
    if (!g_sb.GetState || !g_sb.GetState(GAME_STATE_SIDEBAR, 0, &g_sbBuf[0],
                                         (unsigned)g_sbBuf.size()))
        return;
    const CNCSidebarStruct* s = (const CNCSidebarStruct*)&g_sbBuf[0];
    g_sbState.valid = true;
    g_sbState.credits = s->Credits;
    g_sbState.creditsCounter = s->CreditsCounter;
    g_sbState.tiberium = s->Tiberium;
    g_sbState.maxTiberium = s->MaxTiberium;
    g_sbState.powerProduced = s->PowerProduced;
    g_sbState.powerDrained = s->PowerDrained;
    if (g_sbPowerForce) {                 /* a gate's forced reading; see its declaration */
        g_sbState.powerProduced = g_sbPowerForceP;
        g_sbState.powerDrained = g_sbPowerForceD;
    }
    g_sbState.repairEnabled = s->RepairBtnEnabled;
    g_sbState.sellEnabled = s->SellBtnEnabled;
    g_sbState.radarActive = s->RadarMapActive;
    g_sbState.missionTimer = s->MissionTimer;
    /* A SPECTATOR BUILDS NOTHING. Emptied here rather than at the draw, so the strip, the
       scroll clamp, the hit test and the click path all agree without any of them needing
       to know why: there is simply nothing in the list. */
    if (g_sbSpectator) {
        g_sbState.repairEnabled = 0;
        g_sbState.sellEnabled = 0;
        /* AND THE RADAR STAYS ON. It is the engine's answer to "does this house own a
           radar", and a house that has just resigned owns nothing -- so the map went
           dark at the exact moment watching the rest of it became the whole point. The
           shroud is already lifted for the same reason. */
        g_sbState.radarActive = 1;
        return;
    }
    if (g_sb.BuildPotential) {
        OpenCNC3D_BuildPotentialEntry potential[OPENCNC3D_BUILD_POTENTIAL_MAX];
        const int count = g_sb.BuildPotential(0, potential, OPENCNC3D_BUILD_POTENTIAL_MAX);
        for (int i = 0; i < count && i < OPENCNC3D_BUILD_POTENTIAL_MAX; ++i) {
            potential[i].name[sizeof potential[i].name - 1] = 0;
            g_sbState.potential.push_back(potential[i].name);
        }
    }
    int n = s->EntryCount[0] + s->EntryCount[1];
    for (int i = 0; i < n; i++) {
        const CNCSidebarEntryStruct& e = s->Entries[i];
        SbEntry x;
        memset(x.name, 0, sizeof(x.name));
        strncpy(x.name, e.AssetName, sizeof(x.name) - 1);
        x.btype = e.BuildableType;
        x.bid = e.BuildableID;
        x.type = (int)e.Type;
        x.cost = e.Cost;
        x.buildTime = e.BuildTime;
        x.power = e.PowerProvided;
        x.progress = e.Progress;
        x.completed = e.Completed;
        x.constructing = e.Constructing;
        x.onHold = e.ConstructionOnHold;
        x.busy = e.Busy;
        x.column = (i < s->EntryCount[0]) ? 0 : 1;
        for (int k = 0; k < e.PlacementListLength && k < MAX_OCCUPY_CELLS; k++)
            x.occupy.push_back(e.PlacementList[k]);
        g_sbState.entry.push_back(x);
    }

    /* placement mirror: GAME_STATE_PLACEMENT answering at all IS placement mode */
    const int gw = g_sb.mapW, gh = g_sb.mapH;
    g_sbPlacing = false;
    if (g_sb.GetState(GAME_STATE_PLACEMENT, 0, &g_sbBuf[0], (unsigned)g_sbBuf.size())) {
        const CNCPlacementInfoStruct* p = (const CNCPlacementInfoStruct*)&g_sbBuf[0];
        if (p->Count == gw * gh) {
            g_sbPlaceProx.assign((size_t)gw * gh, 0);
            g_sbPlaceClear.assign((size_t)gw * gh, 0);
            for (int i = 0; i < p->Count; i++) {
                g_sbPlaceProx[i] = p->CellInfo[i].PassesProximityCheck ? 1 : 0;
                g_sbPlaceClear[i] = p->CellInfo[i].GenerallyClear ? 1 : 0;
            }
            g_sbPlacing = true;
        } else {
            fprintf(stderr, "sidebar: placement grid is %d cells, static map says %d "
                            "(%dx%d) -- refusing to guess\n", p->Count, gw * gh, gw, gh);
        }
    }
    if (!g_sbPlacing) { g_sbPlaceIdx = -1; g_sbPlaceBType = g_sbPlaceBId = -1; }
    if (g_sbPlacing) {
        /* Re-resolve the index EVERY poll rather than trusting a stored one: the strip
           is rebuilt from scratch on each poll and entries move and disappear. Identity
           first, then the old completed-building heuristic as the fallback. */
        g_sbPlaceIdx = -1;
        if (g_sbPlaceBType >= 0) {
            for (size_t i = 0; i < g_sbState.entry.size(); i++)
                if (g_sbState.entry[i].btype == g_sbPlaceBType
                    && g_sbState.entry[i].bid == g_sbPlaceBId)
                    { g_sbPlaceIdx = (int)i; break; }
        }
    }
    if (g_sbPlacing && g_sbPlaceIdx < 0) {
        /* recover which entry is pending: the one that is completed and a building */
        for (size_t i = 0; i < g_sbState.entry.size(); i++)
            if (g_sbState.entry[i].completed && g_sbState.entry[i].type == BUILDING_TYPE)
                { g_sbPlaceIdx = (int)i;
                  g_sbPlaceBType = g_sbState.entry[i].btype;
                  g_sbPlaceBId   = g_sbState.entry[i].bid; break; }
    }
    g_sbReady = true;
    sb_super_settle();
}

/* ---- THE SUPERWEAPON NAME COLLISION -------------------------------------------------
 *  The Remaster DLL names the three specials by its own asset strings, "SW_Ion",
 *  "SW_Nuke" and "SW_AirStrike" (dllinterface.cpp:4183-4199). Every cameo pack in this
 *  project is keyed by the 1995 stems, and 1995 names them in one line:
 *
 *      sidebar.cpp:1146   static const char* _file[3] = {"ION", "ATOM", "BOMB"};
 *
 *  in SPC_ION_CANNON / SPC_NUCLEAR_BOMB / SPC_AIR_STRIKE order. So the art was never
 *  missing, the lookup was asking for a name nothing is filed under, and all three
 *  specials drew an empty cell. Translated here, at the one place the art lookup is
 *  handed a name, rather than in the brain: the brain is never forked.
 *
 *  (BOMB really is the A-10 picture in the cartridge's own cameos.pack, so the Air
 *  Strike gets the right art rather than a stand-in.) */
const char* sb_art_name(const char* n)
{
    if (!n) return "";
    if (g_sbRa) {
        if (!strcmp(n, "SW_SonarPulse"))    return "SONR";
        if (!strcmp(n, "SW_Chrono") || !strcmp(n, "SW_Chrono2")) return "WARP";
        if (!strcmp(n, "SW_ParaBomb"))      return "PBMB";
        if (!strcmp(n, "SW_ParaInfantry"))  return "PINF";
        if (!strcmp(n, "SW_SpyMission"))    return "CAM";
        if (!strcmp(n, "SW_IronCurtain"))   return "INFX";
        if (!strcmp(n, "SW_GPS"))           return "GPSS";
    }
    if (!strcmp(n, "SW_Ion"))       return "ION";
    if (!strcmp(n, "SW_Nuke"))      return "ATOM";
    if (!strcmp(n, "SW_AirStrike")) return "BOMB";
    return n;
}

bool g_sbSuperOn = false;
char g_sbSuperFiredName[16] = {0};
int  g_sbSuperFiredSerial = 0;
char g_sbSuperName[16] = {0};
int  g_sbSuperBType = 0, g_sbSuperBId = 0;
bool g_sbSuperPending = false;

/* Arming, transcribed from sidebar.cpp:2304-2307: enter targeting mode, clear the
   selection, and say "select target". The clear is what makes the targeting cursor
   reachable at all, because the engine reads IsTargettingMode only in the no-selection
   arm of its cursor logic (display.cpp:3279-3327) and so do we. */
void sb_super_arm(const SbEntry& e)
{
    g_sbSuperOn = true;
    g_sbSuperPending = false;
    memset(g_sbSuperName, 0, sizeof(g_sbSuperName));
    strncpy(g_sbSuperName, e.name, sizeof(g_sbSuperName) - 1);
    g_sbSuperBType = e.btype;
    g_sbSuperBId = e.bid;
    printf("SUPER|arm|%s|id=%d\n", g_sbSuperName, g_sbSuperBId);
    fflush(stdout);
    if (g_sb.Unselect) g_sb.Unselect();
    if (g_sb.Speak) g_sb.Speak(33);      /* sfx_vox[33] SELECT1, VOX_SELECT_TARGET */
}

/* Fire at ENGINE PIXELS. The caller owns the pixel conversion because it owns the
   camera; this only knows which special is armed. */
bool sb_super_fire(int px, int py)
{
    if (!g_sbSuperOn) return false;
    if (!g_sb.SuperWeaponReq) {
        printf("SUPER|fire|%s|NO INPUT EXPORTS\n", g_sbSuperName);
        fflush(stdout);
        g_sbSuperOn = false;
        return false;
    }
    g_sb.SuperWeaponReq(SUPERWEAPON_REQUEST_PLACE_SUPER_WEAPON, 0,
                        g_sbSuperBType, g_sbSuperBId, px, py);
    printf("SUPER|fire|%s|id=%d|enginepx=%d,%d\n", g_sbSuperName, g_sbSuperBId, px, py);
    fflush(stdout);
    if (sb_super_can_miss()) {
        /* Still armed: the engine's verdict decides (sb_super_settle, sb_super_engine_arm). */
        g_sbSuperPending = true;
        return true;
    }
    snprintf(g_sbSuperFiredName, sizeof g_sbSuperFiredName, "%s", g_sbSuperName);
    g_sbSuperFiredSerial++;
    g_sbSuperOn = false;           /* one shot arms one launch */
    return true;
}

/* ---- RED ALERT'S TWO-CLICK CHRONOSPHERE, AND THE SPECIALS THAT CAN MISS --------------
 *  The Chronosphere is fired twice. The first shot names a unit: the engine's
 *  Place_Special_Blast (house.cpp, SPC_CHRONOSPHERE) looks for one of the player's own
 *  units, infantry or ships on the clicked cell, and when it finds one it remembers it as
 *  UnitToTeleport, switches its targeting mode to SPC_CHRONO2 and raises
 *  CALLBACK_EVENT_SPECIAL_WEAPON_TARGETTING, because in this DLL the targeting state lives
 *  on the front end's side. The second shot is SPC_CHRONO2 at the destination cell, which
 *  is what moves the unit and spends the charge. A host that ignores the event therefore
 *  never sends the second shot: the click after the first lands as an ordinary click, the
 *  unit stays where it was and the Chronosphere stays charged. sb_super_engine_arm is the
 *  host's half of that event. The Chrono Tank's own jump (unit.cpp, UNIT_CHRONOTANK)
 *  raises the same event and is answered the same way.
 *
 *  THE FIRST SHOT CAN MISS, AND SO CAN THE IRON CURTAIN. Clicked on bare ground, an
 *  enemy or (for the curtain) a soldier, Place_Special_Blast finds nothing to act on and
 *  leaves the targeting mode as it was, so in the 1996 game the cursor stays up and the
 *  next click tries again; the mode is only cleared by a shot that worked. The other
 *  Red Alert specials act on any cell and never miss, so they keep the one-shot rule.
 *  For these two the click leaves the special armed and the engine's answer settles it:
 *  the targeting event (the Chronosphere found its unit), or the sidebar entry no longer
 *  ready (the Iron Curtain was spent). Tiberian Dawn's three always fire and are never
 *  held. */
/* The engine has entered a targeting mode on its own and wants the next click aimed. No
   selection clear and no "select target": the 1996 game says nothing between the
   Chronosphere's two clicks, and its selection is already empty, because arming the
   first one cleared it. Called from the event callback, inside the engine's tick, so it
   only sets state; nothing here calls back into the engine. */
void sb_super_engine_arm(const char* name, int btype, int bid)
{
    g_sbSuperOn = true;
    g_sbSuperPending = false;
    memset(g_sbSuperName, 0, sizeof(g_sbSuperName));
    strncpy(g_sbSuperName, name, sizeof(g_sbSuperName) - 1);
    g_sbSuperBType = btype;
    g_sbSuperBId = bid;
    printf("SUPER|arm|%s|id=%d|by=engine\n", g_sbSuperName, g_sbSuperBId);
    fflush(stdout);
}

/* Read once per sidebar poll. A held special is disarmed when its sidebar entry is no
   longer ready (the shot spent it, which is when the Iron Curtain's sphere plays) or is
   gone (the building that gives it was lost, which also ends the 1996 targeting mode,
   house.cpp Super_Weapon_Handler). SW_Chrono2 has no sidebar entry of its own, and the
   Chrono Tank raises it with no Chronosphere at all, so it is left to its one shot. */
void sb_super_settle(void)
{
    if (!g_sbRa || !g_sbSuperOn || !sb_super_can_miss()) return;
    const int i = sb_find(g_sbSuperName);
    const char* why = i < 0 ? "gone" : (!g_sbState.entry[i].completed ? "spent" : NULL);
    if (!why) return;
    if (g_sbSuperPending && i >= 0) {
        snprintf(g_sbSuperFiredName, sizeof g_sbSuperFiredName, "%s", g_sbSuperName);
        g_sbSuperFiredSerial++;
    }
    g_sbSuperPending = false;
    sb_super_disarm(why);
}

void sb_request(SidebarRequestEnum r, int idx, short cx, short cy)
{
    if (idx < 0 || idx >= (int)g_sbState.entry.size() || !g_sb.SidebarReq) return;
    const SbEntry& e = g_sbState.entry[idx];
    /* EVERY PLACEMENT THAT LEAVES FOR THE ENGINE IS SAID, HERE, where it leaves. The
       SIDEBAR-PLACE line in sb_place_at is printed before the placement is judged, so it
       reads the same whether a placement was refused on this side or sent anyway; this
       line is the only one that tells the two apart. The absolute cell is printed beside
       the grid cell the request carries. */
    if (r == SIDEBAR_REQUEST_PLACE) {
        printf("SIDEBAR-REQUEST|PLACE|%s|cell=%d,%d|grid=%d,%d\n", e.name,
               cx + g_sb.mapX, cy + g_sb.mapY, cx, cy);
        fflush(stdout);
    }
    g_sb.SidebarReq(r, 0, e.btype, e.bid, cx, cy);
}

char g_sbLastBuilt[16] = "";

bool sb_funds_short(const SbEntry& e, long long* money_out, int* owed_out)
{
    if (g_sbRa || !g_sbState.valid || !g_sb.NoFunds) return false;
    if (e.type == SPECIAL || e.completed || e.constructing) return false;
    if (e.busy && !e.onHold) return false;
    const long long money = (long long)g_sbState.credits + (long long)g_sbState.tiberium;
    float left = e.onHold ? 1.0f - e.progress : 1.0f;
    if (left < 0.0f) left = 0.0f;
    const int owed = (int)((float)e.cost * left + 0.5f);
    if (money_out) *money_out = money;
    if (owed_out) *owed_out = owed;
    return owed > 0 && money < owed && money < SB_FUNDS_LOW;
}

/* A start the player asked for: the cameo click and the repeat-last-build key. The queue
   pump and the script's build verb call sb_start directly and stay silent. */
void sb_start_by_player(int idx)
{
    if (idx < 0 || idx >= (int)g_sbState.entry.size()) return;
    char name[16];
    snprintf(name, sizeof name, "%s", g_sbState.entry[idx].name);
    long long money = 0;
    int owed = 0;
    const bool short_of_money = sb_funds_short(g_sbState.entry[idx], &money, &owed);
    sb_start(idx);
    if (short_of_money) g_sb.NoFunds(name, money, owed);
}

int g_sbRunSerial = 0;
bool g_sbQueueOn = true;
int g_sbPumpTick = 0;

void sb_queue_pump(void)
{
    g_sbPumpTick++;
    if (!g_sbQueueOn || !g_sbState.valid) return;
    bool fired = false;
    for (int c = 0; c < SB_QCATS; c++) {
        std::deque<SbQItem>& q = g_sbQ[c];
        SbOpenStart& o = g_sbOpen[c];
        /* The entry left the strip entirely -- the last building that could make it
           died. Drop every one of it and SAY SO; a silent drop looks like the queue
           quietly not working. */
        for (size_t k = 0; k < q.size(); ) {
            const std::pair<int,int> key = q[k].key;
            if (sb_find_key(key) >= 0) { k++; continue; }
            const int n = sb_qcount(c, key);
            printf("SBQUEUE|drop|btype=%d|bid=%d|n=%d|reason=gone\n", key.first, key.second, n);
            fflush(stdout);
            for (size_t j = 0; j < q.size(); ) { if (q[j].key == key) q.erase(q.begin() + j); else j++; }
            if (o.on && o.key == key) o.on = false;
        }
        if (o.on) {
            const int idx = sb_find_key(o.key);
            if (idx < 0) {
                o.on = false;
            } else {
                const SbEntry& e = g_sbState.entry[idx];
                if (e.constructing || e.onHold || e.completed) {
                    /* The factory took it: now it counts. */
                    o.on = false;
                    if (o.queued && !q.empty() && q.front().key == o.key) {
                        g_sbActiveRun[c].key = o.key; g_sbActiveRun[c].run = q.front().run;
                        q.pop_front();
                        printf("SBQUEUE|took|%s|btype=%d|bid=%d|left=%d\n",
                               e.name, e.btype, e.bid, sb_qcount(c, o.key));
                        fflush(stdout);
                    }
                    continue;          /* it is building now, so the category is busy */
                }
                if (g_sbPumpTick - o.tick < SB_QUEUE_WAIT) continue;
                o.on = false;
                if (o.queued) {
                    printf("SBQUEUE|lost|%s|btype=%d|bid=%d|after=%d|retrying\n",
                           e.name, e.btype, e.bid, g_sbPumpTick - o.tick);
                } else {
                    printf("SBQUEUE|untaken|%s|btype=%d|bid=%d|after=%d\n",
                           e.name, e.btype, e.bid, g_sbPumpTick - o.tick);
                }
                fflush(stdout);
            }
        }
        if (fired || q.empty()) continue;
        /* THE FRONT MAY WAIT WITHOUT HOLDING UP THE REST. Busy is category-wide while the
           factory works, so then nothing in the category is startable and the loop below
           finds nothing. But one type can be refused on its own while the factory is idle:
           Red Alert's Yak and MiG read busy while every Airfield already has its plane
           (HouseClass::Is_Hack_Prevented, which the 1996 sidebar darkened the cameo for).
           Such an item keeps its place and costs nothing until an Airfield is free; the
           first startable item behind it goes to the front and is built instead, so a
           waiting Yak does not stop the helicopters queued after it. */
        int k = 0, idx = -1;
        for (; k < (int)q.size(); k++) {
            const int i = sb_find_key(q[k].key);
            if (i < 0) continue;
            const SbEntry& x = g_sbState.entry[i];
            if (!x.busy && !x.constructing && !x.completed && !x.onHold) { idx = i; break; }
        }
        if (idx < 0) continue;
        if (k > 0) {
            const SbQItem moved = q[k];
            const int fi = sb_find_key(q.front().key);
            printf("SBQUEUE|wait|%s|btype=%d|bid=%d|behind=%s\n",
                   fi >= 0 ? g_sbState.entry[fi].name : "-", q.front().key.first,
                   q.front().key.second, g_sbState.entry[idx].name);
            q.erase(q.begin() + k);
            q.push_front(moved);
        }
        const SbEntry& e = g_sbState.entry[idx];
        {
            sb_start(idx);
            o.on = true; o.queued = true; o.key = q.front().key; o.tick = g_sbPumpTick;
            printf("SBQUEUE|pump|%s|btype=%d|bid=%d|left=%d\n",
                   e.name, e.btype, e.bid, sb_qcount(c, o.key) - 1);
            fflush(stdout);
            fired = true;                  /* one per engine frame, maximum */
        }
    }
}

bool sb_queueable(const SbEntry& e)
{
    /* Infantry, vehicles, aircraft and Red Alert's ships. BUILDINGS are excluded on
       purpose and it is not a dodge: a finished building does not auto-exit its factory
       (sidebar.cpp:1704-1709 has no PLACE event for RTTI_BUILDING), so it sits completed
       and busy until a human places it. A building queue needs a "hold the next one until
       this one is placed" rung and deserves its own decision. */
    return e.type == INFANTRY_TYPE || e.type == UNIT_TYPE || e.type == AIRCRAFT_TYPE || (g_sbRa && e.type == VESSEL_TYPE);
}

/* The entry in a category's factory: building or held, not yet finished. */
int sb_active_index(int cat)
{
    for (size_t i = 0; i < g_sbState.entry.size(); i++) {
        const SbEntry& e = g_sbState.entry[i];
        if (e.type == SPECIAL || sb_qcat(e) != cat) continue;
        if ((e.constructing || e.onHold) && !e.completed) return (int)i;
    }
    return -1;
}

/* Add one to the back of the entry's category, unless that unit type already has
   SB_QUEUE_MAX waiting. Returns how many of it are queued afterwards. */
int sb_queue_add(const SbEntry& e)
{
    const int c = sb_qcat(e);
    const std::pair<int,int> key(e.btype, e.bid);
    int n = sb_qcount(c, key);
    if (n >= SB_QUEUE_MAX) return n;
    /* The same type straight after the last item, or after the one in the factory,
       continues that run; anything else starts a new one. */
    std::deque<SbQItem>& q = g_sbQ[c];
    SbQItem it; it.key = key; it.run = 0;
    if (!q.empty()) {
        if (q.back().key == key) it.run = q.back().run;
    } else {
        const int a = sb_active_index(c);
        if (a >= 0 && g_sbState.entry[a].btype == key.first && g_sbState.entry[a].bid == key.second)
            it.run = sb_active_run(c, key);
        else if (g_sbOpen[c].on && g_sbOpen[c].key == key && g_sbActiveRun[c].key == key)
            it.run = g_sbActiveRun[c].run;      /* a start not yet taken */
    }
    if (!it.run) it.run = ++g_sbRunSerial;
    q.push_back(it);
    return n + 1;
}

/* Take the LAST queued one of this unit type off (the one that would have been built
   last). Returns how many are left. A start already sent for the front of the queue is
   in the engine's hands: the item is no longer counted, but the category stays occupied
   until the factory takes or drops it, so nothing is fired alongside it. */
int sb_queue_sub(const SbEntry& e)
{
    const int c = sb_qcat(e);
    const std::pair<int,int> key(e.btype, e.bid);
    std::deque<SbQItem>& q = g_sbQ[c];
    for (size_t k = q.size(); k-- > 0; ) {
        if (q[k].key != key) continue;
        if (k == 0 && g_sbOpen[c].on && g_sbOpen[c].queued && g_sbOpen[c].key == key)
            g_sbOpen[c].queued = false;
        q.erase(q.begin() + k);
        /* Taking an item out can close a gap between two runs of one type: Medium Tank,
           Jeep, Medium Tank with the Jeep removed is one unbroken run of tanks again. The
           later run joins the earlier one, so the strip keeps ONE card for it and that
           card does not swap for another when the first tank leaves the factory. The
           earlier run is the item before the gap, or the item in the factory when the gap
           was at the front. */
        if (k < q.size()) {
            int joinRun = 0;
            if (k > 0) {
                if (q[k - 1].key == q[k].key) joinRun = q[k - 1].run;
            } else {
                const int a = sb_active_index(c);
                if (a >= 0 && g_sbState.entry[a].btype == q[0].key.first &&
                    g_sbState.entry[a].bid == q[0].key.second &&
                    g_sbActiveRun[c].key == q[0].key && g_sbActiveRun[c].run)
                    joinRun = g_sbActiveRun[c].run;
            }
            if (joinRun && joinRun != q[k].run) {
                const int oldRun = q[k].run;
                for (size_t j = k; j < q.size() && q[j].run == oldRun; j++) q[j].run = joinRun;
            }
        }
        break;
    }
    return sb_qcount(c, key);
}

SbClickBuild sb_click_build(int idx)
{
    if (idx < 0 || idx >= (int)g_sbState.entry.size()) return SBCB_NONE;
    const SbEntry& e = g_sbState.entry[idx];
    const bool qable = g_sbQueueOn && sb_queueable(e);
    if (e.onHold || e.completed) { sb_start_by_player(idx); return SBCB_START; }
    if (qable && (e.constructing || sb_cat_occupied(e))) {
        const int c = sb_qcat(e);
        if (!e.constructing) {
            /* Queued behind something else: say what held the category, so a gate can
               tell a click caught inside a match's order lookahead (open=1, busy=0)
               from one behind a factory already at work. */
            printf("SBQUEUE|behind|%s|busy=%d|waiting=%d|open=%d\n", e.name,
                   e.busy ? 1 : 0, (int)g_sbQ[c].size(), g_sbOpen[c].on ? 1 : 0);
        }
        const int n = sb_queue_add(e);
        printf("SBQUEUE|add|%s|btype=%d|bid=%d|n=%d\n", e.name, e.btype, e.bid, n);
        fflush(stdout);
        return SBCB_QUEUED;
    }
    if (e.constructing) return SBCB_NONE;
    sb_start_by_player(idx);
    if (qable) {
        const int c = sb_qcat(e);
        SbOpenStart& o = g_sbOpen[c];
        o.on = true; o.queued = false; o.key = std::make_pair(e.btype, e.bid);
        o.tick = g_sbPumpTick;
        g_sbActiveRun[c].key = o.key; g_sbActiveRun[c].run = ++g_sbRunSerial;
    }
    return SBCB_START;
}

void sb_start_placement(int idx)
{
    sb_request(SIDEBAR_REQUEST_START_PLACEMENT, idx, 0, 0);
    g_sbPlaceIdx = idx;
    if (idx >= 0 && idx < (int)g_sbState.entry.size()) {
        g_sbPlaceBType = g_sbState.entry[idx].btype;
        g_sbPlaceBId   = g_sbState.entry[idx].bid;
    }
}

void sb_cancel_placement(void)
{
    /* Cancel from the REMEMBERED identity, not from the index, so this still reaches the
       engine when the strip no longer holds the entry -- which is exactly the case that
       used to strand the player in placement mode. */
    if (g_sbPlaceBType >= 0 && g_sb.SidebarReq)
        g_sb.SidebarReq(SIDEBAR_CANCEL_PLACE, 0, g_sbPlaceBType, g_sbPlaceBId, 0, 0);
    else if (g_sbPlaceIdx >= 0)
        sb_request(SIDEBAR_CANCEL_PLACE, g_sbPlaceIdx, 0, 0);
    g_sbPlacing = false;
    g_sbPlaceIdx = -1;
    g_sbPlaceBType = g_sbPlaceBId = -1;
}

/* Every cell the pending building would cover, bib included, is on the playable map. */
bool sb_footprint_on_map(int cellx, int celly)
{
    if (g_sbPlaceIdx < 0 || g_sbPlaceIdx >= (int)g_sbState.entry.size()) return false;
    const SbEntry& e = g_sbState.entry[g_sbPlaceIdx];
    const int origin = celly * SB_STRIDE + cellx;
    for (size_t k = 0; k < e.occupy.size(); k++) {
        const int c = origin + e.occupy[k];
        if (!sb_on_play_map(c % SB_STRIDE, c / SB_STRIDE)) return false;
    }
    return true;
}

/* Would the pending building be legal with its ORIGIN on this absolute cell?
   Proximity on the origin (the engine folded the footprint into that test, but not the
   map's edge), every occupied cell generally clear, and every occupied cell on the
   playable map. */
bool sb_legal_origin(int cellx, int celly)
{
    if (!g_sbPlacing || g_sbPlaceIdx < 0
        || g_sbPlaceIdx >= (int)g_sbState.entry.size()) return false;
    int oi = sb_grid_index(cellx, celly);
    if (oi < 0 || !g_sbPlaceProx[oi]) return false;
    if (!sb_footprint_on_map(cellx, celly)) return false;
    const SbEntry& e = g_sbState.entry[g_sbPlaceIdx];
    int origin = celly * SB_STRIDE + cellx;
    for (size_t k = 0; k < e.occupy.size(); k++) {
        int c = origin + e.occupy[k];
        int i = sb_grid_index(c % SB_STRIDE, c / SB_STRIDE);
        if (i < 0 || !g_sbPlaceClear[i]) return false;
    }
    return true;
}

/* WHY THIS ORIGIN WAS REFUSED, in one word, or NULL when there is no word to give.

   The engine's verdict is a bit with no reason attached, so the footprint is walked in
   the same order sb_legal_origin walks it and the first cell that will not take a
   foundation is put to the host. Turning "no" into "no, there is a tree here" is the
   whole difference between a rule and a bug.

   OUT OF RANGE IS A DIFFERENT REFUSAL and must not borrow this one's words. The cursor
   still paints red outside the proximity region, and naming a tree under a footprint
   that was never going to be allowed there anyway would be a true sentence answering
   the wrong question, so the proximity test comes first and silences everything else.

   A footprint cell off the grid is left unnamed rather than guessed at: the host has no
   object out there to name. */
const char* sb_place_blocker(int cellx, int celly)
{
    if (!g_sb.CellBlocker || !g_sbPlacing || g_sbPlaceIdx < 0
        || g_sbPlaceIdx >= (int)g_sbState.entry.size()) return 0;
    int oi = sb_grid_index(cellx, celly);
    if (oi < 0 || !g_sbPlaceProx[oi]) return 0;
    const SbEntry& e = g_sbState.entry[g_sbPlaceIdx];
    int origin = celly * SB_STRIDE + cellx;
    for (size_t k = 0; k < e.occupy.size(); k++) {
        int c = origin + e.occupy[k];
        int cxx = c % SB_STRIDE, cyy = c / SB_STRIDE;
        int i = sb_grid_index(cxx, cyy);
        if (i < 0 || g_sbPlaceClear[i]) continue;
        const char* n = g_sb.CellBlocker(cxx, cyy);
        if (n && *n) return n;
    }
    return 0;
}

/* Commit. cell_x/cell_y handed to the DLL are GRID indices, not engine cells. */
bool sb_place_at(int cellx, int celly)
{
    if (!g_sbPlacing || g_sbPlaceIdx < 0) return false;
    int gx = cellx - g_sb.mapX, gy = celly - g_sb.mapY;
    if (gx < 0 || gy < 0 || gx >= g_sb.mapW || gy >= g_sb.mapH) return false;
    const bool onmap = sb_footprint_on_map(cellx, celly);
    printf("SIDEBAR-PLACE|%s|cell=%d,%d|grid=%d,%d|legal=%d%s\n",
           g_sbState.entry[g_sbPlaceIdx].name, cellx, celly, gx, gy,
           sb_legal_origin(cellx, celly) ? 1 : 0,
           onmap ? "" : "|REFUSED off the map");
    /* A FOUNDATION OFF THE MAP IS NOT SENT. The engine would refuse it when the order runs
       (sb_on_play_map), and in a lockstep match placement mode has already ended by then,
       so the player would lose the cursor with the building still in its factory and
       nothing said. Refused here, placement mode stays on and the refusal is said in the
       engine's own words. Every other refusal still goes to the engine, which stays the
       authority on the ground itself. */
    if (!onmap) {
        fflush(stdout);
        if (g_sb.SayCannotPlace) g_sb.SayCannotPlace();
        return false;
    }
    sb_request(SIDEBAR_REQUEST_PLACE, g_sbPlaceIdx, (short)gx, (short)gy);
    g_sbLastPlaceX = cellx;
    g_sbLastPlaceY = celly;
    return true;
}

/* First legal origin, scanning the grid in reading order. Used by the script's
   "place NAME auto" so a headless run needs no hand-picked cell. */
bool sb_first_legal(int* cx, int* cy)
{
    if (!g_sbPlacing) return false;
    for (int y = 0; y < g_sb.mapH; y++)
        for (int x = 0; x < g_sb.mapW; x++)
            if (sb_legal_origin(g_sb.mapX + x, g_sb.mapY + y)) {
                *cx = g_sb.mapX + x; *cy = g_sb.mapY + y; return true;
            }
    return false;
}

GunHudLayout sb_gun_layout(int fbw, int fbh)
{
    const int scale = std::max(1, std::min(fbw / 850, fbh / 500));
    const int width = fbw / scale;
    const bool compact = width < 570;
    const int radar_w = compact ? DB_RAD_I_WIDTH + 4 : 184;
    const int radar_x = fbw - (radar_w + 8) * scale;
    return {scale, std::max(0, std::min(452, width - radar_w - 24)),
            36 + 16 * g_sb.GunPlayers, radar_x, radar_w, compact ? DB_RAD_I_HEIGHT + 4 : 187,
            radar_x + (compact ? 2 : 11) * scale, (compact ? 10 : 21) * scale,
            compact ? DB_RAD_I_WIDTH : 160, compact ? DB_RAD_I_HEIGHT : 144, compact};
}

void sb_layout(int fbw, int fbh)
{
    /* Scene fallback and mode switching can change Enabled between draws. Never show TD art in RA. */
    if(g_sbRa)g_hudNew=sb_hud_active();
    if (g_sb.Layout) g_sb.Layout(fbw, fbh);
    /* The magnification is WHOLE-NUMBER for both HUDs, for the same reason: anything else
       resamples pixel art. The two differ only in how tall one native screen is, 200 rows
       for the DOS bar and 480 for the 640x480 one.

       This branch used to allow HALF steps, so a 720-row window drew the bar at 1.5x to
       fill the height exactly. GL_NEAREST does not save you there: at 1.5x one source
       pixel in every two is doubled and the other is not, so glyph stems come out
       alternately 1 and 2 screen pixels wide. the project owner read that off the screen as the cameo
       captions being "slightly scrambled, not 1:1", and he was right - it was never the
       cameo art, it was this line.

       It also shrank the cursor: g_dbScale took the whole part of 1.5, so the pointer
       drew at 1x over a 1.5x panel.

       The cost of insisting on whole numbers is letterboxing: 720 rows now draw the bar
       at 1x and centre it. Run the window at a multiple of 480 - 960 is 2x - to fill the
       height AND stay pixel-exact. The launchers do that. */
    if (sb_hud_active()) {
        /* ON A RETINA WINDOW the zoom is chosen in window POINTS and then multiplied by the
           whole pixels per point (g_fxHidpi, 1 on any other window), so the bar stays the
           physical size it has on a 1x window: chosen straight from the doubled pixel
           height, the rounding could land one whole step larger. */
        const int hp = g_fxHidpi > 1 ? g_fxHidpi : 1;
        int s = (fbh / hp) / (eh_enabled()?EH_MAX_H:H6_BAR_H);
        if (s < 1) s = 1;
        /* ONE ZOOM UP WHEN THE FULL HOUSING LEAVES A QUARTER OF THE WINDOW EMPTY. The tabbed
           HUD grows into spare height by adding build rows, so its "largest zoom that
           fits" need not be the one at which all of its rows fit. Taken literally that
           rule drew it at 1x, 693 rows tall, on any window between 693 and 1385 rows: a
           1080-row screen (or a window just short of 1440) showed the bar over the top two
           thirds or the top half with the rest empty, and since -2x of 1x is still 1x the
           UI scale row changed nothing either. The next zoom is taken when the 1x housing
           covers less than three quarters of the height and the next zoom still leaves
           room for four build rows (TD: 309 + 4 x 48 = 501 native rows; RA's taller rows
           need only three for the same 501). The width rule below still has the last
           word. */
        if (eh_enabled()) {
            const int pts = fbh / hp;
            if (EH_MAX_H * s * 4 < pts * 3 && pts / (s + 1) >= 501) s++;
        }
        while (s > 1 && H6_BAR_W * s * 3 > fbw / hp) s--;
        /* THE UI SCALE: the largest zoom divided by the player's divisor and
           ROUNDED to a whole number, never below 1. Whole numbers only, for the reason
           the comment above gives: at 1692 rows the largest is 3, so -2x is 3/2 rounded
           to 2 and -3x and -4x are both 1. The rows and the width follow the zoom below,
           so a smaller bar shows more build rows, which is the point of it. */
        if (g_sbUiDiv > 1) {
            const int t = (s + g_sbUiDiv / 2) / g_sbUiDiv;
            s = t < 1 ? 1 : t;
        }
        s *= hp;
        g_h6Scale = (float)s;
        g_dbScale = s;                                   /* same scale: the cursor matches */
        /* THE LETTERBOX IS SPENT ON BUILD ROWS INSTEAD OF BLACK. The whole-number zoom
           above is kept exactly as it was -- pixel-exactness is not negotiable, and the
           comment over it explains why -- so what is left over is height the bar can
           GROW into rather than height it has to be centred in. At 1692 rows the zoom is
           3, that leaves 564 bar-pixels against an authored 480, and 84 of those buy one
           more row of two cameos. See hud640.h. */
        g_h6Rows = hud640_rows_for(fbh / s);
        g_dbW = (float)H6_BAR_W * g_h6Scale;
        g_dbH = (float)hud640_bar_h(g_h6Rows) * g_h6Scale;
        if(rah_enabled()) {
            while(s>hp && (216+320)*s>fbw)s-=hp;
            g_h6Scale=(float)s;g_dbScale=s;g_h6Rows=std::max(2,std::min(6,(fbh/s-309)/64));g_dbW=RAH_W*s;g_dbH=rah_height(g_h6Rows)*s;
        }else if(eh_enabled()) {
            g_h6Rows=(fbh/s-309)/48;
            if(g_h6Rows<3)g_h6Rows=3;if(g_h6Rows>8)g_h6Rows=8;
            g_dbW=172.0f*s;g_dbH=(float)hud_enhanced_height(g_h6Rows)*s;
        }
    } else {
        /* Keep the tactical map's whole-pixel zoom independent of the Win95
           sidebar. Five build rows need 448 native pixels, so a 16:9 window
           uses a smaller sidebar while its units keep their existing size. */
        int s = fbh / DB_SCREEN_H;
        if (g_sbRa && g_fx.dos_classic) {
            int unit = fbw / 640;
            const int heightUnit = fbh / 352;
            if (unit > heightUnit) unit = heightUnit;
            if (unit < 1) unit = 1;
            g_ra95WorldScale = classic_large() ? classic_fit_scale(fbh) : unit;
            g_ra95UiScale = (float)fbh / 480.0f;
            if (g_ra95UiScale > (float)unit) g_ra95UiScale = (float)unit;
            if (g_ra95UiScale < 1.0f) g_ra95UiScale = 1.0f;
            s = (int)floorf(2.0f * g_ra95UiScale + 0.5f);
            g_ra95Height = (int)floorf((float)fbh / g_ra95UiScale + 0.01f);
            if (g_ra95Height > RA95_MAX_H) g_ra95Height = RA95_MAX_H;
            g_ra95ExtraRows = g_ra95Height < 400 ? -1 : (g_ra95Height - 400) / 48;
            if (g_ra95ExtraRows > DB_RA95_MAX_EXTRA_ROWS)
                g_ra95ExtraRows = DB_RA95_MAX_EXTRA_ROWS;
            g_ra95Pad = g_ra95Height - (400 + 48 * g_ra95ExtraRows);
            g_ra95ViewW = (int)floorf(((float)fbw - 160.0f * g_ra95UiScale)
                                          / (float)g_ra95WorldScale);
            g_ra95ViewH = fbh / g_ra95WorldScale;
        } else if (s < 1) s = 1;
        if (g_fx.dos_classic && !g_sbRa) {
            while (s > 1 && DB_SCREEN_W * s > fbw) s--;
        } else if (!g_fx.dos_classic) {
            while (s > 1 && DB_SIDEBARWIDTH * s * 3 > fbw) s--;
        }
        g_dbScale = s;
        g_dbW = g_sbRa && g_fx.dos_classic
              ? 160.0f * g_ra95UiScale : (float)(DB_SIDEBARWIDTH * s);
        g_dbH = g_sbRa && g_fx.dos_classic
              ? (float)g_ra95Height * g_ra95UiScale : (float)DB_SCREEN_H * s;
    }
    g_dbX0 = (float)fbw - g_dbW;
    const bool tdClassic = g_fx.dos_classic && !sb_hud_active() && !g_sbRa;
    const bool tdLarge = tdClassic && classic_large();
    if (tdClassic && !tdLarge)
        g_dbX0 = floorf(((float)fbw - 320.0f * g_dbScale) * 0.5f) + sb_td_classic_view_w() * g_dbScale;
    g_tdWorldScale = tdLarge ? classic_fit_scale(fbh) : g_dbScale;
    /* rounded up, so that no black line is left beside or under the map */
    g_tdViewW = tdLarge ? ((int)g_dbX0 + g_tdWorldScale - 1) / g_tdWorldScale : sb_td_classic_view_w();
    g_tdViewH = tdLarge ? (fbh + g_tdWorldScale - 1) / g_tdWorldScale : 200;
    /* THE DRAWER OFFSET, applied in exactly ONE place so the hit test, the item rects,
       the minimap hotspot, the wheel and the edge-scroll suppression all follow for free
       -- every one of them reads g_dbX0. Gated on the new HUD: the DOS bar shares g_dbX0
       and is not part of this. */
    if (sb_hud_active())
        g_dbX0 += (float)g_h6SlideX * g_h6Scale;
    /* Enhanced chrome starts at the viewport top. Any spare height stays below
       the panel; drawing and hit tests share this origin. */
    g_dbY0 = eh_enabled() || tdLarge ? 0.0f : floorf(((float)fbh - g_dbH) * 0.5f);
    g_dbFbw = fbw;
    g_dbFbh = fbh;
    /* A new layout starts every composed HUD surface afresh (hud_compose.h). */
    {
        static int lastW = -1, lastH = -1, lastRows = -1, lastDbScale = -1;
        static float lastScale = -1.0f;
        if (fbw != lastW || fbh != lastH || g_h6Rows != lastRows || g_h6Scale != lastScale
            || g_dbScale != lastDbScale) {
            lastW = fbw; lastH = fbh; lastRows = g_h6Rows; lastScale = g_h6Scale;
            lastDbScale = g_dbScale;
            hud_gen_bump();
        }
    }
}

float sb_dos_px(void)
{
    /* The same predicate sb_layout, sb_item_rect and the 640 hit test branch on, so a
       plate can never pick a scale the geometry around it disagrees with. Both values are
       written by sb_layout, which the draw path runs before either of these overlays. */
    if (sb_hud_active()) return g_h6Scale * SB_HUD640_DOS_ZOOM;
    if (g_sbRa && g_fx.dos_classic) return 2.0f * g_ra95UiScale;
    return (float)g_dbScale;
}

/* HALF THAT, IN WHOLE STEPS.

   The two plates that ask sb_dos_px -- the hover tooltip and the queue count -- were both
   coming out at twice the size they want. Measured at the default 1280x720 window: the
   640 HUD put the 44x22 "Med. Tank" plate on screen at 88x44 and the 9x9 queue plate at
   18x18 on a 61x45 cameo, and the DOS bar put the same two at 132x66 and 27x27 on a 96x72
   cameo. The longest name in the table is 114 DOS pixels wide, which ran 228 across next
   to a bar 160 wide.

   HALVING THE PLATE IS NOT HALVING THE SCALE. A magnification that is not a whole number
   is the exact fault this pair was corrected for once already: under GL_NEAREST one source
   row in two is doubled and the other is not, so the 6-point font grows seams and the
   plate changes shape from one window size to the next instead of growing with the
   interface around it. So the half is taken in WHOLE STEPS, and never below one.

   ON THE 640 HUD IT IS EXACTLY HALF AT EVERY WINDOW SIZE, because a DOS pixel there is two
   HUD pixels of a whole-number zoom. Half of an even number is whole, so the halved plate
   lands on the HUD's own pixel grid, which is the grid its chrome art is drawn on.

   AN ODD DOS-BAR ZOOM HAS NO HALF, and 3 is what a 720-row window gives. The step is taken
   UPWARDS there, 3 to 2 and 5 to 3, which is a little over half. The step below is one
   screen pixel per DOS pixel, and a digit 7 pixels tall next to captions the same bar
   draws 21 pixels tall is not an improvement. Even zooms are exactly half, so the two
   answers differ only where they must. */
float sb_dos_px_half(void)
{
    /* Derived from sb_dos_px rather than from g_dbScale and g_h6Scale directly, so the
       plate and the interface can never disagree about which zoom they are on. That
       function is a whole number in both of its arms, so recovering the integer and
       halving it cannot land between steps. */
    const int s = (int)(sb_dos_px() + 0.5f);
    const int h = (s + 1) / 2;
    return (float)(h < 1 ? 1 : h);
}

/* THE THREE PLATES THAT ARE PINNED TO THE WINDOW, NOT TO THE BAR.
   sb_over_panel asks "is this in the right-hand column", which is the bar. The OPTIONS
   plate sits at the far LEFT of the window and was in no test at all: the click fell
   through to the map, and update_cursor never took its panel branch, so the 1995 pointer
   was suppressed and the cartridge's 3-D cursor drew in the WORLD -- underneath the
   sidebar overlay. That is literally "the mouse cursor goes behind it".

   Deliberately expressed against fbw rather than g_dbX0: the two right-hand plates stay
   pinned to the window edge while the bar slides out from under them. */
SbHit sb_chrome_hit(float col, float row, int fbw, int fbh)
{
    if (!g_sbOn) return SBH_NONE;
    if (g_sb.GunPlayers) {
        const int scale = sb_gun_layout(fbw, fbh).scale;
        return col >= 0 && col < H6_BAR_W * scale && row >= 0 && row < H6_TAB_H * scale
            ? SBH_OPTIONS : SBH_NONE;
    }
    if (!sb_hud_active()) return SBH_NONE;
    sb_layout(fbw, fbh);
    {
        const float th = (float)H6_TAB_H * g_h6Scale;
        if(rah_enabled()){
            if(row<0||row>=th)return SBH_NONE;
            const int left=fbw<696*g_h6Scale?132:160;
            if(col>=0&&col<left*g_h6Scale)return SBH_OPTIONS;
            if(codex_available()&&col>=left*g_h6Scale&&col<2*left*g_h6Scale)return SBH_DATABASE;
            if(col>=fbw-376*g_h6Scale&&col<fbw-216*g_h6Scale)return SBH_CREDITS;
            if(col>=fbw-216*g_h6Scale&&col<fbw)return SBH_SIDEBAR;
            return SBH_NONE;
        }
        if(eh_enabled()) {
            float w=(fbw<664*g_h6Scale?148:160)*g_h6Scale,side=184*g_h6Scale;
            if(row<g_dbY0||row>=g_dbY0+th)return SBH_NONE;
            if(col>=0&&col<w)return SBH_OPTIONS;
            if(codex_available()&&col>=w&&col<2*w)return SBH_DATABASE;
            if(col>=fbw-side-160*g_h6Scale&&col<fbw-side)return SBH_CREDITS;
            if(col>=fbw-side&&col<fbw)return SBH_SIDEBAR;
            return SBH_NONE;
        }
        if (row < g_dbY0 || row >= g_dbY0 + th) return SBH_NONE;
        if (col >= 0.0f && col < g_dbW)                            return SBH_OPTIONS;
        if (codex_available() && col >= g_dbW && col < 2.0f * g_dbW) return SBH_DATABASE;
        if (col >= (float)fbw - 2.0f * g_dbW && col < (float)fbw - g_dbW) return SBH_CREDITS;
        if (col >= (float)fbw - g_dbW && col < (float)fbw)          return SBH_SIDEBAR;
    }
    return SBH_NONE;
}

bool sb_over_panel(float col, float row, int fbw, int fbh)
{
    if (!g_sbOn) return false;
    if (g_sb.GunPlayers) {
        const GunHudLayout layout = sb_gun_layout(fbw, fbh);
        const int s = layout.scale;
        return sb_chrome_hit(col, row, fbw, fbh) != SBH_NONE
            || gun_game_reward_over(col, row, fbw, fbh)
            || (col >= 8 * s && col < (8 + layout.score_w) * s
                && row >= 28 * s && row < (28 + layout.score_h) * s)
            || (col >= layout.radar_x && col < layout.radar_x + layout.radar_w * s
                && row >= 8 * s && row < (8 + layout.radar_h) * s);
    }
    sb_layout(fbw, fbh);
    if(rah_enabled()){
        if(sb_chrome_hit(col,row,fbw,fbh)!=SBH_NONE)return true;
        int x,y;sb_screen_to_h6(col,row,&x,&y);
        if(x>=0&&x<216&&y>=18&&y<rah_height(g_h6Rows))return true;
        if(x>=-63&&x<0&&y>=27&&y<192){const H6_Asset *a=hud640_asset(g_raHudPack,"wing");return a&&a->rgba[((y-27)*85+x+63)*4+3]!=0;}
        return false;
    }
    if(eh_enabled()) {
        int x,y;sb_screen_to_h6(col,row,&x,&y);
        if(sb_chrome_hit(col,row,fbw,fbh)!=SBH_NONE)return true;
        if(x>=-12&&x<172&&y>=18&&y<205){
            const H6_Asset *a=hud640_asset(g_h6Pack,"eh_map");int lx=x+12,ly=y-18;
            if(lx<12||lx>=172||ly<12||ly>=175)return a->rgba[(ly*184+lx)*4+3]!=0;
            return true;
        }
        if(x>=-12&&x<172&&y>=205&&y<hud_enhanced_height(g_h6Rows)){
            const H6_Asset *a=hud640_asset(g_h6Pack,"eh_body");int lx=x+12,ly=y-205,h=hud_enhanced_height(g_h6Rows)-205;
            if(ly>=h-48)ly=440+ly-(h-48);
            if(lx<12||lx>=172||ly<24||ly>=440)return a->rgba[(ly*184+lx)*4+3]!=0;
            return true;
        }
        if(x>=-73&&x< -12&&y>=32&&y<191){const H6_Asset *a=hud640_asset(g_h6Pack,"eh_wing");return a->rgba[((y-32)*85+x+73)*4+3]!=0;}
        return false;
    }
    /* The whole right-hand column, letterbox bands included: those bands are the panel's
       own bezel, not tactical view, and a click or an edge-scroll there is not the map's. */
    return (col >= g_dbX0 && col < (float)fbw && row >= 0 && row < (float)fbh)
           || sb_chrome_hit(col, row, fbw, fbh) != SBH_NONE;
}

int g_ehCategory=0, g_ehTop[5]={0,0,0,0,0};

void eh_refresh(void) {
    g_ehItems.clear();
    if(g_sbSpectator) return;
    for(int pass=0;pass<2;++pass)
    for(size_t k=0;k<(g_sbRa?sizeof(rah_catalog)/sizeof(rah_catalog[0]):sizeof(eh_catalog)/sizeof(eh_catalog[0]));k++) {
        const EH_Catalog& a=g_sbRa?rah_catalog[k]:eh_catalog[k];
        if(a.category!=g_ehCategory || (a.faction==g_sb.nod ? 0 : 1)!=pass) continue;
        EH_Display d={-1,&a,a.name};
        for(size_t i=0;i<g_sbState.entry.size();i++) if(!strcasecmp(a.name,g_sbState.entry[i].name)) {d.engine=(int)i;break;}
        /* Live entries remain authoritative, including captured-faction builds.
           Locked entries need the brain's mission/match potential, not a guessed
           comparison with the catalog's multiplayer tech level. */
        if (a.faction!=g_sb.nod && (d.engine>=0 || !eh_potential(a.name))) continue;
        if (d.engine<0 && !eh_potential(a.name)) continue;
        bool duplicate=false;
        for(size_t i=0;i<g_ehItems.size();++i) if(!strcasecmp(a.name,g_ehItems[i].name)) duplicate=true;
        if(!duplicate)g_ehItems.push_back(d);
    }
    for(size_t i=0;i<g_sbState.entry.size();i++) {
        const SbEntry& e=g_sbState.entry[i];if(eh_category(e)!=g_ehCategory)continue;
        bool found=false;for(size_t k=0;k<g_ehItems.size();k++)if(g_ehItems[k].engine==(int)i)found=true;
        if(!found){EH_Display d={(int)i,0,e.name};g_ehItems.push_back(d);}
    }
    int maximum=((int)g_ehItems.size()+1)/2-g_h6Rows;if(maximum<0)maximum=0;
    if(g_ehTop[g_ehCategory]>maximum)g_ehTop[g_ehCategory]=maximum;
    if(g_ehTop[g_ehCategory]<0)g_ehTop[g_ehCategory]=0;
}

void sb_clamp_top(void)
{
    for (int c = 0; c < DB_COLUMNS; c++) {
        int maxtop = sb_col_count(c) - sb_visible_rows();
        if (maxtop < 0) maxtop = 0;
        if (g_sbTop[c] > maxtop) g_sbTop[c] = maxtop;
        if (g_sbTop[c] < 0) g_sbTop[c] = 0;
    }
}

/* Where the Map button was drawn, in screen pixels, off the same two rectangles
   sb_hit_dos and sb_hit_h6 test -- so what a script clicks and what the click path
   resolves are one description, exactly as sb_item_rect does it for the cameos. */
void sb_map_button_centre(float* col, float* row)
{
    if (sb_hud_active()) {
        *col = g_dbX0 + ((float)H6_BTN_MAP_X + (float)H6_BTN_MAP_W * 0.5f) * g_h6Scale;
        *row = g_dbY0 + ((float)H6_BTN_MAP_Y + (float)H6_BTN_MAP_H * 0.5f) * g_h6Scale;
        return;
    }
    sb_dos_to_screen(g_sbRa ? 294 : DB_MAP_X, g_sbRa ? 75 : DB_REPAIR_Y, col, row);
    *col += (float)(g_sbRa ? 17 : DB_MAP_W) * sb_dos_px() * 0.5f;
    *row += (float)(g_sbRa ? 14 : DB_BUTTON_HEIGHT) * sb_dos_px() * 0.5f;
}

/* item index -> screen rect; false when it is scrolled out of the four visible slots */
bool sb_item_rect(int idx, float* x0, float* y0, float* x1, float* y1)
{
    if (idx < 0 || idx >= (int)g_sbState.entry.size()) return false;
    const SbEntry& e = g_sbState.entry[idx];
    if(eh_enabled()) {
        eh_refresh();int at=-1;
        for(size_t k=0;k<g_ehItems.size();k++)if(g_ehItems[k].engine==idx){at=(int)k;break;}
        int r=at/2-g_ehTop[g_ehCategory];
        if(at<0||r<0||r>=g_h6Rows)return false;
        if(rah_enabled()){*x0=g_dbX0+(RAH_GRID_X+(at%2)*RAH_DX)*g_h6Scale;*y0=g_dbY0+(RAH_GRID_Y+r*RAH_DY)*g_h6Scale;*x1=*x0+RAH_CW*g_h6Scale;*y1=*y0+RAH_CH*g_h6Scale;return true;}
        *x0=g_dbX0+H6_COL_X[at%2]*g_h6Scale;
        *y0=g_dbY0+(hud640_row_y(r)+66)*g_h6Scale;
        *x1=*x0+61*g_h6Scale;*y1=*y0+45*g_h6Scale;return true;
    }
    sb_clamp_top();
    int rowInCol = idx - sb_col_base(e.column) - g_sbTop[e.column];
    if (rowInCol < 0 || rowInCol >= sb_visible_rows() + (sb_partial_row_pixels() > 0)) return false;
    if (sb_hud_active()) {
        /* the same rectangles sb_hit_h6 tests, so what sbitem reports and what a click
           lands on are one description, not two */
        *x0 = g_dbX0 + (float)H6_COL_X[e.column] * g_h6Scale;
        *y0 = g_dbY0 + (float)hud640_row_y(rowInCol) * g_h6Scale;
        *x1 = *x0 + (float)H6_CELL_W * g_h6Scale;
        *y1 = *y0 + (float)H6_CELL_H * g_h6Scale;
        return true;
    }
    sb_dos_to_screen(sb_strip_x(e.column), (g_sbRa ? 90 : DB_COLUMN_Y) + rowInCol * DB_OBJECT_HEIGHT, x0, y0);
    *x1 = *x0 + (float)DB_OBJECT_WIDTH * sb_dos_px();
    *y1 = *y0 + (float)(rowInCol == sb_visible_rows()
        ? sb_partial_row_pixels() : DB_OBJECT_HEIGHT) * sb_dos_px();
    return true;
}

/* Draw_Names into an 8-bit surface. ox,oy is the interior origin and iw,ih its size, so
   one function serves the DOS bar's 72x69 hole and the art HUD's 136x120 box. The bezel
   and the black fill are NOT drawn here: both HUDs have already put them down off
   radar_active, which is where 1995's two unconditional opening calls landed. */
void sb_roster_draw(DB_Surface* s, const DB_Pack* p, int ox, int oy, int iw, int ih)
{
    const DB_Font* f = db_font(p, "GRAD6FNT");
    unsigned char fp[16];
    const int step = 7;                  /* 6 * factor + 1, factor 1   radar.cpp:1886 */
    const int rightx = ox + iw - 2;      /* radar.cpp:1880 */
    int y = oy, i;

    if (!f) f = db_font(p, "6POINT");
    if (!f) return;
    sb_roster_refresh();

    db_font_palette_grad(fp, g_sbRa ? SB_ROSTER_HEADER_RA : (unsigned char)DB_LTGREY, DB_TBLACK);
    db_print(s, f, "Name:", ox, y, fp, DB_FONT6_XSPACING);
    {
        const char* k = "Kills:";
        db_print(s, f, k, rightx - db_string_width(f, k, DB_FONT6_XSPACING), y, fp,
                 DB_FONT6_XSPACING);
    }
    y += step;
    db_line_h(s, ox, ox + iw - 1, y, DB_LTGREY);   /* radar.cpp:1888 */
    y += 2;

    for (i = 0; i < g_sbRosterN && y + 6 <= oy + ih; i++) {
        const SbRosterRow& r = g_sbRosterRow[i];
        const unsigned char col = r.defeated ? sb_roster_defeated_ink() : sb_roster_ink(r.colour);
        char txt[16];
        snprintf(txt, sizeof txt, "%s", r.name);
        if (!txt[0]) continue;           /* radar.cpp:1940: a nameless seat draws nothing */
        if (strlen(txt) > 9) { txt[9] = '.'; txt[10] = 0; }
        db_font_palette_grad(fp, col, DB_TBLACK);
        db_print(s, f, txt, ox, y, fp, DB_FONT6_XSPACING);
        /* THE RIGHT HAND COLUMN SAYS WHAT HAPPENED TO THEM. A living commander shows
           their kills; one who has been defeated or has surrendered shows that they are
           watching instead, because a kill count stops meaning anything the moment it
           stops changing. The row was ALREADY dimmed to grey for a defeated player and
           nothing else said so -- and seat colour 6 IS grey, so for that one seat a
           defeat was invisible.

           TWO WORDS, PICKED BY WHAT FITS. This list lives in the radar hole, which is
           70px wide on the DOS bar and 130px on the 640 art HUD, and it has to share
           that line with the name: SPECTATOR is 54px, which fits beside a name on the
           big HUD and cannot on the small one. So the long word is used when there is
           room for it and the short one when there is not, rather than truncating a
           player's name to three letters to make a label fit. */
        {
            char right[16];
            if (r.defeated) {
                const int used = ox + db_string_width(f, txt, DB_FONT6_XSPACING) + 3;
                snprintf(right, sizeof right, "SPECTATOR");
                if (rightx - db_string_width(f, right, DB_FONT6_XSPACING) < used)
                    snprintf(right, sizeof right, "SPEC");
            } else {
                snprintf(right, sizeof right, "%2d", r.kills);
            }
            db_print(s, f, right,
                     rightx - db_string_width(f, right, DB_FONT6_XSPACING), y, fp,
                     DB_FONT6_XSPACING);
        }
        y += step;
    }
}

unsigned char g_sbRosterPx[160 * 160];

void sb_roster_rgba(unsigned char* rgba, int w, int h, const DB_Pack* p)
{
    DB_Surface s;
    if (!rgba || !p || w<=0 || h<=0 || w>160 || h>160) return;
    memset(g_sbRosterPx, DB_BLACK, sizeof g_sbRosterPx);
    db_surface_init(&s, w, h, g_sbRosterPx);
    db_clip_reset(&s);
    sb_roster_draw(&s, p, 2, 2, w - 4, h - 4);
    db_surface_to_rgba(&s, p->pal8, rgba, 0);
}

/* ---- engine state -> DB_State ------------------------------------------------------ *
 * Straight transcription, no interpretation. The one judgement call is `darken`, and
 * sidebar.cpp:1855-1868 makes it for us: an item WITH a factory never darkens, an item
 * without one darkens exactly when a factory of its own RTTI is busy, which is what the
 * DLL reports as Busy.
 * ------------------------------------------------------------------------------------ */
void sb_fill_dos_state(void)
{
    db_state_clear(&g_dbState);
    g_dbState.nod = g_sb.nod ? 1 : 0;

    for (size_t i = 0; i < g_sbState.entry.size(); i++) {
        const SbEntry& e = g_sbState.entry[i];
        const int col = (e.column && DB_COLUMNS > 1) ? 1 : 0;
        const int slot = db_state_add(&g_dbState, col, sb_art_name(e.name));
        if (slot < 0) continue;
        DB_Slot* s = &g_dbState.items[col][slot];
        /* Buildables[].Factory != -1 is the union of the three states the DLL splits it
           into; SPECIALs (the superweapons) always report as producing. */
        const bool factory = e.constructing || e.onHold || e.completed || (e.type == SPECIAL);
        s->producing = factory ? 1 : 0;
        s->ready = e.completed ? 1 : 0;
        s->onhold = e.onHold ? 1 : 0;
        /* Progress is Completion()/STEP_COUNT, a float in 0..1 (dllinterface.cpp:4205),
           so the wedge stage is Progress * 108 bounded to the 0..107 the engine uses;
           dosbar.c then draws CLOCK.SHP frame stage+1 (sidebar.cpp:1977). */
        const int steps = g_sbRa ? 54 : DB_STEP_COUNT;
        int stage = (int)(e.progress * (float)steps + 0.5f);
        if (stage < 0) stage = 0;
        if (stage > steps - 1) stage = steps - 1;
        s->completion = stage;
        s->darken = (!factory && e.busy) ? 1 : 0;
        if (getenv("OPENCNC3D_CLOCKDBG"))
            fprintf(stderr, "CLOCKDBG|%s|prog=%.3f|producing=%d|ready=%d|stage=%d|darken=%d\n",
                    e.name, e.progress, s->producing, s->ready, stage, s->darken);
    }

    sb_clamp_top();
    g_dbState.top[0] = g_sbTop[0];
    g_dbState.top[1] = g_sbTop[1];

    g_dbState.repair_on = g_sbRepairOn ? 1 : 0;
    g_dbState.sell_on = g_sbSellOn ? 1 : 0;
    g_dbState.repair_disabled = g_sbState.repairEnabled ? 0 : 1;
    g_dbState.sell_disabled = g_sbState.sellEnabled ? 0 : 1;
    /* sidebar.cpp:401-405 is one test: `if (IsRadarActive || GameToPlay != GAME_NORMAL)
       Zoom->Enable(); else Zoom->Disable();`. In a multiplayer game the Map button is
       LIVE whether or not the player has a radar, because its other job -- the player
       list -- does not need one. The Roster hook is exactly "this is not a campaign". */
    g_dbState.map_disabled =
        (g_sbState.radarActive || g_sbRadarForce || g_sb.Roster) ? 0 : 1;
    /* AND THE PLAYER LIST RAISES IT TOO. That is not a special case, it is Draw_Names'
       own first two statements: CC_Draw_Shape(RadarAnim, RADAR_ACTIVATED_FRAME, ...) and
       a Fill_Rect of the interior in BLACK, run with no test in front of them at all
       (radar.cpp:1871-1873). This flag is what db_draw_sidebar draws the ACTIVATED frame
       and fills black on, and what it otherwise leaves the full house-logo plate up for
       (dosbar.c:641-648); it is also what hud640_draw_bar swaps for the faction emblem
       (hud640.c:345-353). Without the term a radarless skirmish -- which is every
       skirmish until somebody builds a Communications Center -- printed the roster
       straight onto the emblem, on both HUDs. */
    g_dbState.radar_active =
        (sb_roster_shown()
         || ((g_sbState.radarActive || g_sbRadarForce) && g_sbRadarShown)) ? 1 : 0;

    /* power.cpp:425 Power_Height turns watts into bar pixels: six equal fractions of the
       remaining bar per 100 units, so the gauge is logarithmic and never runs off the
       top. Reproduced here because the DLL hands us the raw watts. */
    {
        const int lim = DB_POW_HEIGHT - 2;
        int v[2] = { g_sbState.powerProduced, g_sbState.powerDrained };
        for (int k = 0; k < 2; k++) {
            int value = v[k] < 0 ? 0 : v[k];
            int num = value / 100;                      /* POWER_STEP_LEVEL  power.h:101 */
            int ret = 0;
            for (int lp = 0; lp < num; lp++) {
                ret = ret + ((lim - ret) / 6);          /* POWER_STEP_FACTOR power.h:102 */
                value -= 100;
            }
            if (value) ret = ret + ((((lim - ret) / 6) * value) / 100);
            if (ret < 0) ret = 0;
            if (ret > lim) ret = lim;
            v[k] = ret;
        }
        g_dbState.power_total = v[0];
        g_dbState.power_drain = v[1];
        /* The RAW watts travel alongside the pixels, because the colour rule is a watt
           test and the geometry is a pixel one. See DB_State's own note. */
        g_dbState.power_watts = g_sbState.powerProduced;
        g_dbState.drain_watts = g_sbState.powerDrained;
    }
}

float g_mouseScrC = -1.0f, g_mouseScrR = -1.0f;
bool g_sbOptionsReq = false;
bool g_sbDatabaseReq = false;
bool g_sbCodexUp = false;
SbHit g_sbHover = SBH_NONE;
int   g_sbHoverCol = -1;
int   g_sbHoverSlot = -1;
SbHit g_sbPress = SBH_NONE;
int   g_sbPressCol = -1;

void sb_draw_panel_ra95(int fbw, int fbh)
{
    DB_Surface surf;
    sb_layout(fbw, fbh);
    const float unit = g_ra95UiScale;
    sb_pointer_refresh(fbw, fbh);
    sb_fill_dos_state();
    const int ra95Height = g_ra95Height;
    /* The authored 400-row chrome is composed before the 360-row variant
       removes one cameo row. Keep the temporary surface at least 400 high. */
    const int composeHeight = ra95Height < 400 ? 400 : ra95Height;
    db_surface_init(&surf, 640, composeHeight, g_ra95Screen);
    memset(g_ra95Screen, DB_BLACK, (size_t)640 * composeHeight);
    db_draw_ra_sidebar_win95(&surf, g_ra95Pack, &g_dbState,
                              g_sbState.valid ? g_sbState.creditsCounter : 0,
                              g_ra95ExtraRows, g_ra95Pad);
    /* THE MISSION TIMER PLATE (tab.cpp:154-159, credits.cpp:153-176), in the arrangement
       the credits and Sidebar plates above already use, Options.ToggleSidebar's: TABS
       frame 4 (lit) or 2 at (320 - EVA_WIDTH * 3) * RESFACTOR = 160, directly left of
       the credits plate, with the time centred on 120 * RESFACTOR = 240 in the credits'
       own font. It goes up below as a third 160x14 strip, left of the credits strip. */
    char timerText[24];
    bool timerLight = false;
    const bool timer = sb_mission_timer(timerText, sizeof timerText, &timerLight);
    if (timer)
        db_draw_ra_timer_tab(&surf, g_ra95Pack, timerText, timerLight ? 4 : 2, 160, 240);
    g_sbDrawnTimer = timer ? g_sbState.missionTimer : -1;
    g_sbDrawnTimerLight = timer && timerLight ? 1 : 0;
    snprintf(g_sbDrawnTimerText, sizeof g_sbDrawnTimerText, "%s", timer ? timerText : "");

    /* RadarPlot still writes the engine's indexed map at DOS coordinates. The
       Win95 radar opening is exactly twice the source rectangle in each axis. */
    if (g_dbState.radar_active && (sb_roster_shown() || g_sb.RadarPlot)) {
        DB_Surface radar;
        db_surface_init(&radar, DB_SCREEN_W, DB_SCREEN_H, g_dbScreen);
        memset(g_dbScreen, DB_BLACK, sizeof g_dbScreen);
        if (sb_roster_shown())
            sb_roster_draw(&radar, g_dbPack, 246, 14, 73, 65);
        else
            g_sb.RadarPlot(&radar, g_dbPack, 1);
        for (int y = 0; y < 130; y++)
            for (int x = 0; x < 146; x++)
                g_ra95Screen[(28+y)*640+492+x] =
                    g_dbScreen[(14+y/2)*DB_SCREEN_W+246+x/2];
    }
    {
        const unsigned char ix = g_ra95Screen[(351+48*g_ra95ExtraRows+g_ra95Pad)*640+492];
        g_sbDrawnDosIndex = ix;
        g_sbDrawnDosPower = ix == 3 || ix == 4 ? 0
                          : ix == 214 || ix == 211 ? 1
                          : ix == 235 || ix == 230 ? 2 : -1;
    }

    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_BLEND);
    glColor4f(1,1,1,1);
    const int chunks = (ra95Height + 199) / 200;
    for (int part = 0; part <= chunks + (timer ? 1 : 0); part++) {
        const bool credit = part == chunks;
        const bool timerPlate = part == chunks + 1;
        const int xsrc = timerPlate ? 160 : credit ? 320 : 480;
        const int ysrc = credit || timerPlate ? 0 : part * 200;
        const int height = credit || timerPlate ? 14
                         : ra95Height - ysrc < 200 ? ra95Height - ysrc : 200;
        DB_Surface crop;
        for (int y = 0; y < height; y++)
            memcpy(g_ra95Crop+y*160,
                   g_ra95Screen+(ysrc+y)*640+xsrc, 160);
        crop.w = 160; crop.h = height; crop.px = g_ra95Crop;
        db_clip_reset(&crop);
        /* A part whose indexed pixels and palette are the ones its texture was last
           converted from keeps the texture as it is (hud_compose.h). */
        static HudIndexed parts[RA95_CHUNKS + 2];
        const size_t cropBytes = (size_t)160 * height;
        if (hud_indexed_fresh(parts[part], g_ra95Tex[part], g_ra95Crop, cropBytes,
                              g_ra95Pack->pal8)) {
            g_hudSkipped++;
            if (hud_compose_verify()) {
                db_surface_to_rgba(&crop, g_ra95Pack->pal8, g_ra95RGBA, 0);
                hud_verify_compare("ra95", parts[part].rgba.data(), g_ra95RGBA, cropBytes * 4);
            }
            glBindTexture(GL_TEXTURE_2D, g_ra95Tex[part]);
        } else {
        db_surface_to_rgba(&crop, g_ra95Pack->pal8, g_ra95RGBA, 0);
        if (!g_ra95Tex[part]) {
            /* static: 256 KB is too much for a stack that commits page by page (a refused
               page is a stack overflow), and the bytes are the same zeros either way */
            static unsigned char zero[256*256*4];
            glGenTextures(1, &g_ra95Tex[part]);
            glBindTexture(GL_TEXTURE_2D, g_ra95Tex[part]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, zero);
        }
        glBindTexture(GL_TEXTURE_2D, g_ra95Tex[part]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 160, height,
                        GL_RGBA, GL_UNSIGNED_BYTE, g_ra95RGBA);
        g_hudComposed++;
        hud_indexed_store(parts[part], g_ra95Tex[part], g_ra95Crop, cropBytes,
                          g_ra95Pack->pal8, g_ra95RGBA);
        }
        {
            const float x0 = timerPlate ? g_dbX0-320*unit
                           : credit ? g_dbX0-160*unit : g_dbX0;
            const float x1 = x0 + 160*unit;
            const float y0 = g_dbY0 + ysrc*unit;
            const float y1 = y0 + height*unit;
            const float u = 160.0f/256.0f, v = (float)height/256.0f;
            glBegin(GL_QUADS);
            glTexCoord2f(0,0); glVertex2f(x0,y0);
            glTexCoord2f(u,0); glVertex2f(x1,y0);
            glTexCoord2f(u,v); glVertex2f(x1,y1);
            glTexCoord2f(0,v); glVertex2f(x0,y1);
            glEnd();
        }
    }
    glDisable(GL_TEXTURE_2D);
}

void sb_draw_panel(int fbw, int fbh)
{
    if (!g_sbOn) return;
    /* Only the Classic Red Alert panel draws the mission timer, and it sets this again
       itself; any other panel drawn this frame showed none. */
    g_sbDrawnTimer = -1;
    g_sbDrawnTimerLight = 0;
    g_sbDrawnTimerText[0] = 0;
    if (g_sb.GunPlayers) { sb_draw_gun_hud(fbw, fbh); return; }
    if (sb_hud_active()) { sb_draw_panel_640(fbw, fbh); return; }
    if (g_sbRa && g_ra95Pack && g_fx.dos_classic) {
        sb_draw_panel_ra95(fbw, fbh);
        return;
    }
    if (!g_dbPack) return;
    sb_layout(fbw, fbh);
    /* THE DOS PATH REFRESHES THE HOVER TOO. Only sb_draw_panel_640 did, so on the DOS bar
       -- which is what bare cnc_eyes draws, and what every gate that does not set
       OPENCNC3D_HUD=new sees -- g_sbHover was whatever the last 640 frame or the last script
       verb left it. Nothing depended on it before the tooltip, which is why it was never
       noticed. */
    sb_pointer_refresh(fbw, fbh);

    /* 1. rasterise --------------------------------------------------------------- */
    db_surface_init(&g_dbSurf, DB_SCREEN_W, DB_SCREEN_H, g_dbScreen);
    memset(g_dbScreen, DB_BLACK, sizeof(g_dbScreen));
    sb_fill_dos_state();
    if (g_sbRa) db_draw_ra_sidebar(&g_dbSurf, g_dbPack, &g_dbState);
    else db_draw_sidebar(&g_dbSurf, g_dbPack, &g_dbState);
    /* radar.cpp:356-360: in player-name mode Draw_It draws the names and RETURNS, so the
       plot never runs. db_draw_sidebar above has already laid down the ACTIVATED bezel
       and filled its interior black, because sb_fill_dos_state raises radar_active for
       the list -- which is Draw_Names' own unconditional opening pair (radar.cpp:
       1871-1873) -- so the names land on the ground 1995 gave them whether or not this
       player has a radar.
       RED ALERT'S HOLE IS ITS OWN: RadY 7, RadOffX 6, RadOffY 7, 73x65 (redalert/radar.cpp),
       six lines below Tiberian Dawn's, which put the header on the frame's top band. The
       Windows 95 bar below draws the list into the same rectangle. Its buttons stand in
       the bottom of that hole and Draw_Names draws them again after the names. */
    if (sb_roster_shown() && g_sbRa) {
        sb_roster_draw(&g_dbSurf, g_dbPack, 246, 14, 73, 65);
        db_draw_ra_buttons(&g_dbSurf, g_dbPack, &g_dbState);
    }
    else if (sb_roster_shown())
        sb_roster_draw(&g_dbSurf, g_dbPack,
                       DB_RAD_X + DB_RAD_OFF_X, DB_RAD_Y + DB_RAD_OFF_Y,
                       DB_RAD_I_WIDTH, DB_RAD_I_HEIGHT);
    else if (g_sb.RadarPlot)
        g_sb.RadarPlot(&g_dbSurf, g_dbPack, g_dbState.radar_active);
    /* CreditsCounter, not Credits: the engine's own animated display value, which is
       CreditClass tracking Available_Money() = credits PLUS harvested tiberium in
       storage, with the 1995 count-up/count-down motion. Plain Credits excludes
       tiberium, so a harvester unloading never moved the number on screen. */
    db_draw_credits_tab(&g_dbSurf, g_dbPack,
                        g_sbState.valid ? g_sbState.creditsCounter : 0);

    /* WHAT THE POWER GAUGE WAS FILLED WITH, read off the rasterised screen. The pixel is
       the bottom row of the fill (db_draw_power fills bottom - ph + 1 .. bottom - 1 over
       DB_POW_X + 2 .. DB_POW_X + 5), where neither the tick marks, which the fill covers,
       nor the drain marker, which sits at bottom - dh, can be. An empty gauge leaves the
       light grey inside of the bar there and reads -1. */
    {
        const unsigned char ix = g_sbRa
            ? g_dbScreen[175 * DB_SCREEN_W + 246]
            : g_dbScreen[(DB_POW_Y + DB_POW_HEIGHT - 2) * DB_SCREEN_W + DB_POW_X + 3];
        g_sbDrawnDosIndex = ix;
        g_sbDrawnDosPower = g_sbRa
            ? (ix == 3 || ix == 4 ? 0 : ix == 214 || ix == 211 ? 1 : ix == 235 || ix == 230 ? 2 : -1)
            : (ix == DB_GREEN ? 0 : ix == DB_YELLOW ? 1 : ix == DB_RED ? 2 : -1);
    }

    /* 2. one conversion ---------------------------------------------------------- */
    for (int y = 0; y < SB_TEX_H; y++)
        memcpy(g_dbCrop + (size_t)y * SB_TEX_W,
               g_dbScreen + (size_t)y * DB_SCREEN_W + SB_TEX_X, SB_TEX_W);
    /* The crop and the palette are the conversion's whole input, so a crop equal to the
       one the texture was last converted from needs neither the conversion nor the
       upload (hud_compose.h). The 8-bit compose above still runs every frame: the power
       readout just above is read off it. */
    static HudIndexed dosCrop;
    const bool cropFresh = hud_indexed_fresh(dosCrop, g_dbTex, g_dbCrop, sizeof g_dbCrop,
                                             g_dbPack->pal8);
    {
        DB_Surface crop;
        crop.w = SB_TEX_W; crop.h = SB_TEX_H; crop.px = g_dbCrop;
        db_clip_reset(&crop);
        if (!cropFresh || hud_compose_verify())
            db_surface_to_rgba(&crop, g_dbPack->pal8, g_dbRGBA, 0);
    }
    if (cropFresh) {
        g_hudSkipped++;
        if (hud_compose_verify())
            hud_verify_compare("dosbar", dosCrop.rgba.data(), g_dbRGBA, sizeof g_dbRGBA);
        glBindTexture(GL_TEXTURE_2D, g_dbTex);
    } else {

    /* 3. one upload -------------------------------------------------------------- */
    if (!g_dbTex) {
        std::vector<unsigned char> zero((size_t)SB_TEX_POT * SB_TEX_POT * 4, 0);
        glGenTextures(1, &g_dbTex);
        glBindTexture(GL_TEXTURE_2D, g_dbTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        /* NOT registered: UI art is never bilinear. See fx_filter.h. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SB_TEX_POT, SB_TEX_POT, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &zero[0]);
    }
    glBindTexture(GL_TEXTURE_2D, g_dbTex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SB_TEX_W, SB_TEX_H,
                    GL_RGBA, GL_UNSIGNED_BYTE, g_dbRGBA);
    g_hudComposed++;
    hud_indexed_store(dosCrop, g_dbTex, g_dbCrop, sizeof g_dbCrop, g_dbPack->pal8, g_dbRGBA);
    }

    /* 4. the letterbox, in the DOS screen's own opaque black ---------------------- */
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glColor3ub(g_dbPack->pal8[DB_BLACK * 3 + 0], g_dbPack->pal8[DB_BLACK * 3 + 1],
               g_dbPack->pal8[DB_BLACK * 3 + 2]);
    glBegin(GL_QUADS);
    sb_quad(g_dbX0, 0.0f, (float)fbw, (float)fbh);
    glEnd();

    /* 5. two quads --------------------------------------------------------------- */
    const float u = 1.0f / (float)SB_TEX_POT, v = 1.0f / (float)SB_TEX_POT;
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glBegin(GL_QUADS);
    {   /* the sidebar column: DOS x 240..319, the full 200 rows */
        const float su0 = (float)(DB_SIDE_X - SB_TEX_X) * u, su1 = (float)SB_TEX_W * u;
        const float sv0 = 0.0f, sv1 = (float)SB_TEX_H * v;
        const float x0 = g_dbX0, y0 = g_dbY0, x1 = g_dbX0 + g_dbW, y1 = g_dbY0 + g_dbH;
        glTexCoord2f(su0, sv0); glVertex2f(x0, y0);
        glTexCoord2f(su1, sv0); glVertex2f(x1, y0);
        glTexCoord2f(su1, sv1); glVertex2f(x1, y1);
        glTexCoord2f(su0, sv1); glVertex2f(x0, y1);
    }
    {   /* the credits plate: DOS x 160..239, rows 0..7. In DOS it butts up against the
           left edge of the sidebar tab, and that is where it goes here too. */
        const float cu0 = 0.0f, cu1 = (float)(DB_SIDE_X - SB_TEX_X) * u;
        const float cv0 = 0.0f, cv1 = (float)DB_TAB_HEIGHT * v;
        const float x1 = g_dbX0, x0 = g_dbX0 - (float)(DB_EVA_WIDTH * g_dbScale);
        const float y0 = g_dbY0, y1 = g_dbY0 + (float)(DB_TAB_HEIGHT * g_dbScale);
        glTexCoord2f(cu0, cv0); glVertex2f(x0, y0);
        glTexCoord2f(cu1, cv0); glVertex2f(x1, y0);
        glTexCoord2f(cu1, cv1); glVertex2f(x1, y1);
        glTexCoord2f(cu0, cv1); glVertex2f(x0, y1);
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

unsigned long g_h6Uploads=0, g_h6UploadSkips=0, g_h6UploadBytes=0;

void h6_upload(GLuint* tex, const unsigned char* rgba, int w, int h)
{
    /* Whatever wrote these pixels, a composed surface's key no longer describes them;
       a path that keeps a key stores it again after this returns (hud_compose.h). */
    hud_forget_tex(tex);
    const bool fresh=!*tex;
    if (!*tex) {
        std::vector<unsigned char> zero((size_t)H6_POT_W * H6_POT_H * 4, 0);
        glGenTextures(1, tex);
        glBindTexture(GL_TEXTURE_2D, *tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        /* NOT registered: UI art is never bilinear. See fx_filter.h. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, H6_POT_W, H6_POT_H, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, &zero[0]);
    }
    glBindTexture(GL_TEXTURE_2D, *tex);
    int first=0,last=h;
    const size_t row=(size_t)w*4, bytes=row*(size_t)h;
    if (w>0 && h>0 && h6_mirror_usable(bytes)) {
        H6UploadMirror& m=g_h6UploadMirror[tex];
        if (!fresh && m.name==*tex && m.w==w && m.h==h && m.pixels.size()==bytes) {
            if (!memcmp(m.pixels.data(),rgba,bytes)) { g_h6UploadSkips++; return; }
            while (first<h && !memcmp(m.pixels.data()+(size_t)first*row,rgba+(size_t)first*row,row)) first++;
            while (last>first && !memcmp(m.pixels.data()+(size_t)(last-1)*row,rgba+(size_t)(last-1)*row,row)) last--;
        }
        m.name=*tex; m.w=w; m.h=h; m.pixels.assign(rgba,rgba+bytes);
    }
    /* Whole rows remain tightly packed, preserving the original unpack contract. */
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, first, w, last-first, GL_RGBA, GL_UNSIGNED_BYTE,
                   rgba+(size_t)first*row);
    g_h6Uploads++; g_h6UploadBytes+=(unsigned long)(row*(size_t)(last-first));
}

/* THE ROWS y0..y1 OF A SURFACE WHOSE TEXTURE ALREADY HOLDS EVERY OTHER ROW, after a patch
   that changed only those rows. Only they are compared with the mirror (instead of the
   whole surface) and only the changed ones among them are sent, and the mirror is kept
   equal to the texture, so a later h6_upload of the whole surface stays exact. The
   texture must exist: the caller composes the whole surface through h6_upload when it
   does not. */
void h6_upload_rows(GLuint* tex, const unsigned char* rgba, int w, int h, int y0, int y1)
{
    hud_forget_tex(tex);
    if (y0<0) y0=0;
    if (y1>h) y1=h;
    if (!*tex || w<=0 || y0>=y1) return;
    glBindTexture(GL_TEXTURE_2D, *tex);
    const size_t row=(size_t)w*4, bytes=row*(size_t)h;
    int first=y0,last=y1;
    if (h6_mirror_usable(bytes)) {
        std::map<GLuint*,H6UploadMirror>::iterator it=g_h6UploadMirror.find(tex);
        if (it!=g_h6UploadMirror.end() && it->second.name==*tex && it->second.w==w
            && it->second.h==h && it->second.pixels.size()==bytes) {
            unsigned char* m=it->second.pixels.data();
            while (first<last && !memcmp(m+(size_t)first*row,rgba+(size_t)first*row,row)) first++;
            while (last>first && !memcmp(m+(size_t)(last-1)*row,rgba+(size_t)(last-1)*row,row)) last--;
            if (first==last) { g_h6UploadSkips++; return; }
            memcpy(m+(size_t)first*row,rgba+(size_t)first*row,row*(size_t)(last-first));
        }
    }
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, first, w, last-first, GL_RGBA, GL_UNSIGNED_BYTE,
                   rgba+(size_t)first*row);
    g_h6Uploads++; g_h6UploadBytes+=(unsigned long)(row*(size_t)(last-first));
}

void h6_tex_quad(GLuint tex, int tw, int th, float x0, float y0, float x1, float y1)
{
    const float u = (float)tw / (float)H6_POT_W, v = (float)th / (float)H6_POT_H;
    glBindTexture(GL_TEXTURE_2D, tex);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x0, y0);
    glTexCoord2f(u,    0.0f); glVertex2f(x1, y0);
    glTexCoord2f(u,    v);    glVertex2f(x1, y1);
    glTexCoord2f(0.0f, v);    glVertex2f(x0, y1);
    glEnd();
}

/* Fill H6_State from the same engine snapshot the DOS path uses, so the two never
   disagree about what is on. */
void h6_fill_state(H6_State* st)
{
    memset(st, 0, sizeof *st);
    /* How tall the bar is this frame. sb_layout has already decided it from the screen
       height; the module is told rather than left to work it out, so the composite, the
       hit test and the upload are all reading one number. */
    st->rows = g_h6Rows;
    /* The meter shows OUTPUT against the WHOLE BAR, on the scale the DOS bar already
       computed into g_dbState (power.cpp:425 Power_Height, six equal fractions of what
       is left per 100 watts), so the two sidebars agree on what "full" means instead of
       each inventing a scale.
       IT USED TO NORMALISE AGAINST ITSELF -- span = max(total, drain), level =
       total/span -- which meant that the moment output equalled or beat drain the meter
       read 100%, whatever the numbers were. A base with two power plants and almost no
       draw showed a completely full bar, which is the "far too much power in the meter"
       players reported. That was the ORIGINAL defect on the board ("power_level is 100
       whenever output >= drain, so the meter is pinned full") and v0.5.9 only added the
       overdraw colour beside it without ever fixing the fill. Against the full bar,
       two power plants read about a third, which is what the DOS gauge shows. */
    {
        const int lim = DB_POW_HEIGHT - 2;          /* the same ceiling Power_Height uses */
        int total = g_dbState.power_total;
        st->power_level = lim > 0 ? (total * 100) / lim : 0;
        if (st->power_level < 0)   st->power_level = 0;
        if (st->power_level > 100) st->power_level = 100;
        /* AND THE DRAIN, in the same bar pixels against the same ceiling, which is what
           the meter was missing: output alone cannot tell a base with two idle plants
           from a base overdrawing them. g_dbState.power_drain is the very number the DOS
           bar puts its own POWER marker at, so the two sidebars mark one level rather
           than each computing a level of its own. */
        const int drain = g_dbState.power_drain;
        st->power_drain_level = lim > 0 ? (drain * 100) / lim : 0;
        if (st->power_drain_level < 0)   st->power_drain_level = 0;
        if (st->power_drain_level > 100) st->power_drain_level = 100;
        /* The overdraw warning, on the SAME watt rule the DOS bar uses (power.cpp:
           475-482), so the two sidebars cannot disagree about whether the base is in
           trouble. Until v0.5.9 the art HUD had no warning at all: one green meter
           whatever the drain was doing.
           The colour was the half of this that needed no new asset. The other half, a
           distinct DRAIN THRESHOLD tick, was owed for a while and now exists as art:
           meter_drain in the HUD pack, the DOS gauge's own POWER mark redrawn at the
           art HUD's scale, placed against this same level by hud640.c. */
        const int pw = g_dbState.power_watts, dw = g_dbState.drain_watts;
        st->power_color = (dw > pw * 2) ? 2 : (dw > pw ? 1 : 0);
    }
    st->credits      = g_sbState.valid ? g_sbState.creditsCounter : 0;
    st->radar_active = g_dbState.radar_active;
    /* The pixels, without which radar_active means nothing: hud640_draw_bar tests BOTH
       and falls back to the emblem if either is missing. */
    if (sb_roster_shown() && g_dbPack) {
        /* The list, not the plot, and in the same box on both HUDs because it is the same
           1995 control: the DOS hole is 72x69, this one is 136x120, and the only thing
           that changes is how many rows fit. radar_active was raised for the list by
           sb_fill_dos_state just above -- Draw_Names' unconditional ACTIVATED bezel,
           radar.cpp:1871-1873 -- so hud640_draw_bar blits these pixels instead of the
           faction emblem (hud640.c:345-353) with or without a radar. */
        sb_roster_rgba(g_h6Radar, rah_enabled()?156:eh_enabled()?160:H6_RADAR_W, rah_enabled()?151:eh_enabled()?144:H6_RADAR_H, g_dbPack);
        st->radar_rgba = g_h6Radar;
    } else if (st->radar_active && g_sb.RadarPlotRGBA && g_dbPack) {
        g_sb.RadarPlotRGBA(g_h6Radar, rah_enabled()?156:eh_enabled()?160:H6_RADAR_W, rah_enabled()?151:eh_enabled()?144:H6_RADAR_H, g_dbPack, 1);
        st->radar_rgba = g_h6Radar;
    }
    st->nod          = g_dbState.nod;
    /* Repair and Sell are IsToggleType, so they have an engaged look on top of the two
       pointer states; DOS did the same job by turning the caption red
       (textbtn.cpp:336). Map is momentary, so it never reaches H6_FR_ACTIVE. */
    /* GONE, NOT GREYED, and that is forced rather than chosen: the button art carries
       four frames -- resting, hover, pressed, engaged -- and no disabled one, so there is
       nothing to draw a dead button WITH. An absence is honest; a resting plate that
       refuses the press is not. */
    st->repair_frame = g_sbSpectator ? -1
                     : sb_frame_for(SBH_REPAIR, -1, g_sbRepairOn ? 1 : 0);
    st->sell_frame   = g_sbSpectator ? -1
                     : sb_frame_for(SBH_SELL,   -1, g_sbSellOn   ? 1 : 0);
    st->map_frame    = sb_frame_for(SBH_MAP,    -1, 0);
    st->options_frame = sb_frame_for(SBH_OPTIONS, -1, 0);
    /* THE OPEN CODEX LATCHES THE PLATE DOWN. The tab strips carry three frames, not the
       four the buttons carry, so "latched" is the PRESSED frame rather than a fourth
       that does not exist -- asking for H6_FR_ACTIVE here would index past the strip. */
    st->database_frame = g_sbCodexUp ? H6_FR_PRESSED : sb_frame_for(SBH_DATABASE, -1, 0);
    st->credits_frame = sb_frame_for(SBH_CREDITS, -1, 0);
    /* The handle reads "engaged" while the drawer is closed, which is the one piece of
       state a player cannot otherwise see once the bar is off screen. */
    st->sidebar_frame = sb_frame_for(SBH_SIDEBAR, -1, g_h6SlideTarget ? 1 : 0);
    /* Four arrows, two per column, laid out up/down/up/down. The arrow strips carry no
       engaged frame - scrolling is momentary. */
    {
        int a;
        for (a = 0; a < 4; a++)
            st->arrow_frame[a] = sb_frame_for((a & 1) ? SBH_DOWN : SBH_UP, a / 2, 0);
    }

    /* The build slots. The engine's own list, scrolled by TopIndex exactly as the DOS
       strip does, so both HUDs show the same items in the same order.

       THE CELL IS COMPOSED IN 8-BIT FIRST, on a 32x24 surface, with dosbar.c's own
       routines: db_draw_shape for the cameo, db_draw_shape_ghost for the build clock and
       the "factory already busy" darken, db_draw_shape_centered for the READY and HOLDING
       pips. That matters. CLOCK.SHP is a solid GREEN wedge and the wedge is not painted,
       it is a LOOKUP on the destination pixel through the pack's own translucency table
       (sidebar.cpp:1307, TLucentType ClockCols = {GREEN, LTGREY, 180, 0}). Rebuilding
       that as an alpha blend in RGBA would be a guess at the table. Composing in the
       engine's own colour space and converting once at the end is exact.

       TWO CAMEO SOURCES, ONE COMPOSITOR. If cameos95.pack is loaded and carries this
       buildable, the cell is composed at the full 61x45 opening from the C&C95 art and
       written out 1:1. Otherwise it falls back to the DOS 32x24 cameo, composed at 32x24
       and doubled on the way out. Doubling is whole-number, so no pixel is resampled.
       The fallback is per-item, not per-run: eight buildables have no C&C95 cameo (see
       tools/sidebar_redesign/cameos95.py) and they keep their DOS art rather than show
       something that is not them.

       The 2x pack carries its own CLOCK and PIPS at 2x so the overlays match the bigger
       cell. Its CLOCK is 64x48 against a 61x45 cell, so it is drawn at (-1,-1) to centre
       it; db_draw_shape_ghost clips negative coordinates, so that costs nothing. */
    if(eh_enabled())return;
    for (int c = 0; c < H6_COLUMNS && c < DB_COLUMNS; c++) {
        for (int r = 0; r < g_h6Rows; r++) {
            const int slot = c + r * H6_COLUMNS;
            const int idx  = g_dbState.top[c] + r;
            const DB_Slot* it;
            const DB_Shape *cameo, *clock, *pips;
            const DB_Pack* cp;
            static unsigned char cellpx[H6_CAMEO_W * H6_CAMEO_H];
            static unsigned char refpx[H6_CAMEO_W * H6_CAMEO_H];
            const unsigned char* tdr;
            DB_Surface cell;
            unsigned char* dst;
            int cw, chh, ox, oy, y, x;

            if (idx >= g_dbState.count[c]) continue;
            it = &g_dbState.items[c][idx];
            if (!it->cameo[0]) continue;

            cp = NULL;
            cameo = NULL;
            if (g_h6CamPack) {
                cameo = db_shape(g_h6CamPack, it->cameo);
                if (cameo) cp = g_h6CamPack;
            }
            if (!cameo) {
                cameo = db_shape(g_dbPack, it->cameo);
                cp = g_dbPack;
            }
            if (!cameo || !cp) continue;
            /* the project owner's art is keyed by the buildable's own ident, so it is independent of
               which DOS/C&C95 pack supplied the shape and the overlays. NULL simply means
               he has not drawn this one and the old path stands. */
            tdr = h6_tdr_find(it->cameo);
            clock = db_shape(cp, "CLOCK");
            pips  = db_shape(cp, "PIPS");

            cw  = cameo->w;
            chh = cameo->h;
            if (cw > H6_CAMEO_W)  cw  = H6_CAMEO_W;
            if (chh > H6_CAMEO_H) chh = H6_CAMEO_H;
            /* The overlays are cut for the cell, not for the cameo, so centre them on it. */
            ox = clock ? -((clock->w - cw) / 2) : 0;
            oy = clock ? -((clock->h - chh) / 2) : 0;

            db_surface_init(&cell, cw, chh, cellpx);
            memset(cellpx, 0, (size_t)cw * chh);
            db_draw_shape(&cell, cameo, 0, 0, 0);
            /* The cameo ALONE, kept so the expansion below can tell an untouched cameo
               pixel from one an overlay changed. Only needed on the true-colour path,
               and costs one 64x48 memcpy. */
            memcpy(refpx, cellpx, (size_t)cw * chh);

            if (it->darken && clock)
                db_draw_shape_ghost(&cell, clock, 0, ox, oy, cp->clocktab);

            if (it->producing) {
                if (it->ready) {
                    if (pips)
                        db_draw_shape_centered(&cell, pips, DB_PIP_READY,
                                               cw >> 1, chh - pips->h - 8);
                } else {
                    int stage = it->completion;
                    if (stage < 0) stage = 0;
                    if (stage > DB_STEP_COUNT - 1) stage = DB_STEP_COUNT - 1;
                    if (clock)
                        db_draw_shape_ghost(&cell, clock, stage + 1, ox, oy, cp->clocktab);
                    if (it->onhold && pips)
                        db_draw_shape_centered(&cell, pips, DB_PIP_HOLDING,
                                               cw >> 1, chh - pips->h - 8);
                }
            }

            /* 1:1 when the cell art already fills the opening, 2x when it is the DOS
               cameo. `zoom` is the only difference between the two paths. */
            {
            const int zoom = (cw * 2 <= H6_CAMEO_W) ? 2 : 1;
            /* THE TRUE-COLOUR PATH. If the project owner's art has this buildable, the cameo pixels
               come from it and only the OVERLAYS come from the palette. Which is which is
               decided per pixel against the cameo-only reference:

                 cellpx == refpx                -> nothing touched it, use his colour
                 cellpx == ghost[refpx]         -> the clock wedge faded it, so fade HIS
                                                   colour by the same rule, in RGB
                 anything else                  -> a pip or the darken drew real art here,
                                                   which is the DOS pack's and stays its
                                                   own palette colour

               The middle case is the whole point: fading the 8-bit cameo and then looking
               it up would hand back the OLD palette's colours inside the clock wedge, and
               the cell would change colour as a build progressed. */
            const unsigned char* ghost = cp->clocktab ? cp->clocktab + 256 : NULL;
            dst = g_h6Cameo[slot];
            memset(dst, 0, H6_CAMEO_W * H6_CAMEO_H * 4);
            for (y = 0; y < H6_CAMEO_H; y++) {
                const int sy = y / zoom;
                if (sy >= chh) break;
                for (x = 0; x < H6_CAMEO_W; x++) {
                    const int sx = x / zoom;
                    unsigned char pi, ri;
                    unsigned char* d;
                    if (sx >= cw) break;
                    pi = cellpx[sy * cw + sx];
                    if (!pi) continue;
                    ri = refpx[sy * cw + sx];
                    d = dst + ((size_t)y * H6_CAMEO_W + x) * 4;
                    if (tdr && ri) {
                        const unsigned char* sp =
                            tdr + ((size_t)y * H6_CAMEO_W + x) * 4;
                        if (pi == ri || (ghost && pi == ghost[ri])) {
                            d[0] = sp[0]; d[1] = sp[1]; d[2] = sp[2]; d[3] = 255;
                            if (pi != ri)
                                h6_clock_fade(d);
                            continue;
                        }
                    }
                    d[0] = cp->pal8[pi * 3 + 0];
                    d[1] = cp->pal8[pi * 3 + 1];
                    d[2] = cp->pal8[pi * 3 + 2];
                    d[3] = 255;
                }
            }
            }
            st->slot[slot].used = 1;
            st->slot[slot].progress = it->producing ? it->completion : -1;
            st->slot[slot].rgba = dst;
        }
    }
}
