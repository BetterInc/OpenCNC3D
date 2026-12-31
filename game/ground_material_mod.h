/* ====================================================================================
 *  ground_material_mod.h -- GROUND MATERIALS: the light pass's uniforms for the snow,
 *  wet shore, dry sand and grass shading (the shader text and its account are in
 *  ground_material_glsl.h). Included after the sea, so the shore field's range is known.
 *
 *  The theater decides which materials can exist at all; the shader decides, per pixel,
 *  how much of each a pixel is. With ground_mat_on at 0 the shader's branch is not taken
 *  and nothing else here reaches the picture.
 * ==================================================================================== */
#ifndef OPENCNC3D_GROUND_MATERIAL_MOD_H
#define OPENCNC3D_GROUND_MATERIAL_MOD_H

#endif
