/* eyes_mesh_batch.cpp -- models drawn in batches.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- mesh_batch.h ---------- */

unsigned long g_meshBatchEvictions = 0, g_meshBatchMisses = 0;
unsigned long long g_meshBatchAdmissionRefused = 0;
size_t g_meshBatchBytes = 0;
GLuint g_meshBatchStream = 0;
unsigned g_meshFrameSerial=~0u;
size_t g_meshFrameNext=0, g_meshFrameBytes=0;
unsigned long g_meshFrameHits=0;
unsigned long g_meshFrameFallbacks=0, g_meshFrameTrimmed=0;

void mesh_batch_frame_begin() {
    if (g_meshFrameSerial == g_drawFrameSerial) return;
    g_meshFrameCache.clear(); g_meshFrameNext=0; g_meshFrameSerial=g_drawFrameSerial;
    if (mesh_perf_switch("OPENCNC3D_MESH_POOL_TRIM")) {
        for (auto& s : g_meshFrameStores)
            if (s.vbo && g_drawFrameSerial - s.lastUsed > 60u) mesh_frame_store_release(s);
        while (!g_meshFrameStores.empty() && !g_meshFrameStores.back().vbo)
            g_meshFrameStores.pop_back();
    }
}

unsigned g_meshPlacedSerial = ~0u;
unsigned long g_meshPlacedPromoted = 0;

bool mesh_batch_placed_seen(const MeshKey& key) {
    if (g_meshPlacedSerial != g_drawFrameSerial) {
        g_meshPlacedPrev.swap(g_meshPlacedNow);
        g_meshPlacedNow.clear();
        g_meshPlacedSerial = g_drawFrameSerial;
    }
    g_meshPlacedNow.insert(key);
    const bool again = g_meshPlacedPrev.count(key) != 0;
    if (again) g_meshPlacedPromoted++;
    return again;
}

GLuint mesh_batch_frame_store(size_t bytes) {
    mesh_batch_frame_begin();
    const size_t cap=64u*1024u*1024u;
    if(g_meshFrameNext>=mesh_frame_pool_entries() || bytes>cap) { g_meshFrameFallbacks++; return 0; }
    if(g_meshFrameNext==g_meshFrameStores.size()) {
        try {g_meshFrameStores.push_back({});}
        catch(const std::bad_alloc&) {g_meshFrameFallbacks++;return 0;}
    }
    auto& s=g_meshFrameStores[g_meshFrameNext];
    if(g_meshFrameBytes-s.bytes+bytes>cap && mesh_perf_switch("OPENCNC3D_MESH_POOL_TRIM"))
        /* Tail stores have not been handed to any current-frame command. Deleting
           them is safe: GL retains storage needed by earlier queued draws. */
        for (size_t i=g_meshFrameStores.size(); i>g_meshFrameNext+1 && g_meshFrameBytes-s.bytes+bytes>cap;)
            mesh_frame_store_release(g_meshFrameStores[--i]);
    if(g_meshFrameBytes-s.bytes+bytes>cap) { g_meshFrameFallbacks++; return 0; }
    if(!s.vbo) gr_glGenBuffers(1,&s.vbo);
    g_meshFrameBytes=g_meshFrameBytes-s.bytes+bytes; s.bytes=bytes;
    s.lastUsed=g_drawFrameSerial;
    g_meshFrameNext++;
    return s.vbo;
}

bool g_meshBatchEditor = false;

bool mesh_store_holds_at(const char* file, int line, GLuint vbo, size_t bytes, bool remember) {
    if (remember) {
        auto it = g_meshVerified.find(vbo);
        if (it != g_meshVerified.end() && it->second >= bytes) return true;
    }
    gls_query_note("glGetBufferParameteriv", file, line);
    GLint allocated = 0; (gr_glGetBufferParameteriv)(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &allocated);
    const bool ok = allocated == (GLint)bytes;
    if (ok && remember) { size_t& seen = g_meshVerified[vbo]; if (bytes > seen) seen = bytes; }
    return ok;
}

bool g_meshFragmentCollect = false;

/* Collection emits no geometry. Keep its two varying polygon enables logical
   until replay, rather than submitting every piece's toggles twice. The driver
   cache continues to describe actual GL. Every flush applies the final logical
   state, including empty prefixes and ordinary/client fallback boundaries. */
bool mesh_fragment_polygon_defer_enabled() {
    static const bool on=[](){
        const char* p=getenv("OPENCNC3D_FRAGMENT_POLYGON_DEFER");
        if(p)return strcmp(p,"0")!=0;
#ifdef _WIN32
        return true;
#else
        /* Driver-call reduction is for Windows. Preserve the existing Mac path
           unless a controlled diagnostic explicitly asks for the same replay. */
        return false;
#endif
    }();
    return on;
}

bool g_meshFragmentStateDeferred=false;
bool g_meshFragmentCull=false,g_meshFragmentOffset=false;
bool g_meshFragmentPackedCollect=false;
size_t g_meshFragmentPackedStride=0;

