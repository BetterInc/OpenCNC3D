/* Enhanced remaster submission. Keep the existing CPU vertex equations exactly;
   cache their finished world-space output instead of changing shader coordinates.
   Runs retain texture/wrap/order, including partial construction and loose pieces.
   Tier 1 uses its separate renderer. Classic and unavailable VBOs retain the
   original path. The environment switches are diagnostic A/B controls only. */
#include <unordered_set>
#include <array>
#include <list>
#include <deque>
#include <new>
#include "mesh_pose_storage.h"
/* Exact input bytes, held inline: no per-draw string allocation. Hash collisions
   are resolved by the full byte comparison, including float representations. */
struct MeshKey {
    std::array<unsigned char, 512> data;
    size_t length = 0;
    mutable size_t hashValue = 0;
    mutable bool hashed = false;
    void reserve(size_t) {}
    bool empty() const { return length == 0; }
    void append(const char* p, size_t n) {
        if (length + n > data.size()) abort(); /* key schema must stay bounded */
        memcpy(data.data() + length, p, n); length += n; hashed = false;
    }
    bool operator==(const MeshKey& b) const {
        return length == b.length && !memcmp(data.data(), b.data.data(), length);
    }
    size_t hash() const {
        if (!hashed) {
            uint64_t h = 0x9e3779b97f4a7c15ull ^ length;
            for (size_t i = 0; i < length; i += 8) {
                uint64_t v = 0; memcpy(&v, data.data() + i, std::min((size_t)8, length - i));
                v ^= v >> 30; v *= 0xbf58476d1ce4e5b9ull;
                v ^= v >> 27; v *= 0x94d049bb133111ebull;
                h ^= (v ^ (v >> 31)) + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
            }
            hashValue = (size_t)(h ^ (h >> 32)); hashed = true;
        }
        return hashValue;
    }
};
struct MeshKeyHash { size_t operator()(const MeshKey& k) const { return k.hash(); } };
bool mesh_perf_switch(const char* name);
static bool ant_perf_switch(const char* name);
struct MeshBatchVertex {
    float p[3], uv[2], n[3];
    unsigned char c[4];
};
struct MeshBatchAttributes { float uv[2], n[3]; unsigned char c[4]; };
struct MeshBatchRun { int tex, wrap; bool x2; size_t first, count; };
struct MeshBatchEntry {
    GLuint vbo = 0;
    size_t bytes = 0;
    unsigned used = 0;
    float lo[3], hi[3];
    std::vector<MeshBatchRun> runs;
    MeshBatchVertex last;
    bool uv = false;
    GLuint positionVbo = 0;
    bool compact = false;
    /* A separate store of RGBA bytes, one per corner, read in place of the colours in
       vbo (the ember glow's kept pieces, mesh_glow_keep). 0 for every other entry. */
    GLuint colourVbo = 0;
    std::list<MeshKey>::iterator lru;
};
extern std::unordered_map<MeshKey, MeshBatchEntry, MeshKeyHash> g_meshBatchCache;
extern std::list<MeshKey> g_meshBatchLRU;
extern unsigned long g_meshBatchEvictions, g_meshBatchMisses;
extern unsigned long long g_meshBatchAdmissionRefused;
enum { MESH_BATCH_MAX_ENTRIES = 8192 };
extern size_t g_meshBatchBytes;
extern GLuint g_meshBatchStream;
/* Animated output survives only for the current draw_frame. Recycle separate
   orphaned stores on the next frame instead of overwriting one in-flight store
   between every object. Both this pool and the static cache have hard bounds. */
struct MeshFrameStore { GLuint vbo=0; size_t bytes=0; unsigned lastUsed=0; };
extern std::vector<MeshFrameStore> g_meshFrameStores;
extern std::unordered_map<MeshKey,MeshBatchEntry,MeshKeyHash> g_meshFrameCache;
extern unsigned g_meshFrameSerial;
extern size_t g_meshFrameNext, g_meshFrameBytes;
extern unsigned long g_meshFrameHits;
extern unsigned long g_meshFrameFallbacks, g_meshFrameTrimmed;
static void mesh_frame_store_release(MeshFrameStore& s);
void mesh_batch_frame_begin();
static const MeshBatchEntry* mesh_batch_frame_find(const MeshKey& key) {
    mesh_batch_frame_begin();
    auto it=g_meshFrameCache.find(key);
    return it==g_meshFrameCache.end()?NULL:&it->second;
}
static void mesh_batch_frame_keep(const MeshKey& key,const MeshBatchEntry& entry) {
    /* A failed copy must not leave a default empty entry for this key. The
       frame store still owns the submitted buffer, so only reuse is lost. */
    try {g_meshFrameCache.emplace(key,entry);}
    catch(const std::bad_alloc&) {g_meshFrameFallbacks++;}
}
/* PLACED PARTS SEEN THIS FRAME AND THE LAST (draw_mesh, placedStill). A key that comes
   back on the next frame belongs to a part that did not move, and that part goes into the
   persistent cache; a key seen once is rebuilt per frame as before. Two sets of keys,
   swapped when a new frame starts. */
extern std::unordered_set<MeshKey, MeshKeyHash> g_meshPlacedPrev, g_meshPlacedNow;
extern unsigned g_meshPlacedSerial;
extern unsigned long g_meshPlacedPromoted;
bool mesh_batch_placed_seen(const MeshKey& key);
/* Many small moving pieces can exhaust the descriptor count while most of the
   existing byte budget is unused. Raising only the count keeps the same 64 MiB
   GPU ceiling and every allocation/refusal fallback. Launch-time diagnostic. */
inline size_t mesh_frame_pool_entries() {
    static const size_t count=[](){const char* p=getenv("OPENCNC3D_MESH_FRAME_POOL_ENTRIES");
        if(!p||!*p)return size_t(2048);char* end=NULL;const long n=strtol(p,&end,10);
        return end&&!*end&&n>=16&&n<=8192?size_t(n):size_t(2048);}();return count;
}
GLuint mesh_batch_frame_store(size_t bytes);
bool mesh_perf_switch(const char* name);
extern bool g_meshBatchEditor;
/* WHETHER A REFILLED STORE TOOK ITS DATA. glBufferData can fail for want of memory and
   leave the store empty, so the size the driver kept is checked after each fill. Asking
   is a round trip to the driver, and the per-frame stores are refilled with nearly the
   same size every frame, so each store remembers the largest fill it has been seen to
   hold and is asked again only for a larger one (remember=false: always ask). The store
   must be the one bound to GL_ARRAY_BUFFER. */
