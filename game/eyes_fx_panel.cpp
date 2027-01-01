/* eyes_fx_panel.cpp -- the tuning panel and the GL function pointers.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- fx_gl.h ---------- */

FXPFNCREATESHADER            fx_glCreateShader;
FXPFNDELETESHADER            fx_glDeleteShader;
FXPFNSHADERSOURCE            fx_glShaderSource;
FXPFNCOMPILESHADER           fx_glCompileShader;
FXPFNGETSHADERIV             fx_glGetShaderiv;
FXPFNGETSHADERINFOLOG        fx_glGetShaderInfoLog;
FXPFNCREATEPROGRAM           fx_glCreateProgram;
FXPFNDELETEPROGRAM           fx_glDeleteProgram;
FXPFNATTACHSHADER            fx_glAttachShader;
FXPFNLINKPROGRAM             fx_glLinkProgram;
FXPFNGETPROGRAMIV            fx_glGetProgramiv;
FXPFNGETPROGRAMINFOLOG       fx_glGetProgramInfoLog;
FXPFNUSEPROGRAM              fx_glUseProgram;
FXPFNGETUNIFORMLOCATION      fx_glGetUniformLocation;
FXPFNUNIFORM1I               fx_glUniform1i;
FXPFNUNIFORM1F               fx_glUniform1f;
FXPFNUNIFORM2F               fx_glUniform2f;
FXPFNUNIFORM3F               fx_glUniform3f;
FXPFNUNIFORM4F               fx_glUniform4f;
FXPFNUNIFORM4FV              fx_glUniform4fv;
FXPFNUNIFORMMATRIX4FV        fx_glUniformMatrix4fv;
FXPFNGENFRAMEBUFFERS         fx_glGenFramebuffers;
FXPFNDELETEFRAMEBUFFERS      fx_glDeleteFramebuffers;
FXPFNBINDFRAMEBUFFER         fx_glBindFramebuffer;
FXPFNFRAMEBUFFERTEXTURE2D    fx_glFramebufferTexture2D;
FXPFNCHECKFRAMEBUFFERSTATUS  fx_glCheckFramebufferStatus;
FXPFNGETACTIVEUNIFORM        fx_glGetActiveUniform;
FXPFNGETUNIFORMIV            fx_glGetUniformiv;

GLint fx_uniform_location(GLuint p, const FxGLchar* n)
{
    std::map<std::string, GLint>& names = g_fxUniformLoc[p];
    const std::string key(n);
    std::map<std::string, GLint>::const_iterator it = names.find(key);
    if (it != names.end()) return it->second;
    gls_query_note("glGetUniformLocation", __FILE__, __LINE__);
    const GLint l = (fx_glGetUniformLocation)(p, n);
    names[key] = l;
    return l;
}

GLenum gls_check_framebuffer_status(GLenum target, const char* file, int line)
{
    std::string key;
    const bool keyed = gls_query_elide() && target == GL_FRAMEBUFFER && gls_fbo_key(&key);
    if (keyed) {
        auto it = g_glsFboStatus.find(key);
        if (it != g_glsFboStatus.end()) {
            if (gls_query_verify()) {
                const GLenum d = (fx_glCheckFramebufferStatus)(target);
                g_glsVerifyChecked++;
                if (d != it->second) {
                    char a[16], b[16];
                    snprintf(a, sizeof a, "0x%X", (unsigned)it->second); snprintf(b, sizeof b, "0x%X", (unsigned)d);
                    gls_verify_report("glCheckFramebufferStatus", target, file, line, a, b);
                }
            }
            return it->second;
        }
    }
    gls_query_note("glCheckFramebufferStatus", file, line);
    const GLenum st = (fx_glCheckFramebufferStatus)(target);
    if (keyed) {
        if (g_glsFboStatus.size() > 4096) g_glsFboStatus.clear();
        g_glsFboStatus[key] = st;
    }
    return st;
}

/* The top of a frame (gl_state_cache.h): the window's framebuffer bound by command. Before
   the entry points exist no other framebuffer can have been bound. */
void gls_frame_framebuffer_zero(void)
{
    if (!fx_glBindFramebuffer) { g_glsFramebuffer.known = true; g_glsFramebuffer.i[0] = 0; return; }
    if (gls_query_verify()) {
        GLint b = 0; (glGetIntegerv)(GL_FRAMEBUFFER_BINDING, &b);
        g_glsVerifyChecked++;
        char d[16]; snprintf(d, sizeof d, "%d", b);
        if (b) gls_verify_report("frame start", GL_FRAMEBUFFER_BINDING, __FILE__, __LINE__, "0", d);
    }
    gls_bind_framebuffer(GL_FRAMEBUFFER, 0);
}

int  fx_gl_ready = 0;
int  fx_gl_tried = 0;
int  fx_gl_missing = 0;
char fx_gl_why[256];

/* Core name first, then the extension spelling. See the long note in
   compat/win/OpenGL/gl.h: a driver that advertises the extension but reports a core
   version below the promotion is entitled to export only the suffixed name, and asking
   for the core name alone comes back NULL on exactly the drivers we care about. */
void* fx_proc(const char* core, const char* alt, int required)
{
    void* p = SDL_GL_GetProcAddress(core);
    if (!p && alt) p = SDL_GL_GetProcAddress(alt);
    if (!p) {
        if (required) {
            fx_gl_missing = 1;
            /* First required casualty wins the message. Only required ones are eligible,
               so the reason printed is always something that actually stopped the chain. */
            if (fx_gl_why[0] == 0)
                snprintf(fx_gl_why, sizeof fx_gl_why, "%s is not exported by this driver", core);
        } else {
            fprintf(stderr, "FX|note|%s is absent; shader error text will be unavailable\n", core);
        }
    }
    return p;
}

/* WHAT THIS CONTEXT OFFERS, said once, on request (OPENCNC3D_GLEXT_DUMP=1). Which
   optional paths a driver can take (transform feedback for the trees' wind, instanced
   drawing) is a question about the context the game itself creates, not about a test
   program's, so it is answered from here: the version strings, the whole extension
   string, and whether each optional entry point resolves under its core and its EXT or
   ARB spelling. Printed to stdout as GLEXT| lines. Nothing else reads it. */
void fx_gl_extension_dump(void)
{
    static int done = 0;
    const char* want = getenv("OPENCNC3D_GLEXT_DUMP");
    if (done || !want || strcmp(want, "1")) return;
    done = 1;
    const char* ver = (const char*)glGetString(GL_VERSION);
    const char* sl = (const char*)glGetString(0x8B8C /* GL_SHADING_LANGUAGE_VERSION */);
    const char* ren = (const char*)glGetString(GL_RENDERER);
    const char* ven = (const char*)glGetString(GL_VENDOR);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    printf("GLEXT|version|%s\nGLEXT|glsl|%s\nGLEXT|renderer|%s\nGLEXT|vendor|%s\nGLEXT|pointer_bits|%d\n",
           ver ? ver : "?", sl ? sl : "?", ren ? ren : "?", ven ? ven : "?", (int)(8 * sizeof(void*)));
    printf("GLEXT|extensions|%s\n", ext ? ext : "?");
    static const char* const names[] = {
        "GL_EXT_transform_feedback", "GL_ARB_transform_feedback2", "GL_ARB_instanced_arrays",
        "GL_ARB_draw_instanced", "GL_EXT_draw_instanced", "GL_EXT_gpu_shader4",
        "GL_ARB_vertex_buffer_object", "GL_ARB_map_buffer_range", NULL };
    for (int i = 0; names[i]; i++) {
        const char* at = ext ? strstr(ext, names[i]) : NULL;
        const size_t n = strlen(names[i]);
        const bool listed = at && (at[n] == ' ' || at[n] == 0);
        printf("GLEXT|has|%s|%d\n", names[i], listed ? 1 : 0);
    }
    static const char* const procs[] = {
        "glBeginTransformFeedback", "glBeginTransformFeedbackEXT",
        "glEndTransformFeedback", "glEndTransformFeedbackEXT",
        "glBindBufferBase", "glBindBufferBaseEXT",
        "glBindBufferRange", "glBindBufferRangeEXT",
        "glTransformFeedbackVaryings", "glTransformFeedbackVaryingsEXT",
        "glVertexAttribDivisor", "glVertexAttribDivisorARB",
        "glDrawArraysInstanced", "glDrawArraysInstancedARB", "glDrawArraysInstancedEXT",
        "glDrawElementsInstanced", "glDrawElementsInstancedARB", "glDrawElementsInstancedEXT",
        "glGetBufferSubData", "glGetBufferSubDataARB", "glMapBufferRange", NULL };
    for (int i = 0; procs[i]; i++)
        printf("GLEXT|proc|%s|%d\n", procs[i], SDL_GL_GetProcAddress(procs[i]) ? 1 : 0);
    fflush(stdout);
}