unsigned char* mesh_fragment_pack_space(size_t count,bool depth) {
    if(!mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_PACK_ALLOC_OK"))return NULL;
    const size_t stride=depth?3*sizeof(float):5*sizeof(float)+4;
    const size_t old=g_meshFragmentPacked.size(),cap=16u*1024u*1024u;
    if(count>cap/stride||old>cap-count*stride)return NULL;
    const size_t bytes=old+count*stride;
    try {
        if(g_meshFragmentPacked.capacity()<bytes) {
            const size_t grow=std::min(cap,std::max(bytes,std::max((size_t)4096,g_meshFragmentPacked.capacity()*2)));
            std::vector<unsigned char> next(grow);
            if(old)memcpy(next.data(),g_meshFragmentPacked.data(),old);
            g_meshFragmentPacked.swap(next);
        }
        g_meshFragmentPacked.resize(bytes);
    } catch(const std::bad_alloc&){return NULL;}
    g_meshFragmentPackedStride=stride;return g_meshFragmentPacked.data()+old;
}

bool mesh_fragment_pack_append(const std::vector<MeshBatchVertex>& vertices,bool depth) {
    unsigned char* data=mesh_fragment_pack_space(vertices.size(),depth);if(!data)return false;
    const size_t stride=g_meshFragmentPackedStride;
    for(size_t i=0;i<vertices.size();++i) {
        unsigned char* d=data+i*stride;const MeshBatchVertex& v=vertices[i];
        memcpy(d,v.p,sizeof v.p);
        if(!depth){memcpy(d+3*sizeof(float),v.uv,sizeof v.uv);memcpy(d+5*sizeof(float),v.c,sizeof v.c);}
    }
    return true;
}

unsigned long long g_meshFragmentPackFallbacks=0;
unsigned long long g_meshFragmentPackedBytes=0,g_meshFragmentUploadBytes=0,g_meshFragmentFullBytes=0;
unsigned long g_meshFragmentFlushes = 0, g_meshFragmentRanges = 0;
unsigned long long g_meshFragmentDrawsSaved=0;
size_t g_meshFragmentStoreBytes=0;
MeshFragmentStore* g_meshFragmentStore=NULL;
size_t g_meshFragmentCount=0;
bool g_meshFragmentChanged=true;
unsigned long g_meshFragmentInputHits=0, g_meshFragmentStreamHits=0;
unsigned long long g_meshFragmentStoreInputs=0, g_meshFragmentCollectedBytes=0;
unsigned long long g_meshFragmentRestSkips=0, g_meshFragmentRestTries=0,
                          g_meshFragmentRestWarm=0, g_meshFragmentRestMissed=0;
unsigned long long g_meshFragmentRestStill=0;
bool g_meshFragmentRestNote=false, g_meshFragmentRestWould=false;
unsigned long g_meshFragmentRestHits0=0, g_meshFragmentRestStreams0=0;
unsigned long long g_meshFragmentRestInputs0=0;
unsigned g_meshFragmentClockFrame=~0u;
int g_meshFragmentClockEngine=-1;
float g_meshFragmentClockAlpha=-1.0f;
bool g_meshFragmentClockAgain=false;

bool mesh_fragment_clock_admit() {
    if(g_meshFragmentClockFrame!=g_drawFrameSerial) {
        g_meshFragmentClockAgain=g_meshFragmentClockFrame+1u==g_drawFrameSerial
            && g_meshFragmentClockEngine==g_engineFrame && g_meshFragmentClockAlpha==g_tickAlpha;
        g_meshFragmentClockFrame=g_drawFrameSerial;g_meshFragmentClockEngine=g_engineFrame;
        g_meshFragmentClockAlpha=g_tickAlpha;
    }
    return g_meshFragmentClockAgain;
}

/* Retained vertex CPU allocation + VBO allocation + inline keys/input allocation +
   commands and their run allocations. The bounded map/node overhead is charged too.
   Existing current-scope assembly scratch remains under its separate64MiB bound. */
size_t mesh_fragment_store_footprint(size_t gpuBytes,size_t vertices,
        const std::vector<MeshFragmentInput>& inputs,const std::vector<MeshFragmentCommand>& commands) {
    size_t bytes=gpuBytes+vertices*sizeof(MeshBatchVertex)
        +inputs.capacity()*sizeof(MeshFragmentInput)+commands.capacity()*sizeof(MeshFragmentCommand)+96u;
    for(const auto& command:commands)bytes+=command.entry.runs.capacity()*sizeof(MeshBatchRun)
        +(command.entry.runs.capacity()?32u:0u);
    return bytes;
}

bool mesh_fragment_store_budget(size_t bytes) {
    const size_t cap=mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_BUDGET_FULL") ? MESH_FRAGMENT_STORE_CAP : 256u;
    const size_t nodes=mesh_fragment_store_limit()*(sizeof(MeshKey)+sizeof(MeshFragmentStore)+64u);
    if(bytes+nodes>cap)return false;
    while(g_meshFragmentStoreBytes-g_meshFragmentStore->bytes+bytes+nodes>cap) {
        auto oldest=g_meshFragmentStores.end();
        for(auto i=g_meshFragmentStores.begin();i!=g_meshFragmentStores.end();++i)
            if(&i->second!=g_meshFragmentStore && (oldest==g_meshFragmentStores.end()
               || (unsigned)(g_drawFrameSerial-i->second.used)>(unsigned)(g_drawFrameSerial-oldest->second.used))) oldest=i;
        if(oldest==g_meshFragmentStores.end())return false;
        mesh_fragment_store_release(oldest->second);g_meshFragmentStores.erase(oldest);
    }
    return true;
}

void mesh_fragment_store_begin(const void* identity,unsigned variant) {
    g_meshFragmentStore=NULL;g_meshFragmentInputs.clear();g_meshFragmentCount=0;g_meshFragmentRestNote=false;
    g_meshFragmentChanged=true;
    if(!identity || !mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_REUSE")
        || (!ant_perf_switch("OPENCNC3D_FRAGMENT_ACTIVE_REUSE") && !mesh_fragment_clock_admit()))return;
    for(auto i=g_meshFragmentStores.begin();i!=g_meshFragmentStores.end();) {
        if(g_drawFrameSerial-i->second.used>60u){mesh_fragment_store_release(i->second);i=g_meshFragmentStores.erase(i);}
        else ++i;
    }
    MeshKey slot;slot.append((const char*)&identity,sizeof identity);
    slot.append((const char*)&variant,sizeof variant);
    const bool layout[]={g_meshSunDepth!=0,g_meshNrmOut!=0,g_meshBakePass!=0,g_meshBakeCutout,g_meshShadowPass};
    slot.append((const char*)layout,sizeof layout);
    auto f=g_meshFragmentStores.find(slot);
    if(f==g_meshFragmentStores.end()) {
        if(g_meshFragmentStores.size()>=mesh_fragment_store_limit()) {
            auto oldest=g_meshFragmentStores.begin();
            for(auto i=g_meshFragmentStores.begin();i!=g_meshFragmentStores.end();++i)
                if((unsigned)(g_drawFrameSerial-i->second.used)>(unsigned)(g_drawFrameSerial-oldest->second.used))oldest=i;
            mesh_fragment_store_release(oldest->second);g_meshFragmentStores.erase(oldest);
        }
        f=g_meshFragmentStores.emplace(std::move(slot),MeshFragmentStore()).first;
    }
    if(const int rest=mesh_fragment_rest_mode()) {
        const bool still=mesh_fragment_clock_admit();   /* asked every scope: it tracks frame to frame */
        const bool due=(int)(f->second.restUntil-g_drawFrameSerial)>0;
        const bool resting=due && !still;
        if(due && still)g_meshFragmentRestStill++;
        if(resting)g_meshFragmentRestSkips++;
        if(resting && rest==1)return;          /* drawn as if no store existed */
        /* (a store with nothing kept yet has nothing to reuse: its first scope is not a try) */
        g_meshFragmentRestNote=!f->second.inputs.empty();g_meshFragmentRestWould=resting;g_meshFragmentRestSlot=f->first;
        g_meshFragmentRestHits0=g_meshFragmentInputHits;g_meshFragmentRestStreams0=g_meshFragmentStreamHits;
        g_meshFragmentRestInputs0=g_meshFragmentStoreInputs;
    }
    g_meshFragmentStore=&f->second;g_meshFragmentStore->used=g_drawFrameSerial;
    g_meshFragmentChanged=g_meshFragmentStore->inputs.empty();
}

bool mesh_fragment_input_reuse(const MeshKey& key,const Pack& src,int house,int pass,
                                      bool depth,bool normals) {
    if(!g_meshFragmentStore)return false;
    const size_t index=g_meshFragmentInputs.size();
    const size_t limit=mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_INPUT_FULL") ? 2048u : 16u;
    if(index>=limit){mesh_fragment_store_disable();return false;}
    if(key.empty() || index>=g_meshFragmentStore->inputs.size())return false;
    const MeshFragmentInput& old=g_meshFragmentStore->inputs[index];
    if(!(old.key==key))return false;
    if(old.count) {
        const MeshFragmentCommand& previous=g_meshFragmentStore->commands[old.command];
        if(previous.src!=&src || previous.house!=house || previous.pass!=pass
            || previous.depth!=depth || previous.normals!=normals)return false;
        MeshFragmentCommand cmd=previous;
        cmd.cull=mesh_fragment_polygon(GL_CULL_FACE);cmd.offset=mesh_fragment_polygon(GL_POLYGON_OFFSET_FILL);
        for(auto& run:cmd.entry.runs)run.first=run.first-old.first+g_meshFragmentCount;
        if(g_meshFragmentChanged)g_meshFragmentVertices.insert(g_meshFragmentVertices.end(),
            g_meshFragmentStore->vertices.begin()+old.first,
            g_meshFragmentStore->vertices.begin()+old.first+old.count);
        MeshFragmentInput input;input.key=key;input.first=g_meshFragmentCount;input.count=old.count;
        input.command=g_meshFragmentCommands.size();g_meshFragmentInputs.push_back(std::move(input));
        g_meshFragmentCommands.push_back(std::move(cmd));g_meshFragmentCount+=old.count;
    } else {
        MeshFragmentInput input;input.key=key;input.first=g_meshFragmentCount;
        g_meshFragmentInputs.push_back(std::move(input));
    }
    g_meshFragmentInputHits++;g_meshFragmentStoreInputs++;return true;
}

void mesh_fragment_input_record(const MeshKey& key,size_t count,size_t command) {
    if(!g_meshFragmentStore){g_meshFragmentCount+=count;return;}
    const size_t limit=mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_INPUT_FULL") ? 2048u : 16u;
    if(g_meshFragmentInputs.size()>=limit){mesh_fragment_store_disable();g_meshFragmentCount+=count;return;}
    mesh_fragment_materialize();g_meshFragmentStoreInputs++;
    MeshFragmentInput input;input.key=key;input.first=g_meshFragmentCount;
    input.count=count;input.command=command;g_meshFragmentInputs.push_back(std::move(input));
    g_meshFragmentCount+=count;
}

Uint64 g_destructTrace[22] = {};

/* The end of a scope that used its store: did it reuse enough to keep using it (the
   resting rule above)? */
void mesh_fragment_rest_note() {
    if(!g_meshFragmentRestNote)return;
    g_meshFragmentRestNote=false;
    auto f=g_meshFragmentStores.find(g_meshFragmentRestSlot);
    if(f==g_meshFragmentStores.end())return;
    const unsigned long hits=g_meshFragmentInputHits-g_meshFragmentRestHits0;
    const unsigned long long seen=g_meshFragmentStoreInputs-g_meshFragmentRestInputs0;
    if(!seen)return;                       /* drew nothing: no evidence either way */
    const bool reused=g_meshFragmentStreamHits!=g_meshFragmentRestStreams0 || (hits && (unsigned long long)hits*4u>=seen);
    if(g_meshFragmentRestWould) { if(reused)g_meshFragmentRestMissed++; return; }
    MeshFragmentStore& s=f->second;
    g_meshFragmentRestTries++;
    if(reused) { s.restWait=0;s.restMisses=0;s.restUntil=g_drawFrameSerial;g_meshFragmentRestWarm++; }
    else if(++s.restMisses>=2u) {
        s.restWait=s.restWait ? std::min(s.restWait*2u,16u) : 2u;s.restUntil=g_drawFrameSerial+s.restWait+1u;
    }
}

bool g_meshClassSkip = false;
bool g_meshBatchRestPose = false;
unsigned long g_meshBatchHits = 0, g_meshBatchUploads = 0,
                     g_meshBatchCulled = 0, g_meshBatchDraws = 0,
                     g_meshClassSkipped = 0;
unsigned long g_meshImmVerts = 0;
unsigned long long g_meshBatchUploadBytes = 0;

/* READ ONCE PER NAME. These are launch-time A/B switches, and draw_mesh and the cull ask
   for them on every model drawn: about 1,800 lookups a frame under Enhanced. On Windows
   each getenv takes the C runtime's environment lock and compares every variable in the
   block, case-insensitively. Nothing in the game changes these variables after launch. */
bool mesh_perf_switch_named(const char* name) {
    struct Known { const char* name; bool on; };
    static Known known[256];
    static int nknown = 0;
    for (int i = 0; i < nknown; i++)
        if (known[i].name == name || !strcmp(known[i].name, name)) return known[i].on;
    const char* v = getenv(name);
    const bool on = !v || strcmp(v, "0");
    if (nknown < 256) { known[nknown].name = name; known[nknown].on = on; nknown++; }
    return on;
}

/* AND FOUND BY ADDRESS, NOT BY NAME. The table above was searched in order with a
   string compare against every entry before the one asked for, and dozens of these
   names share their first fifteen characters, so a lookup near the end of the table
   cost dozens of compares; draw_mesh asks for four to six of them per model, in every
   pass. Every caller passes a string literal, whose address never changes, so the
   address is the key: one hash, usually one probe. The name table is still what reads
   each variable, once, so both paths give the same answer for every name.
   OPENCNC3D_MESH_SWITCH_ADDRESS=0 puts the search by name back. */
bool mesh_perf_switch(const char* name) {
    static const bool byAddress = mesh_perf_switch_named("OPENCNC3D_MESH_SWITCH_ADDRESS");
    if (!byAddress) return mesh_perf_switch_named(name);
    struct Slot { const char* name; bool on; };
    enum { SLOT_BITS = 10, SLOTS = 1 << SLOT_BITS };
    static Slot slots[SLOTS];
    static int used = 0;
    size_t h = (size_t)(((uint64_t)(uintptr_t)name * 0x9E3779B97F4A7C15ull) >> (64 - SLOT_BITS));
    for (int probe = 0; probe < SLOTS; probe++, h = (h + 1) & (SLOTS - 1)) {
        if (slots[h].name == name) return slots[h].on;
        if (!slots[h].name) {
            const bool on = mesh_perf_switch_named(name);
            if (used < SLOTS / 2) { slots[h].on = on; slots[h].name = name; used++; }
            return on;
        }
    }
    return mesh_perf_switch_named(name);
}

int g_antPerfOverride=-1;

void mesh_batch_clear(void) {
    mesh_geometry_clear(); mesh_scratch_clear(); mesh_prepared_clear(); mesh_glow_clear(); mesh_direct_glow_clear();
    if (gr_glDeleteBuffers) {
        for (auto& p : g_meshBatchCache)
            if (p.second.vbo) gr_glDeleteBuffers(1, &p.second.vbo);
        for(auto& s:g_meshFrameStores) if(s.vbo) gr_glDeleteBuffers(1,&s.vbo);
        if (g_meshBatchStream) gr_glDeleteBuffers(1, &g_meshBatchStream);
    }
    g_meshBatchCache.clear(); g_meshBatchLRU.clear(); g_meshBatchBytes = 0; g_meshBatchStream = 0;
    g_meshVerified.clear();
    g_meshFrameCache.clear(); g_meshFrameStores.clear(); g_meshFrameBytes=0;
    g_meshFragmentVertices.clear(); g_meshFragmentVertices.shrink_to_fit();
    g_meshFragmentPacked.clear();g_meshFragmentPacked.shrink_to_fit();
    g_meshFragmentCommands.clear(); g_meshFragmentCommands.shrink_to_fit();
    g_meshFragmentCollect = false;g_meshFragmentStateDeferred=false;g_meshFragmentPackedCollect=false;g_meshFragmentPackedStride=0;
    g_meshFragmentStore=NULL;
    for(auto& s:g_meshFragmentStores)mesh_fragment_store_release(s.second);
    g_meshFragmentStores.clear();g_meshFragmentInputs.clear();g_meshFragmentInputs.shrink_to_fit();
    g_meshFragmentCount=0;g_meshFragmentChanged=true;
    g_meshFragmentClockFrame=~0u;g_meshFragmentClockEngine=-1;g_meshFragmentClockAlpha=-1.0f;
    g_meshFragmentClockAgain=false;
    g_meshFrameSerial=~0u; g_meshFrameNext=0;
    g_meshPlacedPrev.clear(); g_meshPlacedNow.clear(); g_meshPlacedSerial=~0u;
}

void mesh_batch_evict_one() {
    if (g_meshBatchLRU.empty()) return;
    auto it = g_meshBatchCache.find(g_meshBatchLRU.front());
    if (it != g_meshBatchCache.end()) {
        g_meshBatchBytes -= it->second.bytes;
        if (it->second.vbo) {
            g_meshVerified.erase(it->second.vbo);
            gr_glDeleteBuffers(1, &it->second.vbo);
        }
        g_meshBatchCache.erase(it); g_meshBatchEvictions++;
    }
    g_meshBatchLRU.pop_front();
}

/* A scene larger than the persistent cache must not evict its own earlier draws
   on every frame. Protect the current and previous two frames' hot set, then
   submit refused entries through bounded transient stores. Cold entries still
   retire in LRU order as the view changes. Admission precedes GPU allocation. */
bool mesh_batch_admit(size_t bytes) {
    const size_t cap=mesh_batch_capacity();
    if(bytes>cap) {g_meshBatchAdmissionRefused++;return false;}
    const bool protect=mesh_perf_switch("OPENCNC3D_MESH_HOT_ADMISSION");
    while (!g_meshBatchLRU.empty() &&
           (bytes>cap-g_meshBatchBytes || g_meshBatchCache.size() >= MESH_BATCH_MAX_ENTRIES)) {
        auto oldest=g_meshBatchCache.find(g_meshBatchLRU.front());
        if(protect && oldest!=g_meshBatchCache.end()
            && g_drawFrameSerial-oldest->second.used<=2u) {
            g_meshBatchAdmissionRefused++;return false;
        }
        mesh_batch_evict_one();
    }
    return bytes<=cap-g_meshBatchBytes && g_meshBatchCache.size()<MESH_BATCH_MAX_ENTRIES;
}

void mesh_batch_keep(const MeshKey& key, MeshBatchEntry entry) {
    /* A repeated offer must not grow the LRU or byte charge behind an existing
       key. Its resident store remains owned by that entry. */
    auto existing=g_meshBatchCache.find(key);
    if(existing!=g_meshBatchCache.end()) {
        if(entry.vbo && entry.vbo!=existing->second.vbo) {
            g_meshVerified.erase(entry.vbo);gr_glDeleteBuffers(1,&entry.vbo);
        }
        return;
    }
    if(!mesh_batch_admit(entry.bytes)) {
        if(entry.vbo){g_meshVerified.erase(entry.vbo);gr_glDeleteBuffers(1,&entry.vbo);}
        return;
    }
    const GLuint offered=entry.vbo;
    bool staged=false;
    try {
        g_meshBatchLRU.push_back(key);staged=true;
        entry.lru=--g_meshBatchLRU.end();entry.used=g_drawFrameSerial;
        if(!mesh_perf_switch("OPENCNC3D_MESH_CACHE_ALLOC_OK"))throw std::bad_alloc();
        auto inserted=g_meshBatchCache.emplace(key,std::move(entry));
        g_meshBatchBytes+=inserted.first->second.bytes;
    } catch(const std::bad_alloc&) {
        if(staged)g_meshBatchLRU.pop_back();
        if(offered){g_meshVerified.erase(offered);gr_glDeleteBuffers(1,&offered);}
        g_meshBatchAdmissionRefused++;
    }
}

unsigned g_meshGeometrySerial=~0u;
size_t g_meshGeometryNext=0, g_meshGeometryBytes=0;
unsigned long g_meshGeometryHits=0, g_meshGeometryBuilds=0, g_meshGeometryUploads=0;
unsigned long long g_meshGeometryRequests=0,g_meshGeometryMisses=0;
unsigned long long g_meshGeometryRefused=0,g_meshGeometryAllocationFailures=0;
unsigned long long g_meshGeometryMaterialized=0,g_meshGeometryReleased=0;
unsigned long long g_meshSettledRefused=0;
unsigned long long g_meshWindDirectDraws=0,g_meshWindDirectVertices=0,g_meshWindDirectFallbacks=0;
unsigned long long g_meshWindDirectVerified=0,g_meshWindDirectMismatches=0;
unsigned long long g_meshWindDepthDraws=0,g_meshWindDepthVertices=0,g_meshWindDepthFallbacks=0;
unsigned long long g_meshWindDepthVerified=0,g_meshWindDepthMismatches=0;
unsigned long long g_meshBakeShareDraws=0,g_meshBakeShareVertices=0,g_meshBakeShareStores=0;
unsigned long long g_meshBakeShareVerified=0,g_meshBakeShareMismatches=0;

bool mesh_buffer_read(GLuint vbo, size_t bytes, void* out) {
    static MeshGetBufferSubData get = NULL;
    static bool asked = false;
    if (!asked) {
        asked = true;
        get = (MeshGetBufferSubData)SDL_GL_GetProcAddress("glGetBufferSubData");
        if (!get) get = (MeshGetBufferSubData)SDL_GL_GetProcAddress("glGetBufferSubDataARB");
        if (!get) fprintf(stderr, "MESHVERIFY|unavailable|no glGetBufferSubData\n");
    }
    if (!get || !vbo) return false;
    if (!bytes) return true;
    const GLuint bound = gls_array_binding();
    gr_glBindBuffer(GL_ARRAY_BUFFER, vbo);
    get(GL_ARRAY_BUFFER, 0, (FxGLsizeiptr)bytes, out);
    gr_glBindBuffer(GL_ARRAY_BUFFER, bound);
    return true;
}

/* The measured dense live scene needs about 117 MiB of evaluated corners. Keep
   the old eager 64 MiB policy until it actually refuses a pose for lack of space;
   then use lazy arrays with this bounded ceiling until the map/cache clears.
   The ceiling is not a reservation; 32-bit processes retain the legacy limit.
   A smaller diagnostic budget permits the old pressure case in the same binary. */
size_t mesh_geometry_budget() {
    static const size_t cap=[](){
        const size_t maximum=(sizeof(void*)>=8?256u:64u)*1024u*1024u;
        const char* value=getenv("OPENCNC3D_MESH_GEOMETRY_MB");
        if(!value || !*value)return maximum;
        char* end=NULL;const unsigned long mb=strtoul(value,&end,10);
        return end && !*end && mb>=1 && mb<=maximum/(1024u*1024u)
            ? (size_t)mb*1024u*1024u : maximum;
    }();
    return cap;
}

MeshPosePolicy& mesh_geometry_policy() {
    static MeshPosePolicy policy([](){
        const char* value=getenv("OPENCNC3D_MESH_POSE_LAZY");
        if(value && !strcmp(value,"0"))return MESH_POSE_EAGER;
        if(value && !strcmp(value,"1"))return MESH_POSE_LAZY;
        return MESH_POSE_AUTO;
    }(),mesh_geometry_budget());
    return policy;
}

size_t g_meshSettledBytes=0;
unsigned long g_meshSettledHits=0;

bool mesh_geometry_materialize(MeshGeometryPose& p) {
    if(!p.fresh)return true;
    MeshPosePolicy& policy=mesh_geometry_policy();
    size_t cap=p.settled?32u*1024u*1024u:policy.cap();
    size_t& total=p.settled?g_meshSettledBytes:g_meshGeometryBytes;
    size_t exact=0;
    if(!mesh_pose_required_bytes(p.requestedCount,exact) || exact>cap) {
        g_meshGeometryRefused++;if(p.settled)g_meshSettledRefused++;return false;
    }
    const size_t old=mesh_geometry_bytes(p);
    if(p.settled) {
        /* Eviction never invalidates the descriptor currently being prepared. */
        while(total-old>cap-exact && !g_meshSettledLRU.empty()) {
            auto victim=g_meshSettled.find(g_meshSettledLRU.front());
            if(victim==g_meshSettled.end()){g_meshSettledLRU.pop_front();continue;}
            if(&victim->second.pose==&p) {
                if(g_meshSettledLRU.size()==1)break;
                g_meshSettledLRU.splice(g_meshSettledLRU.end(),g_meshSettledLRU,victim->second.lru);
                continue;
            }
            total-=mesh_geometry_bytes(victim->second.pose);
            g_meshSettled.erase(victim);g_meshSettledLRU.pop_front();
        }
    } else if(total-old>cap-exact) {
        /* Only tail slots have not been handed to a current-frame draw. */
        for(size_t i=g_meshGeometryPool.size();i>g_meshGeometryNext && total-old>cap-exact;)
            mesh_geometry_release(g_meshGeometryPool[--i],total);
    }
    const bool fresh=p.fresh;
    const bool spaceRefused=total>=old && total-old>cap-exact;
    MeshPoseStorageResult result=mesh_pose_storage_materialize(p,cap,total,
        mesh_perf_switch("OPENCNC3D_MESH_GEOMETRY_ALLOC_OK"));
    /* Only the pool's real space refusal after reclaiming unused tail slots
       switches auto mode. Check the retained-capacity accounting as well, so
       malformed counts or an allocation failure never look like map pressure. */
    if(spaceRefused && policy.admit_pressure(result,!p.settled,exact,total-old)) {
        cap=policy.cap();
        result=mesh_pose_storage_materialize(p,cap,total,
            mesh_perf_switch("OPENCNC3D_MESH_GEOMETRY_ALLOC_OK"));
    }
    if(result!=MESH_POSE_READY) {
        g_meshGeometryRefused++;if(p.settled)g_meshSettledRefused++;
        if(result==MESH_POSE_ALLOCATION)g_meshGeometryAllocationFailures++;
        return false;
    }
    if(fresh)g_meshGeometryMaterialized++;
    return true;
}

MeshGeometryPose* mesh_geometry_settled(const MeshKey& key,size_t n) {
    auto f=g_meshSettled.find(key);
    if(f!=g_meshSettled.end()) {
        auto& p=f->second.pose;
        if(p.lastUsed!=g_drawFrameSerial){p.gpu=0;p.gpuCount=0;p.lastUsed=g_drawFrameSerial;}
        g_meshSettledLRU.splice(g_meshSettledLRU.end(),g_meshSettledLRU,f->second.lru);
        g_meshSettledHits++;
        return !mesh_geometry_policy().lazy() && !mesh_geometry_materialize(p)?NULL:&p;
    }
    while(g_meshSettled.size()>=2048 && !g_meshSettledLRU.empty()) {
        auto old=g_meshSettled.find(g_meshSettledLRU.front());
        if(old!=g_meshSettled.end()){g_meshSettledBytes-=mesh_geometry_bytes(old->second.pose);g_meshSettled.erase(old);}
        g_meshSettledLRU.pop_front();
    }
    bool staged=false;
    try {
        MeshSettledPose entry;entry.pose.requestedCount=n;entry.pose.settled=true;
        entry.pose.lastUsed=g_drawFrameSerial;
        g_meshSettledLRU.push_back(key);staged=true;entry.lru=--g_meshSettledLRU.end();
        auto inserted=g_meshSettled.emplace(key,std::move(entry));
        if(!inserted.second)g_meshSettledLRU.pop_back();
        MeshGeometryPose& p=inserted.first->second.pose;
        return !mesh_geometry_policy().lazy() && !mesh_geometry_materialize(p)?NULL:&p;
    } catch(const std::bad_alloc&) {
        if(staged)g_meshSettledLRU.pop_back();
        g_meshGeometryAllocationFailures++;g_meshGeometryRefused++;g_meshSettledRefused++;return NULL;
    }
}

MeshGeometryPose* mesh_geometry_find(const MeshKey& key, size_t n) {
    mesh_geometry_frame_begin();g_meshGeometryRequests++;
    auto found=g_meshGeometryKeys.find(key);
    if(found!=g_meshGeometryKeys.end()) {
        g_meshGeometryHits++;MeshGeometryPose& p=g_meshGeometryPool[found->second];
        return !mesh_geometry_policy().lazy() && !mesh_geometry_materialize(p)?NULL:&p;
    }
    g_meshGeometryMisses++;
    if(g_meshGeometryNext>=2048){g_meshGeometryRefused++;return NULL;}
    try {
        if(g_meshGeometryNext==g_meshGeometryPool.size())g_meshGeometryPool.emplace_back();
        const size_t slot=g_meshGeometryNext;
        g_meshGeometryKeys.emplace(key,slot);g_meshGeometryNext++;
        MeshGeometryPose& p=g_meshGeometryPool[slot];
        p.requestedCount=n;p.fresh=true;p.settled=false;
        p.gpu=0;p.gpuCount=0;p.boundsValid=false;p.lastUsed=g_drawFrameSerial;
        return !mesh_geometry_policy().lazy() && !mesh_geometry_materialize(p)?NULL:&p;
    } catch(const std::bad_alloc&) {
        g_meshGeometryAllocationFailures++;g_meshGeometryRefused++;return NULL;
    }
}

GLuint mesh_geometry_upload(MeshGeometryPose& pose,const float* positions,size_t count,GLuint vbo) {
    if(pose.gpu)return pose.gpuCount==count?pose.gpu:0;
    if(count>64u*1024u*1024u/(3*sizeof(float)))return 0;
    const size_t bytes=count*3*sizeof(float);
    if(!vbo)vbo=mesh_batch_frame_store(bytes);
    if (!vbo) return 0;
    const GLuint was=gls_array_binding(); gr_glBindBuffer(GL_ARRAY_BUFFER,vbo);
    gr_glBufferData(GL_ARRAY_BUFFER,(FxGLsizeiptr)bytes,positions,GL_STREAM_DRAW);
    const bool ok=mesh_store_holds(vbo,bytes);
    if (!ok) mesh_frame_store_release(g_meshFrameStores[g_meshFrameNext-1]);
    gr_glBindBuffer(GL_ARRAY_BUFFER,was);
    if (ok) { pose.gpu=vbo; pose.gpuCount=count; g_meshGeometryUploads++; g_meshBatchUploadBytes+=bytes; }
    return ok?vbo:0;
}

GLuint mesh_geometry_gpu(MeshGeometryPose& p, const std::vector<MeshBatchVertex>& vertices) {
    if (p.gpu) return p.gpuCount==vertices.size()?p.gpu:0;
    if (vertices.size()>64u*1024u*1024u/(3*sizeof(float))) return 0;
    try {g_meshGeometryUpload.resize(vertices.size()*3);}
    catch(const std::bad_alloc&) {g_meshGeometryAllocationFailures++;return 0;}
    for (size_t i=0;i<vertices.size();i++) {
        memcpy(&g_meshGeometryUpload[i*3],vertices[i].p,3*sizeof(float));
        for(int k=0;k<3;k++) {
            if(!i)p.lo[k]=p.hi[k]=vertices[i].p[k];
            else{p.lo[k]=std::min(p.lo[k],vertices[i].p[k]);p.hi[k]=std::max(p.hi[k],vertices[i].p[k]);}
        }
    }
    return mesh_geometry_upload(p,g_meshGeometryUpload.data(),vertices.size());
}

unsigned g_meshArrayDepth=0;
GLuint g_meshArrayWas=0;
unsigned long long g_meshSinglePassSkipped = 0;

bool mesh_vehicle_glow_single_pass() {
    static const bool on = []() {
        const char* value = getenv("OPENCNC3D_VEHICLE_GLOW_SINGLE_PASS");
        if (value) return strcmp(value, "0") != 0;
#ifdef _WIN32
        return true; // Native RTX explosion comparisons improve; Mac keeps its path.
#else
        return false;
#endif
    }();
    return on;
}

/* Reject only when every corner lies outside one homogeneous clip plane.
   These are the CURRENT matrices: camera, mirrored water camera or sun camera.
   No assumption about ground height, anchor visibility or terrain cull bounds. */
bool mesh_box_outside(const float lo[3], const float hi[3], const float* clip) {
    if (!mesh_perf_switch("OPENCNC3D_MESH_CULL")) return false;
    float c[16];
    memcpy(c, clip ? clip : gls_clip(), sizeof c);   /* gls_clip asks only after a matrix changed */
    for (int axis = 0; axis < 3; axis++) for (int sign = -1; sign <= 1; sign += 2) {
        float a[4];
        for (int k = 0; k < 4; k++) a[k] = c[k*4+3] + sign*c[k*4+axis];
        /* Positive support point of the world-space box, with a small conservative
           margin for matrix roundoff. Non-finite bounds never reject geometry. */
        float d = a[3], margin = 0.001f;
        for (int k = 0; k < 3; k++) {
            d += a[k] * (a[k] >= 0 ? hi[k] : lo[k]);
            margin += fabsf(a[k]) * 0.001f;
        }
        if (std::isfinite(d) && d < -margin) return true;
    }
    return false;
}

unsigned long long g_meshEarlyCullTests=0,g_meshEarlyCullRejected=0;
unsigned long long g_meshEarlyCullVerified=0,g_meshEarlyCullBad=0;
bool g_meshEarlyCullWitness=false;
const MeshBatchEntry* g_meshEarlyCullReplay=NULL;
unsigned long long g_meshRangeCullOffers=0,g_meshRangeCullBounds=0,g_meshRangeCullTransient=0,g_meshRangeCullRejected=0;

bool mesh_batch_outside(const MeshBatchEntry& e, const float* clip) {
    if (mesh_box_outside(e.lo, e.hi, clip)) return true;
    /* while the sun's receiver window is armed (fx_post.h): a piece none of whose texels
       is read is dropped the same way, its draw only, every state call kept */
    if (!g_fxRecvArmed || !g_fxRecvArmed->on) return false;
    if (!fx_recv_box_outside(e.lo, e.hi, clip ? clip : gls_clip())) return false;
    g_fxRecvPieceCulled++;
    return true;
}

void mesh_batch_x2(bool on, GLint env) {
    if (!on) {
        glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 1.0f);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, env);
        return;
    }
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_ALPHA, GL_PRIMARY_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_ALPHA, GL_SRC_ALPHA);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 2.0f);
}