extern std::map<GLuint, size_t> g_meshVerified;
static void mesh_frame_store_release(MeshFrameStore& s) {
    if (!s.vbo) return;
    g_meshVerified.erase(s.vbo); gr_glDeleteBuffers(1,&s.vbo);
    g_meshFrameBytes -= s.bytes; s.vbo=0; s.bytes=0; g_meshFrameTrimmed++;
}
bool mesh_store_holds_at(const char* file, int line, GLuint vbo, size_t bytes, bool remember = true);
#define mesh_store_holds(...) mesh_store_holds_at(__FILE__, __LINE__, __VA_ARGS__)
/* THE SMALL KEPT STORES ARE ASKED TOGETHER. A building coming apart leaves its pieces lying
   a hundred at a time, each in a store of its own, and each was asked after: 195 questions
   in one frame. A driver out of memory fails the fills after the one that failed as well,
   so the first small store of a frame is asked, and after it one for every 4 MB. */
static bool mesh_kept_store_holds(GLuint vbo, size_t bytes) {
    static int frame = -1;
    static size_t since = 0;
    const size_t SMALL = 256u * 1024u, EVERY = 4u * 1024u * 1024u;
    if (bytes <= SMALL && frame == g_drawFrameSerial && since + bytes <= EVERY
        && mesh_perf_switch("OPENCNC3D_MESH_SMALL_STORES_TOGETHER")) {
        since += bytes;
        return true;
    }
    const bool ok = mesh_store_holds(vbo, bytes, false);
    frame = ok ? g_drawFrameSerial : -1; since = 0;     /* one that failed vouches for none */
    return ok;
}
/* A wreck has hundreds of tiny ranges. Collect one body's loop in its original
   order, upload its unchanged world-space vertices once, and bind the arrays once.
   Only culling/lining offset vary inside these scopes; shader, blend, depth and
   colour masks remain fixed. The caller must end a scope before changing them. */
struct MeshFragmentCommand {
    MeshBatchEntry entry;
    const Pack* src;
    int house, pass;
    bool depth, normals, cull, offset;
};
extern bool g_meshFragmentCollect;
bool mesh_fragment_polygon_defer_enabled();
extern bool g_meshFragmentStateDeferred;
extern bool g_meshFragmentCull,g_meshFragmentOffset;
static bool mesh_fragment_polygon(GLenum cap) {
    if(g_meshFragmentStateDeferred&&g_meshFragmentCollect)
        return cap==GL_CULL_FACE?g_meshFragmentCull:g_meshFragmentOffset;
    return glIsEnabled(cap)==GL_TRUE;
}
static bool mesh_fragment_polygon_set(GLenum cap,bool on) {
    if(!g_meshFragmentStateDeferred||!g_meshFragmentCollect)return false;
    if(cap==GL_CULL_FACE)g_meshFragmentCull=on;else g_meshFragmentOffset=on;
    return true;
}
static void mesh_fragment_polygon_apply() {
    if(!g_meshFragmentStateDeferred)return;
    if(g_meshFragmentCull)glEnable(GL_CULL_FACE);else glDisable(GL_CULL_FACE);
    if(g_meshFragmentOffset)glEnable(GL_POLYGON_OFFSET_FILL);else glDisable(GL_POLYGON_OFFSET_FILL);
}
extern std::vector<MeshBatchVertex> g_meshFragmentVertices;
/* Only bytes consumed by this pass cross the CPU/GL boundary: sun depth uses
   positions (12 B), colour uses positions/UV/colour (24 B), normal output keeps
   the full 36 B record. The exact CPU stream and client fallback stay unchanged. */
extern std::vector<unsigned char> g_meshFragmentPacked;
extern bool g_meshFragmentPackedCollect;
extern size_t g_meshFragmentPackedStride;
unsigned char* mesh_fragment_pack_space(size_t count,bool depth);
bool mesh_fragment_pack_append(const std::vector<MeshBatchVertex>& vertices,bool depth);
extern unsigned long long g_meshFragmentPackFallbacks;
extern unsigned long long g_meshFragmentPackedBytes,g_meshFragmentUploadBytes,g_meshFragmentFullBytes;
extern std::vector<MeshFragmentCommand> g_meshFragmentCommands;
extern unsigned long g_meshFragmentFlushes, g_meshFragmentRanges;
extern unsigned long long g_meshFragmentDrawsSaved;
/* Keep only the latest exact stream of each fragment scope. No time/opacity keys
   accumulate: a changed stream replaces that instance/pass's previous stream. */
struct MeshFragmentInput {
    MeshKey key;
    size_t first=0, count=0, command=~(size_t)0;
};
struct MeshFragmentStore {
    std::vector<MeshBatchVertex> vertices;
    std::vector<MeshFragmentCommand> commands;
    std::vector<MeshFragmentInput> inputs;
    GLuint vbo=0;
    size_t bytes=0, gpuBytes=0, gpuStride=sizeof(MeshBatchVertex);
    unsigned used=0;
    /* The resting rule (mesh_fragment_rest_mode): the frame before which this scope
       runs without its store, how many frames it rested last time, and how many tries
       in a row reused too little. */
    unsigned restUntil=0, restWait=0, restMisses=0;
};
extern std::unordered_map<MeshKey,MeshFragmentStore,MeshKeyHash> g_meshFragmentStores;
extern size_t g_meshFragmentStoreBytes;
extern MeshFragmentStore* g_meshFragmentStore;
extern std::vector<MeshFragmentInput> g_meshFragmentInputs;
extern size_t g_meshFragmentCount;
extern bool g_meshFragmentChanged;
extern unsigned long g_meshFragmentInputHits, g_meshFragmentStreamHits;
/* A STORE THAT SAVES NOTHING RESTS. A scope keeps its latest stream so that pieces
   which did not move can be copied instead of prepared again, and a scope whose pieces
   all moved still pays for keeping it: every corner collected as a full 36 byte record,
   copied into the scope's stream, packed again on its way to the card, and the stream
   handed to the store, which on Windows is a fresh allocation and a page fault for every
   page of it, frame after frame. The flying and sinking pieces of a destroyed building
   are exactly that case. Measured on the 32-bit Windows build, on the barrels of Red Alert's first
   Allied mission bringing down the Power Plant beside them: with no store at all while the
   clock moves (OPENCNC3D_FRAGMENT_ACTIVE_REUSE=0) those frames were 9 to 16 percent
   shorter, while the stores' input reuse had saved under a seventh of the preparation.
   This rule, which still tries each store now and then, made them 4 to 10 percent shorter
   once the first 20 engine ticks (which the pauses of first use dominate) were past, and
   the damaged bases measured with the clock running (the first ant mission's, a Tiberian
   Dawn GDI base) kept over 99 percent of their reuse.
   So a scope that used its store and reused less than a quarter of its inputs (and did
   not reuse the whole stream) on two tries in a row rests: for the next 2 frames it draws
   as if it had no store, then tries again, waiting twice as long after each fruitless try,
   up to 16 frames. One try that reuses enough ends the rest. Two in a row, because a scope
   whose pieces change only with the engine's tick (a sinking wreck, an ember glow's
   flicker) misses on the first frame after each tick and reuses everything on the frames
   drawn before the next one: resting it after that one miss would throw those away.
   A resting scope leaves its store as it was, so the try compares against the last stream
   it kept; every input is matched on its exact key, so an older stream is as exact as a
   newer one. It can miss where a stream one frame old would not, when the pieces stopped
   moving during the rest, and the scope then rests once more before its next try finds
   them still. Counting such a miss only as a first one, and trying again the next frame,
   found more reuse but paid for it in tries: measured on the 32-bit Windows build, it gave back
   3 to 5 of the 8 to 9 percent the rule saves while the pieces fly at one frame an engine
   tick, and changed nothing at four.
   While the clock stands still (the game paused, or one moment drawn again until the
   picture settles) nothing that moves with the clock moves, and every stream can be
   reused whole: so no scope rests then. A resting scope tries at once; the first still
   frame refreshes its store, and from the second on it reuses as if it had never rested.
   Without this, a pause right after an explosion stayed slow for its first 30 or so frames
   (measured on the 32-bit Windows build: its first 40 frames took 38 to 45 percent longer than
   with every store in use; with it, only the first still frame costs more, about one
   explosion frame).
   Both paths send the same vertices: this decides only where they are assembled.
   OPENCNC3D_FRAGMENT_REST=0 keeps every store in use every frame, the previous rule;
   =verify does that too and counts the scopes the rule would have rested that reused
   (FRAGMENTREST missed). */
