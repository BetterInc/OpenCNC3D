/* ====================================================================================
 *  mesh_wind_gpu.h -- the remastered trees' wind, posed by the card.
 *
 *  A remastered tree sways by its PackMesh::sway weights (draw_mesh). Every frame each
 *  tree is posed once per mode it draws in (the opaque trunk and the cutout crown), and
 *  that pose is shared by every pass of the frame through the frame's geometry pose
 *  (MeshGeometryPose::gpu): the sun's depth, the picture, the ground normals and the
 *  bake all read one buffer of world positions. The pose used to be worked out on the
 *  CPU, corner by corner, and sent to the card: on a snowy Red Alert map about 960,000
 *  corners and 11.5 MB a frame, and on a Windows PC about 4 ms of the frame in the
 *  posing alone.
 *
 *  Here the card works it out. Each source (one mesh, one triangle range, one mode) is
 *  sent ONCE as its distinct corner inputs (rest position, the two weights, the four
 *  flutter phases: the same inputs mesh_wind_unique_prepare finds) plus the list that
 *  maps every drawn corner to its input. A pose is then one transform feedback draw: a
 *  vertex program runs the same arithmetic draw_mesh runs, in the same order, over those
 *  inputs, and writes the world positions straight into the frame's pose buffer, with
 *  the rasteriser switched off. Nothing else changes: the passes, their programs, the
 *  kept colour and texture stores and the draw order are exactly as before, so every
 *  pass still reads the one pose and they cannot disagree.
 *
 *  THE SAME ARITHMETIC, NOT THE SAME BITS. Every sine and cosine is still taken on the
 *  CPU, once per draw, and handed in; the vertex program does only the multiplies and
 *  adds, in draw_mesh's order. A card is free to fuse a multiply and an add, and so is
 *  the compiler that built the CPU path, so a position can differ in its last bits.
 *  OPENCNC3D_MESH_WIND_GPU=verify works out every pose on the CPU as well, reads the
 *  card's back and reports the largest difference (MESHWINDGPU|... in the mesh dump).
 *
 *  BOUNDS WITHOUT A READ BACK. The CPU pose measured its own box for culling. The card's
 *  pose is boxed instead from the source's rest box, widened by the most this frame's
 *  wind can move any corner (the weights' maxima and the wind's own values), then
 *  carried through the tree's matrix and its placement. A wider box can only cull less.
 *
 *  ANYTHING MISSING MEANS THE CPU PATH, never a half-posed tree: no transform feedback
 *  in the context, an entry point that does not resolve, a program that does not link,
 *  a store the driver did not make, or the first pose of the run not agreeing with the
 *  CPU's (checked once, read back once). The entry points are loaded here, on their own,
 *  and nothing in fx_gl_load waits on them, so a driver without them keeps Enhanced.
 *  The first pose's check is a guard against a driver that writes something else
 *  (nothing, garbage, another order), not a test of precision: it allows a thousandth of
 *  a cell. The precision is held by the verify mode, which gate G380 runs.
 *
 *  OPENCNC3D_MESH_WIND_GPU: 1 poses on the card, 0 keeps the CPU pose (exactly the
 *  pictures before this file), verify poses on the card and checks every pose. UNSET, the
 *  card poses only where it was measured to pay and checked to agree: NVIDIA's driver,
 *  on any system but macOS. Measured, with the sun's map in the frame profiler, on Red
 *  Alert's snow at 1920x1080 on a Windows PC with an NVIDIA card: the map fell from 8.5
 *  to 3.3 ms and the finished frame from 25.4 to 17.9 ms. Every build for macOS keeps
 *  the CPU pose unless asked, whatever the GPU: on Apple silicon each transform feedback
 *  draw between two ordinary draws costs about a tenth of a millisecond, more than the
 *  CPU's pose and upload cost there (the skirmish view's map rose from about 2.2 to about
 *  6.3 ms), and on an Intel Mac, whose OpenGL names the GPU's maker as its vendor, the
 *  card's pose has not been measured at all. Other drivers (AMD's, Intel's, Mesa's) keep
 *  the CPU pose for the same reason: not measured, not checked. The switch at 1 or
 *  verify still asks the card on any of them.
 *
 *  FAULTS ON PURPOSE, so every way back to the CPU can be run on a driver that never
 *  fails: OPENCNC3D_MESH_WIND_GPU_LOAD_OK=0 acts as a context without transform
 *  feedback, _LINK_OK=0 asks the driver to capture an output the program does not have
 *  (a real link failure), _SOURCE_OK=0 and _STORE_OK=0 treat a source store or a pose
 *  store as one the driver did not make, and _CHECK_OK=0 makes the run's first pose
 *  disagree with the CPU's. Each is read once, and each must leave the frame the switch
 *  at 0 draws, byte for byte.
 *
 *  STATE. Every bind goes through the state cache (gl_state_cache.h) and is put back:
 *  the client arrays by one push and pop of the vertex-array bit (the inputs ride on the
 *  vertex array and two generic attributes, 6 and 7, which alias no fixed-function
 *  array, so no current colour, normal or texture coordinate is disturbed), the bound
 *  program by the program shadow, and the rasteriser and the feedback buffer by hand.
 *  A pose can be asked for inside the ground-normal or bake pass (a tree first seen
 *  there), so the caller's program is always bound again before returning.
 *
 *  TIER 1: none of this exists there. The Win98 renderer has no trees that sway.
 * ==================================================================================== */
