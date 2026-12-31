/* eyes_grass.cpp -- baking and drawing grass.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- grass_bake.h ---------- */

GRPFNGENBUFFERS     gr_glGenBuffers;
GRPFNDELETEBUFFERS  gr_glDeleteBuffers;
GRPFNBINDBUFFER     gr_glBindBuffer;
GRPFNBUFFERDATA     gr_glBufferData;
GRPFNBUFFERSUBDATA  gr_glBufferSubData;
GRPFNGETBUFFERPARAMETERIV gr_glGetBufferParameteriv;

/* The top of a frame (gl_state_cache.h): both buffer bindings set to none by command.
   Before the entry points exist nothing can have bound a buffer, so none is bound. */
void gls_frame_buffers_zero(void)
{
    if (!gr_glBindBuffer) {
        g_glsArray = 0; g_glsArrayKnown = true;
        g_glsElement.i[0] = 0; g_glsElement.known = true;
        return;
    }
    if (gls_query_verify()) {
        GLint a = 0, e = 0;
        (glGetIntegerv)(GL_ARRAY_BUFFER_BINDING, &a); (glGetIntegerv)(GL_ELEMENT_ARRAY_BUFFER_BINDING, &e);
        g_glsVerifyChecked += 2;
        char d[16];
        if (a) { snprintf(d, sizeof d, "%d", a); gls_verify_report("frame start", GL_ARRAY_BUFFER_BINDING, __FILE__, __LINE__, "0", d); }
        if (e) { snprintf(d, sizeof d, "%d", e); gls_verify_report("frame start", GL_ELEMENT_ARRAY_BUFFER_BINDING, __FILE__, __LINE__, "0", d); }
    }
    (gr_glBindBuffer)(GL_ARRAY_BUFFER, 0);
    (gr_glBindBuffer)(GL_ELEMENT_ARRAY_BUFFER, 0);
    g_glsArray = 0; g_glsArrayKnown = true;
    g_glsElement.i[0] = 0; g_glsElement.known = true;
}

int  g_grassBufReady = 0;
int  g_grassBufTried = 0;
char g_grassBufWhy[160];

void* grass_proc(const char* core, const char* alt)
{
    /* Core name first, then the extension spelling, for the reason fx_gl.h:187-203
       gives: a driver that reports a core version below the promotion is entitled to
       export only the suffixed name. */
    void* p = SDL_GL_GetProcAddress(core);
    if (!p && alt) p = SDL_GL_GetProcAddress(alt);
    if (!p && g_grassBufWhy[0] == 0)
        snprintf(g_grassBufWhy, sizeof g_grassBufWhy,
                 "%s is not exported by this driver", core);
    return p;
}

int grass_buf_load(void)
{
    if (g_grassBufTried) return g_grassBufReady;
    g_grassBufTried = 1;
    g_grassBufWhy[0] = 0;

    gr_glGenBuffers    = (GRPFNGENBUFFERS)    grass_proc("glGenBuffers", "glGenBuffersARB");
    gr_glDeleteBuffers = (GRPFNDELETEBUFFERS) grass_proc("glDeleteBuffers", "glDeleteBuffersARB");
    gr_glBindBuffer    = (GRPFNBINDBUFFER)    grass_proc("glBindBuffer", "glBindBufferARB");
    gr_glBufferData    = (GRPFNBUFFERDATA)    grass_proc("glBufferData", "glBufferDataARB");
    gr_glBufferSubData = (GRPFNBUFFERSUBDATA) grass_proc("glBufferSubData", "glBufferSubDataARB");
    /* The sixth pointer is required with the other five, not optional beside them: it
       arrived in the same core version and the same extension, so a driver that has the
       buffers has this too, and a store nobody can verify is worse than no grass. */
    gr_glGetBufferParameteriv = (GRPFNGETBUFFERPARAMETERIV)
                                grass_proc("glGetBufferParameteriv", "glGetBufferParameterivARB");

    g_grassBufReady = (gr_glGenBuffers && gr_glDeleteBuffers && gr_glBindBuffer
                       && gr_glBufferData && gr_glBufferSubData
                       && gr_glGetBufferParameteriv) ? 1 : 0;
    if (!g_grassBufReady) {
        if (g_grassBufWhy[0] == 0)
            snprintf(g_grassBufWhy, sizeof g_grassBufWhy, "vertex buffer objects are absent");
        fprintf(stderr, "GRASS|unavailable|%s; the rest of the Enhanced chain is unaffected\n",
                g_grassBufWhy);
    }
    return g_grassBufReady;
}

/* DID THE DRIVER ACTUALLY MAKE THE STORE? glBufferData is the only call in this file
   that can fail at runtime, and it carries the largest single allocation the program
   makes: up to GRASS_VBO_BUDGET, and 19.71 MiB on a measured 64x64 mission. A driver
   that cannot find the memory is entitled to leave the error queue empty and create a
   store of size ZERO, and the draw from that store is silent as well: no grass, no GL
   error, and a GRASS|vbo line reporting bytes that were computed on the CPU side and so
   claims an upload that never happened. That is the half loaded chain this file is
   arranged to prevent, and from the frame it is indistinguishable from a shader or a
   draw order bug. So the size is read BACK and compared with what was asked for, the way
   the render target helper compares the framebuffer status before trusting the target
   (fx_gl.h:395-405).

   BOTH TARGETS ARE UNBOUND ON THE FAILURE PATH, and that is the important half. Returning
   early from the middle of the upload skips the unbind at the end of it, and a bound
   ARRAY_BUFFER turns every later host vertex pointer into a byte offset, which silently
   erases the trees and the tiberium for the rest of the run. See the note there. The
   buffers themselves need no deleting here: grass_bake calls grass_free on any false
   return from the geometry build, and that deletes both. */
bool grass_store_made(GLenum target, unsigned long want, const char* what)
{
    const GLenum err = glGetError();     /* whatever the upload left, the queue was drained */
    GLint got = 0;
    gr_glGetBufferParameteriv(target, GL_BUFFER_SIZE, &got);
    if (err == GL_NO_ERROR && got >= 0 && (unsigned long)got == want) return true;

    fprintf(stderr, "GRASS|refused|scen=%s the driver made %ld B of the %lu B %s store "
                    "(gl error 0x%04X). No grass this map; the rest of the Enhanced "
                    "chain is unaffected.\n",
            g_pack.scen, (long)got, want, what, (unsigned)err);
    gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return false;
}

/* The three build-time dials, READ FROM THE PANEL, and the four range bounds, which are
   not dials at all.

   This function used to hardcode the first three with a note saying they should be read
   from the panel once those rows existed. The rows exist, so they are read. A build time
   value the panel can move but this function does not read is the worst kind of dead
   control there is: it round trips through the preset file perfectly, the slider moves,
   the number is saved and restored, and nothing on screen ever changes. The sync guard
   below compares all seven, so moving any of them rebuilds the field rather than leaving
   a stale one behind.

   The two CEILINGS and the two CAMERA bounds stay constants, because they are the top or
   the bottom of a dial's RANGE and not the dial. Baking the skirt from the range ceiling
   rather than from the live height is what stops the height slider invalidating the
   whole buffer.

   grass_width is deliberately absent. The card is baked at unit half width and scaled
   in the vertex shader, so the width slider is live. A width read at bake time is a
   dead control that still round trips through the cfg file, which is the worst kind. */
GrassBakeCfg grass_bake_cfg_default(void)
{
    GrassBakeCfg c;
    c.theater_cut    = g_fx.grass_theater_cut;
    c.colour_sd      = g_fx.grass_colour_sd;
    c.den_max        = (int)g_fx.grass_density_max;
    if (c.den_max < 1)            c.den_max = 1;
    if (c.den_max > GRASS_SLOTS)  c.den_max = GRASS_SLOTS;
    c.height_ceiling = 0.30f;
    c.vary_ceiling   = 0.45f;
    /* THE CAMERA PAIR ARE RANGE BOUNDS, exactly as the two ceilings above are. 0.78 rad
       is the console's tilt at the near zoom limit and the shallowest the shipped rig
       reaches; 50 degrees is guPerspectiveF's vertical field of view
       (cnc_eyes.cpp:5457-5459). A rig that can sit SHALLOWER, such as an isometric row
       whose tilt floors at half its own field of view plus two degrees, fills these from
       the BOTTOM of its tilt dial and the TOP of its field of view dial, so moving
       either inside its range never invalidates the buffer. */
    c.pitch_min      = 0.78f;
    c.fovy_max       = 50.0f * 0.01745329f;
    return c;
}

GLuint g_grassVBO = 0;
GLuint g_grassIBO = 0;
GLuint g_grassGroundTex = 0;
int    g_grassTilesX = 0, g_grassTilesY = 0;
int    g_grassMaskW = 0, g_grassMaskH = 0;
float  g_grassPosScale = 256.0f;
float  g_grassCut = 0.0f;
float  g_grassSdRange = 1.0f;
int    g_grassSdCells = 1;
unsigned g_grassBlades = 0;
unsigned g_grassBytes = 0;
char  g_grassScen[17] = { 0 };
int   g_grassGridW = 0, g_grassGridH = 0;
int   g_grassRect[4] = { 0, 0, 0, 0 };
int   g_grassAtlas = -1;
GLuint g_grassAtlasGL = 0;
unsigned g_grassClearSignature = 0;
GrassBakeCfg g_grassCfg;
int   g_grassHave = 0;
int   g_grassRefused = 0;

/* THE WIDEST SKIRT THE HEIGHT DIAL CAN EVER ASK FOR, in cells.
   A blade of world height h standing at a silhouette edge covers the ground behind it
   over a band of h * cot(elevation), where elevation is the angle the VIEW RAY makes
   with the ground: the ray that grazes the tip runs on h / sin(elevation) before it
   reaches the ground and lands h * cot(elevation) beyond the root. It is NOT
   h / cos(pitch), which is a length along the ray rather than a distance on the ground
   and which moves the wrong way with the tilt: the cotangent SHRINKS as the camera
   tilts over, so the widest band comes from the SHALLOWEST ray in the frame and not
   from the steepest pitch.
   THE SHALLOWEST RAY IS THE TOP ROW OF THE PICTURE, half a field of view above the
   camera's own tilt, so the band is measured at pitch_min - fovy_max/2. At the console's
   near zoom that is 44.691 - 25 = 19.691 degrees off the ground where the centre of the
   same frame sees 44.691, so the top of the picture needs nearly three times the band
   its centre does (cnc_eyes.cpp:5457-5459).
   The band is baked from the TOP of the height dial's range rather than from its live
   value, which is what stops the height slider invalidating a 20 MB buffer: the draw
   fades over the live band, always narrower than this one, and the baked distance only
   has to be able to EXPRESS it. At the defaults that is
   0.30 * 1.45 * cot(19.691 deg) = 1.216 cells, so the search below walks a radius of
   two cells and 25 rectangle tests.
   This is a floor rather than a bound to the last texel: perspective widens the ink's
   true reach by a further h / (H - h) of itself, H being the eye's height above the
   ground, which is 7% at the shipped rig's lowest eye. It costs no saturation, because
   the draw's band is built the same way from a height that never exceeds this ceiling,
   so the two stay in step. */
float grass_sd_range_of(const GrassBakeCfg& c)
{
    /* The elevation of the top row, floored just off the horizontal so the cotangent
       stays finite for a camera looking along the ground. A rig that shallow cannot
       express its skirt at all, and the clamp below says so out loud. */
    float e = c.pitch_min - c.fovy_max * 0.5f;
    if (e < 0.02f) e = 0.02f;
    float r = c.height_ceiling * (1.0f + c.vary_ceiling) / tanf(e);
    if (r < GRASS_SD_MIN) r = GRASS_SD_MIN;
    if (r > GRASS_SD_MAX) {
        /* LOUD, the way the grid and the budget refusals are, because this one is a
           picture bug and not a refusal, and nothing downstream can recover it: a blade
           between GRASS_SD_MAX and the real band keeps full alpha over a silhouette
           edge, which is the dark halo the skirt exists to prevent, and the vertex
           distance that would have faded it has already saturated. */
        fprintf(stderr, "GRASS|skirt|clamped %.3f cells to GRASS_SD_MAX %.3f: a tilt of "
                        "%.2f deg with a %.2f deg field of view puts the top of the "
                        "frame %.2f deg off the ground, where a blade of %.3f cells "
                        "reaches further than the baked distance can express. Blades in "
                        "the gap draw at full alpha over silhouette edges.\n",
                (double)r, (double)GRASS_SD_MAX,
                (double)(c.pitch_min * 57.2957795f), (double)(c.fovy_max * 57.2957795f),
                (double)(e * 57.2957795f),
                (double)(c.height_ceiling * (1.0f + c.vary_ceiling)));
        r = GRASS_SD_MAX;
    }
    return r;
}

/* One full atlas off the GPU. The size guard is water_mod.h:682 verbatim: it admits a
   64 MiB transient at the limit, though the typical case is a temperate sheet padded to
   1024x1024, which is 4 MiB. A texset flip currently costs this readback twice, once
   here and once in water_field_sync, on the same sheet; sharing one buffer between the
   two fields is worth doing and is recorded rather than done, because water_mod.h is
   not this file's to change. */
