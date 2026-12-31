/* eyes_ledger.cpp -- memory ledger, low memory and performance traces.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- memledger.h ---------- */

std::map<std::string, MemLedgerEntry>& memledger_table(void)
{
    static std::map<std::string, MemLedgerEntry> table;
    return table;
}

/* The table as one line, to `to`, with `label` after MEM|ledger (empty is allowed). A
   text value has '|' and '=' replaced, so the line always splits the same way. */
void memledger_print(FILE* to, const char* label)
{
    std::string line = "MEM|ledger|";
    line += label ? label : "";
    char num[64];
    std::map<std::string, MemLedgerEntry>& t = memledger_table();
    for (std::map<std::string, MemLedgerEntry>::iterator it = t.begin(); it != t.end(); ++it) {
        line += "|"; line += it->first; line += "=";
        const MemLedgerEntry& e = it->second;
        if (e.kind == MEMLEDGER_BYTES) {
            snprintf(num, sizeof num, "%.1f", (double)e.value / 1048576.0);
            line += num;
        } else if (e.kind == MEMLEDGER_COUNT) {
            snprintf(num, sizeof num, "%lld", e.value);
            line += num;
        } else {
            for (size_t k = 0; k < e.text.size(); k++)
                line += (e.text[k] == '|' || e.text[k] == '=') ? '/' : e.text[k];
        }
    }
    fprintf(to, "%s\n", line.c_str());
    fflush(to);
}

std::vector<MemReadbackSite>& memledger_readback_sites(void)
{
    static std::vector<MemReadbackSite> sites;
    return sites;
}

void memledger_readback_note(const char* file, int line)
{
    memledger_add("readbacks", 1, MEMLEDGER_COUNT);
    std::vector<MemReadbackSite>& s = memledger_readback_sites();
    const char* base = strrchr(file, '/');
    base = base ? base + 1 : file;
    for (size_t i = 0; i < s.size(); i++)
        if (s[i].line == line && !strcmp(s[i].file, base)) { s[i].n++; return; }
    MemReadbackSite site = { base, line, 1 };
    s.push_back(site);
}

/* "file:line*n,file:line*n" in the order they were first asked, for the ledger line */
std::string memledger_readback_where(void)
{
    std::string out;
    char one[128];
    const std::vector<MemReadbackSite>& s = memledger_readback_sites();
    for (size_t i = 0; i < s.size(); i++) {
        snprintf(one, sizeof one, "%s%s:%d*%lld", i ? "," : "", s[i].file, s[i].line, s[i].n);
        out += one;
    }
    return out;
}

std::vector<MemFailSite>& memfail_sites(void)
{
    static std::vector<MemFailSite> sites;
    return sites;
}

bool memfail_armed(void)
{
    static int armed = -1;
    if (armed >= 0) return armed != 0;
    armed = 0;
    const char* spec = getenv("OPENCNC3D_MEM_FAIL");
    if (!spec || !*spec) return false;
    std::string all = spec;
    size_t from = 0;
    while (from <= all.size()) {
        size_t comma = all.find(',', from);
        if (comma == std::string::npos) comma = all.size();
        std::string one = all.substr(from, comma - from);
        from = comma + 1;
        if (one.empty()) continue;
        MemFailSite s;
        const size_t colon = one.find(':');
        s.name = one.substr(0, colon);
        s.at = colon == std::string::npos ? 1 : atoll(one.c_str() + colon + 1);
        if (s.at < 1) s.at = 1;
        s.seen = 0;
        memfail_sites().push_back(s);
        printf("MEM|fail-armed|site=%s|call=%lld\n", s.name.c_str(), s.at);
    }
    fflush(stdout);
    armed = memfail_sites().empty() ? 0 : 1;
    return armed != 0;
}

/* Call where a named allocation is about to be made. Throws std::bad_alloc on the armed
   call of an armed site; otherwise returns. */
void memfail_point(const char* site)
{
    if (!memfail_armed()) return;
    std::vector<MemFailSite>& s = memfail_sites();
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i].name != site) continue;
        if (++s[i].seen != s[i].at) return;
        printf("MEM|fail-injected|site=%s|call=%lld\n", site, s[i].at);
        fflush(stdout);
        throw std::bad_alloc();
    }
}

/* TEXHASH|<name>|gl|levels=L|w=W|h=H|ifmt=0xF|bytes=N|fnv=H, every level read back as
   RGBA (16-bit RGBA for a 16-bit texture), or |none for no texture. The caller's 2D
   binding and the pack state are handed back. The read goes around the readback count
   (the parenthesised name skips gl_state_cache.h's macro). */
