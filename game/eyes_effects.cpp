/* eyes_effects.cpp -- explosions, smoke and fire.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

void (*g_efxOnFire)(const EfxFire& f) = NULL;
int g_efxFiresSeen = 0;
void (*g_efxOnLine)(const EfxLine& l) = NULL;
bool (*g_efxSmokeReplaced)(const EfxAnim&) = NULL;
bool (*g_efxBulletReplaced)(const EfxBullet&) = NULL;
bool (*g_efxBulletOffset)(int id, int type, float wx, float wz, float out[3]) = NULL;
int (*g_efxTypeOf)(int type, const char* name) = NULL;
bool (*g_efxBaseOf)(const EfxAnim& an, float out[3]) = NULL;
bool g_efxBlastPerFootprint = false;
long g_efxFootBlasts = 0;
bool g_efxDrawBullets = true;
int g_efxDeathsSeen = 0;
bool g_efxAnnounced = false;
int (*g_efxCellHidden)(int cellx, int celly) = 0;
int (*g_efxDeadFootprint)(int cellx, int celly) = 0;
int (*g_efxDeadHouse)(int cellx, int celly) = 0;

int efx_fb_footprint(const EfxAnim& an, int frame)
{
    if (!g_efxDeadFootprint) return -1;
    if (!g_efxBlastPerFootprint) return g_efxDeadFootprint((int)an.wx, (int)an.wz);
    const int key = (an.type << 16) | (an.id & 0xFFFF);
    std::map<int, std::pair<int, int> >::iterator it = g_efxFbPlot.find(key);
    if (it == g_efxFbPlot.end() || frame - it->second.second > 2) {
        if (g_efxFbPlot.size() > 1024) g_efxFbPlot.clear();
        it = g_efxFbPlot.insert(std::make_pair(key, std::make_pair(-1, frame))).first;
        it->second.first = g_efxDeadFootprint((int)an.wx, (int)an.wz);
    }
    it->second.second = frame;
    return it->second.first;
}

float (*g_efxGroundY)(float wx, float wz) = 0;
int (*g_efxMuzzleAt)(int attref, int attkind,
                            float* wx, float* wy, float* wz) = 0;
bool g_efxHaveArt = false;
bool g_efxHaveEnh = false;
bool g_efxEnhOn = false;

/* 1 + the row of efx_enhanced.h's source-sheet table this source wears, or 0 for its
   system's own sheet. Only while Enhanced effects are on, and only where the remastered
   pack really carries that sheet, so an older pack degrades to the system's sheet. */
unsigned char efx_src_sheet(const char* source)
{
    if (!g_efxEnhOn)
        return 0;
    for (int i = 0; i < EFX_ENH_NSRCSHEET; i++)
        if (!strcmp(EFX_ENH_SRCSHEET[i].source, source)
            && efx_seq_in(g_efxSeqsEnh, EFX_ENH_SRCSHEET[i].sheet))
            return (unsigned char)(i + 1);
    return 0;
}

/* The sheet slot efx_emit's `sheet` takes for a sheet NAMED by a recipe rather than looked
   up by its source: 1 + the EFX_ENH_SRCSHEET row that draws that sheet on that system, 0
   for none named (the system's own sheet) and while Enhanced effects are off (as
   efx_src_sheet answers then), and -1 when no row draws it, so the source's own lookup
   stands. */
int efx_sheet_slot(const char* sheet, unsigned sys)
{
    if (!g_efxEnhOn || !sheet || !sheet[0])
        return 0;
    for (int i = 0; i < EFX_ENH_NSRCSHEET; i++)
        if (!strcmp(EFX_ENH_SRCSHEET[i].sheet, sheet) && EFX_ENH_SRCSHEET[i].sys == sys
            && efx_seq_in(g_efxSeqsEnh, sheet))
            return i + 1;
    return -1;
}

bool efx_read_pack(const char* path, std::vector<EfxSeq>& into, const char* what)
{
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "effects: no %s at %s; %s\n", what, path,
                &into == &g_efxSeqs ? "using procedural billboards (run bake_efx.py)"
                                  : "Enhanced effects keep the cartridge's art");
        return false;
    }
    char magic[8];
    unsigned ver = 0, count = 0;
    if (fread(magic, 1, 8, f) != 8 || memcmp(magic, "CNC3DEFX", 8) != 0) {
        fprintf(stderr, "effects: %s is not an efx pack\n", path);
        fclose(f);
        return false;
    }
    if (fread(&ver, 4, 1, f) != 1 || fread(&count, 4, 1, f) != 1) { fclose(f); return false; }
    std::vector<unsigned char> buf;
    for (unsigned i = 0; i < count; i++) {
        EfxSeq s;
        unsigned d[5];
        memset(s.name, 0, sizeof(s.name));
        if (fread(s.name, 1, 8, f) != 8 || fread(d, 4, 5, f) != 5) { fclose(f); return false; }
        s.frames = (int)d[0]; s.w = (int)d[1]; s.h = (int)d[2];
        s.uw = (int)d[3]; s.uh = (int)d[4];
        buf.resize((size_t)s.w * s.h * 4);
        for (int k = 0; k < s.frames; k++) {
            if (fread(&buf[0], 1, buf.size(), f) != buf.size()) { fclose(f); return false; }
            GLuint id = 0;
            glGenTextures(1, &id);
            glBindTexture(GL_TEXTURE_2D, id);
            /* LINEAR: the N64 filtered these tiny particle textures too; the pad
               ring and frame borders are transparent so bleeding only fades edges. */
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, s.w, s.h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, &buf[0]);
            s.gl.push_back(id);
        }
        into.push_back(s);
    }
    fclose(f);
    fprintf(stderr, "effects: %s %s: %u sequences\n", what, path, count);
    return true;
}

const EfxArt EFX_ART[] = {
    /* explosions: N64 FRAG recipe = Debris + Fire_S + smoke + Explode_*; the core
       flash art is System_FireBall's 12-frame burst. */
    { "FBALL1",   "FIREBALL", 1, 1, 1, 0.62f, "System_FireBall" },
    { "FRAG1",    "FIREBALL", 1, 1, 1, 0.55f, "Debris+Fire_S+Explode_L" },
    { "FRAG2",    "FIREBALL", 1, 1, 1, 0.55f, "Debris+Fire_S+Explode_L" },
    { "FRAG3",    "FIREBALL", 1, 1, 1, 0.55f, "Debris+Fire_S+Explode_L" },
    { "VEH-HIT1", "FIREBALL", 1, 1, 0, 0.42f, "Explode_S+Dirt+Sparks" },
    { "VEH-HIT2", "FIREBALL", 1, 1, 0, 0.42f, "Dirt+Explode_M" },
    { "VEH-HIT3", "FIREBALL", 1, 1, 0, 0.42f, "Explode_S+Dirt+Sparks" },
    { "ART-EXP1", "FIREBALL", 1, 1, 1, 0.50f, "Explode_M+Explode_S+Dirt" },
    { "GRENADE",  "FIREBALL", 1, 1, 0, 0.40f, "Dirt+Explode_S" },
    { "NAPALM1",  "FLAME",    1, 1, 1, 0.50f, "Napalm_S+Napalm_Smoke_S" },
    { "NAPALM2",  "FLAME",    1, 1, 1, 0.60f, "Napalm_M+Napalm_Smoke_M" },
    { "NAPALM3",  "FLAME",    1, 1, 1, 0.72f, "Napalm_L+Napalm_Smoke_L" },
    { "ATOMSFX",  "SHOCK",    1, 1, 1, 1.40f, "ATOM_BLAST 7xFire_L (approx)" },
    /* small-arms impacts and muzzle smoke: the N64 maps these to smoke-puff
       sources (Gun_*, Sam_*), texture System_Burn_Smoke. */
    { "PIFF",     "SMOKE",    1, 0, 0, 0.14f, "Gun_E (smoke tmpl)" },
    { "PIFFPIFF", "SMOKE",    1, 0, 0, 0.18f, "Gun_E+Gun_SE (smoke tmpl)" },
    { "MINIGUN",  "SMOKE",    1, 0, 0, 0.16f, "Gun_<dir> (smoke tmpl)" },
    { "SAMFIRE",  "SMOKE",    1, 0, 0, 0.30f, "Sam_<dir> (smoke tmpl)" },
    /* the cartridge shows NO cannon muzzle flash: ANIM_MUZZLE_FLASH's recipe is
       four empty slots. Honour that: draw nothing, and report it as art=none. */
    { "GUNFIRE",  NULL,       1, 1, 0, 0.0f,  "MUZZLE_FLASH: empty by design" },
    /* lingering fire: System_Burn_Fire's 8-frame flame lick, looping. */
    { "FIRE1",    "FLAME",    0, 1, 0, 0.45f, "Fire_*/Burn_Fire" },
    { "FIRE2",    "FLAME",    0, 1, 0, 0.35f, "Fire_*/Burn_Fire" },
    { "FIRE3",    "FLAME",    0, 1, 0, 0.26f, "Fire_*/Burn_Fire" },
    { "FIRE4",    "FLAME",    0, 1, 0, 0.19f, "Fire_*/Burn_Fire" },
    { "FLMSPT",   "FLAME",    0, 1, 0, 0.35f, "Flame_Spout" },
    { "BURN-S",   "FLAME",    0, 1, 1, 0.30f, "Burn_S+Smoke_Burn_S" },
    { "BURN-M",   "FLAME",    0, 1, 1, 0.45f, "Burn_M+Smoke_Burn_M" },
    { "BURN-L",   "FLAME",    0, 1, 1, 0.60f, "Burn_L+Smoke_Burn_L" },
    /* flamethrower tongues: System_FlameThrower's blue->red ramp. */
    { "FLAME-N",  "FLTHROW",  1, 1, 0, 0.45f, "Flame_N" },
    { "FLAME-NE", "FLTHROW",  1, 1, 0, 0.45f, "Flame_NE" },
    { "FLAME-E",  "FLTHROW",  1, 1, 0, 0.45f, "Flame_E" },
    { "FLAME-SE", "FLTHROW",  1, 1, 0, 0.45f, "Flame_SE" },
    { "FLAME-S",  "FLTHROW",  1, 1, 0, 0.45f, "Flame_S" },
    { "FLAME-SW", "FLTHROW",  1, 1, 0, 0.45f, "Flame_SW" },
    { "FLAME-W",  "FLTHROW",  1, 1, 0, 0.45f, "Flame_W" },
    { "FLAME-NW", "FLTHROW",  1, 1, 0, 0.45f, "Flame_NW" },
    /* smoke: System_Burn_Smoke's 6-frame puff, looping and rising. */
    { "SMOKEY",   "SMOKE",    0, 0, 0, 0.30f, "Smokey" },
    { "SMOKLAND", "SMOKE",    0, 0, 0, 0.55f, "LZ_SMOKE" },
    { "SMOKE_M",  "SMOKE",    0, 0, 0, 0.40f, "Smoke_M" },
    /* ion cannon: the N64 does lightning in code (Lightning_1..7 line templates,
       untextured) plus Ion_Spark glows; we draw the glow + ring, no lightning. */
    { "IONSFX",   "IONSPARK", 1, 1, 0, 0.90f, "Ion_Spark+Shock (partial)" },
};

void efx_str_field(char** f, int nf, const char* key, char* out, size_t outn)
{
    const size_t n = strlen(key);
    for (int i = 0; i < nf; i++)
        if (!strncmp(f[i], key, n) && f[i][n] == '=') {
            snprintf(out, outn, "%s", f[i] + n + 1);
            return;
        }
    snprintf(out, outn, "?");
}

void efx_begin(void)
{
    g_efxAnims.clear();
    g_efxBullets.clear();
    g_efxFiresNow.clear();
    g_efxDying.clear();
    g_efxLivePrev.swap(g_efxLiveNow);
    g_efxLiveNow.clear();
}

/* One EFX| line from the brain dump. The caller may hand the line with its newline
   still attached; strip it here so this module has no ordering contract with the
   OBJ| parser. */
void efx_parse_line(char* line)
{
    char* nl = strpbrk(line, "\r\n");
    if (nl) *nl = 0;

    char* f[24];
    int nf = 0;
    char* p = line;
    f[nf++] = p;
    while (*p && nf < 24) {
        if (*p == '|') { *p = 0; f[nf++] = p + 1; }
        p++;
    }
    if (nf < 3) return;

    if (!strcmp(f[1], "ANIM")) {
        EfxAnim a;
        a.id      = efx_field(f, nf, "id", -1);
        a.type    = efx_field(f, nf, "type", -1);
        a.stage   = efx_field(f, nf, "stage", 0);
        a.start   = efx_field(f, nf, "start", 0);
        a.stages  = efx_field(f, nf, "stages", 1);
        a.loops   = efx_field(f, nf, "loops", 1);
        a.size    = efx_field(f, nf, "size", 24);
        a.ground  = efx_field(f, nf, "ground", 0);
        a.attref  = efx_field(f, nf, "attref", -1);
        a.attkind = efx_field(f, nf, "attkind", -1);
        a.owner   = efx_field(f, nf, "owner", -1);
        /* Default 0 means "this brain does not export the field", which switches the
           ghost clock off and leaves the old one-emission-per-sighting behaviour exactly
           as it was. A renderer that emitted ten times off a field it never actually read
           would be worse than one that emits once. */
        a.biggest = efx_field(f, nf, "biggest", 0);
        a.chunkHouse = -2;
        a.ssmlBullet = efx_field(f, nf, "ssmlbullet", -1);
        efx_str_field(f, nf, "name", a.name, sizeof(a.name));
        a.etype = a.type;
        if (g_efxTypeOf) a.type = g_efxTypeOf(a.type, a.name);
        a.wx = (float)efx_field(f, nf, "lx", 0) / 256.0f;
        a.wz = (float)efx_field(f, nf, "ly", 0) / 256.0f;
        g_efxAnims.push_back(a);

        std::set<int>& now = g_efxLiveNow[a.name];
        now.insert(a.id);
        if (!g_efxLivePrev[a.name].count(a.id))
            g_efxSpawns[a.name]++;
    } else if (!strcmp(f[1], "FIRE")) {
        EfxFire s;
        s.id     = efx_field(f, nf, "id", -1);
        s.kind   = efx_field(f, nf, "kind", -1);
        s.which  = efx_field(f, nf, "which", 0);
        s.second = efx_field(f, nf, "second", 0);
        s.bullet = efx_field(f, nf, "bullet", -1);
        s.btype  = efx_field(f, nf, "btype", -1);
        efx_str_field(f, nf, "type", s.type, sizeof(s.type));
        efx_str_field(f, nf, "bname", s.bname, sizeof(s.bname));
        s.wx = (float)efx_field(f, nf, "lx", 0) / 256.0f;
        s.wz = (float)efx_field(f, nf, "ly", 0) / 256.0f;
        g_efxFiresSeen++;
        if (s.bullet >= 0) g_efxFiresNow.push_back(s);
        if (g_efxOnFire) g_efxOnFire(s);
    } else if (!strcmp(f[1], "LINE")) {
        EfxLine l;
        l.id     = efx_field(f, nf, "id", -1);
        l.kind   = efx_field(f, nf, "kind", -1);
        l.which  = efx_field(f, nf, "which", 0);
        l.tkind  = efx_field(f, nf, "tkind", -1);
        l.tid    = efx_field(f, nf, "tid", -1);
        l.frames = efx_field(f, nf, "frames", 0);
        l.count  = efx_field(f, nf, "count", 0);
        if (l.count > 3) l.count = 3;
        efx_str_field(f, nf, "type", l.type, sizeof(l.type));
        l.sx = (float)efx_field(f, nf, "lx", 0) / 256.0f;
        l.sz = (float)efx_field(f, nf, "ly", 0) / 256.0f;
        l.tx = (float)efx_field(f, nf, "tlx", 0) / 256.0f;
        l.tz = (float)efx_field(f, nf, "tly", 0) / 256.0f;
        const int clx = efx_field(f, nf, "clx", -1), cly = efx_field(f, nf, "cly", -1);
        l.cx = clx >= 0 ? (float)clx / 256.0f : NAN;
        l.cz = cly >= 0 ? (float)cly / 256.0f : NAN;
        char lists[2][48];
        efx_str_field(f, nf, "colour", lists[0], sizeof(lists[0]));
        efx_str_field(f, nf, "off", lists[1], sizeof(lists[1]));
        for (int i = 0; i < 3; i++) { l.colour[i] = -1; l.off[i] = 0; }
        sscanf(lists[0], "%d,%d,%d", &l.colour[0], &l.colour[1], &l.colour[2]);
        sscanf(lists[1], "%d,%d,%d", &l.off[0], &l.off[1], &l.off[2]);
        if (g_efxOnLine && l.count > 0) g_efxOnLine(l);
    } else if (!strcmp(f[1], "BULLET")) {
        EfxBullet b;
        b.id     = efx_field(f, nf, "id", -1);
        b.type   = efx_field(f, nf, "type", -1);
        b.face   = efx_field(f, nf, "face", 0);
        b.alt    = efx_field(f, nf, "alt", 0);
        b.invis  = efx_field(f, nf, "invis", 0);
        b.arcing = efx_field(f, nf, "arcing", 0);
        b.homing = efx_field(f, nf, "homing", 0);
        b.arcStep = efx_field(f, nf, "arcstep", 0);
        b.arcTicks = efx_field(f, nf, "arcticks", 0);
        efx_str_field(f, nf, "name", b.name, sizeof(b.name));
        efx_str_field(f, nf, "img", b.img, sizeof(b.img));
        b.wx = (float)efx_field(f, nf, "lx", 0) / 256.0f;
        b.wz = (float)efx_field(f, nf, "ly", 0) / 256.0f;
        b.ewx = b.wx; b.ewz = b.wz;
        const int tlx = efx_field(f, nf, "tlx", -1), tly = efx_field(f, nf, "tly", -1);
        b.tx = tlx >= 0 && tly >= 0 ? (float)tlx / 256.0f : NAN;
        b.tz = tlx >= 0 && tly >= 0 ? (float)tly / 256.0f : NAN;
        g_efxBullets.push_back(b);

        char key[24];
        snprintf(key, sizeof(key), "BULLET:%s", b.name);
        std::set<int>& now = g_efxLiveNow[key];
        now.insert(b.id);
        if (!g_efxLivePrev[key].count(b.id))
            g_efxSpawns[key]++;
    }
}

/* Called from the OBJ| parse loop for every infantryman the engine reports dying, so
   the harness can prove a death animation was actually on offer this run. */