bool grass_atlas_readback(int ti, std::vector<unsigned char>& out,
                                 int* w, int* h, int* uw, int* uh)
{
    if (ti < 0 || ti >= (int)g_pack.tex.size()) return false;
    const PackTex& t = g_pack.tex[ti];
    if (t.w <= 0 || t.h <= 0 || t.uw <= 0 || t.uh <= 0) return false;
    if ((long)t.w * t.h > 4096L * 4096L) return false;
    out.resize((size_t)t.w * t.h * 4);
    /* THE BOUND TEXTURE ON THE ACTIVE UNIT GOES BACK, rather than a bare 0. A texture
       set flip reaches this readback in the middle of a world pass, and a 0 left behind
       there is the terrain atlas unbound in the middle of the ground draw: the next
       sample reads the default texture object and no GL error is raised to say so. The
       ACTIVE UNIT itself is never changed here, so it is not saved: no glActiveTexture
       is called anywhere in this file. */
    GLint prevBind = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevBind);
    glBindTexture(GL_TEXTURE_2D, t.gl);
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, &out[0]);
    glBindTexture(GL_TEXTURE_2D, (GLuint)prevBind);
    *w = t.w; *h = t.h; *uw = t.uw; *uh = t.uh;
    return true;
}

/* Learn the cut from template 0, CLEAR1, on the cartridge sheet. Sixteen icons of plain
   ground with nothing drawn on them, 9216 texels, and the bank has them in every
   theater: verified against the generated tables, where template 0 occupies slots 0..15
   in all five banks and every slot in every bank is distinct. Learned per bank rather
   than tabulated, because the runtime atlas is the theater BANK and not a per map
   composite, so one number serves every map of a theater. */
bool grass_learn_cut(const unsigned char* cart, int cw, int ch,
                            const GrassBakeCfg& cfg, float* cut, float* excess)
{
    int n = 0;
    const TtSlot* tt = tt_table(g_pack.theater, &n);
    double sum = 0.0, sum2 = 0.0;
    long   cnt = 0;
    for (int i = 0; i < n; i++) {
        if (tt[i].tmpl != 0) continue;
        float fx0, fy0;
        tt_slot_rect((int)tt[i].slot, &fx0, &fy0);
        const int x0 = (int)fx0, y0 = (int)fy0;
        for (int y = y0; y < y0 + TT_TS; y++) {
            if (y < 0 || y >= ch) continue;
            for (int x = x0; x < x0 + TT_TS; x++) {
                if (x < 0 || x >= cw) continue;
                float g;
                if (!grass_texel_green(cart + ((size_t)y * cw + x) * 4, &g)) continue;
                sum += g; sum2 += (double)g * g; cnt++;
            }
        }
    }
    if (cnt < 256) return false;
    const double mean = sum / (double)cnt;
    double var = sum2 / (double)cnt - mean * mean;
    /* Floor the deviation as a fraction of the mean rather than at an absolute epsilon,
       so a bank whose CLEAR1 happened to be flat would collapse the cut onto the mean by
       a stated rule instead of by a rounding. No shipped bank is flat: the smallest
       measured deviation is 0.0025, on SNOW, which fails the theater gate anyway. */
    const double floorv = mean * 0.002;
    if (var < floorv * floorv) var = floorv * floorv;
    const double sd = sqrt(var);
    *excess = (float)(mean - 1.0 / 3.0);
    *cut    = (float)(mean - (double)cfg.colour_sd * sd);
    return true;
}

/* Recover a cell's (template, icon) from the atlas rectangle it draws.
   A cell's rectangle IS its tile slot: the baker packs 32 columns at pitch 26 with a one
   texel gutter (terrain_tiles.h:14-17), so slot = (py-1)/26*32 + (px-1)/26 inverts
   tt_slot_rect exactly. This needs no .BIN and no call into the brain, which matters
   because the .BIN is editor only. A few icons are packed mirrored, with u1 < u0; either
   endpoint of the rectangle floors to the same slot, since (s*26+24)/26 == s. */
int grass_cell_land(const PackCell& c, int uw, int uh, const int* rev, int nrev)
{
    const float ulo = c.u0 < c.u1 ? c.u0 : c.u1;
    const float vlo = c.v0 < c.v1 ? c.v0 : c.v1;
    const int px = (int)(ulo * (float)uw);
    const int py = (int)(vlo * (float)uh);
    if (px < 1 || py < 1) return EDIT_LAND_CLEAR;
    const int slot = ((py - 1) / TT_PITCH) * TT_COLS + ((px - 1) / TT_PITCH);
    if (slot < 0 || slot >= nrev || rev[slot] < 0) return EDIT_LAND_CLEAR;
    return edit_land_of(rev[slot] >> 8, rev[slot] & 0xff);
}

bool g_grassNativeMask=false;

bool grass_mask_build_native(void)
{
    terrain_grass_masks_ensure();const TerrainGrassMasks& M=g_terrainGrassMasks;
    if(M.coverage.empty())return false;
    const bool ra=water_src_ra();const std::vector<PackCell>& cells=water_cells();
    int n=0;const TtSlot* tt=tt_table(g_pack.theater,&n);
    std::vector<int> reverse((size_t)n,-1);
    if(!ra)for(int j=0;j<n;j++)if(tt[j].slot<n)reverse[tt[j].slot]=j;
    g_grassMaskW=g_gridW*GRASS_MASK_RES;g_grassMaskH=g_gridH*GRASS_MASK_RES;
    g_grassMask.assign(((size_t)g_grassMaskW*g_grassMaskH+7)/8,0);
    g_grassCellCov.assign((size_t)g_gridW*g_gridH,0);g_grassBlock.assign((size_t)g_gridW*g_gridH,1);
    long total=0,grassCells=0;
    for(size_t i=0;i<cells.size();i++) {
        const PackCell& c=cells[i];
        if(c.x<g_mapX||c.y<g_mapY||c.x>=g_mapX+g_mapW||c.y>=g_mapY+g_mapH||c.x<0||c.y<0||c.x>=g_gridW||c.y>=g_gridH)continue;
        int mask=-1;
        if(ra) {if(i<g_waterRa.grassMasks.size())mask=g_waterRa.grassMasks[i];}
        else {
            const int slot=ts_slot_of_cell(c,n);
            if(slot>=0&&reverse[slot]>=0) {
                const TtSlot& t=tt[reverse[slot]];
                mask=t.tmpl==0?0:terrain_grass_mask_td(t.tmpl,t.icon,enh_cell_variant(c,slot));
            }
        }
        if(mask<0||((size_t)mask+1)*576>M.coverage.size())continue;
        int keep=0;
        for(int y=0;y<24;y++)for(int x=0;x<24;x++) {
            if(M.coverage[((size_t)mask*24+y)*24+x]<192)continue;
            grass_mask_set(c.x*24+x,c.y*24+y);keep++;
        }
        const size_t ci=(size_t)c.y*g_gridW+c.x;
        g_grassCellCov[ci]=(unsigned char)(keep*255/576);
        if(keep){g_grassBlock[ci]=0;grassCells++;total+=keep;}
    }
    /* The skirt's neighbourhood flag. A blade only has to measure its distance to a
       silhouette edge when there is one within reach; everywhere else the distance
       saturates and the test is one byte. */
    g_grassNearBlock.assign((size_t)g_gridW * g_gridH, 0);
    const int R = g_grassSdCells;
    for (int y = 0; y < g_gridH; y++)
        for (int x = 0; x < g_gridW; x++) {
            if (g_grassBlock[(size_t)y * g_gridW + x]) continue;
            int close = 0;
            for (int dy = -R; dy <= R && !close; dy++)
                for (int dx = -R; dx <= R; dx++) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= g_gridW || ny >= g_gridH) { close = 1; break; }
                    if (g_grassBlock[(size_t)ny * g_gridW + nx]) { close = 1; break; }
                }
            g_grassNearBlock[(size_t)y * g_gridW + x] = (unsigned char)close;
        }

    g_grassCut=0.0f;
    fprintf(stderr,"GRASS|native-mask|game=%s|cells=%ld|texels=%ld|authored=1|cpu_bytes=%zu\n",ra?"RA":"TD",grassCells,total,M.coverage.size());
    return grassCells>0;
}

bool grass_mask_build(const GrassBakeCfg& cfg)
{
    g_grassNativeMask=grass_native_mask_wanted();
    if(g_grassNativeMask)return grass_mask_build_native();
    if (g_pack.terrainCart.empty() || g_pack.terrainCartW <= 0 || g_pack.terrainCartH <= 0) {
        fprintf(stderr, "GRASS|off|the pack kept no cartridge atlas, so the mask has no source\n");
        return false;
    }
    if (g_pack.terrainTex < 0 || g_pack.terrainTex >= (int)g_pack.tex.size()) return false;

    const unsigned char* cart = &g_pack.terrainCart[0];
    const int cw = g_pack.terrainCartW, ch = g_pack.terrainCartH;
    const PackTex& at = g_pack.tex[g_pack.terrainTex];
    if (at.uw <= 0 || at.uh <= 0) return false;

    float cut = 0.0f, excess = 0.0f;
    if (!grass_learn_cut(cart, cw, ch, cfg, &cut, &excess)) {
        fprintf(stderr, "GRASS|off|theater %s has no readable CLEAR1 tiles\n", g_pack.theater);
        return false;
    }
    /* THE THEATER GATE. Measured green excess of the CLEAR1 mean over neutral, on the
       cartridge sheet, for every shipped bank: TEMPERAT +0.1723, WINTER +0.0513,
       SAND +0.0187, SNOW -0.0111, DESERT -0.0182. WINTER's bank is the 1995 DOS
       temperate art, byte for byte, which is why it sits with the DOS numbers and not
       with the cartridge one.

       WHICH BANKS GROW GRASS IS A DECISION AND IT HAS BEEN MADE: temperate and winter.
       The shipped gate of 0.035 sits between winter and sand with room on both sides,
       clearing winter by a factor of 1.5 and turning sand away by 1.9. Desert stays bare
       deliberately rather than for want of a number: a blade takes most of its colour
       from the ground it grows out of, so admitting desert lays down a quarter of a
       million cards that move the picture by an average of six levels a pixel and read
       as sand texture rather than as grass. Snow and desert are BELOW neutral, so no
       positive setting of the dial can reach them at all. */
    if (excess <= cfg.theater_cut) {
        fprintf(stderr, "GRASS|off|theater %s green excess %+0.4f does not clear the gate %.4f\n",
                g_pack.theater, excess, cfg.theater_cut);
        return false;
    }
    g_grassCut = cut;

    /* slot -> (template, icon), for the water veto. Built once, sized from the bank. */
    int n = 0;
    const TtSlot* tt = tt_table(g_pack.theater, &n);
    int maxslot = 0;
    for (int i = 0; i < n; i++) if ((int)tt[i].slot > maxslot) maxslot = (int)tt[i].slot;
    std::vector<int> rev((size_t)maxslot + 1, -1);
    for (int i = 0; i < n; i++)
        rev[(size_t)tt[i].slot] = ((int)tt[i].tmpl << 8) | (int)tt[i].icon;

    g_grassMaskW = g_gridW * GRASS_MASK_RES;
    g_grassMaskH = g_gridH * GRASS_MASK_RES;
    g_grassMask.assign(((size_t)g_grassMaskW * g_grassMaskH + 7) / 8, 0);
    g_grassCellCov.assign((size_t)g_gridW * g_gridH, 0);
    g_grassBlock.assign((size_t)g_gridW * g_gridH, 1);

    long grassTexels = 0, cellsWithGrass = 0;
    for (size_t i = 0; i < g_pack.cell.size(); i++) {
        const PackCell& c = g_pack.cell[i];
        if (c.x < 0 || c.y < 0 || c.x >= g_gridW || c.y >= g_gridH) continue;
        /* ONLY INSIDE THE PLAY RECTANGLE. The margin cells the pack carries beyond it are
           drawn by cell_shown (cnc_eyes.cpp:6477) but they are the edge of the world, not
           ground: what lies past them is the black clear colour, and the light pass
           returns raw albedo there before it ever reaches the sun, the shadow or the
           ambient occlusion (a fragment at the far plane exits early). A blade leaning
           over that boundary is an unlit fringe along the whole map rim. water_field_build
           draws the same line for the same reason at water_mod.h:428-433. */
        const bool inRect = c.x >= g_mapX && c.x < g_mapX + g_mapW
                         && c.y >= g_mapY && c.y < g_mapY + g_mapH;
        if (!inRect) continue;
        if (!cell_shown(c.x, c.y)) continue;
        /* Two water vetoes, and both are needed. c.holes marks a cell the art draws as
           sea (draw_water_quads keys on exactly this, cnc_eyes.cpp:6968-6971), and the
           land table catches a shore tile that carries water without being holed. */
        if (c.holes) continue;
        if (grass_cell_land(c, at.uw, at.uh, rev.empty() ? NULL : &rev[0],
                            (int)rev.size()) == EDIT_LAND_WATER) continue;

        g_grassBlock[(size_t)c.y * g_gridW + c.x] = 0;

        int keep = 0;
        for (int j = 0; j < GRASS_MASK_RES; j++) {
            const float fv = ((float)j + 0.5f) / (float)GRASS_MASK_RES;
            int ty = (int)((c.v0 + (c.v1 - c.v0) * fv) * (float)at.uh);
            if (ty < 0) ty = 0; else if (ty >= ch) ty = ch - 1;
            for (int k = 0; k < GRASS_MASK_RES; k++) {
                const float fu = ((float)k + 0.5f) / (float)GRASS_MASK_RES;
                int tx = (int)((c.u0 + (c.u1 - c.u0) * fu) * (float)at.uw);
                if (tx < 0) tx = 0; else if (tx >= cw) tx = cw - 1;
                float g;
                if (!grass_texel_green(cart + ((size_t)ty * cw + tx) * 4, &g)) continue;
                if (g < cut) continue;
                grass_mask_set(c.x * GRASS_MASK_RES + k, c.y * GRASS_MASK_RES + j);
                keep++;
            }
        }
        grassTexels += keep;
        if (keep > 0) cellsWithGrass++;
        const int cov = (keep * 255) / (GRASS_MASK_RES * GRASS_MASK_RES);
        g_grassCellCov[(size_t)c.y * g_gridW + c.x] = (unsigned char)cov;
    }

    /* The skirt's neighbourhood flag. A blade only has to measure its distance to a
       silhouette edge when there is one within reach; everywhere else the distance
       saturates and the test is one byte. */
    g_grassNearBlock.assign((size_t)g_gridW * g_gridH, 0);
    const int R = g_grassSdCells;
    for (int y = 0; y < g_gridH; y++)
        for (int x = 0; x < g_gridW; x++) {
            if (g_grassBlock[(size_t)y * g_gridW + x]) continue;
            int close = 0;
            for (int dy = -R; dy <= R && !close; dy++)
                for (int dx = -R; dx <= R; dx++) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= g_gridW || ny >= g_gridH) { close = 1; break; }
                    if (g_grassBlock[(size_t)ny * g_gridW + nx]) { close = 1; break; }
                }
            g_grassNearBlock[(size_t)y * g_gridW + x] = (unsigned char)close;
        }

    fprintf(stderr, "GRASS|mask|scen=%s|theater=%s|excess=%+0.4f|cut=%.4f|"
                    "grass_cells=%ld|grass_texels=%ld|mask=%dx%d|skirt=%.3f cells"
                    "|skirt_r=%d cells|skirt_tests=%d\n",
            g_pack.scen, g_pack.theater, excess, cut, cellsWithGrass, grassTexels,
            g_grassMaskW, g_grassMaskH, g_grassSdRange,
            R, (2 * R + 1) * (2 * R + 1));
    return cellsWithGrass > 0;
}