void mesh_batch_draw_ranges(const MeshBatchEntry& e,const MeshBatchRun* runs,size_t runCount, const Pack& src, int house,
                            int pass, bool depth, bool normals, const MeshBatchVertex* client) {
    if (!runCount) return;
    const bool outside = mesh_batch_outside(e);
    if(g_actorDepthWitness){g_actorDepthVerified++;if(!outside)g_actorDepthBad++;}
    if(g_meshEarlyCullWitness) {
        g_meshEarlyCullVerified++;
        bool same=outside;
        if(g_meshEarlyCullReplay) {
            const MeshBatchEntry& expected=*g_meshEarlyCullReplay;
            same=same && e.uv==expected.uv && runCount==expected.runs.size();
            if(!depth && memcmp(e.last.c,expected.last.c,sizeof e.last.c))same=false;
            if(normals && memcmp(e.last.n,expected.last.n,sizeof e.last.n))same=false;
            if(e.uv && memcmp(e.last.uv,expected.last.uv,sizeof e.last.uv))same=false;
            for(size_t i=0;same&&i<runCount;i++) {
                const auto& a=runs[i];const auto& b=expected.runs[i];
                same=a.tex==b.tex&&a.wrap==b.wrap&&a.x2==b.x2&&a.first==b.first&&a.count==b.count;
            }
        }
        if(!same)g_meshEarlyCullBad++;
    }
    if (outside) g_meshBatchCulled++;
    /* The env mode is only needed to put back after a doubled (x2) run, so it is asked
       for just before the first one rather than for every model. */
    GLint env = -1;
    GLuint bound = 0;
    if (!outside) {
    bound = gls_array_binding();
    if (!g_meshArrayDepth) glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    gr_glBindBuffer(GL_ARRAY_BUFFER, e.positionVbo ? e.positionVbo : e.vbo);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_FLOAT, e.positionVbo ? 3*sizeof(float) : sizeof(MeshBatchVertex),
                    e.positionVbo ? NULL : client ? (const void*)client->p : (const void*)offsetof(MeshBatchVertex,p));
    if (!depth) {
        if (e.positionVbo) gr_glBindBuffer(GL_ARRAY_BUFFER,e.vbo);
        const bool compact=e.compact && !client;
        const GLsizei stride=compact ? sizeof(MeshBatchAttributes) : sizeof(MeshBatchVertex);
        glEnableClientState(GL_COLOR_ARRAY);
        if (e.colourVbo && !client) {
            gr_glBindBuffer(GL_ARRAY_BUFFER, e.colourVbo);
            glColorPointer(4, GL_UNSIGNED_BYTE, 4, (const void*)0);
            gr_glBindBuffer(GL_ARRAY_BUFFER, e.vbo);
        } else {
            glColorPointer(4, GL_UNSIGNED_BYTE, stride, client ? (const void*)client->c : compact ? (const void*)offsetof(MeshBatchAttributes,c) : (const void*)offsetof(MeshBatchVertex,c));
        }
        if (normals) {
            glEnableClientState(GL_NORMAL_ARRAY);
            glNormalPointer(GL_FLOAT, stride, client ? (const void*)client->n : compact ? (const void*)offsetof(MeshBatchAttributes,n) : (const void*)offsetof(MeshBatchVertex,n));
        } else glDisableClientState(GL_NORMAL_ARRAY);
        if (!g_meshBakePass || g_meshBakeCutout) {
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2, GL_FLOAT, stride, client ? (const void*)client->uv : compact ? (const void*)offsetof(MeshBatchAttributes,uv) : (const void*)offsetof(MeshBatchVertex,uv));
        } else glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    } else {
        glDisableClientState(GL_COLOR_ARRAY); glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    }
    bool x2 = false;
    for (size_t ri=0;ri<runCount;++ri) {
        const auto& r=runs[ri];
        if (r.tex == -3) glDisable(GL_TEXTURE_2D);
        else if (!depth) {
            const bool flash = g_meshFlash && pass != MODE_SHADOW && pass != MODE_XLU;
            if (r.tex >= 0 && !flash) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, livery_texture(src.tex[r.tex], house));
                set_wrap((unsigned char)r.wrap);
            } else glDisable(GL_TEXTURE_2D);
        }
        if (r.x2 != x2) {
            if (env < 0) glGetTexEnviv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &env);
            mesh_batch_x2(r.x2, env); x2 = r.x2;
        }
        if (!outside) { glDrawArrays(GL_TRIANGLES, (GLint)r.first, (GLsizei)r.count); g_meshBatchDraws++; }
    }
    if (x2) mesh_batch_x2(false, env);
    if (!outside && !g_meshArrayDepth) {
        glPopClientAttrib(); gr_glBindBuffer(GL_ARRAY_BUFFER,bound);
    }
    /* Array draws leave current attributes unspecified. Match the immediate path's
       last emitted attributes, because later legacy draws can inherit them. */
    if (!depth) glColor4ubv(e.last.c);
    if (normals) glNormal3fv(e.last.n);
    if (e.uv) glTexCoord2fv(e.last.uv);
}

/* Replay exactly the same ordered runs, culling each fragment in this pass's
   matrices. Bounds and vertices are the original CPU results, including wind,
   shroud, player paint, clipping, fill planes and the fading depth pre-pass. */
void mesh_fragment_flush(void) {
    if (g_meshFragmentCommands.empty()) {mesh_fragment_polygon_apply();return;}
    bool streamHit=g_meshFragmentStore && !g_meshFragmentChanged
        && g_meshFragmentInputs.size()==g_meshFragmentStore->inputs.size()
        && g_meshFragmentCount==g_meshFragmentStore->vertices.size()
        && g_meshFragmentStore->vbo;
    if(g_meshFragmentStore && !mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_GPU_OK"))streamHit=false;
    if(!streamHit)mesh_fragment_materialize();
    const bool directPacked=g_meshFragmentPackedCollect;
    if(!directPacked)g_meshFragmentCollectedBytes+=g_meshFragmentVertices.size()*sizeof(MeshBatchVertex);
    const size_t vertexCount=streamHit||directPacked ? g_meshFragmentCount : g_meshFragmentVertices.size();
    const auto& first=g_meshFragmentCommands.front();
    size_t stride=sizeof(MeshBatchVertex),colourOffset=offsetof(MeshBatchVertex,c);
    const bool wantPack=mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_PACK") && !first.normals;
    bool pack=wantPack && mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_PACK_OK");
    const size_t packedStride=first.depth ? 3*sizeof(float) : 5*sizeof(float)+4;
    if(vertexCount>(16u*1024u*1024u)/packedStride)pack=false;
    if(wantPack&&!pack&&!streamHit)g_meshFragmentPackFallbacks++;
    if(directPacked){stride=g_meshFragmentPackedStride;colourOffset=5*sizeof(float);}
    else if(pack) {
        try {
            const size_t packedBytes=vertexCount*packedStride;
            /* Exact growth and a16MiB scratch ceiling. A failed allocation keeps
               the original full-record upload/client path. No geometry is lost. */
            if(g_meshFragmentPacked.capacity()<packedBytes)std::vector<unsigned char>(packedBytes).swap(g_meshFragmentPacked);
            else g_meshFragmentPacked.resize(packedBytes);
            stride=packedStride;colourOffset=5*sizeof(float);
        } catch(const std::bad_alloc&) {pack=false;g_meshFragmentPackFallbacks++;}
    }
    if(streamHit && g_meshFragmentStore->gpuStride!=stride) {
        streamHit=false;mesh_fragment_materialize();
    }
    const size_t bytes=vertexCount*stride;
    const GLuint bound = gls_array_binding();
    GLint env = -1;                       /* asked for before the first doubled run */
    const bool cullWas=glIsEnabled(GL_CULL_FACE), offsetWas=glIsEnabled(GL_POLYGON_OFFSET_FILL);
    /* Transfer ownership of changed streams instead of copying their full payload.
       Compact only excessive scratch slack, so tiny streams cannot retain a large
       preceding allocation. Charge the actual retained capacity, not size. */
    if(g_meshFragmentStore && !streamHit && g_meshFragmentVertices.capacity()>std::max((size_t)4096,vertexCount*2))
        std::vector<MeshBatchVertex>(g_meshFragmentVertices).swap(g_meshFragmentVertices);
    const size_t retained=g_meshFragmentStore ? mesh_fragment_store_footprint(bytes,
        streamHit ? g_meshFragmentStore->vertices.capacity() : g_meshFragmentVertices.capacity(),
        g_meshFragmentInputs,g_meshFragmentCommands) : 0;
    const bool keep=g_meshFragmentStore && mesh_fragment_store_budget(retained);
    GLuint vbo=keep ? g_meshFragmentStore->vbo : 0;
    if(keep && !vbo)gr_glGenBuffers(1,&vbo);
    if(!keep) { streamHit=false;mesh_fragment_materialize();vbo=mesh_batch_frame_store(bytes); }
    if (!vbo) { if (!g_meshBatchStream) gr_glGenBuffers(1,&g_meshBatchStream); vbo=g_meshBatchStream; }
    const void* data=directPacked ? (const void*)g_meshFragmentPacked.data() : (const void*)g_meshFragmentVertices.data();
    if(directPacked)g_meshFragmentPackedBytes+=bytes;
    if(pack && !directPacked && !streamHit) {
        for(size_t i=0;i<vertexCount;++i) {
            unsigned char* d=&g_meshFragmentPacked[i*stride];const MeshBatchVertex& v=g_meshFragmentVertices[i];
            memcpy(d,v.p,sizeof v.p);
            if(!first.depth){memcpy(d+3*sizeof(float),v.uv,sizeof v.uv);memcpy(d+colourOffset,v.c,sizeof v.c);}
        }
        data=g_meshFragmentPacked.data();g_meshFragmentPackedBytes+=bytes;
    }
    gr_glBindBuffer(GL_ARRAY_BUFFER,vbo);
    if(!streamHit) {
        gr_glBufferData(GL_ARRAY_BUFFER,(FxGLsizeiptr)bytes,data,GL_STREAM_DRAW);
        g_meshFragmentUploadBytes+=bytes;g_meshFragmentFullBytes+=vertexCount*sizeof(MeshBatchVertex);
    }
    /* A kept store is refilled in place frame after frame, like the per-frame stores,
       and under OPENCNC3D_QUERY_ELIDE it is asked, as they are, only when a fill is larger
       than any it has been seen to hold: the size check is a round trip to the driver,
       and kept wrecks asked it on every refill, measured at 47 a frame on a Tiberian Dawn
       base while the world ticks (10 a frame when it stands still). The cost of that is
       the per-frame stores' own: a refill no larger than an earlier one that the driver
       nonetheless fails to allocate is drawn from the store rather than from the client
       arrays. */
    const bool gpu=(streamHit || mesh_store_holds(vbo,bytes,!keep || gls_query_elide()))
        && (!keep || mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_GPU_OK"))
        && mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_BUFFER_OK");
    if(streamHit)g_meshFragmentStreamHits++;
    if(keep && !gpu) {
        /* A failed replacement must not leave a deleted prior handle reusable. */
        if(vbo!=g_meshFragmentStore->vbo){g_meshVerified.erase(vbo);gr_glDeleteBuffers(1,&vbo);}
        mesh_fragment_store_release(*g_meshFragmentStore);g_meshFragmentStore=NULL;vbo=0;
    }
    if(keep && gpu && !streamHit) {
        g_meshFragmentStore->gpuBytes=bytes;g_meshFragmentStore->vbo=vbo;g_meshFragmentStore->gpuStride=stride;

    }
    if (!gpu) g_meshVerified.erase(vbo);
    if (!gpu) gr_glBindBuffer(GL_ARRAY_BUFFER,0); /* preserve the bounded client fallback */
    const unsigned char* client=gpu ? NULL : directPacked ? g_meshFragmentPacked.data()
        : (const unsigned char*)g_meshFragmentVertices.data();
    if(client&&!directPacked){stride=sizeof(MeshBatchVertex);colourOffset=offsetof(MeshBatchVertex,c);}
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3,GL_FLOAT,(GLsizei)stride,client ? (const void*)client : (const void*)offsetof(MeshBatchVertex,p));
    const bool traceFragments = perf_trace_frame_active();
    const int traceBucket = traceFragments ? 4 * destruction_trace_pass_kind() : 0;
    if (traceFragments) {
        g_destructTrace[traceBucket] += g_meshFragmentCommands.size();
        g_destructTrace[traceBucket+2] += vertexCount;
        if(!streamHit)g_destructTrace[traceBucket+3] += bytes;
    }
    if (!first.depth) {
        glEnableClientState(GL_COLOR_ARRAY);
        glColorPointer(4,GL_UNSIGNED_BYTE,(GLsizei)stride,client ? (const void*)(client+colourOffset) : (const void*)colourOffset);
        if(first.normals) {
            glEnableClientState(GL_NORMAL_ARRAY);
            glNormalPointer(GL_FLOAT,(GLsizei)stride,client ? (const void*)(client+offsetof(MeshBatchVertex,n)) : (const void*)offsetof(MeshBatchVertex,n));
        } else glDisableClientState(GL_NORMAL_ARRAY);
        if(!g_meshBakePass || g_meshBakeCutout) {
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2,GL_FLOAT,(GLsizei)stride,client ? (const void*)(client+offsetof(MeshBatchVertex,uv)) : (const void*)offsetof(MeshBatchVertex,uv));
        } else glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    } else {
        glDisableClientState(GL_COLOR_ARRAY); glDisableClientState(GL_NORMAL_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    float clip[16];
    memcpy(clip, gls_clip(), sizeof clip);
    bool cull=cullWas, offset=offsetWas, x2=false;
    const bool coalesce=mesh_perf_switch("OPENCNC3D_MESH_FRAGMENT_COALESCE");
    size_t pendingFirst=0,pendingCount=0;
    const Pack* pendingSrc=NULL;int pendingHouse=0,pendingPass=0,pendingTex=0,pendingWrap=0;
    bool pendingDepth=false,pendingX2=false;
    const auto drawPending=[&]() {
        if(!pendingCount)return;
        glDrawArrays(GL_TRIANGLES,(GLint)pendingFirst,(GLsizei)pendingCount);g_meshBatchDraws++;
        if(traceFragments)g_destructTrace[traceBucket+1]++;
        pendingCount=0;
    };
    for(const auto& cmd:g_meshFragmentCommands) {
        /* A draw captures state when submitted. Drain before every state change,
           culled gap, or material boundary; only contiguous complete triangles
           under exactly the same state can join the pending ordered range. */
        if(cmd.cull!=cull || cmd.offset!=offset)drawPending();
        if(cmd.cull!=cull) { cull=cmd.cull; if(cull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE); }
        if(cmd.offset!=offset) { offset=cmd.offset; if(offset) glEnable(GL_POLYGON_OFFSET_FILL); else glDisable(GL_POLYGON_OFFSET_FILL); }
        const bool outside=mesh_batch_outside(cmd.entry,clip);
        if(outside) g_meshBatchCulled++;
        for(const auto& r:cmd.entry.runs) {
            const bool join=coalesce && pendingCount && !outside
                && pendingFirst+pendingCount==r.first && pendingCount%3==0 && r.count%3==0
                && pendingSrc==cmd.src && pendingHouse==cmd.house && pendingPass==cmd.pass
                && pendingDepth==cmd.depth && pendingTex==r.tex && pendingWrap==r.wrap && pendingX2==r.x2;
            if(!join)drawPending();
            if(r.tex==-3) glDisable(GL_TEXTURE_2D);
            else if(!cmd.depth) {
                const bool flash=g_meshFlash && cmd.pass!=MODE_SHADOW && cmd.pass!=MODE_XLU;
                if(r.tex>=0 && !flash) { glEnable(GL_TEXTURE_2D);
                    glBindTexture(GL_TEXTURE_2D,livery_texture(cmd.src->tex[r.tex],cmd.house));
                    set_wrap((unsigned char)r.wrap);
                } else glDisable(GL_TEXTURE_2D);
            }
            if(r.x2!=x2) {
                if(env<0) glGetTexEnviv(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,&env);
                mesh_batch_x2(r.x2,env); x2=r.x2;
            }
            if(!outside) {
                if(join) {pendingCount+=r.count;g_meshFragmentDrawsSaved++;}
                else {pendingFirst=r.first;pendingCount=r.count;pendingSrc=cmd.src;pendingHouse=cmd.house;
                    pendingPass=cmd.pass;pendingDepth=cmd.depth;pendingTex=r.tex;pendingWrap=r.wrap;pendingX2=r.x2;}
            }
        }
    }
    drawPending();
    if(x2) mesh_batch_x2(false,env);
    if(cull!=cullWas) { if(cullWas) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE); }
    if(offset!=offsetWas) { if(offsetWas) glEnable(GL_POLYGON_OFFSET_FILL); else glDisable(GL_POLYGON_OFFSET_FILL); }
    mesh_fragment_polygon_apply();
    glPopClientAttrib(); gr_glBindBuffer(GL_ARRAY_BUFFER,bound);
    const auto& last=g_meshFragmentCommands.back();
    if(!last.depth) glColor4ubv(last.entry.last.c);
    if(last.normals) glNormal3fv(last.entry.last.n);
    /* An untextured last range inherits the last textured range's current UV. */
    for(auto it=g_meshFragmentCommands.rbegin();it!=g_meshFragmentCommands.rend();++it)
        if(it->entry.uv) { glTexCoord2fv(it->entry.last.uv); break; }
    if(!streamHit){g_meshBatchUploads++;g_meshBatchUploadBytes+=bytes;} g_meshFragmentFlushes++;
    g_meshFragmentRanges+=(unsigned long)g_meshFragmentCommands.size();
    if(keep && gpu) {
        g_meshFragmentStoreBytes-=g_meshFragmentStore->bytes;
        if(!streamHit)g_meshFragmentStore->vertices.swap(g_meshFragmentVertices);
        g_meshFragmentStore->commands.swap(g_meshFragmentCommands);
        g_meshFragmentStore->inputs.swap(g_meshFragmentInputs);
        g_meshFragmentStore->bytes=mesh_fragment_store_footprint(g_meshFragmentStore->gpuBytes,
            g_meshFragmentStore->vertices.capacity(),g_meshFragmentStore->inputs,g_meshFragmentStore->commands);
        g_meshFragmentStoreBytes+=g_meshFragmentStore->bytes;
    }
    g_meshFragmentVertices.clear(); g_meshFragmentCommands.clear();
    if(directPacked)g_meshFragmentPacked.clear();
    g_meshFragmentInputs.clear();g_meshFragmentCount=0;g_meshFragmentChanged=true;
}

unsigned long long g_meshAlphaAttributesSkipped=0,g_meshAlphaKeptUploads=0,g_meshAlphaKeptBytes=0;
size_t g_meshGlowBytes = 0;
unsigned g_meshGlowSerial = ~0u;
unsigned long g_meshGlowHits = 0, g_meshGlowBuilds = 0, g_meshGlowRecolours = 0;
unsigned long g_meshGlowRefused = 0;

/* Once a frame: draw_frame calls it first, and the glow's own calls below find the
   frame already aged (they cover a glow drawn outside draw_frame). */
void mesh_glow_frame_begin() {
    if (g_meshGlowSerial == g_drawFrameSerial) return;
    g_meshGlowSerial = g_drawFrameSerial;
    for (auto i = g_meshGlowCache.begin(); i != g_meshGlowCache.end();) {
        if (g_drawFrameSerial - i->second.entry.used > 60u) {
            mesh_glow_release(i->second); i = g_meshGlowCache.erase(i);
        } else ++i;
    }
}

/* The kept piece at this draw's opacity: the alpha bytes made again and the colour store
   rewritten only when the opacity differs from the one it holds. */
void mesh_glow_draw(MeshGlowEntry& g, const Pack& src, int house, int pass,
                           bool depth, bool normals) {
    const size_t n = g.base.size();
    if (n && g.scale != (int)g_meshAlphaScale) {
        for (size_t i = 0; i < n; i++)
            g.colour[i * 4 + 3] = (unsigned char)(((int)g.base[i] * (int)g_meshAlphaScale) / 255);
        const GLuint was = gls_array_binding();
        gr_glBindBuffer(GL_ARRAY_BUFFER, g.entry.colourVbo);
        gr_glBufferSubData(GL_ARRAY_BUFFER, 0, (FxGLsizeiptr)(n * 4), g.colour.data());
        gr_glBindBuffer(GL_ARRAY_BUFFER, was);
        g.entry.last.c[3] = g.colour[(n - 1) * 4 + 3];
        g.scale = g_meshAlphaScale;
        g_meshGlowRecolours++;
        g_meshBatchUploadBytes += n * 4;
    }
    mesh_batch_draw(g.entry, src, house, pass, depth, normals);
}

/* A glow piece just posed by draw_mesh, its corners' alphas at full opacity (draw_mesh
   walks a kept glow piece with the opacity at 255): kept, then drawn at this draw's
   opacity. Refused, the corners get this draw's opacity the same way and go through the
   ordinary per-frame store, as before. */
void mesh_glow_keep(const MeshKey& key, MeshBatch& out, const Pack& src, int house,
                           int pass, bool depth, bool normals) {
    mesh_glow_frame_begin();
    std::vector<MeshBatchVertex>& v = out.vertices;
    const size_t n = v.size();
    const size_t bytes = n * (sizeof(MeshBatchVertex) + 4 + 4 + 1) + 256;
    MeshGlowEntry* g = NULL;
    if (g_meshGlowCache.size() < MESH_GLOW_MAX_ENTRIES && bytes <= MESH_GLOW_CAP - g_meshGlowBytes) {
        try {
            auto slot = g_meshGlowCache.emplace(key, MeshGlowEntry());
            if (slot.second) {
                g = &slot.first->second;
                g->base.resize(n); g->colour.resize(n * 4);
            }
        } catch (const std::bad_alloc&) {
            if (g) { g_meshGlowCache.erase(key); g = NULL; }
        }
    }
    bool ok = g != NULL;
    if (ok && n) {
        for (size_t i = 0; i < n; i++) {
            g->base[i] = v[i].c[3];
            memcpy(&g->colour[i * 4], v[i].c, 3);
            g->colour[i * 4 + 3] = (unsigned char)(((int)v[i].c[3] * (int)g_meshAlphaScale) / 255);
        }
        const GLuint bound = gls_array_binding();
        MeshBatchEntry& e = g->entry;
        e.bytes = n * sizeof(MeshBatchVertex);
        gr_glGenBuffers(1, &e.vbo); gr_glGenBuffers(1, &e.colourVbo);
        gr_glBindBuffer(GL_ARRAY_BUFFER, e.vbo);
        gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)e.bytes, v.data(), GL_STATIC_DRAW);
        ok = mesh_store_holds(e.vbo, e.bytes, false);
        gr_glBindBuffer(GL_ARRAY_BUFFER, e.colourVbo);
        gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)(n * 4), g->colour.data(), GL_DYNAMIC_DRAW);
        ok = mesh_store_holds(e.colourVbo, n * 4, false) && ok;
        gr_glBindBuffer(GL_ARRAY_BUFFER, bound);
        g_meshBatchUploads += 2; g_meshBatchUploadBytes += e.bytes + n * 4;
        if (ok) {
            e.runs.swap(out.entry.runs);
            memcpy(e.lo, out.entry.lo, sizeof e.lo); memcpy(e.hi, out.entry.hi, sizeof e.hi);
            e.uv = out.entry.uv;
            e.last = v.back(); e.last.c[3] = g->colour[(n - 1) * 4 + 3];
        }
    }
    if (!ok) {
        if (g) { mesh_glow_release(*g); g_meshGlowCache.erase(key); }
        g_meshGlowRefused++;
        for (auto& c : v) c.c[3] = (unsigned char)(((int)c.c[3] * (int)g_meshAlphaScale) / 255);
        out.finish(MeshKey(), src, house, pass, depth, normals, false);
        return;
    }
    g->scale = g_meshAlphaScale;
    g->entry.used = g_drawFrameSerial;
    g->bytes = bytes; g_meshGlowBytes += bytes; g_meshGlowBuilds++;
    mesh_glow_draw(*g, src, house, pass, depth, normals);
}

