/* ====================================================================================
 *  pbr_glsl.h -- one material model for the buildings and vehicles the light pass relights.
 *
 *  WHAT THIS IS. The shader text the light pass (fx_post.h) uses to light a remastered
 *  building or vehicle the way the 3D soldiers are lit (model3d_mod.h, M3_FS): a Cook-
 *  Torrance sun lobe (GGX distribution, Smith height-correlated visibility, Schlick
 *  Fresnel), sky light from the nine spherical-harmonic coefficients of the sky pack for
 *  the diffuse half, and the sky pack's prefiltered cube with the split-sum environment
 *  BRDF for the reflection. The host side (uniforms, the cube's texture unit) is
 *  pbr_mod.h. Before this, a relit hull was one fixed roughness, Lambert, a white
 *  two-term hemisphere and the specular map's lobes added on top: every surface read as
 *  the same painted plastic, and a metal had nothing to reflect.
 *
 *  THE MATERIAL IS DERIVED, NOT AUTHORED, and that is the one compromise here. No hull
 *  carries a roughness or a metalness map. What exists per texel is the specular target
 *  the remasters' .spec maps draw (evhc_draw_spec): red, how strongly the part reflects
 *  (metals 0.4 to 1, glass and lenses 1, paint 0.3 to 0.42, masonry and rubber under
 *  0.2), and green, how tight its highlight is (rubber 0.15, concrete 0.2, paint 0.45,
 *  steel 0.65, polished metal and glass above 0.9). pbr_material turns those into:
 *
 *    roughness  = mix(0.95, 0.15, green)                      times pbr_rough_scale
 *    paint's f0 = 0.04 x clamp(red / 0.3, 0.2, 1.5)          paint 0.04, concrete less
 *    metalness  = smoothstep(0.45, 0.85, red)                 a reflective part
 *               x smoothstep(0.555, 0.60, green)              of a metal's class
 *               x (1 - smoothstep(0.25, 0.55, saturation))    is grey, not house paint
 *               x smoothstep(0.015, 0.06, linear luminance)   and not black glass
 *                                                             times pbr_metal_scale
 *
 *  so steel and pipe become metal, house paint stays a dielectric whatever its
 *  strength (and on a steel part takes paint's tightness), plate, trim and galvanised
 *  sheet are lit as the painted surfaces they are drawn as, glass and lenses (dark)
 *  stay a smooth dielectric, and rubber and concrete go rough. A pixel no map covers
 *  (a model without a .spec, a cartridge mesh, a wall) keeps today's relight whole and
 *  takes only the sky's colour in its fill. When authored maps arrive they replace
 *  pbr_material and nothing else.
 *
 *  WHY THE BRIGHTNESS STAYS WHERE IT WAS. With linear light off (linear_on 0) the light
 *  pass is gamma encoded: the world pass multiplies a gamma texture by a gamma vertex
 *  shade and nothing decodes it. The relight's diffuse is therefore today's figure, the
 *  ratio of the old light to the baked shade applied to the encoded colour, and it is
 *  DECODED here (pbr_to_linear) so that the specular terms can be added in linear light,
 *  the way they are physically summed, and the sum encoded back (pbr_to_display). For a
 *  rough dielectric texel that round trip returns today's colour, so what moves is the
 *  material: metal loses its diffuse and takes a coloured reflection instead, a smooth
 *  surface mirrors the sky, a sun highlight follows the surface's roughness, and a
 *  little of the sky's colour replaces the white of the fill. A rough dielectric adds no
 *  sky reflection of its own (pbr_sheen_weight): its painted colour already holds it.
 *  The sun's and the sky's linear energies come from the same gamma-domain sums
 *  (pbr_irradiance) so they stay in proportion with that diffuse. pow(x, 2.2) and not
 *  the piecewise sRGB curve, because it is a product rule: decode(texture x shade) =
 *  decode(texture) x decode(shade), which is what lets the division by the shade stay
 *  exact on either side of it.
 *
 *  WITH LINEAR LIGHT ON (linear_on 1: the scene colour decoded before the relight, a
 *  float lit target, a film curve in the resolve) the same material runs in the light
 *  pass's own radiance, and four things change and nothing else. The diffuse is the
 *  decoded colour times the converted light over the decoded shade, the conversion the
 *  plain relight uses (fx_lin_gain), so no decode is needed; pbr_irradiance converts its
 *  energies with that same fx_lin_gain; the lobes are added to the radiance with no
 *  decode and no encode around them; and the display-encoded albedo the material, the
 *  cavity and a metal's reflectance are read from is the encoded colour over the shade,
 *  the value they were tuned on. At linear_light_k 2.2 every one of those is the gamma
 *  figure decoded, so the material keeps its character and strength and only the film
 *  curve, which rolls off what the eight-bit target used to clip, tells the two apart.
 * ==================================================================================== */
#ifndef OPENCNC3D_PBR_GLSL_H
#define OPENCNC3D_PBR_GLSL_H

/* The explicit-level cube fetch the roughness chain needs, as M3_FS takes it. Has to sit
   directly after the #version line of the light program (an #extension is not allowed
   after the first declaration on every compiler), so fx_post.h puts this string there.
   The #else keeps a driver without it drawing: the bias form lands near the right
   level on a surface that is not edge-on. */
extern const char* PBR_GLSL_EXT;

extern const char* PBR_GLSL;

#endif /* OPENCNC3D_PBR_GLSL_H */