/* Distance from a point to the nearest blocked cell's rectangle, saturating at the
   skirt range. Searching a radius of g_grassSdCells is EXACT for every distance below
   the saturation and not merely close: a blocked cell at Chebyshev distance R+1 has its
   nearest edge at least R cells from any point of the centre cell, so a search that
   found nothing inside R is entitled to return R. */
float grass_skirt_dist(int cx, int cy, float wx, float wz)
{
    if (!g_grassNearBlock[(size_t)cy * g_gridW + cx]) return g_grassSdRange;
    float best = g_grassSdRange;
    const int R = g_grassSdCells;
    for (int dy = -R; dy <= R; dy++)
        for (int dx = -R; dx <= R; dx++) {
            const int nx = cx + dx, ny = cy + dy;
            int blocked;
            if (nx < 0 || ny < 0 || nx >= g_gridW || ny >= g_gridH) blocked = 1;
            else blocked = g_grassBlock[(size_t)ny * g_gridW + nx];
            if (!blocked) continue;
            /* the cell occupies [nx, nx+1) x [ny, ny+1) on the ground */
            float ex = 0.0f, ez = 0.0f;
            if (wx < (float)nx)            ex = (float)nx - wx;
            else if (wx > (float)(nx + 1)) ex = wx - (float)(nx + 1);
            if (wz < (float)ny)            ez = (float)ny - wz;
            else if (wz > (float)(ny + 1)) ez = wz - (float)(ny + 1);
            const float d = sqrtf(ex * ex + ez * ez);
            if (d < best) best = d;
        }
    return best;
}

/* Does blade (cx, cy, slot) exist, and where. The whole placement rule, in one place, so
   the counting pass and the writing pass cannot drift apart.

   The position is UNIFORM inside the cell rather than a jittered grid, and that is a
   requirement of the LOD rather than laziness: the first N slots of a cell have to be a
   fair sample of the cell at EVERY N, and the prefix of a jittered grid is a
   corner biased subset unless it is permuted first. A uniform hash is fair at every
   prefix by construction.

   The blade exists only where the mask says the ART is grass under it, so the verge
   along a road or a cliff is cut at the art's own texel and the field thins into it
   instead of stopping on a cell boundary. */
bool grass_blade_at(int cx, int cy, int slot, GrassBlade* out)
{
    if (g_grassBlock[(size_t)cy * g_gridW + cx]) return false;
    if (g_grassCellCov[(size_t)cy * g_gridW + cx] == 0) return false;

    const unsigned h1 = grass_hash(cx, cy, (unsigned)slot * 2u);
    const unsigned h2 = grass_hash(cx, cy, (unsigned)slot * 2u + 1u);
    const float fx = (float)(h1 & 0xffffu) * (1.0f / 65536.0f);
    const float fz = (float)((h1 >> 16) & 0xffffu) * (1.0f / 65536.0f);

    const int tx = cx * GRASS_MASK_RES + (int)(fx * (float)GRASS_MASK_RES);
    const int ty = cy * GRASS_MASK_RES + (int)(fz * (float)GRASS_MASK_RES);
    if (!grass_mask_get(tx, ty)) return false;

    out->x = (float)cx + fx;
    out->z = (float)cy + fz;
    /* PLANAR over the drawn triangle, not bilinear over the cell. terrain_y
       (cnc_eyes.cpp:1188-1211) samples exactly the two triangles draw_terrain
       rasterises; a bilinear patch is a different surface by up to 0.121 cell on a real
       map, and that gap is precisely what makes things standing on a slope float. */
    out->y  = terrain_y(out->x, out->z);
    out->sd = grass_skirt_dist(cx, cy, out->x, out->z);
    out->hgt   = (unsigned char)(h2 & 0xffu);
    out->yaw   = (unsigned char)((h2 >> 8) & 0xffu);
    out->phase = (unsigned char)((h2 >> 16) & 0xffu);
    return true;
}

/* Write one tile, slot major, into `out`; with `out` NULL it only counts. Returns the
   blade count and fills the tile's cumulative table.

   Slot major is the single inverted loop nest that makes the count based LOD work. Cell
   major would make "draw the first N blades" a set of fully grassed cells beside bald
   ones, which is a visible seam that moves with the camera. */
unsigned grass_emit_tile(GrassTile& t, int denMax, float tipRise, GrassVert* out)
{
    const int x0 = t.cx, y0 = t.cy;
    const int x1 = (x0 + GRASS_TILE < g_gridW) ? x0 + GRASS_TILE : g_gridW;
    const int y1 = (y0 + GRASS_TILE < g_gridH) ? y0 + GRASS_TILE : g_gridH;
    unsigned n = 0;
    float ylo = 1.0e9f, yhi = -1.0e9f;

    for (int s = 0; s < GRASS_SLOTS; s++) {
        if (s < denMax) {
            for (int y = y0; y < y1; y++)
                for (int x = x0; x < x1; x++) {
                    GrassBlade b;
                    if (!grass_blade_at(x, y, s, &b)) continue;
                    if (out) {
                        const float ps = g_grassPosScale;
                        /* The scale above guarantees x and z fit; y is a heightmap byte
                           over 64 minus the base level, so it cannot leave +-4 cells and
                           cannot reach +-1024 units. The clamp is here so that a pack
                           with a corrupt base can only draw a blade in the wrong place,
                           never wrap it to the opposite corner of the map. */
                        GLshort px = grass_short(b.x * ps);
                        GLshort py = grass_short(b.y * ps);
                        GLshort pz = grass_short(b.z * ps);
                        GLshort sd = grass_short(b.sd * GRASS_SD_STEP);
                        /* gl_Color.a must BE slot/127, so the draw's uSlotCut = sc/127
                           compares against it with no scaling in between. The rounding
                           error of the byte is under one part in 510 of the range,
                           which is far inside the fade band. */
                        const GLubyte sb = (GLubyte)((s * 255 + 63) / (GRASS_SLOTS - 1));
                        GrassVert* v = out + (size_t)n * 4;
                        for (int k = 0; k < 4; k++) {
                            v[k].px = px; v[k].py = py; v[k].pz = pz;
                            v[k].sd = sd;
                            v[k].hgt = b.hgt; v[k].yaw = b.yaw;
                            v[k].phase = b.phase; v[k].slot = sb;
                        }
                        /* 0 root left, 1 root right, 2 tip left, 3 tip right. The shared
                           index list below draws (0,1,2) and (2,1,3), the same SW to NE
                           split the console's own terrain uses. Culling is off for grass,
                           so the winding is free. */
                        v[0].side = (GLshort)-32767; v[0].b2t = 0;
                        v[1].side = (GLshort) 32767; v[1].b2t = 0;
                        v[2].side = (GLshort)-32767; v[2].b2t = (GLshort)32767;
                        v[3].side = (GLshort) 32767; v[3].b2t = (GLshort)32767;
                    }
                    if (b.y < ylo) ylo = b.y;
                    if (b.y > yhi) yhi = b.y;
                    n++;
                }
        }
        t.cum[s] = (unsigned short)(n > 65535u ? 65535u : n);
    }
    t.blades = n;
    /* The BLADE bracket, not the root bracket. ylo and yhi were gathered from roots, so
       the top carries the tallest tip the height dial's range can grow; without it a
       cull built from the box drops tiles whose grass is still in frame. */
    t.y0 = (n > 0) ? ylo : 0.0f;
    t.y1 = (n > 0) ? yhi + tipRise : 0.0f;
    return n;
}

bool grass_geometry_build(const GrassBakeCfg& cfg)
{
    if (!grass_buf_load()) return false;

    int denMax = cfg.den_max;
    if (denMax < 1) denMax = 1;
    if (denMax > GRASS_SLOTS) denMax = GRASS_SLOTS;

    /* How far a tip stands above its root at the bake ceiling, in cells, which is the
       same unit the world heights are in. Read from the RANGE ceilings and not from the
       live dials, like every other baked quantity here, so moving the height slider
       cannot invalidate the buffer. It is passed to the emit rather than reached for,
       because g_grassCfg is not assigned until after this function returns. */
    const float tipRise = cfg.height_ceiling * (1.0f + cfg.vary_ceiling);

    g_grassPosScale = grass_pos_scale_for(g_gridW, g_gridH);
    g_grassTilesX = (g_gridW + GRASS_TILE - 1) / GRASS_TILE;
    g_grassTilesY = (g_gridH + GRASS_TILE - 1) / GRASS_TILE;
    g_grassTile.assign((size_t)g_grassTilesX * g_grassTilesY, GrassTile());

    /* PASS 1, the count. It exists so the refusal below can name an EXACT number and so
       the allocation that follows is exact and happens once. It costs one extra walk of
       about a million hash pairs, which is single digit milliseconds. */
    unsigned long total = 0;
    for (int ty = 0; ty < g_grassTilesY; ty++)
        for (int tx = 0; tx < g_grassTilesX; tx++) {
            GrassTile& t = g_grassTile[(size_t)ty * g_grassTilesX + tx];
            t.cx = (unsigned short)(tx * GRASS_TILE);
            t.cy = (unsigned short)(ty * GRASS_TILE);
            t.vert0 = (unsigned int)(total * 4);
            total += grass_emit_tile(t, denMax, tipRise, NULL);
        }

    const unsigned long bytes = total * 4ul * (unsigned long)sizeof(GrassVert);
    if (bytes > (unsigned long)GRASS_VBO_BUDGET) {
        /* THE SECOND REFUSAL, and it is loud on purpose. A whole map static buffer is
           the one decision that cannot absorb being wrong about the map size, so when it
           does not fit it says what it would have cost, which constant stopped it, and
           what ceiling WOULD have fitted, rather than silently halving something. */
        const int fits = (int)((unsigned long)GRASS_VBO_BUDGET / (bytes / (unsigned long)denMax));
        fprintf(stderr, "GRASS|refused|scen=%s grid=%dx%d needs %lu blades = %.2f MiB "
                        "at density ceiling %d; GRASS_VBO_BUDGET is %.2f MiB. "
                        "A ceiling of %d would fit. No grass this map; "
                        "the rest of the Enhanced chain is unaffected.\n",
                g_pack.scen, g_gridW, g_gridH, total, (double)bytes / 1048576.0,
                denMax, (double)GRASS_VBO_BUDGET / 1048576.0, fits > 0 ? fits : 1);
        g_grassTile.clear();
        return false;
    }
    if (total == 0) return false;

    /* PASS 2, the write. One allocation, one upload, never touched again. */
    {
        std::vector<GrassVert> v(total * 4);
        for (size_t i = 0; i < g_grassTile.size(); i++) {
            GrassTile& t = g_grassTile[i];
            if (t.blades == 0) continue;
            grass_emit_tile(t, denMax, tipRise, &v[t.vert0]);
        }
        const unsigned long want = (unsigned long)(v.size() * sizeof(GrassVert));
        gr_glGenBuffers(1, &g_grassVBO);
        gr_glBindBuffer(GL_ARRAY_BUFFER, g_grassVBO);
        /* Drain first, so the error read after the upload can only be the upload's. */
        for (int e = 0; e < 16 && glGetError() != GL_NO_ERROR; e++) { }
        gr_glBufferData(GL_ARRAY_BUFFER, (FxGLsizeiptr)want, &v[0], GL_STATIC_DRAW);
        if (!grass_store_made(GL_ARRAY_BUFFER, want, "vertex")) return false;
    }

    /* THE SHARED INDEX LIST. Every tile has the same 4 vertex blade stride, so one list
       of tile relative indices serves all of them, at any map size. A tile is reached by
       moving the three attribute pointers to its first vertex, because GL 2.1 has no
       glDrawElementsBaseVertex: that arrived in 3.2. */
    {
        const int maxBlades = GRASS_TILE * GRASS_TILE * GRASS_SLOTS;
        std::vector<unsigned short> idx((size_t)maxBlades * 6);
        for (int b = 0; b < maxBlades; b++) {
            const unsigned short o = (unsigned short)(b * 4);
            idx[(size_t)b * 6 + 0] = (unsigned short)(o + 0);
            idx[(size_t)b * 6 + 1] = (unsigned short)(o + 1);
            idx[(size_t)b * 6 + 2] = (unsigned short)(o + 2);
            idx[(size_t)b * 6 + 3] = (unsigned short)(o + 2);
            idx[(size_t)b * 6 + 4] = (unsigned short)(o + 1);
            idx[(size_t)b * 6 + 5] = (unsigned short)(o + 3);
        }
        const unsigned long want = (unsigned long)(idx.size() * sizeof(unsigned short));
        gr_glGenBuffers(1, &g_grassIBO);
        gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_grassIBO);
        for (int e = 0; e < 16 && glGetError() != GL_NO_ERROR; e++) { }
        gr_glBufferData(GL_ELEMENT_ARRAY_BUFFER, (FxGLsizeiptr)want,
                        &idx[0], GL_STATIC_DRAW);
        if (!grass_store_made(GL_ELEMENT_ARRAY_BUFFER, want, "index")) return false;
    }

    /* UNBIND BOTH TARGETS BEFORE RETURNING, and this is not tidiness.
       With an ARRAY_BUFFER left bound, a later glVertexPointer given a HOST pointer is
       reinterpreted as a byte OFFSET into that buffer. glGetError returns GL_NO_ERROR
       after both the pointer call and the draw, and the draw puts nothing on screen;
       glBegin/glEnd is immune, which is what makes the failure selective and impossible
       to find by looking at the frame. tree3d_arrays_on (cnc_eyes.cpp:7932-7943) and
       draw_tiberium_solid (cnc_eyes.cpp:8149-8218) both use host pointers and both run
       later in the frame than grass. Leave a buffer bound here and every tree and every
       tiberium crystal in the game disappears, with no error anywhere. */
    gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

    g_grassBlades = (unsigned)total;
    g_grassBytes  = (unsigned)bytes;
    fprintf(stderr, "GRASS|vbo|scen=%s|grid=%dx%d|tiles=%dx%d|den_max=%d|blades=%lu|"
                    "vbo=%.2f MiB|idx=%d B|pos_scale=%.0f\n",
            g_pack.scen, g_gridW, g_gridH, g_grassTilesX, g_grassTilesY, denMax, total,
            (double)bytes / 1048576.0,
            GRASS_TILE * GRASS_TILE * GRASS_SLOTS * 6 * 2, g_grassPosScale);
    return true;
}