bool mesh_cull_plan_borrow_enabled() {
    static const bool on=[](){const char* p=getenv("OPENCNC3D_MESH_CULL_PLAN_BORROW_RUNS");
#ifdef __APPLE__
        return !p||strcmp(p,"0"); // Qualified Mac bundle; Windows gain was below drift.
#else
        return p&&strcmp(p,"0");
#endif
}();return on;
}

unsigned long long g_meshCullPlanBorrows=0;
unsigned char g_meshCullPlanNext[256]={};
unsigned long long g_meshCullPlanGeneration=1,g_meshCullPlanHits=0,g_meshCullPlanMisses=0,g_meshCullPlanRefusals=0;
size_t g_meshPreparedBytes=0;
unsigned long long g_meshPreparedHits=0,g_meshPreparedBuilds=0,g_meshPreparedVertices=0,g_meshPreparedFallbacks=0;
unsigned long long g_meshPreparedLookups=0,g_meshPreparedSourceHits=0,g_meshPreparedEvictions=0;
unsigned long long g_meshPreparedEpoch=0,g_meshPreparedMemoHits=0,g_meshPreparedPromotions=0;
unsigned g_meshPreparedMemoNext=0;

/* A range's UV/material source and its optional flat draw records are one entry.
   Promote in place, retaining the same bytes as the original flat constructor.
   No caller loses the old loop when allocation or the bounded budget refuses. */
bool mesh_prepared_promote(MeshPreparedEntry& e,const PackMesh& mesh,size_t first) {
    const size_t n=e.corners.size();if(e.flat.size()==n)return true;
    const size_t cap=mesh_perf_switch("OPENCNC3D_MESH_PREPARED_BUDGET_FULL")?mesh_prepared_available_capacity():256u;
    if(e.bytes>cap||n>(cap-e.bytes)/sizeof(MeshBatchVertex)||!mesh_perf_switch("OPENCNC3D_MESH_PREPARED_ALLOC_OK"))return false;
    try {
        std::vector<MeshBatchVertex> flat(n);const size_t extra=flat.capacity()*sizeof(MeshBatchVertex);
        if(extra>cap-e.bytes)return false;
        for(size_t i=0;i<n;++i) {
            const auto& c=e.corners[i];const PackVert& v=mesh.tris[first+c.source/3].v[c.source%3];
            MeshBatchVertex& out=flat[i];out.p[0]=v.x;out.p[1]=v.y;out.p[2]=v.z;
            memcpy(out.uv,c.uv,sizeof out.uv);memcpy(out.c,c.c,sizeof out.c);
        }
        g_meshPreparedLRU.splice(g_meshPreparedLRU.end(),g_meshPreparedLRU,e.lru);
        while(g_meshPreparedBytes>cap-extra)mesh_prepared_evict_front();
        e.flat.swap(flat);e.bytes+=extra;g_meshPreparedBytes+=extra;++g_meshPreparedPromotions;return true;
    }catch(const std::bad_alloc&){return false;}
}

void mesh_prepared_cache_dump() {
    printf("MESHCULLPLANBORROW|enabled=%d|draws=%llu\n",mesh_cull_plan_borrow_enabled()?1:0,g_meshCullPlanBorrows);
    printf("MESHCULLPLAN|enabled=%d|hits=%llu|misses=%llu|refusals=%llu|bytes=%zu|generation=%llu\n",mesh_cull_plan_enabled()?1:0,g_meshCullPlanHits,g_meshCullPlanMisses,g_meshCullPlanRefusals,mesh_cull_plan_bytes(),g_meshCullPlanGeneration);
    printf("MESHSOURCECOMPACT|enabled=%d|memo_hits=%llu|promotions=%llu|epoch=%llu\n",mesh_source_compact_enabled()?1:0,g_meshPreparedMemoHits,g_meshPreparedPromotions,g_meshPreparedEpoch);
    printf("MESHPREPAREDCACHE|lookups=%llu|hits=%llu|evictions=%llu|entries=%zu|bytes=%zu|cap_bytes=%zu\n",g_meshPreparedLookups,g_meshPreparedSourceHits,g_meshPreparedEvictions,g_meshPrepared.size(),g_meshPreparedBytes,mesh_prepared_capacity());
}

const MeshPreparedEntry* mesh_prepared_source(const Pack& src,const PackMesh& mesh,
        size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2,bool allowTreads,bool flat) {
    if(last-first>0xffffffffu/3u)return NULL;
    const bool compact=mesh_source_compact_enabled();
    MeshKey key;const PackTri* triangles=mesh.tris.data();
    mesh_batch_key(key,triangles);mesh_batch_key(key,mesh.tris.size());
    mesh_batch_key(key,first);mesh_batch_key(key,last);mesh_batch_key(key,pass);
    mesh_batch_key(key,depth);mesh_batch_key(key,hasX2);const bool treadKey=compact&&mesh.gpuHasTread==0?false:allowTreads;mesh_batch_key(key,treadKey);if(flat&&!compact){const uint64_t schema=0x464c415450524550ull;mesh_batch_key(key,schema);}
    mesh_batch_key(key,g_meshBakePass);mesh_batch_key(key,g_meshBakeCutout);mesh_batch_key(key,g_meshFlash);
    /* The caller excludes deformed source ranges. A wave elsewhere in this same
       mesh must not invalidate the immutable walls' source attributes each frame. */
    mesh_batch_key(key,&src);
    ++g_meshPreparedLookups;
    if(compact)for(auto& memo:g_meshPreparedMemo)
        if(memo.epoch==g_meshPreparedEpoch&&memo.entry&&memo.key==key) {
            ++g_meshPreparedSourceHits;++g_meshPreparedMemoHits;
            const auto* ready=mesh_prepared_compact_use(*memo.entry,mesh,first,flat);
            if(ready)mesh_prepared_remember(key,*memo.entry);return ready;
        }
    auto found=g_meshPrepared.find(key);
    if(found!=g_meshPrepared.end()) {
        ++g_meshPreparedSourceHits;
        if(compact){const auto* ready=mesh_prepared_compact_use(found->second,mesh,first,flat);
            if(ready)mesh_prepared_remember(key,found->second);return ready;}
        g_meshPreparedLRU.splice(g_meshPreparedLRU.end(),g_meshPreparedLRU,found->second.lru);
        return &found->second;
    }
    const size_t cap=mesh_perf_switch("OPENCNC3D_MESH_PREPARED_BUDGET_FULL") ? mesh_prepared_available_capacity() : 256u;
    size_t n=0;bool compatible=true;
    for(size_t i=first;i<last;++i)
        if((int)mesh.tris[i].mode==pass && (!g_meshBakePass||mesh.tris[i].tex>=0)) {
            n+=3;if(!allowTreads && (mesh.tris[i].wrap>>4))compatible=false;
        }
    if(!compatible)n=0;
    /* Charge both copies of each inline key (map + LRU) and conservative nodes. */
    const size_t overhead=sizeof(MeshPreparedEntry)+2u*sizeof(MeshKey)+192u;
    const size_t cornerBudget=sizeof(MeshPreparedCorner)+sizeof(MeshBatchRun)+(flat?sizeof(MeshBatchVertex):0);
    if(overhead>cap||n>(cap-overhead)/cornerBudget)return NULL;
    if(!mesh_perf_switch("OPENCNC3D_MESH_PREPARED_ALLOC_OK")){g_meshPreparedFallbacks++;return NULL;}
    try {
    MeshPreparedEntry entry;entry.compatible=compatible;entry.corners.reserve(n);if(flat)entry.flat.reserve(n);
    MeshBatchVertex current={};int tex=-2,wrap=-1;bool x2=false,started=false;size_t runFirst=0;
    const auto end=[&]() {if(entry.corners.size()>runFirst)entry.runs.push_back({tex,wrap,x2,runFirst,entry.corners.size()-runFirst});};
    for(size_t i=first;compatible && i<last;++i) {
        const PackTri& t=mesh.tris[i];if((int)t.mode!=pass)continue;
        int nextTex=tex,nextWrap=wrap;
        if(g_meshBakePass && !g_meshBakeCutout) {if(t.tex<0)continue;nextTex=-3;}
        else if(!depth && (t.tex!=tex || (t.tex>=0&&(int)t.wrap!=wrap))) {
            nextTex=t.tex;
            const bool flash=g_meshFlash && t.mode!=MODE_SHADOW && t.mode!=MODE_XLU;
            nextWrap=nextTex>=0&&!flash ? (int)t.wrap : -1;
        }
        const bool nextX2=hasX2 && nextTex>=0 && (mesh.tfl[i]&2)!=0;
        if(started && (nextTex!=tex || nextWrap!=wrap || nextX2!=x2)) {end();started=false;}
        tex=nextTex;wrap=nextWrap;x2=nextX2;
        if(!started){runFirst=entry.corners.size();started=true;}
        for(int k=0;k<3;++k) {
            const PackVert& v=t.v[k];
            const float position[3]={v.x,v.y,v.z};
            for(int axis=0;axis<3;axis++) {
                if(!std::isfinite(position[axis]))entry.boundsFinite=false;
                if(!entry.boundsReady)entry.lo[axis]=entry.hi[axis]=position[axis];
                else {entry.lo[axis]=std::min(entry.lo[axis],position[axis]);entry.hi[axis]=std::max(entry.hi[axis],position[axis]);}
            }
            entry.boundsReady=true;
            if(tex>=0) {
                const PackTex& tx=src.tex[tex];
                current.uv[0]=v.u*(float)tx.uw/(float)tx.w;
                current.uv[1]=v.v*(float)tx.uh/(float)tx.h;entry.uv=true;
            }
            if(!depth) {current.c[0]=v.r;current.c[1]=v.g;current.c[2]=v.b;current.c[3]=v.a;}
            MeshPreparedCorner c;memcpy(c.uv,current.uv,sizeof c.uv);memcpy(c.c,current.c,sizeof c.c);
            c.source=(uint32_t)((i-first)*3+(size_t)k);
            c.selflit=(i<mesh.tfl.size()&&(mesh.tfl[i]&1))?255:0;c.textured=t.tex>=0;
            entry.corners.push_back(c);
            if(flat){MeshBatchVertex base=current;base.p[0]=v.x;base.p[1]=v.y;base.p[2]=v.z;entry.flat.push_back(base);}
        }
    }
    if(started)end();
    entry.bytes=entry.corners.capacity()*sizeof(MeshPreparedCorner)+entry.runs.capacity()*sizeof(MeshBatchRun)
        +entry.flat.capacity()*sizeof(MeshBatchVertex)+overhead;
    if(entry.bytes>cap)return NULL;
    while(!g_meshPreparedLRU.empty()&&(g_meshPreparedBytes+entry.bytes>cap||g_meshPrepared.size()>=4096)) {
        mesh_prepared_evict_front();
    }
    auto inserted=g_meshPrepared.emplace(key,std::move(entry));
    try {g_meshPreparedLRU.push_back(key);}
    catch(const std::bad_alloc&){g_meshPrepared.erase(inserted.first);++g_meshPreparedEpoch;g_meshPreparedFallbacks++;return NULL;}
    inserted.first->second.lru=--g_meshPreparedLRU.end();g_meshPreparedBytes+=inserted.first->second.bytes;
    g_meshPreparedBuilds++;if(compact)mesh_prepared_remember(key,inserted.first->second);return &inserted.first->second;
    } catch(const std::bad_alloc&){g_meshPreparedFallbacks++;return NULL;}
}