void efx_note_dying(int heapid, float wx, float wz, int stage, int house)
{
    if (g_efxDeathIds.insert(heapid).second)
        g_efxDeathsSeen++;
    EfxDying d;
    d.id = heapid;
    d.wx = wx;
    d.wz = wz;
    d.stage = stage;
    d.house = house;
    g_efxDying.push_back(d);
}

/* The house of whatever is dying at (wx,wz), or -1. Death anims spawn on the same
   tick their object is marked dying and at its own coord, so nearest-within-2-cells
   over this dump's dying list identifies the corpse. */
int efx_dying_house_near(float wx, float wz)
{
    float best = 2.0f * 2.0f;
    int house = -1;
    for (size_t i = 0; i < g_efxDying.size(); i++) {
        const float dx = g_efxDying[i].wx - wx, dz = g_efxDying[i].wz - wz;
        const float d2 = dx * dx + dz * dz;
        if (d2 < best) { best = d2; house = g_efxDying[i].house; }
    }
    return house;
}

int g_efxSpawnHouse = -1;

EfxClass efx_classify(const char* n)
{
    if (!strcmp(n, "PIFF") || !strcmp(n, "PIFFPIFF"))         return EFXC_SPARK;
    if (!strcmp(n, "MINIGUN") || !strcmp(n, "GUNFIRE") ||
        !strcmp(n, "SAMFIRE") || !strncmp(n, "FLAME-", 6) ||
        !strncmp(n, "CHEM-", 5))                              return EFXC_MUZZLE;
    if (!strcmp(n, "FBALL1") || !strncmp(n, "FRAG", 4) ||
        !strncmp(n, "VEH-HIT", 7) || !strcmp(n, "ART-EXP1") ||
        !strncmp(n, "NAPALM", 6) || !strcmp(n, "ATOMSFX"))    return EFXC_EXPLOSION;
    if (!strncmp(n, "FIRE", 4) || !strncmp(n, "BURN-", 5) ||
        !strcmp(n, "FLMSPT"))                                 return EFXC_FIRE;
    if (!strcmp(n, "SMOKEY") || !strcmp(n, "SMOKLAND") ||
        !strcmp(n, "SMOKE_M"))                                return EFXC_SMOKE;
    return EFXC_UNKNOWN;
}

/* Progress through the anim's life, 0..1. The honest denominator is the engine's
   Stages, BUT with no SHP art loaded (this build has none) the engine cannot count
   frames and reports Stages as 0/-1 for many types while the stage counter still
   ticks up forever. Normalize against a per-class nominal length in that case, and
   let anything past its nominal life report t=1 (the draw code fades it to nothing,
   which also hides the immortal stage-hundreds anims an art-less engine keeps). */
float efx_life(const EfxAnim& a, EfxClass c)
{
    int den = a.stages - 1;
    if (den < 1) {
        switch (c) {
        case EFXC_SPARK:     den = 4;  break;
        case EFXC_MUZZLE:    den = 6;  break;
        case EFXC_EXPLOSION: den = 14; break;
        default:             den = 8;  break;
        }
    }
    float t = (float)a.stage / (float)den;
    return t > 1.0f ? 1.0f : t;
}

float g_efxBlastScale = 1.0f;
float g_efxTrailScale = 4.0f;
float g_efxSmokeScale = 1.0f;
float g_efxChunkScale = 1.0f;

const EfxSystem EFX_SYS[10] = {
    { "GLOW",     0 },  /* 0 Intensity       32x32 1f  -- Sam_N..NW, Gun_N..NW,
                                                          Sparks, Dirt, LZ smoke     */
    { "FIREBALL", 0 },  /* 1 FireBall        16x8 12f  -- Explode_S/M/L, LandingSmoke*/
    { "DEBRIS",   0 },  /* 2 VehicleDamage   chunks, drawn from the DEBRIS sequence  */
    { "DEBRIS",   0 },  /* 3 StructureDamage ditto                                   */
    { "SHOCK",    0 },  /* 4 Shock           64x64 1f  -- unobserved, see above     */
    { "FLAME",    0 },  /* 5 Burn_Fire       12x16 8f -- all fire/burn/napalm        */
    { "SMOKE",    0 },  /* 6 Burn_Smoke      16x16 6f -- darkens to black: ALPHA     */
    { "IONSPARK", 0 },  /* 7 Ion_Spark       16x16 1f -- Ion_Spark + Lightning_1..7  */
    { "DEBRIS",   0 },  /* 8 Debris          8x16 8f  -- chunk body AND ember trail  */
    { "FLTHROW",  0 },  /* 9 FlameThrower    8x16 8f  -- Flame_N..NW, unobserved     */
};

/* ------------------------------------------------------------------- the stateless RNG
   A pure hash, so a particle's randomness is a function of WHICH particle it is and
   never of when it was asked for. See the determinism note in the banner. */
unsigned efx_hash(unsigned a, unsigned b, unsigned c, unsigned d)
{
    unsigned h = 0x9E3779B9u;
    h ^= a; h *= 0x85EBCA6Bu; h ^= h >> 13;
    h ^= b; h *= 0xC2B2AE35u; h ^= h >> 16;
    h ^= c; h *= 0x27D4EB2Fu; h ^= h >> 15;
    h ^= d; h *= 0x165667B1u; h ^= h >> 16;
    return h;
}

int  g_efxNPart = 0, g_efxNChunk = 0;
long g_efxPartSpawned = 0, g_efxChunkSpawned = 0;
long g_efxEvicted = 0, g_efxChunkDropped = 0;
float g_efxMaxMove = 0.0f;
int  g_efxLoop = 0;
int  g_efxLoopType = 2;
int  g_efxLoopNext = 0;
int  g_efxLoopId = -1;
float g_efxLoopCX = 0.0f, g_efxLoopCZ = 0.0f;

void efx_loop_spawn(int frame)
{
    if (g_efxLoop <= 0 || frame < g_efxLoopNext)
        return;
    g_efxLoopNext = frame + g_efxLoop;
    /* Four of them, spread around the camera centre, so blast, trail and debris are
       all on screen at once and at slightly different ages. */
    static const float OFS[4][2] = { {-2.0f, -1.5f}, {2.0f, -1.5f},
                                     {-2.0f,  1.5f}, {2.0f,  1.5f} };
    for (int k = 0; k < 4; k++) {
        EfxAnim a;
        memset(&a, 0, sizeof a);
        a.id     = g_efxLoopId--;          /* negative: never an engine heap id */
        a.type   = g_efxLoopType;
        a.etype  = a.type;
        a.stage  = 0;
        a.start  = 0;
        a.stages = 1;
        a.loops  = 0;
        a.size   = 0;
        a.ground = 1;
        a.attref = -1;
        a.attkind = -1;
        a.owner  = -1;
        a.chunkHouse = -2;
        snprintf(a.name, sizeof a.name, "LOOPTEST");
        a.wx = g_efxLoopCX + OFS[k][0];
        a.wz = g_efxLoopCZ + OFS[k][1];
        g_efxAnims.push_back(a);
    }
}

bool g_cannonFlash = true;
bool g_efxPoolLive = false;
int  g_efxStepFrame = -1;

int efx_fx_gen(int id, int stage)
{
    std::map<int, std::pair<int, int> >::iterator it = g_efxFxGen.find(id);
    if (it == g_efxFxGen.end()) {
        g_efxFxGen[id] = std::make_pair(stage, 0);
        return 0;
    }
    if (stage < it->second.first)
        it->second.second++;          /* the stage went backwards: a new anim, same slot */
    it->second.first = stage;
    return it->second.second;
}

void efx_pool_clear(void)
{
    g_efxNPart = g_efxNChunk = 0;
    g_efxLinger.clear();
    g_efxLingerArmed.clear();
    g_efxAnimLive.clear();
    /* Ghosts are keyed by engine heap ids and dated by the engine frame, both of which
       the next mission reuses from this one, so they go the way g_efxAnimLive does. */
    g_efxGhost.clear();
    g_efxNukeSaid.clear();
    g_efxIonSaid.clear();
    g_efxFxGen.clear();
    g_efxPartSpawned = g_efxChunkSpawned = g_efxEvicted = g_efxChunkDropped = 0;
    g_efxMaxMove = 0.0f;
    g_efxRecipeParts.clear();
    g_efxRecipeChunks.clear();
    g_efxRecipeName.clear();
    g_efxEmpty.clear();
    g_efxNoRecipe.clear();
    g_efxHostDrawn.clear();
    g_efxFootBlast.clear();
    g_efxFbPlot.clear();
    g_efxFootBlasts = 0;
    g_efxStepFrame = -1;
}

/* Append a sprite. At the cap the OLDEST sprite goes (index 0 is the oldest, because
   the array is only ever appended to and compacted in order). */
void efx_push(const EfxPart& p)
{
    if (g_efxNPart >= EFX_MAX_PART) {
        memmove(&g_efxPart[0], &g_efxPart[EFX_EVICT_BLOCK],
                sizeof(EfxPart) * (EFX_MAX_PART - EFX_EVICT_BLOCK));
        g_efxNPart = EFX_MAX_PART - EFX_EVICT_BLOCK;
        g_efxEvicted += EFX_EVICT_BLOCK;
    }
    g_efxPart[g_efxNPart++] = p;
    g_efxPartSpawned++;
}

/* ------------------------------------------------------------------------ the spawn
   One transcription of the wrapper at RAM 0x801FC7F0 plus the action integrator at
   RAM 0x8004EFE4. The velocity formula is the ROM's own trig sequence
   (particle_recipes_notes.md lines 52-59):
       a   = uniform(aMin, aMax);   b = uniform(bMin, bMax)
       sp  = speed_base + rand8/256 * speed_rand
       vel = sp * ( sin b, cos b * cos a, sin a )        [x, y up, z]
       pos = emitter + 3.0 * vel                          (vec scale at 0x8004F1B4)
   The ROM's world axes are ours -- x right, y up, z toward the bottom of the screen,
   north = -z (docs/n64-camera-math.md, and SOURCE_Sam_N's a in [-1,0] gives an
   up-and-north plume) -- so this maps across with no sign flips. */
/* `sheet` (a remastered building's explosion, ebld_mod.h, whose recipe names the sheet
   each source wears): the Enhanced sheet slot to wear, 1 + its EFX_ENH_SRCSHEET index, in
   place of the one the source's name looks up; -1, the default, looks it up. */
void efx_emit(const EfxSourceRec& s, float ex, float ey, float ez,
                     int n, unsigned key, int bornFrame, int slot, int k,
                     unsigned char flat, int sheet, bool explosionBloom, bool muzzleFlash)
{
    const EfxSeq* seq = efx_seq(EFX_SYS[s.sys].seq);
    for (int i = 0; i < n; i++) {
        const unsigned h1 = efx_hash(key, (unsigned)bornFrame,
                                     ((unsigned)slot << 8) | (unsigned)k, (unsigned)i);
        const unsigned h2 = efx_hash(h1, 0x5BF03635u, (unsigned)i, key);

        const float A  = s.aMin + (s.aMax - s.aMin) * efx_r8(h1);
        const float B  = s.bMin + (s.bMax - s.bMin) * efx_r8(h1 >> 8);
        const float sp = (s.spd + efx_r8(h1 >> 16) * s.spdR) * EFX_U;

        EfxPart p;
        p.vx = sp * sinf(B);
        p.vy = sp * cosf(B) * cosf(A);
        p.vz = sp * sinf(A);
        p.x  = ex + 3.0f * p.vx;
        p.y  = ey + 3.0f * p.vy;
        p.z  = ez + 3.0f * p.vz;
        p.sx = p.x; p.sy = p.y; p.sz = p.z;
        /* Zero because a RECIPE particle has never been given a lateral acceleration,
           not because the cartridge says it has none: two floats in that sub-record are
           still unnamed and either could turn out to be one. Set, not left over from the
           stack: EfxPart is a plain struct with no constructor. */
        p.ax = 0.0f;
        p.ay = s.yacc * EFX_U;
        p.az = 0.0f;
        /* size_base/size_rand are the billboard's HALF-EXTENT in world units, NOT its
           diameter. The cartridge builds the quad from UNIT camera axes and offsets each
           corner by size * corner, so the drawn side is 2 * size. The old comment here
           asserted DIAMETER and multiplied by 0.5, which drew every sprite at half the
           cartridge's linear size and a QUARTER of its area: that is the reported "particles
           are too small". +0x2C grows it every tick in the same units. */
        p.hw   = (s.size + efx_r8(h2) * s.sizeR) * EFX_U
                 * efx_sprite_scale_for_sys(s.sys);
        p.grow = s.grow * EFX_U * efx_sprite_scale_for_sys(s.sys);
        if (p.hw < 0.0f) p.hw = 0.0f;
        p.life = (short)(s.life + (int)(efx_r8(h1 >> 24) * (float)s.lifeR));
        if (p.life < 1) p.life = 1;
        p.age  = 0;
        p.sys  = s.sys;
        /* The chunk-only fields, zeroed even though a sprite never reads them. They were
           left uninitialised, and the sentinel bug above then handed that stack garbage
           to efx_chunk_model() -- so the flame sprites were not merely dropped, they were
           dropped on the strength of undefined behaviour. On a different compiler the
           garbage differs and the symptom changes shape rather than going away. */
        p.mesh = p.family = p.house = 0;
        p.scale = 0.0f;
        p.arate = s.arate;                  /* visual +0x31; see efx_recipes.h */
        /* The source's colour, which efx_quad_batched feeds straight to glColor4f
           against a MODULATED texture, so it multiplies the art rather than replacing
           it. A recoloured source (efx_fire_slot) therefore changes the hue and keeps
           the shading, and never touches alpha -- that is the ROM's own ramp. */
        p.r = s.r; p.g = s.g; p.b = s.b; p.a = s.a;
        p.seed = h2;
        p.sheet = sheet >= 0 ? (unsigned char)sheet : efx_src_sheet(s.name);
        p.flat = flat;
        p.explosionBloom = explosionBloom; p.muzzleFlash = muzzleFlash;
        efx_push(p);
    }
}

/* SOURCE_Debris / SOURCE_Debris2: the flying wreckage. The spawn wrapper's own branch
   at RAM 0x801FC9D0 builds a 0x80-byte ParticleExplosion whose constants come from
   RAM 0x801C95F0 = {2.0, 1.0, -2.0, 20.0, 5.0}: y accel -2.0 u/tick^2, launch speed
   20.0 + rand8/256*5.0, elasticity 0.7 (the chunk visual's +0x28), and a child emitter
   chain -- the ember trail -- whose system is &System_Debris (0x800EC350).
   The chunk's LAUNCH DIRECTION is the ONE INVENTED NUMBER in this file. It lives
   inside the explosion updater, which nobody has disassembled. It is not free,
   though: the frames put 14..17 px between consecutive embers at 166.2 px/cell,
   i.e. 0.084..0.102 cells/tick = 21.5..26 world units/tick, which is the FULL 20..25
   speed -- so the launch must be near-horizontal with a free azimuth. Feeding the
   source's own +-0.5 rad cone into the ordinary velocity formula would cap the
   horizontal component at 0.48*speed and halve that spacing. If it ever looks wrong,
   the fix is these three lines, not a redesign. */
void efx_emit_chunks(const EfxSourceRec& s, float ex, float ey, float ez,
                            int n, unsigned key, int bornFrame, int slot, int k,
                            int ownerHouse)
{
    for (int i = 0; i < n; i++) {
        if (g_efxNChunk >= EFX_MAX_CHUNK) { g_efxChunkDropped++; continue; }
        const unsigned h1 = efx_hash(key, (unsigned)bornFrame,
                                     ((unsigned)slot << 8) | (unsigned)k, (unsigned)i);
        const unsigned h2 = efx_hash(h1, 0x9E3779B9u, (unsigned)i, key);

        const float sp    = (s.spd + efx_r8(h1 >> 16) * s.spdR) * EFX_U;
        const float theta = 6.2831853f * efx_r8(h1);           /* free azimuth      */
        const float phi   = s.aMax * efx_r8(h1 >> 8);          /* shallow elevation */

        EfxPart c;
        c.vx = sp * cosf(phi) * sinf(theta);
        c.vy = sp * sinf(phi);
        c.vz = sp * cosf(phi) * cosf(theta);
        c.x  = ex + 3.0f * c.vx;
        c.y  = ey + 3.0f * c.vy;
        c.z  = ez + 3.0f * c.vz;
        c.sx = c.x; c.sy = c.y; c.sz = c.z;
        /* Chunks fall straight down and bounce; nothing in the debris path ever gives one
           a sideways acceleration, and the chunk loop above deliberately does not read ax
           or az -- a parked chunk zeroes its velocity and must stay parked. Set anyway,
           because these bytes are dumped and compared. */
        c.ax = 0.0f;
        c.ay = EFX_CHUNK_YACC * EFX_U;
        c.az = 0.0f;
        /* DECODED NOW, replacing the measured-from-reference-frames guess that used to
           live here. The source record's `size` (0.25) is the chunk's MESH SCALE, and
           the console shrinks it by the visual record's +0x2C = -0.005 every tick
           (integrator RAM 0x8004EF90), so it reaches zero at tick 50 against a 40..50
           tick life. At birth 0.25 is exactly the renderer's MODEL_SCALE, so a chunk is
           drawn at its authored size and dwindles. hw is left for the sprite fallback. */
        c.scale = s.size * g_efxChunkScale;
        c.hw   = 0.18f * s.size;
        c.grow = 0.0f;
        /* Which of the seven display lists, and which family. The console draws
           `sys[+0x14][rand() % 7]` (RAM 0x8004E8AC); our substitute is the existing
           deterministic hash, so two --shot runs stay identical where rand() would not. */
        c.mesh   = (unsigned char)(efx_hash(h2, 0x1F123BB5u, (unsigned)i, key) % 7u);
        c.family = (unsigned char)(s.sys == 3 ? 1 : 0);   /* 3 = StructureDamage */
        /* WHICH HOUSE TLUT PAINTS THE CHUNK. All four chunk textures are CI8 and
           decode differently under the two resident house tables (debris_chunks.json
           gdi_differs: true for every one), and this used to be a hardcoded 0 -- which,
           in THIS renderer's convention, is the Nod/neutral blue-grey table (the bind
           at cnc_eyes.cpp is `house == 1 ? gl_gdi : gl`; a comment here used to claim
           the opposite and was wrong). So every chunk in the game drew blue-grey and
           the GDI sand decode baked into the pack was never sampled. That is the
           "the pieces use the wrong textures".

           The console picks the table from the debris VISUAL sub-record's house byte
           (variant 0 ROM 0xA2C2C -> GDI table 0x98F30, variant 1 ROM 0xA2C6C ->
           Nod/neutral 0x99130) -- note the console numbers GDI 0 where we number GDI 1.
           What SELECTS the variant is still undecoded (the spawn wrapper's 5th
           argument; single caller at ROM 0x4EE70, stopped there), so the DYING
           OBJECT'S house is used provisionally: a GDI thing's wreckage is sand-toned,
           a Nod or neutral thing's blue-grey. The anim itself cannot say
           (Anim::OwnerHouse is -1 for death anims -- measured, not assumed), so the
           house arrives from the dead-building footprint map or the dying-object
           list, already in the renderer's 1-means-GDI convention; -1 = unknown, keep
           the old table. If the 5th argument is ever decoded, replace this. */
        c.house  = (unsigned char)(ownerHouse == 1 ? 1 : 0);
        c.life = (short)(s.life + (int)(efx_r8(h1 >> 24) * (float)s.lifeR));
        if (c.life < 1) c.life = 1;
        c.age  = 0;
        c.sys  = s.sys;   /* 2 VehicleDamage / 3 StructureDamage, the real index */
        c.arate = s.arate;
        if (s.nvar > 1 && ((h2 >> 8) & 1u)) {
            c.a = EFX_DEBRIS_VAR1[0]; c.r = EFX_DEBRIS_VAR1[1];
            c.g = EFX_DEBRIS_VAR1[2]; c.b = EFX_DEBRIS_VAR1[3];
        } else {
            c.a = s.a; c.r = s.r; c.g = s.g; c.b = s.b;
        }
        c.seed = h2;
        c.sheet = 0;
        c.flat = 0;
        g_efxChunk[g_efxNChunk++] = c;
        g_efxChunkSpawned++;
    }
}

