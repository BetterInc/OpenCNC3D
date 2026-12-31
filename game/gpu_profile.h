/* Optional GPU timestamps, independent of CPU submission timing. Eight frames of
   query storage; unavailable results are skipped, never waited for. No glFinish.
   ARB_timer_query is optional and missing support leaves gameplay untouched. */
#ifndef OPENCNC3D_GPU_PROFILE_H
#define OPENCNC3D_GPU_PROFILE_H
#ifndef GL_TIMESTAMP
#define GL_TIMESTAMP 0x8E28
#endif
#ifndef GL_QUERY_RESULT
#define GL_QUERY_RESULT 0x8866
#define GL_QUERY_RESULT_AVAILABLE 0x8867
#endif
struct GpuProfileFrame { GLuint query[64]={}; const char* names[64]={}; int n=0; bool pending=false; unsigned frame=0; };
extern GpuProfileFrame g_gpFrames[8];
extern void (APIENTRY *gp_gen)(GLsizei,GLuint*);
extern void (APIENTRY *gp_delete)(GLsizei,const GLuint*);
extern void (APIENTRY *gp_counter)(GLuint,GLenum);
extern void (APIENTRY *gp_available)(GLuint,GLenum,GLint*);
extern void (APIENTRY *gp_result)(GLuint,GLenum,unsigned long long*);
extern int g_gpOn,g_gpCurrent;
extern bool g_gpDropFrame;
extern unsigned g_gpFrame,g_gpSamples,g_gpSkipped;
extern std::map<std::string,double> g_gpSum;
static void gpu_prof_report() {
    if(!g_gpSamples)return;
    printf("GPUFRAMEPROF|frames=%u|skipped=%u",g_gpSamples,g_gpSkipped);
    for(const auto& p:g_gpSum)printf("|%s=%.3f",p.first.c_str(),p.second/g_gpSamples);
    printf("\n");g_gpSum.clear();g_gpSamples=0;g_gpSkipped=0;
}
void gpu_prof_collect(bool flush=false);
void gpu_prof_mark(const char* name);
static void gpu_prof_end() {
    if(g_gpOn!=1)return;
    if(g_gpCurrent>=0) {auto& f=g_gpFrames[g_gpCurrent];f.pending=f.n>1;g_gpCurrent=-1;}
    else g_gpSkipped++;
    g_gpDropFrame=false;g_gpFrame++;
}
static void gpu_prof_reset() {
    if(g_gpOn==1){gpu_prof_collect(true);for(auto& f:g_gpFrames)if(f.query[0])gp_delete(64,f.query);}
    for(auto& f:g_gpFrames)f=GpuProfileFrame();g_gpCurrent=-1;g_gpFrame=0;g_gpDropFrame=false;
    g_gpSum.clear();g_gpSamples=g_gpSkipped=0;g_gpOn=-1;
}
#endif