const MeshCullPlan* mesh_cull_plan_source(const Pack& src,const PackMesh& mesh,
        size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2) {
    if(!mesh_cull_plan_enabled())return NULL;
    MeshKey key;const PackTri* triangles=mesh.tris.data();
    mesh_batch_key(key,triangles);mesh_batch_key(key,mesh.tris.size());
    mesh_batch_key(key,first);mesh_batch_key(key,last);mesh_batch_key(key,pass);
    mesh_batch_key(key,depth);mesh_batch_key(key,hasX2);
    mesh_batch_key(key,g_meshBakePass);mesh_batch_key(key,g_meshBakeCutout);mesh_batch_key(key,g_meshFlash);mesh_batch_key(key,&src);
    if(key.length>sizeof(MeshCullPlan::key)){++g_meshCullPlanRefusals;return NULL;}
    const size_t bucket=key.hash()&255u;
    for(const auto& p:g_meshCullPlans[bucket])if(p.generation==g_meshCullPlanGeneration
        &&p.keySize==key.length&&!memcmp(p.key,key.data.data(),key.length)){++g_meshCullPlanHits;return &p;}
    ++g_meshCullPlanMisses;
    const auto* source=mesh_prepared_source(src,mesh,first,last,pass,depth,normals,hasX2);
    if(!source||!source->compatible||!source->boundsReady||!source->boundsFinite
        ||source->corners.empty()||source->runs.size()>8){++g_meshCullPlanRefusals;return NULL;}
    auto& p=g_meshCullPlans[bucket][g_meshCullPlanNext[bucket]++&3u];
    memcpy(p.key,key.data.data(),key.length);p.keySize=key.length;
    p.runCount=source->runs.size();std::copy(source->runs.begin(),source->runs.end(),p.runs.begin());
    p.last=source->corners.back();p.uv=source->uv;
    memcpy(p.lo,source->lo,sizeof p.lo);memcpy(p.hi,source->hi,sizeof p.hi);
    p.generation=g_meshCullPlanGeneration;return &p;
}

/* Replay the exact runs and final current attributes of an invisible rigid part.
   Positions cannot affect later draws; normal/colour/UV and material order can. */
bool mesh_early_replay_fields(MeshBatchEntry& entry,const Pack& src,const PackMesh& mesh,
        size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2,
        const float* extra,float rc,float rs,bool wob,float wsx,float wcx,float wsz,float wcz,
        const float* lo,const float* hi,const MeshBatchRun* runs,size_t runCount,const MeshPreparedCorner& c,bool uv,bool copyRuns) {
    try{if(copyRuns)entry.runs.assign(runs,runs+runCount);}catch(const std::bad_alloc&){return false;}
    entry.uv=uv;memcpy(entry.lo,lo,sizeof entry.lo);memcpy(entry.hi,hi,sizeof entry.hi);
    memcpy(entry.last.uv,c.uv,sizeof c.uv);memcpy(entry.last.c,c.c,sizeof c.c);
    if(entry.uv && (g_meshUVScaleU!=1.0f || g_meshUVScaleV!=1.0f || g_meshUVOffU!=0.0f || g_meshUVOffV!=0.0f)) {
        bool found=false;
        for(size_t i=last;i>first;) {
            const PackTri& t=mesh.tris[--i];
            if((int)t.mode!=pass || t.tex<0)continue;
            if((size_t)t.tex>=src.tex.size())return false;
            const PackVert& v=t.v[2];const PackTex& tx=src.tex[t.tex];
            const float uu=v.u*g_meshUVScaleU+g_meshUVOffU;
            const float vv=v.v*g_meshUVScaleV+g_meshUVOffV;
            entry.last.uv[0]=uu*(float)tx.uw/(float)tx.w;
            entry.last.uv[1]=vv*(float)tx.uh/(float)tx.h;
            found=true;break;
        }
        if(!found)return false;
    }
    if(normals) {
        const float* nn=&mesh.nrm[(first+c.source/3)*9+(c.source%3)*3];
        float nx=nn[0],ny=nn[1],nz=nn[2];
        if(extra) {
            const float x=extra[0]*nx+extra[1]*ny+extra[2]*nz;
            const float y=extra[4]*nx+extra[5]*ny+extra[6]*nz;
            const float z=extra[8]*nx+extra[9]*ny+extra[10]*nz;
            nx=x;ny=y;nz=z;
        }
        float n[3]={nx*rc+nz*rs,ny,-nx*rs+nz*rc};
        if(wob) {
            const float y1=n[1]*wcx-n[2]*wsx,z1=n[1]*wsx+n[2]*wcx;
            const float x2=n[0]*wcz-y1*wsz,y2=n[0]*wsz+y1*wcz;
            n[0]=x2;n[1]=y2;n[2]=z1;
        }
        memcpy(entry.last.n,n,sizeof n);entry.last.c[0]=entry.last.c[1]=entry.last.c[2]=255;entry.last.c[3]=c.selflit;
    } else if(!depth) {
        if(g_meshBakePass)entry.last.c[3]=255;
        else if(g_meshShadowPass){entry.last.c[0]=entry.last.c[1]=entry.last.c[2]=0;entry.last.c[3]=g_meshShadowAlpha;}
        else if(g_meshFlash&&c.textured&&pass!=MODE_SHADOW&&pass!=MODE_XLU)entry.last.c[3]=g_meshAlphaScale;
        else entry.last.c[3]=(unsigned char)(((int)c.c[3]*(int)g_meshAlphaScale)/255);
    }
    return true;
}

bool mesh_early_replay(MeshBatchEntry& entry,const Pack& src,const PackMesh& mesh,
        size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2,
        const float* extra,float rc,float rs,bool wob,float wsx,float wcx,float wsz,float wcz,
        const float* lo,const float* hi,const MeshPreparedEntry* supplied,const MeshCullPlan* plan,bool copyPlanRuns) {
    if(plan)return mesh_early_replay_fields(entry,src,mesh,first,last,pass,depth,normals,hasX2,
        extra,rc,rs,wob,wsx,wcx,wsz,wcz,lo,hi,plan->runs.data(),plan->runCount,plan->last,plan->uv,copyPlanRuns);
    const auto* p=supplied?supplied:mesh_prepared_source(src,mesh,first,last,pass,depth,normals,hasX2);
    if(!p||!p->compatible||p->corners.empty())return false;
    return mesh_early_replay_fields(entry,src,mesh,first,last,pass,depth,normals,hasX2,
        extra,rc,rs,wob,wsx,wcx,wsz,wcz,lo,hi,p->runs.data(),p->runs.size(),p->corners.back(),p->uv,true);
}

bool mesh_prepare_fragment(MeshBatch& output,const Pack& src,const PackMesh& mesh,
        MeshGeometryPose& geometry,size_t first,size_t last,int pass,bool depth,bool normals,
        bool hasX2,const float* extra,float rc,float rs,int house) {
    if(!geometry.boundsValid || geometry.fresh)return false;
    const MeshPreparedEntry* prepared=mesh_prepared_source(src,mesh,first,last,pass,depth,normals,hasX2);
    if(!prepared||!prepared->compatible)return false;
    /* A template stores only this pass's emitted corners. Other modes in the same
       range may have no resolved position and must neither read nor generate one. */
    for(const auto& c:prepared->corners)if(!(geometry.valid[c.source]&1))return false;
    std::vector<MeshBatchRun> runs;
    try {runs=prepared->runs;}catch(const std::bad_alloc&){g_meshPreparedFallbacks++;return false;}
    unsigned char* direct=NULL;
    if(g_meshFragmentPackedCollect&&!normals) {
        const size_t stride=depth?3*sizeof(float):5*sizeof(float)+4;
        if(prepared->corners.size()>(16u*1024u*1024u)/stride
            ||g_meshFragmentPacked.size()>16u*1024u*1024u-prepared->corners.size()*stride
            ||(g_meshFragmentCount&&g_meshFragmentPackedStride!=stride))mesh_fragment_flush();
        direct=mesh_fragment_pack_space(prepared->corners.size(),depth);
        if(!direct)return false;
    } else output.prepare(prepared->corners.size());
    output.entry.runs.swap(runs);output.entry.uv=prepared->uv;
    memcpy(output.entry.lo,geometry.lo,sizeof geometry.lo);memcpy(output.entry.hi,geometry.hi,sizeof geometry.hi);
    size_t index=0;
    for(const auto& c:prepared->corners) {
        MeshBatchVertex v={};memcpy(v.uv,c.uv,sizeof v.uv);memcpy(v.c,c.c,sizeof v.c);
        memcpy(v.p,geometry.corners[c.source].p,sizeof v.p);
        if(normals) {
            if(!(geometry.valid[c.source]&2)) {
                const size_t i=first+c.source/3,k=c.source%3;
                const float* nn=&mesh.nrm[i*9+k*3];float nx=nn[0],ny=nn[1],nz=nn[2];
                if(extra) {
                    const float ax=extra[0]*nx+extra[1]*ny+extra[2]*nz;
                    const float ay=extra[4]*nx+extra[5]*ny+extra[6]*nz;
                    const float az=extra[8]*nx+extra[9]*ny+extra[10]*nz;
                    nx=ax;ny=ay;nz=az;
                }
                const float n[3]={nx*rc+nz*rs,ny,-nx*rs+nz*rc};
                memcpy(geometry.corners[c.source].n,n,sizeof n);geometry.valid[c.source]|=2;
            }
            memcpy(v.n,geometry.corners[c.source].n,sizeof v.n);
            v.c[0]=v.c[1]=v.c[2]=255;v.c[3]=c.selflit;
        } else if(!depth) {
            if(g_meshBakePass)v.c[3]=255;
            else if(g_meshShadowPass){v.c[0]=v.c[1]=v.c[2]=0;v.c[3]=g_meshShadowAlpha;}
            else if(g_meshFlash&&c.textured&&pass!=MODE_SHADOW&&pass!=MODE_XLU)v.c[3]=g_meshAlphaScale;
            else v.c[3]=(unsigned char)(((int)c.c[3]*(int)g_meshAlphaScale)/255);
        }
        if(direct) {
            unsigned char* d=direct+index*g_meshFragmentPackedStride;memcpy(d,v.p,sizeof v.p);
            if(!depth){memcpy(d+3*sizeof(float),v.uv,sizeof v.uv);memcpy(d+5*sizeof(float),v.c,sizeof v.c);}
            output.entry.last=v;
        } else output.vertices.push_back(v);
        ++index;
    }
    if(direct) {
        output.entry.bytes=index*sizeof(MeshBatchVertex);
        MeshFragmentCommand cmd;cmd.entry=std::move(output.entry);cmd.src=&src;cmd.house=house;cmd.pass=pass;
        cmd.depth=depth;cmd.normals=normals;cmd.cull=mesh_fragment_polygon(GL_CULL_FACE);cmd.offset=mesh_fragment_polygon(GL_POLYGON_OFFSET_FILL);
        for(auto& run:cmd.entry.runs)run.first+=g_meshFragmentCount;
        MeshKey empty;mesh_fragment_input_record(empty,index,g_meshFragmentCommands.size());
        g_meshFragmentCommands.push_back(std::move(cmd));output.fragmentQueued=true;
    }
    g_meshPreparedHits++;g_meshPreparedVertices+=index;return true;
}

/* A fading wreck can have a different alpha byte every frame. Keeping every
   such UV/RGBA variant as a new persistent object creates short-lived buffers.
   The original bounded frame stream already handles these exact bytes. */
bool mesh_alpha_attributes_stream_enabled() {
    static const bool on=[](){const char* p=getenv("OPENCNC3D_MESH_ALPHA_ATTRIBUTES_STREAM");
#if defined(_WIN32)
        return !p||strcmp(p,"0");
#else
        return p&&strcmp(p,"0");
#endif
}();return on;
}

int mesh_rigid_attributes_mode() {
    static const int mode=[](){
        const char* p=getenv("OPENCNC3D_MESH_RIGID_ATTRIBUTES");
        if(p)return !strcmp(p,"0")?0:!strcmp(p,"verify")?2:1;
#ifdef _WIN32
        return 1; /* Native RTX measurements improve; Mac keeps its measured path. */
#else
        return 0;
#endif
    }();
    return mode;
}

unsigned long long g_meshRigidAttributeOffers=0,g_meshRigidAttributeHits=0;
unsigned long long g_meshRigidAttributeVerified=0,g_meshRigidAttributeBad=0;

void mesh_batch_dump(void) {
    printf("MESHATTRALPHASTREAM|enabled=%d|skipped=%llu|kept_uploads=%llu|kept_bytes=%llu\n",mesh_alpha_attributes_stream_enabled()?1:0,g_meshAlphaAttributesSkipped,g_meshAlphaKeptUploads,g_meshAlphaKeptBytes);
    printf("VEHICLEGLOWSINGLEPASS|enabled=%d|skipped=%llu|sharing=%d\n",
        mesh_vehicle_glow_single_pass()?1:0,g_meshSinglePassSkipped,g_meshGeometrySharing?1:0);
    printf("MESHRIGIDATTRIBUTES|offers=%llu|hits=%llu|verified=%llu|bad=%llu\n",
        g_meshRigidAttributeOffers,g_meshRigidAttributeHits,g_meshRigidAttributeVerified,g_meshRigidAttributeBad);
    printf("MESHEARLYCULL|tests=%llu|rejected=%llu|verified=%llu|bad=%llu\n",
        g_meshEarlyCullTests,g_meshEarlyCullRejected,g_meshEarlyCullVerified,g_meshEarlyCullBad);
    printf("MESHPERF|hits=%lu|uploads=%lu|culled=%lu|draws=%lu|class_skip=%lu|entries=%zu|bytes=%zu|pose_hits=%lu|pose_entries=%zu|pose_bytes=%zu|fragment_flushes=%lu|fragment_ranges=%lu|placed_promoted=%lu|imm_verts=%lu|upload_bytes=%llu\n",
      g_meshBatchHits,g_meshBatchUploads,g_meshBatchCulled,g_meshBatchDraws,g_meshClassSkipped,
      g_meshBatchCache.size(),g_meshBatchBytes,g_meshFrameHits,g_meshFrameCache.size(),g_meshFrameBytes,g_meshFragmentFlushes,g_meshFragmentRanges,g_meshPlacedPromoted,g_meshImmVerts,g_meshBatchUploadBytes);
    printf("HUDUPLOAD|uploads=%lu|skips=%lu|bytes=%lu\n",g_h6Uploads,g_h6UploadSkips,g_h6UploadBytes);
    hud_compose_dump();
    printf("MESHCACHE|misses=%lu|evictions=%lu|lru=%zu|admission_refused=%llu\n", g_meshBatchMisses, g_meshBatchEvictions, g_meshBatchLRU.size(),g_meshBatchAdmissionRefused);
    printf("MESHPOOL|active_stores=%zu|reserved_stores=%zu|reserved_bytes=%zu|fallbacks=%lu|trimmed=%lu\n",
      g_meshFrameNext,g_meshFrameStores.size(),g_meshFrameBytes,g_meshFrameFallbacks,g_meshFrameTrimmed);
    printf("MESHGEOMETRY|hits=%lu|vertices=%lu|uploads=%lu|poses=%zu|cpu_bytes=%zu"
      "|cap_bytes=%zu|requests=%llu|misses=%llu|refused=%llu|allocation_failures=%llu"
      "|materialized=%llu|released=%llu|lazy=%d|mode=%s|pressure=%d|pressure_activations=%llu|active_cap_bytes=%zu\n",
      g_meshGeometryHits,g_meshGeometryBuilds,g_meshGeometryUploads,g_meshGeometryKeys.size(),g_meshGeometryBytes,
      mesh_geometry_budget(),g_meshGeometryRequests,g_meshGeometryMisses,g_meshGeometryRefused,
      g_meshGeometryAllocationFailures,g_meshGeometryMaterialized,g_meshGeometryReleased,
      mesh_geometry_policy().lazy()?1:0,
      mesh_geometry_policy().mode==MESH_POSE_AUTO?"auto":mesh_geometry_policy().mode==MESH_POSE_EAGER?"eager":"lazy",
      mesh_geometry_policy().pressure?1:0,mesh_geometry_policy().activations,mesh_geometry_policy().cap());
    printf("MESHWINDDIRECT|draws=%llu|vertices=%llu|fallbacks=%llu|verified=%llu|mismatches=%llu|scratch_bytes=%zu\n",
      g_meshWindDirectDraws,g_meshWindDirectVertices,g_meshWindDirectFallbacks,
      g_meshWindDirectVerified,g_meshWindDirectMismatches,g_meshGeometryUpload.capacity()*sizeof(float));
    printf("MESHWINDDEPTH|draws=%llu|vertices=%llu|fallbacks=%llu|verified=%llu|mismatches=%llu\n",
      g_meshWindDepthDraws,g_meshWindDepthVertices,g_meshWindDepthFallbacks,
      g_meshWindDepthVerified,g_meshWindDepthMismatches);
    printf("MESHBAKESHARE|draws=%llu|vertices=%llu|stores=%llu|verified=%llu|mismatches=%llu\n",
      g_meshBakeShareDraws,g_meshBakeShareVertices,g_meshBakeShareStores,
      g_meshBakeShareVerified,g_meshBakeShareMismatches);
    mesh_wind_gpu_dump();
    printf("GLSHADOW|program|binds_skipped=%lu|queries_skipped=%lu|mismatches=%lu\n",
      g_glsProgramBindsSkipped,g_glsProgramQueriesSkipped,g_glsProgramMismatches);
    printf("MESHSETTLED|hits=%lu|entries=%zu|bytes=%zu|refused=%llu\n",g_meshSettledHits,g_meshSettled.size(),g_meshSettledBytes,g_meshSettledRefused);
    printf("FRAGMENTPREP|hits=%llu|builds=%llu|vertices=%llu|entries=%zu|bytes=%zu|draws_saved=%llu|packed_bytes=%llu|pack_scratch=%zu|pack_fallbacks=%llu|source_fallbacks=%llu|upload_bytes=%llu|full_bytes=%llu\n",g_meshPreparedHits,g_meshPreparedBuilds,g_meshPreparedVertices,g_meshPrepared.size(),g_meshPreparedBytes,g_meshFragmentDrawsSaved,g_meshFragmentPackedBytes,g_meshFragmentPacked.capacity(),g_meshFragmentPackFallbacks,g_meshPreparedFallbacks,g_meshFragmentUploadBytes,g_meshFragmentFullBytes);
    printf("FRAGMENTREUSE|inputs=%lu|streams=%lu|entries=%zu|bytes=%zu\n",g_meshFragmentInputHits,g_meshFragmentStreamHits,g_meshFragmentStores.size(),g_meshFragmentStoreBytes);
    printf("FRAGMENTREST|mode=%d|skips=%llu|tries=%llu|warm=%llu|missed=%llu|store_inputs=%llu|collected_bytes=%llu|still=%llu\n",
      mesh_fragment_rest_mode(),g_meshFragmentRestSkips,g_meshFragmentRestTries,g_meshFragmentRestWarm,
      g_meshFragmentRestMissed,g_meshFragmentStoreInputs,g_meshFragmentCollectedBytes,
      g_meshFragmentRestStill);
    printf("MESHGLOW|hits=%lu|builds=%lu|recolours=%lu|refused=%lu|entries=%zu|bytes=%zu\n",
      g_meshGlowHits,g_meshGlowBuilds,g_meshGlowRecolours,g_meshGlowRefused,g_meshGlowCache.size(),g_meshGlowBytes);
}

