#ifndef CNC3D_SCREEN_REFLECTIONS_POST_H
#define CNC3D_SCREEN_REFLECTIONS_POST_H
/* Shared Dawn3D/RA3D material reflections. Optional capabilities fail locally:
 * no other post effect depends on MRT or mip generation being available. */
#include "screen_reflections_glsl.h"
static float rain_overcast(void);
typedef void (APIENTRY *CncDrawBuffers)(GLsizei,const GLenum*);
typedef void (APIENTRY *CncGenerateMipmap)(GLenum);
extern CncDrawBuffers g_ssrDrawBuffers;
extern CncGenerateMipmap g_ssrMipmap;
extern FxRT g_ssrMaterial,g_ssrSky,g_ssrNormal,g_ssrResult;
extern GLuint g_ssrProgram,g_ssrPickProgram;
extern bool g_ssrPickTried;
extern int g_ssrCaps,g_ssrLive;
static void fx_ssr_shutdown(){fx_rt_free(&g_ssrMaterial);fx_rt_free(&g_ssrSky);fx_rt_free(&g_ssrNormal);fx_rt_free(&g_ssrResult);if(g_ssrProgram)fx_glDeleteProgram(g_ssrProgram);g_ssrProgram=0;if(g_ssrPickProgram)fx_glDeleteProgram(g_ssrPickProgram);g_ssrPickProgram=0;g_ssrPickTried=false;g_ssrLive=0;}
bool fx_ssr_attach(FxRT*target);
static void fx_ssr_detach(){if(!g_ssrLive)return;GLenum one=GL_COLOR_ATTACHMENT0;g_ssrDrawBuffers(1,&one);for(int i=1;i<4;i++)fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+i,GL_TEXTURE_2D,0,0);}
const FxRT* fx_ssr_apply(const FxRT*source,GLuint depth,const float*vp,const float*inv,const float*eye,int linear);
#endif