extern unsigned long long g_meshFragmentStoreInputs, g_meshFragmentCollectedBytes;
extern unsigned long long g_meshFragmentRestSkips, g_meshFragmentRestTries,
                          g_meshFragmentRestWarm, g_meshFragmentRestMissed;
extern MeshKey g_meshFragmentRestSlot;
extern unsigned long long g_meshFragmentRestStill;
extern bool g_meshFragmentRestNote, g_meshFragmentRestWould;
extern unsigned long g_meshFragmentRestHits0, g_meshFragmentRestStreams0;
extern unsigned long long g_meshFragmentRestInputs0;
inline int mesh_fragment_rest_mode() {
    static const int mode=[](){
        const char* v=getenv("OPENCNC3D_FRAGMENT_REST");
        return !v ? 1 : !strcmp(v,"0") ? 0 : !strcmp(v,"verify") ? 2 : 1;
    }();
    return mode;
}
static const size_t MESH_FRAGMENT_STORE_CAP=64u*1024u*1024u;
extern unsigned g_meshFragmentClockFrame;
extern int g_meshFragmentClockEngine;
extern float g_meshFragmentClockAlpha;
extern bool g_meshFragmentClockAgain;
bool mesh_fragment_clock_admit();
static void mesh_fragment_store_release(MeshFragmentStore& s) {
    if(s.vbo) { g_meshVerified.erase(s.vbo); gr_glDeleteBuffers(1,&s.vbo); }
    g_meshFragmentStoreBytes-=s.bytes; s=MeshFragmentStore();
}
size_t mesh_fragment_store_footprint(size_t gpuBytes,size_t vertices,
        const std::vector<MeshFragmentInput>& inputs,const std::vector<MeshFragmentCommand>& commands);
static size_t mesh_fragment_store_limit() {
    return ant_perf_switch("OPENCNC3D_FRAGMENT_ACTIVE_REUSE") ? 256u : 64u;
}
bool mesh_fragment_store_budget(size_t bytes);
void mesh_fragment_store_begin(const void* identity,unsigned variant);
/* Prefix hits need no copies. Materialize only when a later input changes. */
static void mesh_fragment_materialize() {
    if(g_meshFragmentStore && !g_meshFragmentChanged) {
        g_meshFragmentVertices.assign(g_meshFragmentStore->vertices.begin(),
             g_meshFragmentStore->vertices.begin()+g_meshFragmentCount);
        g_meshFragmentChanged=true;
    }
}
static void mesh_fragment_store_disable() {
    mesh_fragment_materialize();g_meshFragmentStore=NULL;g_meshFragmentInputs.clear();
}
bool mesh_fragment_input_reuse(const MeshKey& key,const Pack& src,int house,int pass,
                                      bool depth,bool normals);
void mesh_fragment_input_record(const MeshKey& key,size_t count,size_t command);

/* Optional bounded Windows diagnostic. Counts are reset at each recorded frame,
   and only work inside that frame is recorded. Startup/script work is excluded. */
