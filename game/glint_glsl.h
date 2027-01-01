/* ====================================================================================
 *  glint_glsl.h -- FLASH GLINTS AND BLAST SHADOWS: what the 24 point lights (fx_post.h,
 *                  gathered by fx_gather_lights in cnc_eyes.cpp) do beyond brightening.
 *
 *  Before this, an explosion, a muzzle flash or a fire lit a surface with a wrapped
 *  Lambert and nothing else: the ground beside a blast went orange and a tank hull beside
 *  it went exactly as orange, steel and dirt alike, and the light passed through walls.
 *  Two things are added, both inside the light pass, both behind the light_spec dial:
 *
 *  1. A HIGHLIGHT FROM EVERY LIGHT. The same lobe the sun gets on that class of surface:
 *     where a remastered vehicle or building carries a specular map, the map's own
 *     tightness and weight, as the sun's highlight takes them there (its Blinn-Phong
 *     exponent carried over to the GGX roughness that matches it); on a relit cartridge
 *     mesh the relight's own roughness; on generated rock and gravel their own; elsewhere
 *     a fixed material per class, broad and faint on ground and foliage. Every lobe is
 *     energy normalised, so a tight lobe on glossy steel is a small hot glint and a broad
 *     one on dirt spreads the same light thin rather than washing the ground out. A flame
 *     is treated as a small sphere, not a point, so it shows in a hull as a blob of its
 *     own size. The sea is left to the water's own shader and a self-lit pixel makes its
 *     own light.
 *
 *  2. SHADOWS FROM THE BIGGEST BLASTS. The blast_shadows brightest explosions in the light
 *     list (it is ranked by power, so they are the first explosions in it) are marched
 *     toward through the depth buffer from each surface they light, as a headlight is: a
 *     step that lands just behind something nearer the camera is in its shadow, and that
 *     surface loses blast_shadow_strength of that blast's light, diffuse and highlight
 *     together. The march runs toward the heart of the fireball, raised over the blast,
 *     and stops blast_shadow_near short of it, so the wreck or wall the blast sits on
 *     does not shadow its own fireball while a tank or a building beside it does. Only a
 *     surface turned toward the blast marches (one turned away keeps the wrap's last
 *     light, which marched would find its own back and come out as speckle). Muzzle
 *     flashes and fires never cast: a flash is two ticks long and a fire sits inside the
 *     wreck that is burning.
 *
 *     A DEPTH BUFFER HOLDS A SURFACE, NOT A SOLID, so what is behind a visible face has
 *     to be assumed, and the assumption is what sizes the shadow. A hull, a soldier or a
 *     piece of wreck is taken as blast_shadow_thick deep, a building, a wall or the
 *     ground as blast_shadow_wall (read from the class the normal target carries at the
 *     step). The fireball is a sphere, so the light a blocker stops is the share of the
 *     cone from the surface to that sphere it fills: a step counts by how far inside the
 *     blocker it is, from either face, against the cone's width there. A thin piece of
 *     wreck flying beside a fireball the size of a tank fills little of a cone that wide
 *     and casts a faint shadow; a building beside the surface fills all of a narrow one.
 *     Taken as half a cell deep, as everything once was, the flying pieces of a destroyed
 *     tank threw long, dark fans across two cells of grass.
 *
 *  LIGHT SPACE. The highlight is computed as linear light. With the light pass in display
 *  colour (linear_on 0) it is added to the frame's colour decoded with glint_decode and
 *  encoded again with glint_encode, and the light's colour is used as it is, which is how
 *  it was tuned. With the pass in linear light it is added to the radiance as it is, the
 *  light's colour is decoded first (it is a display value, the flame's colour on screen),
 *  and GLINT_LIN_GAIN keeps the strength the display-colour version has. The shadow takes
 *  back exactly what the point-light loop added (glint_point_diffuse mirrors it), in the
 *  encoding that loop adds in: the point lights are summed onto display colour in both
 *  modes (fx_lin_add), so the lost share is taken off display colour and decoded again.
 *
 *  DETERMINISM. The march is offset per pixel by interleaved gradient noise on the
 *  pixel's own position, never a clock, so two runs of one script are one picture. The
 *  offset is the same every frame, so its fine grain on a shadow's edge stays put on the
 *  screen; a temporal resolve can only average it away once the offset turns from frame
 *  to frame on that resolve's own frame index.
 *
 *  WHICH LIGHTS. Every light carries the radius of its flame (FxLight.flame), and a light
 *  whose flame is 0 puts no highlight: a standing building's own working lights, whose
 *  look was approved without one, unless light_spec_works is on.
 *
 *  OFF (light_spec 0) the block is a uniform branch not taken and the frame is the one
 *  the light pass drew without it, to the byte.
 * ==================================================================================== */
#ifndef OPENCNC3D_GLINT_GLSL_H
#define OPENCNC3D_GLINT_GLSL_H

extern const char* FX_GLSL_GLINT;

/* WHAT A GLOSSY SURFACE MIRRORS IS THE FLAME, and the flame is far brighter than its
   light's power says. A point light's power is set for the warm spill it adds to the
   colour of whatever it falls on, which is a small fraction of white; the flame itself is
   drawn near full white. The highlight is the flame seen in the surface, so it is raised
   by this factor toward the brightness the flame is drawn at, and light_spec_strength 1
   is that. Measured on a burning refinery and a destroyed tank: at a quarter of this a
   glint never cleared the grain of the hull's own paint. */
#define GLINT_GAIN 16.0f

/* THE SAME GLINT IN LINEAR LIGHT. With the light pass in linear (linear_on), the flame's
   colour is decoded before it is reflected, so the highlight shows the flame's own hue,
   and the film curve rolls off what passes white where the eight bit target clipped it.
   Both take brightness out of the highlight: at GLINT_GAIN alone the glints on a
   destroyed tank, the Barracks and the silos beside it summed to about four fifths of
   the light they add with the pass in display colour. This factor, measured over those
   blast moments, brings the sum back to within two percent of it, so light_spec_strength
   means the same in both. The blast shadows take back the point lights' own light,
   which is unchanged, and need nothing. */
#define GLINT_LIN_GAIN 1.3f

extern float g_glintPos[FX_MAX_LIGHTS * 4];   /* as last sent, for light_tiles.h */
void glint_light_uniforms(GLuint prog, int nl, int linLive);

#endif
