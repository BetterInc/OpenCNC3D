/* Exact reuse of a completed skin across frames. This does not infer that a body
   is asleep: only the complete skin input matching bit for bit can reuse it.
   The pose arithmetic, animation clock, draw ordering and per-draw material stay
   in the original callers. A moving or newly cut body immediately misses.

   The persistent CPU data and VBO data each stay below 16 MiB/128 records. Two
   fixed observation banks use 1 MiB of key storage in total, with 128 observations
   and at most 1024 floats per key. Larger keys keep the ordinary frame cache.
   Record addresses remain stable throughout a frame: admission and eviction
   happen only after all previous frame references have been released. */
#ifndef OPENCNC3D_M3_REST_H
#define OPENCNC3D_M3_REST_H
#include <array>
#include <list>
#include <new>
#include <unordered_map>

static const size_t M3_REST_BYTES = 16u * 1024u * 1024u;
static const size_t M3_REST_RECORDS = 128;
static const size_t M3_REST_KEY_FLOATS = 1024;
static const size_t M3_REST_OBSERVATIONS = 128;
static const size_t M3_REST_SEEN_SLOTS = 256;

struct M3RestPose {
    const M3Model* m;
    M3PoseModelStamp stamp;
    unsigned nv, hash;
    std::vector<float> key, out;
    GLuint vbo;
    bool gpuTried;
    unsigned long long lastFrame;
    size_t bytes;
    M3RestPose() : m(0), nv(0), hash(0), vbo(0), gpuTried(false), lastFrame(0), bytes(0) {}
};
struct M3RestObserved {
    const M3Model* m;
    M3PoseModelStamp stamp;
    unsigned nv, nkey, hash;
    float key[M3_REST_KEY_FLOATS];
};
typedef std::list<M3RestPose> M3RestList;
typedef std::unordered_multimap<unsigned, M3RestList::iterator> M3RestMap;
extern M3RestList g_m3Rest;
extern M3RestMap g_m3RestMap;
extern std::array<M3RestObserved, M3_REST_OBSERVATIONS> g_m3RestSeen[2];
extern std::array<int, M3_REST_SEEN_SLOTS> g_m3RestSeenTab;
extern size_t g_m3RestSeenCount;
extern unsigned g_m3RestSeenBank;
extern size_t g_m3RestBytes, g_m3RestGpuBytes;
extern unsigned long long g_m3RestFrame;
extern unsigned g_m3RestHits, g_m3RestUploads, g_m3RestGpuDraws;
extern unsigned g_m3RestAdmit, g_m3RestEvict;

bool m3_rest_on(void);

static bool m3_rest_model_live(const M3Model* m, const M3PoseModelStamp& stamp)
{
    /* Do not dereference a model pointer until it is known to remain loaded. */
    for (size_t i = 0; i < g_m3.size(); i++)
        if (&g_m3[i] == m) return m3_pose_model_stamp(g_m3[i]) == stamp;
    return false;
}

M3RestMap::iterator m3_rest_lookup(const M3Model* m, const M3PoseModelStamp& stamp,
                                        size_t nv, const float* key, size_t nkey, unsigned hash);

M3RestPose* m3_rest_find(const M3Model* m, const M3PoseModelStamp& stamp,
                               size_t nv, const float* key, size_t nkey, unsigned hash);

void m3_rest_drop(M3RestList::iterator p);

void m3_rest_free(void);

bool m3_rest_seen_before(const M3PoseEnt& e);

void m3_rest_admit(const M3PoseEnt& e);

void m3_rest_frame(void);

GLuint m3_rest_gpu(M3RestPose& p);

static void m3_rest_dump(void)
{
    printf("M3REST|enabled=%d|entries=%lu|bytes=%lu|gpubytes=%lu|observed=%lu|hits=%u|uploads=%u|gpudraws=%u|admit=%u|evict=%u\n",
           m3_rest_on() ? 1 : 0, (unsigned long)g_m3Rest.size(), (unsigned long)g_m3RestBytes,
           (unsigned long)g_m3RestGpuBytes, (unsigned long)g_m3RestSeenCount, g_m3RestHits,
           g_m3RestUploads, g_m3RestGpuDraws, g_m3RestAdmit, g_m3RestEvict);
}
#endif