/* Script-only cap stress: empty ranges obey the entry bound, hot admission must
   not churn the current frame, and cold entries remain replaceable. */
bool mesh_batch_selftest() {
    mesh_batch_clear();
    for(unsigned i=0;i<9000;i++) {MeshKey k;mesh_batch_key(k,i);mesh_batch_keep(k,MeshBatchEntry());}
    MeshKey first,last;const unsigned a=0,b=8999;mesh_batch_key(first,a);mesh_batch_key(last,b);
    const bool protect=mesh_perf_switch("OPENCNC3D_MESH_HOT_ADMISSION");
    bool ok=g_meshBatchCache.size()==MESH_BATCH_MAX_ENTRIES && g_meshBatchLRU.size()==MESH_BATCH_MAX_ENTRIES
        && !!mesh_batch_kept_find(first)==protect && !!mesh_batch_kept_find(last)!=protect && g_meshBatchBytes==0;
    const unsigned serial=g_drawFrameSerial;g_drawFrameSerial+=3;
    if(protect) {
        mesh_batch_keep(last,MeshBatchEntry());
        ok=ok && mesh_batch_kept_find(last) && g_meshBatchCache.size()==MESH_BATCH_MAX_ENTRIES;
    }
    g_drawFrameSerial=serial;
    printf("MESHCAPTEST|%s|entries=%zu|bytes=%zu|evictions=%lu\n",ok?"ok":"failed",g_meshBatchCache.size(),g_meshBatchBytes,g_meshBatchEvictions);
    mesh_batch_clear();return ok;
}

/* ---------- mesh_prepared_draw.h ---------- */

unsigned long long g_meshPreparedDraws=0,g_meshPreparedDrawVertices=0;
unsigned long long g_meshPreparedDrawVerified=0,g_meshPreparedDrawBad=0;

/* ---------- mesh_prepared_bulk.h ---------- */

unsigned long long g_meshPreparedBulkDraws=0,g_meshPreparedBulkVertices=0;

/* ---------- mesh_prepared_draw.h ---------- */

bool mesh_prepared_draw(MeshBatch& output,const Pack& src,const PackMesh& mesh,
        MeshGeometryPose* geometry,size_t first,size_t last,int pass,bool depth,bool normals,bool hasX2,
        const float* extra,float cx,float cz,float ground,float lift,float rc,float rs,bool wob,
        float wsx,float wcx,float wsz,float wcz,float turyaw,float rotor,bool verify) {
    const auto* prepared=mesh_prepared_source(src,mesh,first,last,pass,depth,normals,hasX2,true,mesh_prepared_bulk_mode());
    if(!prepared||!prepared->compatible)return false;
    try {
#define MESH_PREPARED_DISPATCH(DEPTH,NORMALS) mesh_prepared_draw_dispatch<DEPTH,NORMALS>(output,src,mesh,geometry,*prepared,first,extra,cx,cz,ground,lift,rc,rs,wob,wsx,wcx,wsz,wcz,turyaw,rotor,verify,pass)
        if(depth)MESH_PREPARED_DISPATCH(true,false);
        else if(normals)MESH_PREPARED_DISPATCH(false,true);
        else MESH_PREPARED_DISPATCH(false,false);
#undef MESH_PREPARED_DISPATCH
        g_meshPreparedDraws++;g_meshPreparedDrawVertices+=output.vertices.size();return true;
    } catch(const std::bad_alloc&){return false;}
}

void mesh_prepared_draw_compare(const MeshBatch& original,const MeshBatch& fast,const char* name,int pass) {
    g_meshPreparedDrawVerified++;
    bool same=original.vertices.size()==fast.vertices.size()&&original.entry.runs.size()==fast.entry.runs.size()
        &&original.entry.uv==fast.entry.uv;
    if(same&&!original.vertices.empty())same=!memcmp(original.vertices.data(),fast.vertices.data(),original.vertices.size()*sizeof(MeshBatchVertex))
        &&!memcmp(original.entry.lo,fast.entry.lo,sizeof fast.entry.lo)&&!memcmp(original.entry.hi,fast.entry.hi,sizeof fast.entry.hi);
    for(size_t i=0;same&&i<original.entry.runs.size();i++) {
        const auto& a=original.entry.runs[i];const auto& b=fast.entry.runs[i];
        same=a.tex==b.tex&&a.wrap==b.wrap&&a.x2==b.x2&&a.first==b.first&&a.count==b.count;
    }
    if(!same){if(g_meshPreparedDrawBad<8)fprintf(stderr,"MESHPREPAREDDRAW|mismatch|mesh=%s|pass=%d|original=%zu|fast=%zu\n",name,pass,original.vertices.size(),fast.vertices.size());g_meshPreparedDrawBad++;}
}

/* ---------- mesh_depth_direct.h ---------- */

unsigned long long g_meshDepthFourBlocks=0;
unsigned long long g_meshDepthLoops=0,g_meshDepthDraws=0,g_meshDepthVertices=0;
unsigned long long g_meshDepthVerified=0,g_meshDepthBad=0,g_meshDepthFallbacks=0;

bool mesh_depth_direct_prepare(const Pack& src,const PackMesh& mesh,MeshGeometryPose& geometry,
        size_t first,size_t last,const float* extra,float cx,float cz,float ground,float lift,
        float rc,float rs,bool wob,float wsx,float wcx,float wsz,float wcz,bool verify,float* lo,float* hi) {
    const auto* source=mesh_prepared_source(src,mesh,first,last,MODE_OPAQUE,true,false,false,true);
    if(!source||!source->compatible||source->corners.empty()||source->corners.size()>16u*1024u*1024u/(3*sizeof(float)))return false;
    try {
        if(!mesh_perf_switch("OPENCNC3D_MESH_DEPTH_DIRECT_ALLOC_OK"))throw std::bad_alloc();
        g_meshGeometryUpload.resize(source->corners.size()*3);
#define DEPTH_FILL(EXTRA,WOB) mesh_depth_direct_fill<EXTRA,WOB>(mesh,*source,geometry,first,extra,cx,cz,ground,lift,rc,rs,wsx,wcx,wsz,wcz,verify,lo,hi)
        if(extra){if(wob)DEPTH_FILL(true,true);else DEPTH_FILL(true,false);}
        else{if(wob)DEPTH_FILL(false,true);else DEPTH_FILL(false,false);}
#undef DEPTH_FILL
        g_meshDepthLoops++;g_meshDepthVertices+=source->corners.size();return true;
    } catch(const std::bad_alloc&){return false;}
}

/* ---------- mesh_wind_gpu.h ---------- */

MWGPFNBEGINTF             mwg_glBeginTransformFeedback;
MWGPFNENDTF               mwg_glEndTransformFeedback;
MWGPFNBINDBUFFERBASE      mwg_glBindBufferBase;
MWGPFNTFVARYINGS          mwg_glTransformFeedbackVaryings;
MWGPFNBINDATTRIBLOCATION  mwg_glBindAttribLocation;
MWGPFNVERTEXATTRIBPOINTER mwg_glVertexAttribPointer;
MWGPFNVERTEXATTRIBARRAY   mwg_glEnableVertexAttribArray;
MWGPFNVERTEXATTRIBARRAY   mwg_glDisableVertexAttribArray;
unsigned g_meshWindGpuGeneration = 0;
unsigned long long g_meshWindGpuClock = 0;
int g_meshWindGpuMode = -1;
int g_meshWindGpuAuto = 0;
int g_meshWindGpuApple = 0;
int g_meshWindGpuNvidia = 0;
bool g_meshWindGpuTried = false, g_meshWindGpuReady = false;
bool g_meshWindGpuChecked = false;
const char* g_meshWindGpuWhy = "not asked yet";
GLuint g_meshWindGpuProgram = 0;
GLint g_meshWindGpuLoc[MWG_U_COUNT];
float g_meshWindGpuHeld[MWG_U_COUNT][4];
bool g_meshWindGpuHeldKnown[MWG_U_COUNT];
size_t g_meshWindGpuSourceBytes = 0;

unsigned long long g_meshWindGpuPoses = 0, g_meshWindGpuVertices = 0, g_meshWindGpuFallbacks = 0,
    g_meshWindGpuUnavailable = 0, g_meshWindGpuSourceBuilds = 0, g_meshWindGpuSourceHits = 0,
    g_meshWindGpuSourceEvictions = 0, g_meshWindGpuVerified = 0,
    g_meshWindGpuExact = 0, g_meshWindGpuDiffering = 0, g_meshWindGpuOutside = 0,
    g_meshWindGpuReadFailures = 0, g_meshWindGpuCheckFailures = 0, g_meshWindGpuSourceUploadBytes = 0;

long long g_meshWindGpuMaxUlp = 0;
double g_meshWindGpuMaxAbs = 0.0, g_meshWindGpuMaxSlack = 0.0;

int mesh_wind_gpu_mode()
{
    if (g_meshWindGpuMode < 0) {
        /* Asked with the context current: draw_mesh and the mesh dump both run there.
           macOS is decided by the build, not by the vendor string, because an Intel
           Mac's OpenGL reports the GPU's maker ("Intel Inc.", "ATI Technologies Inc.",
           "NVIDIA Corporation") where Apple silicon reports "Apple". */
        const char* vendor = (const char*)glGetString(GL_VENDOR);
        g_meshWindGpuNvidia = vendor && strstr(vendor, "NVIDIA") ? 1 : 0;
#if defined(__APPLE__)
        g_meshWindGpuApple = 1;
#endif
        const char* v = getenv("OPENCNC3D_MESH_WIND_GPU");
        if (v && *v) g_meshWindGpuMode = !strcmp(v, "0") ? 0 : !strcmp(v, "verify") ? 2 : 1;
        else {
            g_meshWindGpuAuto = 1;
            g_meshWindGpuMode = !g_meshWindGpuApple && g_meshWindGpuNvidia ? 1 : 0;
        }
    }
    return g_meshWindGpuMode;
}

void mesh_wind_gpu_drop(MeshWindGpuSource& s)
{
    if (gr_glDeleteBuffers) {
        if (s.input) gr_glDeleteBuffers(1, &s.input);
        if (s.corners) gr_glDeleteBuffers(1, &s.corners);
    }
    g_meshWindGpuSourceBytes -= s.bytes;
    s = MeshWindGpuSource();
}

/* The vertex program: draw_mesh's per-corner wind, fill, tree matrix, facing and
   placement, in its order (see the corner loop there). One input in, one world position
   out, captured by transform feedback. 0.0039215688593685627 is 1.0f/255.0f exactly. */
const char* MWG_VS =
    "#version 120\n"
    "attribute vec4 aPhase;\n"
    "attribute vec4 aWeight;\n"
    "uniform vec4 uMotion;\n"    /* lean, A1, B1, A2 */
    "uniform vec4 uMotion2;\n"   /* B2, wind x, wind z, flutter scale */
    "uniform vec4 uPlace;\n"     /* cx, cz, cos facing, sin facing */
    "uniform vec4 uLift;\n"      /* model scale, lift, ground, fill height */
    "uniform vec4 uRow0;\n"
    "uniform vec4 uRow1;\n"
    "uniform vec4 uRow2;\n"
    "uniform float uExtra;\n"    /* 1 when the tree's matrix applies */
    "varying vec3 vWorld;\n"
    "void main() {\n"
    "    float vx = gl_Vertex.x, vy = gl_Vertex.y, vz = gl_Vertex.z;\n"
    "    if (aWeight.y > 0.5) {\n"
    "        float amount = uMotion.x * gl_Vertex.w * 0.0039215688593685627;\n"
    "        float up = -0.6 * amount * amount;\n"
    "        if (aWeight.x != 0.0 && aWeight.z > 0.5)\n"
    "            up += uMotion2.w * aWeight.x * 0.0039215688593685627\n"
    "                * (uMotion.y * aPhase.y + uMotion.z * aPhase.x\n"
    "                   + 0.55 * (uMotion.w * aPhase.w + uMotion2.x * aPhase.z));\n"
    "        vx += uMotion2.y * amount;\n"
    "        vy += 1024.0 * up;\n"
    "        vz += uMotion2.z * amount;\n"
    "    }\n"
    "    if (vy > uLift.w) vy = uLift.w;\n"
    "    if (uExtra > 0.5) {\n"
    "        float bx = uRow0.x * vx + uRow0.y * vy + uRow0.z * vz + uRow0.w;\n"
    "        float by = uRow1.x * vx + uRow1.y * vy + uRow1.z * vz + uRow1.w;\n"
    "        float bz = uRow2.x * vx + uRow2.y * vy + uRow2.z * vz + uRow2.w;\n"
    "        vx = bx; vy = by; vz = bz;\n"
    "    }\n"
    "    float mx = vx * uPlace.z + vz * uPlace.w;\n"
    "    float mz = -vx * uPlace.w + vz * uPlace.z;\n"
    "    vWorld = vec3(uPlace.x + mx * uLift.x, vy * uLift.x + 0.0 + uLift.y + uLift.z,\n"
    "                  uPlace.y + mz * uLift.x);\n"
    "    gl_Position = vec4(0.0, 0.0, 0.0, 1.0);\n"
    "}\n";

bool mesh_wind_gpu_load()
{
    if (g_meshWindGpuTried) return g_meshWindGpuReady;
    g_meshWindGpuTried = true;
    if (!fx_gl_ready || !grass_buf_load()) {
        g_meshWindGpuWhy = "no shaders or no buffer objects";
    } else {
        /* Transform feedback is GL_EXT_transform_feedback on a 2.1 context (Apple's) and
           core from 3.0 (any current Windows driver). The listed extension's own
           spellings are asked for first; a 3.0 context without it is asked for the core
           names. */
        const char* ext = (const char*)glGetString(GL_EXTENSIONS);
        const char* at = ext ? strstr(ext, "GL_EXT_transform_feedback") : NULL;
        bool listed = at && (at[25] == ' ' || at[25] == 0);
        int major = 0, minor = 0;
        const char* ver = (const char*)glGetString(GL_VERSION);
        if (ver) sscanf(ver, "%d.%d", &major, &minor);
        if (!mesh_perf_switch("OPENCNC3D_MESH_WIND_GPU_LOAD_OK")) { listed = false; major = 0; }
        if (!listed && major < 3) {
            g_meshWindGpuWhy = "no transform feedback in this context";
        } else {
            const bool e = listed;
            mwg_glBeginTransformFeedback = (MWGPFNBEGINTF)mesh_wind_gpu_proc(
                e ? "glBeginTransformFeedbackEXT" : "glBeginTransformFeedback",
                e ? "glBeginTransformFeedback" : "glBeginTransformFeedbackEXT");
            mwg_glEndTransformFeedback = (MWGPFNENDTF)mesh_wind_gpu_proc(
                e ? "glEndTransformFeedbackEXT" : "glEndTransformFeedback",
                e ? "glEndTransformFeedback" : "glEndTransformFeedbackEXT");
            mwg_glBindBufferBase = (MWGPFNBINDBUFFERBASE)mesh_wind_gpu_proc(
                e ? "glBindBufferBaseEXT" : "glBindBufferBase",
                e ? "glBindBufferBase" : "glBindBufferBaseEXT");
            mwg_glTransformFeedbackVaryings = (MWGPFNTFVARYINGS)mesh_wind_gpu_proc(
                e ? "glTransformFeedbackVaryingsEXT" : "glTransformFeedbackVaryings",
                e ? "glTransformFeedbackVaryings" : "glTransformFeedbackVaryingsEXT");
            mwg_glBindAttribLocation = (MWGPFNBINDATTRIBLOCATION)mesh_wind_gpu_proc("glBindAttribLocation", "glBindAttribLocationARB");
            mwg_glVertexAttribPointer = (MWGPFNVERTEXATTRIBPOINTER)mesh_wind_gpu_proc("glVertexAttribPointer", "glVertexAttribPointerARB");
            mwg_glEnableVertexAttribArray = (MWGPFNVERTEXATTRIBARRAY)mesh_wind_gpu_proc("glEnableVertexAttribArray", "glEnableVertexAttribArrayARB");
            mwg_glDisableVertexAttribArray = (MWGPFNVERTEXATTRIBARRAY)mesh_wind_gpu_proc("glDisableVertexAttribArray", "glDisableVertexAttribArrayARB");
            if (!mwg_glBeginTransformFeedback || !mwg_glEndTransformFeedback || !mwg_glBindBufferBase
                || !mwg_glTransformFeedbackVaryings || !mwg_glBindAttribLocation || !mwg_glVertexAttribPointer
                || !mwg_glEnableVertexAttribArray || !mwg_glDisableVertexAttribArray) {
                g_meshWindGpuWhy = "a transform feedback or attribute entry point is not exported";
            } else {
                GLuint vs = fx_compile(GL_VERTEX_SHADER, MWG_VS, "tree wind");
                if (!vs) g_meshWindGpuWhy = "the wind program did not compile";
                else {
                    GLuint p = fx_glCreateProgram();
                    fx_glAttachShader(p, vs);
                    mwg_glBindAttribLocation(p, MWG_ATTR_PHASE, "aPhase");
                    mwg_glBindAttribLocation(p, MWG_ATTR_WEIGHT, "aWeight");
                    const FxGLchar* outs[1] = {
                        mesh_perf_switch("OPENCNC3D_MESH_WIND_GPU_LINK_OK") ? "vWorld" : "vNoSuchOutput" };
                    mwg_glTransformFeedbackVaryings(p, 1, outs, GL_INTERLEAVED_ATTRIBS_EXT);
                    fx_glLinkProgram(p);
                    GLint ok = 0;
                    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
                    fx_glDeleteShader(vs);
                    if (!ok) {
                        char log[2048]; GLsizei n = 0;
                        if (fx_glGetProgramInfoLog) fx_glGetProgramInfoLog(p, (GLsizei)sizeof log, &n, log);
                        log[n < (GLsizei)sizeof log ? n : (GLsizei)sizeof log - 1] = 0;
                        fprintf(stderr, "MESHWINDGPU|link|failed\n%s\n", log);
                        fx_glDeleteProgram(p);
                        g_meshWindGpuWhy = "the wind program did not link";
                    } else {
                        static const char* const names[MWG_U_COUNT] = {
                            "uMotion", "uMotion2", "uPlace", "uLift", "uRow0", "uRow1", "uRow2", "uExtra" };
                        for (int i = 0; i < MWG_U_COUNT; i++) {
                            g_meshWindGpuLoc[i] = fx_glGetUniformLocation(p, names[i]);
                            g_meshWindGpuHeldKnown[i] = false;
                        }
                        g_meshWindGpuProgram = p;
                        g_meshWindGpuReady = true;
                        g_meshWindGpuWhy = listed ? "GL_EXT_transform_feedback" : "core transform feedback";
                    }
                }
            }
        }
    }
    fprintf(stderr, "MESHWINDGPU|%s|%s\n", g_meshWindGpuReady ? "ready" : "unavailable", g_meshWindGpuWhy);
    return g_meshWindGpuReady;
}