extern Uint64 g_destructTrace[22];
static int destruction_trace_pass_kind();
void mesh_fragment_flush(void);
void mesh_fragment_rest_note();
struct MeshFragmentScope {
    bool active;
    MeshFragmentScope(const void* identity=NULL,unsigned variant=0)
        : MeshFragmentScope(true,identity,variant) {}
    MeshFragmentScope(bool wanted,const void* identity,unsigned variant) : active(wanted && g_fx.enabled && !g_meshBatchEditor
        && mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_BATCH")
        && mesh_perf_switch("OPENCNC3D_MESH_GPU") && grass_buf_load()
        && !g_meshFragmentCollect) {
        if (active) {
                      g_meshFragmentStateDeferred=mesh_fragment_polygon_defer_enabled();
                      if(g_meshFragmentStateDeferred) {
                          g_meshFragmentCull=glIsEnabled(GL_CULL_FACE)==GL_TRUE;
                          g_meshFragmentOffset=glIsEnabled(GL_POLYGON_OFFSET_FILL)==GL_TRUE;
                      }
                      g_meshFragmentVertices.clear(); g_meshFragmentCommands.clear();
                      g_meshFragmentCollect = true; mesh_fragment_store_begin(identity,variant);
                      g_meshFragmentPacked.clear();g_meshFragmentPackedStride=0;
                      g_meshFragmentPackedCollect=!g_meshFragmentStore&&!g_meshNrmOut
                          &&mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_PACK")
                          &&mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_PACK_OK"); }
    }
    ~MeshFragmentScope() {
        if (active) { g_meshFragmentCollect = false; mesh_fragment_flush(); mesh_fragment_rest_note();
            g_meshFragmentStore=NULL;g_meshFragmentInputs.clear();g_meshFragmentPackedCollect=false;
            g_meshFragmentStateDeferred=false; }
    }
};
extern bool g_meshClassSkip;
extern bool g_meshBatchRestPose;
extern unsigned long g_meshBatchHits, g_meshBatchUploads,
                     g_meshBatchCulled, g_meshBatchDraws,
                     g_meshClassSkipped;
/* Vertices draw_mesh still sent one call at a time (glVertex3f), outside the batch. */
extern unsigned long g_meshImmVerts;
/* Bytes handed to the card by every vertex upload counted in uploads above. */
extern unsigned long long g_meshBatchUploadBytes;
bool mesh_perf_switch_named(const char* name);
/* Script-only paired controls hold the same process, assets and engine state.
   Interactive gameplay keeps the launch-time switches and never changes this. */
extern int g_antPerfOverride;
static bool ant_perf_switch(const char* name) {
    return g_antPerfOverride<0 ? mesh_perf_switch(name) : g_antPerfOverride!=0;
}
static void mesh_geometry_clear();
static void mesh_prepared_clear();
static void mesh_scratch_clear();
static void mesh_glow_clear();
static void mesh_direct_glow_clear();
static const MeshBatchEntry* mesh_batch_kept_find(const MeshKey& key) {
    /* thousands of lookups a frame, each entry a cache miss: buckets enough that the first
       one looked at is nearly always the right one (8 bytes a bucket) */
    static const bool roomy = (g_meshBatchCache.max_load_factor(0.25f), true);
    (void)roomy;
    auto it = g_meshBatchCache.find(key);
    if (it == g_meshBatchCache.end()) { g_meshBatchMisses++; return NULL; }
    it->second.used = g_drawFrameSerial;
    g_meshBatchLRU.splice(g_meshBatchLRU.end(), g_meshBatchLRU, it->second.lru);
    g_meshBatchHits++;
    return &it->second;
}
void mesh_batch_evict_one();
static size_t mesh_batch_capacity() {
    return mesh_perf_switch("OPENCNC3D_MESH_CACHE_FULL") ? 128u*1024u*1024u : 1024u*1024u;
}
bool mesh_batch_admit(size_t bytes);
void mesh_batch_keep(const MeshKey& key, MeshBatchEntry entry);
/* Geometry precedes pass-specific colour/depth packing. Keep the original CPU
   results, including its operation order, once per required pose in this frame.
   Slots retain capacity between frames, with a separate bounded CPU budget. */
struct MeshGeometryPose : MeshPoseStorage {
    bool settled = false;
    GLuint gpu = 0;
    size_t gpuCount = 0;
    unsigned lastUsed = 0;
    float lo[3],hi[3];
    bool boundsValid = false;
};
extern std::deque<MeshGeometryPose> g_meshGeometryPool;
extern std::unordered_map<MeshKey, size_t, MeshKeyHash> g_meshGeometryKeys;
extern unsigned g_meshGeometrySerial;
extern size_t g_meshGeometryNext, g_meshGeometryBytes;
extern unsigned long g_meshGeometryHits, g_meshGeometryBuilds, g_meshGeometryUploads;
extern unsigned long long g_meshGeometryRequests,g_meshGeometryMisses;
extern unsigned long long g_meshGeometryRefused,g_meshGeometryAllocationFailures;
extern unsigned long long g_meshGeometryMaterialized,g_meshGeometryReleased;
extern unsigned long long g_meshSettledRefused;
extern std::vector<float> g_meshGeometryUpload;
extern unsigned long long g_meshWindDirectDraws,g_meshWindDirectVertices,g_meshWindDirectFallbacks;
extern unsigned long long g_meshWindDirectVerified,g_meshWindDirectMismatches;
extern unsigned long long g_meshWindDepthDraws,g_meshWindDepthVertices,g_meshWindDepthFallbacks;
extern unsigned long long g_meshWindDepthVerified,g_meshWindDepthMismatches;
extern unsigned long long g_meshBakeShareDraws,g_meshBakeShareVertices,g_meshBakeShareStores;
extern unsigned long long g_meshBakeShareVerified,g_meshBakeShareMismatches;
/* Reads a buffer back for the verifiers, which compare what the card holds with what
   the full loop makes. Never on a normal frame: a readback waits for the card. */
typedef void (APIENTRY *MeshGetBufferSubData)(GLenum, FxGLsizeiptr, FxGLsizeiptr, void*);
bool mesh_buffer_read(GLuint vbo, size_t bytes, void* out);
inline bool mesh_wind_direct_verify_enabled() {
    static const bool enabled=[](){
        const char* value=getenv("OPENCNC3D_MESH_WIND_DIRECT_VERIFY");
        return value && !strcmp(value,"1");
    }();
    return enabled;
}
size_t mesh_geometry_budget();
MeshPosePolicy& mesh_geometry_policy();
static size_t mesh_geometry_bytes(const MeshGeometryPose& p) {
    return mesh_pose_storage_bytes(p);
}
static void mesh_geometry_release(MeshGeometryPose& p,size_t& total) {
    if(mesh_geometry_bytes(p))g_meshGeometryReleased++;
    mesh_pose_storage_release(p,total);p.gpu=0;p.gpuCount=0;p.boundsValid=false;
}
static void mesh_geometry_frame_begin() {
    if (g_meshGeometrySerial == g_drawFrameSerial) return;
    g_meshGeometryKeys.clear(); g_meshGeometryNext=0; g_meshGeometrySerial=g_drawFrameSerial;
    for (auto& p : g_meshGeometryPool)
        if (g_drawFrameSerial-p.lastUsed>60u) mesh_geometry_release(p,g_meshGeometryBytes);
}
struct MeshSettledPose { MeshGeometryPose pose; std::list<MeshKey>::iterator lru; };
extern std::unordered_map<MeshKey,MeshSettledPose,MeshKeyHash> g_meshSettled;
extern std::list<MeshKey> g_meshSettledLRU;
extern size_t g_meshSettledBytes;
extern unsigned long g_meshSettledHits;
bool mesh_geometry_materialize(MeshGeometryPose& p);
MeshGeometryPose* mesh_geometry_settled(const MeshKey& key,size_t n);
MeshGeometryPose* mesh_geometry_find(const MeshKey& key, size_t n);
GLuint mesh_geometry_upload(MeshGeometryPose& pose,const float* positions,size_t count,GLuint vbo=0);
GLuint mesh_geometry_gpu(MeshGeometryPose& p, const std::vector<MeshBatchVertex>& vertices);
static void mesh_geometry_clear() {
    g_meshSettled.clear();g_meshSettledLRU.clear();g_meshSettledBytes=0;
    g_meshGeometryKeys.clear(); g_meshGeometryPool.clear(); g_meshGeometryBytes=0;
    std::vector<float>().swap(g_meshGeometryUpload); g_meshGeometrySerial=~0u; g_meshGeometryNext=0;
    mesh_geometry_policy().reset();
}
/* A remastered object's pieces share client-array ownership. Legacy helpers can
   still save/restore or change arrays inside the scope; each mesh sets its own
   pointers, and the outer scope restores the caller's state once. */
extern unsigned g_meshArrayDepth;
extern GLuint g_meshArrayWas;
struct MeshArrayScope {
    bool active;
    explicit MeshArrayScope(bool wanted = true)
        : active(wanted && g_fx.enabled && mesh_perf_switch("OPENCNC3D_MESH_ARRAY_SCOPE")
                 && mesh_perf_switch("OPENCNC3D_MESH_GPU") && grass_buf_load()) {
        if (active && g_meshArrayDepth++==0) {
            g_meshArrayWas=gls_array_binding(); glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        }
    }
    ~MeshArrayScope() {
        if (active && --g_meshArrayDepth==0) {
            glPopClientAttrib(); gr_glBindBuffer(GL_ARRAY_BUFFER,g_meshArrayWas);
        }
    }
};
/* Vehicle wreck glow has no depth/normal sibling that consumes its pose. Keeping
   CPU corners and uploading separate position/attribute buffers only duplicates
   work. The complete original vertex path remains the fallback and still draws
   the same frame-cache entry. A nested scope cannot re-enable a disabled parent. */
extern unsigned long long g_meshSinglePassSkipped;
bool mesh_vehicle_glow_single_pass();
struct MeshGeometrySharingScope {
    bool previous;
    explicit MeshGeometrySharingScope(bool enabled) : previous(g_meshGeometrySharing) {
        g_meshGeometrySharing = previous && enabled;
    }
    ~MeshGeometrySharingScope() { g_meshGeometrySharing = previous; }
};

bool mesh_box_outside(const float lo[3], const float hi[3], const float* clip = NULL);
extern unsigned long long g_meshEarlyCullTests,g_meshEarlyCullRejected;
extern unsigned long long g_meshEarlyCullVerified,g_meshEarlyCullBad;
extern bool g_meshEarlyCullWitness;
extern const MeshBatchEntry* g_meshEarlyCullReplay;
struct MeshEarlyCullWitness {
    bool previous=g_meshEarlyCullWitness;
    const MeshBatchEntry* previousReplay=g_meshEarlyCullReplay;
    MeshEarlyCullWitness(){g_meshEarlyCullWitness=false;g_meshEarlyCullReplay=NULL;}
    ~MeshEarlyCullWitness(){g_meshEarlyCullWitness=previous;g_meshEarlyCullReplay=previousReplay;}
};
inline int mesh_range_cull_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_MESH_RANGE_CULL");
        if(!p)return 2;if(!strcmp(p,"0"))return 0;if(!strcmp(p,"verify"))return 3;
        return !strcmp(p,"2")?2:1;}();return mode;
}
extern unsigned long long g_meshRangeCullOffers,g_meshRangeCullBounds,g_meshRangeCullTransient,g_meshRangeCullRejected;
static void mesh_range_cull_dump() {
    printf("MESHRANGECULL|offers=%llu|bounds=%llu|transient=%llu|rejected=%llu\n",g_meshRangeCullOffers,
        g_meshRangeCullBounds,g_meshRangeCullTransient,g_meshRangeCullRejected);
}
inline bool mesh_early_cull_verify() {
    static const bool on=[](){const char* p=getenv("OPENCNC3D_MESH_EARLY_CULL_VERIFY");return p&&strcmp(p,"0");}();
    return on;
}
bool mesh_batch_outside(const MeshBatchEntry& e, const float* clip = NULL);
void mesh_batch_x2(bool on, GLint env);
void mesh_batch_draw_ranges(const MeshBatchEntry& e,const MeshBatchRun* runs,size_t runCount, const Pack& src, int house,
                            int pass, bool depth, bool normals, const MeshBatchVertex* client = NULL);