/* Fire one recipe slot for one anim at one stage. */
/* `base`, when the host gave one (g_efxBaseOf), is where the slot's offsets start instead of
   the ground under the anim. */
void efx_fire_slot(const EfxAnim& an, const EfxSlot& sl, int slotIdx,
                          unsigned key, int bornFrame, const char* rname,
                          const float* base)
{
    if (!sl.src)
        return;                                  /* empty slot: the console skips it */
    /* THE ONLY PLACE A SOURCE IS BOUND, which is why the chem spray's recolour is here
       and not at the spawn. Both paths that emit particles come through this function --
       the engine's own live anims and the ghost clock that keeps a continuous effect
       alive after the engine drops it -- so one copy here covers both, and there is no
       ambient "current colour" for one anim to leak onto the next.

       A COPY, not a cast: EFX_SRC is the ROM's decoded table and nothing may write to it.
       Everything except the three colour bytes is the cartridge's -- the speed, the angle
       cone, the life, the size, the growth, the alpha ramp -- so the chemical spray IS
       the flamethrower's effect, differing from it by exactly this. */
    EfxSourceRec src = EFX_SRC[sl.src];
    if (efx_type_is_chem(an.type)) {
        src.r = EFX_CHEM_R; src.g = EFX_CHEM_G; src.b = EFX_CHEM_B;
    }
    const EfxSourceRec& s = src;
    const int k = an.stage - (int)sl.stage;      /* ticks since this slot armed */
    if (k < 0)
        return;

    float count;
    if (s.burst) {
        /* A burst action lives burst_ticks ticks; each tick it emits trunc(count)
           and then count *= per_tick_multiplier (RAM 0x8004F3F8/0x8004F404). */
        if (k >= (int)s.burst)
            return;
        count = s.ppt;
        for (int j = 0; j < k; j++) count *= s.mult;
    } else {
        /* Continuous: the wrapper re-arms the source every stage and the action's
           remaining_ticks is zero, so it emits trunc(ppt) once per stage forever.
           The multiplier never gets a second tick to apply to -- which is just as
           well, since SOURCE_Flame_* declares a multiplier of 176.8. */
        count = s.ppt;
    }
    const int n = (int)count;                    /* trunc, RAM 0x8004F068 */
    if (n <= 0)
        return;

    /* dy is relative to the TERRAIN HEIGHT under (x,z), not to the anim's own y:
       the wrapper calls the ground-height function at RAM 0x801F7DFC with (x,z) and
       adds dy to its result (disassembly RAM 0x801FC8F0-0x801FC92C). g_efxGroundY is
       the renderer's heightfield sampler, so this lands on the drawn ground. */
    float bx = an.wx, by = efx_ground(an.wx, an.wz), bz = an.wz;
    if (base) { bx = base[0]; by = base[1]; bz = base[2]; }

    /* A FLAMETHROWER'S TONGUE STARTS AT THE NOZZLE, NOT UNDER HIS BOOTS. Every FLAME_*
       recipe carries dy 0, so all eight of them took that base unchanged and lit their
       fire at ground level inside the man holding the gun -- the same defect the cannon
       flash had, hiding the same way, because the particle pass is depth TESTED against
       the sprite already drawn.

       ONLY THE HEIGHT IS WRONG, and that is the engine's own arrangement rather than an
       accident: the flame thrower is the one infantry type whose firing coordinate is its
       own centre with no forward shift, and the anim is attached to the firer, so it
       already rides him. The horizontal position is therefore left exactly where the
       engine put it and the host is asked only for the weapon's world position, through
       the same hook the cannon flash uses. Asking every tick also means the tongue
       follows a trooper who walks while he burns, which is what an attached anim does.

       A firer the host cannot place -- it died inside the tongue's own ten-tick life, or
       it is a vehicle with no weapon geometry -- keeps the ground-level base, so the
       fallback is the old behaviour rather than a new one. */
    if (!base && g_efxMuzzleAt && an.attref >= 0 && !strncmp(rname, "FLAME_", 6))
        g_efxMuzzleAt(an.attref, an.attkind, &bx, &by, &bz);

    const float ex = bx + (float)sl.dx * EFX_U;
    const float ey = by + (float)sl.dy * EFX_U;
    const float ez = bz + (float)sl.dz * EFX_U;

    /* Counted under the anim's DOS ART NAME, because that is the key the harness and
       every existing gate already speak (expectefx FRAG1). The unambiguous cartridge
       recipe name is recorded alongside and printed in efxdump, so the two anims that
       share the art name "VEH-HIT2" -- ANIM_GRENADE and ANIM_VEH_HIT2, whose recipes
       are completely different -- are still told apart there. */
    g_efxRecipeName[an.name] = rname;
    if (s.sys == 2 || s.sys == 3) {
        efx_emit_chunks(s, ex, ey, ez, n, key, bornFrame, slotIdx, k, g_efxSpawnHouse);
        g_efxRecipeChunks[an.name] += n;
    } else {
        efx_emit(s, ex, ey, ez, n, key, bornFrame, slotIdx, k, 0, -1, efx_classify(an.name) == EFXC_EXPLOSION, efx_is_muzzle_flash(an.name));
        g_efxRecipeParts[an.name] += n;
    }
}

long g_efxExtraParts = 0;

/* Whether Enhanced mode rebuilds this recipe from scratch (efx_enhanced.h), so its
   cartridge emitters stand down while Enhanced effects are on. */
bool efx_enh_replaces(const char* rname)
{
    if (!g_efxEnhOn)
        return false;
    for (int i = 0; i < EFX_ENH_NREPLACE; i++)
        if (!strcmp(EFX_ENH_REPLACE[i], rname))
            return true;
    return false;
}

void efx_linger_step(int frame)
{
    size_t w = 0;
    for (size_t i = 0; i < g_efxLinger.size(); i++) {
        const EfxLinger& L = g_efxLinger[i];
        const EfxExtra& x = EFX_ENH_EXTRA[L.extra];
        const EfxSourceRec& s = x.src;
        const int k = frame - L.start - (int)x.stage;   /* ticks since this emitter armed */
        if (!g_efxEnhOn || (s.burst ? k >= (int)s.burst : k > (int)x.hold)) {
            g_efxLingerArmed.erase(std::make_pair(L.key, L.extra));
            continue;                                   /* its time is up: dropped */
        }
        if (k >= 0) {
            float count = s.ppt;
            if (s.burst) for (int m = 0; m < k; m++) count *= s.mult;
            const int n = (s.burst || k % (int)x.every == 0) ? (int)count : 0;
            if (n > 0) {
                if (s.sys == 2 || s.sys == 3) {
                    efx_emit_chunks(s, L.x, L.y, L.z, n, L.key, L.born, L.slot, k, g_efxSpawnHouse);
                    g_efxRecipeChunks[L.anim] += n;
                } else {
                    efx_emit(s, L.x, L.y, L.z, n, L.key, L.born, L.slot, k, x.flat, -1, efx_classify(L.anim.c_str()) == EFXC_EXPLOSION, efx_is_muzzle_flash(L.anim.c_str()));
                    g_efxRecipeParts[L.anim] += n;
                }
                g_efxExtraParts += n;
            }
        }
        g_efxLinger[w++] = L;
    }
    g_efxLinger.resize(w);
}