/* One texel a CELL, RGB = the drawn ground's own colour, A = the cell's grass coverage.
   GL_LINEAR and GL_CLAMP_TO_EDGE, so a blade's root reads a smooth field interpolated
   between the four surrounding cell centres rather than a step at every cell boundary.
   With uFieldScale = (1/gridW, 1/gridH), sampling at the root's world xz lands on the
   cell centre exactly, which is the convention water_mod.h:1530 already uses.

   THE COLOUR STORED HERE IS THE RAW ATLAS COLOUR, not the ground as drawn. The console's
   combiner is out = (texel - tint) * lit (cnc_eyes.cpp:6498-6501), and BOTH of those
   terms move with the shroud every tick, so they belong in the live per corner texture
   the draw path owns, not in this one. A blade that skips them is about 59% too bright
   on level ground and reads as a sticker.

   AND THE LIGHT TERM IS NOT terrain_shade. Under ENHANCED, which is the only tier grass
   runs in, draw_terrain sends a FLAT 160/255 and never calls terrain_shade at all:
   cnc_eyes.cpp:6809-6815 is
       const bool oneSun = g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals;
       const float flat  = 160.0f / 255.0f;
       const float s00   = (oneSun ? flat : terrain_shade(c.x, c.y)) * k00;
   with both dials defaulting to 1, and the slope arriving later from the post chain. The
   live texture's light term must be that whole expression times shroud_corner_vis, or
   the blade root is darkened by a term the ground beneath it was not drawn with.

   THE SHROUD RIDES IN THAT LIVE TEXTURE TOO, and it is not free from draw order. The
   blanket is translucent by design: a mapped but unseen cell is covered at
   SHROUD_DARK_ALPHA 0.45 and the feather band is capped at SHROUD_SOFT_MAXA 0.784
   (shroud_mod.h:358, :486). Call that per corner alpha a. The ground beneath it has
   ALREADY been multiplied by 1 - a in its own vertex colour, so a ground pixel in the
   feather band ends at albedo * (1 - a)^2, while a blade carrying only the vertex term
   ends at albedo * (1 - a): 1.8x the ground it stands in at a = 0.45 and 4.6x at the
   ceiling, a bright ring of lit grass along the whole reveal perimeter. Neither layer
   writes depth (the blanket's writes are off at shroud_mod.h:400 and :662, and grass
   leaves none behind by design), so ORDER alone decides it: grass_draw must run BEFORE
   shroud_dispatch_draw, and the blanket then covers the blades as it covers the ground.
   shroud_corner_vis (shroud_mod.h:567) is the same per corner coverage array the
   blanket's own fade uses, so a blade multiplied by it cannot disagree with the blanket
   about where the edge is. */
bool grass_colour_build(void)
{
    if (g_grassCellCov.empty()) return false;
    const int ai = terrain_atlas_index();
    std::vector<unsigned char> atl;
    int aw = 0, ah = 0, auw = 0, auh = 0;
    const bool ra=water_src_ra();
    const bool have=!ra && grass_atlas_readback(ai,atl,&aw,&ah,&auw,&auh);

    std::vector<unsigned char> px((size_t)g_gridW * g_gridH * 4, 0);
    std::vector<unsigned char> written((size_t)g_gridW * g_gridH, 0);
    long sr = 0, sg = 0, sb = 0, sn = 0;

    const std::vector<PackCell>& cells=water_cells();
    for(size_t i=0;i<cells.size();i++) {
        const PackCell& c=cells[i];
        if (c.x < 0 || c.y < 0 || c.x >= g_gridW || c.y >= g_gridH) continue;
        const size_t ci = (size_t)c.y * g_gridW + c.x;
        unsigned char* o = &px[ci * 4];
        o[3] = g_grassCellCov[ci];
        if (!have) {
            /* No readback (a sheet past the size guard, or a driver that refused). Fall
               back to the cell's own average, which the pack already carries per texture
               set for the radar (cnc_eyes.cpp:998-1001, filled at :2084 and :6623). It is
               a coarser answer, not a wrong one. */
            const int ts = terrain_texset_drawn();
            const int ix = (ts >= 0 && ts < 4) ? ts : 0;
            o[0] = c.avg[ix][0]; o[1] = c.avg[ix][1]; o[2] = c.avg[ix][2];
            if(ra)for(int channel=0;channel<3;channel++)o[channel]=(unsigned char)(g_clearBlend.means[0][channel]*255.0f);
            written[ci] = 1;
            continue;
        }
        /* Average the DRAWN sheet over this cell's GRASS texels only, so the blade takes
           the colour of the grass beside it and not the average of the grass and the road
           it shares a tile with. Cells with no grass texels fall back to every opaque
           texel, so a GL_LINEAR sample taken near the boundary has something real to
           interpolate towards instead of black. */
        long ar = 0, ag = 0, ab = 0, an = 0, br = 0, bg = 0, bb = 0, bn = 0;
        for (int j = 0; j < GRASS_MASK_RES; j++) {
            const float fv = ((float)j + 0.5f) / (float)GRASS_MASK_RES;
            int ty = (int)((c.v0 + (c.v1 - c.v0) * fv) * (float)auh);
            if (ty < 0) ty = 0; else if (ty >= ah) ty = ah - 1;
            for (int k = 0; k < GRASS_MASK_RES; k++) {
                const float fu = ((float)k + 0.5f) / (float)GRASS_MASK_RES;
                int tx = (int)((c.u0 + (c.u1 - c.u0) * fu) * (float)auw);
                if (tx < 0) tx = 0; else if (tx >= aw) tx = aw - 1;
                const unsigned char* q = &atl[((size_t)ty * aw + tx) * 4];
                if (q[3] < 128) continue;
                br += q[0]; bg += q[1]; bb += q[2]; bn++;
                if (!grass_mask_get(c.x * GRASS_MASK_RES + k, c.y * GRASS_MASK_RES + j))
                    continue;
                ar += q[0]; ag += q[1]; ab += q[2]; an++;
            }
        }
        if (an > 0) {
            o[0] = (unsigned char)(ar / an); o[1] = (unsigned char)(ag / an);
            o[2] = (unsigned char)(ab / an);
            sr += ar / an; sg += ag / an; sb += ab / an; sn++;
            written[ci] = 1;
        } else if (bn > 0) {
            o[0] = (unsigned char)(br / bn); o[1] = (unsigned char)(bg / bn);
            o[2] = (unsigned char)(bb / bn);
            written[ci] = 1;
        }
    }
    /* Cells the pack does not list keep the map's mean grass colour rather than black,
       for the same interpolation reason. */
    if (sn > 0) {
        const unsigned char mr = (unsigned char)(sr / sn), mg = (unsigned char)(sg / sn),
                            mb = (unsigned char)(sb / sn);
        for (size_t i = 0; i < (size_t)g_gridW * g_gridH; i++) {
            if (written[i]) continue;
            unsigned char* o = &px[i * 4];
            o[0] = mr; o[1] = mg; o[2] = mb;
        }
    }

    const unsigned clearSignature=fx_texset_get()==FX_TEX_ENH ? clear_blend_colour_signature() : 0;
    if(clearSignature)for(int z=0;z<g_gridH;++z)for(int x=0;x<g_gridW;++x)
        clear_blend_grass_colour(x,z,&px[((size_t)z*g_gridW+x)*4]);
    g_grassClearSignature=clearSignature;

    /* Same contract as the readback above, and for the same reason: the colour build is
       the one thing here a texture set flip runs mid frame, so the upload of the field
       puts the caller's binding back instead of a bare 0. */
    GLint prevBind = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevBind);
    if (!g_grassGroundTex) glGenTextures(1, &g_grassGroundTex);
    glBindTexture(GL_TEXTURE_2D, g_grassGroundTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, g_gridW, g_gridH, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    glBindTexture(GL_TEXTURE_2D, (GLuint)prevBind);

    g_grassAtlas = ai;
    g_grassAtlasGL = (ai >= 0 && ai < (int)g_pack.tex.size()) ? g_pack.tex[ai].gl : 0;
    fprintf(stderr, "GRASS|colour|scen=%s|atlas=%d|readback=%s|field=%dx%d|clearblend=%u\n",
            g_pack.scen, ai, have ? "gpu" : "cell averages", g_gridW, g_gridH,g_grassClearSignature);
    return true;
}

void grass_free(void)
{
    if (g_grassBufReady) {
        if (g_grassVBO) gr_glDeleteBuffers(1, &g_grassVBO);
        if (g_grassIBO) gr_glDeleteBuffers(1, &g_grassIBO);
    }
    g_grassVBO = g_grassIBO = 0;
    if (g_grassGroundTex) glDeleteTextures(1, &g_grassGroundTex);
    g_grassGroundTex = 0;
    g_grassTile.clear();
    g_grassMask.clear();
    g_grassCellCov.clear();
    g_grassBlock.clear();
    g_grassNearBlock.clear();
    g_grassTilesX = g_grassTilesY = 0;
    g_grassMaskW = g_grassMaskH = 0;
    g_grassSdRange = 1.0f; g_grassSdCells = 1;
    g_grassBlades = g_grassBytes = 0;
    g_grassScen[0] = 0;
    g_grassGridW = g_grassGridH = 0;
    g_grassAtlas = -1; g_grassAtlasGL = 0;g_grassClearSignature=0;
    g_grassHave = 0;
    g_grassRefused = 0;
}

/* Build the whole field for the loaded pack. False means no grass, for a reason already
   printed: no cartridge atlas, a theater that fails the gate, a grid past the ceiling, a
   buffer past the budget, or no buffer entry points. */
