/* ====================================================================================
 *  pbr_mod.h -- the host side of the buildings' and vehicles' material model.
 *
 *  The shader text and the reasoning behind it are pbr_glsl.h; this file hands the light
 *  pass what that text reads: the switch, the five dials, and the same sky the 3D
 *  soldiers are lit by (sky3d_mod.h), its nine irradiance coefficients as uniforms and
 *  its prefiltered cube on a texture unit of its own. Included by the host after
 *  sky3d_mod.h, whose globals it reads; fx_post.h declares the three hooks.
 *
 *  UNIT 15, and the sampler is pointed at it on every frame whether or not anything
 *  samples it. A sampler uniform nobody sets reads unit 0, where the scene colour is a
 *  2D texture, and a cube sampler and a 2D sampler on one unit make the whole draw
 *  invalid on a validating driver: the light pass would vanish rather than lose a term.
 *
 *  No new GL entry point: a cube map is OpenGL 1.3 tokens on 1.1 calls, and
 *  glActiveTexture is the one the chain already loads.
 * ==================================================================================== */
#ifndef OPENCNC3D_PBR_MOD_H
#define OPENCNC3D_PBR_MOD_H

#define PBR_ENV_UNIT 15

extern int g_pbrEnvBound;

static bool ra3d_interior_swapping(void);   /* ra3d_interior_mod.h, later in the host */

/* GL_TEXTURE_2D is not enabled on this unit: a cube sampler reads the cube binding,
   and enabling the 2D target beside it is what makes some drivers hand back white. */
static void pbr_light_bind(void)
{
    glActiveTexture(GL_TEXTURE0 + PBR_ENV_UNIT);
    glBindTexture(GL_TEXTURE_CUBE_MAP, g_pbrEnvBound ? g_sky3dTex : 0);
    glActiveTexture(GL_TEXTURE0);
}

static void pbr_light_unbind(void)
{
    glActiveTexture(GL_TEXTURE0 + PBR_ENV_UNIT);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    glActiveTexture(GL_TEXTURE0);
}

#endif /* OPENCNC3D_PBR_MOD_H */