void efx_fire_extras(const EfxAnim& an, const char* rname, int first,
                            unsigned key, int bornFrame, const float* base)
{
    if (!g_efxEnhOn)
        return;
    static const char* const FACE[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    static const float DIR[8][2] = { {0, -1}, {0.7071f, -0.7071f}, {1, 0}, {0.7071f, 0.7071f},
                                     {0, 1}, {-0.7071f, 0.7071f}, {-1, 0}, {-0.7071f, -0.7071f} };
    for (int j = 0; j < EFX_ENH_NEXTRA; j++) {
        const EfxExtra& x = EFX_ENH_EXTRA[j];
        const size_t n = strlen(x.recipe);
        if (x.prefix ? strncmp(rname, x.recipe, n) != 0 : strcmp(rname, x.recipe) != 0)
            continue;
        if (efx_explosion_ember(x.src.name, NULL)) continue;
        const EfxSourceRec& s = x.src;
        const int k = an.stage - (int)x.stage;
        /* ON ITS OWN CLOCK: an emitter with a hold, and EVERY emitter of a recipe Enhanced
           rebuilds, is armed at the anim's first sighting and fired by efx_linger_step from
           then on, counting engine ticks from the anim's stage 0. The engine does not count
           frames for every anim (the building death's FBALL1 is only ever seen at stage 0),
           and an effect staged over seconds cannot wait on a stage that never comes. */
        const bool ownClock = x.hold > 0 || efx_enh_replaces(rname);
        if (!ownClock && k < 0)
            continue;
        g_efxRecipeName[an.name] = rname;
        if (ownClock) {
            const std::pair<unsigned, int> id(key, j);
            if (g_efxLingerArmed.count(id))
                continue;
            g_efxLingerArmed.insert(id);
            float lfx = 0.0f, lfz = 0.0f;
            const size_t ln = strlen(x.recipe);
            if (x.prefix)
                for (int f = 0; f < 8; f++)
                    if (!strcmp(rname + ln, FACE[f])) { lfx = DIR[f][0]; lfz = DIR[f][1]; }
            EfxLinger L;
            L.extra = j; L.slot = first + j; L.key = key; L.born = bornFrame;
            L.start = g_efxStepFrame - an.stage;         /* the anim's stage 0 */
            L.anim = an.name;
            L.x = (base ? base[0] : an.wx) + ((float)x.dx + lfx * (float)x.ahead) * EFX_U;
            L.y = (base ? base[1] : efx_ground(an.wx, an.wz)) + (float)x.dy * EFX_U;
            L.z = (base ? base[2] : an.wz) + ((float)x.dz + lfz * (float)x.ahead) * EFX_U;
            g_efxLinger.push_back(L);
            continue;
        }
        if (!s.burst && x.every > 1 && k % (int)x.every != 0)
            continue;
        float count = s.ppt;
        if (s.burst) {
            if (k >= (int)s.burst) continue;
            for (int i = 0; i < k; i++) count *= s.mult;
        }
        const int cnt = (int)count;
        if (cnt <= 0)
            continue;
        float fx = 0.0f, fz = 0.0f;
        if (x.prefix)
            for (int f = 0; f < 8; f++)
                if (!strcmp(rname + n, FACE[f])) { fx = DIR[f][0]; fz = DIR[f][1]; }
        const float bx = base ? base[0] : an.wx;
        const float by = base ? base[1] : efx_ground(an.wx, an.wz);
        const float bz = base ? base[2] : an.wz;
        const float ex = bx + ((float)x.dx + fx * (float)x.ahead) * EFX_U;
        const float ey = by + (float)x.dy * EFX_U;
        const float ez = bz + ((float)x.dz + fz * (float)x.ahead) * EFX_U;
        if (s.sys == 2 || s.sys == 3) {            /* wreckage, as SOURCE_Debris throws it */
            efx_emit_chunks(s, ex, ey, ez, cnt, key, bornFrame, first + j, k, g_efxSpawnHouse);
            g_efxRecipeChunks[an.name] += cnt;
        } else {
            efx_emit(s, ex, ey, ez, cnt, key, bornFrame, first + j, k, x.flat, -1, efx_classify(an.name) == EFXC_EXPLOSION, efx_is_muzzle_flash(an.name));
            g_efxRecipeParts[an.name] += cnt;
        }
        g_efxExtraParts += cnt;
    }
}

/* Which anims still want the old procedural billboard. Everything with a cartridge
   recipe is now drawn by the pool and by nothing else; the -1 rows split in two. */
bool efx_proc_fallback(const EfxAnim& a)
{
    if (a.type == EFX_TYPE_HOST)
        return false;                   /* the host draws it as its own picture */
    if (a.type < 0 || a.type >= EFX_ANIM2RECIPE_N)
        return true;                    /* an anim we have never seen: show it, loudly */
    const int r = efx_recipe_index(a.type);
    if (a.type == 0)
        return false;               /* FBALL1 is substituted, never drawn procedurally */
    if (r >= 0)
        return EFX_EMPTY_PROC ? (EFX_RECIPE[r].nslot == 0) : false;
    /* No cartridge counterpart and no substitute either. The eight ANIM_CHEM_* USED to
       be answered here with a procedural spray; they are answered by efx_recipe_index
       now, with the flamethrower's recipe, so they never reach this line and must not --
       a procedural billboard on top of the pool's particles would draw the spray twice.
       What is left is deliberately invisible: the five *_VIRTUAL companions (the 1995
       renderer never drew them either, anim.cpp:684 Make_Invisible, which is why every
       fire used to be drawn twice), the four dinosaur deaths, CHEM_BALL, FLAG, BEACON. */
    return false;
}

/* Integrate one tick of the whole pool. */
void efx_integrate_once(void)
{
    /* Chunks first: they bounce, and they leave an ember where they land. */
    int w = 0;
    for (int i = 0; i < g_efxNChunk; i++) {
        EfxPart& c = g_efxChunk[i];
        const float px = c.x, py = c.y, pz = c.z;    /* its trail's last link, see THE TRAIL */
        c.x += c.vx; c.y += c.vy; c.z += c.vz;
        c.vy += c.ay;
        const float gy = efx_ground(c.x, c.z);
        if (c.y <= gy) {
            c.y = gy;
            c.vy = -c.vy * EFX_CHUNK_BOUNCE;
            c.vx *= EFX_CHUNK_BOUNCE;
            c.vz *= EFX_CHUNK_BOUNCE;
            if (c.vy * c.vy + c.vx * c.vx + c.vz * c.vz < 4.0e-6f) {
                c.vx = c.vy = c.vz = 0.0f;       /* parked: |v| < 0.002 cells/tick */
                c.ay = 0.0f;
            }
        }
        c.age++;
        /* The console's own shrink: visual +0x2C = -0.005 a tick, integrated at
           RAM 0x8004EF90 and gated on a non-zero size exactly as it is here. */
        if (c.scale != 0.0f) {
            c.scale += EFX_CHUNK_SHRINK * g_efxChunkScale;   /* same 50-tick life */
            if (c.scale < 0.0f) c.scale = 0.0f;
        }
        {
            const float dx = c.x - c.sx, dz = c.z - c.sz;
            const float d = sqrtf(dx * dx + dz * dz);
            if (d > g_efxMaxMove) g_efxMaxMove = d;
        }
        /* THE TRAIL. One ember per tick at the chunk's own position, with no
           velocity of its own, so the chain marks out the arc the chunk flew and
           stays behind after it has gone. This is the orange trail in p084.
           UNDER ENHANCED IT IS SMOKE: a soft grey puff every other tick that drifts up,
           swells and thins away, on the remastered smoke sheet. Drawn as Enhanced's
           streak, the embers' chain was a solid ribbon behind every piece. The puff is
           keyed on the same (seed, age) hash, so a run's particles stay deterministic. */
        if (c.age < c.life && g_efxEnhOn) {
            if ((c.age & 1) == 0) {
                const unsigned h = efx_hash(c.seed, (unsigned)c.age, 0u, 0u);
                EfxPart e;
                memset(&e, 0, sizeof e);
                e.x = c.x; e.y = c.y; e.z = c.z;
                e.sx = c.x; e.sy = c.y; e.sz = c.z;
                e.vx = (efx_r8(h >> 8) - 0.5f) * 0.6f * EFX_U;
                e.vy = (0.8f + 0.6f * efx_r8(h >> 16)) * EFX_U;
                e.vz = (efx_r8(h >> 24) - 0.5f) * 0.6f * EFX_U;
                e.ay = 0.05f * EFX_U;
                /* (sized by the piece, as the ember was: half again its size at birth,
                   swelling to some four and a half times it) */
                e.hw = c.hw * (1.3f + 0.4f * efx_r8(h)) * g_efxSmokeScale;
                e.grow = c.hw * 0.10f * g_efxSmokeScale;
                e.life = (short)(24 + (int)(efx_r8(h >> 4) * 12.0f));
                e.age = 0;
                e.sys = 6;
                e.arate = 12;
                e.a = 190;
                e.r = 92; e.g = 88; e.b = 84;
                e.seed = h;
                e.sheet = (unsigned char)efx_sheet_slot("LZSMOKE", 6);
                e.flat = 0;
                efx_push(e);
            }
            g_efxChunk[w++] = c;
        } else if (c.age < c.life) {
            const unsigned h = efx_hash(c.seed, (unsigned)c.age, 0u, 0u);
            EfxPart e;
            e.x = c.x; e.y = c.y; e.z = c.z;
            e.sx = c.x; e.sy = c.y; e.sz = c.z;
            e.vx = e.vy = e.vz = 0.0f;
            e.ax = e.ay = e.az = 0.0f;
            /* Embers are half a chunk (p080/p084). g_efxTrailScale is applied HERE
               and only here, because this is the one place an ember is created --
               it has no recipe source to key a system-based dial off. c.hw itself is
               left unscaled by the chunk dial on purpose: that dial resizes the chunk
               MESH, and the ember is not the mesh. */
            e.hw = c.hw * 0.5f * g_efxTrailScale;
            e.grow = 0.0f;
            e.life = (short)(20 + (int)(efx_r8(h) * 20.0f));
            e.age = 0;
            e.sys = 8;
            e.arate = c.arate;                   /* the ember is the same 8-frame art */
            e.r = c.r; e.g = c.g; e.b = c.b; e.a = c.a;
            e.seed = h;
            e.sheet = 0;
            e.flat = 0;
            /* the link back to the ember before it, for Enhanced's streak */
            e.tx = px - c.x; e.ty = py - c.y; e.tz = pz - c.z;
            efx_push(e);
            g_efxChunk[w++] = c;
        }
    }
    g_efxNChunk = w;

    /* Sprites: pos += vel; vel += accel; size += sizeGrow; life-- (node integrator
       RAM ~0x8004ED00). Compacted in place, which keeps index order = age order. */
    w = 0;
    for (int i = 0; i < g_efxNPart; i++) {
        EfxPart& p = g_efxPart[i];
        p.x += p.vx; p.y += p.vy; p.z += p.vz;
        /* All three components, in the node integrator's own order: position off the old
           velocity first, then velocity off the acceleration. Reading only ay here would
           leave a damaged building's sideways acceleration stored and never applied, which
           looks identical to a correct build in every dump that prints the table and
           different in every frame that draws the plume. */
        p.vx += p.ax; p.vy += p.ay; p.vz += p.az;
        if (p.bounce && p.vy < 0.0f) {
            /* the viewer's skip: a falling spark that reaches the ground comes back up at
               three tenths of its speed and loses half of its sideways speed */
            const float g = efx_ground(p.x, p.z);
            if (p.y < g) {
                p.y = g;
                p.vy *= -0.3f;
                p.vx *= 0.5f;
                p.vz *= 0.5f;
            }
        }
        p.hw += p.grow;
        if (p.hw < 0.0f) p.hw = 0.0f;
        p.age++;
        {
            const float dx = p.x - p.sx, dz = p.z - p.sz;
            const float d = sqrtf(dx * dx + dz * dz);
            if (d > g_efxMaxMove) g_efxMaxMove = d;
        }
        if (p.age < p.life)
            g_efxPart[w++] = p;
    }
    g_efxNPart = w;
}

bool (*g_efxClaim)(const EfxAnim& an, int frame) = NULL;
void (*g_efxBeforeIntegrate)(int frame) = NULL;
bool (*g_efxIsClaimed)(const EfxAnim& an) = NULL;
const char* (*g_efxRecipeOf)(const EfxAnim& an, const char* rname) = NULL;
bool (*g_efxOwnMeshes)(const EfxAnim& an) = NULL;
void (*g_efxHostMeshes)(int phase) = NULL;

void efx_step(int frame)
{
    if (frame == g_efxStepFrame)
        return;
    if (frame < g_efxStepFrame)                  /* new mission / restarted clock */
        efx_pool_clear();
    int dt = (g_efxStepFrame < 0) ? 1 : (frame - g_efxStepFrame);
    if (dt < 1) dt = 1;
    if (dt > 4) dt = 4;
    g_efxStepFrame = frame;
    if (!g_efxPoolLive) {
        g_efxPoolLive = true;
        fprintf(stderr,
                "effects: the N64 particle system is LIVE (pool %d sprites + %d "
                "chunks, clocked on the engine tick). Anims are triggers now: every "
                "explosion, trail and flame on screen is a particle integrated from "
                "the cartridge's own 66-recipe table. %d of those 66 recipes are "
                "empty by design and draw nothing at all -- efxdump lists which.\n",
                EFX_MAX_PART, EFX_MAX_CHUNK, 16);
    }

    efx_loop_spawn(frame);

    /* --- spawn: fire every live anim's recipe for its CURRENT stage ---------- */
    std::map<int, EfxLiveAnim> seen;
    std::set<int> fbFired;          /* footprints that already got their one FRAG3 */
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        EfxAnim& an = g_efxAnims[i];      /* mutable: chunkHouse caches on first burst */
        /* AN ANIM THE HOST DRAWS AS ITS OWN PICTURE (Red Alert's anims with no counterpart
           here, g_efxTypeOf): no recipe, nothing to emit, counted for efxdump. */
        if (an.type == EFX_TYPE_HOST) {
            g_efxHostDrawn[an.name]++;
            continue;
        }
        /* AN ANIM SOMETHING ELSE DRAWS. The host's Unity explosion (unityvfx_mod.h)
           takes the anims it replaces here, and a taken anim fires no recipe at all, so
           the two explosions are never drawn on top of each other. */
        if (g_efxSmokeReplaced && g_efxSmokeReplaced(an)) continue;
        if (g_efxClaim && g_efxClaim(an, frame))
            continue;
        if (an.type < 0 || an.type >= EFX_ANIM2RECIPE_N) {
            g_efxNoRecipe[an.name]++;
            continue;
        }
        int r = efx_recipe_index(an.type);
        /* ANIM_FBALL1 (engine AnimType 0) never happens on the cartridge; substitute the
           anim the console actually spawns. See g_efxDeadFootprint above. */
        int fbKey = -1;
        if (an.type == 0) {
            fbKey = efx_fb_footprint(an, frame);
            r = (fbKey >= 0) ? 4 : 3;    /* 4 = ANIM_FRAG3 rubble, 3 = ANIM_FRAG2 */
        }
        /* Whose wreckage is this? A dead BUILDING owns its footprint cells (the same
           map that picks the rubble recipe); otherwise the nearest object dying this
           tick. -1 when neither knows -- efx_emit_chunks then keeps the old table. */
        if (an.chunkHouse == -2) {
            an.chunkHouse = -1;
            if (g_efxDeadHouse)
                an.chunkHouse = g_efxDeadHouse((int)an.wx, (int)an.wz);
            if (an.chunkHouse < 0)
                an.chunkHouse = efx_dying_house_near(an.wx, an.wz);
        }
        g_efxSpawnHouse = an.chunkHouse;
        if (r < 0) {
            /* No cartridge counterpart and no substitute. The eight ANIM_CHEM_* used to
               land here and be answered with a procedural spray; efx_recipe_index now
               gives them the flamethrower's recipe, so what is left is skipped outright:
               the five *_VIRTUAL companions (the 1995 renderer never drew those either,
               anim.cpp:684 Make_Invisible, which is why every fire used to be drawn
               twice), the dinosaurs, CHEM_BALL, the flag and the beacon. */
            g_efxNoRecipe[an.name]++;
            continue;
        }
        const EfxRecipe& rec = EFX_RECIPE[r];
        const int key = (an.type << 16) | (an.id & 0xFFFF);

        std::map<int, EfxLiveAnim>::iterator it = g_efxAnimLive.find(key);
        EfxLiveAnim la;
        if (it == g_efxAnimLive.end() || an.stage <= it->second.lastStage) {
            la.bornFrame = frame;                /* first sight, or the id was reused */
        } else {
            la.bornFrame = it->second.bornFrame;
        }
        la.lastStage = an.stage;
        seen[key] = la;
        /* where the host puts this anim's emitters, when it knows (g_efxBaseOf) */
        float hostBase[3];
        const float* base = (g_efxBaseOf && g_efxBaseOf(an, hostBase)) ? hostBase : NULL;

        /* (an empty recipe the host gives a recipe of its own goes on to fire it below:
           g_efxRecipeOf) */
        if (rec.nslot == 0 && !strcmp(efx_recipe_of(an, rec.name), rec.name)) {
            /* ANIM_MUZZLE_FLASH is empty on the cartridge; one is drawn anyway.
               Fired through efx_emit directly rather than through efx_fire_slot,
               because a slot indexes the ROM's source table and this source is not in
               it. Position is the anim's own -- the engine already puts a muzzle flash
               anim at the firing coordinate, which is why nothing else is needed. */
            if (g_cannonFlash && !strcmp(rec.name, "MUZZLE_FLASH")) {
                /* BURST-GATED, exactly as efx_fire_slot gates a real slot: emit only
                   for the source's own burst window and decay the count by its
                   multiplier each tick. Without this the flash emitted 6 particles on
                   EVERY stage of a 10-stage anim -- 61 per shot instead of 10, which
                   is a jet, not a flash. It is the same arithmetic as the ROM path so
                   an authored source behaves like a decoded one. */
                const EfxSourceRec& cs = EFX_CANNON_FLASH;
                const int k = an.stage;                 /* ticks since the shot */
                if (k < (int)cs.burst) {
                    float count = cs.ppt;
                    for (int j = 0; j < k; j++) count *= cs.mult;
                    const int n = (int)count;
                    if (n > 0) {
                        /* AT THE MUZZLE, NOT AT THE TANK. This used to emit at
                           (an.wx, ground + 0.10, an.wz), and an anim's own coordinate is
                           the FIRER'S centre: the engine puts ANIM_MUZZLE_FLASH on the
                           object that fired, not at the end of its gun. A Medium Tank's
                           hull spans 0 to 0.167 cells, so every flash was emitted inside
                           it, and the particle pass is depth TESTED against geometry
                           already drawn. 260 flashes in a 400-tick battle, none of them
                           visible, which is what was reported twice.

                           The host resolves the muzzle from the anim's attref (the
                           firer's engine heap slot) and the turret's own geometry. If it
                           cannot -- no such object, or a weapon with no turret -- the old
                           position stands, because a flash at the vehicle is still better
                           than no flash at all. */
                        float mx = an.wx, my = efx_ground(an.wx, an.wz) + 0.10f, mz = an.wz;
                        if (base) { mx = base[0]; my = base[1]; mz = base[2]; }
                        else if (g_efxMuzzleAt && an.attref >= 0)
                            g_efxMuzzleAt(an.attref, an.attkind, &mx, &my, &mz);
                        efx_emit(cs, mx, my, mz,
                                 n, (unsigned)key, la.bornFrame, 0, k, 0, -1, false, true);
                        g_efxRecipeParts[an.name] += n;
                    }
                }
                {   /* and under Enhanced, a real flash at the same muzzle */
                    float mx = an.wx, my = efx_ground(an.wx, an.wz) + 0.10f, mz = an.wz;
                    if (base) { mx = base[0]; my = base[1]; mz = base[2]; }
                    else if (g_efxMuzzleAt && an.attref >= 0)
                        g_efxMuzzleAt(an.attref, an.attkind, &mx, &my, &mz);
                    const float at[3] = { mx, my, mz };
                    efx_fire_extras(an, rec.name, 1, (unsigned)key, la.bornFrame, at);
                }
                g_efxRecipeName[an.name] = "CannonFlash_OURS";
            } else {
                g_efxEmpty[an.name]++;
            }
            continue;
        }
        /* One FRAG3 per dead building, not one per occupied cell: the DOS engine emits an
           FBALL1 for every cell of the footprint and the console emits a single anim. */
        if (fbKey >= 0) {
            if (fbFired.find(fbKey) != fbFired.end()) continue;
            fbFired.insert(fbKey);
            /* (and, where the host asks, one per building over the whole death: the anim
               that took the footprint first keeps it while it is seen, any other is
               skipped, and the claim lapses a few seconds after its anim is gone) */
            if (g_efxBlastPerFootprint) {
                std::map<int, std::pair<int, int> >::iterator fb = g_efxFootBlast.find(fbKey);
                if (fb != g_efxFootBlast.end() && frame - fb->second.second > 90)
                    { g_efxFootBlast.erase(fb); fb = g_efxFootBlast.end(); }
                if (fb != g_efxFootBlast.end() && fb->second.first != key) continue;
                if (fb == g_efxFootBlast.end()) g_efxFootBlasts++;
                g_efxFootBlast[fbKey] = std::make_pair(key, frame);
            }
        }

        /* ARM OR DISARM THE GHOST CLOCK (see EfxGhost for the whole account and for why
           the scope is this narrow). Armed on an anim the engine cannot count frames for,
           showing at stage 0, whose recipe holds a continuous source; re-armed on every
           such sighting, so the tail always begins after the LAST one. Disarmed the
           moment the engine shows this key above stage 0, because then the engine is
           driving the anim and the fire loop below is already right.

           THE POSITION IN THIS LOOP IS PART OF THE RULE: a ghost is armed exactly where
           the engine path fires, after both `continue`s above. The rubble dedupe just
           above fires ONE anim per dead building footprint and skips its duplicates, and
           an arm placed before it would have given every skipped duplicate a ghost of its
           own -- reinstating, one tick later, the very multiplication the dedupe exists
           to stop. */
        if (an.stages == 0 && an.biggest > 0 && an.stage == 0
            && efx_recipe_continuous(rec)) {
            EfxGhost g;
            g.an        = an;
            g.key       = key;
            g.recipe    = r;
            g.bornFrame = frame;
            g.biggest   = an.biggest;
            g_efxGhost[std::make_pair(key, an.attref)] = g;
        } else {
            g_efxGhost.erase(std::make_pair(key, an.attref));
        }

        /* (the host may give it a recipe of its own, whose emitters then fire in place of
           the type's: g_efxRecipeOf) */
        const char* rname = efx_recipe_of(an, rec.name);
        if (!efx_enh_replaces(rname))
            for (int sI = 0; sI < (int)rec.nslot; sI++)
                efx_fire_slot(an, rec.slot[sI], sI, (unsigned)key, la.bornFrame, rec.name, base);
        efx_fire_extras(an, rname, (int)rec.nslot, (unsigned)key, la.bornFrame, base);
    }
    g_efxAnimLive.swap(seen);
    efx_linger_step(frame);

    /* --- the art-less anims' own clock -------------------------------------- */
    for (std::map<std::pair<int, int>, EfxGhost>::iterator gi = g_efxGhost.begin();
         gi != g_efxGhost.end(); ) {
        EfxGhost& g = gi->second;
        const int st = frame - g.bornFrame;      /* engine ticks, never a wall clock */
        if (st == 0) {                           /* armed this frame: the loop above  */
            ++gi;                                /* already fired the engine's stage 0 */
            continue;
        }
        if (st < 0 || st > g.biggest) {          /* biggest+1 emissions, then done.   */
            g_efxGhost.erase(gi++);              /* st < 0 cannot happen (a backwards */
            continue;                            /* clock clears the pool), so it is  */
        }                                        /* dropped rather than left forever. */
        EfxAnim an = g.an;                       /* the sighting, restaged            */
        an.stage = st;
        g_efxSpawnHouse = an.chunkHouse;
        const EfxRecipe& rec = EFX_RECIPE[g.recipe];
        for (int sI = 0; sI < (int)rec.nslot; sI++) {
            /* CONTINUOUS SLOTS ONLY. A burst slot fired the FIRST tick of its window on
               the engine's stage 0 and is left exactly as it was, truncated; see EfxGhost
               for the measurement that decided this; the evidence that would settle it
               has not been gathered. */
            if (!efx_slot_continuous(rec.slot[sI]) || efx_enh_replaces(efx_recipe_of(an, rec.name)))
                continue;
            /* The ANIM key, not the map key: the particle hash must stay the same pure
               function of (anim, bornFrame, slot, tick) it is on the engine path. Two
               ghosts can share an anim key only if they were born on different frames,
               so the hash still separates them. */
            efx_fire_slot(an, rec.slot[sI], sI, (unsigned)g.key, g.bornFrame, rec.name);
        }
        ++gi;
    }

    if (g_efxBeforeIntegrate)
        g_efxBeforeIntegrate(frame);

    /* --- integrate ---------------------------------------------------------- */
    for (int t = 0; t < dt; t++)
        efx_integrate_once();
}

/* One camera-facing quad, centred at (x, y, z), half-width hw, half-height hh, in the
   billboard basis the caller passes down (the same basis draw_sprite uses). */
void efx_quad(const float* R, const float* U,
                     float x, float y, float z, float hw, float hh,
                     float r, float g, float b, float a)
{
    const float rx = R[0] * hw, ry = R[1] * hw, rz = R[2] * hw;
    const float ux = U[0] * hh, uy = U[1] * hh, uz = U[2] * hh;
    glColor4f(r, g, b, a);
    glVertex3f(x - rx - ux, y - ry - uy, z - rz - uz);
    glVertex3f(x + rx - ux, y + ry - uy, z + rz - uz);
    glVertex3f(x + rx + ux, y + ry + uy, z + rz + uz);
    glVertex3f(x - rx + ux, y - ry + uy, z - rz + uz);
}

/* The textured version: binds one frame of a sequence and draws it with the used
   sub-rect's UVs. Own glBegin/glEnd because glBindTexture is illegal inside one. */
void efx_quad_tex(const EfxSeq* s, int frame, const float* R, const float* U,
                         float x, float y, float z, float hw, float hh, float alpha)
{
    if (frame < 0) frame = 0;
    if (frame >= s->frames) frame = s->frames - 1;
    const float u1 = (float)s->uw / (float)s->w;
    const float v1 = (float)s->uh / (float)s->h;
    const float rx = R[0] * hw, ry = R[1] * hw, rz = R[2] * hw;
    const float ux = U[0] * hh, uy = U[1] * hh, uz = U[2] * hh;
    glBindTexture(GL_TEXTURE_2D, s->gl[frame]);
    glColor4f(1.0f, 1.0f, 1.0f, alpha);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, v1); glVertex3f(x - rx - ux, y - ry - uy, z - rz - uz);
    glTexCoord2f(u1, v1);   glVertex3f(x + rx - ux, y + ry - uy, z + rz - uz);
    glTexCoord2f(u1, 0.0f); glVertex3f(x + rx + ux, y + ry + uy, z + rz + uz);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(x - rx + ux, y - ry + uy, z - rz + uz);
    glEnd();
}

/* ------------------------------------------------------------ the particle draw pass
   Four vertices straight into an already-open glBegin(GL_QUADS) with the texture
   already bound. Batching is the ONLY thing that matters on a Voodoo2: the pass
   buckets every live particle by (system, frame) -- at most 10 x 12 buckets, about 20
   in practice -- so it costs ~20 glBindTexture and ~10 glBlendFunc for the whole
   frame instead of one of each per particle. GL 1.1 immediate mode, GL_CLAMP,
   power-of-two textures, no extensions: the same rules as the rest of this file. */
void efx_particle_colour(const EfxPart& p,float alpha,bool bloomMask)
{
    if (bloomMask) {
        const float peak=(float)(p.r>p.g?(p.r>p.b?p.r:p.b):(p.g>p.b?p.g:p.b))/255.0f;
        glColor4f(p.explosionBloom?peak:0.0f,p.muzzleFlash?peak:0.0f,0.0f,alpha);
    } else {
        const float gain=g_efxEnhOn && p.muzzleFlash ? g_fx.muzzle_flash_gain : 1.0f;
        glColor4f(gain*(float)p.r/255.0f,gain*(float)p.g/255.0f,gain*(float)p.b/255.0f,alpha);
    }
}

