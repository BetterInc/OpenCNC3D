/* Private diagnostic: draw rigid wreck glow from immutable local vertices.
   No transform-feedback work occurs in the fast path. The verifier captures the
   actual vertex outputs from both the new local source and the original CPU
   world-space stream and compares every byte; it renders the original path.
   Unsupported contexts, source effects and allocation failures retain that path. */
#ifndef CNC3D_MESH_DIRECT_GLOW_H
#define CNC3D_MESH_DIRECT_GLOW_H
inline int mesh_direct_glow_mode() {
    static const int mode=[](){const char* p=getenv("OPENCNC3D_MESH_DIRECT_GLOW");
#if defined(_WIN32)
        if(!p)return 1;
#endif
        return p&&!strcmp(p,"verify")?2:p&&strcmp(p,"0")?1:0;}();return mode;
}
extern unsigned long long g_mdgOffers,g_mdgDraws,g_mdgVertices,g_mdgChecks,
    g_mdgBad,g_mdgRefused,g_mdgBuilds;
extern unsigned long long g_mdgDifferent[13];
extern GLuint g_mdgProgram,g_mdgFeedback,g_mdgReference;
extern bool g_mdgTried;

extern GLint g_mdgDirect,g_mdgPlace,g_mdgLift,g_mdgExtra,g_mdgRow[3];
typedef void(APIENTRY* MDGBegin)(GLenum);
typedef void(APIENTRY* MDGEnd)();
typedef void(APIENTRY* MDGBindBase)(GLenum,GLuint,GLuint);
typedef void(APIENTRY* MDGVary)(GLuint,GLsizei,const char*const*,GLenum);
typedef void(APIENTRY* MDGRead)(GLenum,ptrdiff_t,ptrdiff_t,void*);
typedef void(APIENTRY* MDGGetIndexed)(GLenum,GLuint,GLint*);
extern MDGBegin mdg_begin;extern MDGEnd mdg_end;extern MDGBindBase mdg_bind_base;
extern MDGVary mdg_vary;extern MDGRead mdg_read;extern MDGGetIndexed mdg_get_indexed;
extern const char* MDG_VS;
struct MdgSource {MeshBatchEntry entry;size_t bytes=0;unsigned used=0;};
extern std::unordered_map<MeshKey,MdgSource,MeshKeyHash> g_mdgSources;
extern size_t g_mdgBytes;extern unsigned g_mdgGeneration;
struct MdgCheck {float p[3],uv[2],colour[4],clip[4];};
static_assert(sizeof(MdgCheck)==13*sizeof(float),"transform feedback layout");
struct MeshDirectGlowWitness {std::vector<MdgCheck> gpu;bool active=false;};
static void mesh_direct_glow_sources_clear() {
    if(gr_glDeleteBuffers)for(auto& p:g_mdgSources)if(p.second.entry.vbo)gr_glDeleteBuffers(1,&p.second.entry.vbo);
    g_mdgSources.clear();g_mdgBytes=0;g_mdgGeneration=g_groundGen;
    if(gr_glDeleteBuffers){if(g_mdgFeedback)gr_glDeleteBuffers(1,&g_mdgFeedback);if(g_mdgReference)gr_glDeleteBuffers(1,&g_mdgReference);}
    g_mdgFeedback=g_mdgReference=0;
}
static void mesh_direct_glow_clear() {
    mesh_direct_glow_sources_clear();
    if(g_mdgProgram&&fx_glDeleteProgram)fx_glDeleteProgram(g_mdgProgram);
    g_mdgProgram=0;g_mdgTried=false;
}
bool mesh_direct_glow_program();
static void mdg_uniforms(float cx,float cz,float rc,float rs,float ground,float lift,const float* extra) {
    fx_glUniform1i(g_mdgDirect,1);
    const float place[]={cx,cz,rc,rs},h[]={MODEL_SCALE,lift,ground,0},e[]={extra?1.0f:0.0f,(float)g_meshAlphaScale,0,0};
    fx_glUniform4fv(g_mdgPlace,1,place);fx_glUniform4fv(g_mdgLift,1,h);fx_glUniform4fv(g_mdgExtra,1,e);
    if(extra)for(int i=0;i<3;++i)fx_glUniform4fv(g_mdgRow[i],1,extra+i*4);
}
MdgSource* mdg_source(const Pack& src,const PackMesh& mesh,size_t first,size_t last,int pass,bool x2,
                            const MeshPreparedEntry& prepared);
bool mdg_capture(GLuint input,size_t count,std::vector<MdgCheck>& output);
bool mesh_direct_glow_draw(const Pack& src,const PackMesh& mesh,size_t first,size_t last,int pass,int house,
        bool x2,float cx,float cz,float rc,float rs,float ground,float lift,const float* extra,
        MeshDirectGlowWitness& witness);
void mesh_direct_glow_compare(MeshDirectGlowWitness& witness,const MeshBatch& original);
static void mesh_direct_glow_dump() {
    printf("MESHDIRECTGLOWDIFF");for(int i=0;i<13;++i)printf("|f%d=%llu",i,g_mdgDifferent[i]);puts("");
    printf("MESHDIRECTGLOW|mode=%d|program=%u|offers=%llu|draws=%llu|vertices=%llu|verified=%llu|bad=%llu|refused=%llu|builds=%llu|bytes=%zu\n",
        mesh_direct_glow_mode(),g_mdgProgram,g_mdgOffers,g_mdgDraws,g_mdgVertices,g_mdgChecks,g_mdgBad,g_mdgRefused,g_mdgBuilds,g_mdgBytes);
}
#endif