int fx_gl_load(void)
{
    if (fx_gl_tried) return fx_gl_ready;
    fx_gl_tried = 1;
    fx_gl_why[0] = 0;
    fx_gl_missing = 0;

    fx_glCreateShader       = (FXPFNCREATESHADER)          fx_proc("glCreateShader", "glCreateShaderObjectARB", FX_REQ);
    fx_glDeleteShader       = (FXPFNDELETESHADER)          fx_proc("glDeleteShader", "glDeleteObjectARB", FX_REQ);
    fx_glShaderSource       = (FXPFNSHADERSOURCE)          fx_proc("glShaderSource", "glShaderSourceARB", FX_REQ);
    fx_glCompileShader      = (FXPFNCOMPILESHADER)         fx_proc("glCompileShader", "glCompileShaderARB", FX_REQ);
    fx_glGetShaderiv        = (FXPFNGETSHADERIV)           fx_proc("glGetShaderiv", NULL, FX_REQ);
    fx_glGetShaderInfoLog   = (FXPFNGETSHADERINFOLOG)      fx_proc("glGetShaderInfoLog", NULL, FX_OPT);
    fx_glCreateProgram      = (FXPFNCREATEPROGRAM)         fx_proc("glCreateProgram", "glCreateProgramObjectARB", FX_REQ);
    fx_glDeleteProgram      = (FXPFNDELETEPROGRAM)         fx_proc("glDeleteProgram", NULL, FX_REQ);
    fx_glAttachShader       = (FXPFNATTACHSHADER)          fx_proc("glAttachShader", "glAttachObjectARB", FX_REQ);
    fx_glLinkProgram        = (FXPFNLINKPROGRAM)           fx_proc("glLinkProgram", "glLinkProgramARB", FX_REQ);
    fx_glGetProgramiv       = (FXPFNGETPROGRAMIV)          fx_proc("glGetProgramiv", NULL, FX_REQ);
    fx_glGetProgramInfoLog  = (FXPFNGETPROGRAMINFOLOG)     fx_proc("glGetProgramInfoLog", NULL, FX_OPT);
    fx_glUseProgram         = (FXPFNUSEPROGRAM)            fx_proc("glUseProgram", "glUseProgramObjectARB", FX_REQ);
    fx_glGetUniformLocation = (FXPFNGETUNIFORMLOCATION)    fx_proc("glGetUniformLocation", "glGetUniformLocationARB", FX_REQ);
    fx_glUniform1i          = (FXPFNUNIFORM1I)             fx_proc("glUniform1i", "glUniform1iARB", FX_REQ);
    fx_glUniform1f          = (FXPFNUNIFORM1F)             fx_proc("glUniform1f", "glUniform1fARB", FX_REQ);
    fx_glUniform2f          = (FXPFNUNIFORM2F)             fx_proc("glUniform2f", "glUniform2fARB", FX_REQ);
    fx_glUniform3f          = (FXPFNUNIFORM3F)             fx_proc("glUniform3f", "glUniform3fARB", FX_REQ);
    /* Resolved and required but not currently called by any pass. Kept required so the
       promise at the top of the file stays literally true, and because a driver that
       exports glUniform3f and glUniform4fv but not glUniform4f has a broken GLSL
       implementation the rest of this chain should not be trusting either. */
    fx_glUniform4f          = (FXPFNUNIFORM4F)             fx_proc("glUniform4f", "glUniform4fARB", FX_REQ);
    fx_glUniform4fv         = (FXPFNUNIFORM4FV)            fx_proc("glUniform4fv", "glUniform4fvARB", FX_REQ);
    fx_glUniformMatrix4fv   = (FXPFNUNIFORMMATRIX4FV)      fx_proc("glUniformMatrix4fv", "glUniformMatrix4fvARB", FX_REQ);
    fx_glGenFramebuffers    = (FXPFNGENFRAMEBUFFERS)       fx_proc("glGenFramebuffers", "glGenFramebuffersEXT", FX_REQ);
    fx_glDeleteFramebuffers = (FXPFNDELETEFRAMEBUFFERS)    fx_proc("glDeleteFramebuffers", "glDeleteFramebuffersEXT", FX_REQ);
    fx_glBindFramebuffer    = (FXPFNBINDFRAMEBUFFER)       fx_proc("glBindFramebuffer", "glBindFramebufferEXT", FX_REQ);
    fx_glFramebufferTexture2D = (FXPFNFRAMEBUFFERTEXTURE2D) fx_proc("glFramebufferTexture2D", "glFramebufferTexture2DEXT", FX_REQ);
    fx_glCheckFramebufferStatus = (FXPFNCHECKFRAMEBUFFERSTATUS) fx_proc("glCheckFramebufferStatus", "glCheckFramebufferStatusEXT", FX_REQ);
    fx_glGetActiveUniform   = (FXPFNGETACTIVEUNIFORM)      fx_proc("glGetActiveUniform", "glGetActiveUniformARB", FX_OPT);
    fx_glGetUniformiv       = (FXPFNGETUNIFORMIV)          fx_proc("glGetUniformiv", "glGetUniformivARB", FX_OPT);

    /* One flag set by the resolver itself, rather than a list of pointers repeated here.
       The old expression named 18 of the 26 and left the other eight out, five of them
       called with no null guard: see the note at the top of the file. */
    fx_gl_ready = fx_gl_missing ? 0 : 1;

    if (!fx_gl_ready && fx_gl_why[0] == 0)
        snprintf(fx_gl_why, sizeof fx_gl_why, "shaders or framebuffer objects are absent");
    if (!fx_gl_ready)
        fprintf(stderr, "FX|unavailable|%s\n", fx_gl_why);
    fx_gl_extension_dump();
    return fx_gl_ready;
}

const char* FX_VS =
    "#version 120\n"
    "varying vec2 uv;\n"
    "void main() {\n"
    "    uv = gl_MultiTexCoord0.xy;\n"
    "    gl_Position = gl_Vertex;\n"   /* the quad is already in clip space */
    "}\n";

GLuint fx_compile(GLenum kind, const char* src, const char* label)
{
    GLuint s = fx_glCreateShader(kind);
    fx_glShaderSource(s, 1, &src, NULL);
    fx_glCompileShader(s);
    GLint ok = 0;
    fx_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[4096];
        GLsizei n = 0;
        if (fx_glGetShaderInfoLog) fx_glGetShaderInfoLog(s, (GLsizei)sizeof log, &n, log);
        log[n < (GLsizei)sizeof log ? n : (GLsizei)sizeof log - 1] = 0;
        fprintf(stderr, "FX|shader|%s FAILED TO COMPILE\n%s\n", label, log);
        fx_glDeleteShader(s);
        return 0;
    }
    return s;
}