bool grass_bake(const GrassBakeCfg& cfg)
{
    grass_free();

    if (g_gridW <= 0 || g_gridH <= 0) return false;
    if (g_gridW > GRASS_GRID_MAX || g_gridH > GRASS_GRID_MAX) {
        /* THE FIRST REFUSAL, before a single texel is read. Do not assume 64x64: the run
           folder holds 91 mission packs at 64x64, two user maps at 128x128 and one at
           256x256, and the 256 one at this bake ceiling is 512 MiB of vertices for a
           buffer that is never rewritten. C3D_MAP_MAX is 256 (c3d_ceiling.h:45), so the
           renderer will happily load it; grass is the thing that has to say no. The
           alternative is a residency ring over a window of tiles, which is a change to
           the residency policy alone and touches neither this layout, the index list, the
           shader nor the draw path. */
        fprintf(stderr, "GRASS|refused|scen=%s grid=%dx%d exceeds GRASS_GRID_MAX %d. "
                        "A whole map static buffer is not the right shape for a map this "
                        "size; it needs a residency ring. No grass this map; the rest of "
                        "the Enhanced chain is unaffected.\n",
                g_pack.scen, g_gridW, g_gridH, GRASS_GRID_MAX);
        return false;
    }

    /* The buffer entry points, before a single texel is read. They are a property of the
       driver and not of the pack, so a driver without them refuses here instead of paying
       for a mask pass and a count pass it is about to throw away. The geometry build asks
       again and the loader latches, so the second ask is one branch. */
    if (!grass_buf_load()) return false;

    g_grassSdRange = grass_sd_range_of(cfg);
    g_grassSdCells = (int)ceilf(g_grassSdRange);
    if (g_grassSdCells < 1) g_grassSdCells = 1;

    /* The number that drives what the bake COSTS is this radius, not the height dial
       that was moved to get it. Both skirt searches are square in it, the per blade one
       is paid twice because the counting pass runs the same placement as the writing
       pass, and a bigger radius also flags more cells as near block, so the bill grows
       faster than the square. A radius of 2 measures as free; past that it is worth
       saying out loud, because otherwise a taller blade buys a slower load with no
       other symptom. This warns and does not refuse: the bake is correct at every
       radius, and the fault worth fixing is the silence, not the cost. */
    if (g_grassSdCells > 2) {
        fprintf(stderr, "GRASS|slow|scen=%s skirt range %.3f cells rounds to a search "
                        "radius of %d, so each search is %d tests a cell against 25 at "
                        "the default radius of 2, and the per blade search is paid "
                        "twice. Expect a longer bake. Lower the height range ceiling "
                        "or the height variation range ceiling to bring it down.\n",
                g_pack.scen, g_grassSdRange, g_grassSdCells,
                (2 * g_grassSdCells + 1) * (2 * g_grassSdCells + 1));
    }

    if (!grass_mask_build(cfg))     { grass_free(); return false; }
    if (!grass_geometry_build(cfg)) { grass_free(); return false; }
    if (!grass_colour_build())      { grass_free(); return false; }

    grass_bake_stamp(cfg);
    g_grassHave = 1;
    return true;
}

/* The guard the draw path calls on its first line every frame, the way water_fx_draw
   calls water_field_sync (water_mod.h:1464).

   THREE OUTCOMES, not two, and the middle one is the point. A --texset flip changes only
   the sheet the ground is DRAWN from, so it must repaint the grass and MUST NOT rebuild
   the mask: the mask comes from the cartridge sheet and rebuilding it off the DOS sheet
   would carpet every road in grass. So an atlas change rebuilds the colour alone, which
   is also four fifths cheaper than a full bake.

   Every value the build READS is compared, including the two dials, because a build time
   value that is not compared is a dead slider in the panel and the cfg file round trips
   it perfectly while it does nothing. water_field_sync carries exactly this at
   water_mod.h:775 and says so. The grid HEIGHT is compared as well as the width: a pack
   that changes only in H would otherwise keep a stale field.

   AND A REFUSAL IS REMEMBERED. Every failure exit leaves the field empty, so with no
   memory of it this guard would re-run the whole refused bake on the next frame, and on
   every frame after that, for the rest of the mission: the buffer budget is only reached
   after the full texel mask, 3072 by 3072 on a 128 cell map, and the entire count pass,
   and the refusal prints its line again each time, on a map where grass draws nothing.
   So a refused bake stamps what it read exactly as a built one does, and the comparison
   below stays in charge of when to try again. A new pack, a new play rectangle or a
   dragged dial gets a fresh attempt and a fresh message; nothing else does. The density
   ceiling is the one that has to keep working, because the budget refusal names the
   ceiling that WOULD have fitted. */
bool grass_bake_sync(const GrassBakeCfg& cfg)
{
    /* What the last ATTEMPT read, whether it built or refused. */
    const bool changed =
           g_grassNativeMask != grass_native_mask_wanted()
        || strcmp(g_grassScen, g_pack.scen) != 0
        || g_grassGridW != g_gridW || g_grassGridH != g_gridH
        || g_grassRect[0] != g_mapX || g_grassRect[1] != g_mapY
        || g_grassRect[2] != g_mapW || g_grassRect[3] != g_mapH
        || g_grassCfg.theater_cut    != cfg.theater_cut
        || g_grassCfg.colour_sd      != cfg.colour_sd
        || g_grassCfg.den_max        != cfg.den_max
        || g_grassCfg.height_ceiling != cfg.height_ceiling
        || g_grassCfg.vary_ceiling   != cfg.vary_ceiling
        || g_grassCfg.pitch_min      != cfg.pitch_min
        || g_grassCfg.fovy_max       != cfg.fovy_max;

    if (!g_grassHave || changed) {
        if (!changed && g_grassRefused) return false;
        if (grass_bake(cfg)) { g_grassRefused = 0; return true; }
        /* Something the bake READS has changed, so an attempt was made. It refused, and
           freeing the field cleared the very keys the comparison above reads, so they are
           recorded again here; that is what makes the next frame one branch rather than
           another mask pass. */
        g_grassRefused = 1;
        grass_bake_stamp(cfg);
        return false;
    }

    const int ai = terrain_atlas_index();
    const GLuint gl = (ai >= 0 && ai < (int)g_pack.tex.size()) ? g_pack.tex[ai].gl : 0;
    /* The GL NAME as well as the index, because terrain_remaster_ensure
       (cnc_eyes.cpp:6568) builds the Remaster atlas LAZILY, minutes into a session, and
       the index does not move when it does. water_mod.h:774 makes the same comparison. */
    if (ai != g_grassAtlas || gl != g_grassAtlasGL
        || g_grassClearSignature != (fx_texset_get()==FX_TEX_ENH ? clear_blend_colour_signature() : 0))
        return grass_colour_build();
    return true;
}

/* ---------- grass_draw.h ---------- */

/* ---------------------------------------------------------------------------------- *
 *  1. THE VERTEX PROGRAM.
 * ---------------------------------------------------------------------------------- */
const char* GRASS_VS =
    "#version 120\n"
    /* the bake's own scales: the draw does not get to invent these */
    "uniform float uPosScale, uSideScale, uB2TScale, uSdScale;\n"
    /* geometry, all live dials */
    "uniform float uHeight, uVary, uWidth, uTaper, uLean, uSkirt;\n"
    /* the wind, one bearing over the map */
    "uniform vec2  uWindDir;\n"
    "uniform vec2  uK1, uK2;\n"           /* wave vectors, cells^-1                    */
    "uniform float uPh1, uPh2, uPh3;\n"   /* three phases, each folded to [0,1) in double */
    "uniform float uBend, uArc, uShiver;\n"
    "uniform vec3  uTouch;\n"        /* where the pointer stands on the ground, and how hard */
    "uniform float uTouchR;\n"       /* how far that reaches, in cells                       */
    /* the fields */
    "uniform sampler2D uGround;\n"        /* unit 0: per cell, rgb ground, a coverage   */
    "uniform sampler2D uCrush;\n"         /* unit 1: r press, g cover, b shroud, a trample */
    "uniform vec2  uFieldScale;\n"        /* 1/gridW, 1/gridH, both fields              */
    "uniform float uLit;\n"               /* the light draw_terrain sends this frame    */
    /* the LOD and the colour patch */
    "uniform vec2  uCamXZ;\n"             /* the eye on the ground plane, in cells      */
    "uniform vec2  uFade;\n"              /* x the last cell with a blade, y 1 / band   */
    "uniform float uDensity;\n"           /* the dial in blades a cell, clamped         */
    "uniform float uTrampleLife;\n"       /* seconds the trample clock runs, achieved   */
    "uniform float uTrampleFade;\n"       /* seconds of it that are the fade out        */
    "uniform float uPatchLen;\n"          /* cells between colour patches               */
    /* out */
    "varying vec4  vShape;\n"             /* x b2t, y side, z keep, w patch             */
    "varying vec4  vGnd;\n"               /* rgb the ground colour, a the light         */
    "void main() {\n"
    "    vec3  root = gl_Vertex.xyz * uPosScale;\n"            /* world cells           */
    "    float side = gl_MultiTexCoord0.x * uSideScale;\n"     /* -1 .. +1              */
    "    float b2t  = gl_MultiTexCoord0.y * uB2TScale;\n"      /*  0 .. 1               */
    "    float sd   = gl_MultiTexCoord0.z * uSdScale;\n"       /* cells to an edge      */
    "    float hgt  = gl_Color.r;\n"
    "    float yaw  = gl_Color.g * 6.2831853;\n"
    "    float beat = gl_Color.b;\n"
    "    float slot = gl_Color.a;\n"                           /* the slot byte / 255   */
    "    vec2  sideDir = vec2(cos(yaw), sin(yaw));\n"
    "    vec2  fwd     = vec2(-sideDir.y, sideDir.x);\n"
    /* THE BLADE'S OWN HEIGHT. hgt is a flat draw in [0,1] from the bake's integer hash,
       so the dial's value and the dial's spread are both live here. The bake sizes its
       silhouette skirt from the TOP of both ranges, which is what stops the height
       slider invalidating the whole buffer. */
    "    float bh = uHeight * (1.0 + uVary * (hgt * 2.0 - 1.0));\n"
    "    if (bh < 0.0) bh = 0.0;\n"
    "\n"
    /* THE TWO FIELD READS, BOTH AT THE ROOT AND BOTH IN THE VERTEX STAGE. The root is
       identical on the four corners, so every varying below is CONSTANT across the card
       and the blade fades, presses and takes its colour AS ONE THING. Read per fragment
       instead, a leaning tip samples the road it is leaning over, and a blade crossed by
       a tread dissolves from the tip downward, which is not what a wheel does to grass.
       texture2DLod is the vertex-stage form; the vertex texture units are 16 here and
       GL_LINEAR works in the vertex stage, both measured. */
    "    vec2  fuv = root.xz * uFieldScale;\n"
    "    vec4  fld = texture2DLod(uGround, fuv, 0.0);\n"
    "    vec4  crs = texture2DLod(uCrush, fuv, 0.0);\n"
    "    float tread  = clamp(crs.r, 0.0, 1.0);\n"
    "    float cover  = clamp(crs.g, 0.0, 1.0);\n"
    "    float shroud = clamp(crs.b, 0.0, 1.0);\n"
    "    float trample = clamp(crs.a, 0.0, 1.0);\n"
    /* THE LIGHT IS THE GROUND'S OWN, NOT A SECOND ONE. draw_terrain sends
       (oneSun ? 160/255 : terrain_shade) times the shroud byte as its vertex alpha
       (game/cnc_eyes.cpp:6809-6815), and under ENHANCED with the shipped dials that is
       a FLAT 160/255 with the slope arriving later from the post chain. uLit carries
       the same expression, and the shroud comes from the same per-corner array. */
    "    float lit = uLit * shroud;\n"
    "    vGnd = vec4(fld.rgb * lit, lit);\n"
    "\n"
    /* WHETHER THIS BLADE EXISTS AT ALL. Four independent reasons it might not, and all
       four are one multiply so a blade never half-exists in one term and fully in
       another.
         THE LOD: the cut-off is THIS BLADE'S OWN, taken from its root. keep is
           clamp(sc - s) in slot units, where sc is uDensity times the smoothstepped
           range and s is this blade's WHOLE slot number, and the host draws
           cum[floor(sc)] blades for the NEAREST ground in the tile, so every blade the
           cut could still want is present and the ones past their own cut leave through
           the clip volume just below. The blade ON the cut-off is worth the fractional
           part and every blade under it is worth 1, so the count and the fade name the
           same number in a uniform tile and a ragged one alike, and neither the density
           dial nor the distance thinning can pop. Reading the range per TILE instead
           quantises the thinning to four cells against a band that is a little over one
           tile wide at the shipped distance and under half a tile at the dial's
           minimum, which turns the far edge of the field into a straight tile boundary
           with most of a full count of blades on one side of it. The root is identical
           on the four corners, so this range is constant across the card like every
           other term here.
           s IS RECOVERED FROM THE BYTE AND NOT USED AS A FRACTION. The vertex carries
           the slot as a byte holding round(255 * s / 127), so its normalised value is
           s/127 only to within half a byte step, and a difference scaled by 127 turns
           that step into a quarter of a whole slot: at the instant the count first
           admits slot s the fade would read up to 0.247 instead of 0, and above slot
           63 the sign flips and a counted blade is discarded for the first quarter of
           its slot. The byte is always 2s or 2s + 1, so floor(byte * 127.5 + 0.25) is
           exactly s for all 128 slots and the two sides of the LOD share one integer
           axis. It stays exact if the bake ever stores a plain 2s instead.
         THE COVER: a building or a hull has claimed this ground.
         THE TRAMPLE: ground a hull has stood on. The field holds a clock there, 1.0
           while the hull is on it and falling at a fixed rate once it has gone, so its
           age is (1 - a) times the clock's life in simulated seconds. The blade, already
           laid flat by the press channel, fades out over the first uTrampleFade seconds
           of that and then grows back over the rest, linearly, which is the same shape
           the cover channel has always regrown with. At a = 0 nothing has touched the
           ground, or it has fully regrown, and the term is 1 either way. Under the hull
           itself the age is 0 and the blade stands at full strength, lying flat where the
           hull hides it; that is what keeps it out of the silhouette without removing it,
           so the fade the player watches starts when the vehicle leaves.
         THE SKIRT: sd is the baked distance to the nearest static silhouette edge, and
           uSkirt is the ground run a live blade's own screen height covers at the
           camera's tilt, which is a cotangent and not a secant of it. Fading
           over that band is what stops a blade putting ink over the sea, a cliff or the
           map rim, where the keystone inverts and the post chain would ring it with a
           dark halo. */
    "    float kd = clamp((uFade.x - length(root.xz - uCamXZ)) * uFade.y, 0.0, 1.0);\n"
    "    kd = kd * kd * (3.0 - 2.0 * kd);\n"
    "    float keep = clamp(uDensity * kd - floor(slot * 127.5 + 0.25), 0.0, 1.0);\n"
    "    keep *= 1.0 - cover;\n"
    "    if (trample > 0.0) {\n"
    "        float age = (1.0 - trample) * uTrampleLife;\n"
    "        keep *= age < uTrampleFade\n"
    "              ? 1.0 - smoothstep(0.0, uTrampleFade, age)\n"
    "              : clamp((age - uTrampleFade) / max(uTrampleLife - uTrampleFade, 1.0e-4),\n"
    "                      0.0, 1.0);\n"
    "    }\n"
    "    keep *= smoothstep(0.0, max(uSkirt, 1.0e-4), sd);\n"
    "    if (keep <= 0.0) {\n"
    /* OFF THE CLIP VOLUME, NOT A DISCARD. All four corners take the same point, so the
       two triangles are clipped whole and never reach the rasteriser. */
    "        vShape = vec4(0.0); gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return;\n"
    "    }\n"
    "\n"
    /* THE CARD, before the wind. The width tapers toward the tip and the resting lean
       is anchored by b2t squared so the ROOT does not move; both are live dials, because
       the bake writes the card at unit half width and unit height and lets the shader
       scale it. A width or a height read at bake time is a dead slider that still round
       trips through the cfg file, which is the worst kind of dead control. */
    "    float w = uWidth * 0.5 * mix(1.0, uTaper, b2t) * side;\n"
    "    vec3  off = vec3(sideDir.x * w, bh * b2t, sideDir.y * w);\n"
    "    off.xz += fwd * (uLean * bh * b2t * b2t);\n"
    "\n"
    /* THE GUST IS A TRAVELLING WAVE, NOT ONE GLOBAL SINE. Two waves at two wavelengths
       and two slightly different bearings, so they beat and the gust front is not a
       ruled line crossing the field. The tree's own amp is one sine with a per-tree
       phase, so a wood breathes in unison; with grass beside it that difference will be
       visible, and it is on purpose.
       NEITHER TERM GROWS WITH THE CLOCK. uPh1..3 arrive already folded into [0,1) by
       the host, in double, and NOTHING HERE MULTIPLIES A FOLDED PHASE: sin(2pi*(uPh*1.7
       + ...)) would unfold it straight back into an unbounded number, which is why there
       are three phase uniforms rather than one with three multipliers. The other term,
       dot(root, K), is bounded by the map over the wavelength: at the 256-cell ceiling
       (game/c3d_ceiling.h:45) that diagonal is 362.04 cells and the shortest wavelength
       the dial allows is 0.8 cells, so 452.5 cycles, a sine argument of 2843 radians,
       and a float ulp there of 2.44e-4 rad = 0.014 degrees. That number is the same
       after a minute and after a week, which is the entire point. The tree's live wind
       is the counterexample and it must not be copied: it hands sin() 6.2831853 * uTime
       * 3.1 with uTime in seconds since the mission started (game/cnc_eyes.cpp:8047 with
       :7853), which is 140,241 radians after two hours and loses about one ulp of a
       frame's travel per frame after roughly 60 hours. */
    "    float s1 = sin(6.2831853 * (uPh1 + dot(root.xz, uK1)));\n"
    "    float s2 = sin(6.2831853 * (uPh2 + dot(root.xz, uK2)));\n"
    "    float gust = 0.55 + 0.45 * (0.65 * s1 + 0.35 * s2);\n"   /* 0.10 .. 1.00      */
    "\n"
    "    float bend = uBend * bh * gust * b2t * b2t;\n"
    "    off.xz += uWindDir * bend;\n"
    /* A BLADE OF FIXED LENGTH THAT LEANS OVER GETS SHORTER. Without the drop the bend is
       a pure shear, and a field of shears reads as a carpet sliding sideways, which is
       the fault the trees' first build was called out for. bend squared over twice the
       height preserves the arc length to second order and uArc carries the 1/2h. */
    "    off.y  -= uArc * bend * bend;\n"
    /* AND ITS OWN BEAT ACROSS THE WIND, or the whole field is one rigid wave. The beat
       is the bake's own byte, not a hash computed here: an integer hash of the cell and
       the slot is bit exact on every machine, which a fract(sin(dot())) is only in
       practice. */
    "    off.xz += vec2(-uWindDir.y, uWindDir.x)\n"
    "              * (uShiver * bend * sin(6.2831853 * (uPh3 + beat)));\n"
    "\n"
    /* AND THE POINTER PARTS IT. The same bend the wind uses, anchored at the root by the
       same b2t squared, but pushed radially AWAY from where the pointer is standing on
       the ground rather than along a bearing: blades lean out of the way and spring back
       as it passes, which is the whole of what makes a field feel touched rather than
       painted. Quadratic falloff so the edge of the circle is soft and its middle is
       firm; a hard-edged one drags a visible disc across the field.
       uTouch.z IS THE SWITCH as well as the strength. It is zero whenever there is no
       pointer on the map, which is every headless run, so a screenshot cannot depend on
       where a mouse happens to be and the five-run digest holds. It is also the reason
       there is no branch on a uniform here that a driver has to be trusted to skip: at
       strength zero the whole term multiplies out. */
    "    vec2  toC = root.xz - uTouch.xy;\n"
    "    float dC  = length(toC);\n"
    "    float gC  = max(0.0, 1.0 - dC / max(uTouchR, 1.0e-4));\n"
    "    float tb  = uTouch.z * bh * gC * gC * b2t * b2t;\n"
    "    off.xz   += (dC > 1.0e-4 ? toC / dC : vec2(1.0, 0.0)) * tb;\n"
    "    off.y    -= uArc * tb * tb;\n"
    "\n"
    /* CRUSHED, WHICH IS A ROTATION ABOUT THE ROOT AND NOT A SCALE. A scaled blade reads
       as mown; a rotated one reads as crushed. Under a hull the press channel climbs to
       1.0 over the flatten clock, so the blade goes down over a fraction of a second
       rather than in a frame, and it stays down while the trample clock fades it out.
       It falls along its OWN bearing, so a track leaves a chaotic mat rather than a
       combed one. Combing it away from the vehicle would need the heading stored per
       texel, and all four channels of the field are spoken for. */
    "    if (tread > 0.0) {\n"
    "        float th = tread * 1.5707963;\n"
    "        off.xz += fwd * (off.y * sin(th));\n"
    "        off.y  *= cos(th);\n"
    "    }\n"
    "\n"
    /* THE PATCH COLOUR IS WORLD SPACE AND HAS NO CLOCK IN IT AT ALL. Per-blade colour
       jitter reads as static; a low-frequency wave over the world means neighbours agree
       and the field breaks into patches, which is what a field does. The bearing is a
       unit vector, so uPatchLen is honestly in cells. */
    "    float patch = 0.5 + 0.5 * sin(6.2831853\n"
    "                  * dot(root.xz, vec2(0.5145, 0.8575)) / uPatchLen);\n"
    "    vShape = vec4(b2t, side, keep, patch);\n"
    "    gl_Position = gl_ModelViewProjectionMatrix * vec4(root + off, 1.0);\n"
    "}\n";

