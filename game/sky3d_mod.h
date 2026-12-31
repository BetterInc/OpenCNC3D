/* ================================================================================== *
 *  sky3d_mod.h -- the sky the authored models are lit by, from sky.pack.
 *
 *  WHAT THIS IS
 *
 *  A cube map and two convolutions of it, baked by game/bake_sky.py and read here. It
 *  is not drawn: nothing in this file puts a pixel on the screen. It exists so that the
 *  authored-model shader can answer the half of its lighting equation that is not the
 *  sun, with a measurement of an actual sky instead of a guess.
 *
 *  WHAT IT REPLACES, AND WHY THE GUESS WAS NOT GOOD ENOUGH. The shader's ambient was a
 *  sky colour from above and a bounce colour from below, blended on the surface normal.
 *  For a diffuse surface that is a reasonable approximation of a clear day. For a METAL
 *  it is not an approximation of anything: metal has no diffuse term, so what it shows
 *  is whatever it reflects, and a two-colour blend gives it two colours to reflect. The
 *  roughness floor dial exists purely to stop polished texels reading as black dots,
 *  which is the guess admitting in public that it was one.
 *
 *  THE TWO HALVES, and they are stored differently on purpose:
 *
 *    THE ROUGHNESS CHAIN, as cube mip levels. Level 0 is the sky, each level after it
 *    is the sky blurred by the reflection cone of one roughness, and the shader picks a
 *    level instead of integrating a lobe per pixel. This is the standard split-sum
 *    prefilter; the baker carries the other half of the explanation.
 *
 *    THE IRRADIANCE, as NINE SPHERICAL-HARMONIC COEFFICIENTS rather than a second cube.
 *    Irradiance is smooth by construction -- it is the whole sky averaged under a cosine
 *    lobe -- so a texture to hold it would store almost nothing at a resolution where
 *    its cube seams are visible, and would cost a texture unit to sample. Nine numbers
 *    reconstruct it to within a percent and evaluate in nine multiply-adds. The cosine
 *    convolution is folded into the coefficients by the baker, so what arrives here is
 *    already irradiance and this file cannot get that wrong.
 *
 *  ENHANCED ONLY, like everything it feeds. Nothing here is reached with the chain off.
 *
 *  TIER 1: ABSENT, and completely so. A cube map is OpenGL 1.3 and Glide has no such
 *  thing at any texture size; the shader that would sample it does not exist there
 *  either. Win98 draws the cartridge's own models with the console's baked lighting,
 *  which is the picture it has always had. See the row in docs/tier1-gap.md.
 *
 *  NO NEW GL ENTRY POINT. Cube maps added tokens and no functions: glBindTexture,
 *  glTexImage2D and glTexParameteri are all OpenGL 1.1 and take the new targets as
 *  arguments. The tokens arrive on Windows through the <GL/glext.h> that the compat
 *  header already includes. That is the whole reason this could be a small file.
 * ================================================================================== */
#ifndef OPENCNC3D_SKY3D_MOD_H
#define OPENCNC3D_SKY3D_MOD_H

/* ---- the file -----------------------------------------------------------------------
       char magic[8]   "CNC3DSKY"
       u32  version, faceSize, mips, shCount, reserved[4]
       f32  sh[shCount][4]      nine RGB coefficients, w unused, already convolved
       then mips x 6 faces of RGB8, each (faceSize >> level) square,
            in GL's own face order so they upload in a loop
   ---------------------------------------------------------------------------------- */

#define SKY3D_MAGIC "CNC3DSKY"

extern GLuint g_sky3dTex;    /* the cube map, 0 when there is none    */
extern int    g_sky3dMips;
extern int    g_sky3dFace;
extern float  g_sky3dSH[9][3];     /* irradiance, already cosine-convolved   */
extern bool   g_sky3dHave;

/* The highest mip index the shader may ask for. Handed to it rather than derived there,
   because a shader that guesses the level count of a texture it did not load is a
   shader that samples a level which does not exist the day the baker changes. */
static inline float sky3d_max_lod(void)
{
    return g_sky3dMips > 0 ? (float)(g_sky3dMips - 1) : 0.0f;
}

void sky3d_load(const char* path);

void sky3d_free(void);

// User-selected FREEGLUE reflection cube. Keep the established diffuse irradiance.
static void sky3d_load_freeglue_reflection(const char* path) {
 float irradiance[9][3];memcpy(irradiance,g_sky3dSH,sizeof(irradiance));
 GLuint previous=g_sky3dTex;bool had=g_sky3dHave;
 sky3d_load(path);
 if(g_sky3dTex!=previous){if(previous)glDeleteTextures(1,&previous);if(had)memcpy(g_sky3dSH,irradiance,sizeof(irradiance));fprintf(stderr,"FREEGLUE|reflection-ready|%s|diffuse-preserved=%d\n",path,had?1:0);}
}
#endif /* OPENCNC3D_SKY3D_MOD_H */