void efx_quad_batched(const EfxPart& p, const float* R, const float* U,
                             float u1, float v1, float alpha, bool bloomMask)
{
    /* SQUARE. The cartridge scales both corner axes by the same size and stretches the
       texture onto that square, whatever the art's own proportions are: the FireBall
       strip is 16x8 texels and the console draws it 2:1 STRETCHED vertically. We used to
       multiply the height by uh/uw, which squashed it 2:1 the other way -- so on top of
       the half-extent bug a fireball came out a quarter of the console's height. */
    const float hw = p.hw, hh = p.hw;
    const float rx = R[0] * hw, ry = R[1] * hw, rz = R[2] * hw;
    const float ux = U[0] * hh, uy = U[1] * hh, uz = U[2] * hh;
    efx_particle_colour(p,alpha,bloomMask);
    glTexCoord2f(0.0f, v1);   glVertex3f(p.x - rx - ux, p.y - ry - uy, p.z - rz - uz);
    glTexCoord2f(u1,   v1);   glVertex3f(p.x + rx - ux, p.y + ry - uy, p.z + rz - uz);
    glTexCoord2f(u1,   0.0f); glVertex3f(p.x + rx + ux, p.y + ry + uy, p.z + rz + uz);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(p.x - rx + ux, p.y - ry + uy, p.z - rz + uz);
}

bool efx_streak_batched(const EfxPart& p, const float* R, const float* U,
                               float u1, float v1, float alpha, bool bloomMask)
{
    /* the tail across the screen: its part along the billboard's right and up */
    const float ta = p.tx * R[0] + p.ty * R[1] + p.tz * R[2];
    const float tb = p.tx * U[0] + p.ty * U[1] + p.tz * U[2];
    const float tl = sqrtf(ta * ta + tb * tb);
    if (tl <= EFX_STREAK_MIN * p.hw) return false;
    float A[3], W[3];
    for (int k = 0; k < 3; k++) {
        A[k] = (ta * R[k] + tb * U[k]) / tl;
        /* across it, turned so the quad winds as a square one does */
        W[k] = (tb * R[k] - ta * U[k]) / tl * p.hw;
    }
    const float e = EFX_STREAK_CAP * p.hw;
    const float a0[3] = { p.x - A[0] * e, p.y - A[1] * e, p.z - A[2] * e };
    const float a1[3] = { p.x + p.tx + A[0] * e, p.y + p.ty + A[1] * e, p.z + p.tz + A[2] * e };
    const float v = EFX_STREAK_ROW * v1;
    efx_particle_colour(p,alpha,bloomMask);
    glTexCoord2f(0.0f, v); glVertex3f(a0[0] - W[0], a0[1] - W[1], a0[2] - W[2]);
    glTexCoord2f(u1,   v); glVertex3f(a0[0] + W[0], a0[1] + W[1], a0[2] + W[2]);
    glTexCoord2f(u1,   v); glVertex3f(a1[0] + W[0], a1[1] + W[1], a1[2] + W[2]);
    glTexCoord2f(0.0f, v); glVertex3f(a1[0] - W[0], a1[1] - W[1], a1[2] - W[2]);
    return true;
}

short g_efxOrder[EFX_MAX_PART + EFX_MAX_CHUNK];
short g_efxBKey[EFX_MAX_PART + EFX_MAX_CHUNK];
int g_efxDrawn = 0;
long g_efxSlotDrawn[EFX_NSLOT][2];

/* THE DEBRIS CHUNKS, drawn as real meshes.

   AFTER the sprite particles, which is the console's own order (RAM 0x80056C48 runs the
   eight sprite systems, then the state restore, then VehicleDamage and StructureDamage
   last). It matters: the chunks WRITE depth and the sprites do not, so drawing chunks
   first would let an ember standing behind one paint straight over it.

   A pack from before the chunk bake resolves no mesh; those chunks keep the ember
   sprite, which is why they stay in the sprite bucket in that case. */
void efx_draw_chunk_meshes(void)
{
    for (int i = 0; i < g_efxNChunk; i++) {
        const EfxPart& c = g_efxChunk[i];
        if (c.scale <= 0.0f) continue;              /* shrunk away before it died */
        if (efx_hidden(c.x, c.z)) continue;
        const int mi = efx_chunk_model(c.family, c.mesh);
        if (mi < 0) continue;
        /* The cartridge takes three bytes of the particle NODE's own address; we take
           three bytes of its deterministic seed, so the tumble is stable across runs. */
        const float lifeLeft = (float)(c.life - c.age);
        const float bx = (float)((c.seed >> 8)  & 0xFFu);
        const float by = (float)((c.seed >> 4)  & 0xFFu);
        const float bz = (float)((c.seed)       & 0xFFu);
        efx_chunk_draw_model(mi, c.x, c.y, c.z,
                             lifeLeft * 0.05f * (bx - 127.0f),
                             lifeLeft * 0.05f * (by - 127.0f),
                             lifeLeft * 0.05f * (bz - 127.0f),
                             c.scale, c.house);
    }
}

/* ---- THE NUCLEAR STRIKE ------------------------------------------------------------
   ANIM_ATOM_BLAST arrives on the wire as type 60 (our brain's own AnimType ordinal --
   defines.h:1486; efx_recipes.h remaps it to the cartridge's 53 for the particle table,
   which is a DIFFERENT enum and not a contradiction). Until now it drew a light and a
   handful of sparks and nothing else, because the cartridge's mushroom is not sprite art
   at all: it is four animated script models, baked here as NUKEFX.

   THE CLOCK IS THE ENGINE'S, not a timer of ours, and the numbers below are measured off
   a real strike on SCB70EA rather than assumed:

     EFXDUMP|ANIM|ATOMSFX|id=0|type=60|cell=14.5,55.5|stage=0/0 |loops=1|biggest=19
     EFXDUMP|ANIM|ATOMSFX|id=0|type=60|cell=14.5,55.5|stage=9/0 |loops=0|biggest=19
     EFXDUMP|ANIM|ATOMSFX|id=0|type=60|cell=14.5,55.5|stage=19/0|loops=0|biggest=19

   `stages` is 0 because ATOMSFX is ART-LESS -- it has no DOS shape file, so the engine's
   Get_Build_Frame_Count(NULL) returns 0 -- but `stage` still advances and `biggest` (19)
   is the real last frame. So stage/biggest is the strike's own progress in [0,1] and the
   clip frame follows from it. Nothing here counts renderer frames, which keeps two
   --shot runs byte-identical and keeps the mushroom in step with the engine's own blast
   whatever the frame rate does.

   ONE MORE THING THIS MUST NOT DO: the strike is a single event, so a second nuke landing
   while the first is still rising gets its own anim id and its own stage, and this loop is
   stateless precisely so that works without a table to keep in step. */
void efx_draw_nuke_meshes(void)
{
    const int mi = efx_nuke_model();
    if (mi < 0)
        return;                       /* a pack from before the nuke bake: draw nothing */
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        if (strcmp(a.name, "ATOMSFX"))
            continue;
        if (g_efxIsClaimed && g_efxIsClaimed(a))
            continue;
        if (g_efxOwnMeshes && g_efxOwnMeshes(a))
            continue;
        /* NO SHROUD CULL ON A SUPERWEAPON. Every other effect in this file is hidden
           when its cell is under shroud, which is right: an explosion in the fog is
           somebody else's business and showing it would leak the enemy's position.
           A super weapon is the opposite case. The player CHOSE this cell, aimed at
           it through the targeting cursor, and spent a charge on it, and the engine
           fires it whether the cell is mapped or not -- Place_Special_Blast has no
           visibility test of any kind (house.cpp). Culling the draw here meant the
           charge was spent, the strike happened, and nothing appeared, which is
           indistinguishable from a dead button. Reported: "When trying to
           use a Superweapon on Fog of War, it doesnt work. It should launch the
           superweapon, regardless of wether theres fog of war (Shroud) or not."
           Measured before and after: same script, same camera, same target cell
           30,47, same engine pixels 372,612 -- with --noshroud it drew three EFXION
           frames and with the shroud on it drew none. */
        const int last = a.biggest > 0 ? a.biggest : 19;
        /* THE CARTRIDGE'S OWN CONSTANT, not a normalisation of ours. The kind-12 nuke arm
           multiplies the stage by the float at RAM 0x800049B4 to index its clip -- read
           back from the ROM as 1.1111112 (10/9) at ROM 0x0055B4, with the mul.s at ROM
           0x04EDE8 -- exactly as the ion arm in the same block doubles it.
           This used to be stage/biggest * (animFrames-1) = stage * 30/19 = 1.5789, which
           ran the whole mushroom 42% FAST: the cap swell, the stem stretch and the
           collar's arrival at frame 8 all happened early and the last third of the clip
           was compressed away. The obvious objection -- that our ATOMSFX reports biggest
           19 rather than the console's 27, so the clip would truncate -- does not hold:
           the anim was measured alive to stage 44, and stage * 10/9 reaches frame 30 at
           stage 27 with room to spare. G97 could not see it; it only asserts t1 > t0. */
        const float frame = (float)a.stage * 1.1111112f;
        /* ONE LINE PER STRIKE PER CLIP FRAME, on a prefix of its own so it disarms no
           existing anchored pattern. It is emitted from the DRAW rather than from
           efxdump on purpose: a gate that only read the anim would go green on a build
           where the mesh never reached draw_mesh at all, which is precisely the state
           this commit is fixing. Bounded at one line per integer frame (31 at most) and
           keyed on the anim id, so two strikes at once each get their own run and a
           re-sighting of the same frame stays silent. The bucket comes from the engine's
           own stage, so it is identical across two --shot runs. */
        /* REPORTED ONLY IF IT ACTUALLY DREW, which is why the draw comes first. Past the
           end of its clip the mushroom fades out and then stops being drawn entirely,
           while the anim itself lives on for another dozen stages; a line printed ahead
           of the draw would go on claiming a mushroom that is no longer there, and a gate
           reading it would believe the claim. */
        const int key = a.id | (efx_fx_gen(a.id, a.stage) << 16);
        if (efx_nuke_draw_model(mi, a.wx, a.wz, frame)
            && g_efxNukeSaid.insert(std::make_pair(key, (int)frame)).second)
            printf("EFXNUKE|id=%d|mesh=%d|stage=%d/%d|frame=%.3f\n",
                   a.id, mi, a.stage, last, frame);
    }
}

/* ---- THE ION CANNON ------------------------------------------------------------------
   ANIM_ION_CANNON is type 59 on the wire -- our brain's own AnimType ordinal
   (defines.h:1485), not the cartridge's 52, which is what efx_recipes.h remaps it to for
   the particle table. Two enums, not a contradiction.

   Until now this drew nothing at all, and unusually that was CORRECT for the particles:
   recipe index 52 is 160 bytes of zero in the ROM, re-dumped byte for byte, so the ion
   cannon genuinely spawns no particles on the console either. Its whole appearance is
   geometry -- a thin bright column dropping out of the sky while three blue-white shock
   rings fire top down at descending heights and expand and dissolve -- and none of that
   geometry was baked. gates.sh's G85 asserted `firemap=0` for exactly this reason and is
   rewritten in the same commit that made it false.

   Stage doubles into the snapshot index; see efx_ion_model for the measurement. */
void efx_draw_ion_meshes(void)
{
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        if (strcmp(a.name, "IONSFX"))
            continue;
        /* NO SHROUD CULL ON A SUPERWEAPON. Every other effect in this file is hidden
           when its cell is under shroud, which is right: an explosion in the fog is
           somebody else's business and showing it would leak the enemy's position.
           A super weapon is the opposite case. The player CHOSE this cell, aimed at
           it through the targeting cursor, and spent a charge on it, and the engine
           fires it whether the cell is mapped or not -- Place_Special_Blast has no
           visibility test of any kind (house.cpp). Culling the draw here meant the
           charge was spent, the strike happened, and nothing appeared, which is
           indistinguishable from a dead button. Reported: "When trying to
           use a Superweapon on Fog of War, it doesnt work. It should launch the
           superweapon, regardless of wether theres fog of war (Shroud) or not."
           Measured before and after: same script, same camera, same target cell
           30,47, same engine pixels 372,612 -- with --noshroud it drew three EFXION
           frames and with the shroud on it drew none. */
        /* ONE clamp, and the renderer's own, so the printed snapshot and the drawn one
           cannot disagree. They used to be written out twice with a bare literal 9 in the
           printf, which is how a table of ten and a clamp of nine drifted apart. */
        int snap = a.stage * 2;
        if (snap < 0) snap = 0;
        if (snap > ION_SNAPSHOTS - 1) snap = ION_SNAPSHOTS - 1;
        const int mi = efx_ion_model(snap);
        const int key = a.id | (efx_fx_gen(a.id, a.stage) << 16);
        if (g_efxIonSaid.insert(std::make_pair(key, snap)).second)
            printf("EFXION|id=%d|mesh=%d|stage=%d/%d|snap=%d\n",
                   a.id, mi, a.stage, a.stages, snap);
        if (mi < 0)
            continue;      /* reported first, so a pack with no ION snapshots says so */
        efx_ion_draw_model(mi, a.wx, a.wz);
    }
}

GLuint g_efxGradeProg = 0;
bool g_efxGradeTried = false;
bool g_efxMeshGrade = false;
long g_efxGradeDraws = 0;

void efx_grade_uniforms(GLuint program)
{
    const FxObjectGrade grade=fx_effect_grade(&g_fx);
    const float a[4]={grade.bright,grade.contrast,grade.exposure,grade.gamma};
    const float b[4]={grade.sat,grade.warmth,grade.tint,
        g_efxEnhOn && fx_object_grade_active(grade) ? 1.0f : 0.0f};
    fx_set4fv(program,"uObjectGrade0",1,a);
    fx_set4fv(program,"uObjectGrade1",1,b);
    fx_set3f(program,"uObjectGradeRGB",grade.red,grade.green,grade.blue);
}

bool efx_grade_begin(bool textured)
{
    const FxObjectGrade grade=fx_effect_grade(&g_fx);
    if (!g_efxEnhOn || !fx_object_grade_active(grade)) return false;
    if (!g_efxGradeTried) {
        g_efxGradeTried = true;
        static const char* VS =
            "varying vec4 vCol;\n"
            "void main() { gl_Position = ftransform(); gl_TexCoord[0] = gl_MultiTexCoord0; vCol = gl_Color; }\n";
        static const char* FS =
            "uniform sampler2D uTex;\n"
            "uniform int uTextured, uTextureAlpha;\n"
            "uniform float uTextureScale;\n"
            "varying vec4 vCol;\n"
            FX_OBJECT_GRADE_GLSL
            "void main() {\n"
            "    vec4 c=(uTextured == 1 ? texture2D(uTex,gl_TexCoord[0].xy) : vec4(1.0))*vCol;\n"
            "    gl_FragColor=vec4(objectGrade(c.rgb*uTextureScale),uTextureAlpha == 1 ? c.a : vCol.a);\n"
            "}\n";
        if (fx_gl_ready) {
            const GLuint vs = fx_compile(GL_VERTEX_SHADER, VS, "efx grade");
            const GLuint fs = vs ? fx_compile(GL_FRAGMENT_SHADER, FS, "efx grade") : 0;
            if (vs && fs) {
                GLuint p = fx_glCreateProgram();
                fx_glAttachShader(p, vs); fx_glAttachShader(p, fs); fx_glLinkProgram(p);
                GLint ok = 0; fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
                if (ok) g_efxGradeProg = p; else fx_glDeleteProgram(p);
            }
            if (vs) fx_glDeleteShader(vs);
            if (fs) fx_glDeleteShader(fs);
        }
    }
    if (!g_efxGradeProg) return false;
    fx_glUseProgram(g_efxGradeProg);
    fx_set1i(g_efxGradeProg,"uTex",0); efx_grade_textured(textured); efx_grade_scale(1.0f);
    efx_grade_alpha(true); efx_grade_uniforms(g_efxGradeProg);
    g_efxGradeDraws++;
    return true;
}

void efx_host_meshes_draw(int phase)
{
    if (!g_efxHostMeshes) return;
    const bool graded=efx_grade_begin(false);
    g_efxMeshGrade=graded;
    g_efxHostMeshes(phase);
    g_efxMeshGrade=false;
    if (graded) fx_glUseProgram(0);
}

GLuint g_smokeLitProg = 0;
bool   g_smokeLitTried = false;
GLuint g_smokeLitDepth = 0;
int    g_smokeLitDepthW = 0, g_smokeLitDepthH = 0;
bool   g_smokeLitReady = false;
long   g_smokeLitDrawn = 0;
float  g_smokeLitNormal[3];
float  g_smokeLitSun[2];
float  g_smokeLitLast[4];

const char* SMOKE_LIT_VS =
    "#version 120\n"
    "uniform vec2  uUVMax;\n"          /* the used sub-rect's far texcoords (u1, v1) */
    "uniform vec3  uF;\n"              /* toward the camera */
    "uniform float uDepthPush;\n"      /* the ball's front, puff radii from the card; 0 = flat */
    "varying vec4  vCol;\n"
    "varying vec3  vW;\n"              /* world position, cells */
    "varying vec2  vCorner;\n"         /* -1..1 across the card, +1 at its top */
    "varying float vRad;\n"            /* the puff's radius, cells */
    "void main() {\n"
    "    gl_Position = ftransform();\n"
    "    gl_TexCoord[0] = gl_MultiTexCoord0;\n"
    "    vCol = gl_Color;\n"
    "    vW = gl_Vertex.xyz;\n"
    "    vec2 t = gl_MultiTexCoord0.xy / max(uUVMax, vec2(1e-4));\n"
    "    vCorner = vec2(t.x * 2.0 - 1.0, 1.0 - t.y * 2.0);\n"
    /* the card's centre rides in the normal (set once per card); a corner lies a
       half-diagonal from it */
    "    vRad = length(gl_Vertex.xyz - gl_Normal) * 0.70710678;\n"
    /* the depth of the ball's front, at the card's own place on screen */
    "    if (uDepthPush > 0.0) {\n"
    "        vec4 f = gl_ModelViewProjectionMatrix * vec4(gl_Vertex.xyz + uF * (vRad * uDepthPush), 1.0);\n"
    "        if (f.w > 1e-4) gl_Position.z = f.z / f.w * gl_Position.w;\n"
    "    }\n"
    "}\n";