static void mesh_batch_draw(const MeshBatchEntry& e,const Pack& src,int house,
        int pass,bool depth,bool normals,const MeshBatchVertex* client=NULL) {
    mesh_batch_draw_ranges(e,e.runs.data(),e.runs.size(),src,house,pass,depth,normals,client);
}
extern unsigned long long g_meshAlphaAttributesSkipped,g_meshAlphaKeptUploads,g_meshAlphaKeptBytes;
extern std::vector<MeshBatchVertex> g_meshVertexScratch;
extern std::vector<MeshBatchAttributes> g_meshAttributeScratch;
static void mesh_scratch_clear() {
    std::vector<MeshBatchVertex>().swap(g_meshVertexScratch);
    std::vector<MeshBatchAttributes>().swap(g_meshAttributeScratch);
}
struct MeshBatch {
    std::vector<MeshBatchVertex> vertices;
    MeshBatchEntry entry;
    MeshBatchVertex current = {};
    size_t first = 0;
    int tex = -2, wrap = -1; bool x2 = false;
    MeshGeometryPose* geometry = NULL;
    MeshKey attributesKey;
    bool fragmentQueued=false;
    void prepare(size_t count) {
        if (!vertices.capacity()) vertices.swap(g_meshVertexScratch);
        vertices.clear(); vertices.reserve(count);
    }
    ~MeshBatch() {
        if (vertices.capacity()>g_meshVertexScratch.capacity()
            && vertices.capacity()*sizeof(MeshBatchVertex)<=16u*1024u*1024u)
            vertices.swap(g_meshVertexScratch);
    }
    void begin(int t, int w, bool x) { first = vertices.size(); tex=t; wrap=w; x2=x; }
    void end() {
        if (vertices.size() > first) entry.runs.push_back({tex,wrap,x2,first,vertices.size()-first});
    }
    void uv(float u, float v) { current.uv[0]=u; current.uv[1]=v; entry.uv=true; }
    void normal(float x,float y,float z) { current.n[0]=x;current.n[1]=y;current.n[2]=z; }
    void color(unsigned char r,unsigned char g,unsigned char b,unsigned char a) {
        current.c[0]=r;current.c[1]=g;current.c[2]=b;current.c[3]=a;
    }
    void vertex(float x,float y,float z) {
        current.p[0]=x;current.p[1]=y;current.p[2]=z;
        for(int k=0;k<3;k++) {
            if(vertices.empty()) entry.lo[k]=entry.hi[k]=current.p[k];
            else {entry.lo[k]=std::min(entry.lo[k],current.p[k]);entry.hi[k]=std::max(entry.hi[k],current.p[k]);}
        }
        vertices.push_back(current);
    }
    void finish(const MeshKey& key, const Pack& src, int house,int pass,bool depth,bool normals,bool frame=false) {
        if(vertices.empty()) {
            if(g_meshFragmentCollect)mesh_fragment_input_record(key,0,~(size_t)0);
            /* NOTHING TO DRAW IS AN ANSWER TOO. A part offered to a pass none of its
               triangles belong to (the opaque pass for an all-cutout piece, and the
               reverse) emits nothing, and without an entry the whole triangle walk ran
               again on every draw only to find that out. An entry with no runs draws
               nothing (mesh_batch_draw returns at once). Admit through the same LRU,
               so cap pressure cannot make empty pieces repeatedly walk triangles. */
            if (!key.empty() && !g_meshFragmentCollect) {
                if (frame) mesh_batch_frame_keep(key,MeshBatchEntry());
                else mesh_batch_keep(key, MeshBatchEntry());
            }
            return;
        }
        entry.last=vertices.back(); entry.bytes=vertices.size()*sizeof(MeshBatchVertex);
        if(geometry) {
            memcpy(geometry->lo,entry.lo,sizeof entry.lo);
            memcpy(geometry->hi,entry.hi,sizeof entry.hi);geometry->boundsValid=true;
        }
        if (g_meshFragmentCollect) {
            /* Bound scratch storage. An unusually large asset drains in ordered chunks. */
            if (g_meshFragmentCount*sizeof(MeshBatchVertex)+entry.bytes > 64u*1024u*1024u) {
                mesh_fragment_store_disable();mesh_fragment_flush();
            }
            mesh_fragment_materialize();
            if(g_meshFragmentPackedCollect) {
                const size_t stride=depth?3*sizeof(float):5*sizeof(float)+4;
                if(vertices.size()>(16u*1024u*1024u)/stride
                    ||g_meshFragmentPacked.size()>16u*1024u*1024u-vertices.size()*stride
                    ||(g_meshFragmentCount&&g_meshFragmentPackedStride!=stride))mesh_fragment_flush();
                if(normals||!mesh_fragment_pack_append(vertices,depth)) {
                    /* A compact scratch allocation can fail after earlier pieces.
                       Submit that ordered prefix, then this piece through the existing
                       ordinary batch/client path. Continue with full-record collection. */
                    mesh_fragment_flush();g_meshFragmentPackedCollect=false;g_meshFragmentPackFallbacks++;
                    g_meshFragmentCollect=false;finish(key,src,house,pass,depth,normals,frame);
                    g_meshFragmentCollect=true;return;
                }
            }
            const size_t firstVertex=g_meshFragmentCount;
            mesh_fragment_input_record(key,vertices.size(),g_meshFragmentCommands.size());
            MeshFragmentCommand cmd;
            cmd.entry=std::move(entry); cmd.src=&src; cmd.house=house; cmd.pass=pass;
            cmd.depth=depth; cmd.normals=normals;
            cmd.cull=mesh_fragment_polygon(GL_CULL_FACE); cmd.offset=mesh_fragment_polygon(GL_POLYGON_OFFSET_FILL);
            for(auto& r:cmd.entry.runs)r.first+=firstVertex;
            if(!g_meshFragmentPackedCollect)
                g_meshFragmentVertices.insert(g_meshFragmentVertices.end(),vertices.begin(),vertices.end());
            g_meshFragmentCommands.push_back(std::move(cmd));
            return;
        }
        const GLuint bound = gls_array_binding();
        bool keep=!key.empty() && !frame;
        bool keepAttributes=false;
        bool frameStore=false;
        /* THE BAKE CONSUMES THE FRAME'S POSE AND NEVER MAKES ONE. It drops untextured
           triangles, so a pose it posted first would carry a shorter count and every
           later pass of the frame would fail the count test below and lose sharing.
           When an earlier pass already posted the pose and the counts agree, every
           triangle is textured, so the bake's corners are that pose's corners in the
           same order; its own colour and UV then go into a kept store like the lit
           pass's. */
        const bool bakeConsumes = g_meshBakePass && geometry && geometry->gpu
            && mesh_perf_switch("OPENCNC3D_BAKE_SHARED_POSE");
        if (frame && geometry && (!g_meshBakePass || bakeConsumes) && mesh_perf_switch("OPENCNC3D_MESH_SHARED_POSITIONS")) {
            entry.positionVbo=mesh_geometry_gpu(*geometry,vertices);
            if (entry.positionVbo && depth) {
                entry.vbo=entry.positionVbo; entry.bytes=vertices.size()*3*sizeof(float);
                mesh_batch_draw(entry,src,house,pass,depth,normals);
                mesh_batch_frame_keep(key,entry); return;
            }
            entry.compact=entry.positionVbo!=0;
            keepAttributes=entry.compact && !attributesKey.empty();
            if(keepAttributes) {
                const MeshBatchEntry* cached=mesh_batch_kept_find(attributesKey);
                if(cached && cached->compact) {
                    MeshBatchEntry draw=*cached;draw.positionVbo=entry.positionVbo;
                    memcpy(draw.lo,entry.lo,sizeof draw.lo);memcpy(draw.hi,entry.hi,sizeof draw.hi);
                    mesh_batch_draw(draw,src,house,pass,depth,normals);return;
                }
                keep=true;
            }
        }
        const void* data=vertices.data();
        if (entry.compact) {
            auto& attributes=g_meshAttributeScratch;
            attributes.resize(vertices.size());
            for (size_t i=0;i<vertices.size();i++) {
                memcpy(attributes[i].uv,vertices[i].uv,sizeof attributes[i].uv);
                memcpy(attributes[i].n,vertices[i].n,sizeof attributes[i].n);
                memcpy(attributes[i].c,vertices[i].c,sizeof attributes[i].c);
            }
            data=attributes.data(); entry.bytes=attributes.size()*sizeof(MeshBatchAttributes);
        }
        if(keep && !mesh_batch_admit(entry.bytes)) {keep=false;frame=true;}
        if(keep && g_meshAlphaScale<255 && !depth && !normals && !g_meshBakePass && !g_meshShadowPass) {
            ++g_meshAlphaKeptUploads;g_meshAlphaKeptBytes+=entry.bytes;
        }
        if(keep) gr_glGenBuffers(1,&entry.vbo);
        else {
            if(frame) {entry.vbo=mesh_batch_frame_store(entry.bytes);frameStore=entry.vbo!=0;}
            if(!entry.vbo) {if(!g_meshBatchStream) gr_glGenBuffers(1,&g_meshBatchStream);entry.vbo=g_meshBatchStream;}
        }
        gr_glBindBuffer(GL_ARRAY_BUFFER,entry.vbo);
        gr_glBufferData(GL_ARRAY_BUFFER,(FxGLsizeiptr)entry.bytes,data,keep?GL_STATIC_DRAW:GL_STREAM_DRAW);
        g_meshBatchUploads++; g_meshBatchUploadBytes+=entry.bytes;
        /* A kept store is new every time and always asked; the per-frame and stream
           stores are refilled every frame at much the same size and are asked only
           when they grow past what they have already been seen to hold. */
        if (keep ? !mesh_kept_store_holds(entry.vbo, entry.bytes) : !mesh_store_holds(entry.vbo, entry.bytes)) {
            g_meshVerified.erase(entry.vbo);
            gr_glDeleteBuffers(1,&entry.vbo); entry.vbo=0;
            if(frameStore) {
                auto& s=g_meshFrameStores[g_meshFrameNext-1];
                g_meshFrameBytes-=s.bytes; s.bytes=0; s.vbo=0;
            } else if(!keep) g_meshBatchStream=0;
        }
        mesh_batch_draw(entry,src,house,pass,depth,normals,entry.vbo?NULL:vertices.data());
        gr_glBindBuffer(GL_ARRAY_BUFFER,bound);
        if(frameStore && entry.vbo) mesh_batch_frame_keep(key,entry);
        if(keep && entry.vbo) {
            if(keepAttributes && g_meshBakePass)g_meshBakeShareStores++;
            if(keepAttributes){entry.positionVbo=0;mesh_batch_keep(attributesKey,std::move(entry));}
            else mesh_batch_keep(key,std::move(entry));
        }
    }
};
/* THE EMBER GLOW'S STANDING PIECES, KEPT WITH THEIR COLOUR APART (ebld_draw_glow, through
   draw_mesh). The glow lies over a damaged building's standing pieces at an opacity that
   flickers from frame to frame, and that opacity is the only input of those draws that
   changes: draw_mesh multiplies each corner's own alpha by it (g_meshAlphaScale). Kept
   like any still piece, every new opacity would be another copy of the same geometry in
   the persistent cache, so the glow was posed from its triangles, packed and sent to the
   card again for every piece in every frame instead (g_meshTransientColor).
   Here a piece's corners are posed once, with the opacity at full so that each corner
   keeps its own alpha, and kept in a static store under the still-piece key less the
   opacity. A second store holds the colours alone, four bytes a corner. When the opacity
   changes, the alpha bytes are worked out again from the kept alphas by the integer
   expression draw_mesh uses, (alpha * opacity) / 255, and only that store is rewritten.
   The card is given the same positions, texture coordinates and colours as the per-frame
   path gave it, in the same runs and the same order.
   A piece whose key does not come back for 60 frames is released: a piece that falls,
   a building that changes stage or is sold, the shroud moving under it, all give new
   keys. The store is aged at the start of every frame (draw_frame), not only when a
   glow is drawn, so it empties while none is. Entries and bytes are bounded; past either
   bound a draw takes the per-frame path. OPENCNC3D_MESH_GLOW_KEEP=0 puts the per-frame
   path back for every glow piece. */