void mesh_wind_gpu_uniform(int which, float a, float b, float c, float d)
{
    const GLint l = g_meshWindGpuLoc[which];
    if (l < 0) return;
    const float v[4] = { a, b, c, d };
    if (g_meshWindGpuHeldKnown[which] && !memcmp(g_meshWindGpuHeld[which], v, sizeof v)) return;
    memcpy(g_meshWindGpuHeld[which], v, sizeof v); g_meshWindGpuHeldKnown[which] = true;
    if (which == MWG_U_EXTRA) (fx_glUniform1f)(l, a);
    else (fx_glUniform4f)(l, a, b, c, d);
}

/* The card's copy of a source, sent the first time its key is asked for. The key is the
   CPU source's own (mesh_wind_unique_source): the mesh, its triangle, weight and phase
   storage, the range, the mode, the corner count, the deformation revision and the
   ground generation. */
MeshWindGpuSource* mesh_wind_gpu_source(const PackMesh& mesh, size_t first, size_t last,
                                               int pass, size_t count)
{
    if (g_meshWindGpuGeneration != g_groundGen) mesh_wind_gpu_release();
    MeshKey key;
    const uint64_t fields[13] = {
        (uint64_t)(uintptr_t)&mesh, (uint64_t)(uintptr_t)mesh.tris.data(), mesh.tris.size(),
        (uint64_t)(uintptr_t)mesh.sway.data(), mesh.sway.size(),
        (uint64_t)(uintptr_t)mesh.swayPh.data(), mesh.swayPh.size(),
        first, last, (uint64_t)(unsigned)pass, count, mesh.gpuPoseRevision, g_groundGen };
    key.append((const char*)fields, sizeof fields);
    auto found = g_meshWindGpuSources.find(key);
    if (found != g_meshWindGpuSources.end()) {
        found->second.used = ++g_meshWindGpuClock; g_meshWindGpuSourceHits++;
        return found->second.count == count ? &found->second : NULL;
    }
    const MeshWindUniquePrepared* prepared = mesh_wind_unique_source(mesh, first, last, pass, count);
    if (!prepared || prepared->corners.size() != count) return NULL;
    const size_t inputs = prepared->unique.size();
    if (!inputs || inputs > 0x7fffffffu || count > 0x7fffffffu) return NULL;
    const size_t inputBytes = inputs * sizeof(MeshWindGpuInput), cornerBytes = count * sizeof(uint32_t);
    if (inputBytes + cornerBytes > MWG_SOURCE_BYTES) return NULL;
    /* The table is bounded in entries and bytes; the source asked for least recently goes
       first, and only ever on a miss. */
    while (!g_meshWindGpuSources.empty()
           && (g_meshWindGpuSources.size() >= MWG_SOURCE_ENTRIES
               || g_meshWindGpuSourceBytes + inputBytes + cornerBytes > MWG_SOURCE_BYTES)) {
        auto oldest = g_meshWindGpuSources.begin();
        for (auto it = g_meshWindGpuSources.begin(); it != g_meshWindGpuSources.end(); ++it)
            if (it->second.used < oldest->second.used) oldest = it;
        mesh_wind_gpu_drop(oldest->second);
        g_meshWindGpuSources.erase(oldest);
        g_meshWindGpuSourceEvictions++;
    }
    std::vector<MeshWindGpuInput> records;
    try { records.resize(inputs); } catch (const std::bad_alloc&) { return NULL; }
    MeshWindGpuSource s;
    bool weighted = false;
    for (size_t i = 0; i < inputs; i++) {
        const MeshWindUniqueInput& in = prepared->unique[i];
        MeshWindGpuInput& r = records[i];
        r.rest[0] = in.position[0]; r.rest[1] = in.position[1]; r.rest[2] = in.position[2];
        r.rest[3] = in.weighted ? (float)in.weights[0] : 0.0f;
        for (int k = 0; k < 4; k++) r.phase[k] = in.phased ? in.phase[k] : 0.0f;
        r.weight[0] = in.weighted ? (float)in.weights[1] : 0.0f;
        r.weight[1] = in.weighted ? 1.0f : 0.0f;
        r.weight[2] = in.phased ? 1.0f : 0.0f;
        r.weight[3] = 0.0f;
        for (int k = 0; k < 3; k++) {
            if (!i || in.position[k] < s.lo[k]) s.lo[k] = in.position[k];
            if (!i || in.position[k] > s.hi[k]) s.hi[k] = in.position[k];
        }
        if (in.weighted) {
            weighted = true;
            s.w0max = std::max(s.w0max, (double)in.weights[0]);
            if (in.weights[1] && in.phased) {
                s.w1max = std::max(s.w1max, (double)in.weights[1]);
                s.qa = std::max(s.qa, sqrt((double)in.phase[0] * in.phase[0] + (double)in.phase[1] * in.phase[1]));
                s.qb = std::max(s.qb, sqrt((double)in.phase[2] * in.phase[2] + (double)in.phase[3] * in.phase[3]));
            }
        }
    }
    s.weighted = weighted;
    gr_glGenBuffers(1, &s.input); gr_glGenBuffers(1, &s.corners);
    if (!s.input || !s.corners) { mesh_wind_gpu_drop(s); return NULL; }
    /* Both stores are filled through the array target, which is the binding the state
       cache follows; an element buffer is only a store until it is bound as one. */
    const GLuint was = gls_array_binding();
    gr_glBindBuffer(GL_ARRAY_BUFFER, s.input);
    gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)inputBytes, records.data(), GL_STATIC_DRAW);
    bool ok = mesh_perf_switch("OPENCNC3D_MESH_WIND_GPU_SOURCE_OK") && mesh_store_holds(s.input, inputBytes, false);
    gr_glBindBuffer(GL_ARRAY_BUFFER, s.corners);
    gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)cornerBytes, prepared->corners.data(), GL_STATIC_DRAW);
    ok = ok && mesh_store_holds(s.corners, cornerBytes, false);
    gr_glBindBuffer(GL_ARRAY_BUFFER, was);
    s.inputs = inputs; s.count = count; s.bytes = inputBytes + cornerBytes;
    g_meshWindGpuSourceBytes += s.bytes;
    if (!ok) { mesh_wind_gpu_drop(s); return NULL; }
    s.used = ++g_meshWindGpuClock;
    g_meshWindGpuSourceBuilds++; g_meshWindGpuSourceUploadBytes += s.bytes;
    try {
        return &g_meshWindGpuSources.emplace(key, s).first->second;
    } catch (const std::bad_alloc&) { mesh_wind_gpu_drop(s); return NULL; }
}

/* The box every corner of this pose lies in, in world units, from the source's rest box
   and this draw's wind: the wind moves a corner across by at most the lean times the
   largest sway weight along the wind's bearing, down by the bough's dip, and up or down
   by the flutter's largest swing. Worked in double and padded by more than the float
   arithmetic of either path can stray. */
void mesh_wind_gpu_bounds(const MeshWindGpuSource& s, float cx, float cz, float rc, float rs,
        float ground, float ylift, float lean, float A1, float B1, float A2, float B2,
        float windX, float windZ, float flutter, float fillY, const float* extraMat,
        float* low, float* high)
{
    double lo[3], hi[3];
    for (int k = 0; k < 3; k++) { lo[k] = s.lo[k]; hi[k] = s.hi[k]; }
    if (s.weighted) {
        const double a = (double)lean * s.w0max / 255.0;
        const double aLo = std::min(0.0, a), aHi = std::max(0.0, a), aMax = fabs(a);
        const double dxa = (double)windX * aLo, dxb = (double)windX * aHi;
        const double dza = (double)windZ * aLo, dzb = (double)windZ * aHi;
        const double swing = fabs((double)flutter) * s.w1max / 255.0
            * (sqrt((double)A1 * A1 + (double)B1 * B1) * s.qa
               + 0.55 * sqrt((double)A2 * A2 + (double)B2 * B2) * s.qb);
        lo[0] += std::min(dxa, dxb); hi[0] += std::max(dxa, dxb);
        lo[2] += std::min(dza, dzb); hi[2] += std::max(dza, dzb);
        lo[1] += 1024.0 * (-0.6 * aMax * aMax - swing); hi[1] += 1024.0 * swing;
    }
    if (hi[1] > fillY) hi[1] = fillY;
    if (lo[1] > fillY) lo[1] = fillY;
    double c[3], h[3];
    for (int k = 0; k < 3; k++) {
        const double pad = 1e-3 + 1e-5 * std::max(fabs(lo[k]), fabs(hi[k]));
        c[k] = 0.5 * (lo[k] + hi[k]); h[k] = 0.5 * (hi[k] - lo[k]) + pad;
    }
    if (extraMat) {
        double c2[3], h2[3];
        for (int r = 0; r < 3; r++) {
            const float* m = &extraMat[r * 4];
            c2[r] = m[0] * c[0] + m[1] * c[1] + m[2] * c[2] + m[3];
            h2[r] = fabs((double)m[0]) * h[0] + fabs((double)m[1]) * h[1] + fabs((double)m[2]) * h[2];
            h2[r] += 1e-3 + 1e-5 * fabs(c2[r]);
        }
        memcpy(c, c2, sizeof c); memcpy(h, h2, sizeof h);
    }
    const double S = MODEL_SCALE, aS = fabs(S);
    const double wc[3] = { cx + S * (rc * c[0] + rs * c[2]), S * c[1] + ylift + ground,
                           cz + S * (-rs * c[0] + rc * c[2]) };
    const double wh[3] = { aS * (fabs((double)rc) * h[0] + fabs((double)rs) * h[2]), aS * h[1],
                           aS * (fabs((double)rs) * h[0] + fabs((double)rc) * h[2]) };
    for (int k = 0; k < 3; k++) {
        const double pad = 2e-4 + 1e-5 * (fabs(wc[k]) + wh[k]);
        low[k] = (float)(wc[k] - wh[k] - pad);
        high[k] = (float)(wc[k] + wh[k] + pad);
    }
}

/* The CPU's pose of the same draw against the card's, read back. Returns whether they
   agree to within `tolerance` world units (any NaN or infinity disagrees), and keeps the
   largest difference, in world units and in units of the last place, and how many
   corners of either fell outside the box the culling was given. */
bool mesh_wind_gpu_compare(GLuint vbo, size_t count, const float* box_lo, const float* box_hi,
        const PackMesh& mesh, size_t first, size_t last, int pass,
        float cx, float cz, float rc, float rs, float ground, float ylift,
        float lean, float A1, float B1, float A2, float B2, const float* extraMat, double tolerance)
{
    std::vector<float> card;
    try { card.resize(count * 3); } catch (const std::bad_alloc&) { g_meshWindGpuReadFailures++; return false; }
    if (!mesh_buffer_read(vbo, count * 3 * sizeof(float), card.data())) { g_meshWindGpuReadFailures++; return false; }
    float clo[3], chi[3];
    if (!mesh_wind_positions_prepared(mesh, first, last, pass, count, cx, cz, rc, rs, ground, ylift,
                                      lean, A1, B1, A2, B2, extraMat, clo, chi)
        || g_meshGeometryUpload.size() < count * 3) {
        g_meshWindGpuReadFailures++; return false;
    }
    const float* cpu = g_meshGeometryUpload.data();
    long long worstUlp = 0; double worstAbs = 0.0; unsigned long long differing = 0, outside = 0;
    bool finite = true;
    for (size_t v = 0; v < count; v++) {
        bool out = false;
        for (int k = 0; k < 3; k++) {
            const float a = cpu[v * 3 + k], b = card[v * 3 + k];
            if (!std::isfinite(a) || !std::isfinite(b)) { finite = false; continue; }
            if (memcmp(&a, &b, sizeof a)) differing++;
            const long long u = llabs(mesh_wind_gpu_ordered(a) - mesh_wind_gpu_ordered(b));
            worstUlp = std::max(worstUlp, u);
            worstAbs = std::max(worstAbs, fabs((double)a - (double)b));
            if (a < box_lo[k] || a > box_hi[k] || b < box_lo[k] || b > box_hi[k]) out = true;
        }
        if (out) outside++;
    }
    /* How much wider the box is than the CPU pose's own, on its loosest side. */
    for (int k = 0; k < 3; k++)
        g_meshWindGpuMaxSlack = std::max(g_meshWindGpuMaxSlack,
            std::max((double)box_hi[k] - chi[k], (double)clo[k] - box_lo[k]));
    g_meshWindGpuMaxUlp = std::max(g_meshWindGpuMaxUlp, worstUlp);
    g_meshWindGpuMaxAbs = std::max(g_meshWindGpuMaxAbs, worstAbs);
    g_meshWindGpuDiffering += differing; g_meshWindGpuOutside += outside;
    g_meshWindGpuVerified++;
    if (!differing && finite) g_meshWindGpuExact++;
    if ((!finite || outside) && g_meshWindGpuCheckFailures < 8)
        fprintf(stderr, "MESHWINDGPU|verify|mesh=%s|pass=%d|count=%zu|finite=%d|outside=%llu|max_abs=%.9g|max_ulp=%lld\n",
                mesh.name, pass, count, finite ? 1 : 0, outside, worstAbs, worstUlp);
    return finite && worstAbs <= tolerance;
}

/* Poses one draw on the card into a frame store and hands it to `geometry` with its
   box. False leaves `geometry` untouched, and the caller poses on the CPU as before. */
bool mesh_wind_gpu_pose(MeshGeometryPose& geometry, const PackMesh& mesh, size_t first, size_t last,
        int pass, size_t count, float cx, float cz, float rc, float rs, float ground, float ylift,
        float lean, float A1, float B1, float A2, float B2, const float* extraMat)
{
    if (!mesh_wind_gpu_wanted() || geometry.gpu || !count) return false;
    if (!mesh_wind_gpu_load()) { g_meshWindGpuUnavailable++; return false; }
    if (count > 64u * 1024u * 1024u / (3 * sizeof(float))) { g_meshWindGpuFallbacks++; return false; }
    MeshWindGpuSource* s = mesh_wind_gpu_source(mesh, first, last, pass, count);
    if (!s) { g_meshWindGpuFallbacks++; return false; }
    const size_t bytes = count * 3 * sizeof(float);
    const GLuint vbo = mesh_batch_frame_store(bytes);
    if (!vbo) { g_meshWindGpuFallbacks++; return false; }
    /* The client arrays and both buffer bindings are put back by the pop below, the
       array binding included, so the pose store is sized under the same push. A store the
       driver did not make is given back and the CPU poses this draw. */
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    gr_glBindBuffer(GL_ARRAY_BUFFER, vbo);
    gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)bytes, NULL, GL_STREAM_DRAW);
    if (!mesh_perf_switch("OPENCNC3D_MESH_WIND_GPU_STORE_OK") || !mesh_store_holds(vbo, bytes)) {
        mesh_frame_store_release(g_meshFrameStores[g_meshFrameNext - 1]);
        glPopClientAttrib();
        g_meshWindGpuFallbacks++; return false;
    }
    /* The frame's constants, by draw_mesh's own expressions. */
    const float windX = 1024.0f * sinf((114.086f + g_fx.tree3d_wind_dir - 183.21429f) * 0.0174532925f);
    const float windZ = -1024.0f * cosf((114.086f + g_fx.tree3d_wind_dir - 183.21429f) * 0.0174532925f);
    const float flutter = 0.007f * g_fx.tree3d_flutter / 0.07143f;

    GLint caller = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &caller);
    fx_glUseProgram(g_meshWindGpuProgram);
    mesh_wind_gpu_uniform(MWG_U_MOTION, lean, A1, B1, A2);
    mesh_wind_gpu_uniform(MWG_U_MOTION2, B2, windX, windZ, flutter);
    mesh_wind_gpu_uniform(MWG_U_PLACE, cx, cz, rc, rs);
    mesh_wind_gpu_uniform(MWG_U_LIFT, MODEL_SCALE, ylift, ground, g_meshFillY);
    if (extraMat) {
        mesh_wind_gpu_uniform(MWG_U_ROW0, extraMat[0], extraMat[1], extraMat[2], extraMat[3]);
        mesh_wind_gpu_uniform(MWG_U_ROW1, extraMat[4], extraMat[5], extraMat[6], extraMat[7]);
        mesh_wind_gpu_uniform(MWG_U_ROW2, extraMat[8], extraMat[9], extraMat[10], extraMat[11]);
    }
    mesh_wind_gpu_uniform(MWG_U_EXTRA, extraMat ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);

    gr_glBindBuffer(GL_ARRAY_BUFFER, s->input);
    glVertexPointer(4, GL_FLOAT, (GLsizei)sizeof(MeshWindGpuInput), (const void*)0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    mwg_glVertexAttribPointer(MWG_ATTR_PHASE, 4, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(MeshWindGpuInput),
                              (const void*)offsetof(MeshWindGpuInput, phase));
    mwg_glVertexAttribPointer(MWG_ATTR_WEIGHT, 4, GL_FLOAT, GL_FALSE, (GLsizei)sizeof(MeshWindGpuInput),
                              (const void*)offsetof(MeshWindGpuInput, weight));
    mwg_glEnableVertexAttribArray(MWG_ATTR_PHASE);
    mwg_glEnableVertexAttribArray(MWG_ATTR_WEIGHT);
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s->corners);
    glEnable(GL_RASTERIZER_DISCARD_EXT);
    mwg_glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, vbo);
    mwg_glBeginTransformFeedback(GL_POINTS);
    glDrawElements(GL_POINTS, (GLsizei)count, GL_UNSIGNED_INT, (const void*)0);
    mwg_glEndTransformFeedback();
    mwg_glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER_EXT, 0, 0);
    glDisable(GL_RASTERIZER_DISCARD_EXT);
    mwg_glDisableVertexAttribArray(MWG_ATTR_PHASE);
    mwg_glDisableVertexAttribArray(MWG_ATTR_WEIGHT);
    glPopClientAttrib();
    fx_glUseProgram((GLuint)caller);

    float lo[3], hi[3];
    mesh_wind_gpu_bounds(*s, cx, cz, rc, rs, ground, ylift, lean, A1, B1, A2, B2,
                         windX, windZ, flutter, g_meshFillY, extraMat, lo, hi);
    /* THE RUN'S FIRST POSE IS CHECKED against the CPU's, once, so a driver that claims
       transform feedback and writes something else is caught before a tree is drawn from
       it: the pose is then made on the CPU, and so is every later one. A thousandth of a
       cell is hundreds of times what the two paths' rounding differs by. */
    if (!g_meshWindGpuChecked || mesh_wind_gpu_mode() == 2) {
        const bool first_check = !g_meshWindGpuChecked;
        g_meshWindGpuChecked = true;
        const double tolerance = first_check && !mesh_perf_switch("OPENCNC3D_MESH_WIND_GPU_CHECK_OK") ? -1.0 : 1e-3;
        const bool agree = mesh_wind_gpu_compare(vbo, count, lo, hi, mesh, first, last, pass, cx, cz, rc, rs,
                                                 ground, ylift, lean, A1, B1, A2, B2, extraMat, tolerance);
        if (first_check && !agree) {
            fprintf(stderr, "MESHWINDGPU|unavailable|the first pose did not match the CPU's; posing on the CPU\n");
            g_meshWindGpuReady = false; g_meshWindGpuWhy = "the first pose did not match the CPU's";
            g_meshWindGpuCheckFailures++;
            g_meshWindGpuFallbacks++;
            return false;
        }
    }
    geometry.gpu = vbo; geometry.gpuCount = count;
    memcpy(geometry.lo, lo, sizeof lo); memcpy(geometry.hi, hi, sizeof hi); geometry.boundsValid = true;
    g_meshWindGpuPoses++; g_meshWindGpuVertices += count;
    return true;
}