#ifndef OPENCNC3D_MESH_WIND_GPU_H
#define OPENCNC3D_MESH_WIND_GPU_H

#ifndef GL_TRANSFORM_FEEDBACK_BUFFER_EXT
#define GL_TRANSFORM_FEEDBACK_BUFFER_EXT  0x8C8E
#endif
#ifndef GL_INTERLEAVED_ATTRIBS_EXT
#define GL_INTERLEAVED_ATTRIBS_EXT        0x8C8C
#endif
#ifndef GL_RASTERIZER_DISCARD_EXT
#define GL_RASTERIZER_DISCARD_EXT         0x8C89
#endif
#ifndef GL_STREAM_DRAW
#define GL_STREAM_DRAW                    0x88E0
#endif

typedef void (APIENTRY *MWGPFNBEGINTF)(GLenum);
typedef void (APIENTRY *MWGPFNENDTF)(void);
typedef void (APIENTRY *MWGPFNBINDBUFFERBASE)(GLenum, GLuint, GLuint);
typedef void (APIENTRY *MWGPFNTFVARYINGS)(GLuint, GLsizei, const FxGLchar* const*, GLenum);
typedef void (APIENTRY *MWGPFNBINDATTRIBLOCATION)(GLuint, GLuint, const FxGLchar*);
typedef void (APIENTRY *MWGPFNVERTEXATTRIBPOINTER)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
typedef void (APIENTRY *MWGPFNVERTEXATTRIBARRAY)(GLuint);

extern MWGPFNBEGINTF             mwg_glBeginTransformFeedback;
extern MWGPFNENDTF               mwg_glEndTransformFeedback;
extern MWGPFNBINDBUFFERBASE      mwg_glBindBufferBase;
extern MWGPFNTFVARYINGS          mwg_glTransformFeedbackVaryings;
extern MWGPFNBINDATTRIBLOCATION  mwg_glBindAttribLocation;
extern MWGPFNVERTEXATTRIBPOINTER mwg_glVertexAttribPointer;
extern MWGPFNVERTEXATTRIBARRAY   mwg_glEnableVertexAttribArray;
extern MWGPFNVERTEXATTRIBARRAY   mwg_glDisableVertexAttribArray;

/* The two generic attributes. 6 and 7 are the pair no fixed-function array aliases on
   drivers that alias at all (0 is the position, 2 the normal, 3 the colour, 8 and up
   the texture coordinates). */
enum { MWG_ATTR_PHASE = 6, MWG_ATTR_WEIGHT = 7 };

/* One distinct corner input on the card: 48 bytes.
     0  rest x, y, z and the sway weight (0..255, a whole number)   the vertex array
    16  the flutter phases: sin ph, cos ph, sin 1.7ph, cos 1.7ph    attribute 6
    32  the flutter weight (0..255), weighted, phased, unused       attribute 7 */
struct MeshWindGpuInput { float rest[4], phase[4], weight[4]; };
static_assert(sizeof(MeshWindGpuInput) == 48, "the card's input record is 48 bytes");

/* A source on the card: its inputs, the corner list, and what bounds the wind can move it
   to (the rest box in mesh units, the largest weights, the largest length of each phase
   pair). Kept by the same key the CPU's prepared sources use (mesh_wind_unique_source),
   in a table of its own: a source the CPU's four-way sets push out is still on the card,
   so a tree is never sent twice because of where its key happened to hash. */
struct MeshWindGpuSource {
    GLuint input = 0, corners = 0;
    size_t inputs = 0, count = 0, bytes = 0;
    unsigned long long used = 0;
    double lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    double w0max = 0, w1max = 0, qa = 0, qb = 0;
    bool weighted = false;
};
extern std::unordered_map<MeshKey, MeshWindGpuSource, MeshKeyHash> g_meshWindGpuSources;
extern unsigned g_meshWindGpuGeneration;
extern unsigned long long g_meshWindGpuClock;
enum { MWG_SOURCE_ENTRIES = 512 };
static const size_t MWG_SOURCE_BYTES = 32u * 1024u * 1024u;