/* One fragment source in, one linked program out. A failure is LOUD and returns 0; the
   caller then leaves that effect switched off rather than drawing through a zero
   program, which on most drivers is a black screen and on some is undefined. */
GLuint fx_program(const char* fs_src, const char* label)
{
    if (!fx_gl_ready) return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, FX_VS, label);
    if (!vs) return 0;
    GLuint fs = fx_compile(GL_FRAGMENT_SHADER, fs_src, label);
    if (!fs) { fx_glDeleteShader(vs); return 0; }
    GLuint p = fx_glCreateProgram();
    fx_glAttachShader(p, vs);
    fx_glAttachShader(p, fs);
    fx_glLinkProgram(p);
    GLint ok = 0;
    fx_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[4096];
        GLsizei n = 0;
        if (fx_glGetProgramInfoLog) fx_glGetProgramInfoLog(p, (GLsizei)sizeof log, &n, log);
        log[n < (GLsizei)sizeof log ? n : (GLsizei)sizeof log - 1] = 0;
        fprintf(stderr, "FX|program|%s FAILED TO LINK\n%s\n", label, log);
        fx_glDeleteProgram(p);
        p = 0;
    }
    fx_glDeleteShader(vs);
    fx_glDeleteShader(fs);
    return p;
}

int g_fxFloatRefused = 0;

int fx_rt_init(FxRT* rt, int w, int h, int want, GLint filter)
{
    if (g_fxFloatRefused) want &= ~FX_RT_FLOAT;
    /* A target already at this size AND in the format now being asked for is kept. The
       format test is why the high-range switch can be thrown from the panel mid-game:
       without it the old eight bit target would survive the toggle and nothing would
       appear to happen. */
    if (rt->fbo && rt->w == w && rt->h == h
        && rt->hdr == ((want & FX_RT_FLOAT) ? 1 : 0)) return 1;
    fx_rt_free(rt);
    if (w < 1 || h < 1) return 0;
    rt->w = w; rt->h = h;

    fx_glGenFramebuffers(1, &rt->fbo);
    fx_glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);

    if (want & 1) {
        glGenTextures(1, &rt->tex);
        glBindTexture(GL_TEXTURE_2D, rt->tex);
        /* THE FLOAT ATTEMPT, AND THE FALLBACK THAT MAKES IT SAFE TO ASK FOR. GL_RGBA16F
           is OpenGL 3.0 (ARB_texture_float before that) and the token comes from
           <GL/glext.h>, which compat/win/OpenGL/gl.h already includes; the CALL is
           glTexImage2D, which is 1.0, so nothing new has to be resolved by hand on
           Windows. What can still fail is the driver, so the error queue is drained,
           the format is requested, and the queue is read again: a driver that will not
           take it says so there and this falls back to the eight bit format rather than
           handing the chain a target it cannot render to. */
        rt->hdr = 0;
        if (want & FX_RT_FLOAT) {
            while (glGetError() != GL_NO_ERROR) { }
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, NULL);
            if (glGetError() == GL_NO_ERROR)
                rt->hdr = 1;
            else {
                g_fxFloatRefused = 1;
                printf("FX|hdr|the driver refused a float target: every target is eight bit "
                       "from here on\n");
                fflush(stdout);
            }
        }
        if (!rt->hdr)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                  GL_TEXTURE_2D, rt->tex, 0);
    } else {
        /* Depth only. Both of these are core 1.1 and both are required: an FBO with no
           colour attachment is incomplete unless the draw and read buffers say so. */
        glDrawBuffer(GL_NONE);
        glReadBuffer(GL_NONE);
    }

    if (want & 2) {
        glGenTextures(1, &rt->depth);
        glBindTexture(GL_TEXTURE_2D, rt->depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0,
                     GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        /* Sampled as a plain value, never through the comparison unit: the shadow test
           is done in the shader so its bias and its PCF taps are OUR arithmetic and can
           be read in the panel. GL_NONE is the default but drivers have been known to
           inherit it from a previously bound texture object. */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        fx_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                  GL_TEXTURE_2D, rt->depth, 0);
    }

    GLenum st = fx_glCheckFramebufferStatus(GL_FRAMEBUFFER);
    fx_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDrawBuffer(GL_BACK);
    glReadBuffer(GL_BACK);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (st != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "FX|rt|%dx%d want=%d incomplete (0x%04X)\n", w, h, want, (unsigned)st);
        fx_rt_free(rt);
        return 0;
    }
    return 1;
}

/* ---- The fullscreen quad ---------------------------------------------------------
   Emitted in CLIP SPACE with both matrix stacks pushed to identity, so no pass in the
   chain has to care what the world left on them. Depth test and blend off, because
   every post pass writes every pixel exactly once. */
void fx_fullscreen_quad(void)
{
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadIdentity();

    if (g_fxQuadDepthTest) { glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS); }
    else glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(-1.0f, -1.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex3f( 1.0f, -1.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex3f( 1.0f,  1.0f, 0.0f);
    glTexCoord2f(0.0f, 1.0f); glVertex3f(-1.0f,  1.0f, 0.0f);
    glEnd();

    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
    glDepthMask(GL_TRUE);
}

int fx_mat_invert(const float* m, float* inv)
{
    float a[16];
    a[0]  =  m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] +
             m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    a[4]  = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] -
             m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    a[8]  =  m[4]*m[9]*m[15] - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] +
             m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    a[12] = -m[4]*m[9]*m[14] + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] -
             m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    a[1]  = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] -
             m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    a[5]  =  m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] +
             m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    a[9]  = -m[0]*m[9]*m[15] + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] -
             m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    a[13] =  m[0]*m[9]*m[14] - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] +
             m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    a[2]  =  m[1]*m[6]*m[15] - m[1]*m[7]*m[14] - m[5]*m[2]*m[15] +
             m[5]*m[3]*m[14] + m[13]*m[2]*m[7] - m[13]*m[3]*m[6];
    a[6]  = -m[0]*m[6]*m[15] + m[0]*m[7]*m[14] + m[4]*m[2]*m[15] -
             m[4]*m[3]*m[14] - m[12]*m[2]*m[7] + m[12]*m[3]*m[6];
    a[10] =  m[0]*m[5]*m[15] - m[0]*m[7]*m[13] - m[4]*m[1]*m[15] +
             m[4]*m[3]*m[13] + m[12]*m[1]*m[7] - m[12]*m[3]*m[5];
    a[14] = -m[0]*m[5]*m[14] + m[0]*m[6]*m[13] + m[4]*m[1]*m[14] -
             m[4]*m[2]*m[13] - m[12]*m[1]*m[6] + m[12]*m[2]*m[5];
    a[3]  = -m[1]*m[6]*m[11] + m[1]*m[7]*m[10] + m[5]*m[2]*m[11] -
             m[5]*m[3]*m[10] - m[9]*m[2]*m[7] + m[9]*m[3]*m[6];
    a[7]  =  m[0]*m[6]*m[11] - m[0]*m[7]*m[10] - m[4]*m[2]*m[11] +
             m[4]*m[3]*m[10] + m[8]*m[2]*m[7] - m[8]*m[3]*m[6];
    a[11] = -m[0]*m[5]*m[11] + m[0]*m[7]*m[9] + m[4]*m[1]*m[11] -
             m[4]*m[3]*m[9] - m[8]*m[1]*m[7] + m[8]*m[3]*m[5];
    a[15] =  m[0]*m[5]*m[10] - m[0]*m[6]*m[9] - m[4]*m[1]*m[10] +
             m[4]*m[2]*m[9] + m[8]*m[1]*m[6] - m[8]*m[2]*m[5];

    float det = m[0]*a[0] + m[1]*a[4] + m[2]*a[8] + m[3]*a[12];
    if (det > -1e-12f && det < 1e-12f) return 0;
    det = 1.0f / det;
    for (int i = 0; i < 16; i++) inv[i] = a[i] * det;
    return 1;
}