void mesh_wind_gpu_dump()
{
    printf("MESHWINDGPU|mode=%d|auto=%d|apple=%d|nvidia=%d|ready=%d|poses=%llu|vertices=%llu|fallbacks=%llu|unavailable=%llu"
           "|sources=%llu|source_hits=%llu|source_evictions=%llu|source_entries=%zu|source_bytes=%zu"
           "|source_upload_bytes=%llu|verified=%llu|exact=%llu|differing_floats=%llu"
           "|max_ulp=%lld|max_abs_e9=%llu|max_slack_e6=%llu|outside=%llu|read_failures=%llu|check_failures=%llu\n",
           mesh_wind_gpu_mode(), g_meshWindGpuAuto, g_meshWindGpuApple, g_meshWindGpuNvidia, g_meshWindGpuReady ? 1 : 0, g_meshWindGpuPoses, g_meshWindGpuVertices,
           g_meshWindGpuFallbacks, g_meshWindGpuUnavailable, g_meshWindGpuSourceBuilds, g_meshWindGpuSourceHits,
           g_meshWindGpuSourceEvictions, g_meshWindGpuSources.size(), g_meshWindGpuSourceBytes,
           g_meshWindGpuSourceUploadBytes, g_meshWindGpuVerified, g_meshWindGpuExact, g_meshWindGpuDiffering,
           g_meshWindGpuMaxUlp, (unsigned long long)(g_meshWindGpuMaxAbs * 1e9 + 0.5),
           (unsigned long long)(g_meshWindGpuMaxSlack * 1e6 + 0.5), g_meshWindGpuOutside,
           g_meshWindGpuReadFailures, g_meshWindGpuCheckFailures);
    fflush(stdout);
}

/* ---------- mesh_direct_glow.h ---------- */

unsigned long long g_mdgOffers=0,g_mdgDraws=0,g_mdgVertices=0,g_mdgChecks=0,
    g_mdgBad=0,g_mdgRefused=0,g_mdgBuilds=0;
unsigned long long g_mdgDifferent[13]={};
GLuint g_mdgProgram=0,g_mdgFeedback=0,g_mdgReference=0;
bool g_mdgTried=false;
GLint g_mdgDirect=-1,g_mdgPlace=-1,g_mdgLift=-1,g_mdgExtra=-1,g_mdgRow[3]={-1,-1,-1};
MDGBegin mdg_begin;
MDGEnd mdg_end;
MDGBindBase mdg_bind_base;
MDGVary mdg_vary;
MDGRead mdg_read;
MDGGetIndexed mdg_get_indexed;

const char* MDG_VS=
    "#version 400 compatibility\n"
    "uniform int uDirect;uniform vec4 uPlace,uLift,uExtra,uRow0,uRow1,uRow2;uniform vec4 uAlpha[64];\n"
    "precise out vec3 vWorld;out vec2 vUV;out vec4 vColour,vClip;\n"
    "void main(){\n"
    "float vx=gl_Vertex.x,vy=gl_Vertex.y,vz=gl_Vertex.z;\n"
    "if(uDirect!=0){\n"
    "if(uExtra.x>0.5){\n"
    "float bx=uRow0.x*vx+uRow0.y*vy+uRow0.z*vz+uRow0.w;\n"
    "float by=uRow1.x*vx+uRow1.y*vy+uRow1.z*vz+uRow1.w;\n"
    "float bz=uRow2.x*vx+uRow2.y*vy+uRow2.z*vz+uRow2.w;vx=bx;vy=by;vz=bz;}\n"
    "float mx=vx*uPlace.z+vz*uPlace.w,mz=-vx*uPlace.w+vz*uPlace.z;\n"
    "vWorld=vec3(uPlace.x+mx*uLift.x,vy*uLift.x+0.0+uLift.y+uLift.z,uPlace.y+mz*uLift.x);\n"
    "int alpha=int(gl_Color.a*255.0+0.5);alpha=(alpha*int(uExtra.y))/255;\n"
    "vColour=vec4(gl_Color.rgb,uAlpha[alpha/4][alpha%4]);\n"
    "}else{vWorld=gl_Vertex.xyz;vColour=gl_Color;}\n"
    "vUV=gl_MultiTexCoord0.xy;gl_FrontColor=vColour;gl_BackColor=vColour;\n"
    "gl_FrontSecondaryColor=vec4(0.0);gl_BackSecondaryColor=vec4(0.0);\n"
    "gl_TexCoord[0]=gl_TextureMatrix[0]*gl_MultiTexCoord0;\n"
    "vec4 world=vec4(vWorld,1.0);gl_ClipVertex=gl_ModelViewMatrix*world;\n"
    "vClip=gl_ModelViewProjectionMatrix*world;gl_Position=vClip;}\n";

size_t g_mdgBytes=0;
unsigned g_mdgGeneration=0;

bool mesh_direct_glow_program() {
    if(g_mdgTried)return g_mdgProgram!=0;g_mdgTried=true;
    const char* version=(const char*)glGetString(GL_VERSION);int major=0;
    if(version)sscanf(version,"%d",&major);
    if(major<4||!fx_gl_ready||!mesh_perf_switch("OPENCNC3D_MESH_DIRECT_GLOW_LOAD_OK"))return false;
    mdg_begin=(MDGBegin)SDL_GL_GetProcAddress("glBeginTransformFeedback");
    mdg_end=(MDGEnd)SDL_GL_GetProcAddress("glEndTransformFeedback");
    mdg_bind_base=(MDGBindBase)SDL_GL_GetProcAddress("glBindBufferBase");
    mdg_vary=(MDGVary)SDL_GL_GetProcAddress("glTransformFeedbackVaryings");
    mdg_read=(MDGRead)SDL_GL_GetProcAddress("glGetBufferSubData");
    mdg_get_indexed=(MDGGetIndexed)SDL_GL_GetProcAddress("glGetIntegeri_v");
    if(!mdg_begin||!mdg_end||!mdg_bind_base||!mdg_vary||!mdg_read||!mdg_get_indexed)return false;
    GLuint vs=fx_compile(GL_VERTEX_SHADER,MDG_VS,"direct-wreck-glow");if(!vs)return false;
    GLuint p=fx_glCreateProgram();fx_glAttachShader(p,vs);
    const char* outputs[]={"vWorld","vUV","vColour","vClip"};mdg_vary(p,4,outputs,0x8C8C);
    fx_glLinkProgram(p);fx_glDeleteShader(vs);GLint ok=0;fx_glGetProgramiv(p,GL_LINK_STATUS,&ok);
    if(!ok){char log[2048]={};GLsizei n=0;fx_glGetProgramInfoLog(p,sizeof log-1,&n,log);fprintf(stderr,"MESHDIRECTGLOW|link-failed|%s\n",log);fx_glDeleteProgram(p);return false;}
    /* Match the UBYTE vertex attribute's correctly rounded normalization. A
       float reciprocal multiply gives some opacities one extra ULP on NVIDIA.
       Compute the exact 8-bit ratios in double and store their rounded floats
       once; the vertex stage selects the same value the original byte emitted. */
    GLint previous=0;glGetIntegerv(GL_CURRENT_PROGRAM,&previous);fx_glUseProgram(p);
    float alpha[256];for(int i=0;i<256;++i)alpha[i]=(float)((double)i/255.0);
    const GLint table=fx_glGetUniformLocation(p,"uAlpha");
    if(table<0){fx_glUseProgram((GLuint)previous);fx_glDeleteProgram(p);return false;}
    fx_glUniform4fv(table,64,alpha);fx_glUseProgram((GLuint)previous);
    g_mdgProgram=p;g_mdgDirect=fx_glGetUniformLocation(p,"uDirect");g_mdgPlace=fx_glGetUniformLocation(p,"uPlace");
    g_mdgLift=fx_glGetUniformLocation(p,"uLift");g_mdgExtra=fx_glGetUniformLocation(p,"uExtra");
    for(int i=0;i<3;++i){char name[16];snprintf(name,sizeof name,"uRow%d",i);g_mdgRow[i]=fx_glGetUniformLocation(p,name);}
    return true;
}

MdgSource* mdg_source(const Pack& src,const PackMesh& mesh,size_t first,size_t last,int pass,bool x2,
                            const MeshPreparedEntry& prepared) {
    if(g_mdgGeneration!=g_groundGen)mesh_direct_glow_sources_clear();
    MeshKey key;const void* data=mesh.tris.data();mesh_batch_key(key,data);mesh_batch_key(key,mesh.tris.size());
    mesh_batch_key(key,&src);mesh_batch_key(key,first);mesh_batch_key(key,last);mesh_batch_key(key,pass);mesh_batch_key(key,x2);
    auto found=g_mdgSources.find(key);
    if(found!=g_mdgSources.end()){found->second.used=g_drawFrameSerial;return &found->second;}
    const size_t bytes=prepared.flat.size()*sizeof(MeshBatchVertex)+prepared.runs.size()*sizeof(MeshBatchRun)+sizeof(MeshKey)+256;
    if(g_mdgSources.size()>=4096||bytes>32u*1024u*1024u-g_mdgBytes
        ||!mesh_perf_switch("OPENCNC3D_MESH_DIRECT_GLOW_SOURCE_OK"))return NULL;
    MdgSource fresh;fresh.bytes=bytes;fresh.used=g_drawFrameSerial;
    try {fresh.entry.runs=prepared.runs;}catch(const std::bad_alloc&){return NULL;}
    GLuint was=gls_array_binding();gr_glGenBuffers(1,&fresh.entry.vbo);gr_glBindBuffer(GL_ARRAY_BUFFER,fresh.entry.vbo);
    const size_t size=prepared.flat.size()*sizeof(MeshBatchVertex);
    gr_glBufferData(GL_ARRAY_BUFFER,(FxGLsizeiptr)size,prepared.flat.data(),GL_STATIC_DRAW);
    bool ok=mesh_store_holds(fresh.entry.vbo,size,false)&&mesh_perf_switch("OPENCNC3D_MESH_DIRECT_GLOW_STORE_OK");
    gr_glBindBuffer(GL_ARRAY_BUFFER,was);
    if(!ok){if(fresh.entry.vbo)gr_glDeleteBuffers(1,&fresh.entry.vbo);return NULL;}
    fresh.entry.bytes=size;fresh.entry.uv=prepared.uv;
    try {auto slot=g_mdgSources.emplace(key,std::move(fresh));g_mdgBytes+=bytes;++g_mdgBuilds;return &slot.first->second;}
    catch(const std::bad_alloc&){gr_glDeleteBuffers(1,&fresh.entry.vbo);return NULL;}
}

bool mdg_capture(GLuint input,size_t count,std::vector<MdgCheck>& output) {
    if(count>(16u*1024u*1024u)/sizeof(MdgCheck))return false;
    try {output.resize(count);}catch(const std::bad_alloc&){return false;}
    const size_t bytes=count*sizeof(MdgCheck);GLuint was=gls_array_binding();
    GLint general=0,indexed=0;glGetIntegerv(0x8C8F,&general);mdg_get_indexed(0x8C8F,0,&indexed);
    const bool discarded=glIsEnabled(0x8C89)==GL_TRUE;
    if(!g_mdgFeedback)gr_glGenBuffers(1,&g_mdgFeedback);
    gr_glBindBuffer(GL_ARRAY_BUFFER,g_mdgFeedback);gr_glBufferData(GL_ARRAY_BUFFER,(FxGLsizeiptr)bytes,NULL,GL_STREAM_DRAW);
    const bool ok=mesh_store_holds(g_mdgFeedback,bytes,false);
    if(ok){
        glPushAttrib(GL_CURRENT_BIT);glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        gr_glBindBuffer(GL_ARRAY_BUFFER,input);glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_COLOR_ARRAY);glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glVertexPointer(3,GL_FLOAT,sizeof(MeshBatchVertex),(void*)offsetof(MeshBatchVertex,p));
        glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(MeshBatchVertex),(void*)offsetof(MeshBatchVertex,c));
        glTexCoordPointer(2,GL_FLOAT,sizeof(MeshBatchVertex),(void*)offsetof(MeshBatchVertex,uv));
        glEnable(0x8C89);mdg_bind_base(0x8C8E,0,g_mdgFeedback);mdg_begin(GL_POINTS);glDrawArrays(GL_POINTS,0,(GLsizei)count);mdg_end();
        mdg_bind_base(0x8C8E,0,(GLuint)indexed);gr_glBindBuffer(0x8C8E,(GLuint)general);
        if(!discarded)glDisable(0x8C89);
        glPopClientAttrib();glPopAttrib();gr_glBindBuffer(GL_ARRAY_BUFFER,g_mdgFeedback);
        mdg_read(GL_ARRAY_BUFFER,0,(ptrdiff_t)bytes,output.data());
    }
    gr_glBindBuffer(GL_ARRAY_BUFFER,was);return ok;
}

bool mesh_direct_glow_draw(const Pack& src,const PackMesh& mesh,size_t first,size_t last,int pass,int house,
        bool x2,float cx,float cz,float rc,float rs,float ground,float lift,const float* extra,
        MeshDirectGlowWitness& witness) {
    ++g_mdgOffers;
    if(!mesh_direct_glow_program()){++g_mdgRefused;return false;}
    GLint caller=0;glGetIntegerv(GL_CURRENT_PROGRAM,&caller);
    if(caller||glIsEnabled(GL_LIGHTING)||glIsEnabled(GL_FOG)){++g_mdgRefused;return false;}
    const MeshPreparedEntry* prepared=mesh_prepared_source(src,mesh,first,last,pass,false,false,x2,false,true);
    if(!prepared||!prepared->compatible||prepared->flat.empty()||!prepared->boundsReady||!prepared->boundsFinite){++g_mdgRefused;return false;}
    MdgSource* source=mdg_source(src,mesh,first,last,pass,x2,*prepared);
    if(!source){++g_mdgRefused;return false;}
    float lo[3]={NAN,NAN,NAN},hi[3]={NAN,NAN,NAN};mesh_source_outside(mesh,cx,cz,ground,lift,rc,rs,extra,false,0,1,0,1,lo,hi,prepared->lo,prepared->hi);
    for(int k=0;k<3;++k)if(!std::isfinite(lo[k])||!std::isfinite(hi[k])){++g_mdgRefused;return false;}
    if(!mesh_early_replay(source->entry,src,mesh,first,last,pass,false,false,x2,extra,rc,rs,false,0,1,0,1,lo,hi,prepared)){++g_mdgRefused;return false;}
    fx_glUseProgram(g_mdgProgram);mdg_uniforms(cx,cz,rc,rs,ground,lift,extra);
    const size_t count=prepared->flat.size();
    if(mesh_direct_glow_mode()==2){witness.active=mdg_capture(source->entry.vbo,count,witness.gpu);fx_glUseProgram((GLuint)caller);return false;}
    mesh_batch_draw(source->entry,src,house,pass,false,false);
    fx_glUseProgram((GLuint)caller);
    ++g_mdgDraws;g_mdgVertices+=count;return true;
}

void mesh_direct_glow_compare(MeshDirectGlowWitness& witness,const MeshBatch& original) {
    if(!witness.active)return;
    ++g_mdgChecks;bool good=witness.gpu.size()==original.vertices.size();
    std::vector<MdgCheck> reference;
    if(good){
        const GLuint was=gls_array_binding();GLint caller=0;glGetIntegerv(GL_CURRENT_PROGRAM,&caller);
        if(!g_mdgReference)gr_glGenBuffers(1,&g_mdgReference);
        gr_glBindBuffer(GL_ARRAY_BUFFER,g_mdgReference);const size_t bytes=original.vertices.size()*sizeof(MeshBatchVertex);
        gr_glBufferData(GL_ARRAY_BUFFER,(FxGLsizeiptr)bytes,original.vertices.data(),GL_STREAM_DRAW);
        good=mesh_store_holds(g_mdgReference,bytes,false);
        if(good){fx_glUseProgram(g_mdgProgram);fx_glUniform1i(g_mdgDirect,0);good=mdg_capture(g_mdgReference,original.vertices.size(),reference);}
        fx_glUseProgram((GLuint)caller);gr_glBindBuffer(GL_ARRAY_BUFFER,was);
    }
    if(good)good=!memcmp(reference.data(),witness.gpu.data(),reference.size()*sizeof(MdgCheck));
    if(!good){
        if(reference.size()==witness.gpu.size())for(size_t i=0;i<reference.size();++i) {
            float a[13],b[13];memcpy(a,&reference[i],sizeof a);memcpy(b,&witness.gpu[i],sizeof b);
            for(int k=0;k<13;++k)if(memcmp(a+k,b+k,sizeof(float))) {
                ++g_mdgDifferent[k];
                if(g_mdgBad<4&&g_mdgDifferent[k]<5){unsigned ab,bb;memcpy(&ab,a+k,4);memcpy(&bb,b+k,4);
                    fprintf(stderr,"MESHDIRECTGLOW|difference|vertex=%zu|field=%d|old=%.9g|gpu=%.9g|old_bits=%08x|gpu_bits=%08x\n",i,k,a[k],b[k],ab,bb);}
            }
        }
        ++g_mdgBad;if(g_mdgBad<8)fprintf(stderr,"MESHDIRECTGLOW|mismatch|vertices=%zu\n",original.vertices.size());
    }
}