extern int g_meshWindGpuMode;          /* 0 off, 1 on, 2 verify */
extern int g_meshWindGpuAuto;           /* the switch was unset and the driver chose */
extern int g_meshWindGpuApple;          /* a build for macOS: Apple's OpenGL, whatever the GPU */
extern int g_meshWindGpuNvidia;         /* the context's vendor is NVIDIA */
extern bool g_meshWindGpuTried, g_meshWindGpuReady;
extern bool g_meshWindGpuChecked;   /* the run's first pose was compared */
extern const char* g_meshWindGpuWhy;
extern GLuint g_meshWindGpuProgram;
enum { MWG_U_MOTION, MWG_U_MOTION2, MWG_U_PLACE, MWG_U_LIFT, MWG_U_ROW0, MWG_U_ROW1, MWG_U_ROW2,
       MWG_U_EXTRA, MWG_U_COUNT };
extern GLint g_meshWindGpuLoc[MWG_U_COUNT];
/* The values this file last gave its own program. Nothing else sets them, so a value
   already held is not sent again (one tree's matrix, the frame's wind). */
extern float g_meshWindGpuHeld[MWG_U_COUNT][4];
extern bool g_meshWindGpuHeldKnown[MWG_U_COUNT];
extern size_t g_meshWindGpuSourceBytes;
extern unsigned long long g_meshWindGpuPoses, g_meshWindGpuVertices, g_meshWindGpuFallbacks,
    g_meshWindGpuUnavailable, g_meshWindGpuSourceBuilds, g_meshWindGpuSourceHits,
    g_meshWindGpuSourceEvictions, g_meshWindGpuVerified,
    g_meshWindGpuExact, g_meshWindGpuDiffering, g_meshWindGpuOutside,
    g_meshWindGpuReadFailures, g_meshWindGpuCheckFailures, g_meshWindGpuSourceUploadBytes;
extern long long g_meshWindGpuMaxUlp;
extern double g_meshWindGpuMaxAbs, g_meshWindGpuMaxSlack;

int mesh_wind_gpu_mode();
/* The card is asked only when the switch is on and the CPU path's own verifier is not
   running: that verifier compares the full loop with the CPU pose, which it needs. */
static bool mesh_wind_gpu_wanted()
{
    return mesh_wind_gpu_mode() != 0 && !mesh_wind_direct_verify_enabled();
}

void mesh_wind_gpu_drop(MeshWindGpuSource& s);
static void mesh_wind_gpu_release()
{
    for (auto& e : g_meshWindGpuSources) mesh_wind_gpu_drop(e.second);
    g_meshWindGpuSources.clear();
    g_meshWindGpuSourceBytes = 0;
    g_meshWindGpuGeneration = g_groundGen;
}

extern const char* MWG_VS;

static void* mesh_wind_gpu_proc(const char* first, const char* second)
{
    void* p = SDL_GL_GetProcAddress(first);
    if (!p && second) p = SDL_GL_GetProcAddress(second);
    return p;
}

bool mesh_wind_gpu_load();

void mesh_wind_gpu_uniform(int which, float a, float b, float c, float d);

MeshWindGpuSource* mesh_wind_gpu_source(const PackMesh& mesh, size_t first, size_t last,
                                               int pass, size_t count);

void mesh_wind_gpu_bounds(const MeshWindGpuSource& s, float cx, float cz, float rc, float rs,
        float ground, float ylift, float lean, float A1, float B1, float A2, float B2,
        float windX, float windZ, float flutter, float fillY, const float* extraMat,
        float* low, float* high);

/* Floats in an order where neighbours are one apart, for a distance in units of the
   last place. +0 and -0 are both 0. */
static long long mesh_wind_gpu_ordered(float f)
{
    int32_t i; memcpy(&i, &f, sizeof i);
    return i >= 0 ? (long long)i : (long long)INT32_MIN - (long long)i;
}

bool mesh_wind_gpu_compare(GLuint vbo, size_t count, const float* box_lo, const float* box_hi,
        const PackMesh& mesh, size_t first, size_t last, int pass,
        float cx, float cz, float rc, float rs, float ground, float ylift,
        float lean, float A1, float B1, float A2, float B2, const float* extraMat, double tolerance);

bool mesh_wind_gpu_pose(MeshGeometryPose& geometry, const PackMesh& mesh, size_t first, size_t last,
        int pass, size_t count, float cx, float cz, float rc, float rs, float ground, float ylift,
        float lean, float A1, float B1, float A2, float B2, const float* extraMat);

#endif