struct MeshGlowEntry {
    MeshBatchEntry entry;
    std::vector<unsigned char> base;    /* each corner's alpha at full opacity */
    std::vector<unsigned char> colour;  /* RGBA per corner, what the colour store holds */
    int scale = -1;                     /* the opacity the colour store was made for */
    size_t bytes = 0;
};
extern std::unordered_map<MeshKey, MeshGlowEntry, MeshKeyHash> g_meshGlowCache;
extern size_t g_meshGlowBytes;
extern unsigned g_meshGlowSerial;
extern unsigned long g_meshGlowHits, g_meshGlowBuilds, g_meshGlowRecolours;
extern unsigned long g_meshGlowRefused;
enum { MESH_GLOW_MAX_ENTRIES = 4096 };
static const size_t MESH_GLOW_CAP = 64u*1024u*1024u;
static void mesh_glow_release(MeshGlowEntry& g) {
    if (g.entry.vbo) { g_meshVerified.erase(g.entry.vbo); gr_glDeleteBuffers(1, &g.entry.vbo); }
    if (g.entry.colourVbo) {
        g_meshVerified.erase(g.entry.colourVbo); gr_glDeleteBuffers(1, &g.entry.colourVbo);
    }
    g_meshGlowBytes -= g.bytes; g.bytes = 0;
}
static void mesh_glow_clear() {
    if (gr_glDeleteBuffers)
        for (auto& g : g_meshGlowCache) mesh_glow_release(g.second);
    g_meshGlowCache.clear(); g_meshGlowBytes = 0; g_meshGlowSerial = ~0u;
}
void mesh_glow_frame_begin();
static MeshGlowEntry* mesh_glow_find(const MeshKey& key) {
    mesh_glow_frame_begin();
    auto it = g_meshGlowCache.find(key);
    if (it == g_meshGlowCache.end()) return NULL;
    it->second.entry.used = g_drawFrameSerial;
    g_meshGlowHits++;
    return &it->second;
}
void mesh_glow_draw(MeshGlowEntry& g, const Pack& src, int house, int pass,
                           bool depth, bool normals);
