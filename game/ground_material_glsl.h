/* ====================================================================================
 *  ground_material_glsl.h -- GROUND MATERIALS: what open ground is made of, in the light
 *  pass. Snow, wet shore, dry sand and grass stop answering the sun as one flat matte
 *  surface and each answers it the way that material does.
 *
 *  WHERE IT SITS. One function, called from the light pass's terrain branch (fx_post.h,
 *  FX_FS_LIGHT_BODY) in place of the plain "colour times the ground's light" step, under
 *  unified daylight, on every ground-class pixel. The generated rock and gravel and the
 *  stone materials arrive with a STONE weight: they keep their own dielectric response
 *  (added after this step by the caller) and take no sand, grass, wet or glint term,
 *  but on a snow map they take the snow's sky exactly as the ground beside them does.
 *  Snow is painted across both classes, and a shade that stopped at the class edge
 *  would draw the class map onto the snow as a stepped seam. The approved terrain
 *  TEXTURES are not touched: every term here is a shading term on top of them. With the
 *  master dial off the call is not made and the pass draws exactly what it drew before
 *  this file existed.
 *
 *  HOW A PIXEL KNOWS WHAT IT IS. The normal target says "ground" and nothing finer, and
 *  the authored grass masks are per tile and live in the grass bake, not here. So the
 *  material is a WEIGHT, built from two things the pass does know:
 *    - the theater (uGmTheater): snow only exists on snow maps, sand on desert maps,
 *      grass on temperate and winter maps. Red Alert's interior has none of them.
 *    - the ground's own colour, read before any light reaches it: snow is bright and
 *      nearly colourless, sand is warm, grass is green. Soft thresholds, so a road or a
 *      concrete pad on a snow map fades out of the snow weight rather than flipping.
 *  A slope limit keeps cliff faces out of sand and grass, and a softer one out of snow.
 *  The wet shore is not a colour at all: it is a band of the sea's own shore field.
 *
 *  THE MATERIALS, each with its own strength dial (fx_state.h, GROUND MATERIALS):
 *    SNOW   wrapped diffuse, normalised so level ground in full sun keeps exactly its
 *           brightness: the terminator on a hillside softens the way it does on a
 *           scattering surface, sunward slopes blow out less and slopes turned away keep
 *           some light. The sky lights it COOL and the sun is warmed by exactly the
 *           amount that cancels that on level sunlit ground, so snow in the sun stays
 *           white and snow in shade goes blue, at the same luminance it had. A sparse
 *           sparkle of facet glints, fixed to the ground, only in direct sun.
 *    WET    a band inland of the shore wash on soil: the ground darkens the way a wet
 *           porous surface does, and takes a low-roughness sun highlight and the sky's
 *           Fresnel reflection, both held back where the painting is dark (a crevice
 *           sees no sky), fading out inland along a noisy edge.
 *    SAND   a rough-diffuse (Oren-Nayar) response, again normalised to level ground, so
 *           dune faces light more evenly and back-scatter toward the sun; and rare grain
 *           glints in the sand's own colour, a brighter grain rather than a white speck.
 *    GRASS  a soft cloth-like sheen (the Charlie distribution) on the ground's smooth
 *           normal, and a little light through the blades when the view faces into the
 *           sun, in the blades' own colour.
 *
 *  COLOUR SPACE. Every term is worked out in linear light: a material's change is a
 *  ratio against the plain light, everything ADDED (glints, highlights, sheen, light
 *  through the blades) is radiance, and the wet darkening acts on the decoded albedo.
 *  The colour MASKS that say what a pixel is made of were tuned on gamma-encoded
 *  colour, so they always read it that way. What differs is only the pass around it:
 *    - linear light on (uLinOn 1, docs/modern-lighting/linear.md): the pass hands in
 *      linear radiance and takes linear radiance back. The caller's own light keeps its
 *      conversion from the tuned value (fx_lin_gain), the material ratio multiplies it
 *      as it is, and the added terms are added as they are, with no clip: a glint that
 *      passes white is rolled off by the film curve at the end.
 *    - linear light off: the pass lights the gamma-encoded colour by multiplying it, so
 *      the ratio is applied as its 1/2.2 power and the added terms go through a decode
 *      and an encode (gm_dec, gm_enc). That is the same change seen in linear, clipped
 *      at white by the eight bit target as everything else in that chain is.
 *
 *  DETERMINISM. No clock. The only noise is a hash of world position, so two runs of
 *  one script draw one picture.
 * ==================================================================================== */
#ifndef OPENCNC3D_GROUND_MATERIAL_GLSL_H
#define OPENCNC3D_GROUND_MATERIAL_GLSL_H

extern const char* GM_GLSL;

#endif