/* ---------------------------------------------------------------------------------- *
 *  2. THE FRAGMENT PROGRAM.  NO TEXTURE FETCH, NO LIGHTING, ONE DISCARD.
 * ---------------------------------------------------------------------------------- */
const char* GRASS_FS =
    "#version 120\n"
    "uniform vec3  uGrassCol;\n"
    "uniform float uTint, uPatch;\n"
    "uniform float uRootFade, uRootAlpha, uEdge, uAO, uTip, uGain;\n"
    "varying vec4  vShape;\n"
    "varying vec4  vGnd;\n"
    "void main() {\n"
    "    float b2t = vShape.x;\n"
    /* THE SILHOUETTE IS THE TRAPEZOID PLUS A RAMP. No cut-out texture, no alpha test and
       no dither. There is no multisample buffer and no temporal filter in this context
       to resolve either a hard cut or a dither pattern, and on a card that averages 1.35
       to 2.36 px wide an unresolved dither IS the blade. uEDGE IS A UNIFORM AND NOT A
       CONSTANT because the ramp has to be ONE SAMPLE wide and a card's own width is not:
       the host turns a pixel into a fraction of the half width per tile and sends it
       here, which is the only lever left against far-field shimmer and costs this
       program nothing. uRootAlpha arrives the same way, one sample of blade height. */
    "    float a = 1.0 - smoothstep(1.0 - uEdge, 1.0, abs(vShape.y));\n"
    "    a *= smoothstep(0.0, uRootAlpha, b2t);\n"
    "    a *= vShape.z;\n"
    /* The only discard, and it is a bandwidth backstop rather than a shape: a blade the
       LOD, the trample or the skirt has already taken to nothing costs no blend. Grass
       writes no depth, so the early depth TEST is unaffected by it. */
    "    if (a < 0.004) discard;\n"
    /* THE ROOT FADE IS COLOUR FIRST AND ALPHA SECOND, AND MOSTLY COLOUR. At b2t = 0 the
       blade IS the ground under it, so there is nothing to sort and nothing to see
       through: on a dense field what shows through an alpha-faded root is the blade
       behind it, not the ground. The alpha ramp above stays, over the bottom few percent
       only, to kill the hard line where a flat card meets the terrain. */
    "    vec3 own  = uGrassCol * (1.0 - 0.5 * uPatch + uPatch * vShape.w) * vGnd.a;\n"
    "    vec3 body = mix(own, vGnd.rgb, uTint);\n"
    "    float rf  = smoothstep(0.0, uRootFade, b2t);\n"
    "    vec3 col  = mix(vGnd.rgb, body, rf);\n"
    /* THE BLADE'S OWN VERTICAL SHADING, AND THAT IS ALL THE SHADING IT DOES. Darker at
       the root where it stands among its neighbours, paler at the tip where the sky
       reaches it. THERE IS NO N DOT L: the ground-normal buffer behind this pixel still
       carries the terrain at alpha 1.0, so the light pass has already given this
       fragment the ground's one-sun lambert and the ground's occlusion weight. A second
       light term here would be two suns multiplied together.
       ALL THREE OF THEM RIDE THE ROOT RAMP, AND THAT IS THE POINT OF THE RAMP. Multiplied
       in after the colour mix they go straight through it, and at b2t = 0 the blade lands
       at (1 - uAO) times the ground instead of ON the ground, which with the shipped
       dials is 0.45 of it: a dark step along the bottom scanline of every blade, and the
       exact artefact the root fade exists to remove. uGain rides the ramp for the same
       reason. Left outside it, it scales the root as well, so the one band that has to be
       invisible moves with a dial, and in either direction. Above the fade band every
       dial still has its full effect. */
    "    float shade = ((1.0 - uAO) + uAO * b2t) * (1.0 + uTip * b2t * b2t) * uGain;\n"
    "    col *= mix(1.0, shade, rf);\n"
    "    gl_FragColor = vec4(col, a);\n"
    "}\n";

float g_grassTouchX = 0.0f, g_grassTouchZ = 0.0f, g_grassTouchS = 0.0f;
GLuint g_grassProg = 0;
int    g_grassProgTried = 0;
GLint  g_grassLocEdge = -1;
GLint  g_grassLocRootAlpha = -1;
GLint  g_grassLocLit = -1;