void mesh_glow_keep(const MeshKey& key, MeshBatch& out, const Pack& src, int house,
                           int pass, bool depth, bool normals);
template<class T> void mesh_batch_key(MeshKey& key,const T& v) {
    key.append((const char*)&v,sizeof v);
}
/* Active pieces keep their exact CPU positions, but used to re-walk source
   texture/colour/run preparation in every pass after those positions were ready.
   These immutable source templates remove that repeated walk. They never contain
   a pose, opacity or camera, and the caller opts in only where all vertex-varying
   source effects are absent. Other cases keep the original vertex loop. */
struct MeshPreparedCorner {
    float uv[2];
    unsigned char c[4];
    uint32_t source;
    unsigned char selflit;
    bool textured;
};
struct MeshPreparedEntry {
    std::vector<MeshPreparedCorner> corners;
    std::vector<MeshBatchVertex> flat;
    std::vector<MeshBatchRun> runs;
    bool uv=false;
    bool compatible=true;
    bool boundsReady=false,boundsFinite=true;
    float lo[3]={},hi[3]={};
    size_t bytes=0;
    std::list<MeshKey>::iterator lru;
};
/* A culled rigid range needs its bounds, material runs and final attributes,
   not a copy of every corner. This fixed four-way table survives source-LRU
   evictions, but shares the source cache's explicit pack-generation clears.
   Its complete allocation is reserved from the same source memory budget. */