void texhash_gl(const char* name, GLuint tex)
{
    if (!texhash_on()) return;
    if (!tex || !glIsTexture(tex)) { printf("TEXHASH|%s|gl|none\n", name); fflush(stdout); return; }
    GLint was = 0, align = 4, rowLen = 0, skipRows = 0, skipPix = 0;
    (glGetIntegerv)(GL_TEXTURE_BINDING_2D, &was);
    (glGetIntegerv)(GL_PACK_ALIGNMENT, &align);
    (glGetIntegerv)(GL_PACK_ROW_LENGTH, &rowLen);
    (glGetIntegerv)(GL_PACK_SKIP_ROWS, &skipRows);
    (glGetIntegerv)(GL_PACK_SKIP_PIXELS, &skipPix);
    (glBindTexture)(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    glPixelStorei(GL_PACK_SKIP_ROWS, 0);
    glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
    GLint w0 = 0, h0 = 0, ifmt = 0;
    (glGetTexLevelParameteriv)(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w0);
    (glGetTexLevelParameteriv)(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h0);
    (glGetTexLevelParameteriv)(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &ifmt);
    const bool wide = ifmt == GL_RGBA16 || ifmt == GL_RGB16 || ifmt == 0x822C /* RG16 */;
    unsigned long long h = 1469598103934665603ULL;
    size_t total = 0;
    int levels = 0;
    std::vector<unsigned char> px;
    for (int level = 0; level < 16; level++) {
        GLint w = 0, hh = 0;
        (glGetTexLevelParameteriv)(GL_TEXTURE_2D, level, GL_TEXTURE_WIDTH, &w);
        (glGetTexLevelParameteriv)(GL_TEXTURE_2D, level, GL_TEXTURE_HEIGHT, &hh);
        if (w <= 0 || hh <= 0) break;
        const size_t n = (size_t)w * hh * (wide ? 8 : 4);
        px.assign(n, 0);
        (glGetTexImage)(GL_TEXTURE_2D, level, GL_RGBA, wide ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE, &px[0]);
        h = texhash_fnv(&px[0], n, h);
        total += n;
        levels++;
    }
    std::vector<unsigned char>().swap(px);
    glPixelStorei(GL_PACK_ALIGNMENT, align);
    glPixelStorei(GL_PACK_ROW_LENGTH, rowLen);
    glPixelStorei(GL_PACK_SKIP_ROWS, skipRows);
    glPixelStorei(GL_PACK_SKIP_PIXELS, skipPix);
    (glBindTexture)(GL_TEXTURE_2D, (GLuint)was);
    printf("TEXHASH|%s|gl|levels=%d|w=%d|h=%d|ifmt=0x%x|bytes=%zu|fnv=%016llx\n",
           name, levels, w0, h0, (unsigned)ifmt, total, h);
    fflush(stdout);
}

/* ---------- gl_state_cache.h ---------- */

unsigned long g_glsQueries = 0;
const char*   g_glsQueryAfter = "frame start";
GlsQuerySite  g_glsQuerySite[160];
int           g_glsQuerySiteN = 0;
unsigned g_glsMatEpoch = 1;
unsigned g_glsClipEpoch = 0;
float    g_glsClip[16];
bool  g_glsMatModeKnown = false;
GLint g_glsMatMode = GL_MODELVIEW;
GLint g_glsMatDepthLimit[2] = { 0, 0 };
unsigned long g_glsMatReused = 0;
GlsCap g_glsCull = { false, false }, g_glsOffset = { false, false };
GlsCap g_glsBlend={false,false}, g_glsDepth={false,false}, g_glsAlpha={false,false};
GlsTextureUnit g_glsTexture[32];
GlsCap g_glsVertex={false,false},g_glsColor={false,false},g_glsNormal={false,false},g_glsTexArray[32];
bool g_glsClientKnown=false;
GLenum g_glsClient=GL_TEXTURE0;
bool g_glsHasMultitex=false;
bool g_glsActiveKnown=false;
GLenum g_glsActive=GL_TEXTURE0;
GLint g_glsActiveLimit=0,g_glsImageLimit=0,g_glsClientLimit=0,g_glsFixedLimit=0;
SDL_GLContext g_glsLimitsContext=NULL;
unsigned long g_glsVerifyChecked = 0, g_glsVerifyMismatches = 0;
unsigned long g_glsVerifySkips = 0;
GlsShadow g_glsShadow;
unsigned  g_glsTexGenAll = 1;
GlsKnown  g_glsFramebuffer, g_glsElement;

GlsOtherCap g_glsOtherCaps[] = {
    { GL_SCISSOR_TEST,   GL_ENABLE_BIT | GL_SCISSOR_BIT,        { false, false } },
    { GL_STENCIL_TEST,   GL_ENABLE_BIT | GL_STENCIL_BUFFER_BIT, { false, false } },
    { GL_LIGHTING,       GL_ENABLE_BIT | GL_LIGHTING_BIT,       { false, false } },
    { GL_COLOR_MATERIAL, GL_ENABLE_BIT | GL_LIGHTING_BIT,       { false, false } },
    { GL_FOG,            GL_ENABLE_BIT | GL_FOG_BIT,            { false, false } },
    { GL_NORMALIZE,      GL_ENABLE_BIT | GL_TRANSFORM_BIT,      { false, false } },
    { GL_DITHER,         GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT,   { false, false } },
    { GL_LINE_SMOOTH,    GL_ENABLE_BIT | GL_LINE_BIT,           { false, false } },
    { GL_POLYGON_SMOOTH, GL_ENABLE_BIT | GL_POLYGON_BIT,        { false, false } },
};

GlsEnvScalar g_glsEnv[32][17];
SDL_GLContext g_glsEnvContext=NULL;
bool g_glsEnvSupported=false;
GLuint   g_glsWatchTex = 0;
unsigned g_glsWatchGen = 1;
GLint g_glsServerStackLimit=0,g_glsClientStackLimit=0;
GlsPolygonState g_glsPolygon;
bool g_glsServerSnapValid[GLS_SERVER_SNAPS];
bool   g_glsArrayKnown = false;
GLuint g_glsArray = 0;
int g_glsAuxDepth = 0;
bool     g_glsProgramKnown = false;
GLuint   g_glsProgram = 0;
unsigned g_glsProgramEpoch = 1;
unsigned long g_glsProgramBindsSkipped = 0, g_glsProgramQueriesSkipped = 0, g_glsProgramMismatches = 0;
GlsUniformValue g_glsUniforms[GLS_UNIFORM_SLOTS];
unsigned g_glsUniformStamp = 1;
unsigned g_glsUniformEpoch = 0;
unsigned g_glsUniformArrayFull = 0, g_glsUniformArrayRange = 0;
SDL_GLContext g_glsMatAnswerContext = NULL;
bool g_glsKeep = false;
bool g_glsFrameClean = false;
unsigned long g_glsFramesKept = 0, g_glsFramesForgot = 0;
unsigned long g_glsVerifyForeign = 0;
const char* g_glsVerifyWhere = "frame start (kept)";

/* ---------- gpu_profile.h ---------- */

GpuProfileFrame g_gpFrames[8];
void (APIENTRY *gp_gen)(GLsizei,GLuint*)=NULL;
void (APIENTRY *gp_delete)(GLsizei,const GLuint*)=NULL;
void (APIENTRY *gp_counter)(GLuint,GLenum)=NULL;
void (APIENTRY *gp_available)(GLuint,GLenum,GLint*)=NULL;
void (APIENTRY *gp_result)(GLuint,GLenum,unsigned long long*)=NULL;
int g_gpOn=-1,g_gpCurrent=-1;
bool g_gpDropFrame=false;
unsigned g_gpFrame=0,g_gpSamples=0,g_gpSkipped=0;

void gpu_prof_collect(bool flush) {
    if(g_gpOn!=1)return;
    for(auto& f:g_gpFrames) {
        if(!f.pending||(!flush&&g_gpFrame-f.frame<3))continue;
        bool ready=true;
        for(int i=0;i<f.n;i++){GLint value=0;gp_available(f.query[i],GL_QUERY_RESULT_AVAILABLE,&value);if(!value){ready=false;break;}}
        if(!ready)continue;
        unsigned long long prev=0;
        for(int i=0;i<f.n;i++) {
            unsigned long long value=0;gp_result(f.query[i],GL_QUERY_RESULT,&value);
            if(i&&value>=prev)g_gpSum[f.names[i]]+=(double)(value-prev)*1.0e-6;
            prev=value;
        }
        f.pending=false;g_gpSamples++;
    }
    if(flush||g_gpSamples>=120)gpu_prof_report();
}

void gpu_prof_mark(const char* name) {
    if(g_gpOn<0) {
        g_gpOn=0;const char* opt=getenv("OPENCNC3D_GPUPROF");if(!opt||!strcmp(opt,"0"))return;
        const char* ext=(const char*)glGetString(GL_EXTENSIONS);
        const char* version=(const char*)glGetString(GL_VERSION);int major=0,minor=0;
        if(version)sscanf(version,"%d.%d",&major,&minor);
        if((!ext||!strstr(ext,"GL_ARB_timer_query"))&&(major<3||(major==3&&minor<3))) {
            printf("GPUPROF|unavailable|ARB_timer_query not supported\n");return;
        }
        gp_gen=(decltype(gp_gen))SDL_GL_GetProcAddress("glGenQueries");
        gp_delete=(decltype(gp_delete))SDL_GL_GetProcAddress("glDeleteQueries");
        gp_counter=(decltype(gp_counter))SDL_GL_GetProcAddress("glQueryCounter");
        gp_available=(decltype(gp_available))SDL_GL_GetProcAddress("glGetQueryObjectiv");
        gp_result=(decltype(gp_result))SDL_GL_GetProcAddress("glGetQueryObjectui64v");
        if(!gp_gen||!gp_delete||!gp_counter||!gp_available||!gp_result){printf("GPUPROF|unavailable|entry point\n");return;}
        g_gpOn=1;printf("GPUPROF|timestamp|ring=8|blocking=0\n");
    }
    if(!g_gpOn||g_gpDropFrame)return;
    if(g_gpCurrent<0) {
        gpu_prof_collect();
        for(int i=0;i<8;i++)if(!g_gpFrames[i].pending){g_gpCurrent=i;break;}
        if(g_gpCurrent<0){g_gpDropFrame=true;return;}
        auto& f=g_gpFrames[g_gpCurrent];f.n=0;f.frame=g_gpFrame;
        if(!f.query[0])gp_gen(64,f.query);
    }
    auto& f=g_gpFrames[g_gpCurrent];
    if(f.n>=64)return;
    f.names[f.n]=name;gp_counter(f.query[f.n++],GL_TIMESTAMP);
}

/* ---------- lowmem.h ---------- */

unsigned long long lowmem_sat_add(unsigned long long a, unsigned long long b)
{
    return a > LOWMEM_UNLIMITED - b ? LOWMEM_UNLIMITED : a + b;
}

/* bytes x num / den, rounded up, saturating */
unsigned long long lowmem_scaled(unsigned long long bytes, unsigned long long num, unsigned long long den)
{
    if (bytes > LOWMEM_UNLIMITED / num) return LOWMEM_UNLIMITED;
    return (bytes * num + den - 1) / den;
}

/* what the work is charged against the room: each kind times its measured factor */
unsigned long long lowmem_charge_of(const LowmemNeed& n)
{
    unsigned long long c = lowmem_scaled(n.texture, 105, 100);
    c = lowmem_sat_add(c, lowmem_scaled(n.target, 102, 100));
    c = lowmem_sat_add(c, lowmem_scaled(n.buffer, 21, 10));
    return lowmem_sat_add(c, n.heap);
}

LowmemState& lowmem_state(void)
{
    static LowmemState s;
    static bool init = false;
    if (!init) {
        init = true;
        s.testRead = 0; s.testOn = false; s.testRoom = 0; s.testGrowth = 0; s.charged = 0; s.refusals = 0;
        s.have = false; s.readFrame = 0; s.readAt = 0; s.chargedAtRead = 0;
        memset(&s.r, 0, sizeof s.r);
        s.r.source = "unknown";
        s.probeUs = s.diskUs = s.initUs = -1.0;
    }
    return s;
}

bool lowmem_test_on(void)
{
    LowmemState& s = lowmem_state();
    if (!s.testRead) {
        s.testRead = 1;
        const char* v = getenv("OPENCNC3D_TEST_COMMIT_ROOM_MB");
        if (v && *v) {
            char* end = NULL;
            const unsigned long long mb = strtoull(v, &end, 10);
            if (end && *end == 0 && mb <= (LOWMEM_UNLIMITED >> 21)) {
                s.testOn = true;
                s.testRoom = mb << 20;
            } else {
                fprintf(stderr, "LOWMEM|test-switch-ignored|OPENCNC3D_TEST_COMMIT_ROOM_MB=%s"
                                " (want a whole number of MB)\n", v);
            }
        }
        const char* g = getenv("OPENCNC3D_TEST_PAGEFILE_GROWTH_MB");
        if (g && *g) {
            char* end = NULL;
            const unsigned long long mb = strtoull(g, &end, 10);
            if (s.testOn && end && *end == 0 && mb <= (LOWMEM_UNLIMITED >> 21)) {
                s.testGrowth = mb << 20;
            } else {
                fprintf(stderr, "LOWMEM|test-switch-ignored|OPENCNC3D_TEST_PAGEFILE_GROWTH_MB=%s"
                                " (want a whole number of MB, beside OPENCNC3D_TEST_COMMIT_ROOM_MB)\n", g);
            }
        }
    }
    return s.testOn;
}

/* Under the test switches: what is left of the free commit and of the page file's growth
   once the admitted bytes have taken the free commit first and then the growth. */
void lowmem_test_left(unsigned long long* commitFree, unsigned long long* growable)
{
    const LowmemState& s = lowmem_state();
    const unsigned long long over = s.charged > s.testRoom ? s.charged - s.testRoom : 0;
    *commitFree = s.testRoom > s.charged ? s.testRoom - s.charged : 0;
    *growable = s.testGrowth > over ? s.testGrowth - over : 0;
}

/* whether anything is ever refused: always on Windows, elsewhere only under the switch */
bool lowmem_limited(void)
{
#ifdef _WIN32
    return true;
#else
    return lowmem_test_on();
#endif
}

#ifdef _WIN32
/* THE PAGE FILE, read once. NtQuerySystemInformation's page-file class with sizes
   (SystemPageFileInformationEx, 144) gives each page file's current size and its maximum
   in pages; the plain class (18) gives only the size, and then the growth is unknown and
   counted as 0. Laid out as the system returns it on x64. */
struct LowmemPagefileEx {
    ULONG NextEntryOffset, TotalSize, TotalInUse, PeakUsage;
    USHORT NameLength, NameMaximumLength;
    PWSTR NameBuffer;
    ULONG MinimumSize, MaximumSize;
};
struct LowmemPagefile {
    bool tried, known;
    int files;
    unsigned long long size0, max, limit0;   /* bytes; limit0 = the commit limit when read */
    int volumes;
    wchar_t root[4][4];                      /* "C:\" of each volume holding a page file */
    unsigned long long diskRoom;             /* free space minus 2 GB, over those volumes */
    unsigned long long diskFree;             /* their free space */
    bool diskKnown;
    ULONGLONG diskAt;
};
static LowmemPagefile& lowmem_pagefile(void)
{
    static LowmemPagefile p;
    static bool init = false;
    if (!init) { init = true; memset(&p, 0, sizeof p); }
    return p;
}
static double lowmem_us_since(LARGE_INTEGER t0)
{
    LARGE_INTEGER t1, f;
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    return f.QuadPart ? (double)(t1.QuadPart - t0.QuadPart) * 1e6 / (double)f.QuadPart : -1.0;
}
static void lowmem_pagefile_read(unsigned long long commitLimit)
{
    LowmemPagefile& p = lowmem_pagefile();
    if (p.tried) return;
    p.tried = true;
    LARGE_INTEGER t0;
    QueryPerformanceCounter(&t0);
    p.limit0 = commitLimit;
    typedef LONG (WINAPI *Nqsi)(ULONG, PVOID, ULONG, PULONG);
    const HMODULE nt = GetModuleHandleA("ntdll.dll");
    const Nqsi query = nt ? (Nqsi)(void*)GetProcAddress(nt, "NtQuerySystemInformation") : NULL;
    SYSTEM_INFO si;
    memset(&si, 0, sizeof si);
    GetSystemInfo(&si);
    const unsigned long long page = si.dwPageSize ? si.dwPageSize : 4096;
    static unsigned long long buf[1024];                   /* 8 KB, 8-byte aligned */
    memset(buf, 0, sizeof buf);
    ULONG got = 0;
    bool read = false, ex = false;
    if (query) {
        if (query(144, buf, sizeof buf, &got) == 0) read = ex = true;
        else if (query(18, buf, sizeof buf, &got) == 0) read = true;
    }
    if (!read) { lowmem_state().initUs = lowmem_us_since(t0); return; }
    const unsigned char* at = (const unsigned char*)buf;
    const unsigned char* end = at + sizeof buf;
    for (int guard = 0; guard < 16 && at + sizeof(LowmemPagefileEx) <= end; guard++) {
        const LowmemPagefileEx* e = (const LowmemPagefileEx*)at;
        if (!e->TotalSize && !e->NextEntryOffset && !guard) break;   /* no page file at all */
        p.files++;
        p.size0 += (unsigned long long)e->TotalSize * page;
        if (ex) p.max += (unsigned long long)e->MaximumSize * page;
        /* the volume: the first "X:" in a name such as \??\C:\pagefile.sys */
        const wchar_t* name = e->NameBuffer;
        const size_t len = e->NameLength / sizeof(wchar_t);
        for (size_t k = 0; name && k + 1 < len; k++) {
            const wchar_t c = name[k];
            if (name[k + 1] == L':' && ((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z'))) {
                bool seen = false;
                for (int v = 0; v < p.volumes; v++)
                    if ((p.root[v][0] | 0x20) == (c | 0x20)) seen = true;
                if (!seen && p.volumes < 4) {
                    p.root[p.volumes][0] = c; p.root[p.volumes][1] = L':';
                    p.root[p.volumes][2] = L'\\'; p.root[p.volumes][3] = 0;
                    p.volumes++;
                }
                break;
            }
        }
        if (!e->NextEntryOffset) break;
        at += e->NextEntryOffset;
    }
    p.known = ex && p.files > 0;
    lowmem_state().initUs = lowmem_us_since(t0);
}
/* free space on the page files' volumes, minus 2 GB each; read at most once a second */
static unsigned long long lowmem_disk_room(void)
{
    LowmemPagefile& p = lowmem_pagefile();
    const ULONGLONG now = GetTickCount64();
    if (p.diskKnown && now - p.diskAt < 1000) return p.diskRoom;
    LARGE_INTEGER t0;
    QueryPerformanceCounter(&t0);
    unsigned long long room = 0, freeSum = 0;
    bool any = false;
    for (int v = 0; v < p.volumes; v++) {
        ULARGE_INTEGER avail, total, freeAll;
        if (!GetDiskFreeSpaceExW(p.root[v], &avail, &total, &freeAll)) continue;
        any = true;
        const unsigned long long keep = 2ull << 30;
        freeSum = lowmem_sat_add(freeSum, freeAll.QuadPart);
        if (freeAll.QuadPart > keep) room = lowmem_sat_add(room, freeAll.QuadPart - keep);
    }
    p.diskRoom = any ? room : 0;
    p.diskFree = any ? freeSum : 0;
    p.diskKnown = true;
    p.diskAt = now;
    lowmem_state().diskUs = lowmem_us_since(t0);
    return p.diskRoom;
}
/* what the page files can still grow by, given today's commit limit */
static unsigned long long lowmem_growable(unsigned long long commitLimit)
{
    lowmem_pagefile_read(commitLimit);
    const LowmemPagefile& p = lowmem_pagefile();
    if (!p.known) return 0;
    const long long grown = (long long)commitLimit - (long long)p.limit0;
    const long long sizeNow = (long long)p.size0 + grown;
    const long long left = (long long)p.max - sizeNow;
    if (left <= 0) return 0;
    const unsigned long long disk = lowmem_disk_room();
    return (unsigned long long)left < disk ? (unsigned long long)left : disk;
}
#endif

/* A fresh reading of the room, into the kept one. */
void lowmem_take_reading(void)
{
    LowmemState& s = lowmem_state();
    LowmemReading r;
    memset(&r, 0, sizeof r);
    r.ok = true;
    r.room = r.jobRoom = r.sysRoom = r.physFree = LOWMEM_UNLIMITED;
    r.source = "unlimited";
#ifdef _WIN32
    LARGE_INTEGER t0;
    QueryPerformanceCounter(&t0);
    MEMORYSTATUSEX ms;
    memset(&ms, 0, sizeof ms);
    ms.dwLength = sizeof ms;
    if (!GlobalMemoryStatusEx(&ms)) {
        r.ok = false;
        r.room = r.sysRoom = r.physFree = 0;
        r.source = "unknown";
    } else {
        r.commitFree = (unsigned long long)ms.ullAvailPageFile;
        r.commitLimit = (unsigned long long)ms.ullTotalPageFile;
        r.physFree = (unsigned long long)ms.ullAvailPhys;
        r.growable = lowmem_growable(r.commitLimit);
        r.sysRoom = lowmem_sat_add(r.commitFree, r.growable);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION job;
        memset(&job, 0, sizeof job);
        if (QueryInformationJobObject(NULL, JobObjectExtendedLimitInformation, &job, sizeof job, NULL)) {
            if (job.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_PROCESS_MEMORY)
                r.cap = (unsigned long long)job.ProcessMemoryLimit;
            if ((job.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_JOB_MEMORY)
                && (!r.cap || (unsigned long long)job.JobMemoryLimit < r.cap))
                r.cap = (unsigned long long)job.JobMemoryLimit;
        }
        /* (K32GetProcessMemoryInfo is kernel32's own export, so no psapi.dll is needed) */
        typedef BOOL (WINAPI *ProcMem)(HANDLE, PROCESS_MEMORY_COUNTERS*, DWORD);
        PROCESS_MEMORY_COUNTERS_EX pm;
        memset(&pm, 0, sizeof pm);
        pm.cb = sizeof pm;
        const HMODULE k32 = GetModuleHandleA("kernel32.dll");
        const ProcMem procMem = k32 ? (ProcMem)(void*)GetProcAddress(k32, "K32GetProcessMemoryInfo") : NULL;
        if (procMem && procMem(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof pm)) {
            r.privateUsage = (unsigned long long)pm.PrivateUsage;
            if (r.cap) r.jobRoom = r.privateUsage < r.cap ? r.cap - r.privateUsage : 0;
        }
        r.room = r.jobRoom < r.sysRoom ? r.jobRoom : r.sysRoom;
        r.source = r.jobRoom < r.sysRoom ? "job" : "system";
    }
    s.probeUs = lowmem_us_since(t0);
#endif
    if (lowmem_test_on()) {
        /* the test's free commit and growth replace the machine's; no job cap applies */
        r.ok = true;
        lowmem_test_left(&r.commitFree, &r.growable);
        r.room = r.sysRoom = lowmem_sat_add(r.commitFree, r.growable);
        r.jobRoom = LOWMEM_UNLIMITED;
        r.cap = 0;
        r.physFree = LOWMEM_UNLIMITED;
        r.source = "test";
    }
    s.r = r;
    s.have = true;
    s.readFrame = lowmem_frame_serial();
    s.readAt = SDL_GetPerformanceCounter();
    s.chargedAtRead = s.charged;
}

/* The room now. fresh = read the system again whatever is kept. */
const LowmemReading& lowmem_reading(bool fresh)
{
    LowmemState& s = lowmem_state();
    if (!fresh && s.have && s.readFrame == lowmem_frame_serial() && s.chargedAtRead == s.charged) {
        const Uint64 freq = SDL_GetPerformanceFrequency();
        if (freq && (SDL_GetPerformanceCounter() - s.readAt) * 1000 < 16 * freq) return s.r;
    }
    lowmem_take_reading();
    return s.r;
}

unsigned long long lowmem_room(void) { return lowmem_reading(false).room; }

/* The optional room of a reading: its free commit plus half the page file's growth, never
   more than its job room. Unlimited where the room is. */
unsigned long long lowmem_optional_of(const LowmemReading& r)
{
    if (r.room == LOWMEM_UNLIMITED || !r.ok) return r.room;
    const unsigned long long sys = lowmem_sat_add(r.commitFree, r.growable / 2);
    const unsigned long long room = r.jobRoom < sys ? r.jobRoom : sys;
    return room < r.room ? room : r.room;
}

/* The room for work that can wait (see OPTIONAL WORK SEES HALF THE GROWTH above), for a
   caller that wants the number; an admission test passes optional to lowmem_fits instead. */
unsigned long long lowmem_room_optional(void) { return lowmem_optional_of(lowmem_reading(false)); }

/* The ledger's rooms, from the kept reading or, under the test switches, from what the
   admitted bytes have left (nothing is read here) */
void lowmem_ledger_room(void)
{
    const LowmemState& s = lowmem_state();
    if (!lowmem_limited()) {
        memledger_text("lowmem_room", "unlimited");
        memledger_text("lowmem_room_optional", "unlimited");
    } else if (s.testOn) {
        unsigned long long commitFree = 0, growable = 0;
        lowmem_test_left(&commitFree, &growable);
        memledger_bytes("lowmem_room", (long long)lowmem_sat_add(commitFree, growable));
        memledger_bytes("lowmem_room_optional", (long long)lowmem_sat_add(commitFree, growable / 2));
    } else {
        memledger_bytes("lowmem_room", (long long)s.r.room);
        memledger_bytes("lowmem_room_optional", (long long)lowmem_optional_of(s.r));
    }
}

/* Whether the work fits, kept `reserve` bytes beyond it: required work against the whole
   room, optional work against the optional room. Refusals are counted and the first at
   each site in a mission prints its line. Off Windows without the switch, always yes. */
bool lowmem_fits(const LowmemNeed& n, const char* site,
                        unsigned long long reserve, bool optional)
{
    if (!lowmem_limited()) return true;
    const LowmemReading& r = lowmem_reading(false);
    const unsigned long long room = optional ? lowmem_optional_of(r) : r.room;
    const unsigned long long commit = lowmem_sat_add(lowmem_sat_add(lowmem_charge_of(n), n.transient), reserve);
    const unsigned long long phys = lowmem_sat_add(lowmem_sat_add(n.heap, n.transient), reserve);
    if (r.ok && room >= commit && r.physFree >= phys) return true;
    LowmemState& s = lowmem_state();
    s.refusals++;
    memledger_count("lowmem_refusals", (long long)s.refusals);
    const std::string key = site ? site : "?";
    if (!s.refusedSites.count(key)) {
        s.refusedSites.insert(key);
        char physText[32];
        if (r.physFree == LOWMEM_UNLIMITED) snprintf(physText, sizeof physText, "unlimited");
        else snprintf(physText, sizeof physText, "%llu", r.physFree >> 20);
        fprintf(stderr, "LOWMEM|refused|site=%s|work=%s|need=%llu|room=%llu|phys_need=%llu|phys=%s|source=%s"
                        "|first of this mission at this site\n",
                key.c_str(), optional ? "optional" : "required", (commit + (1ull << 20) - 1) >> 20,
                room >> 20, (phys + (1ull << 20) - 1) >> 20, physText, r.source);
    }
    return false;
}

/* The work was done: its bytes are taken from the room. */
void lowmem_charge(const LowmemNeed& n)
{
    LowmemState& s = lowmem_state();
    s.charged = lowmem_sat_add(s.charged, lowmem_charge_of(n));
    memledger_bytes("lowmem_charged", (long long)s.charged);
    lowmem_ledger_room();
}

/* One allocation of one kind: fits, and charged when it does. */
bool lowmem_admit(unsigned long long bytes, int kind, const char* site,
                         unsigned long long transient)
{
    LowmemNeed n;
    if (kind == LOWMEM_TEXTURE) n.texture = bytes;
    else if (kind == LOWMEM_TARGET) n.target = bytes;
    else if (kind == LOWMEM_BUFFER) n.buffer = bytes;
    else n.heap = bytes;
    n.transient = transient;
    if (!lowmem_fits(n, site)) return false;
    lowmem_charge(n);
    return true;
}

/* At each mission start: the switch's room starts again (the last mission's work went with
   it), the refusal lines may print once more, and MEM|budget says what the room is. */
void lowmem_mission_begin(void)
{
    LowmemState& s = lowmem_state();
    s.charged = 0;
    s.refusals = 0;
    s.refusedSites.clear();
    lowmem_reading(true);
    memledger_bytes("lowmem_charged", 0);
    memledger_count("lowmem_refusals", 0);
    lowmem_ledger_room();
#ifdef _WIN32
    /* a second reading, with the page file and its volume already read, is the cost of one;
       the line gives that reading throughout */
    const double firstUs = s.probeUs;
    lowmem_take_reading();
#endif
    const LowmemReading& r = s.r;
    char room[32], optional[32];
    if (r.room == LOWMEM_UNLIMITED) snprintf(room, sizeof room, "unlimited");
    else snprintf(room, sizeof room, "%llu", r.room >> 20);
    const unsigned long long roomOptional = lowmem_optional_of(r);
    if (roomOptional == LOWMEM_UNLIMITED) snprintf(optional, sizeof optional, "unlimited");
    else snprintf(optional, sizeof optional, "%llu", roomOptional >> 20);
#ifdef _WIN32
    const LowmemPagefile& p = lowmem_pagefile();
    char pfMax[32], disk[32];
    if (p.known) snprintf(pfMax, sizeof pfMax, "%llu", p.max >> 20);
    else snprintf(pfMax, sizeof pfMax, "unknown");
    if (p.diskKnown) snprintf(disk, sizeof disk, "%llu", p.diskFree >> 20);
    else snprintf(disk, sizeof disk, "unknown");
    printf("MEM|budget|room=%s|cap=%llu|growable=%llu|source=%s|room_optional=%s|commit_free=%llu"
           "|commit_limit=%llu|phys_free=%llu|private=%llu|pagefiles=%d|pagefile=%llu|pagefile_max=%s"
           "|disk_free=%s|probe_us=%.1f|first_us=%.1f|disk_us=%.1f|pagefile_us=%.1f\n",
           room, r.cap >> 20, r.growable >> 20, r.source, optional,
           r.commitFree >> 20, r.commitLimit >> 20, r.physFree >> 20, r.privateUsage >> 20,
           p.files, p.size0 >> 20, pfMax, disk, s.probeUs, firstUs, s.diskUs, s.initUs);
#else
    printf("MEM|budget|room=%s|cap=0|growable=%llu|source=%s|room_optional=%s\n",
           room, r.growable >> 20, r.source, optional);
#endif
    fflush(stdout);
}

/* The page-file growth of the last reading, for the FATAL line (reads nothing new). */
unsigned long long lowmem_last_growable(void)
{
    const LowmemState& s = lowmem_state();
    return s.have ? s.r.growable : 0;
}

/* ---------- world_snapshot_buffer.h ---------- */

size_t g_worldSnapshotOffset=0,g_worldSnapshotLength=0;
bool g_worldSnapshotMemory=false;
unsigned long long g_worldSnapshotHits=0,g_worldSnapshotFallbacks=0;
unsigned long long g_worldSnapshotVerified=0,g_worldSnapshotBad=0;

char* world_snapshot_line(char* line,size_t size) {
    if(!g_worldSnapshotMemory)return fgets(line,(int)size,g_capture);
    if(!size || g_worldSnapshotOffset>=g_worldSnapshotLength)return NULL;
    size_t n=0;
    while(n+1<size && g_worldSnapshotOffset<g_worldSnapshotLength) {
        const char c=g_worldSnapshot[g_worldSnapshotOffset++];line[n++]=c;
        if(c=='\n')break;
    }
    line[n]=0;return line;
}

bool world_snapshot_begin() {
    g_worldSnapshotMemory=false;
    const int mode=world_snapshot_buffer_mode();
    if(mode && BrainDumpBuffer) {
        try {
            const char* allow=getenv("OPENCNC3D_WORLD_SNAPSHOT_ALLOC_OK");
            if(allow&&!strcmp(allow,"0"))throw std::bad_alloc();
            if(g_worldSnapshot.empty())g_worldSnapshot.resize(65536);
            int needed=BrainDumpBuffer(g_worldSnapshot.data(),(int)g_worldSnapshot.size(),mode==2?0:1);
            if(needed>(int)g_worldSnapshot.size() && needed<=16*1024*1024) {
                std::vector<char> larger((size_t)needed);g_worldSnapshot.swap(larger);
                needed=BrainDumpBuffer(g_worldSnapshot.data(),(int)g_worldSnapshot.size(),mode==2?0:1);
            }
            if(needed>0 && needed<=(int)g_worldSnapshot.size() && g_worldSnapshot[needed-1]==0) {
                g_worldSnapshotOffset=0;g_worldSnapshotLength=(size_t)needed-1;
                if(mode==2) {
                    const char* shortCheck=getenv("OPENCNC3D_WORLD_SNAPSHOT_VERIFY_SHORT");
                    if(shortCheck && !strcmp(shortCheck,"1")) {
                        char tiny[3]={'a','b','c'};
                        const int required=BrainDumpBuffer(tiny+1,1,1);
                        if(required<=1 || tiny[0]!='a' || tiny[1]!=0 || tiny[2]!='c')g_worldSnapshotBad++;
                    }
                    if(!capture_brain_call(BrainDump))return false;
                    g_worldSnapshotVerified++;bool same=true;size_t at=0;
                    char block[4096];size_t count;
                    /* stdout text mode adds CR on Windows; the parser discards it.
                       Compare the complete logical byte stream, with no field masks. */
                    while((count=fread(block,1,sizeof block,g_capture))!=0)
                        for(size_t i=0;i<count;i++) {
                            if(block[i]=='\r')continue;
                            if(at>=g_worldSnapshotLength || block[i]!=g_worldSnapshot[at])same=false;
                            at++;
                        }
                    if(at!=g_worldSnapshotLength || ferror(g_capture))same=false;
                    if(!same){g_worldSnapshotBad++;fprintf(stderr,"WORLDSNAPSHOT|mismatch\n");}
                    rewind(g_capture);return true; /* Diagnostic renders the reference. */
                }
                g_worldSnapshotMemory=true;g_worldSnapshotHits++;return true;
            }
        } catch(const std::bad_alloc&) {}
        g_worldSnapshotFallbacks++;
    }
    return capture_brain_call(BrainDump)!=NULL;
}

/* ---------- ground_mem.h ---------- */

/* The process's memory as this platform measures it (see above), or -1 for none. */
long long ground_mem_now(void)
{
#if defined(__APPLE__)
    malloc_statistics_t st;
    memset(&st, 0, sizeof st);
    malloc_zone_statistics(NULL, &st);
    return (long long)st.size_in_use;
#elif defined(_WIN32)
    typedef BOOL (WINAPI *ProcMem)(HANDLE, PROCESS_MEMORY_COUNTERS*, DWORD);
    static ProcMem procMem = NULL;
    static bool looked = false;
    if (!looked) {
        looked = true;
        const HMODULE k32 = GetModuleHandleA("kernel32.dll");
        procMem = k32 ? (ProcMem)(void*)GetProcAddress(k32, "K32GetProcessMemoryInfo") : NULL;
    }
    PROCESS_MEMORY_COUNTERS_EX pm;
    memset(&pm, 0, sizeof pm);
    pm.cb = sizeof pm;
    if (!procMem || !procMem(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof pm)) return -1;
    return (long long)pm.PrivateUsage;
#else
    return -1;
#endif
}

std::vector<GroundMemScope*>& ground_mem_scopes(void)
{
    static std::vector<GroundMemScope*> open;
    return open;
}

/* After a large allocation inside a measured build: one reading, every open scope's
   high-water mark raised to it. */
void ground_mem_note(void)
{
    std::vector<GroundMemScope*>& open = ground_mem_scopes();
    if (open.empty()) return;
    const long long now = ground_mem_now();
    if (now < 0) return;
    for (size_t i = 0; i < open.size(); i++)
        if (now - open[i]->start > open[i]->peak) open[i]->peak = now - open[i]->start;
}

/* ---------- render_capture.h ---------- */

/* Script-only fidelity evidence. Capture decoded target values after a normal
   frame; no alternate render and no access from interactive gameplay. */
bool render_capture_target(const char* prefix,const char* name,const FxRT& rt,bool depth) {
    const GLuint texture=depth?rt.depth:rt.tex;
    if(!texture||rt.w<=0||rt.h<=0)return true;
    /* Float readback preserves every RGBA16F value and every depth24 value.
       An 8-bit readback would hide HDR/normal differences below one byte step. */
    const size_t bytes=(size_t)rt.w*(size_t)rt.h*(depth?1:4)*sizeof(float);
    if(bytes>256u*1024u*1024u)return false;
    std::vector<unsigned char> pixels(bytes);
    glBindTexture(GL_TEXTURE_2D,texture);
    glGetTexImage(GL_TEXTURE_2D,0,depth?GL_DEPTH_COMPONENT:GL_RGBA,
                  GL_FLOAT,pixels.data());
    char path[2048];snprintf(path,sizeof path,"%s-%s.bin.gz",prefix,name);
    gzFile f=gzopen(path,"wb1");if(!f)return false;
    const int header[3]={rt.w,rt.h,depth?1:2};
    const bool ok=gzwrite(f,header,sizeof header)==sizeof header && gzwrite(f,pixels.data(),(unsigned)bytes)==(int)bytes;
    return gzclose(f)==Z_OK && ok;
}

bool render_capture(const char* prefix) {
    GLint active=GL_TEXTURE0,bound=0,align=4;glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
    glGetIntegerv(GL_PACK_ALIGNMENT,&align);glPixelStorei(GL_PACK_ALIGNMENT,1);
    bool ok=true;
    ok=render_capture_target(prefix,"scene",g_fxScene,false)&&ok;
    if(g_fxFogReady)ok=render_capture_target(prefix,"fog",g_fxFogMask,false)&&ok;
    ok=render_capture_target(prefix,"resolved",g_fxHudRT?g_fxNativeB:g_fxNativeA,false)&&ok;
    ok=render_capture_target(prefix,"depth",g_fxScene,true)&&ok;
    ok=render_capture_target(prefix,"normals",g_fxGNorm,false)&&ok;
    ok=render_capture_target(prefix,"bake",g_fxBake,false)&&ok;
    ok=render_capture_target(prefix,"specular",g_fxSpec,false)&&ok;
    ok=render_capture_target(prefix,"sun",g_fxShadow,true)&&ok;
    ok=render_capture_target(prefix,"terrain-sun",g_fxTerrainShadow,true)&&ok;
    ok=render_capture_target(prefix,"infantry-sun",g_fxInfShadow,true)&&ok;
    ok=render_capture_target(prefix,"reflection",g_waterReflRT,false)&&ok;
    char metaPath[2048];snprintf(metaPath,sizeof metaPath,"%s-matrices.json",prefix);
    FILE* meta=fopen(metaPath,"w");
    if(meta) {
        fprintf(meta,"{\"terrain_strength\":%.9g,\"sun_span\":%.9g,\"sun_radius\":%.9g",fx_terrain_shadow_strength(),g_fxSunSpan,g_fxSunR);
        const char* keys[]={"inverse_vp","sun_vp","sun_direction"};
        const float* values[]={g_fxInvVP,g_fxSunVP,g_fxSunDir};
        for(int k=0;k<3;k++) {
            fprintf(meta,",\"%s\":[",keys[k]);
            for(int j=0;j<(k==2?3:16);j++)fprintf(meta,"%s%.9g",j?",":"",values[k][j]);
            fprintf(meta,"]");
        }
        /* the soldiers' map and the sun's receiver windows (fx_post.h), so a texel that
           differs between two captures can be checked against every pixel's reach */
        fprintf(meta,",\"inf_sun_vp\":[");
        for(int j=0;j<16;j++)fprintf(meta,"%s%.9g",j?",":"",g_fxInfSunVP[j]);
        fprintf(meta,"],\"inf_radius\":%.9g,\"inf_live\":%d,\"shadow_soft\":%.9g,\"shadow_pen\":%.9g,"
                     "\"shadow_noff\":%.9g,\"recv_floor\":%.9g,\"recv_floor_ok\":%d",
                g_fxInfR,g_fxInfLive,g_fx.shadow_soft,g_fx.shadow_pen,g_fx.shadow_noff,
                g_fxRecvFloor,g_fxRecvFloorOk);
        const char* wkeys[]={"sun_window","inf_window"};
        const FxRecvWin* wins[]={&g_fxRecvSun,&g_fxRecvInf};
        for(int k=0;k<2;k++) {
            const FxRecvWin& w=*wins[k];
            fprintf(meta,",\"%s\":{\"on\":%d,\"pad\":%.12g,\"need\":%.12g,\"hull\":[",wkeys[k],w.on,w.m,w.need);
            for(int j=0;j<w.nh;j++)fprintf(meta,"%s[%.12g,%.12g]",j?",":"",w.hx[j],w.hy[j]);
            fprintf(meta,"]}");
        }
        fprintf(meta,"}\n");fclose(meta);
    } else ok=false;
    glPixelStorei(GL_PACK_ALIGNMENT,align);glBindTexture(GL_TEXTURE_2D,(GLuint)bound);
    glActiveTexture((GLenum)active);printf("RENDERCAPTURE|%s|%s\n",prefix,ok?"ok":"failed");return ok;
}

void physics_capture() {
    uint64_t hash=1469598103934665603ull;
    auto add=[&](const void* p,size_t n){const unsigned char* b=(const unsigned char*)p;for(size_t i=0;i<n;i++){hash^=b[i];hash*=1099511628211ull;}};
    for(const auto& item:g_irBody) {
        const InfRag& b=item.second;add(&item.first,sizeof item.first);
        add(b.p,sizeof b.p);add(b.pp,sizeof b.pp);add(&b.cut,sizeof b.cut);
        add(&b.state,sizeof b.state);add(&b.still,sizeof b.still);add(&b.overBy,sizeof b.overBy);
        add(&b.bloodBorn,sizeof b.bloodBorn);add(&b.bx,sizeof b.bx);add(&b.bz,sizeof b.bz);
    }
    printf("PHYSICSCAPTURE|frame=%d|bodies=%zu|hash=%016llx\n",g_engineFrame,g_irBody.size(),(unsigned long long)hash);
}

/* ---------- building_physics_capture.h ---------- */

/* Script-only raw building-body proof. Hash explicit fields, never padding,
   pointers or vector storage. Normal gameplay neither calls nor allocates here. */
void building_physics_capture() {
    uint64_t hash=1469598103934665603ull;
    uint64_t bodies=0;
    auto add=[&](const void* p,size_t n) {
        const unsigned char* b=(const unsigned char*)p;
        for(size_t i=0;i<n;i++){hash^=b[i];hash*=1099511628211ull;}
    };
    auto flag=[&](bool b){const unsigned char v=b?1:0;add(&v,sizeof v);};
    for(const auto& item:g_ebldBld) {
        const EbldBld& E=item.second;
        add(&item.first,sizeof item.first);add(E.type,strlen(E.type)+1);
        add(&E.model,sizeof E.model);add(&E.stage,sizeof E.stage);
        add(&E.blastTick,sizeof E.blastTick);add(&E.damagedTick,sizeof E.damagedTick);
        flag(E.sinking);flag(E.dropped);
        for(int which=0;which<2;which++) {
            const auto& V=which?E.wreck:E.cut;
            const uint64_t count=(uint64_t)V.size();add(&count,sizeof count);
            for(const auto& B:V) {
                add(B.p,sizeof B.p);add(B.pp,sizeof B.pp);
                add(B.q,sizeof B.q);add(B.pq,sizeof B.pq);
                add(B.v,sizeof B.v);add(B.w,sizeof B.w);
                add(&B.y0,sizeof B.y0);add(&B.still,sizeof B.still);
                add(&B.ghost,sizeof B.ghost);add(&B.tore,sizeof B.tore);
                flag(B.live);flag(B.asleep);flag(B.pinned);
                bodies++;
            }
        }
    }
    printf("BUILDINGPHYSICSCAPTURE|frame=%d|entries=%zu|body_records=%llu|hash=%016llx\n",
           g_engineFrame,g_ebldBld.size(),(unsigned long long)bodies,(unsigned long long)hash);
}

/* ---------- perf_trace.h ---------- */

PerfTraceHooks g_perfTraceHooks;

/* Extra counters use a fixed schema supplied once by the renderer. A sentinel
   UINT64_MAX is emitted blank, distinguishing unavailable from a measured zero. */
void perf_trace_extra(const char* columns,const Uint64* values,size_t n) {
    if(!g_perfTrace.active||!columns||!values||n>48)return;
    if(!g_perfTrace.extraCount) {
        if(strlen(columns)>=sizeof(g_perfTrace.columns))return;
        memcpy(g_perfTrace.columns,columns,strlen(columns)+1);g_perfTrace.extraCount=n;
    }
    if(n!=g_perfTrace.extraCount||strcmp(columns,g_perfTrace.columns))return;
    memcpy(g_perfTrace.current.extra,values,n*sizeof(Uint64));
}

void perf_trace_gpu_collect() {
    if(g_perfTrace.gpuState!=1)return;
    for(auto& q:g_perfTrace.queries) {
        if(!q.pending)continue;
        GLint ready=0;g_perfTrace.available(q.q[1],GL_QUERY_RESULT_AVAILABLE,&ready);
        if(!ready)continue;
        unsigned long long a=0,b=0;
        g_perfTrace.result(q.q[0],GL_QUERY_RESULT,&a);
        g_perfTrace.result(q.q[1],GL_QUERY_RESULT,&b);
        const size_t slot=q.slot;
        if(slot<g_perfTrace.rows.size()&&g_perfTrace.rows[slot].id==q.id&&b>=a) {
            auto& r=g_perfTrace.rows[slot];r.gpuMs=(double)(b-a)*1.0e-6;
            if(g_perfTrace.permanent&&g_perfTraceHooks.gpu)g_perfTraceHooks.gpu(r,g_perfTrace.session);
        }
        q.pending=false;
    }
}

void perf_trace_gpu_init() {
    if(g_perfTrace.gpuState)return;
    g_perfTrace.gpuState=-1;
    const char* ext=(const char*)glGetString(GL_EXTENSIONS);
    const char* ver=(const char*)glGetString(GL_VERSION);int major=0,minor=0;
    if(ver)sscanf(ver,"%d.%d",&major,&minor);
    if((!ext||!strstr(ext,"GL_ARB_timer_query"))&&(major<3||(major==3&&minor<3)))return;
    g_perfTrace.gen=(decltype(g_perfTrace.gen))SDL_GL_GetProcAddress("glGenQueries");
    g_perfTrace.del=(decltype(g_perfTrace.del))SDL_GL_GetProcAddress("glDeleteQueries");
    g_perfTrace.stamp=(decltype(g_perfTrace.stamp))SDL_GL_GetProcAddress("glQueryCounter");
    g_perfTrace.available=(decltype(g_perfTrace.available))SDL_GL_GetProcAddress("glGetQueryObjectiv");
    g_perfTrace.queryInfo=(decltype(g_perfTrace.queryInfo))SDL_GL_GetProcAddress("glGetQueryiv");
    g_perfTrace.result=(decltype(g_perfTrace.result))SDL_GL_GetProcAddress("glGetQueryObjectui64v");
    if(!g_perfTrace.gen||!g_perfTrace.del||!g_perfTrace.stamp||!g_perfTrace.available||!g_perfTrace.queryInfo||!g_perfTrace.result)return;
    GLint bits=0;g_perfTrace.queryInfo(GL_TIMESTAMP,GL_QUERY_COUNTER_BITS,&bits);if(bits<=0)return;
    g_perfTrace.gpuState=1;
}

void perf_trace_begin_session(SDL_Window* win) {
    g_perfTrace.permanent=g_perfTraceHooks.enabled&&g_perfTraceHooks.enabled();
    if(g_perfTrace.permanent) {
        try {g_perfTrace.rows.resize(PERFTRACE_CAPACITY);}catch(...){return;}
        g_perfTrace.session++;g_perfTrace.enabled=true;g_perfTrace.active=false;
        g_perfTrace.count=g_perfTrace.next=0;g_perfTrace.dropped=g_perfTrace.cancelled=0;
        g_perfTrace.freq=SDL_GetPerformanceFrequency();if(!g_perfTrace.origin)g_perfTrace.origin=SDL_GetPerformanceCounter();
        g_perfTrace.display=SDL_GetWindowDisplayIndex(win);g_perfTrace.hz=0;
        SDL_DisplayMode dm={};if(g_perfTrace.display>=0&&SDL_GetCurrentDisplayMode(g_perfTrace.display,&dm)==0)g_perfTrace.hz=dm.refresh_rate;
        perf_trace_gpu_init();
        if(g_perfTraceHooks.beginSession)g_perfTraceHooks.beginSession(win,g_perfTrace.session);
        return;
    }
    if(!g_perfTrace.checked) {
        g_perfTrace.checked=true;
        const char* p=getenv("OPENCNC3D_PERFTRACE");
        if(!p||!*p||strlen(p)>=sizeof(g_perfTrace.rootPath))return;
        memcpy(g_perfTrace.rootPath,p,strlen(p)+1);
    }
    if(!g_perfTrace.rootPath[0])return;
    const size_t rootLen=strlen(g_perfTrace.rootPath);
    const int baseLen=(int)(rootLen>=4&&!strcmp(g_perfTrace.rootPath+rootLen-4,".csv")?rootLen-4:rootLen);
    int outputFd=-1;
    for(unsigned attempt=0;attempt<1000;attempt++) {
        g_perfTrace.session++;
        snprintf(g_perfTrace.path,sizeof(g_perfTrace.path),"%.*s-mission-%03u.csv",baseLen,g_perfTrace.rootPath,g_perfTrace.session);
        outputFd=open(g_perfTrace.path,O_WRONLY|O_CREAT|O_EXCL|O_BINARY,0600);
        if(outputFd>=0)break;
        if(errno!=EEXIST)break;
    }
    if(outputFd<0){fprintf(stderr,"PERFTRACE|unavailable|cannot create unique output\n");return;}
    FILE* output=fdopen(outputFd,"wb");
    if(!output){close(outputFd);fprintf(stderr,"PERFTRACE|unavailable|cannot open output stream\n");return;}
    try { g_perfTrace.rows.resize(PERFTRACE_CAPACITY); } catch(...) {
        fprintf(stderr,"PERFTRACE|unavailable|row allocation failed\n");fclose(output);return;
    }
    g_perfTrace.enabled=true;g_perfTrace.active=false;
    g_perfTrace.count=g_perfTrace.next=0;g_perfTrace.dropped=g_perfTrace.cancelled=0;
    g_perfTrace.freq=SDL_GetPerformanceFrequency();if(!g_perfTrace.origin)g_perfTrace.origin=SDL_GetPerformanceCounter();
    g_perfTrace.display=SDL_GetWindowDisplayIndex(win);g_perfTrace.hz=0;
    SDL_DisplayMode dm={};if(g_perfTrace.display>=0&&SDL_GetCurrentDisplayMode(g_perfTrace.display,&dm)==0)g_perfTrace.hz=dm.refresh_rate;
    perf_trace_gpu_init();
    char cfg[1200];snprintf(cfg,sizeof(cfg),"%s.settings-start.cfg",g_perfTrace.path);fx_save(&g_fx,cfg);
    FILE* f=output;
    SDL_version v={};SDL_GetVersion(&v);
    fprintf(f,"# PERFTRACE schema=1 clock=SDL_GetPerformanceCounter frequency=%llu origin=%llu session=%u capacity=%zu row_bytes=%zu buffer_bytes=%zu gpu=%s\n",
        (unsigned long long)g_perfTrace.freq,(unsigned long long)g_perfTrace.origin,g_perfTrace.session,PERFTRACE_CAPACITY,sizeof(PerfTraceRow),PERFTRACE_CAPACITY*sizeof(PerfTraceRow),g_perfTrace.gpuState==1?"async_timestamp":"unavailable");
    fprintf(f,"# SDL=%u.%u.%u video=%s platform=%s pointer_bits=%zu renderer=%s vendor=%s version=%s\n",
        v.major,v.minor,v.patch,SDL_GetCurrentVideoDriver()?SDL_GetCurrentVideoDriver():"unknown",SDL_GetPlatform(),8*sizeof(void*),
        glGetString(GL_RENDERER)?(const char*)glGetString(GL_RENDERER):"unknown",glGetString(GL_VENDOR)?(const char*)glGetString(GL_VENDOR):"unknown",glGetString(GL_VERSION)?(const char*)glGetString(GL_VERSION):"unknown");
    fprintf(f,"# build=%s swap_requested=%d swap_returned=%d display=%d display_hz=%d\n",OPENCNC3D_BUILD_MARK,g_perfTrace.requested,g_perfTrace.returned,g_perfTrace.display,g_perfTrace.hz);
    fprintf(f,"# scene=%s pack=%s theater=%s map=%dx%d\n",g_scenLabel?g_scenLabel:"unknown",g_pack.scen,g_pack.theater,g_mapW,g_mapH);
    fclose(f);
    fprintf(stderr,"PERFTRACE|on|bounded=%zu|gpu=%s|buffered=1\n",PERFTRACE_CAPACITY,g_perfTrace.gpuState==1?"timestamp":"unavailable");
}

void perf_trace_begin_frame(int ticks) {
    if(!g_perfTrace.enabled)return;
    perf_trace_cancel_frame();  /* a non-presented editor reboot iteration */
    const Uint64 begin=SDL_GetPerformanceCounter();
    perf_trace_gpu_collect();
    g_perfTrace.current=PerfTraceRow();g_perfTrace.current.id=++g_perfTrace.serial;
    g_perfTrace.current.begin=begin;g_perfTrace.current.tickBefore=ticks;
    g_perfTrace.sectionLast=g_perfTrace.current.begin;
    for(auto& n:g_perfTrace.current.extra)n=~(Uint64)0;
    g_perfTrace.active=true;g_perfTrace.currentQuery=-1;
    if(g_perfTrace.permanent&&g_perfTraceHooks.beginFrame)g_perfTraceHooks.beginFrame();
}

void perf_trace_section(const char* name) {
    if(!g_perfTrace.active)return;
    const Uint64 now=SDL_GetPerformanceCounter();
    size_t k=0;while(k<g_perfTrace.sectionCount&&strcmp(g_perfTrace.sections[k],name))k++;
    if(k==g_perfTrace.sectionCount&&k<PERFTRACE_SECTIONS){g_perfTrace.sections[k]=name;g_perfTrace.sectionCount++;}
    if(k==PERFTRACE_SECTIONS&&!g_perfTrace.sectionsFull){
        g_perfTrace.sectionsFull=true;fprintf(stderr,"PERFTRACE|sections_full|%d|dropped=%s\n",PERFTRACE_SECTIONS,name);}
    if(k<PERFTRACE_SECTIONS){g_perfTrace.current.section[k]+=now-g_perfTrace.sectionLast;
        if(g_perfTrace.permanent&&g_perfTraceHooks.section)g_perfTraceHooks.section(name,k);}
    g_perfTrace.sectionLast=now;
}

void perf_trace_draw_begin() {
    if(!g_perfTrace.active)return;
    g_perfTrace.current.draw0=SDL_GetPerformanceCounter();
    g_perfTrace.sectionLast=g_perfTrace.current.draw0;
    if(g_perfTrace.gpuState!=1)return;
    for(int i=0;i<32;i++)if(!g_perfTrace.queries[i].pending){g_perfTrace.currentQuery=i;break;}
    if(g_perfTrace.currentQuery<0)return;
    auto& q=g_perfTrace.queries[g_perfTrace.currentQuery];
    if(!q.q[0])g_perfTrace.gen(2,q.q);
    if(!q.q[0]||!q.q[1]){g_perfTrace.currentQuery=-1;return;}
    q.id=g_perfTrace.current.id;q.slot=g_perfTrace.next;g_perfTrace.stamp(q.q[0],GL_TIMESTAMP);
}

void perf_trace_end_frame(SDL_Window* win,int w,int h,int ticks,bool paused,bool options,bool held,size_t objects) {
    if(!g_perfTrace.active)return;
    auto& r=g_perfTrace.current;
    r.w=w;r.h=h;r.tickAfter=ticks;r.paused=paused;r.options=options;r.held=held;r.objects=(int)objects;
    r.windowFlags=SDL_GetWindowFlags(win);r.display=SDL_GetWindowDisplayIndex(win);
    if(r.display!=g_perfTrace.display||w!=g_perfTrace.lastW||h!=g_perfTrace.lastH||r.windowFlags!=g_perfTrace.lastFlags) {
        g_perfTrace.lastW=w;g_perfTrace.lastH=h;g_perfTrace.lastFlags=r.windowFlags;
        g_perfTrace.display=r.display;g_perfTrace.hz=0;SDL_DisplayMode dm={};
        if(r.display>=0&&SDL_GetCurrentDisplayMode(r.display,&dm)==0)g_perfTrace.hz=dm.refresh_rate;
    }
    r.hz=g_perfTrace.hz;r.requested=g_perfTrace.requested;r.returned=g_perfTrace.returned;
    r.mode=fx_mode_of(&g_fx);r.terrain=terrain_texset_drawn();r.infantry=fx_infset_get();r.trees=g_fx.tree3d;r.tiberium=g_fx.tib3d;r.water=g_fx.water_fx;r.bilinear=g_fx.bilinear;
    r.engineFrame=g_engineFrame;r.simTicks=g_simTicks;r.shroud=g_shroudOn;r.camX=g_camX;r.camZ=g_camZ;r.distance=g_dist;r.zoom=g_zoom;r.alpha=g_tickAlpha;
    r.end=SDL_GetPerformanceCounter();
    g_perfTrace.rows[g_perfTrace.next]=r;g_perfTrace.next=(g_perfTrace.next+1)%PERFTRACE_CAPACITY;
    if(g_perfTrace.count<PERFTRACE_CAPACITY)g_perfTrace.count++;else g_perfTrace.dropped++;
    g_perfTrace.active=false;
    if(g_perfTrace.permanent&&g_perfTraceHooks.frame)g_perfTraceHooks.frame(r,g_perfTrace.session);
}

void perf_trace_end_session() {
    if(!g_perfTrace.enabled)return;
    perf_trace_cancel_frame();
    perf_trace_gpu_collect();
    FILE* f=g_perfTrace.permanent?NULL:fopen(g_perfTrace.path,"ab");
    if(f) {
        setvbuf(f,NULL,_IOFBF,65536);
        fprintf(f,"# rows=%zu total=%llu dropped_oldest=%llu non_presented_iterations=%llu pending_gpu_not_waited=1\n",g_perfTrace.count,(unsigned long long)(g_perfTrace.count+g_perfTrace.dropped),(unsigned long long)g_perfTrace.dropped,(unsigned long long)g_perfTrace.cancelled);
        fprintf(f,"frame,begin_ticks,end_ticks,start_ms,total_ms,events_ms,camera_ms,tick_ms,advance_ms,refresh_ms,prep_ms,draw_submit_ms,overlay_ms,swap_ms,post_swap_ms,gpu_span_ms,tick_before,tick_after,paused,options,held,objects,width,height,swap_requested,swap_returned,display,display_hz,window_flags,mode,terrain,infantry,trees,tiberium,water,bilinear,engine_frame,sim_ticks,shroud,cam_x,cam_z,distance,zoom,tick_alpha");
        if(g_perfTrace.extraCount)fprintf(f,",%s",g_perfTrace.columns);
        for(size_t i=0;i<g_perfTrace.sectionCount;i++)fprintf(f,",\"cpu:%s\"",g_perfTrace.sections[i]);
        fprintf(f,"\n");
        const size_t first=g_perfTrace.count==PERFTRACE_CAPACITY?g_perfTrace.next:0;
        for(size_t k=0;k<g_perfTrace.count;k++) {
            const auto& r=g_perfTrace.rows[(first+k)%PERFTRACE_CAPACITY];
            fprintf(f,"%llu,%llu,%llu,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,",
                (unsigned long long)r.id,(unsigned long long)r.begin,(unsigned long long)r.end,perf_trace_ms(g_perfTrace.origin,r.begin),perf_trace_ms(r.begin,r.end),
                perf_trace_ms(r.begin,r.events),perf_trace_ms(r.events,r.tick0),perf_trace_ms(r.tick0,r.tick1),perf_trace_ms(0,r.sim),perf_trace_ms(0,r.refresh),
                perf_trace_ms(r.tick1,r.draw0),perf_trace_ms(r.draw0,r.draw1),perf_trace_ms(r.draw1,r.overlay1),perf_trace_ms(r.overlay1,r.swap1),perf_trace_ms(r.swap1,r.end));
            if(r.gpuMs>=0.0)fprintf(f,"%.6f",r.gpuMs);
            fprintf(f,",%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%u,%d,%d,%d,%d,%d,%d,%d",
                r.tickBefore,r.tickAfter,r.paused,r.options,r.held,r.objects,r.w,r.h,r.requested,r.returned,r.display,r.hz,(unsigned)r.windowFlags,
                r.mode,r.terrain,r.infantry,r.trees,r.tiberium,r.water,r.bilinear);
            fprintf(f,",%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f",r.engineFrame,r.simTicks,r.shroud,(double)r.camX,(double)r.camZ,(double)r.distance,(double)r.zoom,(double)r.alpha);
            for(size_t i=0;i<g_perfTrace.extraCount;i++){fprintf(f,",");if(r.extra[i]!=~(Uint64)0)fprintf(f,"%llu",(unsigned long long)r.extra[i]);}
            for(size_t i=0;i<g_perfTrace.sectionCount;i++)fprintf(f,",%.6f",perf_trace_ms(0,r.section[i]));
            fprintf(f,"\n");
        }
        fclose(f);
    } else if(!g_perfTrace.permanent)fprintf(stderr,"PERFTRACE|failed|cannot append frame rows\n");
    if(!g_perfTrace.permanent){char cfg[1200];snprintf(cfg,sizeof(cfg),"%s.settings-end.cfg",g_perfTrace.path);fx_save(&g_fx,cfg);}
    else if(g_perfTraceHooks.endSession)g_perfTraceHooks.endSession(g_perfTrace.session);
    if(g_perfTrace.gpuState==1)for(auto& q:g_perfTrace.queries){if(q.q[0])g_perfTrace.del(2,q.q);q=PerfTraceQuery();}
    g_perfTrace.currentQuery=-1;g_perfTrace.active=false;g_perfTrace.enabled=false;g_perfTrace.gpuState=0;
    std::vector<PerfTraceRow>().swap(g_perfTrace.rows);
    if(!g_perfTrace.permanent)fprintf(stderr,"PERFTRACE|end|rows=%zu|dropped=%llu|blocking_gpu_waits=0\n",g_perfTrace.count,(unsigned long long)g_perfTrace.dropped);
}

/* ---------- startup_trace.h ---------- */

StartupTraceState g_startupTrace;

void startup_trace_emit(const char* event, Uint64 counter, size_t objects,
                               int engineFrame, int simTicks,
                               int width, int height, Uint32 flags)
{
    StartupTraceState& state = g_startupTrace;
    if (!state.output) return;
    fprintf(state.output, "1,%s,%u,%llu,%llu,%llu,%llu,%llu,%u,%llu,%llu,%llu,%llu,%llu,%llu,%zu,%d,%d,%d,%d,%u,%d,%s\n",
            event, state.mission, (unsigned long long)counter,
            (unsigned long long)state.frequency, (unsigned long long)state.bootBegin,
            (unsigned long long)state.bootEnd, (unsigned long long)state.prepareTicks,
            state.prepareCalls, (unsigned long long)state.frameBegin,
            (unsigned long long)state.drawBegin, (unsigned long long)state.swapBegin,
            (unsigned long long)state.swapEnd, (unsigned long long)state.completed,
            (unsigned long long)state.retirementTicks, objects, engineFrame, simTicks,
            width, height, (unsigned)flags, state.retireGpu ? 1 : 0, state.scene);
    fflush(state.output);
}

void startup_trace_begin(const char* scene)
{
    StartupTraceState& state = g_startupTrace;
    if (!state.checked) {
        state.checked = true;
        const char* path = getenv("OPENCNC3D_STARTUP_TRACE");
        if (!path || !*path) return;
        const int descriptor = open(path, O_WRONLY | O_CREAT | O_EXCL | O_BINARY, 0600);
        if (descriptor < 0) {
            fprintf(stderr, "STARTUPTRACE|unavailable|cannot create fresh trace\n");
            return;
        }
        state.output = fdopen(descriptor, "wb");
        if (!state.output) {
            close(descriptor);
            fprintf(stderr, "STARTUPTRACE|unavailable|cannot open trace stream\n");
            return;
        }
        state.frequency = SDL_GetPerformanceFrequency();
        const char* retire = getenv("OPENCNC3D_STARTUP_GPU_RETIRE");
        state.retireGpu = retire && !strcmp(retire, "1");
        fprintf(state.output, "schema,event,mission,counter,frequency,boot_begin,boot_end,prepare_ticks,prepare_calls,frame_begin,draw_begin,swap_begin,swap_end,completed,gpu_retire_ticks,objects,engine_frame,sim_ticks,width,height,window_flags,gpu_retire_enabled,scene\n");
    }
    if (!state.output) return;
    if (state.active && !state.ready) startup_trace_emit("abandoned", SDL_GetPerformanceCounter());
    state.active = true;
    state.ready = false;
    state.mission++;
    state.prepareCalls = 0;
    state.prepareTicks = 0;
    state.bootEnd = state.frameBegin = state.drawBegin = 0;
    state.swapBegin = state.swapEnd = state.completed = state.retirementTicks = 0;
    size_t length = 0;
    while (scene && scene[length] && length + 1 < sizeof state.scene) {
        const char value = scene[length];
        state.scene[length] = (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z')
            || (value >= '0' && value <= '9') || value == '_' || value == '-' || value == '.' ? value : '_';
        length++;
    }
    state.scene[length] = 0;
    state.bootBegin = SDL_GetPerformanceCounter();
    startup_trace_emit("boot_begin", state.bootBegin);
}

void startup_trace_prepare_loading(bool deferRequired)
{
    const bool measured = g_startupTrace.active && !g_startupTrace.ready;
    const Uint64 started = measured ? SDL_GetPerformanceCounter() : 0;
    ebld_prepare_loading(2000.0, deferRequired);
    if (measured) {
        g_startupTrace.prepareTicks += SDL_GetPerformanceCounter() - started;
        g_startupTrace.prepareCalls++;
        startup_trace_emit("prepare_end", SDL_GetPerformanceCounter());
    }
}

void startup_trace_prepare_required(int width, int height)
{
    const bool measured = g_startupTrace.active && !g_startupTrace.ready;
    const Uint64 started = measured ? SDL_GetPerformanceCounter() : 0;
    ebld_prepare_required_loading();
    ambience_prepare_loading(width, height);
    water_soft_prepare_loading(g_editOn);
    if (measured) {
        g_startupTrace.prepareTicks += SDL_GetPerformanceCounter() - started;
        g_startupTrace.prepareCalls++;
        startup_trace_emit("prepare_end", SDL_GetPerformanceCounter());
    }
}

void startup_trace_frame_completed(SDL_Window* window, size_t objects, int engineFrame,
                                          int simTicks, int width, int height)
{
    StartupTraceState& state = g_startupTrace;
    if (!state.active || state.ready) return;
    state.completed = SDL_GetPerformanceCounter();
    Uint64 readyCounter = state.completed;
    if (objects && state.retireGpu) {
        glFinish();
        readyCounter = SDL_GetPerformanceCounter();
        state.retirementTicks = readyCounter - state.completed;
    }
    startup_trace_emit(objects ? "ready" : "empty_frame", readyCounter, objects, engineFrame,
                       simTicks, width, height, SDL_GetWindowFlags(window));
    state.ready = objects != 0;
}

/* ---------- destruction_trace.h ---------- */

void destruction_trace_gather() {
    if(!perf_trace_frame_active()) return;
    Uint64 value[42] = {};
    for(const auto& item : g_ebldBld) {
        const EbldBld& E = item.second;
        if(E.stage==EB_HELD || E.stage==EB_DAMAGED) value[0]++;
        if(E.stage==EB_WRECKED) value[1]++;
        for(int which=0;which<2;which++) {
            const auto& bodies = which ? E.wreck : E.cut;
            for(const auto& B : bodies) {
                if(!B.live) continue;
                value[2]++;
                if(B.asleep) value[4]++;
                if(B.pinned) value[5]++;
                if(!B.asleep && !B.pinned && !(which && E.sinking)) value[3]++;
            }
        }
    }
    value[6]=(Uint64)g_efxNPart; value[7]=(Uint64)g_efxNChunk;
    for(int i=0;i<g_efxNPart;i++) if(g_efxPart[i].sys<10) value[8+g_efxPart[i].sys]++;
    for(int i=0;i<g_efxNChunk;i++) if(g_efxChunk[i].sys<10) value[8+g_efxChunk[i].sys]++;
    value[18]=g_ebldLights.size(); value[19]=(Uint64)g_fxNLight;
    for(size_t i=0;i<22;i++) {
        value[20+i]=g_destructTrace[i];
    }
    perf_trace_extra("ebld_damaged,ebld_wrecked,ebld_bodies_live,ebld_bodies_moving,ebld_bodies_asleep,ebld_bodies_pinned,particle_sprites,particle_chunks,particle_sys0,particle_sys1,particle_sys2,particle_sys3,particle_sys4,particle_sys5,particle_sys6,particle_sys7,particle_sys8,particle_sys9,building_lights,selected_lights,fragment_color_commands,fragment_color_runs,fragment_color_vertices,fragment_color_upload_bytes,fragment_shadow_commands,fragment_shadow_runs,fragment_shadow_vertices,fragment_shadow_upload_bytes,fragment_normal_commands,fragment_normal_runs,fragment_normal_vertices,fragment_normal_upload_bytes,fragment_bake_commands,fragment_bake_runs,fragment_bake_vertices,fragment_bake_upload_bytes,ebld_cut_builds,ebld_texture_loads,ebld_texture_bytes,ebld_cut_cpu_us,ebld_texture_cpu_us,ebld_step_cpu_us", value, 42);
}

/* ---------- memledger_gl.h ---------- */

/* bytes the card is asked for per texel of an internal format */
int memledger_gl_texel_bytes(GLint f)
{
    switch (f) {
    case GL_ALPHA: case 0x803C: case GL_LUMINANCE: case 0x8040: case 0x8229: case GL_INTENSITY: case 0x804B:
        return 1;
    case GL_LUMINANCE_ALPHA: case 0x8045: case 0x822B: case 0x822A: case 0x822D:
        return 2;
    case 0x805B: case 0x881A: case 0x881B: case 0x8230:
        return 8;
    case 0x8814: case 0x8815:
        return 16;
    default:
        return 4;
    }
}

/* the bytes of every level of the texture bound to `target` (a cube map's six faces) */
long long memledger_gl_bound_bytes(GLenum target)
{
    long long bytes = 0;
    const bool cube = target == GL_TEXTURE_CUBE_MAP;
    for (int face = 0; face < (cube ? 6 : 1); face++) {
        const GLenum q = cube ? (GLenum)(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face) : target;
        for (int level = 0; level < 16; level++) {
            GLint w = 0, h = 0, d = 1, f = 0, compressed = 0;
            glGetTexLevelParameteriv(q, level, GL_TEXTURE_WIDTH, &w);
            glGetTexLevelParameteriv(q, level, GL_TEXTURE_HEIGHT, &h);
            if (w <= 0 || h <= 0) break;
            if (target == GL_TEXTURE_3D || target == 0x8C1A /* 2D array */)
                glGetTexLevelParameteriv(q, level, GL_TEXTURE_DEPTH, &d);
            glGetTexLevelParameteriv(q, level, GL_TEXTURE_INTERNAL_FORMAT, &f);
            glGetTexLevelParameteriv(q, level, GL_TEXTURE_COMPRESSED, &compressed);
            if (compressed) {
                GLint size = 0;
                glGetTexLevelParameteriv(q, level, GL_TEXTURE_COMPRESSED_IMAGE_SIZE, &size);
                bytes += size;
            } else {
                bytes += (long long)w * h * (d > 0 ? d : 1) * memledger_gl_texel_bytes(f);
            }
            if (target == 0x84F5 /* rectangle */) break;
        }
    }
    return bytes;
}

/* Every texture of the current context: its bytes, and how many there are in *count.
   Names are asked in order until 65536 in a row are not textures. A name is bound to
   each target in turn until one takes it; the binds go around the state cache (the
   parenthesised name), since a refused bind would teach it a binding that never
   happened, and the bindings of texture unit 0 are put back the same way, so the cache's
   view stays the truth. Any GL error the asking raised is cleared. */
long long memledger_gl_scan(long long* count)
{
    static const GLenum targets[5] = { GL_TEXTURE_2D, 0x8C1A /* 2D array */, GL_TEXTURE_3D,
                                       GL_TEXTURE_CUBE_MAP, 0x84F5 /* rectangle */ };
    static const GLenum bindings[5] = { GL_TEXTURE_BINDING_2D, 0x8C1D, GL_TEXTURE_BINDING_3D,
                                        GL_TEXTURE_BINDING_CUBE_MAP, 0x84F6 };
    GLint active = GL_TEXTURE0;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0);
    GLint was[5] = { 0, 0, 0, 0, 0 };
    for (int t = 0; t < 5; t++) glGetIntegerv(bindings[t], &was[t]);
    while (glGetError() != GL_NO_ERROR) {}
    long long bytes = 0, n = 0;
    unsigned run = 0;
    for (GLuint name = 1; run < 65536u && name < (1u << 22); name++) {
        if (!glIsTexture(name)) { run++; continue; }
        run = 0; n++;
        for (int t = 0; t < 5; t++) {
            (glBindTexture)(targets[t], name);
            if (glGetError() != GL_NO_ERROR) continue;
            bytes += memledger_gl_bound_bytes(targets[t]);
            break;
        }
    }
    for (int t = 0; t < 5; t++) (glBindTexture)(targets[t], (GLuint)was[t]);
    while (glGetError() != GL_NO_ERROR) {}
    glActiveTexture((GLenum)active);
    if (count) *count = n;
    return bytes;
}

/* The readings this header adds to the ledger line; `scan` asks every texture too. */
void memledger_gl_note(bool scan)
{
    water_memledger_note();
    static const bool asked = [](){ const char* p = getenv("OPENCNC3D_MEMLEDGER_GLSCAN"); return p && *p && strcmp(p, "0"); }();
    if (!scan && !asked) return;
    long long n = 0;
    const long long b = memledger_gl_scan(&n);
    memledger_bytes("gl_tex_live", b);
    memledger_count("gl_tex_bytes", b);   /* the same, exact, for comparing two moments */
    memledger_count("gl_tex_count", n);
}

/* The last thing game_shutdown does, with OPENCNC3D_MEMLEDGER_SHUTDOWN=1. */
void memledger_shutdown_note(void)
{
    static const bool on = [](){ const char* p = getenv("OPENCNC3D_MEMLEDGER_SHUTDOWN"); return p && *p && strcmp(p, "0"); }();
    if (!on) return;
    static int missions = 0;
    missions++;
    memledger_collect();
    memledger_gl_note(true);
    char label[32];
    snprintf(label, sizeof label, "shutdown%d", missions);
    memledger_print(stdout, label);
}

/* ---------- memledger_scene.h ---------- */

/* the bytes of a texture whose levels halve down to 1 x 1 (or only level 0) */
long long memledger_chain_bytes(int w, int h, int texelBytes, bool chain)
{
    long long b = 0;
    for (;;) {
        b += (long long)w * h * texelBytes;
        if (!chain || (w <= 1 && h <= 1)) break;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return b;
}

void memledger_collect(void)
{
    long long uv = 0;
    for (size_t i = 0; i < g_uvTex.size(); i++)
        if (g_uvTex[i].gl) uv += memledger_chain_bytes(g_uvTex[i].w, g_uvTex[i].h, 4, g_uvTex[i].mips != 0);
    memledger_bytes("unity_gl", uv);
    long long seed = 0, seeds = 0;
    for (size_t p = 0; p < g_uvPacks.size(); p++)
        for (size_t s = 0; s < g_uvPacks[p].seed.size(); s++) {
            const UvfxSeed& sd = g_uvPacks[p].seed[s];
            seed += (long long)(sd.recs.capacity() * sizeof(float) + sd.off.capacity() * sizeof(unsigned)
                                + sd.cnt.capacity() * sizeof(unsigned));
            seeds++;
        }
    memledger_bytes("unity_seed", seed);
    memledger_count("unity_seed_n", seeds);
    memledger_count("unity_packs", (long long)g_uvPacks.size());

    long long m3exp = 0, m3enh = 0;
    for (size_t i = 0; i < g_m3.size(); i++)
        for (size_t t = 0; t < g_m3[i].tex.size(); t++) {
            const M3Tex& x = g_m3[i].tex[t];
            if (!x.gl) continue;
            (g_m3[i].enh ? m3enh : m3exp) += memledger_chain_bytes(x.w, x.h, 4, true);
        }
    memledger_bytes("m3exp_tex", m3exp);
    memledger_bytes("m3enh_tex", m3enh);

    long long decal = 0;
    std::string sets;
    for (size_t i = 0; i < g_deTh.size(); i++) {
        const DecalEnhTheater& T = g_deTh[i];
        char one[64];
        snprintf(one, sizeof one, "%s%d:%s%s%s%s", sets.empty() ? "" : ",", T.theaterId,
                 T.tex ? "body" : "", T.tex && T.soot ? "+" : "", T.soot ? "soot" : "",
                 T.sootSnow ? "+snowsoot" : "");
        sets += one;
        if (T.tex) decal += memledger_chain_bytes(T.texw, T.texh, 4, true);
        if (T.soot) decal += memledger_chain_bytes(T.sootw, T.sooth, 4, true);
        if (T.sootSnow) decal += memledger_chain_bytes(T.sootw, T.sooth, 4, true);
    }
    memledger_bytes("decal_gl", decal);
    memledger_text("decal_sets", sets.empty() ? "none" : sets);

    long long painted = 0, house = 0, paintedN = 0, building = 0, buildingN = 0;
    for (size_t i = 0; i < g_pack.tex.size(); i++) {
        const PackTex& pt = g_pack.tex[i];
        const long long held = (long long)(pt.gdi.capacity() + pt.nod.capacity() + pt.mask.capacity());
        if (!pt.mask.empty()) { painted += held; paintedN++; } else house += held;
        if (pt.redecodable && held) { building += held; buildingN++; }
    }
    memledger_bytes("painted_decodes", painted);
    memledger_count("painted_textures", paintedN);
    memledger_bytes("painted_buildings", building);
    memledger_count("painted_buildings_n", buildingN);
    memledger_bytes("house_decodes", house);

    memledger_gl_note(false);   /* water_gl, and every texture when asked (memledger_gl.h) */
    memledger_count("readbacks", memledger_get("readbacks"));   /* present (0) before any */
    const std::string where = memledger_readback_where();
    memledger_text("readback_sites", where.empty() ? "none" : where);

#ifdef _WIN32
    MEMORYSTATUSEX ms;
    memset(&ms, 0, sizeof ms);
    ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms))
        memledger_bytes("process_commit_room", (long long)process_commit_room(ms));
    typedef BOOL (WINAPI *ProcMem)(HANDLE, PROCESS_MEMORY_COUNTERS*, DWORD);
    PROCESS_MEMORY_COUNTERS_EX pm;
    memset(&pm, 0, sizeof pm);
    pm.cb = sizeof pm;
    const HMODULE k32 = GetModuleHandleA("kernel32.dll");
    const ProcMem procMem = k32 ? (ProcMem)(void*)GetProcAddress(k32, "K32GetProcessMemoryInfo") : NULL;
    if (procMem && procMem(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&pm, sizeof pm))
        memledger_bytes("private_usage", (long long)pm.PrivateUsage);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION job;
    memset(&job, 0, sizeof job);
    unsigned long long cap = 0;
    if (QueryInformationJobObject(NULL, JobObjectExtendedLimitInformation, &job, sizeof job, NULL)) {
        if (job.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_PROCESS_MEMORY)
            cap = (unsigned long long)job.ProcessMemoryLimit;
        if ((job.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_JOB_MEMORY)
            && (!cap || (unsigned long long)job.JobMemoryLimit < cap))
            cap = (unsigned long long)job.JobMemoryLimit;
    }
    memledger_bytes("job_cap", (long long)cap);
#endif
}

/* the ground and water textures and arrays a memory change could alter, hashed */
void memledger_texhash_scene(void)
{
    if (!texhash_on()) return;
    texhash_gl("ra_sheet", g_ra3d.tex);
    texhash_gl("ra_dry_sheet", g_ra3d.dryTex);
    texhash_gl("ra_dry_seam_left", g_ra3d.drySeamL);
    texhash_gl("ra_dry_seam_top", g_ra3d.drySeamT);
    texhash_gl("ra_seam_left", g_ra3dSeams.texL);
    texhash_gl("ra_seam_top", g_ra3dSeams.texT);
    texhash_gl("td_seam_left", g_seams.texL);
    texhash_gl("td_seam_top", g_seams.texT);
    texhash_gl("td_sheet", g_pack.terrainTexEnh >= 0 && g_pack.terrainTexEnh < (int)g_pack.tex.size()
                           ? g_pack.tex[g_pack.terrainTexEnh].gl : 0);
    texhash_gl("water_land", g_waterLandTex);
    texhash_gl("water_bed", g_waterBedPatternTex);
    texhash_gl("water_field", g_waterFieldTex);
    texhash_gl("water_soft", g_waterSoftTex);
    for (int i = 0; i < 2; i++) {
        char nm[32];
        snprintf(nm, sizeof nm, "water_soft_slot%d", i);
        texhash_gl(nm, g_waterSoftSlot[i].tex);
    }
    for (int i = 0; i < 3; i++) {
        char nm[32];
        snprintf(nm, sizeof nm, "water_land_slot%d", i);
        texhash_gl(nm, g_waterLandSlot[i].tex);
        snprintf(nm, sizeof nm, "water_bed_slot%d", i);
        texhash_gl(nm, g_waterLandSlot[i].bedPattern);
    }
    texhash_gl("grass_mask", g_terrainGrassMasks.texture);
    texhash_gl("ground_material", g_terrainSurface.material);
    const TerrainSurfaceBase& B = g_terrainSurface.base;
    texhash_mem("surface_water", B.water.empty() ? NULL : &B.water[0], B.water.size());
    texhash_mem("surface_taper", B.taper.empty() ? NULL : &B.taper[0], B.taper.size() * sizeof(float));
}

/* memledger [LABEL]: the scene's readings, then the whole table as one MEM|ledger line,
   then the TEXHASH lines when they are switched on. The verb is also a failure
   injection site of its own ("memledger"), so the injection itself can be tested: an
   injected failure here is caught, reported as MEM|caught|memledger and the line is
   still printed. */
void memledger_script(const char* label)
{
    try {
        memfail_point("memledger");
    } catch (const std::bad_alloc&) {
        printf("MEM|caught|memledger|injected\n");
    }
    memledger_collect();
    memledger_print(stdout, label ? label : "");
    memledger_texhash_scene();
}
