#ifndef CNC3D_CLEAR_BLEND_GPU_H
#define CNC3D_CLEAR_BLEND_GPU_H
/* The same world-space client arrays, retained on the card. No shader, material,
   topology or vertex arithmetic changes; only changed float ranges are uploaded. */
#include "lowmem.h"
typedef void(APIENTRY* CbgGen)(GLsizei,GLuint*);
typedef void(APIENTRY* CbgDelete)(GLsizei,const GLuint*);
typedef void(APIENTRY* CbgBind)(GLenum,GLuint);
typedef void(APIENTRY* CbgData)(GLenum,FxGLsizeiptr,const void*,GLenum);
typedef void(APIENTRY* CbgSub)(GLenum,FxGLsizeiptr,FxGLsizeiptr,const void*);
typedef void(APIENTRY* CbgSize)(GLenum,GLenum,GLint*);
typedef void(APIENTRY* CbgRead)(GLenum,FxGLsizeiptr,FxGLsizeiptr,void*);
extern CbgGen cbgGen;extern CbgDelete cbgDelete;extern CbgBind cbgBind;
extern CbgData cbgData;extern CbgSub cbgSub;extern CbgSize cbgSize;extern CbgRead cbgRead;
static const GLenum CBG_ARRAY=0x8892,CBG_DYNAMIC=0x88E8,CBG_SIZE=0x8764;
extern unsigned long long g_cbGpuDraws,g_cbGpuUploads,g_cbGpuUpdates,g_cbGpuBytes,g_cbGpuVerified,g_cbGpuBad,g_cbGpuRefused;
inline int clear_blend_gpu_mode(){static const int mode=[](){const char* p=getenv("OPENCNC3D_CLEARBLEND_VBO");return !p?1:!strcmp(p,"0")?0:!strcmp(p,"verify")?2:1;}();return mode;}
static void* cbg_proc(const char* name,const char* fallback){void* p=SDL_GL_GetProcAddress(name);return p?p:SDL_GL_GetProcAddress(fallback);}
bool cbg_load();
static void cbg_bind(GLuint vbo){cbgBind(CBG_ARRAY,vbo);g_glsArray=vbo;g_glsArrayKnown=true;}
static void clear_blend_gpu_release(ClearBlendState& B,bool failed=false){
    if(cbgDelete)for(int k=0;k<4;k++)if(B.gpu[k])cbgDelete(1,&B.gpu[k]);
    for(int k=0;k<4;k++){B.gpu[k]=0;B.gpuSize[k]=B.gpuLo[k]=B.gpuHi[k]=0;}
    B.gpuFailed=failed;g_glsArrayKnown=false;
}
static void clear_blend_gpu_dirty(ClearBlendState& B,int field,size_t lo,size_t hi){
    if(B.gpuLo[field]==B.gpuHi[field]){B.gpuLo[field]=lo;B.gpuHi[field]=hi;}
    else{B.gpuLo[field]=std::min(B.gpuLo[field],lo);B.gpuHi[field]=std::max(B.gpuHi[field],hi);}
}
bool clear_blend_gpu_upload(ClearBlendState& B);
static void clear_blend_gpu_dump(){
    size_t retained=0;for(int k=0;k<4;k++)retained+=g_clearBlend.gpuSize[k];
    printf("CLEARBLENDGPU|mode=%d|draws=%llu|uploads=%llu|updates=%llu|upload_bytes=%llu|verified=%llu|bad=%llu|refused=%llu|retained_bytes=%zu\n",
        clear_blend_gpu_mode(),g_cbGpuDraws,g_cbGpuUploads,g_cbGpuUpdates,g_cbGpuBytes,g_cbGpuVerified,g_cbGpuBad,g_cbGpuRefused,retained);
}
#endif