GLuint grass_link(const char* vs_src, const char* fs_src, const char* label)
{
    if (!fx_gl_ready)
        return 0;
    GLuint vs = fx_compile(GL_VERTEX_SHADER, vs_src, label);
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
        char log[4096]; GLsizei n = 0;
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

GLuint grass_prog(void)
{
    if (!g_grassProg && !g_grassProgTried) {
        g_grassProgTried = 1;
        g_grassProg = grass_link(GRASS_VS, GRASS_FS, "grass");
        if (g_grassProg) {
            g_grassLocEdge    = fx_glGetUniformLocation(g_grassProg, "uEdge");
            g_grassLocRootAlpha = fx_glGetUniformLocation(g_grassProg, "uRootAlpha");
            g_grassLocLit     = fx_glGetUniformLocation(g_grassProg, "uLit");
        }
    }
    return g_grassProg;
}

/* ---------------------------------------------------------------------------------- *
 *  4. THE WIND PHASES.  FOLDED ON THE HOST, IN DOUBLE, EVERY FRAME.
 *
 *  Three separate phases because a folded phase may never be multiplied in the shader.
 *  Folded in DOUBLE and from the tick counter rather than from engine_time()'s float:
 *  engine_time returns (float)g_engineFrame + g_tickAlpha (game/cnc_eyes.cpp:2995-2998),
 *  and after a couple of hours that float's own ulp has coarsened past a hundredth of a
 *  tick, so even the fold's INPUT would have started to step. Reading the two parts as
 *  doubles costs nothing and removes it. fmodf on a float, which is what the cloud drift
 *  does today, is measurably lossy at these speeds; a double fold is not.
 *
 *  THE BEARING IS NOT A GRASS DIAL. It is tree3d_wind_dir, which game/fx_state.h:468
 *  already calls "the bearing the wind blows along, degrees, one for the map", and the
 *  direction vector is built exactly as tree3d_place builds it,
 *  (cos(bearing), sin(bearing)) in xz (game/cnc_eyes.cpp:8058), so a gust cannot cross
 *  the wood one way and the field another. The SPEED is tree3d_wind_speed times a grass
 *  multiplier, so at 1.0 a gust reaches both at the same rate. Both are read whether or
 *  not g_fx.tree3d is on: they are state fields, not gated ones.
 * ---------------------------------------------------------------------------------- */
void grass_wind_phases(float* p1, float* p2, float* p3)
{
    const double tsec = wind_seconds();   /* the wind's clock, cnc_eyes.cpp */
    const double sp   = (double)g_fx.tree3d_wind_speed * (double)g_fx.grass_wind_rate;
    const double a = tsec * sp, b = tsec * sp * 1.7, c = tsec * sp * 3.3;
    *p1 = (float)(a - floor(a));
    *p2 = (float)(b - floor(b));
    *p3 = (float)(c - floor(c));
}

/* ---------------------------------------------------------------------------------- *
 *  5. THE LOD.  A FRACTIONAL SLOT CUT-OFF, PER BLADE, AND THE COUNT FOLLOWS IT.
 *
 *  sc is a fractional slot number in [0, GRASS_SLOTS - 1]. A blade whose slot is under
 *  floor(sc) is worth 1 and the blade ON the cut-off is worth frac(sc), and the host
 *  draws cum[floor(sc)] blades, so count and fade name the same number. That is what
 *  makes the density dial and the distance LOD the same mechanism and keeps both of them
 *  from popping. A cut-off expressed as a fraction of the tile's ACTUAL blade count
 *  instead puts the fade twenty-four slots above the highest blade drawn on a uniform
 *  tile, and the LOD then drops a whole slot at every band boundary.
 *
 *  THE RANGE IS READ PER BLADE, IN THE VERTEX STAGE, AND THE TILE ONLY BOUNDS THE COUNT.
 *  The band the field thins over is a quarter of the distance dial, which at the shipped
 *  distance is a little over one tile wide and at the dial's minimum is under half a
 *  tile. Sampled once per tile that is not a fade at all: the field ends on a straight,
 *  axis-aligned tile boundary carrying most of a full count of blades on one side and
 *  bare ground on the other, and at the low end of the dial the whole field switches off
 *  in a single tile row. Widening the band does not rescue it either, because the step
 *  across a tile edge stays a fixed fraction, one tile over the band, of the ramp.
 *
 *  Reading the range per blade is safe because the bake writes the ROOT on all four
 *  corners of a card, so a range taken from root.xz is CONSTANT across the card exactly
 *  as keep already is and the blade still fades as one thing. It is the range to the
 *  moving VERTEX that would fade a 0.13-cell blade's tip by a visibly different amount
 *  from its root, about 0.097 cells of range apart on this camera, and that is not what
 *  is measured here.
 *
 *  So the host asks each tile for the count its NEAREST ground could still want, which
 *  can only over-draw, and every blade past its own cut-off leaves through the clip
 *  volume in the vertex program without ever reaching the rasteriser.
 * ---------------------------------------------------------------------------------- */
/* THE RAMP'S THREE NUMBERS, IN ONE PLACE. The host runs this per tile to bound the
   count and the vertex stage runs the same ramp again per blade, so a second copy of the
   expression would be a disagreement waiting to happen. The density dial is in blades a
   cell and the bake's ceiling is one blade a slot, so the dial and the slot axis are the
   same number; clamped rather than trusted, because a dial range wider than the bake's
   ceiling would otherwise index off the table. */
void grass_lod_ramp(float* far_, float* invBand, float* den)
{
    const float f = g_fx.grass_fade > 1.0f ? g_fx.grass_fade : 1.0f;
    float d = g_fx.grass_density;
    if (d > (float)GRASS_SLOTS) d = (float)GRASS_SLOTS;
    if (d < 0.0f) d = 0.0f;
    *far_    = f;
    *invBand = 1.0f / (f * 0.25f);                   /* it thins over the last quarter */
    *den     = d;
}

unsigned grass_tile_lod(const GrassTile& t)
{
    /* THE NEAREST POINT OF THE TILE'S FOOTPRINT, not its centre and not its nearest
       corner. This count has to be an upper bound over every blade in the tile, so it is
       read where the ground is closest: clamped onto the footprint, which is an edge and
       not a corner whenever the eye sits inside one of the tile's two slabs. Read from
       the centre it would under-draw the near half of every tile the band crosses. */
    const float x0 = (float)t.cx, x1 = x0 + (float)GRASS_TILE;
    const float z0 = (float)t.cy, z1 = z0 + (float)GRASS_TILE;
    const float ex = g_fxCamPos[0], ez = g_fxCamPos[2];
    const float dx = ex < x0 ? x0 - ex : (ex > x1 ? ex - x1 : 0.0f);
    const float dz = ez < z0 ? z0 - ez : (ez > z1 ? ez - z1 : 0.0f);
    const float d  = sqrtf(dx * dx + dz * dz);       /* cells, on the ground plane */

    float far_, invBand, den;
    grass_lod_ramp(&far_, &invBand, &den);
    float k = (far_ - d) * invBand;
    if (k > 1.0f) k = 1.0f; else if (k < 0.0f) k = 0.0f;
    k = k * k * (3.0f - 2.0f * k);                   /* the same ramp the shader runs */

    const float sc = den * k;
    if (sc <= 0.0f) return 0u;
    int si = (int)sc;                                /* floor, sc > 0 */
    if (si > GRASS_SLOTS - 1) si = GRASS_SLOTS - 1;
    unsigned n = t.cum[si];
    if (n > t.blades) n = t.blades;
    return n;
}

/* ---------------------------------------------------------------------------------- *
 *  7. THE PASS.  Returns true when it drew, false when it declined and why.
 * ---------------------------------------------------------------------------------- */
bool grass_draw(void)
{
    if (!g_fxActive || !g_fx.grass || !fx_gl_ready)
        return false;
    if (!g_grassHave || !g_grassBufReady || g_grassVBO == 0 || g_grassIBO == 0
        || g_grassTile.empty() || g_grassGroundTex == 0)
        return false;
    /* THE CRUSH FIELD IS NOT OPTIONAL, and grass_field.h says so in the same words.
       Without it there is no COVER channel, so blades stand through buildings and
       hulls, and no SHROUD channel, so they stand lit on unexplored map. Grass with no
       field is not degraded grass, it is broken grass. */
    if (!grass_crush_ready()) {
        static int said = 0;
        if (!said) {
            said = 1;
            fprintf(stderr, "GRASS|off|no crush field this frame; grass needs its cover "
                            "and shroud channels, the rest of the chain is unaffected\n");
        }
        return false;
    }
    const GLuint prog = grass_prog();
    if (!prog)
        return false;

    /* ---- state in, every bit of it read back first ------------------------------- */
    GLboolean sDepthMask = GL_TRUE;
    GLboolean sBlend, sAlpha, sCull, sPoly, sVA, sTA, sCA;
    GLint     sSrc = GL_ONE, sDst = GL_ZERO;
    GLfloat   sPolyF = 0.0f, sPolyU = 0.0f, sColour[4];
    glGetBooleanv(GL_DEPTH_WRITEMASK, &sDepthMask);
    sBlend = glIsEnabled(GL_BLEND);
    sAlpha = glIsEnabled(GL_ALPHA_TEST);
    sCull  = glIsEnabled(GL_CULL_FACE);
    sPoly  = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    sVA    = glIsEnabled(GL_VERTEX_ARRAY);
    sTA    = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
    sCA    = glIsEnabled(GL_COLOR_ARRAY);
    /* GL_BLEND_SRC and GL_BLEND_DST are the GL 1.1 queries and are all this renderer
       needs: glBlendFuncSeparate is called nowhere in the tree, and it is absent from
       the GL 1.1 header the Windows half cross-compiles against, so asking for the
       separate pairs here would compile on one platform and not the other. */
    glGetIntegerv(GL_BLEND_SRC, &sSrc);
    glGetIntegerv(GL_BLEND_DST, &sDst);
    glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &sPolyF);
    glGetFloatv(GL_POLYGON_OFFSET_UNITS, &sPolyU);
    glGetFloatv(GL_CURRENT_COLOR, sColour);

    glDepthMask(GL_FALSE);                 /* THE KEYSTONE. Depth TEST stays on.      */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_ALPHA_TEST);              /* pass 5 left it ON at GREATER 0.5        */
    glDisable(GL_CULL_FACE);               /* a blade card has no back                */
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.0f, -1.0f);         /* the root is coplanar with the ground    */

    /* ---- the two fields ---------------------------------------------------------- */
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, grass_crush_tex());
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g_grassGroundTex);

    fx_glUseProgram(prog);
    fx_set1i(prog, "uGround", 0);
    fx_set1i(prog, "uCrush",  1);

    /* THE BAKE'S OWN SCALES. The draw does not get to invent these: the vertex is
       shorts, and every one of these four reciprocals is the unit the bake wrote in. */
    fx_set1f(prog, "uPosScale",  1.0f / g_grassPosScale);
    fx_set1f(prog, "uSideScale", 1.0f / GRASS_SIDE_ONE);
    fx_set1f(prog, "uB2TScale",  1.0f / GRASS_B2T_ONE);
    fx_set1f(prog, "uSdScale",   1.0f / GRASS_SD_STEP);

    /* geometry, every one a live slider */
    fx_set1f(prog, "uHeight", g_fx.grass_height);
    fx_set1f(prog, "uVary",   g_fx.grass_vary);
    fx_set1f(prog, "uWidth",  g_fx.grass_width);
    fx_set1f(prog, "uTaper",  g_fx.grass_taper);
    fx_set1f(prog, "uLean",   g_fx.grass_lean);

    /* THE SKIRT, and it is the live height and not the baked ceiling. THE FACTOR IS A
       COTANGENT, NOT A SECANT. The modelview is a dolly back and then a tilt about X
       (game/cnc_eyes.cpp:5862-5863), so at pitch p a world vertical h rises h*cos(p) up
       the screen while a ground step d further from the camera rises d*sin(p): a blade's
       tip lands on the screen row of ground h*cot(p) away, and that is exactly how far
       from a silhouette edge the last blade may stand. h/cos(p) is not merely more
       generous, it moves the WRONG WAY with the camera, growing as the tilt steepens and
       the requirement shrinks; the two agree only at 38.17 degrees, and at the flat end
       the band falls under half of what one blade needs. The bake reserved the band for
       the TOP of the height dial; this shrinks it to whatever the dial is set to now, so
       lowering the height gives the cleared band back instead of leaving a bald verge. */
    {
        /* n64_pitch (game/cnc_eyes.cpp:5524) is the live tilt in radians and already
           carries the isometric row and the editor's free camera, so this follows a
           zoom or a dial change without a second copy of the rule. THE FLOOR IS ON THE
           TANGENT, because a cotangent runs away at the FLAT end: the isometric tilt is
           a dial floored only just above half the field of view, which is 26 degrees at
           the shipped field and 14.5 at the narrowest, and an unbounded cot there would
           ask for a fade band several cells wide. A floor on the cosine guards the far
           end instead, where the band should already be near nothing. */
        float tp = tanf(n64_pitch());
        if (tp < 0.35f) tp = 0.35f;                 /* 19.3 degrees and flatter */
        /* THE GENEROSITY IS AN EXPLICIT MULTIPLIER, not the wrong trigonometry standing
           in for one. A blade that leans and bends in the wind reaches further than one
           standing up, and a slightly wide bare margin costs far less than the halo the
           skirt exists to prevent. */
        /* AND IT IS THE TALLEST BLADE'S HEIGHT, NOT THE MEAN ONE. Every blade in the
           field is faded over one uSkirt, but the vertex stage draws each blade at
           uHeight * (1 + uVary * (hgt * 2 - 1)), so the tallest standing on the map is
           uHeight * (1 + uVary). A band sized from the mean is short by exactly the
           variation factor, which at the shipped spread is 31 per cent, and the blades
           it fails to cover are the tall ones along a coast and along the map rim,
           which are the most visible ones there are. */
        float skirt = g_fx.grass_height * (1.0f + g_fx.grass_vary) * 1.35f / tp;
        /* AND NEVER WIDER THAN THE BAKED DISTANCE CAN SAY. sd saturates at
           g_grassSdRange cells, so a band longer than that never reaches 1.0 for ANY
           blade on the map and the whole field, open ground included, drops to one
           uniform partial alpha. Said once, not once a frame. */
        if (skirt > g_grassSdRange) {
            static int toldSkirt = 0;
            if (!toldSkirt) {
                toldSkirt = 1;
                fprintf(stderr, "GRASS|skirt|%.3f cells clamped to the baked range "
                                "%.3f; lower the height or raise the bake ceiling\n",
                        (double)skirt, (double)g_grassSdRange);
            }
            skirt = g_grassSdRange;
        }
        fx_set1f(prog, "uSkirt", skirt);
    }

    /* the wind: one bearing over the map, the trees' */
    {
        float p1, p2, p3;
        grass_wind_phases(&p1, &p2, &p3);
        const float wdir = g_fx.tree3d_wind_dir * 0.01745329f;
        const float wx = cosf(wdir), wz = sinf(wdir);
        float len = g_fx.grass_gust_len;
        if (len < 0.5f) len = 0.5f;
        /* the second wave is shorter and turned 12 degrees, so the two beat instead of
           adding into one ruled front */
        const float c12 = 0.97814760f, s12 = 0.20791169f;
        const float w2x = wx * c12 - wz * s12;
        const float w2z = wx * s12 + wz * c12;
        fx_set2f(prog, "uWindDir", wx, wz);
        fx_set2f(prog, "uK1", wx / len, wz / len);
        fx_set2f(prog, "uK2", w2x / (len * 0.4f), w2z / (len * 0.4f));
        fx_set1f(prog, "uPh1", p1);
        fx_set1f(prog, "uPh2", p2);
        fx_set1f(prog, "uPh3", p3);
    }
    fx_set1f(prog, "uBend",   g_fx.grass_wind);
    fx_set1f(prog, "uArc",    g_fx.grass_arc);
    fx_set1f(prog, "uShiver", g_fx.grass_shiver);

    /* The pointer, as the host last handed it in. The strength dial is folded in here
       rather than at the call site so that turning it down to nothing in the panel is the
       same thing as having no pointer at all. */
    fx_set3f(prog, "uTouch", g_grassTouchX, g_grassTouchZ,
             g_grassTouchS * g_fx.grass_touch);
    fx_set1f(prog, "uTouchR", g_fx.grass_touch_r);

    /* Both fields are indexed by world position over the whole grid, which is the water
        field's convention exactly (game/water_mod.h:1530): the uv is world.xz
        over the grid. */
    fx_set2f(prog, "uFieldScale", 1.0f / (float)g_gridW, 1.0f / (float)g_gridH);

    /* THE DISTANCE LOD'S THREE NUMBERS, SET ONCE FOR THE PASS. The vertex stage runs the
       same ramp per blade that grass_tile_lod runs per tile, so the count a tile draws
       and the cut-off a blade obeys are read from one expression and cannot disagree. */
    {
        float far_, invBand, den;
        grass_lod_ramp(&far_, &invBand, &den);
        fx_set2f(prog, "uCamXZ", g_fxCamPos[0], g_fxCamPos[2]);
        fx_set2f(prog, "uFade", far_, invBand);
        fx_set1f(prog, "uDensity", den);
    }
    /* The trample clock, as the field achieved it. The fade is floored a hair above zero
       because smoothstep with equal edges is undefined in GLSL, and at a fade of 0 the
       blade then goes on the first tick the hull has left it, which is what 0 means. */
    fx_set1f(prog, "uTrampleLife", grass_crush_trample_life());
    fx_set1f(prog, "uTrampleFade", grass_crush_trample_fade() > 1.0e-3f
                                       ? grass_crush_trample_fade() : 1.0e-3f);
    fx_set1f(prog, "uPatchLen", g_fx.grass_patch_len > 0.5f ? g_fx.grass_patch_len : 0.5f);

    /* colour and shape */
    fx_set3f(prog, "uGrassCol", g_fx.grass_r, g_fx.grass_g, g_fx.grass_b);
    fx_set1f(prog, "uTint",      g_fx.grass_tint);
    fx_set1f(prog, "uPatch",     g_fx.grass_patch);
    fx_set1f(prog, "uRootFade",  g_fx.grass_root_fade);
    /* uRootAlpha is NOT sent here. It is a fraction of the blade's HEIGHT, and how big
       a fraction has to be depends on how many pixels tall the blade is, which is a
       per-tile number. It goes down beside uEdge in the tile loop. */
    fx_set1f(prog, "uAO",        g_fx.grass_ao);
    fx_set1f(prog, "uTip",       g_fx.grass_tip);
    fx_set1f(prog, "uGain",      g_fx.grass_gain);

    /* THE LIGHT draw_terrain IS SENDING THIS FRAME, read through the same expression
       rather than reproduced from memory. Under ENHANCED with the shipped dials both
       terrain_normals and sun_lambert are 1 (game/fx_state.h:1023-1024), so the ground
       goes down at a FLAT 160/255 and the post chain supplies the slope; a blade that
       used terrain_shade there would be darkened on every hill by a term the ground
       beneath it was not drawn with. With either dial off the ground takes the
       cartridge's own baked corner shade, and the blade then takes it per TILE, which is
       as close as this pass can get without a per-corner sampler. */
    const bool oneSun = g_fxActive && g_fx.sun_lambert && g_fx.terrain_normals;
    const float flatLit = 160.0f / 255.0f;
    if (oneSun && g_grassLocLit >= 0)
        fx_glUniform1f(g_grassLocLit, flatLit);

    /* ---- the arrays and the one shared index list -------------------------------- */
    gr_glBindBuffer(GL_ARRAY_BUFFER, g_grassVBO);
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_grassIBO);
    /* THE CLIENT TEXTURE UNIT IS ASSUMED TO BE ZERO, and that assumption is the
       renderer's own: the one place that moves it is the tree's skinned bone pair, and
       tree3d_arrays_on puts it back to GL_TEXTURE0 before it returns for exactly this
       reason (game/cnc_eyes.cpp:8127-8135). Left on unit 1, the glTexCoordPointer below
       would arm the wrong unit and every blade would read a zero corner. */
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);

    /* HOW FAR A BLADE REACHES PAST ITS OWN CELL, for the cull margin only. Taken from
       the dials rather than from a baked constant, so the margin cannot fall behind a
       slider: the tallest a blade stands is uHeight * (1 + vary), and the lean and the
       wind bend both push its tip sideways by a fraction of that again. The two jobs a
       single reach constant used to do, "how tall a blade is" and "how far to widen the
       cull", differ by about 40 percent, and that disagreement is the kind that hides
       behind cell_in_view's own 2-cell slop until the day it does not. */
    const float reach = g_fx.grass_height * (1.0f + g_fx.grass_vary)
                        * (1.0f + g_fx.grass_lean + g_fx.grass_wind);

    /* BOTH SOFTENING RAMPS ARE SIZED IN PIXELS, NOT IN FRACTIONS OF A BLADE, and this is
       the block that converts one into the other. uEdge is a fraction of a card's HALF
       WIDTH and uRootAlpha a fraction of a blade's HEIGHT; at the far end of the zoom
       those two bodies are 0.67 px and 3.71 px, so the shipped dials buy a 0.20 px edge
       ramp and a 0.22 px root ramp. Both sit under the sampling grid. Neither softens
       anything: the card rasterises as exactly the hard-edged sub-pixel column the ramp
       exists to avoid, and the root ramp fires only on the blades whose foot happens to
       land within a fifth of a pixel of a fragment centre, which is a per-blade dimming
       of the bottom scanline rather than the join it promises.
       Converted per tile, each ramp is one sample wide wherever the tile actually is,
       and the two dials become the FLOOR rather than the value, so they still bite close
       up where a blade really is several pixels across.
       THE VIEWPORT AND NOT THE WINDOW. The world pass draws into the supersampled buffer
       while every projection still takes the window size, so the sample pitch is the
       window's scaled by the viewport's own height. Asking the viewport rather than the
       render-scale dial keeps this honest when the buffer is capped below what the dial
       asked for. */
    GLint vp[4] = { 0, 0, 0, 0 };
    glGetIntegerv(GL_VIEWPORT, vp);
    const float ssY = (g_fxH > 0 && vp[3] > 0) ? (float)vp[3] / (float)g_fxH : 1.0f;
    /* the mean of the absolute cosine over a full turn. The yaw is baked per blade, so
       this is what a card's face-on width is worth on screen averaged over the field. */
    const float yawAvg = 0.63661977f;
    /* the same foreshortening the skirt above uses and for the same reason: a vertical
       blade is shortened on screen by the cosine of the camera's tilt. The floor is a
       guard, not a value. */
    float cpx = cosf(n64_pitch());
    if (cpx < 0.20f) cpx = 0.20f;
    /* one sample. A ramp narrower than this is a hard edge with extra arithmetic. */
    const float rampPx = 1.0f;

    unsigned drawnTiles = 0, drawnBlades = 0;
    for (size_t i = 0; i < g_grassTile.size(); i++) {
        const GrassTile& t = g_grassTile[i];
        if (t.blades == 0u)
            continue;
        if (!grass_tile_in_view(t, reach))
            continue;
        const unsigned blades = grass_tile_lod(t);
        if (blades == 0u)
            continue;

        /* uEdge and uRootAlpha are set HERE, per tile, and they EARN the per-tile
           upload: both are fractions of the blade's own body, and how wide a fraction
           has to be is decided by how big that body is on screen, which changes tile by
           tile. Sent as the bare dial they could not change inside the loop at all, and
           a value that cannot change belongs above it with the rest of the dials.
           px_per_cell_at is the renderer's own answer to the screen-size question, so
           this follows the zoom, the isometric row, the free camera and the orthographic
           mode without a second copy of the rule. */
        {
            const float tx = (float)t.cx + GRASS_TILE * 0.5f;
            const float tz = (float)t.cy + GRASS_TILE * 0.5f;
            const float pxCell   = px_per_cell_at(tx, tz, g_fxW, g_fxH) * ssY;
            const float halfWpx  = 0.5f * g_fx.grass_width * pxCell * yawAvg;
            const float bladeHpx = g_fx.grass_height * pxCell * cpx;
            float edge = halfWpx > 1.0e-3f ? rampPx / halfWpx : 1.0f;
            if (edge < g_fx.grass_edge) edge = g_fx.grass_edge;
            /* the whole half width and no further: past 1 the spine itself starts to
               fade, which trades the crawl for a field that washes out */
            if (edge > 1.0f) edge = 1.0f;
            float rootA = bladeHpx > 1.0e-3f ? rampPx / bladeHpx : 0.35f;
            if (rootA < g_fx.grass_root_alpha) rootA = g_fx.grass_root_alpha;
            /* a third of a blade is as far up as the join may reach before the blade
               reads as floating rather than rooted */
            if (rootA > 0.35f) rootA = 0.35f;
            if (g_grassLocEdge >= 0) fx_glUniform1f(g_grassLocEdge, edge);
            if (g_grassLocRootAlpha >= 0) fx_glUniform1f(g_grassLocRootAlpha, rootA);
        }
        if (!oneSun && g_grassLocLit >= 0)
            fx_glUniform1f(g_grassLocLit,
                           terrain_shade((int)t.cx + GRASS_TILE / 2,
                                         (int)t.cy + GRASS_TILE / 2));

        /* GL 2.1 HAS NO glDrawElementsBaseVertex (that is 3.2), so the only way to aim
           one shared 16-bit index list at a tile deep inside a 26 MB buffer is to move
           the three attribute pointers to that tile's first vertex and keep every index
           tile-relative. Three calls a tile, measured free against the draw itself. */
        const size_t base = (size_t)t.vert0 * sizeof(GrassVert);
        glVertexPointer  (3, GL_SHORT,         sizeof(GrassVert),
                          (const void*)(base + offsetof(GrassVert, px)));
        glTexCoordPointer(3, GL_SHORT,         sizeof(GrassVert),
                          (const void*)(base + offsetof(GrassVert, side)));
        glColorPointer   (4, GL_UNSIGNED_BYTE, sizeof(GrassVert),
                          (const void*)(base + offsetof(GrassVert, hgt)));
        glDrawElements(GL_TRIANGLES, (GLsizei)(blades * GRASS_IPB),
                       GL_UNSIGNED_SHORT, (const void*)0);
        drawnTiles++;
        drawnBlades += blades;
    }

    /* ---- state out, in the reverse order and nothing left over -------------------- */
    if (!sCA) glDisableClientState(GL_COLOR_ARRAY);
    if (!sTA) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    if (!sVA) glDisableClientState(GL_VERTEX_ARRAY);

    /* THE UNBIND IS NOT HOUSEKEEPING, IT IS THE WHOLE BUG. With an ARRAY_BUFFER still
       bound, a later glVertexPointer given a HOST pointer is reinterpreted as a byte
       OFFSET into that buffer: glGetError stays clean and the draw puts nothing on the
       screen. tree3d_arrays_on uses host pointers (game/cnc_eyes.cpp:8123-8126), tree3d
       draws through a host INDEX pointer (game/cnc_eyes.cpp:8195), and
       draw_tiberium_solid uses host client arrays as well; every one of them runs later
       in the frame than this pass. Leave the buffer bound and the tiberium and every
       tree in the game vanish, silently. */
    gr_glBindBuffer(GL_ARRAY_BUFFER, 0);
    gr_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

    fx_glUseProgram(0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, 0);

    /* The factor and the units go back whether or not the enable does, because this pass
       wrote them and a later caller that enables the offset without setting them would
       inherit ours. */
    glPolygonOffset(sPolyF, sPolyU);
    if (!sPoly) glDisable(GL_POLYGON_OFFSET_FILL);
    if (sCull) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
    /* THE ALPHA TEST GOES BACK EXACTLY AS IT WAS FOUND. The tree pass shipped a bug by
       disabling it on the way out: pass 5 enables it once and every cutout draw after
       that inherits it, so one stray glDisable silently turns the cut off for every
       fence, billboard and sprite drawn later in the frame. */
    if (sAlpha) glEnable(GL_ALPHA_TEST); else glDisable(GL_ALPHA_TEST);
    if (sBlend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
    glBlendFunc((GLenum)sSrc, (GLenum)sDst);
    glDepthMask(sDepthMask);
    glColor4f(sColour[0], sColour[1], sColour[2], sColour[3]);

    /* ONE LINE, ONCE. The gate scripts capture stderr, and a line that fired whenever
       the visible tile count changed would fire on most scrolling frames. */
    static int announced = 0;
    if (!announced && drawnTiles > 0u) {
        announced = 1;
        fprintf(stderr, "GRASS|draw|tiles=%u of %u|blades=%u|tris=%u\n",
                drawnTiles, (unsigned)g_grassTile.size(), drawnBlades, drawnBlades * 2u);
    }
    return drawnTiles > 0u;
}