inline bool mesh_cull_plan_enabled() {
    static const bool on=[](){const char* p=getenv("OPENCNC3D_MESH_CULL_PLAN");return !p||strcmp(p,"0");}();return on;
}
bool mesh_cull_plan_borrow_enabled();
extern unsigned long long g_meshCullPlanBorrows;
struct MeshCullPlan {
    unsigned char key[96]={};size_t keySize=0;
    unsigned long long generation=0;
    std::array<MeshBatchRun,8> runs;size_t runCount=0;
    MeshPreparedCorner last={};float lo[3]={},hi[3]={};bool uv=false;
};
extern MeshCullPlan g_meshCullPlans[256][4];
extern unsigned char g_meshCullPlanNext[256];
extern unsigned long long g_meshCullPlanGeneration,g_meshCullPlanHits,g_meshCullPlanMisses,g_meshCullPlanRefusals;
static_assert(sizeof(g_meshCullPlans)+sizeof(g_meshCullPlanNext)<1024u*1024u,"cull plan budget");
static size_t mesh_cull_plan_bytes() {return mesh_cull_plan_enabled()?sizeof(g_meshCullPlans)+sizeof(g_meshCullPlanNext):0;}
extern std::unordered_map<MeshKey,MeshPreparedEntry,MeshKeyHash> g_meshPrepared;
extern std::list<MeshKey> g_meshPreparedLRU;
extern size_t g_meshPreparedBytes;
inline size_t mesh_prepared_capacity() {
    static const size_t cap=[](){const size_t limit=sizeof(void*)>=8?128u:32u;
        const char* p=getenv("OPENCNC3D_MESH_PREPARED_MB");
        const size_t defaultMB=sizeof(void*)>=8?64u:32u;
        if(!p||!*p)return size_t(defaultMB*1024u*1024u);
        char* end=NULL;const unsigned long mb=strtoul(p,&end,10);
        return end&&!*end&&mb>=16&&mb<=limit?size_t(mb)*1024u*1024u:size_t(defaultMB*1024u*1024u);}();return cap;
}
static size_t mesh_prepared_available_capacity() {return mesh_prepared_capacity()-mesh_cull_plan_bytes();}
extern unsigned long long g_meshPreparedHits,g_meshPreparedBuilds,g_meshPreparedVertices,g_meshPreparedFallbacks;
extern unsigned long long g_meshPreparedLookups,g_meshPreparedSourceHits,g_meshPreparedEvictions;
inline bool mesh_source_compact_enabled() {
    static const bool on=[](){const char* p=getenv("OPENCNC3D_MESH_SOURCE_COMPACT");return !p||strcmp(p,"0");}();return on;
}
extern unsigned long long g_meshPreparedEpoch,g_meshPreparedMemoHits,g_meshPreparedPromotions;
struct MeshPreparedMemo {MeshKey key;MeshPreparedEntry* entry=NULL;unsigned long long epoch=~0ull;};
extern MeshPreparedMemo g_meshPreparedMemo[2];extern unsigned g_meshPreparedMemoNext;
static void mesh_prepared_remember(const MeshKey& key,MeshPreparedEntry& entry) {
    auto& m=g_meshPreparedMemo[g_meshPreparedMemoNext++&1u];
    memcpy(m.key.data.data(),key.data.data(),key.length);m.key.length=key.length;m.key.hashed=false;
    m.entry=&entry;m.epoch=g_meshPreparedEpoch;
}
static void mesh_prepared_evict_front() {
    auto old=g_meshPrepared.find(g_meshPreparedLRU.front());
    g_meshPreparedBytes-=old->second.bytes;g_meshPrepared.erase(old);g_meshPreparedLRU.pop_front();
    ++g_meshPreparedEvictions;++g_meshPreparedEpoch;
}
bool mesh_prepared_promote(MeshPreparedEntry& e,const PackMesh& mesh,size_t first);
static const MeshPreparedEntry* mesh_prepared_compact_use(MeshPreparedEntry& e,const PackMesh& mesh,size_t first,bool flat) {
    if(flat&&e.compatible&&!mesh_prepared_promote(e,mesh,first)){++g_meshPreparedFallbacks;return NULL;}
    g_meshPreparedLRU.splice(g_meshPreparedLRU.end(),g_meshPreparedLRU,e.lru);return &e;
}

void mesh_prepared_cache_dump();

static void mesh_prepared_clear() {
    if(++g_meshCullPlanGeneration==0){for(auto& set:g_meshCullPlans)for(auto& p:set)p.generation=0;g_meshCullPlanGeneration=1;}
    ++g_meshPreparedEpoch;g_meshPrepared.clear();g_meshPreparedLRU.clear();g_meshPreparedBytes=0;
}
const MeshPreparedEntry* mesh_prepared_source(const Pack& src,const PackMesh& mesh,
        size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2,bool allowTreads=false,bool flat=false);
const MeshCullPlan* mesh_cull_plan_source(const Pack& src,const PackMesh& mesh,
        size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2);
bool mesh_early_replay_fields(MeshBatchEntry& entry,const Pack& src,const PackMesh& mesh,
        size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2,
        const float* extra,float rc,float rs,bool wob,float wsx,float wcx,float wsz,float wcz,
        const float* lo,const float* hi,const MeshBatchRun* runs,size_t runCount,const MeshPreparedCorner& c,bool uv,bool copyRuns);
bool mesh_early_replay(MeshBatchEntry& entry,const Pack& src,const PackMesh& mesh,
        size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2,
        const float* extra,float rc,float rs,bool wob,float wsx,float wcx,float wsz,float wcz,
        const float* lo,const float* hi,const MeshPreparedEntry* supplied=NULL,const MeshCullPlan* plan=NULL,bool copyPlanRuns=true);
bool mesh_prepare_fragment(MeshBatch& output,const Pack& src,const PackMesh& mesh,
        MeshGeometryPose& geometry,size_t first,size_t last,int pass,bool depth,bool normals,
        bool hasX2,const float* extra,float rc,float rs,int house);
static void mesh_fragment_polygon_drain() {
    if(!g_meshFragmentStateDeferred)return;
    mesh_fragment_flush();mesh_fragment_polygon_apply();g_meshFragmentStateDeferred=false;
}
void mesh_wind_gpu_dump();   /* the trees' poses made by the card (mesh_wind_gpu.h) */
bool mesh_alpha_attributes_stream_enabled();
int mesh_rigid_attributes_mode();
extern unsigned long long g_meshRigidAttributeOffers,g_meshRigidAttributeHits;
extern unsigned long long g_meshRigidAttributeVerified,g_meshRigidAttributeBad;
void mesh_batch_dump(void);

bool mesh_batch_selftest();