/* ---------- fx_filter.h ---------- */

FxFilterEntry fx_filter_reg[FX_FILTER_MAX];
int  fx_filter_n = 0;
int  fx_filter_full = 0;
int  fx_filter_on = 0;
int  fx_bilfix_on = 1;

/* ---------- fx_cloud.h ---------- */

/* Value noise, lattice wrapped modulo P. THE MODULO IS THE TILING. */
float fxc_value(float fx, float fy, int P, unsigned seed)
{
    int   x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    float sx = fxc_quint(fx - (float)x0), sy = fxc_quint(fy - (float)y0);
    int   xa = ((x0 % P) + P) % P, xb = (((x0 + 1) % P) + P) % P;
    int   ya = ((y0 % P) + P) % P, yb = (((y0 + 1) % P) + P) % P;
    float a = (float)(fxc_hash(xa, ya, seed) & 0xFFFFFFu) / (float)0xFFFFFFu;
    float b = (float)(fxc_hash(xb, ya, seed) & 0xFFFFFFu) / (float)0xFFFFFFu;
    float c = (float)(fxc_hash(xa, yb, seed) & 0xFFFFFFu) / (float)0xFFFFFFu;
    float d = (float)(fxc_hash(xb, yb, seed) & 0xFFFFFFu) / (float)0xFFFFFFu;
    float ab = a + (b - a) * sx;
    float cd = c + (d - c) * sx;
    return (ab + (cd - ab) * sy) * 2.0f - 1.0f;      /* about -1..1 */
}

/* Gradient noise, same wrapping. Used only for the warp field, where value noise's
   round blobs would push the shapes back towards circles. */
float fxc_grad(float fx, float fy, int P, unsigned seed)
{
    int   x0 = (int)floorf(fx), y0 = (int)floorf(fy);
    float tx = fx - (float)x0, ty = fy - (float)y0;
    float sx = fxc_quint(tx), sy = fxc_quint(ty);
    float n[4];
    const int ox[4] = { 0, 1, 0, 1 }, oy[4] = { 0, 0, 1, 1 };
    for (int i = 0; i < 4; i++) {
        int gx = (((x0 + ox[i]) % P) + P) % P;
        int gy = (((y0 + oy[i]) % P) + P) % P;
        float a = (float)(fxc_hash(gx, gy, seed) & 15u) * (6.283185307f / 16.0f);
        n[i] = cosf(a) * (tx - (float)ox[i]) + sinf(a) * (ty - (float)oy[i]);
    }
    float a = n[0] + (n[1] - n[0]) * sx;
    float b = n[2] + (n[3] - n[2]) * sx;
    return (a + (b - a) * sy) * 1.4142f;
}

float fxc_fbm(int gradient, float u, float v, int base, int oct, unsigned seed)
{
    float sum = 0.0f, amp = 1.0f, norm = 0.0f;
    int   P = base;
    for (int o = 0; o < oct; o++) {
        float fx = (u + FXC_PHX[o]) * (float)P;
        float fy = (v + FXC_PHY[o]) * (float)P;
        sum  += amp * (gradient ? fxc_grad(fx, fy, P, seed + (unsigned)o * 7919u)
                                : fxc_value(fx, fy, P, seed + (unsigned)o * 7919u));
        norm += amp;
        amp  *= 0.5f;
        P    *= 2;
    }
    return sum / norm;
}

/* Replace every value by its rank, so the result is uniform on 0..1. See note 3. */
void fxc_equalise(float* f, int n)
{
    float* s = (float*)malloc((size_t)n * sizeof(float));
    if (!s) return;
    memcpy(s, f, (size_t)n * sizeof(float));
    qsort(s, (size_t)n, sizeof(float), fxc_cmp);
    for (int i = 0; i < n; i++) {
        /* lower_bound: the number of samples strictly below this one */
        int lo = 0, hi = n - 1;
        while (lo < hi) { int m = (lo + hi) / 2; if (s[m] < f[i]) lo = m + 1; else hi = m; }
        f[i] = (n > 1) ? (float)lo / (float)(n - 1) : 0.5f;
    }
    free(s);
}

/* Builds level 0 and every mip below it into ONE allocation, and hands back the offset
   of each level. The caller uploads them with glTexImage2D, level by level.

   THE MIPS ARE BUILT HERE RATHER THAN BY THE DRIVER on purpose: fx_gl.h resolves its
   entry points one by one and treats a missing one as a reason to switch the whole
   chain off, and glGenerateMipmap is not among them. Adding it would put every Tier 2
   feature behind a pointer this one texture needs. A box filter is four lines.

   Each level is re-equalised while it is still big enough for that to mean something,
   because a box filter averages towards the middle: without it the coverage dial would
   quietly stop biting as the player zooms out. */
unsigned char* fxc_bake(int* out_levels, int* out_offset)
{
    /* total texels over the whole chain, 512x512 down to 1x1 */
    int levels = 0, total = 0;
    for (int s = FXC_SIZE; s >= 1; s >>= 1) { out_offset[levels] = total; total += s * s; levels++; }
    *out_levels = levels;

    unsigned char* tex = (unsigned char*)malloc((size_t)total);
    float*         buf = (float*)malloc((size_t)FXC_SIZE * FXC_SIZE * sizeof(float));
    float*         dn  = (float*)malloc((size_t)(FXC_SIZE / 2) * (FXC_SIZE / 2) * sizeof(float));
    if (!tex || !buf || !dn) { free(tex); free(buf); free(dn); return 0; }

    for (int y = 0; y < FXC_SIZE; y++)
        for (int x = 0; x < FXC_SIZE; x++)
            buf[y * FXC_SIZE + x] = fxc_field(((float)x + 0.5f) / (float)FXC_SIZE,
                                              ((float)y + 0.5f) / (float)FXC_SIZE);
    fxc_equalise(buf, FXC_SIZE * FXC_SIZE);

    int s = FXC_SIZE;
    for (int L = 0; L < levels; L++) {
        unsigned char* dst = tex + out_offset[L];
        for (int i = 0; i < s * s; i++) {
            float v = buf[i];
            v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            dst[i] = (unsigned char)(v * 255.0f + 0.5f);
        }
        if (s == 1) break;
        int h = s / 2;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < h; x++)
                dn[y * h + x] = 0.25f * (buf[(y * 2) * s + x * 2]     + buf[(y * 2) * s + x * 2 + 1]
                                       + buf[(y * 2 + 1) * s + x * 2] + buf[(y * 2 + 1) * s + x * 2 + 1]);
        if (h >= FXC_EQ_MIN) fxc_equalise(dn, h * h);
        memcpy(buf, dn, (size_t)h * h * sizeof(float));
        s = h;
    }

    free(buf);
    free(dn);
    return tex;
}

/* ---------- fx_panel.h ---------- */