const char* SMOKE_LIT_FS =
    "#version 120\n"
    "uniform sampler2D uTex;\n"
    "uniform sampler2D uDepth;\n"
    "uniform vec2  uUVMax;\n"
    "uniform vec4  uVP;\n"             /* the viewport the depth copy covers */
    "uniform mat4  uInvVP;\n"          /* world from normalised device coordinates */
    "uniform vec3  uR, uU, uF;\n"      /* card right, card up, toward the camera */
    "uniform vec3  uToSun, uToSun2;\n"
    "uniform float uSun2;\n"           /* the second sun's part of the direct light */
    "uniform float uShare;\n"          /* the sky's share of the light on level ground */
    "uniform float uWrap;\n"
    "uniform float uBall;\n"           /* the ball's radius on the card */
    "uniform vec2  uMarch;\n"          /* texcoord step toward the sun, the full reach */
    "uniform float uDensity;\n"        /* the self-shadow's weight, 0 = none */
    "uniform float uRef;\n"            /* the mean shading of a typical puff */
    "uniform float uStrength;\n"
    "uniform float uSoft;\n"           /* the ball's half depth, puff radii, 0 = none */
    "uniform float uFoot;\n"           /* a flame's card: its foot rounded off, 0 = none */
    "varying vec4  vCol;\n"
    "varying vec3  vW;\n"
    "varying vec2  vCorner;\n"
    "varying float vRad;\n"
    FX_OBJECT_GRADE_GLSL
    "float smoke_lit_sun(vec3 N, vec3 L) { return clamp((dot(N, L) + uWrap) / (1.0 + uWrap), 0.0, 1.0); }\n"
    "float smoke_lit_shade(vec3 N, float T) {\n"
    "    float sun = mix(min(smoke_lit_sun(N, uToSun) * T, 1.25), smoke_lit_sun(N, uToSun2), uSun2);\n"
    "    return uShare * (0.75 + 0.25 * N.y) + (1.0 - uShare) * sun;\n"
    "}\n"
    "void main() {\n"
    "    vec2 st = gl_TexCoord[0].xy;\n"
    "    vec4 c = texture2D(uTex, st) * vCol;\n"
    "    vec2 q = vCorner / uBall;\n"
    "    float r2 = dot(q, q);\n"
    "    if (r2 > 1.0) { q *= inversesqrt(r2); r2 = 1.0; }\n"
    "    vec3 N = normalize(q.x * uR + q.y * uU + sqrt(1.0 - r2) * uF);\n"
    "    float T = 1.0;\n"
    "    if (uDensity > 0.0) {\n"
    /* more smoke toward the sun than away from it: this point is in the lee of a lump */
    "        float dS = texture2D(uTex, clamp(st + uMarch * 0.5, vec2(0.0), uUVMax)).a\n"
    "                 + texture2D(uTex, clamp(st + uMarch,       vec2(0.0), uUVMax)).a;\n"
    "        float dA = texture2D(uTex, clamp(st - uMarch * 0.5, vec2(0.0), uUVMax)).a\n"
    "                 + texture2D(uTex, clamp(st - uMarch,       vec2(0.0), uUVMax)).a;\n"
    "        T = exp(-uDensity * (dS - dA) * 0.5);\n"
    "    }\n"
    "    float m = mix(1.0, smoke_lit_shade(N, T) / uRef, uStrength);\n"
    "    vec3 alb = objectDecode(c.rgb);\n"
    "    vec3 lit = alb * max(m, 0.0);\n"
    "    float a = c.a;\n"
    "    if (uFoot > 0.0) a *= smoothstep(0.0, uFoot, vCorner.y + 1.0 - uFoot * vCorner.x * vCorner.x);\n"
    "    if (uSoft > 0.0) {\n"
    "        vec2 uv = (gl_FragCoord.xy - uVP.xy) / uVP.zw;\n"
    "        float d = texture2D(uDepth, uv).r;\n"
    "        vec4 P = uInvVP * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0);\n"
    /* how far the scene lies behind the card along the view, against the ball's half
       chord at this point of the card */
    "        float gap = dot(vW - P.xyz / P.w, uF);\n"
    "        float h = uSoft * uBall * vRad * max(sqrt(max(1.0 - r2, 0.0)), 0.25);\n"
    "        a *= clamp((gap + h) / (2.0 * h), 0.0, 1.0);\n"
    "    }\n"
    "    gl_FragColor = vec4(objectGrade(objectEncode(lit)), a);\n"
    "}\n";

/* Built once, on first use; a failure leaves the smoke on the fixed-function draw. */
bool smoke_lit_program(void)
{
    if (!g_smokeLitTried) {
        g_smokeLitTried = true;
        if (fx_gl_ready) {
            const GLuint vs = fx_compile(GL_VERTEX_SHADER, SMOKE_LIT_VS, "lit smoke");
            const GLuint fs = vs ? fx_compile(GL_FRAGMENT_SHADER, SMOKE_LIT_FS, "lit smoke") : 0;
            if (vs && fs) {
                GLuint p = fx_glCreateProgram();
                fx_glAttachShader(p, vs); fx_glAttachShader(p, fs); fx_glLinkProgram(p);
                GLint ok = 0; fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
                if (ok) g_smokeLitProg = p; else fx_glDeleteProgram(p);
            }
            if (vs) fx_glDeleteShader(vs);
            if (fs) fx_glDeleteShader(fs);
        }
        fprintf(stderr, "SMOKELIT|program|%s\n", g_smokeLitProg ? "ready" : "unavailable, smoke stays flat");
    }
    return g_smokeLitProg != 0;
}

/* Is this particle of a slot lit. One lying flat is a decal on the ground (Red Alert's
   water foam): never. In the Intensity system's white blob, a grey with no flash on it
   is a puff of smoke or dust (the launchers' and guns' puffs, the dust a shell kicks up,
   Red Alert's black plume); anything coloured is a spark or glowing dirt, and a grey
   near white is a water drop (Red Alert's water shells throw them at 235). */
bool smoke_lit_particle(const EfxPart& p, int mode)
{
    if (!mode || p.flat) return false;
    if (mode == 1 || mode == SMOKE_LIT_FLAME) return true;
    if (p.muzzleFlash || p.explosionBloom) return false;
    const int hi = p.r > p.g ? (p.r > p.b ? p.r : p.b) : (p.g > p.b ? p.g : p.b);
    const int lo = p.r < p.g ? (p.r < p.b ? p.r : p.b) : (p.g < p.b ? p.g : p.b);
    return hi - lo < 40 && hi <= 200;
}

/* THE MEAN SHADING OF A TYPICAL PUFF, for the current suns and camera: the shader's
   shading averaged over an opaque disc the size of the art (SMOKE_LIT_BALL of the
   card), with the self-shadow that disc casts on itself. The shader divides by it, so
   a puff keeps its tuned average brightness and only the balance across it changes. A
   reference taken at the puff's face alone was tried first: the face already faces the
   sun, so the sun's side could gain only a few per cent while the far side lost much
   more, and the change was too small to see. */
float smoke_lit_reference(const float* R, const float* U, const float* F,
                                 const float* toSun, const float* toSun2, float sun2,
                                 float share, float wrap)
{
    const int G = 24;
    double sum = 0.0, wsum = 0.0;
    for (int j = 0; j < G; j++)
        for (int i = 0; i < G; i++) {
            const float qx = ((i + 0.5f) / G) * 2.0f - 1.0f;
            const float qy = ((j + 0.5f) / G) * 2.0f - 1.0f;
            const float r2 = qx * qx + qy * qy;
            if (r2 > 1.0f) continue;
            const float qz = sqrtf(1.0f - r2);
            float N[3] = { qx * R[0] + qy * U[0] + qz * F[0],
                           qx * R[1] + qy * U[1] + qz * F[1],
                           qx * R[2] + qy * U[2] + qz * F[2] };
            const float nl = sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
            for (int k = 0; k < 3; k++) N[k] /= nl > 1e-6f ? nl : 1.0f;
            const float sun = (1.0f - sun2) * smoke_lit_wrapped(N, toSun, wrap)
                            + sun2 * smoke_lit_wrapped(N, toSun2, wrap);
            /* weighted by the ball's depth there: how much smoke the eye looks through */
            sum += qz * (share * (0.75f + 0.25f * N[1]) + (1.0f - share) * sun);
            wsum += qz;
        }
    const float ref = wsum > 0.0 ? (float)(sum / wsum) : 1.0f;
    return ref > 0.05f ? ref : 0.05f;
}

/* Once per pass, before the first lit card: copy the scene's depth, and hand the program
   everything that is the same for every card. Outside glBegin/glEnd. */
void smoke_lit_frame(const float* R, const float* U)
{
    if (g_smokeLitReady) return;
    g_smokeLitReady = true;
    const GLuint p = g_smokeLitProg;
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    float P[16], MV[16], VPm[16], inv[16];
    glGetFloatv(GL_PROJECTION_MATRIX, P);
    glGetFloatv(GL_MODELVIEW_MATRIX, MV);
    fx_mat_mul(P, MV, VPm);
    const bool invOk = fx_mat_invert(VPm, inv) != 0;
    const bool soft = g_fx.smoke_soft > 0.0f && vp[2] > 0 && vp[3] > 0 && invOk;
    if (soft) {
        glActiveTexture(GL_TEXTURE1);
        if (!g_smokeLitDepth) glGenTextures(1, &g_smokeLitDepth);
        glBindTexture(GL_TEXTURE_2D, g_smokeLitDepth);
        if (g_smokeLitDepthW != vp[2] || g_smokeLitDepthH != vp[3]) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, vp[2], vp[3], 0,
                         GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
            g_smokeLitDepthW = vp[2]; g_smokeLitDepthH = vp[3];
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], vp[2], vp[3]);
        glActiveTexture(GL_TEXTURE0);
    }
    /* toward the camera: right x up, which is the lookAt z axis the basis was built from */
    float F[3] = { R[1] * U[2] - R[2] * U[1], R[2] * U[0] - R[0] * U[2], R[0] * U[1] - R[1] * U[0] };
    const float fl = sqrtf(F[0] * F[0] + F[1] * F[1] + F[2] * F[2]);
    for (int k = 0; k < 3; k++) F[k] /= fl > 1e-6f ? fl : 1.0f;
    fx_sun_dir();
    const float toSun[3]  = { -g_fxSunDir[0], -g_fxSunDir[1], -g_fxSunDir[2] };
    const float toSun2[3] = { -g_fxSecondSunDir[0], -g_fxSecondSunDir[1], -g_fxSecondSunDir[2] };
    /* the sky's share of the light on level ground, and the second sun's share of the
       direct part, as the light pass divides them */
    const float sky = fx_sky_energy() * (fx_unified_lighting() ? g_fx.terrain_ambient : 0.6f);
    const float sunLit  = fx_sun_energy() * (toSun[1] > 0.1f ? toSun[1] : 0.1f);
    const float sun2Lit = fx_second_sun_energy() * (toSun2[1] > 0.1f ? toSun2[1] : 0.1f);
    float share = sky + sunLit + sun2Lit > 1e-4f ? sky / (sky + sunLit + sun2Lit) : 1.0f;
    share = share < 0.15f ? 0.15f : share > 0.9f ? 0.9f : share;
    const float sun2 = sunLit + sun2Lit > 1e-4f ? sun2Lit / (sunLit + sun2Lit) : 0.0f;
    const float wrap = SMOKE_LIT_WRAP;
    /* the primary sun across the card; its length is how far across the card it lies */
    g_smokeLitSun[0] = toSun[0] * R[0] + toSun[1] * R[1] + toSun[2] * R[2];
    g_smokeLitSun[1] = toSun[0] * U[0] + toSun[1] * U[1] + toSun[2] * U[2];
    const float across = sqrtf(g_smokeLitSun[0] * g_smokeLitSun[0] + g_smokeLitSun[1] * g_smokeLitSun[1]);
    const float density = SMOKE_LIT_DENSITY * (across < 1.0f ? across : 1.0f);
    fx_glUseProgram(p);
    fx_set1i(p, "uTex", 0);
    fx_set1i(p, "uDepth", 1);
    const float vpf[4] = { (float)vp[0], (float)vp[1], (float)vp[2], (float)vp[3] };
    fx_set4fv(p, "uVP", 1, vpf);
    if (invOk) fx_setmat(p, "uInvVP", inv);
    fx_set3f(p, "uR", R[0], R[1], R[2]);
    fx_set3f(p, "uU", U[0], U[1], U[2]);
    fx_set3f(p, "uF", F[0], F[1], F[2]);
    fx_set3f(p, "uToSun", toSun[0], toSun[1], toSun[2]);
    fx_set3f(p, "uToSun2", toSun2[0], toSun2[1], toSun2[2]);
    fx_set1f(p, "uSun2", sun2);
    fx_set1f(p, "uShare", share);
    fx_set1f(p, "uWrap", wrap);
    fx_set1f(p, "uBall", SMOKE_LIT_BALL);
    fx_set1f(p, "uDensity", density);
    const float ref = SMOKE_LIT_REF_TRIM * smoke_lit_reference(R, U, F, toSun, toSun2, sun2, share, wrap);
    fx_set1f(p, "uRef", ref);
    g_smokeLitLast[0] = share; g_smokeLitLast[1] = sun2; g_smokeLitLast[2] = ref; g_smokeLitLast[3] = density;
    fx_set1f(p, "uStrength", g_fx.smoke_light_strength);
    fx_set1f(p, "uSoft", soft ? g_fx.smoke_soft : 0.0f);
    fx_set1f(p, "uDepthPush", soft ? g_fx.smoke_soft * SMOKE_LIT_BALL : 0.0f);
    efx_grade_uniforms(p);
    glGetFloatv(GL_CURRENT_NORMAL, g_smokeLitNormal);
}

/* Switch to the lit program for one slot's cards. */
void smoke_lit_use(const float* R, const float* U, float u1, float v1, bool flame)
{
    smoke_lit_frame(R, U);
    const GLuint p = g_smokeLitProg;
    fx_glUseProgram(p);
    fx_set2f(p, "uUVMax", u1, v1);
    fx_set1f(p, "uStrength", flame ? 0.0f : g_fx.smoke_light_strength);
    fx_set1f(p, "uFoot", flame ? 0.5f : 0.0f);
    /* the march toward the sun in this slot's texcoords: across the card is u, and up
       the card is toward v = 0 */
    const float sl = sqrtf(g_smokeLitSun[0] * g_smokeLitSun[0] + g_smokeLitSun[1] * g_smokeLitSun[1]);
    const float k = sl > 1e-4f ? SMOKE_LIT_REACH / sl : 0.0f;
    fx_set2f(p, "uMarch", g_smokeLitSun[0] * k * 0.5f * u1, -g_smokeLitSun[1] * k * 0.5f * v1);
    if (g_fx.smoke_soft > 0.0f && g_smokeLitDepth) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, g_smokeLitDepth);
        glActiveTexture(GL_TEXTURE0);
    }
}

