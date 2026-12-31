/* Opt-in bounded live-loop telemetry. CPU wall times include driver waits;
   asynchronous GPU spans are completion intervals, not GPU utilization.
   No per-frame output, glFinish, present-policy change, or visible UI. */
#ifndef OPENCNC3D_PERF_TRACE_H
#define OPENCNC3D_PERF_TRACE_H
#include <vector>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <errno.h>
#ifndef O_BINARY
#define O_BINARY 0
#endif
#ifndef GL_TIMESTAMP
#define GL_TIMESTAMP 0x8E28
#endif
#ifndef GL_QUERY_COUNTER_BITS
#define GL_QUERY_COUNTER_BITS 0x8864
#endif
#ifndef GL_QUERY_RESULT
#define GL_QUERY_RESULT 0x8866
#endif
#ifndef GL_QUERY_RESULT_AVAILABLE
#define GL_QUERY_RESULT_AVAILABLE 0x8867
#endif
/* Room for every section a frame marks, the frame profiler's own count. A name past the
   end is not recorded, and its time then lands in the next section that is, so the trace
   says so once on stderr when the table fills. */
#define PERFTRACE_SECTIONS 64
struct PerfTraceRow {
    Uint64 id=0, begin=0, events=0, tick0=0, tick1=0, draw0=0, draw1=0, overlay1=0, swap1=0, end=0;
    Uint64 sim=0, refresh=0, extra[48]={}, section[PERFTRACE_SECTIONS]={};
    double gpuMs=-1.0;
    int tickBefore=0,tickAfter=0,paused=0,options=0,held=0,objects=0,w=0,h=0;
    int requested=0,returned=0,display=0,hz=0,mode=0,terrain=0,infantry=0,trees=0,tiberium=0,water=0,bilinear=0;
    Uint32 windowFlags=0;
    int engineFrame=0,simTicks=0,shroud=0;float camX=0,camZ=0,distance=0,zoom=0,alpha=0;
};
/* Null hooks preserve the opt-in legacy capture and normal runtime behavior.
   Only the dedicated frontend activates the permanent worker. */
struct PerfTraceHooks {
 bool (*enabled)()=NULL; void (*beginSession)(SDL_Window*,unsigned)=NULL;
 void (*beginFrame)()=NULL; void (*section)(const char*,size_t)=NULL;
 void (*frame)(const PerfTraceRow&,unsigned)=NULL; void (*gpu)(const PerfTraceRow&,unsigned)=NULL;
 void (*endSession)(unsigned)=NULL;
};
extern PerfTraceHooks g_perfTraceHooks;
struct PerfTraceQuery { GLuint q[2]={}; Uint64 id=0; size_t slot=0; bool pending=false; };
struct PerfTraceState {
    bool enabled=false,active=false,checked=false,permanent=false; unsigned session=0;
    char rootPath[1024]={},path[1100]={},columns[2048]={};
    const char* sections[PERFTRACE_SECTIONS]={}; size_t sectionCount=0; Uint64 sectionLast=0;
    bool sectionsFull=false;
    size_t extraCount=0,next=0,count=0;
    Uint64 freq=0,origin=0,serial=0,dropped=0,cancelled=0;
    int requested=0,returned=0,display=-99,hz=0,gpuState=0,currentQuery=-1,lastW=0,lastH=0; Uint32 lastFlags=0;
    std::vector<PerfTraceRow> rows;
    PerfTraceQuery queries[32];
    PerfTraceRow current;
    void (APIENTRY *gen)(GLsizei,GLuint*)=NULL;
    void (APIENTRY *del)(GLsizei,const GLuint*)=NULL;
    void (APIENTRY *stamp)(GLuint,GLenum)=NULL;
    void (APIENTRY *available)(GLuint,GLenum,GLint*)=NULL;
    void (APIENTRY *queryInfo)(GLenum,GLenum,GLint*)=NULL;
    void (APIENTRY *result)(GLuint,GLenum,unsigned long long*)=NULL;
};
extern PerfTraceState g_perfTrace;
static const size_t PERFTRACE_CAPACITY=(16u*1024u*1024u/sizeof(PerfTraceRow)<16384u)
    ?16u*1024u*1024u/sizeof(PerfTraceRow):16384u;
static bool perf_trace_enabled() { return g_perfTrace.enabled; }
static bool perf_trace_frame_active() { return g_perfTrace.active; }
static void perf_trace_cancel_frame() {
    if(!g_perfTrace.active)return;
    g_perfTrace.active=false;g_perfTrace.cancelled++;
}
static Uint64 perf_trace_now() { return g_perfTrace.enabled?SDL_GetPerformanceCounter():0; }
static void perf_trace_add_sim(Uint64 t) {
    if(g_perfTrace.active&&t)g_perfTrace.current.sim+=SDL_GetPerformanceCounter()-t;
}
static void perf_trace_add_refresh(Uint64 t) {
    if(g_perfTrace.active&&t)g_perfTrace.current.refresh+=SDL_GetPerformanceCounter()-t;
}
void perf_trace_extra(const char* columns,const Uint64* values,size_t n);
void perf_trace_gpu_collect();
void perf_trace_gpu_init();
static void perf_trace_swap_state(int requested,int returned) {
    g_perfTrace.requested=requested;g_perfTrace.returned=returned;
}
void perf_trace_begin_session(SDL_Window* win);
void perf_trace_begin_frame(int ticks);
void perf_trace_section(const char* name);
static void perf_trace_events_end() {if(g_perfTrace.active)g_perfTrace.current.events=SDL_GetPerformanceCounter();}
static void perf_trace_tick_begin() {if(g_perfTrace.active)g_perfTrace.current.tick0=SDL_GetPerformanceCounter();}
static void perf_trace_tick_end() {if(g_perfTrace.active)g_perfTrace.current.tick1=SDL_GetPerformanceCounter();}
void perf_trace_draw_begin();
static void perf_trace_draw_end() {if(g_perfTrace.active)g_perfTrace.current.draw1=SDL_GetPerformanceCounter();}
static void perf_trace_swap_begin() {
    if(!g_perfTrace.active)return;
    if(g_perfTrace.currentQuery>=0) {
        auto& q=g_perfTrace.queries[g_perfTrace.currentQuery];g_perfTrace.stamp(q.q[1],GL_TIMESTAMP);q.pending=true;
    }
    g_perfTrace.current.overlay1=SDL_GetPerformanceCounter();
}
static void perf_trace_swap_end() {if(g_perfTrace.active)g_perfTrace.current.swap1=SDL_GetPerformanceCounter();}
void perf_trace_end_frame(SDL_Window* win,int w,int h,int ticks,bool paused,bool options,bool held,size_t objects);
static double perf_trace_ms(Uint64 a,Uint64 b) {
    return b>=a?(double)(b-a)*1000.0/(double)g_perfTrace.freq:0.0;
}
void perf_trace_end_session();
#endif