/* ---- A 5x7 font, five column bytes per glyph, bit 0 at the top ------------------- */
const unsigned char FXP_FONT[95][5] = {
{0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},
{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},
{0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},{0x00,0x1C,0x22,0x41,0x00},
{0x00,0x41,0x22,0x1C,0x00},{0x14,0x08,0x3E,0x08,0x14},{0x08,0x08,0x3E,0x08,0x08},
{0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},
{0x20,0x10,0x08,0x04,0x02},{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},
{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},
{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
{0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},
{0x00,0x56,0x36,0x00,0x00},{0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},
{0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3E},
{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
{0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},
{0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},
{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
{0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
{0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},
{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},
{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
{0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7F,0x41,0x41,0x00},
{0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},
{0x40,0x40,0x40,0x40,0x40},{0x00,0x01,0x02,0x04,0x00},{0x20,0x54,0x54,0x54,0x78},
{0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},{0x38,0x44,0x44,0x48,0x7F},
{0x38,0x54,0x54,0x54,0x18},{0x08,0x7E,0x09,0x01,0x02},{0x0C,0x52,0x52,0x52,0x3E},
{0x7F,0x08,0x04,0x04,0x78},{0x00,0x44,0x7D,0x40,0x00},{0x20,0x40,0x44,0x3D,0x00},
{0x7F,0x10,0x28,0x44,0x00},{0x00,0x41,0x7F,0x40,0x00},{0x7C,0x04,0x18,0x04,0x78},
{0x7C,0x08,0x04,0x04,0x78},{0x38,0x44,0x44,0x44,0x38},{0x7C,0x14,0x14,0x14,0x08},
{0x08,0x14,0x14,0x18,0x7C},{0x7C,0x08,0x04,0x04,0x08},{0x48,0x54,0x54,0x54,0x20},
{0x04,0x3F,0x44,0x40,0x20},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},
{0x3C,0x40,0x30,0x40,0x3C},{0x44,0x28,0x10,0x28,0x44},{0x0C,0x50,0x50,0x50,0x3C},
{0x44,0x64,0x54,0x4C,0x44},{0x00,0x08,0x36,0x41,0x00},{0x00,0x00,0x7F,0x00,0x00},
{0x00,0x41,0x36,0x08,0x00},{0x08,0x08,0x2A,0x1C,0x08}
};

GLuint g_fxpFont = 0;

/* One 96x48 atlas, built once, drawn one quad per character. The obvious alternative
   -- a quad per lit PIXEL -- is 35 quads a glyph and tens of thousands a frame for a
   panel this size, which is a real cost for an instrument that is meant to be left
   open while judging a moving picture. */
void fxp_font_init(void)
{
    if (g_fxpFont) return;
    const int W = FXP_COLS * FXP_CELLW, H = FXP_ROWS * FXP_CELLH;
    unsigned char* px = (unsigned char*)calloc((size_t)W * H * 4, 1);
    if (!px) return;
    for (int g = 0; g < 95; g++) {
        const int gx = (g % FXP_COLS) * FXP_CELLW;
        const int gy = (g / FXP_COLS) * FXP_CELLH;
        for (int c = 0; c < 5; c++) {
            const unsigned char col = FXP_FONT[g][c];
            for (int r = 0; r < 7; r++) {
                if (!(col & (1 << r))) continue;
                unsigned char* o = px + (((size_t)(gy + r) * W) + (gx + c)) * 4;
                o[0] = o[1] = o[2] = o[3] = 255;
            }
        }
    }
    glGenTextures(1, &g_fxpFont);
    glBindTexture(GL_TEXTURE_2D, g_fxpFont);
    /* NEAREST, and deliberately NOT registered with fx_filter: the panel has to read
       the same whatever the bilinear toggle it is carrying is set to. */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    free(px);
}

int   g_fxpOpen   = 0;
int   g_fxpScroll = 0;
int   g_fxpTab = 0;
int g_fxpTheaterOpen = 0;
int   g_fxpDrag   = -1;
char  g_fxpStatus[192] = "F5 closes. Drag a slider, then SAVE.";
bool g_fxpEnhancedLocked = false;
char  g_fxpSavePath[512] = "opencnc3d-fx.cfg";

void fxp_after_change(const FxParam* p)
{
    if (p && !strcmp(p->key, "bilinear"))
        fx_filter_set(g_fx.bilinear);
    if (p && !strcmp(p->key, "texset")) {
        fx_texset_set((int)g_fx.texset);
        /* and the grass with it: it is tuned against the 1995 bank and turns itself off
           on the cartridge one, remembering the tick so coming back restores it */
        fx_grass_follow_texset();
    }
    if (p && !strcmp(p->key, "infset"))
        fx_infset_set((int)g_fx.infset);
    /* The UI scale reaches the sidebar from here too: a person dragging the row is a
       person changing it. The display rows do NOT -- this is reachable before the window
       exists (see fxp_toggle), and the Visuals dialog is where a mode is applied. */
    if (p && !strcmp(p->key, "ui_scale"))
        sb_set_ui_scale(1 + (int)(g_fx.ui_scale + 0.5f));
    /* The Perspective dial and the ISOMETRIC group turn the camera. The frame hook
       would catch it a frame later; a drag, a `gfx iso_yaw N` or a loaded preset gets
       it now, ahead of any pick. */
    if (p && (!strcmp(p->key, "perspective") || !strncmp(p->key, "iso_", 4)))
        cam_apply_option();
}

int fxp_walk(int fbh, int scale, FxpRowFn fn, void* ctx)
{
    int y = FXP_TOP - g_fxpScroll;
    int i = 0;
    const FxParam* group = NULL;
    for (const FxParam* p = FX_PARAMS; p->kind != FXP_END; p++, i++) {
        if (p->kind == FXP_GROUP) group = p;
        if (!fxp_on_tab(p,group,&g_fx,g_fxpTab)) continue;
        const int h = (p->kind == FXP_GROUP) ? FXP_ROWH + 7 : FXP_ROWH;
        if (fn && y * scale < fbh && (y + h) > 0)
            fn(p, i, y, ctx);
        y += h;
    }
    return y + g_fxpScroll - FXP_TOP;      /* total content height, unscrolled */
}

/* SCROLL SO THAT A NAMED ROW IS ON SCREEN, and put its GROUP heading at the top rather
   than the row itself, so the section arrives with its title and its neighbours instead
   of one slider floating alone.

   This exists because the table is 205 rows deep and nothing could reach past the first
   screenful without a mouse. A person has a wheel; a script had no way at all, so no gate
   could photograph a row below the fold or assert that it renders. Returns 0 when the key
   is not a row, which is the caller's cue to say so rather than scroll somewhere
   arbitrary. */
int fxp_scroll_to(const char* key, int fbh)
{
    if (!key || !key[0]) return 0;
    const FxParam* group = NULL;
    int targetTab = -1;
    for (const FxParam* p = FX_PARAMS; p->kind != FXP_END; p++) {
        if (p->kind == FXP_GROUP) group = p;
        else if (!strcmp(p->key,key) && fxp_row_visible(p,group,&g_fx)) {
            targetTab = fxp_param_tab(p,group); break;
        }
    }
    if (targetTab < 0) return 0;
    g_fxpTab = targetTab; g_fxpScroll = 0;
    int y = FXP_TOP, groupY = FXP_TOP, found = -1;
    group = NULL;
    for (const FxParam* p = FX_PARAMS; p->kind != FXP_END; p++) {
        if (p->kind == FXP_GROUP) group = p;
        if (!fxp_on_tab(p,group,&g_fx,g_fxpTab)) continue;
        if (p->kind == FXP_GROUP) groupY = y;
        if (p->kind != FXP_GROUP && !strcmp(p->key,key)) { found = groupY; break; }
        y += (p->kind == FXP_GROUP) ? FXP_ROWH + 7 : FXP_ROWH;
    }
    if (found < 0) return 0;
    const int scale = fxp_scale(fbh);
    const int content = fxp_walk(fbh, scale, NULL, NULL);
    int maxs = content - (fbh / scale - FXP_TOP) + FXP_ROWH * 2;
    if (maxs < 0) maxs = 0;
    g_fxpScroll = found - FXP_TOP;
    if (g_fxpScroll > maxs) g_fxpScroll = maxs;
    if (g_fxpScroll < 0) g_fxpScroll = 0;
    return 1;
}

bool g_freeCam = false;

void fxp_button(int which)
{
    switch (which) {
    case FXPB_SAVE:
        if (!g_fxpSavePath[0]) {
            snprintf(g_fxpStatus, sizeof g_fxpStatus, "Save visuals outside Gun Game");
            break;
        }
        if (fx_save(&g_fx, g_fxpSavePath)) {
            snprintf(g_fxpStatus, sizeof g_fxpStatus, "saved: %s", g_fxpSavePath);
            fprintf(stderr, "FX|saved|%s\n", g_fxpSavePath);
        } else {
            snprintf(g_fxpStatus, sizeof g_fxpStatus, "COULD NOT WRITE %s", g_fxpSavePath);
            fprintf(stderr, "FX|save FAILED|%s\n", g_fxpSavePath);
        }
        break;
    case FXPB_DEFAULTS: {
        if(g_fxpTab==2) {
            fx_lighting_ensure(&g_fx);
            int t=g_fx.lighting_active<0?0:g_fx.lighting_active;
            FxState d;fx_defaults(&d);fx_lighting_ensure(&d);
            memcpy(g_fx.lighting[t],d.lighting[t],sizeof g_fx.lighting[t]);
            g_fx.lighting_active=t;fx_lighting_apply(&g_fx,t);
            snprintf(g_fxpStatus,sizeof g_fxpStatus,"%s lighting reset to defaults",FX_LIGHT_NAME[t]);
            break;
        }
        const int wasOn = g_fx.enabled, wasBi = g_fx.bilinear;
        fx_defaults(&g_fx);
        /* Keep the two master switches where they were: somebody pressing DEFAULTS
           wants the numbers back, not the picture switched off underneath them. */
        g_fx.enabled = wasOn; g_fx.bilinear = wasBi;
        fxp_apply_all_side_effects();
        snprintf(g_fxpStatus, sizeof g_fxpStatus, "values reset to the shipped defaults");
        break;
    }
    case FXPB_ALLOFF:
        if (g_fxpEnhancedLocked) {
            snprintf(g_fxpStatus, sizeof g_fxpStatus, "Gun Game uses Enhanced graphics");
            break;
        }
        g_fx.enabled = 0;
        g_fx.bilinear = 0;
        fxp_apply_all_side_effects();
        snprintf(g_fxpStatus, sizeof g_fxpStatus, "everything off: the shipped picture");
        break;
    }
}

/* ---- Events -----------------------------------------------------------------------
   Returns 1 when the panel took the event. The caller MUST honour that: a click that
   lands on a slider must not also order a tank across the map behind it. */
int fxp_event(const SDL_Event* e, int fbw, int fbh, float mscaleX, float mscaleY)
{
#if !(defined(OPENCNC3D_COOKED) && OPENCNC3D_COOKED)
    /* F5, the developer's door. Not compiled into a cooked build, and nothing further
       down the event chain binds F5, so in a cooked build the key does nothing. */
    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_F5) { fxp_toggle(); return 1; }
#endif
    if (!g_fxpOpen) return 0;

    const int scale = fxp_scale(fbh);
    const int panelW = FXP_W * scale;
    (void)fbw;

    if (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_ESCAPE) {
        g_fxpOpen = 0; g_fxpDrag = -1; return 1;
    }

    if (e->type == SDL_MOUSEWHEEL) {
        int mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        if ((int)(mx * mscaleX) >= panelW) return 0;
        g_fxpScroll -= e->wheel.y * 3 * FXP_ROWH;
        const int content = fxp_walk(fbh, scale, NULL, NULL);
        const int maxs = content - (fbh / scale - FXP_TOP) + FXP_ROWH * 2;
        if (g_fxpScroll > maxs) g_fxpScroll = maxs > 0 ? maxs : 0;
        if (g_fxpScroll < 0) g_fxpScroll = 0;
        return 1;
    }

    if (e->type == SDL_MOUSEBUTTONUP && e->button.button == SDL_BUTTON_LEFT) {
        if (g_fxpDrag >= 0) { g_fxpDrag = -1; return 1; }
        return 0;
    }

    if (e->type == SDL_MOUSEMOTION) {
        if (g_fxpDrag >= 0) {
            const int mx = (int)(e->motion.x * mscaleX) / scale;
            fxp_set_from_x(&FX_PARAMS[g_fxpDrag], mx);
            fxp_after_change(&FX_PARAMS[g_fxpDrag]);
        }
        /* MOTION IS NEVER CONSUMED, not even over the panel and not even mid-drag, and
           that is a fix rather than an oversight. Swallowing it froze the game's own
           pointer position, and the pointer is what DRAWS the cursor: update_cursor runs
           once a frame off g_mouseScrC/R, so with those stuck at the last on-map
           position it went on believing the pointer was over the battlefield, where the
           3D world cursor draws instead of the sprite -- and the world cursor is under
           the panel. The panel had no cursor on it at all (reported, first fullscreen run
           with F5 open).

           Letting motion through is also the self-consistent answer rather than a
           workaround: update_cursor already asks fxp_over_panel and forces the plain
           arrow there, exactly as it does for the sidebar, so the game handles a pointer
           over the panel correctly the moment it is told about one. Buttons are still
           consumed -- a click on a slider must never also order a tank. */
        return 0;
    }

    if (e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT) {
        const int fx_ = (int)(e->button.x * mscaleX);
        const int fy_ = (int)(e->button.y * mscaleY);
        if (fx_ >= panelW) return 0;
        const int mx = fx_ / scale, my = fy_ / scale;

        /* the free cam toggle, in the header's top right */
        if (mx >= FXP_FC_X && mx < FXP_FC_X + FXP_FC_W &&
            my >= FXP_FC_Y && my < FXP_FC_Y + FXP_FC_H) {
            freecam_set(!g_freeCam);
            snprintf(g_fxpStatus, sizeof g_fxpStatus, g_freeCam
                     ? "free cam: right mouse looks, WASD flies, Q/E down/up"
                     : "free cam off: the game camera is back");
            return 1;
        }
        /* the button strip */
        if (my >= 34 && my < 34 + 18) {
            for (int b = 0; b < FXPB_N; b++)
                if (mx >= FXP_BTN[b].x && mx < FXP_BTN[b].x + FXP_BTN[b].w) {
                    fxp_button(b);
                    return 1;
                }
            return 1;
        }
        if (my >= 56 && my < 74) {
            const int tab = fxp_tab_at(mx);
            if (tab < 0) return 1;
            g_fxpTab = tab; g_fxpTheaterOpen = 0;
            g_fxpScroll = 0; g_fxpDrag = -1;
            return 1;
        }
        if(g_fxpTab==2) {
            if(g_fxpTheaterOpen) {
                const int row=(my-100)/18;
                if(mx>=104 && mx<340 && my>=100 && row<4) {
                    fx_lighting_select(&g_fx,row);
                    snprintf(g_fxpStatus,sizeof g_fxpStatus,"Editing %s lighting. SAVE keeps all theaters.",FX_LIGHT_NAME[row]);
                }
                g_fxpTheaterOpen=0;return 1;
            }
            if(my>=78 && my<98 && mx>=104 && mx<340) {g_fxpTheaterOpen=1;return 1;}
        }
        /* Above the first row's own area is the header, which the rows are clipped out
           of. A click there lands on nothing rather than on whatever has scrolled
           underneath it, so what can be clicked is what can be seen. */
        if (my < FXP_TOP) return 1;

        FxpHit h; h.mx = mx; h.my = my; h.idx = -1; h.onTrack = 0;
        fxp_walk(fbh, scale, fxp_hit_row, &h);
        if (h.idx < 0) return 1;               /* inside the panel, on nothing */
        const FxParam* p = &FX_PARAMS[h.idx];
        if (p->kind == FXP_BOOL) {
            int* v = fx_iptr(&g_fx, p);
            *v = !*v;
            fxp_after_change(p);
        } else if (h.onTrack) {
            fxp_set_from_x(p, mx);
            fxp_after_change(p);
            g_fxpDrag = h.idx;
        }
        return 1;
    }

    /* Everything else that happens over the panel is swallowed, so the world does not
       see a stray click, drag or keystroke aimed at an instrument. */
    if (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) {
        int mx = 0, my = 0;
        SDL_GetMouseState(&mx, &my);
        return ((int)(mx * mscaleX) < panelW) ? 1 : 0;
    }
    return 0;
}

void fxp_rect(float x, float y, float w, float h,
                     float r, float g, float b, float a)
{
    glDisable(GL_TEXTURE_2D);
    glColor4f(r, g, b, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y); glVertex2f(x + w, y);
    glVertex2f(x + w, y + h); glVertex2f(x, y + h);
    glEnd();
}

void fxp_text(float x, float y, const char* s, float sc,
                     float r, float g, float b, float a)
{
    if (!g_fxpFont || !s) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, g_fxpFont);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4f(r, g, b, a);
    const float TW = (float)(FXP_COLS * FXP_CELLW), TH = (float)(FXP_ROWS * FXP_CELLH);
    glBegin(GL_QUADS);
    float px = x;
    for (const unsigned char* c = (const unsigned char*)s; *c; c++) {
        if (*c == ' ') { px += 6.0f * sc; continue; }
        if (*c < 32 || *c > 126) { px += 6.0f * sc; continue; }
        const int gi = *c - 32;
        const float u0 = (float)((gi % FXP_COLS) * FXP_CELLW) / TW;
        const float v0 = (float)((gi / FXP_COLS) * FXP_CELLH) / TH;
        const float u1 = u0 + (float)FXP_CELLW / TW;
        const float v1 = v0 + (float)FXP_CELLH / TH;
        const float w = FXP_CELLW * sc, hh = FXP_CELLH * sc;
        glTexCoord2f(u0, v0); glVertex2f(px, y);
        glTexCoord2f(u1, v0); glVertex2f(px + w, y);
        glTexCoord2f(u1, v1); glVertex2f(px + w, y + hh);
        glTexCoord2f(u0, v1); glVertex2f(px, y + hh);
        px += 6.0f * sc;
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

Uint64 g_statsLast = 0, g_statsWinStart = 0;
int    g_statsFrames = 0;
double g_statsWorst = 0.0, g_statsFps = 0.0, g_statsMs = 0.0, g_statsWorstShown = 0.0;

void fxp_draw_stats(int fbw, int fbh)
{
    /* A scripted still's settle frames are not timed: the kept frame shows what the
       counter showed before them, so a still with the counter on does not depend on how
       busy the machine was while they ran. Never shown, so nothing to draw either. */
    if (g_fxTaaSettling) return;
    const Uint64 now = SDL_GetPerformanceCounter();
    const double freq = (double)SDL_GetPerformanceFrequency();
    if (g_statsLast) {
        const double ms = (double)(now - g_statsLast) * 1000.0 / freq;
        if (ms > g_statsWorst) g_statsWorst = ms;
        g_statsFrames++;
    }
    g_statsLast = now;
    if (!g_statsWinStart) g_statsWinStart = now;
    const double win = (double)(now - g_statsWinStart) / freq;
    if (win >= 0.5 && g_statsFrames > 0) {
        g_statsFps = (double)g_statsFrames / win;
        g_statsMs = win * 1000.0 / (double)g_statsFrames;
        g_statsWorstShown = g_statsWorst;
        /* and into the log every tenth window (five seconds) while it is shown, so a
           frame rate reported from play can be read back afterwards */
        static int s_logTick = 0;
        if (g_fx.show_stats && ++s_logTick >= 10) {
            s_logTick = 0;
            fprintf(stderr, "STATS|%dx%d|fps=%.1f|ms=%.2f|worst=%.2f|vsync=%d\n",
                    fbw, fbh, g_statsFps, g_statsMs, g_statsWorst, (int)(g_fx.vsync + 0.5f));
        }
        g_statsFrames = 0; g_statsWorst = 0.0; g_statsWinStart = now;
    }
    if (!g_fx.show_stats) return;
    fxp_font_init();
    const float sc = (float)fxp_scale(fbh);
    char line[128];
    snprintf(line, sizeof line, "%d x %d   %.0f FPS   %.1f ms   worst %.1f ms",
             fbw, fbh, g_statsFps, g_statsMs, g_statsWorstShown);
    const float w = (float)strlen(line) * 6.0f * sc + 12.0f * sc;
    const float x = 0.5f * ((float)fbw - w), y = 2.0f * sc;

    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0.0, (double)fbw, (double)fbh, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);
    fxp_rect(x, y, w, 12.0f * sc, 0.0f, 0.0f, 0.0f, 0.70f);
    /* green at 55 and up, amber from 30, red below */
    const float r = g_statsFps >= 55.0 ? 0.55f : (g_statsFps >= 30.0 ? 1.0f : 1.0f);
    const float g = g_statsFps >= 55.0 ? 1.0f : (g_statsFps >= 30.0 ? 0.80f : 0.35f);
    const float b = g_statsFps >= 55.0 ? 0.60f : (g_statsFps >= 30.0 ? 0.30f : 0.30f);
    fxp_text(x + 6.0f * sc, y + 2.0f * sc, line, sc, r, g, b, 1.0f);
    glDisable(GL_BLEND);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
}

void fxp_draw_row(const FxParam* p, int idx, int y, void* ctx)
{
    FxpDraw* d = (FxpDraw*)ctx;
    const float sc = d->sc;
    (void)idx;

    if (p->kind == FXP_GROUP) {
        fxp_rect(0.0f, (y + 12) * sc, FXP_W * sc, 1.0f * sc, 0.35f, 0.55f, 0.35f, 0.85f);
        const char* label = p->label;
        fxp_text(FXP_LABX * sc, (y + 3) * sc, label, sc, 0.62f, 0.95f, 0.62f, 1.0f);
        return;
    }

    const int enabled=fxp_row_enabled(p,&g_fx);
    const int on = enabled && ((p->kind == FXP_BOOL) ? *(const int*)((const char*)&g_fx + p->off) : 1);
    fxp_text(FXP_LABX * sc, (y + 3) * sc, p->label, sc,
             on ? 0.90f : 0.55f, on ? 0.90f : 0.55f, on ? 0.90f : 0.55f, 1.0f);

    if (p->kind == FXP_BOOL) {
        const float bx = FXP_TRKX * sc, by = (y + 2) * sc, bs = 10.0f * sc;
        fxp_rect(bx, by, bs, bs, 0.10f, 0.10f, 0.12f, 1.0f);
        fxp_rect(bx, by, bs, 1.0f * sc, 0.55f, 0.60f, 0.55f, 1.0f);
        fxp_rect(bx, by + bs - sc, bs, 1.0f * sc, 0.55f, 0.60f, 0.55f, 1.0f);
        fxp_rect(bx, by, 1.0f * sc, bs, 0.55f, 0.60f, 0.55f, 1.0f);
        fxp_rect(bx + bs - sc, by, 1.0f * sc, bs, 0.55f, 0.60f, 0.55f, 1.0f);
        if (on)
            fxp_rect(bx + 2 * sc, by + 2 * sc, bs - 4 * sc, bs - 4 * sc,
                     0.35f, 0.95f, 0.40f, 1.0f);
        fxp_text(FXP_VALX * sc, (y + 3) * sc, on ? "ON" : "off", sc,
                 on ? 0.45f : 0.50f, on ? 0.95f : 0.50f, on ? 0.50f : 0.50f, 1.0f);
        return;
    }

    const float v = *(const float*)((const char*)&g_fx + p->off);
    float t = (fx_maximum(p) > fx_minimum(p)) ? (v - fx_minimum(p)) / (fx_maximum(p) - fx_minimum(p)) : 0.0f;
    t = fx_clampf(t, 0.0f, 1.0f);

    fxp_rect(FXP_TRKX * sc, (y + 6) * sc, FXP_TRKW * sc, 2.0f * sc,
             0.22f, 0.24f, 0.26f, 1.0f);
    fxp_rect(FXP_TRKX * sc, (y + 6) * sc, FXP_TRKW * t * sc, 2.0f * sc,
             enabled?0.35f:0.25f, enabled?0.70f:0.28f, enabled?0.90f:0.30f, 1.0f);
    fxp_rect((FXP_TRKX + FXP_TRKW * t - 2) * sc, (y + 2) * sc, 4.0f * sc, 10.0f * sc,
             enabled?0.80f:0.35f, enabled?0.88f:0.38f, enabled?0.95f:0.40f, 1.0f);

    char buf[32];
    if (p->step >= 1.0f)      snprintf(buf, sizeof buf, "%.0f", v);
    else if (p->step > 0.0f)  snprintf(buf, sizeof buf, "%.2f", v);
    else if (p->hi <= 0.05f)  snprintf(buf, sizeof buf, "%.4f", v);
    else                      snprintf(buf, sizeof buf, "%.3f", v);
    fxp_text(FXP_VALX * sc, (y + 3) * sc, buf, sc, enabled?0.80f:0.45f, enabled?0.85f:0.45f, enabled?0.90f:0.45f, 1.0f);
}

void fxp_draw(int fbw, int fbh)
{
    if (!g_fxpOpen) return;
    fxp_font_init();

    const int scale = fxp_scale(fbh);
    const float sc = (float)scale;

    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0.0, (double)fbw, (double)fbh, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glActiveTexture(GL_TEXTURE0);

    /* the plate */
    fxp_rect(0.0f, 0.0f, FXP_W * sc, (float)fbh, 0.05f, 0.06f, 0.07f, 0.90f);
    fxp_rect(FXP_W * sc, 0.0f, 1.0f * sc, (float)fbh, 0.30f, 0.55f, 0.35f, 0.9f);

    /* title, state, buttons */
    fxp_text(FXP_LABX * sc, 6 * sc, "OpenCNC3D  TIER 2  PRESENTATION", sc,
             0.60f, 0.95f, 0.65f, 1.0f);
    {
        char head[96];
        snprintf(head, sizeof head, "%s   %s",
                 g_fxUsable ? "shaders ok" : "SHADERS UNAVAILABLE",
                 g_fx.enabled ? "chain ON" : "chain off");
        fxp_text(FXP_LABX * sc, 18 * sc, head, sc,
                 g_fxUsable ? 0.60f : 1.0f, g_fxUsable ? 0.70f : 0.45f, 0.70f, 1.0f);
    }
    for (int b = 0; b < FXPB_N; b++) {
        fxp_rect(FXP_BTN[b].x * sc, 34 * sc, FXP_BTN[b].w * sc, 16 * sc,
                 0.16f, 0.20f, 0.24f, 1.0f);
        fxp_rect(FXP_BTN[b].x * sc, 34 * sc, FXP_BTN[b].w * sc, 1.0f * sc,
                 0.45f, 0.55f, 0.60f, 1.0f);
        fxp_text((FXP_BTN[b].x + 8) * sc, 38 * sc, FXP_BTN[b].label, sc,
                 0.85f, 0.92f, 0.95f, 1.0f);
    }
    /* FREE CAM, green while it is on */
    fxp_rect(FXP_FC_X * sc, FXP_FC_Y * sc, FXP_FC_W * sc, FXP_FC_H * sc,
             g_freeCam ? 0.16f : 0.16f, g_freeCam ? 0.46f : 0.20f,
             g_freeCam ? 0.22f : 0.24f, 1.0f);
    fxp_rect(FXP_FC_X * sc, FXP_FC_Y * sc, FXP_FC_W * sc, 1.0f * sc,
             0.45f, g_freeCam ? 0.85f : 0.55f, 0.60f, 1.0f);
    fxp_text((FXP_FC_X + 8) * sc, (FXP_FC_Y + 4) * sc, "FREE CAM", sc,
             0.85f, 0.95f, 0.90f, 1.0f);
    fxp_text((FXP_FC_X + 8) * sc, (FXP_FC_Y + 15) * sc, g_freeCam ? "ON" : "off", sc,
             g_freeCam ? 0.55f : 0.60f, g_freeCam ? 1.0f : 0.62f,
             g_freeCam ? 0.60f : 0.60f, 1.0f);
    for (int tab = 0; tab < FXP_TAB_COUNT; tab++) {
        const int x = FXP_TAB_X[tab], w = FXP_TAB_W;
        const int active = tab == g_fxpTab;
        fxp_rect(x * sc, 56 * sc, w * sc, 18 * sc,
                 active ? 0.22f : 0.12f, active ? 0.36f : 0.17f,
                 active ? 0.27f : 0.18f, 1.0f);
        fxp_text((x + 4) * sc, 61 * sc, FXP_TAB_LABEL[tab], sc,
                 active ? 0.75f : 0.55f, active ? 1.0f : 0.62f, active ? 0.77f : 0.60f, 1.0f);
    }

    if(g_fxpTab==2) {
        fxp_text(8*sc,84*sc,"THEATER",sc,0.7f,0.8f,0.8f,1);
        fxp_rect(104*sc,78*sc,236*sc,20*sc,0.18f,0.25f,0.27f,1);
        const int t=g_fx.lighting_active<0?0:g_fx.lighting_active;
        fxp_text(112*sc,84*sc,FX_LIGHT_NAME[t],sc,0.85f,0.95f,0.9f,1);
        fxp_text(324*sc,84*sc,"v",sc,0.85f,0.95f,0.9f,1);
    }

    /* THE ROWS ARE CLIPPED TO THEIR OWN AREA. The title, the state line and the button
       strip are drawn above and BEFORE them, so a scrolled list painted straight over all
       three: the top of the panel became two sets of text on top of each other, worst
       exactly when the list is long enough that scrolling is the only way to reach the
       bottom of it. The clicks were never at risk, because the button band is hit tested
       first and consumes its whole width whatever it lands on, but reading a slider
       through a button is not tuning. The scissor is put back the way it was found:
       the editor's playtest containment leaves one standing, and this runs inside the
       frame rather than at the end of it. */
    {
        GLint oldBox[4] = { 0, 0, 0, 0 };
        const GLboolean hadScissor = glIsEnabled(GL_SCISSOR_TEST);
        glGetIntegerv(GL_SCISSOR_BOX, oldBox);
        const int clipTop = FXP_TOP * scale;
        glScissor(0, 0, FXP_W * scale, fbh > clipTop ? fbh - clipTop : 0);
        glEnable(GL_SCISSOR_TEST);

        FxpDraw d; d.sc = sc; d.fbh = fbh;
        fxp_walk(fbh, scale, fxp_draw_row, &d);

        glScissor(oldBox[0], oldBox[1], oldBox[2], oldBox[3]);
        if (!hadScissor) glDisable(GL_SCISSOR_TEST);
    }
    if(g_fxpTab==2 && g_fxpTheaterOpen)for(int t=0;t<4;t++) {
        fxp_rect(104*sc,(100+t*18)*sc,236*sc,18*sc,0.19f,0.29f,0.26f,1);
        fxp_text(112*sc,(105+t*18)*sc,FX_LIGHT_NAME[t],sc,0.85f,0.95f,0.9f,1);
    }


    /* the status strip, pinned to the bottom so a long list cannot scroll it away */
    fxp_rect(0.0f, (float)fbh - 14 * sc, FXP_W * sc, 14 * sc, 0.10f, 0.12f, 0.14f, 0.96f);
    fxp_text(FXP_LABX * sc, (float)fbh - 11 * sc, g_fxpStatus, sc,
             0.75f, 0.85f, 0.75f, 1.0f);

    glDisable(GL_BLEND);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW);  glPopMatrix();
}

/* ---------- fullscreen.h ---------- */

int fs_start_fullscreen FS_MAYBE_UNUSED = 0;