void efx_draw_particles(const float* R, const float* U, bool explosionOnly)
{
    const int nTot = g_efxNPart + g_efxNChunk;
    if (nTot <= 0) { g_efxDrawn = 0; return; }

    static int bucket[EFX_NBUCKET + 1];
    memset(bucket, 0, sizeof(bucket));

    /* Pass one: bucket key per particle, and the shroud cull. A particle standing in
       a shroud-hidden cell is not drawn (the module predates the shroud pass and
       would otherwise flash above the black); the pool still holds it, because the
       pool is engine truth and the draw is the view. */
    int n = 0;
    for (int i = 0; i < nTot; i++) {
        /* WHICH POOL a particle came from is what makes it a chunk, and that is now the
           only thing asked. It used to be asked by stamping sys = 9 on every chunk and
           testing for 9 -- and 9 is ALSO a real particle system, FLTHROW, the
           flamethrower's own. So every flame sprite the engine raised was mistaken for a
           debris chunk, had efx_chunk_model() called on it against uninitialised
           family/mesh bytes, and was skipped. That is why the Flame Troopers threw
           nothing: the particles existed and the draw dropped them. */
        const bool isChunk = (i >= g_efxNPart);
        const EfxPart& p = isChunk ? g_efxChunk[i - g_efxNPart] : g_efxPart[i];
        // The bloom isolation draw reuses actual posed, depth-tested particle quads.
        // Muzzle flashes, smoke, debris meshes, lamps and other emitters never enter it.
        if (explosionOnly && (isChunk || (!p.explosionBloom && !p.muzzleFlash) || p.sys == 6)) continue;
        /* A chunk that RESOLVES to a mesh is drawn after the sprites instead. One that
           does not -- a pack from before the chunk bake -- must stay in this bucket and
           keep the ember sprite, or it would simply vanish. Getting that wrong made
           every chunk invisible on an old pack, which is exactly the kind of silent
           regression the fallback exists to prevent. */
        if (isChunk && efx_chunk_model((int)p.family, (int)p.mesh) >= 0)
            continue;
        if (p.hw <= 0.0f || efx_hidden(p.x, p.z))
            continue;
        /* The ember art, for a chunk falling back to a sprite. Under Enhanced, a particle
           with a sheet of its own takes that sheet's slot. */
        const int sysIdx = isChunk ? 8
                         : (g_efxEnhOn && p.sheet && p.sheet <= EFX_ENH_NSRCSHEET) ? 10 + p.sheet - 1
                         : (int)p.sys;
        const EfxSeq* s = efx_slot_seq(sysIdx);
        if (!s || s->frames <= 0)
            continue;
        if (!explosionOnly) g_efxSlotDrawn[sysIdx][efx_seq_is_enh(s) ? 1 : 0]++;
        /* THE CARTRIDGE STRETCHES THE WHOLE STRIP ACROSS THE PARTICLE'S LIFE. There is
           no per-template frame RATE: the byte we used to read as one (+0x31) is the
           ALPHA RAMP SLOPE, see the alpha law below. Both the triangle path
           (RAM 0x80050060) and the quad path (RAM 0x80050298) compute the frame as
               frame = (lifeTotal - lifeLeft) * nframes / lifeTotal
           and apply it as a T offset of frame * 32 texels down a vertical film strip. */
        int fr = (p.life > 0) ? (p.age * s->frames) / p.life : 0;
        if (fr >= s->frames) fr = s->frames - 1;
        if (fr > 15) fr = 15;
        if (fr < 0) fr = 0;
        g_efxBKey[n] = (short)(sysIdx * 16 + fr);
        g_efxOrder[n] = (short)i;
        bucket[g_efxBKey[n]]++;
        n++;
    }
    g_efxDrawn = n;
    if (!n) return;

    /* Counting sort into bucket order: O(n) once, instead of ten scans of the pool. */
    int sum = 0;
    for (int k = 0; k < EFX_NBUCKET; k++) { const int c = bucket[k]; bucket[k] = sum; sum += c; }
    bucket[EFX_NBUCKET] = sum;
    static short sorted[EFX_MAX_PART + EFX_MAX_CHUNK];
    static int   cursor[EFX_NBUCKET];
    memcpy(cursor, bucket, sizeof(cursor));
    for (int i = 0; i < n; i++)
        sorted[cursor[g_efxBKey[i]]++] = g_efxOrder[i];

    glEnable(GL_TEXTURE_2D);
    /* The isolation target is semantic coverage: red=explosion, green=muzzle.
       Its channels must never receive RGB/saturation/tint grading. The bloom's
       bright pass reads its radiance from the already-graded visible scene. */
    const bool graded = !explosionOnly && efx_grade_begin();
    const bool smokeLit = !explosionOnly && smoke_lit_want();   /* LIT SOFT SMOKE */
    int lastAdditive = -1;
    /* Each system in the cartridge's order, and right after it any Enhanced source sheet
       drawing with that system. */
    int order[EFX_NSLOT], nOrder = 0;
    for (int d = 0; d < 10; d++) {
        order[nOrder++] = EFX_DRAW_ORDER[d];
        for (int e = 0; e < EFX_ENH_NSRCSHEET; e++)
            if (EFX_ENH_SRCSHEET[e].sys == EFX_DRAW_ORDER[d]) order[nOrder++] = 10 + e;
    }
    for (int oi = 0; oi < nOrder; oi++) {
        const int slot = order[oi];
        const int sys = slot < 10 ? slot : (int)EFX_ENH_SRCSHEET[slot - 10].sys;
        const EfxSeq* s = efx_slot_seq(slot);
        if (!s) continue;
        const float u1 = (float)s->uw / (float)s->w;
        const float v1 = (float)s->uh / (float)s->h;
        /* LIT SOFT SMOKE: a slot that can hold smoke draws the particles that are not
           lit first, as before, and its lit ones in a second pass through the lit
           program; a pass with nothing in it is skipped. Off, this is one unlit pass. */
        const int smokeMode = smoke_lit_slot(slot);
        const int litMode = smokeLit ? smokeMode : 0;
        int nLit = 0, nUnlit = 0;
        if (litMode) {
            const int sLo = bucket[slot * 16], sHi = bucket[slot * 16 + 16 > EFX_NBUCKET ? EFX_NBUCKET : slot * 16 + 16];
            for (int j = sLo; j < sHi; j++) {
                const int i = sorted[j];
                const EfxPart& p = (i < g_efxNPart) ? g_efxPart[i] : g_efxChunk[i - g_efxNPart];
                if (smoke_lit_particle(p, litMode)) nLit++; else nUnlit++;
            }
        }
        for (int litPass = 0; litPass < 2; litPass++) {
        const bool lit = litPass == 1;
        if (lit ? nLit == 0 : litMode && nUnlit == 0) continue;
        if (lit) smoke_lit_use(R, U, u1, v1, litMode == SMOKE_LIT_FLAME);
        for (int fr = 0; fr < s->frames && fr < 16; fr++) {
            const int k = slot * 16 + fr;
            const int lo = bucket[k], hi = bucket[k + 1 > EFX_NBUCKET ? EFX_NBUCKET : k + 1];
            if (hi <= lo) continue;
            const bool additive = EFX_SYS[sys].additive
                                  || (slot >= 10 && EFX_ENH_SRCSHEET[slot - 10].additive);
            if ((int)additive != lastAdditive) {
                lastAdditive = additive;
                glBlendFunc(GL_SRC_ALPHA, lastAdditive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
            }
            glBindTexture(GL_TEXTURE_2D, s->gl[fr]);
            glBegin(GL_QUADS);
            for (int j = lo; j < hi; j++) {
                const int i = sorted[j];
                const EfxPart& p = (i < g_efxNPart) ? g_efxPart[i]
                                                    : g_efxChunk[i - g_efxNPart];
                if (litMode && smoke_lit_particle(p, litMode) != lit) continue;
                if (lit) { glNormal3f(p.x, p.y, p.z); g_smokeLitDrawn++; }
                /* The source's own stored alpha, held flat and then ramped off over
                   the last quarter of the life. This is a POP GUARD, not a decay
                   curve: the cartridge's art already carries the decay -- the
                   FireBall burst shrinks to nothing across its twelve frames, the
                   Burn_Smoke puff darkens to black across its six, the Debris ember
                   sooties across its eight -- and an extra falloff on top of that was
                   what turned the FRAG1 fireball into a pale wash where c078 shows a
                   dense gold glow (both were looked at). */
                /* The cartridge's own alpha law (RAM 0x8004FFC8):
                       alpha = min(lifeLeft * slope, cap)
                   with slope = the visual record's +0x31 and cap = its +0x32. So a
                   particle is at FULL alpha until lifeLeft * slope drops below the cap
                   and then fades linearly to nothing. The old code here was a "pop
                   guard" of our own invention -- a flat alpha with a falloff over the
                   last quarter of the life -- which is a different curve entirely. */
                int ai = (int)(p.life - p.age) * (int)p.arate;
                if (ai > (int)p.a) ai = (int)p.a;
                if (ai < 0) ai = 0;
                /* Overlapping Enhanced smoke/landing flares were reading as solid
                   cards. Keep their source fade curve and reduce optical density;
                   flames, sparks, ground marks and original modes are unchanged. */
                if (g_fx.enabled && smokeMode != SMOKE_LIT_FLAME && smoke_lit_particle(p,smokeMode)) ai=(ai*65+50)/100;
                /* A flat particle lies on the ground: world east and world north as its
                   axes, which winds it the way a camera-facing one is wound as seen from
                   above. */
                static const float FLAT_R[3] = { 1.0f, 0.0f, 0.0f };
                static const float FLAT_U[3] = { 0.0f, 0.0f, -1.0f };
                const bool flat = g_efxEnhOn && p.flat;
                /* a chunk trail's ember under Enhanced: a streak (efx_streak_batched) */
                if (g_efxEnhOn && i < g_efxNPart && p.sys == 8 && (p.tx != 0.0f || p.ty != 0.0f || p.tz != 0.0f)
                    && efx_streak_batched(p, R, U, u1, v1, (float)ai / 255.0f, explosionOnly))
                    continue;
                efx_quad_batched(p, flat ? FLAT_R : R, flat ? FLAT_U : U, u1, v1, (float)ai / 255.0f, explosionOnly);
            }
            glEnd();
        }
        if (lit) smoke_lit_done(graded);
        }
    }
    if (smokeLit) smoke_lit_end();
    if (graded) fx_glUseProgram(0);
    glDisable(GL_TEXTURE_2D);
}

/* Draw one anim from the cartridge art. Returns the sequence it used (for the
   dump), or NULL when this anim has no textured recipe and the procedural path
   should handle it. A recipe with a NULL sequence draws nothing on purpose.

   LEGACY PATH. This is the pre-particle-system draw: one billboard per anim. It runs
   only when efx_step() has never been called, i.e. when cnc_eyes.cpp has not been
   given its one-line tick hook, so that this header can land on its own without
   changing what is on screen. Once the pool has a clock, efx_draw_particles() above
   replaces it entirely. */
const char* efx_draw_tex(const EfxAnim& a, const float* R, const float* U)
{
    const EfxArt* art = efx_art(a.name);
    if (!art)
        return NULL;
    if (!art->seq)
        return "none";                       /* the N64 shows nothing, so do we */
    const EfxSeq* s = efx_seq(art->seq);
    if (!s)
        return NULL;
    const EfxClass c = efx_classify(a.name);
    const float t = efx_life(a, c);
    const float cells = (float)a.size / 24.0f;
    const float aspect = (float)s->uh / (float)s->uw;
    const float hw = art->size * (cells > 0.f ? cells : 1.f);
    const float hh = hw * aspect;

    glBlendFunc(GL_SRC_ALPHA, art->additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);

    const float gy = efx_ground(a.wx, a.wz);
    if (art->oneshot) {
        const int fr = (int)(t * (float)(s->frames - 1) + 0.5f);
        const float fade = 1.0f - t * t * t;             /* frames carry the decay */
        /* explosions grow a touch as they run; smoke puffs drift up instead */
        const float grow = art->additive ? (0.85f + 0.35f * t) : 1.0f;
        const float rise = art->additive ? 0.05f * t : 0.30f * t;
        efx_quad_tex(s, fr, R, U, a.wx, gy + 0.22f + hh + rise, a.wz,
                     hw * grow, hh * grow, fade);
    } else {
        /* looping: the engine stage drives the cartridge frames directly, so a
           given input log always shows the same flames. Smoke rises per loop. */
        const int fr = a.stage % s->frames;
        if (art->additive) {
            efx_quad_tex(s, fr, R, U, a.wx, gy + 0.18f + hh, a.wz, hw, hh, 0.95f);
        } else {
            const float ph = (float)(a.stage % 16) / 16.0f;
            efx_quad_tex(s, fr, R, U, a.wx, gy + 0.25f + hh + 0.55f * ph, a.wz,
                         hw * (1.0f + 0.3f * ph), hh * (1.0f + 0.3f * ph),
                         0.65f * (1.0f - 0.55f * ph) + 0.15f);
        }
    }

    /* the N64 recipe's companion smoke (Napalm_Smoke_*, Smoke_Burn_*, FRAG smoke
       column): one Burn_Smoke puff above the core, alpha-blended, rising. */
    if (art->smoke) {
        const EfxSeq* sm = efx_seq("SMOKE");
        if (sm) {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            const float ph = art->oneshot ? t : (float)(a.stage % 16) / 16.0f;
            const int fr = art->oneshot ? (int)(ph * (float)(sm->frames - 1) + 0.5f)
                                        : (a.stage / 2) % sm->frames;
            const float sh = hw * 0.8f;
            efx_quad_tex(sm, fr, R, U, a.wx, gy + 0.30f + 2.0f * hh + 0.8f * ph, a.wz,
                         sh, sh, 0.55f * (1.0f - 0.6f * ph));
        }
    }
    return art->seq;
}

void efx_draw(const float* bbRight, const float* bbUp)
{
    if (!g_efxAnnounced) {
        g_efxAnnounced = true;
        if (g_efxHaveArt)
            fprintf(stderr,
                    "effects: drawing with the cartridge's particle textures "
                    "(efx.pack). The engine anim is a TRIGGER for the N64 particle "
                    "recipes. The eight ANIM_CHEM_*, which the cartridge's table has "
                    "no entry for, borrow the flamethrower's recipe for the same "
                    "direction and recolour it green -- everything but that colour is "
                    "the console's, and efxdump names the borrowed recipe on each "
                    "EFXSPAWN line. If the host never calls efx_step() the pool "
                    "has no clock and the old one-billboard-per-anim path runs "
                    "instead (efxdump reports pool=no-clock). Infantry deaths are "
                    "drawn by draw_sprite (the DOS die sequences when "
                    "dosinfantry.pack is loaded, else the N64 DETH strips).\n");
        else
            fprintf(stderr,
                    "effects: drawing engine anims/bullets as APPROXIMATE procedural "
                    "billboards (no efx.pack -- run bake_efx.py for the real N64 "
                    "particle art). Infantry deaths are drawn by draw_sprite (the "
                    "DOS die sequences when dosinfantry.pack is loaded, else the "
                    "N64 DETH strips).\n");
    }
    if (g_efxAnims.empty() && g_efxBullets.empty() &&
        g_efxNPart == 0 && g_efxNChunk == 0) {
        if (g_efxHostMeshes && g_efxPoolLive && g_efxHaveArt) {
            efx_host_meshes_draw(0);
            efx_host_meshes_draw(1);
        }
        return;
    }

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);

    std::vector<const EfxAnim*> leftovers;
    if (g_efxPoolLive && g_efxHaveArt) {
        /* THE PARTICLE PASS. The anims themselves draw nothing at all now: they are
           triggers, and everything on screen is a particle the pool integrated on the
           engine's own tick. NOTHING takes the procedural path below any more: the
           eight ANIM_CHEM_* were the last family that did, and efx_recipe_index gives
           them the flamethrower's recipe. The loop stays because efx_proc_fallback is
           still the thing that decides, and because an anim this build has never seen
           must still be shown loudly rather than dropped. */
        efx_host_meshes_draw(0);
        efx_draw_particles(bbRight, bbUp);
        const bool meshGrade=efx_grade_begin(false);
        g_efxMeshGrade=meshGrade;
        efx_draw_chunk_meshes();
        efx_draw_nuke_meshes();
        efx_draw_ion_meshes();
        g_efxMeshGrade=false;
        if (meshGrade) fx_glUseProgram(0);
        efx_host_meshes_draw(1);
        for (size_t i = 0; i < g_efxAnims.size(); i++) {
            const EfxAnim& a = g_efxAnims[i];
            if (a.type == EFX_TYPE_HOST) {
                g_efxArtUsed[a.name] = "host";
                continue;
            }
            if (!efx_proc_fallback(a)) {
                const int r = efx_recipe_index(a.type);
                g_efxArtUsed[a.name] =
                    (r >= 0 && EFX_RECIPE[r].nslot == 0) ? "empty-by-design"
                                                         : "particles";
                continue;
            }
            g_efxArtUsed[a.name] = "proc";
            if (!efx_hidden(a.wx, a.wz))
                leftovers.push_back(&a);
        }
    } else if (g_efxHaveArt) {
        /* Legacy: one textured billboard per anim. See efx_draw_tex's header -- this
           is what runs when the pool has no engine-tick clock. */
        glEnable(GL_TEXTURE_2D);
        const bool legacyGrade=efx_grade_begin(true);
        for (size_t i = 0; i < g_efxAnims.size(); i++) {
            const EfxAnim& a = g_efxAnims[i];
            if (efx_hidden(a.wx, a.wz))
                continue;
            const char* used = efx_draw_tex(a, bbRight, bbUp);
            if (used)
                g_efxArtUsed[a.name] = used;
            else {
                g_efxArtUsed[a.name] = "proc";
                leftovers.push_back(&a);
            }
        }
        glDisable(GL_TEXTURE_2D);
        if (legacyGrade) fx_glUseProgram(0);
    } else {
        for (size_t i = 0; i < g_efxAnims.size(); i++) {
            const EfxAnim& a = g_efxAnims[i];
            if (!efx_hidden(a.wx, a.wz))
                leftovers.push_back(&a);
        }
    }

    /* Additive pass: sparks, muzzle flashes, explosion cores, fire. */
    const bool procGrade=efx_grade_begin(false);
    g_efxMeshGrade=procGrade;
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < leftovers.size(); i++) {
        const EfxAnim& a = *leftovers[i];
        const EfxClass c = efx_classify(a.name);
        const float gy = efx_ground(a.wx, a.wz);
        const float t = efx_life(a, c);              /* 0 birth .. 1 spent */
        /* The DOS art cell is 24 px; anim Size is its max dimension in those pixels,
           so Size/24 is the effect's footprint in cells. */
        const float cells = (float)a.size / 24.0f;

        switch (c) {
        case EFXC_SPARK: {
            /* One hot pixel-cluster that pops and dies. */
            const float s = 0.10f + 0.06f * t;
            efx_quad(bbRight, bbUp, a.wx, gy + 0.18f, a.wz, s, s,
                     1.0f, 0.95f, 0.55f, 0.9f * (1.0f - t));
        } break;
        case EFXC_MUZZLE: {
            /* Short bright flash at the gun. Two nested quads read as a star. */
            const float s = 0.16f * cells + 0.10f;
            efx_quad(bbRight, bbUp, a.wx, gy + 0.30f, a.wz, s, s * 0.55f,
                     1.0f, 0.85f, 0.30f, 0.85f * (1.0f - 0.5f * t));
            efx_quad(bbRight, bbUp, a.wx, gy + 0.30f, a.wz, s * 0.45f, s * 0.45f,
                     1.0f, 1.0f, 0.85f, 0.9f);
        } break;
        case EFXC_EXPLOSION: {
            /* Fireball: outer shell grows and cools, core shrinks and stays hot. */
            const float grow = 0.25f + 0.75f * t;
            const float ro = 0.55f * cells * grow;
            const float fade = 1.0f - t * t;
            efx_quad(bbRight, bbUp, a.wx, gy + 0.25f + 0.15f * t, a.wz, ro, ro,
                     1.0f, 0.45f + 0.25f * (1.0f - t), 0.10f, 0.75f * fade);
            efx_quad(bbRight, bbUp, a.wx, gy + 0.22f, a.wz, ro * 0.5f * (1.0f - 0.4f * t),
                     ro * 0.5f * (1.0f - 0.4f * t),
                     1.0f, 0.95f, 0.55f, 0.9f * fade);
        } break;
        case EFXC_FIRE: {
            /* Lingering flame: loops while the engine keeps it alive, flicker keyed
               off the engine stage so it is deterministic for a given input log. */
            const float fl = 0.85f + 0.15f * efx_pulse(a, 7);
            const float s = 0.30f * cells * fl + 0.08f;
            efx_quad(bbRight, bbUp, a.wx, gy + s * 0.6f, a.wz, s * 0.6f, s,
                     1.0f, 0.55f, 0.12f, 0.8f);
            efx_quad(bbRight, bbUp, a.wx, gy + s * 0.45f, a.wz, s * 0.3f, s * 0.6f,
                     1.0f, 0.9f, 0.4f, 0.85f);
        } break;
        default:
            break;                    /* smoke + unknown drawn in the alpha pass */
        }
    }

    glEnd();

    /* Visible bullets. The cartridge draws these as tiny 3D MODELS, not billboards:
       its bullet-type table (CodeOverlay ROM 0x1693B0) maps 120MM/DRAGON/MISSILE/
       BOMBLET to model slots 92..95 (unified enum id + 10, the same rule as units)
       and -1 for 50CAL/FLAME, which are never drawn. The models ride the pack like
       every other mesh; efx_bullet_model/efx_bullet_draw_model live in cnc_eyes.cpp
       (they need draw_mesh and g_pack, which this header predates). A bullet name
       with no model in the pack falls back to the old procedural dart, loudly once,
       so an unexpected projectile is visible rather than missing. */
    for (size_t i = 0; g_efxDrawBullets && i < g_efxBullets.size(); i++) {
        const EfxBullet& b = g_efxBullets[i];
        if (g_efxBulletReplaced && g_efxBulletReplaced(b)) continue;
        if (b.invis)
            continue;                 /* 50cal etc: the N64 table says -1, never drawn */
        if (efx_hidden(b.wx, b.wz))
            continue;
        /* TWO bugs used to live in this one line, and together they are why one saw
           only the smoke trail.
           (1) THE GROUND WAS COUNTED TWICE. efx_bullet_draw_model forwards its third
               argument to draw_mesh's YLIFT, and draw_mesh already stands the model on
               terrain_y under the anchor. Passing an ABSOLUTE height therefore drew the
               rocket a whole terrain height above its own trail -- 19 px apart on the
               measured repro. The rocket was not too small to see; it was not where you
               were looking.
           (2) The +0.30f was invented; see EFX_BULLET_LIFT above for the cartridge's
               own value and its evidence. */
        const float lift = efx_bullet_lift(b);                /* above ground   */
        const float y    = efx_ground(b.wx, b.wz) + lift;   /* absolute: the dart below */
        const int mi = efx_bullet_model(b.name);
        if (mi >= 0) {
            float off[3];
            if (g_efxBulletOffset && g_efxBulletOffset(b.id, b.type, b.wx, b.wz, off)) {
                /* draw_mesh stands the model on the ground under its anchor, so the lift
                   is taken against the ground where the model is drawn */
                const float ax = b.wx + off[0], az = b.wz + off[2];
                const float ly = efx_ground(b.wx, b.wz) + lift + off[1] - efx_ground(ax, az);
                efx_bullet_draw_model(mi, ax, ly, az, b.face, efx_bullet_lays_flat(b.name));
            } else {
                efx_bullet_draw_model(mi, b.wx, lift, b.wz, b.face, efx_bullet_lays_flat(b.name));
            }
            continue;
        }
        if (g_efxBulletMiss.find(b.name) == g_efxBulletMiss.end()) {
            g_efxBulletMiss[b.name] = 1;
            fprintf(stderr, "effects: bullet %s has no cartridge model in the pack; "
                            "drawing the procedural dart\n", b.name);
        }
        const float ang = (float)b.face * (float)(M_PI * 2.0 / 256.0);
        const float dx = sinf(ang), dz = -cosf(ang);
        const float s = 0.07f;
        glBegin(GL_QUADS);
        efx_quad(bbRight, bbUp, b.wx, y, b.wz, s, s, 1.0f, 1.0f, 0.85f, 0.95f);
        efx_quad(bbRight, bbUp, b.wx - dx * 0.18f, y, b.wz - dz * 0.18f,
                 s * 0.7f, s * 0.7f, 1.0f, 0.7f, 0.25f, 0.5f);
        glEnd();
    }

    /* Alpha pass: smoke and the honest magenta "no idea what this is" marker. */
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    for (size_t i = 0; i < leftovers.size(); i++) {
        const EfxAnim& a = *leftovers[i];
        const EfxClass c = efx_classify(a.name);
        const float gy = efx_ground(a.wx, a.wz);
        const float cells = (float)a.size / 24.0f;
        if (c == EFXC_SMOKE) {
            /* Rises and thins, then loops: the engine keeps SMOKE_M alive for as
               long as the vehicle burns, so the smoke must not fade out for good. */
            const float t = efx_pulse(a, 16);
            const float s = 0.20f * cells + 0.10f + 0.15f * t;
            efx_quad(bbRight, bbUp, a.wx, gy + 0.25f + 0.55f * t, a.wz, s, s,
                     0.55f, 0.55f, 0.55f, 0.50f * (1.0f - 0.7f * t) + 0.10f);
        } else if (c == EFXC_UNKNOWN) {
            g_efxUnknown[a.name]++;
            efx_quad(bbRight, bbUp, a.wx, gy + 0.3f, a.wz, 0.2f, 0.2f,
                     1.0f, 0.0f, 1.0f, 0.9f);
        }
    }
    glEnd();

    g_efxMeshGrade=false;
    if (procGrade) fx_glUseProgram(0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glColor3f(1.0f, 1.0f, 1.0f);
}

