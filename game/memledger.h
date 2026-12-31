/* ---------------------------------------------------------------------------------- *
 *  THE MEMORY LEDGER: named numbers about what the renderer is holding, for tests.
 *
 *  A key-to-value table any code can write: a byte count ("unity_gl" bytes of Unity
 *  flipbooks on the card), a plain count ("readbacks", whole-texture glGetTexImage
 *  calls), or a short text ("decal_sets"). Nothing reads it back to make a decision; it
 *  exists so a test can ask what a scene holds and compare two builds or two settings.
 *  The `memledger` script verb prints the whole table as one line:
 *
 *      MEM|ledger|<label>|key=value|key=value|...
 *
 *  keys in alphabetical order, byte values in MB (2^20 bytes) with one decimal, counts
 *  as integers. memledger_scene.h fills in the values that are read off the live state
 *  just before that line (what the scene holds now), and adds the process's own commit
 *  numbers on Windows.
 *
 *  Three test hooks live here too, because everything that tests memory needs them:
 *
 *  - THE READBACK COUNT. Every glGetTexImage in this translation unit passes through
 *    gl_state_cache.h's macro, which calls memledger_readback_note: a whole level of a
 *    texture copied back to system memory, counted with the file and line that asked.
 *    The texture hash below reads textures back too, and does not count (it calls the
 *    function unwrapped), so switching it on does not change the count it reports.
 *
 *  - FAILURE INJECTION, OPENCNC3D_MEM_FAIL=site[:n][,site[:n]...]. A site that calls
 *    memfail_point("site") throws std::bad_alloc on its n-th call (default 1), once,
 *    and prints MEM|fail-injected first. Unset, a call is one test of a flag that is
 *    false. It exists so the path a refused allocation takes can be run on purpose on a
 *    machine that has memory to spare.
 *
 *  - TEXTURE HASHES, OPENCNC3D_MEMDEBUG_TEXHASH=1. texhash_gl reads every level of a
 *    texture back and prints a 64-bit FNV-1a of its bytes as a TEXHASH| line;
 *    texhash_mem does the same for a block of memory. Two builds that are meant to
 *    upload the same pixels by different routes can then be compared exactly. Off, both
 *    return at once. On, they read whole textures back and cost time and memory: a test
 *    switch, never a player's.
 *
 *  None of this draws anything or changes what is drawn.
 * ---------------------------------------------------------------------------------- */
#ifndef OPENCNC3D_MEMLEDGER_H
#define OPENCNC3D_MEMLEDGER_H

enum { MEMLEDGER_BYTES = 0, MEMLEDGER_COUNT = 1, MEMLEDGER_TEXT = 2 };
struct MemLedgerEntry { int kind; long long value; std::string text; };
std::map<std::string, MemLedgerEntry>& memledger_table(void);
static void memledger_put(const char* key, int kind, long long value)
{
    MemLedgerEntry& e = memledger_table()[key];
    e.kind = kind; e.value = value; e.text.clear();
}
/* set a byte count, set a plain count, add to either, set a text */
static void memledger_bytes(const char* key, long long bytes) { memledger_put(key, MEMLEDGER_BYTES, bytes); }
static void memledger_count(const char* key, long long n)     { memledger_put(key, MEMLEDGER_COUNT, n); }
static void memledger_add(const char* key, long long delta, int kind = MEMLEDGER_BYTES)
{
    std::map<std::string, MemLedgerEntry>& t = memledger_table();
    std::map<std::string, MemLedgerEntry>::iterator it = t.find(key);
    if (it == t.end()) { memledger_put(key, kind, delta); return; }
    it->second.value += delta;
}
/* a high-water mark: the value is raised to `bytes` if that is more */
static void memledger_peak(const char* key, long long bytes)
{
    std::map<std::string, MemLedgerEntry>& t = memledger_table();
    std::map<std::string, MemLedgerEntry>::iterator it = t.find(key);
    if (it == t.end()) { memledger_put(key, MEMLEDGER_BYTES, bytes); return; }
    if (bytes > it->second.value) it->second.value = bytes;
}
static void memledger_text(const char* key, const std::string& s)
{
    MemLedgerEntry& e = memledger_table()[key];
    e.kind = MEMLEDGER_TEXT; e.value = 0; e.text = s;
}
static long long memledger_get(const char* key)
{
    std::map<std::string, MemLedgerEntry>& t = memledger_table();
    std::map<std::string, MemLedgerEntry>::iterator it = t.find(key);
    return it == t.end() ? 0 : it->second.value;
}
void memledger_print(FILE* to, const char* label);

/* ---- whole-texture readbacks, counted with where they were asked ---- */
struct MemReadbackSite { const char* file; int line; long long n; };
std::vector<MemReadbackSite>& memledger_readback_sites(void);
void memledger_readback_note(const char* file, int line);
std::string memledger_readback_where(void);

/* ---- failure injection: OPENCNC3D_MEM_FAIL=site[:n][,site[:n]...] ---- */
struct MemFailSite { std::string name; long long at, seen; };
std::vector<MemFailSite>& memfail_sites(void);
bool memfail_armed(void);
void memfail_point(const char* site);

/* ---- texture hashes: OPENCNC3D_MEMDEBUG_TEXHASH=1 ---- */
inline bool texhash_on(void)
{
    static const bool on = [](){ const char* p = getenv("OPENCNC3D_MEMDEBUG_TEXHASH"); return p && *p && strcmp(p, "0"); }();
    return on;
}
static unsigned long long texhash_fnv(const void* p, size_t n, unsigned long long h = 1469598103934665603ULL)
{
    const unsigned char* b = (const unsigned char*)p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 1099511628211ULL; }
    return h;
}
/* TEXHASH|<name>|mem|bytes=N|fnv=H (or |empty) */
static void texhash_mem(const char* name, const void* p, size_t n)
{
    if (!texhash_on()) return;
    if (!p || !n) printf("TEXHASH|%s|mem|empty\n", name);
    else printf("TEXHASH|%s|mem|bytes=%zu|fnv=%016llx\n", name, n, texhash_fnv(p, n));
    fflush(stdout);
}
void texhash_gl(const char* name, GLuint tex);

#endif