/* "efxdump": everything live right now plus the cumulative spawn table, one
   machine-readable line each, so a harness can assert on effects without pixels. */
void efx_dump(void)
{
    printf("EFXDUMP-BEGIN live_anims=%zu live_bullets=%zu deaths_seen=%d\n",
           g_efxAnims.size(), g_efxBullets.size(), g_efxDeathsSeen);
    for (size_t i = 0; i < g_efxAnims.size(); i++) {
        const EfxAnim& a = g_efxAnims[i];
        printf("EFXDUMP|ANIM|%s|id=%d|type=%d|cell=%.1f,%.1f|stage=%d/%d|loops=%d|"
               "attref=%d|owner=%d|class=%d|biggest=%d|etype=%d|attkind=%d\n",
               a.name, a.id, a.type, a.wx, a.wz, a.stage, a.stages, a.loops,
               a.attref, a.owner, (int)efx_classify(a.name), a.biggest, a.etype, a.attkind);
    }
    /* The art-less anims the renderer is still clocking after the engine dropped them.
       stage=k/biggest here is SYNTHETIC (frame - bornFrame); the engine's own stage on
       the line above is 0/0 for exactly these, which is the bug this exists to fix. A
       gate can read biggest off either line and go red if the brain stops exporting it. */
    for (std::map<std::pair<int, int>, EfxGhost>::const_iterator it = g_efxGhost.begin();
         it != g_efxGhost.end(); ++it)
        printf("EFXGHOST|%s|id=%d|type=%d|cell=%.1f,%.1f|stage=%d/%d|born=%d|attref=%d\n",
               it->second.an.name, it->second.an.id, it->second.an.type,
               it->second.an.wx, it->second.an.wz,
               g_efxStepFrame - it->second.bornFrame, it->second.biggest,
               it->second.bornFrame, it->second.an.attref);
    /* flat= is the draw's own orientation decision for this bullet, so a gate can hold
       the readout and the picture to the same rule: 1 means the mesh flies with its
       long axis along the travel, 0 means the console's upright box. */
    for (size_t i = 0; i < g_efxBullets.size(); i++) {
        const EfxBullet& b = g_efxBullets[i];
        /* (img= only from a brain that names the picture apart: Tiberian Dawn's line is
           matched to its end by gates) */
        printf("EFXDUMP|BULLET|%s|id=%d|cell=%.1f,%.1f|face=%d|alt=%d|invis=%d|flat=%d%s%s\n",
               b.name, b.id, b.wx, b.wz, b.face, b.alt, b.invis,
               efx_bullet_lays_flat(b.name) ? 1 : 0, strcmp(b.img, "?") ? "|img=" : "",
               strcmp(b.img, "?") ? b.img : "");
        if (b.arcTicks > 0)
            printf("SSML|arc|bullet=%d|step=%d/%d|xz=%.4f,%.4f|target=%.4f,%.4f|alt=%d\n",
                   b.id, b.arcStep, b.arcTicks, b.ewx, b.ewz, b.tx, b.tz, b.alt);
        /* a shot from the air is drawn off the engine's point (efx_air_shots): both */
        if (b.wx != b.ewx || b.wz != b.ewz)
            printf("EFXDUMP|AIRSHOT|%s|id=%d|engine=%.2f,%.2f|drawn=%.2f,%.2f|lift=%.3f\n",
                   b.name, b.id, b.ewx, b.ewz, b.wx, b.wz, efx_bullet_lift(b));
    }
    for (size_t i = 0; i < g_efxDying.size(); i++) {
        const EfxDying& d = g_efxDying[i];
        printf("EFXDUMP|DYING|id=%d|cell=%.1f,%.1f|dostage=%d\n",
               d.id, d.wx, d.wz, d.stage);
    }
    for (std::map<std::string, int>::const_iterator it = g_efxSpawns.begin();
         it != g_efxSpawns.end(); ++it)
        printf("EFXSEEN|%s|%d\n", it->first.c_str(), it->second);
    /* Which art each drawn anim name resolved to: a cartridge sequence name,
       "none" (the N64 deliberately draws nothing there), or "proc" (no N64
       counterpart, procedural placeholder). The task's honest-remainders list. */
    for (std::map<std::string, std::string>::const_iterator it = g_efxArtUsed.begin();
         it != g_efxArtUsed.end(); ++it) {
        const EfxArt* art = efx_art(it->first.c_str());
        std::string prov;
        if (art) {
            prov = art->n64src;
        } else {
            /* NO EFX_ART ROW MEANS TWO DIFFERENT THINGS and they used to print the same
               words. The cartridge may have nothing for this anim at all, or the anim may
               BORROW another one's recipe -- and "particles|no N64 counterpart" on one
               line is a contradiction, because something drew those particles.
               g_efxRecipeName holds whichever recipe actually fired, so name it. */
            std::map<std::string, std::string>::const_iterator rn =
                g_efxRecipeName.find(it->first);
            prov = (rn == g_efxRecipeName.end())
                 ? std::string("no N64 counterpart")
                 : std::string("no N64 counterpart, borrows ANIM_") + rn->second;
        }
        printf("EFXART|%s|%s|%s\n", it->first.c_str(), it->second.c_str(), prov.c_str());
    }

    /* ---- the particle pool ---- */
    printf("EFXPART|pool=%s|live=%d|chunks=%d|drawn=%d|spawned=%ld|chunkspawned=%ld|"
           "evicted=%ld|chunkdropped=%ld|maxmove=%.3f|frame=%d\n",
           g_efxPoolLive ? "live" : "no-clock",
           g_efxNPart, g_efxNChunk, g_efxDrawn, g_efxPartSpawned, g_efxChunkSpawned,
           g_efxEvicted, g_efxChunkDropped, g_efxMaxMove, g_efxStepFrame);
    {
        int per[10];
        memset(per, 0, sizeof(per));
        for (int i = 0; i < g_efxNPart; i++)  per[g_efxPart[i].sys]++;
        for (int i = 0; i < g_efxNChunk; i++) per[g_efxChunk[i].sys]++;
        for (int s = 0; s < 10; s++)
            if (per[s])
                printf("EFXPART|sys=%d|%s|live=%d\n", s, EFX_SYS[s].seq, per[s]);
    }
    /* ---- which art the particles wore ---- */
    {
        long de = 0, dc = 0;
        for (int k = 0; k < EFX_NSLOT; k++) { dc += g_efxSlotDrawn[k][0]; de += g_efxSlotDrawn[k][1]; }
        printf("EFXENH|pack=%s|seqs=%zu|on=%d|drawn_enh=%ld|drawn_cart=%ld|extras=%ld\n",
               g_efxHaveEnh ? "loaded" : "absent", g_efxSeqsEnh.size(), g_efxEnhOn ? 1 : 0,
               de, dc, g_efxExtraParts);
        for (int k = 0; k < EFX_NSLOT; k++)
            if (g_efxSlotDrawn[k][0] || g_efxSlotDrawn[k][1])
                printf("EFXDRAWSEQ|slot=%d|%s|enh=%ld|cart=%ld\n", k,
                       k < 10 ? EFX_SYS[k].seq : EFX_ENH_SRCSHEET[k - 10].sheet,
                       g_efxSlotDrawn[k][1], g_efxSlotDrawn[k][0]);
    }
    /* LIT SOFT SMOKE: how many smoke cards went through the lit program this mission */
    printf("EFXSMOKELIT|on=%d|program=%s|drawn=%ld|share=%.3f|sun2=%.3f|ref=%.3f|selfshadow=%.3f\n",
           g_fx.smoke_lit ? 1 : 0, g_smokeLitProg ? "ready" : g_smokeLitTried ? "failed" : "unbuilt",
           g_smokeLitDrawn, g_smokeLitLast[0], g_smokeLitLast[1], g_smokeLitLast[2], g_smokeLitLast[3]);
    if (g_efxEvicted || g_efxChunkDropped)
        printf("EFXCAP|the pool hit its cap: %ld sprites evicted oldest-first, "
               "%ld chunks refused (caps %d/%d)\n",
               g_efxEvicted, g_efxChunkDropped, EFX_MAX_PART, EFX_MAX_CHUNK);
    for (std::map<std::string, long>::const_iterator it = g_efxRecipeParts.begin();
         it != g_efxRecipeParts.end(); ++it) {
        std::map<std::string, long>::const_iterator ct = g_efxRecipeChunks.find(it->first);
        printf("EFXSPAWN|%s|recipe=ANIM_%s|particles=%ld|chunks=%ld\n",
               it->first.c_str(), g_efxRecipeName[it->first].c_str(), it->second,
               ct == g_efxRecipeChunks.end() ? 0L : ct->second);
    }
    for (std::map<std::string, long>::const_iterator it = g_efxRecipeChunks.begin();
         it != g_efxRecipeChunks.end(); ++it)
        if (g_efxRecipeParts.find(it->first) == g_efxRecipeParts.end())
            printf("EFXSPAWN|%s|recipe=ANIM_%s|particles=0|chunks=%ld\n",
                   it->first.c_str(), g_efxRecipeName[it->first].c_str(), it->second);
    /* An empty cartridge recipe and a missing mapping are completely different
       verdicts and must never be confused for one another. */
    for (std::map<std::string, int>::const_iterator it = g_efxEmpty.begin();
         it != g_efxEmpty.end(); ++it)
        printf("EFXEMPTY|%s|empty-by-design|ticks=%d\n", it->first.c_str(), it->second);
    for (std::map<std::string, int>::const_iterator it = g_efxNoRecipe.begin();
         it != g_efxNoRecipe.end(); ++it)
        printf("EFXNOREC|%s|no cartridge counterpart|ticks=%d\n",
               it->first.c_str(), it->second);
    for (std::map<std::string, int>::const_iterator it = g_efxHostDrawn.begin();
         it != g_efxHostDrawn.end(); ++it)
        printf("EFXHOST|%s|drawn by the host as its own picture|ticks=%d\n",
               it->first.c_str(), it->second);
    /* The per-particle listing rides the existing verb rather than a new one, so a
       gate can prove motion and determinism with the script vocabulary that is
       already there. It is verbose on purpose: this is the dump. */
    if (g_efxPoolLive)
        efx_part_dump();
    printf("EFXDUMP-END\n");
}

/* "efxpartdump": one line per live particle. This is the determinism oracle and the
   motion oracle at once -- two runs of one script must produce identical EFXP| text,
   and two dumps a few ticks apart must show the same ids at different positions. It
   fails on the first divergent particle instead of on a changed pixel, which is
   sharper and far cheaper to debug than diffing PNGs.
   The id is the particle's own seed: a pure function of which particle it is, stable
   for its whole life and across runs, unlike its index in a pool that compacts. */
void efx_part_dump(void)
{
    printf("EFXPDUMP-BEGIN live=%d chunks=%d frame=%d\n",
           g_efxNPart, g_efxNChunk, g_efxStepFrame);
    for (int i = 0; i < g_efxNPart + g_efxNChunk; i++) {
        const bool ch = (i >= g_efxNPart);
        const EfxPart& p = ch ? g_efxChunk[i - g_efxNPart] : g_efxPart[i];
        printf("EFXP|%08x|sys=%d|%s|chunk=%d|p=%.4f,%.4f,%.4f|v=%.4f,%.4f,%.4f|"
               "age=%d/%d|hw=%.4f|rgba=%d,%d,%d,%d\n",
               p.seed, p.sys, EFX_SYS[p.sys].seq, ch ? 1 : 0,
               p.x, p.y, p.z, p.vx, p.vy, p.vz, p.age, p.life, p.hw,
               p.r, p.g, p.b, p.a);
    }
    printf("EFXPDUMP-END\n");
}

/* "expectpart NAME any|sprite|chunk [N]": at least N particles of that kind must have
   been spawned by that anim's recipe this run. NAME is the DOS art name, the same key
   expectefx already takes. */
bool efx_expect_part(const char* name, const char* kind, int atleast)
{
    std::map<std::string, long>::const_iterator ps = g_efxRecipeParts.find(name);
    std::map<std::string, long>::const_iterator cs = g_efxRecipeChunks.find(name);
    const long np = (ps == g_efxRecipeParts.end())  ? 0 : ps->second;
    const long nc = (cs == g_efxRecipeChunks.end()) ? 0 : cs->second;
    long have = np + nc;
    if (!strcmp(kind, "sprite")) have = np;
    else if (!strcmp(kind, "chunk")) have = nc;
    const bool ok = have >= (long)atleast;
    printf("EXPECTPART|%s|%s|want>=%d|have=%ld|%s\n", name, kind, atleast, have,
           ok ? "PASS" : "FAIL");
    return ok;
}

/* "expectefx NAME [N]": at least N (default 1) spawns of that anim name must have been
   seen this run. Returns false on failure so the caller can bump its fail counter. */
bool efx_expect(const char* name, int atleast)
{
    std::map<std::string, int>::const_iterator it = g_efxSpawns.find(name);
    const int have = (it == g_efxSpawns.end()) ? 0 : it->second;
    const bool ok = have >= atleast;
    printf("EXPECTEFX|%s|want>=%d|have=%d|%s\n", name, atleast, have,
           ok ? "PASS" : "FAIL");
    return ok;
}

/* Undo efx_load_pack AND drop the per-mission bookkeeping.

   Two reasons this cannot be skipped between missions. The obvious one: every
   sequence frame is its own texture name, and efx_load_pack APPENDS to g_efxSeqs,
   so a second load without this would double the list and leak the first set.
   The quiet one: g_efxLivePrev/g_efxLiveNow/g_efxDeathIds are keyed by engine
   object id, and mission two reuses mission one's ids, so a stale set would make
   the spawner think units that just appeared had already died. */
void efx_free(void)
{
    for (size_t i = 0; i < g_efxSeqs.size(); i++)
        for (size_t k = 0; k < g_efxSeqs[i].gl.size(); k++)
            if (g_efxSeqs[i].gl[k])
                glDeleteTextures(1, &g_efxSeqs[i].gl[k]);
    g_efxSeqs.clear();
    g_efxHaveArt = false;
    for (size_t i = 0; i < g_efxSeqsEnh.size(); i++)
        for (size_t k = 0; k < g_efxSeqsEnh[i].gl.size(); k++)
            if (g_efxSeqsEnh[i].gl[k])
                glDeleteTextures(1, &g_efxSeqsEnh[i].gl[k]);
    g_efxSeqsEnh.clear();
    g_efxHaveEnh = false;
    g_efxAnnounced = false;

    g_efxAnims.clear();
    g_efxBullets.clear();
    g_efxDying.clear();
    g_efxSpawns.clear();
    g_efxLivePrev.clear();
    g_efxLiveNow.clear();
    g_efxDeathIds.clear();
    g_efxUnknown.clear();
    g_efxArtUsed.clear();
    g_efxDeathsSeen = 0;
    memset(g_efxSlotDrawn, 0, sizeof(g_efxSlotDrawn));
    g_efxExtraParts = 0;
    g_efxCellHidden = 0;
    g_efxDeadFootprint = 0;
    g_efxDeadHouse = 0;

    /* The pool is keyed by engine object id and engine frame, both of which mission
       two reuses from mission one, so it has to go the same way the spawn bookkeeping
       does. g_efxPoolLive stays as it is: the tick hook is a property of the host, not
       of the mission, and clearing it would drop the whole system back to the legacy
       billboards on the second scenario. */
    efx_pool_clear();
}
