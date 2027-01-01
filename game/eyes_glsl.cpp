/* eyes_glsl.cpp -- shader text.
   One part of the game view; eyes_internal.h declares what the parts share. */
#include "eyes_internal.h"

/* ---------- rain_glsl.h ---------- */

/* A hash without sin(): the sine hash loses its randomness on a GPU once its argument
   passes a few thousand, and a lattice over a whole map at several rings a cell gets
   there. This one is the fract/dot construction that is stable at any magnitude. */
const char* RAIN_GLSL_RIPPLE =
    "float rn_h1(vec2 p) {\n"
    "    vec3 p3 = fract(vec3(p.xyx) * 0.1031);\n"
    "    p3 += dot(p3, p3.yzx + 33.33);\n"
    "    return fract((p3.x + p3.y) * p3.z);\n"
    "}\n"
    "vec2 rn_h2(vec2 p) {\n"
    "    vec3 p3 = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));\n"
    "    p3 += dot(p3, p3.yzx + 33.33);\n"
    "    return fract((p3.xx + p3.yz) * p3.zy);\n"
    "}\n"
    /* p: world xz in cells. t: seconds, already folded to 4/rate. scale: lattice cells
       per world cell. rate: base rings a second per lattice cell. density: the fraction
       of lattice cells that ring at all (a light rain has fewer rings, not fainter
       ones). Returns the slope of the ring field at p, in the lattice's own units. */
    "vec2 rn_ripple(vec2 p, float t, float scale, float rate, float density) {\n"
    "    vec2 q = p * scale;\n"
    "    vec2 cell = floor(q);\n"
    "    vec2 acc = vec2(0.0);\n"
    "    for (int j = -1; j <= 1; j++) {\n"
    "        for (int i = -1; i <= 1; i++) {\n"
    "            vec2 c = cell + vec2(float(i), float(j));\n"
    "            vec2 h = rn_h2(c);\n"
    "            if (h.x > density) continue;\n"
    /* each cell rings on its own clock: one of three rates, and its own phase */
    "            float mult = 1.0 + 0.25 * floor(h.y * 3.0);\n"
    "            float ph = fract(t * rate * mult + rn_h1(c + 17.0));\n"
    "            vec2 centre = c + 0.5 + (rn_h2(c + 5.0) - 0.5) * 0.7;\n"
    "            vec2 d = q - centre;\n"
    "            float dist = length(d);\n"
    "            if (dist < 1e-4) continue;\n"
    /* the ring: one crest at radius r, a wavelength wide, dying as it spreads. The
       amplitude falls LINEARLY with age: a square law was tried first and killed the
       ring while it was still a speck, so nothing on screen ever read as a circle. */
    "            float r = ph * 0.9;\n"
    "            float x = dist - r;\n"
    "            float env = exp(-x * x * 40.0);\n"
    "            float amp = 1.0 - ph;\n"
    /* d/dx of  cos(k x) * exp(-40 x^2)  with k = 12 */
    "            float dh = (-12.0 * sin(12.0 * x) - 80.0 * x * cos(12.0 * x)) * env * amp;\n"
    "            acc += (d / dist) * dh;\n"
    "        }\n"
    "    }\n"
    "    return acc;\n"
    "}\n";

const char* RAIN_GLSL_PUDDLE =
/* WHERE A PUDDLE IS, spelled once. Two consumers ask this and they must agree to the
   pixel or splashes land where there is no water: the light pass, which shades the
   puddle, and the splash placer, which may only throw a crown inside one. The noise is
   the cloud deck's own tiling field at a finer scale, two octaves, histogram equalised
   at boot so a threshold on it is a coverage fraction rather than an arbitrary level.

   THE FETCH ITSELF IS NOT IN HERE, and that is the one thing not shared. A fragment
   shader may call texture2D and take the derivative it wants; a vertex shader may not,
   and has to name the level. So each caller does its own two fetches at the two UVs
   below and hands the results here. The weights, the threshold and the edge, which are
   the parts that decide the SHAPE, have one spelling. */
"vec2 rn_puddle_uv1(vec2 p, float inv) { return p * inv + vec2(0.31, 0.77); }\n"
"vec2 rn_puddle_uv2(vec2 p, float inv) { return p * inv * 2.7 + vec2(0.66, 0.12); }\n"
"float rn_puddle_mask(float n1, float n2) { return n1 * 0.62 + n2 * 0.38; }\n"
/* THE RAMP IS CENTRED ON THE THRESHOLD, not grown upward from it. Widening it upward
   is not a soft edge, it is a smaller puddle: the 50% contour walks inward and the
   whole shape shrinks and pales together, which is what the first attempt at fading
   these edges actually did. Centred, the contour stays where the coverage dial put it
   and the band feathers to either side of it, which is the thing that was wanted. */
"float rn_puddle_cover(float m, float cover, float edge) {\n"
"    float t = 1.0 - cover;\n"
"    return smoothstep(t - edge * 0.5, t + edge * 0.5, m);\n"
"}\n";

/* One shader source assembled from the version line, which GLSL wants first, every
   shared function above, and the pass's own body. The caller frees it.
   GLSL 1.20 has no #include, and glShaderSource with several strings is harder to
   read than one buffer; the light program is built the same way in fx_post.h. */
char* rain_glsl_source(const char* body)
{
    static const char* head = "#version 120\n";
    const size_t n = strlen(head) + strlen(RAIN_GLSL_RIPPLE)
                  + strlen(RAIN_GLSL_PUDDLE) + strlen(body) + 1;
    char* out = (char*)malloc(n);
    if (!out) return 0;
    strcpy(out, head);
    strcat(out, RAIN_GLSL_RIPPLE);
    strcat(out, RAIN_GLSL_PUDDLE);
    strcat(out, body);
    return out;
}

/* ---------- pbr_glsl.h ---------- */

const char* PBR_GLSL_EXT =
    "#extension GL_ARB_shader_texture_lod : enable\n"
    "#ifdef GL_ARB_shader_texture_lod\n"
    "#define PBR_ENVLOD(s, d, l) textureCubeLod(s, d, l)\n"
    "#else\n"
    "#define PBR_ENVLOD(s, d, l) textureCube(s, d, l)\n"
    "#endif\n";

/* The uniforms and the helpers, after the light program's own uniforms (uSpecMap,
   uGNormSize, uReRough are read from there). */
const char* PBR_GLSL =
    /* uPbrOn is 0 with the dial off or no bake target, and the whole model is then a
       uniform branch not taken. uPbrEnvOn is 0 without a sky pack: the fill keeps its
       white hemisphere and the reflection sees the same hemisphere. uPbrDial is the
       roughness scale, the metalness scale, the reflection strength and how much of
       the sky's hue the fill takes. uPbrEnvNorm is
       pi over the luminance of the sky's irradiance on an upward surface, which turns
       the cube's radiance into a fraction of what an upward surface receives, so the
       reflection is measured in the same units as the fill and the sky photograph's
       own exposure drops out (m3_env_scale makes the same choice for the soldiers). */
    "uniform int   uPbrOn, uPbrEnvOn;\n"
    "uniform samplerCube uPbrEnv;\n"
    "uniform float uPbrEnvMaxLod, uPbrEnvNorm;\n"
    "uniform vec4  uPbrSH[9];\n"
    "uniform vec4  uPbrDial;\n"
    /* uPbrSun scales the sun's lobe on every material (pbr_sun_strength). */
    "uniform float uPbrSun;\n"
    "vec3 pbr_to_linear(vec3 c)  { return pow(max(c, vec3(0.0)), vec3(2.2)); }\n"
    "vec3 pbr_to_display(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }\n"
    "float pbr_luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }\n"
    "float pbr_ggx(float NoH, float a) {\n"
    "    float a2 = a * a;\n"
    "    float d = NoH * NoH * (a2 - 1.0) + 1.0;\n"
    "    return a2 / max(3.14159265 * d * d, 1e-7);\n"
    "}\n"
    /* Smith, height correlated, with the 4 NoL NoV of the microfacet denominator
       already cancelled: the lobe is D x V x F and nothing else. */
    "float pbr_vis(float NoV, float NoL, float a) {\n"
    "    float a2 = a * a;\n"
    "    float gv = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);\n"
    "    float gl = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);\n"
    "    return 0.5 / max(gv + gl, 1e-6);\n"
    "}\n"
    /* f90, the reflectance at grazing, follows f0 down below the 0.04 of ordinary paint
       (Filament's clamp(50 f0)): a surface whose map says it hardly reflects at all,
       concrete or rubber, must not then mirror the whole sky at its silhouette. */
    "float pbr_f90(vec3 f0) { return clamp(50.0 * dot(f0, vec3(0.3333)), 0.0, 1.0); }\n"
    "vec3 pbr_fresnel(vec3 f0, float u) {\n"
    "    return f0 + (vec3(pbr_f90(f0)) - f0) * pow(clamp(1.0 - u, 0.0, 1.0), 5.0);\n"
    "}\n"
    /* The sky's irradiance on a surface facing n, the cosine convolution already folded
       into the coefficients by the baker (the same nine terms as m3_sh). */
    "vec3 pbr_sh(vec3 n) {\n"
    "    return uPbrSH[0].rgb * 0.282095\n"
    "         + uPbrSH[1].rgb * (0.488603 * n.y)\n"
    "         + uPbrSH[2].rgb * (0.488603 * n.z)\n"
    "         + uPbrSH[3].rgb * (0.488603 * n.x)\n"
    "         + uPbrSH[4].rgb * (1.092548 * n.x * n.y)\n"
    "         + uPbrSH[5].rgb * (1.092548 * n.y * n.z)\n"
    "         + uPbrSH[6].rgb * (0.315392 * (3.0 * n.z * n.z - 1.0))\n"
    "         + uPbrSH[7].rgb * (1.092548 * n.x * n.z)\n"
    "         + uPbrSH[8].rgb * (0.546274 * (n.x * n.x - n.y * n.y));\n"
    "}\n"
    /* THE SKY'S COLOUR on a surface facing n, at a luminance of one: the hue of the
       light it receives from the sky, with the brightness left to the fill's own
       hemisphere term. Taken this way so a sky photograph can colour the shade (blue on
       a roof, the ground's colour underneath) without being able to change how bright
       the shade is, which is the fill dial's job. */
    "vec3 pbr_sky_hue(vec3 n) {\n"
    "    if (uPbrEnvOn != 1) return vec3(1.0);\n"
    "    vec3 e = max(pbr_sh(n), vec3(0.0));\n"
    "    float l = pbr_luma(e);\n"
    "    return mix(vec3(1.0), l > 1e-4 ? clamp(e / l, vec3(0.0), vec3(4.0)) : vec3(1.0), uPbrDial.w);\n"
    "}\n"
    /* The world as a mirror of this roughness sees it in direction r, as a fraction of
       the irradiance an upward surface receives (divided by pi: a uniform sky reads 1).
       The photograph is a canyon rim, sky above and sunlit rock below, and its colour
       is taken at the same share as the fill's (pbr_sky_hue), so a desert base does not
       turn blue in its steel. Without a sky pack, the white hemisphere the fill uses. */
    "vec3 pbr_sky_radiance(vec3 r, float rough) {\n"
    "    if (uPbrEnvOn != 1) return vec3(0.6 + 0.4 * r.y);\n"
    "    vec3 e = pbr_to_linear(PBR_ENVLOD(uPbrEnv, r, rough * uPbrEnvMaxLod).rgb) * uPbrEnvNorm;\n"
    "    return mix(vec3(pbr_luma(e)), e, uPbrDial.w);\n"
    "}\n"
    /* The other half of the split sum, Karis's analytic fit (as m3_env_brdf). */
    "vec2 pbr_env_brdf(float rough, float NoV) {\n"
    "    vec4 c0 = vec4(-1.0, -0.0275, -0.572,  0.022);\n"
    "    vec4 c1 = vec4( 1.0,  0.0425,  1.040, -0.040);\n"
    "    vec4 r  = rough * c0 + c1;\n"
    "    float a = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;\n"
    "    return vec2(-1.04, 1.04) * a + r.zw;\n"
    "}\n"
    "vec3 pbr_env_spec(vec3 f0, float rough, float NoV) {\n"
    "    vec2 ab = pbr_env_brdf(rough, NoV);\n"
    "    return f0 * ab.x + vec3(pbr_f90(f0) * ab.y);\n"
    "}\n"
    /* SPECULAR OCCLUSION from the ambient occlusion (Lagarde's fit): a crease that the
       occlusion darkens must not then mirror the open sky, or every panel seam glows. */
    "float pbr_spec_occlusion(float NoV, float ao, float rough) {\n"
    "    return clamp(pow(NoV + ao, exp2(-16.0 * rough - 1.0)) - 1.0 + ao, 0.0, 1.0);\n"
    "}\n"
    /* THE MATERIAL, as the header describes: x roughness, y metalness, z the
       reflectance of its dielectric part at normal incidence, 0.04 for paint, less where
       the map's strength is lower (masonry and rubber), up to 0.06 for glass; w is 1
       where a specular map covers the texel and 0 where none does, and sheen is the
       map's upright sheen (its blue). albG is the texel's own colour, display encoded
       (the colour over the baked shade).

       METAL IS A MATERIAL CLASS, READ FROM THE MAP'S GREEN. The baker gives every part
       one tightness by its class and leaves it alone, but scales the strength (red) by
       how light each texel is against its part, so a light patch of paint on painted
       plate reaches the strength of bare steel. The barracks' camouflaged roof is that
       case: plate, 0.55 tight, its light grey patches as strong as steel, and as metal
       they mirrored the sky in a speckle of light blue. Steel, pipe, bronze, polished
       metal and glass are 0.60 and tighter; plate, trim, galvanised sheet, towers and
       paint are 0.55 and looser, and are lit as the painted surfaces they are drawn as.

       vspec_gloss (uSpecGloss) tightens every highlight as it always did: the old lobe
       multiplied a Blinn exponent by it, and a GGX width goes as one over the square
       root of that exponent, so roughness goes as its fourth root. */
    "vec4 pbr_material(vec2 tc, vec3 albG, out float sheen) {\n"
    "    float rough = uReRough;\n"
    "    float metal = 0.0, f0 = 0.04, mapped = 0.0;\n"
    "    sheen = 0.0;\n"
    "    if (uSpecOn == 1) {\n"
    "        vec4 sp = texture2D(uSpecMap, (floor(tc * uGNormSize) + 0.5) / uGNormSize);\n"
    "        if (sp.a > 0.5) {\n"
    "            mapped = 1.0;\n"
    "            sheen = sp.b;\n"
    "            float mx = max(albG.r, max(albG.g, albG.b));\n"
    "            float sat = (mx - min(albG.r, min(albG.g, albG.b))) / max(mx, 1e-4);\n"
    "            float metalClass = smoothstep(0.555, 0.60, sp.g);\n"
    "            metal = smoothstep(0.45, 0.85, sp.r) * metalClass\n"
    "                  * (1.0 - smoothstep(0.25, 0.55, sat))\n"
    "                  * smoothstep(0.015, 0.06, pbr_luma(pbr_to_linear(albG)));\n"
    /* HOUSE PAINT ON A STEEL PART IS PAINT. The part's tightness is the steel's, and
       a red band or a yellow panel on it took steel's gloss and a reflection with it,
       and went pink. Below glass's tightness (0.85 and up, which stays smooth), a
       texel of a metal-class part that is not itself metal is lit as paint: paint's
       tightness, paint's reflectance. */
    "            float onSteel = metalClass * (1.0 - smoothstep(0.78, 0.84, sp.g)) * (1.0 - metal);\n"
    "            float g = mix(sp.g, min(sp.g, 0.45), onSteel);\n"
    "            rough = mix(0.95, 0.15, g) * inversesqrt(sqrt(max(uSpecGloss, 0.01)));\n"
    "            f0 = mix(0.04 * clamp(sp.r / 0.3, 0.2, 1.5), 0.04, onSteel);\n"
    "        }\n"
    "    }\n"
    "    return vec4(clamp(rough * uPbrDial.x, 0.06, 1.0), clamp(metal * uPbrDial.y, 0.0, 1.0), f0, mapped);\n"
    "}\n"
    /* HOW MUCH OF A DIELECTRIC'S SKY REFLECTION IS NEW. A rough painted surface mirrors
       the sky as an even veil that hardly changes with the view, and the painted colour
       already holds it: the remasters were painted to look right as lit surfaces, and
       their value is the paint and its sheen together. Added again, that veil laid a
       milky film over every dark texel and took a fifth of the saturation out of the
       house colours. What the paint cannot hold is the reflection of a smooth surface,
       which moves with the view: glass, lenses, polished parts. So the reflection is
       added in full at glass's roughness (0.2), fades out by bronze's (0.4), and is
       gone at paint's and everything rougher. A metal has no painted diffuse to hold
       it and always reflects in full. */
    "float pbr_sheen_weight(float rough) { return 1.0 - smoothstep(0.20, 0.45, rough); }\n"
    /* PAINTED CAVITY: a texel painted near black is soot, grime, a seam or a painted
       crease far more often than black gloss, and the occlusion target is too coarse to
       know it. Its reflections fade out with its darkness, to nothing. A smooth texel
       is exempt: dark glass is the one dark thing that does mirror the sky. */
    "float pbr_cavity(vec3 albG, float rough) {\n"
    "    return max(smoothstep(0.03, 0.30, pbr_luma(albG)), 1.0 - smoothstep(0.20, 0.35, rough));\n"
    "}\n"
    /* THE LINEAR ENERGIES from the relight's gamma-domain sums. lg is today's diffuse
       light on this pixel (fill plus suns), amb the fill's share of it, sun the main
       sun's share (NoL and shadow included). Decoding the SUM keeps the diffuse exactly
       where it was; the shares then split that linear total in the same proportion, so
       the sun lobe and the fill's colour stay in step with it. Returns x the fill's
       linear energy, y the main sun's, and z the level the sky reflection is measured
       against.

       THAT LEVEL IS THE SKY'S SHARE OF THE OPEN-AIR LIGHT, KEPT AS A RATIO. What the
       dials say about the sky is how strong the fill is next to the sun: ambUp, the
       fill on an upward surface, against openUp, fill and sun together there. That
       ratio (about one to three) is the art direction, and it is a ratio, so it is
       carried over unchanged onto the linear light of open ground. Decoding the fill
       on its own instead squares that ratio away (one to twenty) and every metal
       mirrored a world as dark as its own shadow and read as black; measuring against
       the sunlit level instead put a grey film of sky over every dark wall. The
       photograph cannot settle it: it is eight bit, so its sky and its sunlit rock
       arrive at about the same level.

       WITH LINEAR LIGHT ON the light pass converts every tuned light the same way,
       fx_lin_gain (the tuned factor raised to linear_light_k), and the relight's diffuse
       is that converted light, so the energies here are converted the same way and stay
       in step with it when the dial moves. At its default of 2.2 the figures are the
       ones above. The ratio carry stays: the sky and sun are not yet summed in linear
       with energies of their own, and until they are the dials' one to three is still
       the art direction. */
    "vec3 pbr_irradiance(float lg, float amb, float sun, float ambUp, float openUp) {\n"
    "    float total = uLinOn == 1 ? fx_lin_gain(lg) : pow(max(lg, 0.0), 2.2);\n"
    "    float inv = 1.0 / max(lg, 1e-4);\n"
    "    float sky = (uLinOn == 1 ? fx_lin_gain(openUp) : pow(max(openUp, 0.0), 2.2))\n"
    "              * clamp(ambUp / max(openUp, 1e-4), 0.0, 1.0);\n"
    "    return vec3(total * amb * inv, total * sun * inv, sky);\n"
    "}\n";

/* ---------- ground_material_glsl.h ---------- */

const char* GM_GLSL =
    /* uGmTheater: x snow, y desert sand, z grass; 1 where this theater's open ground
       can be that material. uGmStrength: x snow, y wet shore, z dry sand, w grass.
       uGmSparkle: the snow's glints. uGmWet: x the wet band's width in shore-field
       units, y 1 when the shore field is bound this frame and the ground meets the water
       itself, z the field's value at the swash's inland reach, w half the fade across
       that edge. uGmSnowSky: the cool tint the sky lends snow, luminance 1. */
    "uniform int   uGmOn;\n"
    "uniform vec3  uGmTheater;\n"
    "uniform vec4  uGmStrength;\n"
    "uniform float uGmSparkle;\n"
    "uniform vec4  uGmWet;\n"
    "uniform vec3  uGmSnowSky;\n"
    "uniform int   uGmView;\n"
    "vec3 gm_dec(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }\n"
    "vec3 gm_enc(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }\n"
    /* Sine-free hashes: a sine of a large argument differs between drivers, and these
       are fed whole-number cell coordinates that grow with the map. */
    "float gm_hash(vec2 p) {\n"
    "    vec3 q = fract(vec3(p.xyx) * 0.1031);\n"
    "    q += dot(q, q.yzx + 33.33);\n"
    "    return fract((q.x + q.y) * q.z);\n"
    "}\n"
    "vec2 gm_hash2(vec2 p) {\n"
    "    vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));\n"
    "    q += dot(q, q.yzx + 33.33);\n"
    "    return fract((q.xx + q.yz) * q.zy);\n"
    "}\n"
    "float gm_vnoise(vec2 p) {\n"
    "    vec2 i = floor(p), f = fract(p);\n"
    "    f = f * f * (3.0 - 2.0 * f);\n"
    "    return mix(mix(gm_hash(i), gm_hash(i + vec2(1.0, 0.0)), f.x),\n"
    "               mix(gm_hash(i + vec2(0.0, 1.0)), gm_hash(i + vec2(1.0, 1.0)), f.x), f.y);\n"
    "}\n"
    /* THE GLINTS' FRAME: the camera's own axis (toward the eye) in xyz and, in w, the
       size of the world-space cell a glint lives in. Both are the same for every pixel
       of a frame and neither changes while the view scrolls, because this camera only
       translates: the axis is the ray through the middle of the screen, and the cell is
       four times the footprint of one pixel at the ground plane on that ray, rounded up
       to a power of two, so it changes only when the zoom crosses a step. Taking the
       glint's eye direction from each pixel's own ray instead would be the exact answer,
       and it re-deals almost every glint after a one-cell scroll: the sparkle would
       twinkle like noise whenever the view moves, which is shimmer and not snow. The
       cell is four pixels and not two because the position this pass rebuilds from
       depth wanders by a pixel or so between two views of the same ground; with dots
       spaced that far apart a wander moves a dot rather than dealing a new one.
       Four pixels at the 900 lines the glints were tuned at (gm_res): a taller picture
       of the same view, a Retina window or a supersampled one, keeps the same cell on
       the ground and so the same number of glints, where counting in its own pixels it
       dealt about four times as many at twice the height and turned the snow to specks. */
    "float gm_res() { return max(uDepthSize.y / 900.0, 1.0); }\n"
    "vec4 gm_frame() {\n"
    "    vec3 c0 = fx_world(vec2(0.5), 0.0), c1 = fx_world(vec2(0.5), 0.5);\n"
    "    vec3 cx = fx_world(vec2(0.5 + 1.0 / max(uDepthSize.x, 1.0), 0.5), 0.5);\n"
    "    vec3 ax = normalize(c0 - c1);\n"
    "    float ang = length(cx - c1) / max(length(c1 - uCamPos), 1e-4);\n"
    "    float t = max(uCamPos.y, 1e-3) / max(ax.y, 0.2);\n"
    "    float reach0 = t * ang / max(ax.y, 0.2);\n"
    "    return vec4(ax, exp2(ceil(log2(max(reach0 * 4.0 * gm_res(), 1e-5)))));\n"
    "}\n"
    /* ONE FACET GLINT. The ground is cut into world-space cells of the frame's cell size.
       Each cell holds one small mirror at a hashed spot, turned at a hashed angle
       anywhere up to about eighty degrees off the surface, as loose crystals are; it
       flashes when its tilt sends the sun along the camera's axis, so which cells glint
       depends on where the sun is and on the camera's angle, as it does on real snow,
       and about as many glint with the sun behind the eye as with it in front. The spot
       is a soft dot about a pixel wide, measured in this pixel's own footprint (reach,
       taken at the tuned 900 lines like the cell, so a taller picture draws the same dot
       over more of its pixels), so a dot that falls between two pixel centres lights
       both a little instead of vanishing. cone is the cosine the facet's normal must reach toward the half
       vector: closer to 1 is rarer. */
    "float gm_glint(vec2 xz, vec3 n, vec3 H, float cell, float reach, float cone) {\n"
    "    float r = max(reach, 1e-5);\n"
    "    vec2 g = xz / cell;\n"
    "    vec2 id = floor(g);\n"
    "    vec2 c = id + 0.2 + 0.6 * gm_hash2(id);\n"
    "    float px = length(g - c) * cell / r;\n"
    "    float spot = 1.0 - smoothstep(0.35, 1.10, px);\n"
    "    vec2 t = gm_hash2(id + vec2(17.0, 59.0)) * 2.0 - 1.0;\n"
    "    float h = 0.15 + 0.85 * gm_hash(id + vec2(41.0, 7.0));\n"
    "    vec3 T = normalize(cross(n, vec3(0.0, 0.0, 1.0)) + vec3(1e-4, 0.0, 0.0));\n"
    "    vec3 B = cross(T, n);\n"
    "    vec3 m = normalize(n * h + t.x * T + t.y * B);\n"
    "    return spot * smoothstep(cone, mix(cone, 1.0, 0.35), dot(m, H));\n"
    "}\n"
    /* Oren-Nayar's rough diffuse, the qualitative form: s2 is the facet slope variance. */
    "float gm_oren(vec3 n, vec3 L, vec3 V, float s2) {\n"
    "    float NoL = max(dot(n, L), 0.0), NoV = max(dot(n, V), 0.0);\n"
    "    float A = 1.0 - 0.5 * s2 / (s2 + 0.33), B = 0.45 * s2 / (s2 + 0.09);\n"
    "    vec3 lp = L - n * dot(n, L), vp = V - n * dot(n, V);\n"
    "    float cphi = max(dot(lp, vp) / max(length(lp) * length(vp), 1e-4), 0.0);\n"
    "    float cA = min(NoL, NoV), cB = max(NoL, NoV);\n"
    "    float sinA = sqrt(max(1.0 - cA * cA, 0.0));\n"
    "    float tanB = sqrt(max(1.0 - cB * cB, 0.0)) / max(cB, 1e-3);\n"
    "    return NoL * (A + B * cphi * sinA * tanB);\n"
    "}\n"
    /* THE MATERIAL STEP. albIn is the ground's colour before any light (the pass's own
       albedo: gamma encoded, or linear radiance under linear light); slopeLight is the
       light the caller would have multiplied it by, after its pale-ground rolloff; geo
       is how far the normal rebuilt from depth agrees with the surface's own (1 on clean
       ground, low on a depth seam, where the pixel footprint and the art's relief are
       both meaningless); stone is 1 on the generated rock and gravel and the stone
       materials. Returns the lit colour, in the space it was handed in.

       The caller's light is rebuilt here term by term (sky, sun, second sun) so each
       material can change the term it changes. A material's change is a RATIO against
       that plain light, worked out in linear light; the caller's light, rolloff
       included, stays as it was underneath. Without linear light the pass multiplies
       gamma-encoded colour, so a linear ratio r is applied to it as r^(1/2.2), which is
       the same change seen in linear. alb is always the gamma-encoded colour, for the
       masks, and albLin always the linear one, for the light. */
    "vec3 gm_ground(vec3 albIn, float slopeLight, vec3 P, vec3 n, vec3 relG,\n"
    "               float sh, float cl, float reach, float geo, float stone) {\n"
    "    vec3 alb = fx_lin_encode(albIn);\n"
    "    vec3 lit = albIn * fx_lin_gain(slopeLight);\n"
    "    float lum = dot(alb, vec3(0.2126, 0.7152, 0.0722));\n"
    "    float mx = max(alb.r, max(alb.g, alb.b)), mn = min(alb.r, min(alb.g, alb.b));\n"
    "    float sat = (mx - mn) / max(mx, 1e-3);\n"
    "    float up = n.y;\n"
    "    float soft = 1.0 - clamp(stone, 0.0, 1.0);\n"
    "    float rl = length(relG);\n"
    /* the masks, 0 to 1, before any strength dial */
    "    float mSnow = uGmTheater.x * smoothstep(0.28, 0.48, lum)\n"
    "                * (1.0 - smoothstep(0.12, 0.30, sat)) * smoothstep(0.25, 0.50, up);\n"
    "    float warm = smoothstep(0.03, 0.12, (alb.r - alb.b) / max(mx, 1e-3));\n"
    "    float mSand = soft * uGmTheater.y * warm * smoothstep(0.15, 0.35, lum) * smoothstep(0.55, 0.80, up);\n"
    "    float green = (alb.g - max(alb.r, alb.b)) / max(mx, 1e-3);\n"
    "    float mGrass = soft * uGmTheater.z * smoothstep(0.02, 0.10, green) * smoothstep(0.55, 0.80, up);\n"
    "    float mWet = 0.0;\n"
    "    if (uGmWet.y > 0.5 && uTerrainWaterOn == 1 && uGmStrength.y > 0.0) {\n"
    "        float shore = texture2D(uTerrainWater, P.xz * uTerrainWaterScale).r;\n"
    /* Inland of the swash's reach (uGmWet.z), in shore-field units; a slow world-space
       noise moves the band's inland edge so it is a tide line and not a contour. Faded
       out under the swash itself, which draws its own water and must not be darkened
       twice. Only on SOIL: warm, level, mid to dark. Snow by a river would go to grey
       slush and read as a fault, grass does not darken like a porous bank, and pale
       ground is snow, a road or the lit face of a stone. The shaded faces of the boulders
       painted along a bank cannot be told from soil by colour or by the painting's
       relief (grass carries as much relief as a boulder at this scale), so they take the
       darkening, as stones at a waterline are wet too; the reflections are held back on
       dark paint below, which is what had turned them grey-blue. */
    "        float inland = uGmWet.z - shore;\n"
    "        float wobble = (gm_vnoise(P.xz * 1.7) - 0.5) * 0.7 * uGmWet.x;\n"
    "        float band = 1.0 - smoothstep(0.0, uGmWet.x, inland + wobble);\n"
    "        float wash = smoothstep(-uGmWet.w, uGmWet.w, -inland);\n"
    "        float soil = 1.0 - smoothstep(0.34, 0.46, lum);\n"
    "        mWet = soft * band * (1.0 - wash) * (1.0 - mSnow) * (1.0 - mGrass) * warm * soil\n"
    "             * smoothstep(0.70, 0.90, up);\n"
    "    }\n"
    /* The tuning views paint display colours, decoded under linear light so they read
       the same on screen either way. */
    "    if (uGmView == 2 && uTerrainWaterOn == 1) {\n"
    "        float r = texture2D(uTerrainWater, P.xz * uTerrainWaterScale).r;\n"
    "        return fx_lin_decode(vec3(clamp((r - 0.4) * 5.0, 0.0, 1.0), r > uTerrainDryEdge ? 1.0 : 0.0, r > 0.5 ? 1.0 : 0.0));\n"
    "    }\n"
    "    if (uGmView == 3) return fx_lin_decode(vec3(clamp(rl * geo / 3.0, 0.0, 1.0), lum, stone));\n"
    "    if (uGmView == 1)\n"
    "        return fx_lin_decode(mix(vec3(lum * 0.35), vec3(1.0, 0.0, 1.0), mWet) + vec3(0.0, 0.0, 1.0) * mSnow\n"
    "             + vec3(1.0, 0.5, 0.0) * mSand + vec3(0.0, 1.0, 0.0) * mGrass);\n"
    "    if (uGmTheater.x * uGmStrength.x + mSand * uGmStrength.z + mGrass * uGmStrength.w\n"
    "        + mWet * uGmStrength.y < 1e-3) return lit;\n"
    "\n"
    "    vec3 L = -uSunDir, V = normalize(uCamPos - P);\n"
    "    float NoL = dot(n, L), NoV = max(dot(n, V), 0.05);\n"
    "    float vis = 1.0 - max(sh * uSStrength, cl * uCStrength);\n"
    /* What a glint or a highlight needs is the sun's disc itself, so its gate is the
       shadow and the cloud as they are, not the strength dials: those set how dark a
       shadow PAINTS (the fill the sky and the bounce leave in it), and a shadow painted
       at 85 percent still has the whole sun blocked. */
    "    float sunDisc = smoothstep(0.55, 0.90, 1.0 - max(sh, cl)) * smoothstep(0.0, 0.15, NoL);\n"
    "    float sky = uTerrainAmbient * uSkyEnergy * (0.65 + 0.35 * max(up, 0.0));\n"
    "    float sun = uSunEnergy * max(NoL, 0.0) * vis;\n"
    "    float second = uSecondSunOn > 0.5 ? uSecondSunEnergy * max(dot(n, -uSecondSunDir), 0.0) : 0.0;\n"
    "    float base = max(sky + sun + second, 1e-4);\n"
    "    float flatL = max(-uSunDir.y, 0.05);\n"
    "    vec3 light = vec3(base);\n"
    "    vec3 add = vec3(0.0);\n"
    "    vec3 albLin = uLinOn == 1 ? albIn : gm_dec(alb);\n"
    "    float gReach = reach * gm_res();\n"
    "    float glintOk = soft * geo * (1.0 - smoothstep(0.08, 0.16, gReach)) * sunDisc;\n"
    "    vec4 fr = vec4(0.0);\n"
    "    vec3 H0 = vec3(0.0, 1.0, 0.0);\n"
    "    if (glintOk > 0.0 && (mSnow * uGmSparkle > 0.0 || mSand * uGmStrength.z > 0.0)) {\n"
    "        fr = gm_frame();\n"
    "        H0 = normalize(L + fr.xyz);\n"
    "    }\n"
    /* SNOW. The sky's colour is the sky's, so on a snow map it is cool on all the open
       ground: the dirt, the roads and the rock as well as the snow, since a mask edge
       between snow that went blue in shade and a patch beside it that did not would draw
       a seam. sky0 and sun0 are the two terms on level ground in full sun, and the sun is
       warmed by (1 - cool) x sky0 / sun0, which makes their sum there exactly neutral:
       white in the sun, blue where only the sky reaches, at the luminance it had.
       The wrap is the snow's own, normalised against level ground, so it bends the
       terminator across a hillside without moving the brightness of a flat field. */
    "    if (uGmTheater.x > 0.0 && uGmStrength.x > 0.0) {\n"
    "        float s = uGmStrength.x;\n"
    "        float wrap = 0.25 * s * mSnow;\n"
    "        float ws = max((NoL + wrap) / (1.0 + wrap), 0.0) * flatL / ((flatL + wrap) / (1.0 + wrap));\n"
    "        vec3 cool = max(mix(vec3(1.0), uGmSnowSky, s * uGmTheater.x), vec3(0.0));\n"
    "        float sky0 = uTerrainAmbient * uSkyEnergy, sun0 = uSunEnergy * flatL;\n"
    "        vec3 warmSun = max(vec3(1.0) + (vec3(1.0) - cool) * sky0 / max(sun0, 0.05), vec3(0.0));\n"
    "        light = sky * cool + uSunEnergy * ws * vis * warmSun + second;\n"
    "        if (fr.w > 0.0 && mSnow * uGmSparkle > 0.0)\n"
    "            add += vec3(0.9, 0.95, 1.0) * (2.0 * uGmSparkle * mSnow * uSunEnergy * glintOk)\n"
    "                 * gm_glint(P.xz, n, H0, fr.w, gReach, 0.978);\n"
    "    }\n"
    /* DRY SAND, the rough diffuse in place of the plain one, normalised to level ground
       under the same eye so a flat pan keeps its brightness. Its glints are a quartz
       grain catching the sun at the size of a pixel: added in the sand's own colour, so
       a glinting grain reads as a brighter grain of the same sand and never as a white
       speck, and rarer than the snow's. */
    "    if (mSand > 0.0 && uGmStrength.z > 0.0) {\n"
    "        float s = uGmStrength.z;\n"
    "        float s2 = 0.30 * s * s;\n"
    "        float on = gm_oren(n, L, V, s2) * flatL / max(gm_oren(vec3(0.0, 1.0, 0.0), L, V, s2), 1e-3);\n"
    "        light = mix(light, vec3(sky + uSunEnergy * on * vis + second), mSand);\n"
    "        if (fr.w > 0.0)\n"
    "            add += albLin * (1.0 * s * mSand * uSunEnergy * glintOk)\n"
    "                 * gm_glint(P.xz, n, H0, fr.w, gReach, 0.996);\n"
    "    }\n"
    "    vec3 albMod = albLin;\n"
    /* WET SHORE. Water filling the pores darkens a porous surface and deepens its colour:
       a power on the decoded albedo and a gain, as the rain does to the whole map. The
       film on top is smooth water, F0 0.02, on the art's own relief (bounded: at a
       painted edge the gradient is a cliff, and an unbounded tilt fires every grazing
       term at once) so the highlight breaks up the way wet grains do rather than lying
       on the ground as one disc. It mirrors the sky at its Fresnel weight, F times the
       same sky the diffuse is lit by, which from this camera's height is a few percent.
       Both reflections are held back where the painting is dark: the art has its
       crevices and the shaded sides of its stones painted in, and those see neither the
       sky nor the sun, so lifting them to the sky's blue-grey is exactly wrong. */
    "    if (mWet > 0.0 && uGmStrength.y > 0.0) {\n"
    "        float k = min(mWet * uGmStrength.y, 1.5);\n"
    "        albMod = mix(albMod, pow(albMod, vec3(1.3)) * 0.82, clamp(0.75 * k, 0.0, 1.0));\n"
    "        vec3 rel = (rl > 0.5 ? relG * (0.5 / rl) : relG) * geo;\n"
    "        vec3 nw = normalize(n - rel * 0.35);\n"
    "        float wNoL = max(dot(nw, L), 0.0), wNoV = max(dot(nw, V), 0.05), NoH = max(dot(nw, normalize(L + V)), 0.0);\n"
    "        float a = 0.22 * 0.22, a2 = a * a;\n"
    "        float den = NoH * NoH * (a2 - 1.0) + 1.0;\n"
    "        float D = a2 / max(3.14159265 * den * den, 1e-5);\n"
    "        float kg = 0.5 * a;\n"
    "        float G = (wNoL / (wNoL * (1.0 - kg) + kg)) * (wNoV / (wNoV * (1.0 - kg) + kg));\n"
    "        float F = 0.02 + 0.98 * pow(clamp(1.0 - dot(V, normalize(L + V)), 0.0, 1.0), 5.0);\n"
    "        float occ = smoothstep(0.015, 0.08, dot(albLin, vec3(0.2126, 0.7152, 0.0722)));\n"
    "        float sunDiscW = smoothstep(0.55, 0.90, 1.0 - max(sh, cl));\n"
    "        float spec = min(F * D * G / max(4.0 * wNoV, 0.05), 2.0) * uSunEnergy * sunDiscW;\n"
    "        float Fv = 0.02 + 0.98 * pow(clamp(1.0 - wNoV, 0.0, 1.0), 5.0);\n"
    "        vec3 skyRefl = vec3(0.80, 0.90, 1.0) * (Fv * sky);\n"
    "        add += (vec3(spec) + skyRefl) * (k * occ);\n"
    "    }\n"
    /* GRASS. The sheen is the cloth distribution, broad, on the ground's smooth normal:
       a field is a velvet of blades, and what it throws back at a grazing sun is the
       waxy surface of the blades, in their own colour lightened. On the smooth normal
       and not on the painting's relief, because relief-bent sheen is per-pixel grain on
       a field the painting already textures. It is normalised the way the snow and the
       sand are: the same lobe on level ground is taken off, because the painting already
       holds a level field's brightness, so a flat meadow keeps exactly the brightness it
       had and the sheen shows only as hillsides turn their blades toward or away from
       the light. The light through the blades is there only as the view turns into the
       sun, and is the blades' colour deepened toward yellow-green, which is what light
       that has passed through a leaf is. From this camera, with the sun behind it, both
       are slight: grass seen from above with the sun at one's back is close to matte,
       and this does not pretend otherwise. */
    "    if (mGrass > 0.0 && uGmStrength.w > 0.0) {\n"
    "        float s = uGmStrength.w * mGrass;\n"
    "        float inv = 1.0 / 0.45;\n"
    "        vec3 H = normalize(L + V);\n"
    "        float fNoL = max(NoL, 0.0), fNoH = clamp(dot(n, H), 0.0, 1.0);\n"
    "        float sheen = (2.0 + inv) * pow(max(1.0 - fNoH * fNoH, 0.0), 0.5 * inv) / 6.2831853\n"
    "                    / max(4.0 * (fNoL + NoV - fNoL * NoV), 0.2) * fNoL;\n"
    "        float lNoL = max(L.y, 0.0), lNoV = max(V.y, 0.05), lNoH = clamp(H.y, 0.0, 1.0);\n"
    "        sheen -= (2.0 + inv) * pow(max(1.0 - lNoH * lNoH, 0.0), 0.5 * inv) / 6.2831853\n"
    "               / max(4.0 * (lNoL + lNoV - lNoL * lNoV), 0.2) * lNoL;\n"
    "        float gl = dot(albLin, vec3(0.2126, 0.7152, 0.0722));\n"
    "        vec3 sheenCol = mix(albLin, vec3(gl), 0.3) * 4.0;\n"
    "        float back = pow(clamp(-dot(V, L), 0.0, 1.0), 2.0);\n"
    "        vec3 through = albLin * vec3(0.9, 1.25, 0.45) * (back * 0.30);\n"
    "        add += (sheenCol * sheen + through * smoothstep(0.0, 0.2, NoL))\n"
    "               * (s * uSunEnergy * vis);\n"
    "    }\n"
    /* Under linear light the step is the plain product and sum, in radiance; the caller's
       light keeps the conversion it has everywhere else in the pass. */
    "    if (uLinOn == 1)\n"
    "        return max(albMod * fx_lin_gain(slopeLight) * (light / base) + add, vec3(0.0));\n"
    "    vec3 outc = gm_enc(albMod) * slopeLight * pow(light / base, vec3(1.0 / 2.2));\n"
    "    if (add != vec3(0.0)) outc = gm_enc(max(gm_dec(outc) + add, vec3(0.0)));\n"
    "    return outc;\n"
    "}\n";

/* ---------- glint_glsl.h ---------- */

/* Appended to the light program after FX_COMMON, so fx_world, uVP, uDepth, uCamPos and
   the point lights' own uniforms are already declared. */
const char* FX_GLSL_GLINT =
    "uniform int   uGlintOn;\n"
    "uniform float uGlintSpec, uGlintPaint, uGlintShadow, uGlintThick, uGlintWall, uGlintNear;\n"
    "uniform int   uGlintSteps;\n"
    /* per light: where its highlight and shadow come from (the light raised to the heart
       of its flame, FxLight.lift), and in w the radius of its flame, negative when it
       casts a shadow this frame and 0 when it puts no highlight at all */
    "uniform vec4  uGlintPos[24];\n"
    "vec3 glint_decode(vec3 c) { return pow(max(c, vec3(0.0)), vec3(2.2)); }\n"
    "vec3 glint_encode(vec3 c) { return pow(max(c, vec3(0.0)), vec3(1.0 / 2.2)); }\n"
    /* What the point-light loop in the light pass added for light i: kept in step with
       that loop, so a shadow takes back exactly the light that was given. */
    "vec3 glint_point_diffuse(int i, vec3 n, vec3 L, float att) {\n"
    "    return uLightCol[i].rgb * uLightCol[i].w * att * (0.35 + 0.65 * max(0.0, dot(n, L)));\n"
    "}\n"
    /* One light's highlight, before its colour and N.L included: a GGX lobe with Smith
       visibility and a Schlick Fresnel from f0, the relight's own form (fx_post.h).
       A FLASH IS NOT A POINT. A fireball half a cell across reflects in a hull as a blob of
       that size, not as a pinprick, so the light is a sphere of radius r: the lobe is
       taken toward the point of the sphere nearest the reflected view ray, and widened by
       the angle the sphere subtends, with its peak lowered by the same ratio so the energy
       stays what a point would give (the representative-point sphere light). Lv runs
       from the surface to the sphere's centre. */
    "float glint_lobe(vec3 n, vec3 V, vec3 Lv, float r, float rough, float f0) {\n"
    "    float d   = max(length(Lv), 1e-4);\n"
    "    vec3  R   = reflect(-V, n);\n"
    "    vec3  c2r = dot(Lv, R) * R - Lv;\n"
    /* (both directions are divided by a floored length rather than normalised: where
       the reflected ray runs through the sphere's centre, or the light sits exactly
       behind the eye, a zero vector must give a dark pixel, not a NaN a float target
       would carry into the bloom) */
    "    vec3  Lr  = Lv + c2r * clamp(r / max(length(c2r), 1e-4), 0.0, 1.0);\n"
    "    vec3  L   = Lr / max(length(Lr), 1e-5);\n"
    "    vec3  Hh  = L + V;\n"
    "    vec3  H   = Hh / max(length(Hh), 1e-5);\n"
    "    float NoL = max(dot(n, L), 0.0);\n"
    "    float NoH = max(dot(n, H), 0.0);\n"
    "    float NoV = max(dot(n, V), 1e-4);\n"
    "    float VoH = max(dot(V, H), 0.0);\n"
    "    float a   = max(rough * rough, 1e-3);\n"
    "    float aw  = min(a + r / (2.0 * d), 1.0);\n"
    "    float a2  = aw * aw;\n"
    "    float dd  = NoH * NoH * (a2 - 1.0) + 1.0;\n"
    "    float D   = a2 / max(3.14159265 * dd * dd, 1e-7) * (a / aw) * (a / aw);\n"
    "    float gv  = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);\n"
    "    float gl  = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);\n"
    "    float Vis = 0.5 / max(gv + gl, 1e-6);\n"
    "    float F   = f0 + (1.0 - f0) * pow(clamp(1.0 - VoH, 0.0, 1.0), 5.0);\n"
    "    return F * D * Vis * NoL;\n"
    "}\n"
    /* THE BLAST'S SHADOW: 1 where the way to the blast is clear, 0 where something stands
       in it. From a little way off the surface toward the blast, stopping uGlintNear short
       of it, through the depth buffer. A step that lands e behind the surface the camera
       sees there, with that thing taken as T deep (uGlintThick for a hull, a soldier or
       wreckage, uGlintWall for the rest), is inside it, and blocks the cone to the
       fireball by min(e, T - e) against the cone's half width w at that step: a step at
       either face blocks nothing, one a cone's width inside blocks it all, and a blocker
       thinner than the cone is wide never blocks it all. The class is read at the texel's
       centre, as the contact march reads it: the target is linearly filtered and a blend
       between two classes would pass through a third. The taps are inside a branch that
       is not uniform across a quad, which is legal here for the reason the headlights'
       march gives: the depth and normal targets have no mipmaps, so level zero is read
       whatever the implicit derivative says. */
    "float glint_blast_vis(vec3 P, vec3 n, vec3 L, float d, float r, float jit) {\n"
    "    vec3  sp    = P + n * 0.04 + L * 0.08;\n"
    "    float reach = d - uGlintNear - 0.08;\n"
    "    if (reach <= 0.0) return 1.0;\n"
    "    float occ = 0.0;\n"
    "    for (int s = 0; s < 16; s++) {\n"
    "        if (s >= uGlintSteps) break;\n"
    "        float t  = (float(s) + jit) / float(uGlintSteps);\n"
    "        vec3  wp = sp + L * (t * reach);\n"
    "        vec4  cp = uVP * vec4(wp, 1.0);\n"
    "        if (cp.w <= 0.0) continue;\n"
    "        vec2  su = (cp.xy / cp.w) * 0.5 + 0.5;\n"
    "        if (su.x < 0.0 || su.x > 1.0 || su.y < 0.0 || su.y > 1.0) continue;\n"
    "        vec3  sw = fx_world(su, min(texture2D(uDepth, su).r, 0.999989));\n"
    "        float e  = length(wp - uCamPos) - length(sw - uCamPos);\n"
    "        if (e <= 0.0005 || e >= max(uGlintWall, uGlintThick)) continue;\n"
    "        float T = uGlintWall;\n"
    "        if (uGNormOn == 1) {\n"
    "            float gc = texture2D(uGNorm, (floor(su * uGNormSize) + 0.5) / uGNormSize).a;\n"
    "            if ((gc > 0.08 && gc < 0.10) || (gc > 0.20 && gc < 0.24) || (gc > 0.26 && gc < 0.36))\n"
    "                T = uGlintThick;\n"
    "        }\n"
    "        if (e >= T) continue;\n"
    "        float w = max(r * (0.08 + t * reach) / d, 0.02);\n"
    "        occ = max(occ, clamp(min(e, T - e) / w, 0.0, 1.0));\n"
    "        if (occ >= 1.0) break;\n"
    "    }\n"
    "    return 1.0 - occ;\n"
    "}\n";

/* The light pass's uniforms for this block, set beside the point lights' own. nl is the
   number of point lights the pass was handed this frame, linLive whether the pass works
   in linear light this frame. */
float g_glintPos[FX_MAX_LIGHTS * 4];
void glint_light_uniforms(GLuint prog, int nl, int linLive)
{
    const int on = (g_fx.light_spec && nl > 0) ? 1 : 0;
    fx_set1i(prog, "uGlintOn", on);
    if (!on) return;
    fx_set1f(prog, "uGlintSpec", g_fx.light_spec_strength * GLINT_GAIN
                                 * (linLive ? GLINT_LIN_GAIN : 1.0f));
    fx_set1f(prog, "uGlintPaint", g_fx.light_spec_paint);
    /* The casters: the first explosions in the list, which is ranked brightest first. */
    int want = (int)(g_fx.blast_shadows + 0.5f);
    if (want < 0) want = 0;
    if (want > 4) want = 4;
    float* const gp = g_glintPos;
    int nc = 0;
    for (int i = 0; i < nl; i++) {
        const FxLight& L = g_fxLight[i];
        const int casts = L.blast && nc < want && g_fx.blast_shadow_strength > 0.0f;
        nc += casts;
        /* the flame's radius, kept off zero for a caster so its sign survives */
        float fr = L.flame > 0.0f ? L.flame : 0.0f;
        if (casts && fr < 0.01f) fr = 0.01f;
        gp[i*4+0] = L.x; gp[i*4+1] = L.y + L.lift; gp[i*4+2] = L.z;
        gp[i*4+3] = casts ? -fr : fr;
    }
    fx_set4fv(prog, "uGlintPos", nl, gp);
    fx_set1f(prog, "uGlintShadow", g_fx.blast_shadow_strength);
    /* TWELVE STEPS by default over a blast's reach (the light radius, about three cells)
       is a step a quarter of a cell long, finer than a hull. The march stops a cell short
       of the fireball's heart by default, which sits three quarters of a cell over the
       blast (FxLight.lift): the wreck or the wall a shell lands on is inside the fireball
       and does not shadow it, while a tank or a building a cell away does. Measured on a
       destroyed Medium Tank: stopping half a cell short, the wreck's own pieces put the
       ground round it almost wholly in shadow; a cell short, the tank beside it throws a
       clear shadow and the pieces short ones. A building is taken as half a cell deep
       behind its visible face by default, deeper than a headlight's 0.35 allows for, so a
       step inside it still finds it; a hull or a piece of wreck as a fifth of a cell,
       about a tank's height. The march is offset per pixel by up to a whole step, turning
       the banding of a dozen fixed steps into a fine grain. */
    int steps = (int)(g_fx.blast_shadow_steps + 0.5f);
    if (steps < 1) steps = 1;
    if (steps > 16) steps = 16;
    fx_set1i(prog, "uGlintSteps", steps);
    fx_set1f(prog, "uGlintNear", g_fx.blast_shadow_near);
    fx_set1f(prog, "uGlintThick", g_fx.blast_shadow_thick);
    fx_set1f(prog, "uGlintWall", g_fx.blast_shadow_wall);
}

/* ---------- screen_reflections_glsl.h ---------- */

const char* CNC3D_SCREEN_REFLECTIONS_GLSL=R"(
uniform sampler2D uSSRScene,uSSRDepth;
uniform mat4 uSSRVP,uSSRInvVP;
uniform vec3 uSSREye,uSSRForward;
uniform vec2 uSSRSize;
uniform int uSSROn,uSSRLinear;
#ifdef GL_ARB_shader_texture_lod
#define SSR_SAMPLE(s,p,l) texture2DLod(s,p,l)
#else
#define SSR_SAMPLE(s,p,l) texture2D(s,p,l)
#endif
vec3 ssr_world(vec2 uv,float z){vec4 p=uSSRInvVP*vec4(uv*2.-1.,z*2.-1.,1.);return p.xyz/p.w;}
vec3 ssr_decode(vec3 c){return uSSRLinear==1?c:mix(c/12.92,pow((max(c,vec3(0))+.055)/1.055,vec3(2.4)),vec3(greaterThan(c,vec3(.04045))));}
// Trace an actual reflected ray against the visible scene, with finite thickness.
vec4 ssr_ray(vec3 P,vec3 N,vec3 R,float rough){
 const float reach=9.;
 vec3 start=P+N*.018+R*.025,end=start+R*reach;
 vec4 a=uSSRVP*vec4(start,1),b=uSSRVP*vec4(end,1);
 if(a.w<=.001)return vec4(0);
 // Clip a camera-facing ray before the near plane rather than projecting behind it.
 if(b.w<=.01){float t=(a.w-.01)/max(a.w-b.w,.0001);end=mix(start,end,t);b=uSSRVP*vec4(end,1);}
 vec2 auv=a.xy/a.w*.5+.5,buv=b.xy/b.w*.5+.5;
 float pixels=length((buv-auv)*uSSRSize);if(pixels<2.)return vec4(0);
 float stepT=max(1.5/pixels,1./72.),previous=0.,previousGap=-1e20;
 for(int i=1;i<=72;i++){
  float t=float(i)*stepT;if(t>1.)break;vec2 uv=mix(auv,buv,t);
  if(any(lessThanEqual(uv,vec2(.001)))||any(greaterThanEqual(uv,vec2(.999))))break;
  float z=texture2D(uSSRDepth,uv).r;if(z>=.999999){previous=t;previousGap=-1e20;continue;}
  vec3 ray=mix(start/a.w,end/b.w,t)/mix(1./a.w,1./b.w,t),surface=ssr_world(uv,z);
  float gap=dot(ray-surface,uSSRForward),thickness=.045+.012*length(ray-start);
  // Test the swept ray interval, not just isolated samples: a thin surface can
  // lie between steps. Refine the crossing, then validate its finite thickness.
  if(gap>=0.&&(gap<thickness||previousGap<=0.)&&length(surface-P)>.045){
   float lo=previous,hi=t;
   for(int j=0;j<5;j++){float m=(lo+hi)*.5;vec2 st=mix(auv,buv,m);float sd=texture2D(uSSRDepth,st).r;vec3 rp=mix(start/a.w,end/b.w,m)/mix(1./a.w,1./b.w,m);float g=dot(rp-ssr_world(st,sd),uSSRForward);if(g>0.&&sd<.999999)hi=m;else lo=m;}
   uv=mix(auv,buv,hi);surface=ssr_world(uv,texture2D(uSSRDepth,uv).r);
   vec3 refined=mix(start/a.w,end/b.w,hi)/mix(1./a.w,1./b.w,hi);
   if(abs(dot(refined-surface,uSSRForward))>thickness||length(surface-P)<=.045){previous=t;previousGap=gap;continue;}
   vec2 border=min(uv,1.-uv);float confidence=smoothstep(.005,.065,min(border.x,border.y))*(1.-smoothstep(6.,9.,length(surface-P)));
   // Roughness grows the source footprint with travel. The mip chain is generated
   // from the current scene, so moving/flashing lights cannot leave stale trails.
   float footprint=1.+rough*rough*length((uv-auv)*uSSRSize)*.38;
   vec3 radiance=ssr_decode(SSR_SAMPLE(uSSRScene,uv,clamp(log2(footprint),0.,7.)).rgb);
   return vec4(radiance,confidence);
  }
  previous=t;previousGap=gap;
 }
 return vec4(0);
}
vec4 ssr_radiance(vec3 P,vec3 N,vec3 V,float rough){
 if(uSSROn==0||rough>=.92)return vec4(0);
 vec3 R=reflect(-V,N);vec4 hit=ssr_ray(P,N,R,rough);
 // A rough specular lobe samples a cone, not a perfectly sharp mirror with dimmed RGB.
 if(rough>.22){vec3 T=normalize(abs(R.y)<.98?cross(R,vec3(0,1,0)):cross(R,vec3(1,0,0)));vec3 B=cross(R,T);float cone=rough*rough*.22;
  vec4 a=ssr_ray(P,N,normalize(R+T*cone+B*cone*.5),rough),b=ssr_ray(P,N,normalize(R-T*cone-B*cone*.5),rough);
  float w=hit.a*2.+a.a+b.a;hit=vec4((hit.rgb*hit.a*2.+a.rgb*a.a+b.rgb*b.a)/max(w,.00001),w*.25);
 }
 hit.a*=1.-smoothstep(.70,.92,rough);return hit;
}
)";

/* ---------- screen_reflections_post.h ---------- */

CncDrawBuffers g_ssrDrawBuffers=0;
CncGenerateMipmap g_ssrMipmap=0;
FxRT g_ssrMaterial,g_ssrSky,g_ssrNormal,g_ssrResult;
GLuint g_ssrProgram=0,g_ssrPickProgram=0;
bool g_ssrPickTried=false;
/* WHICH PIXELS NEED RAYS, settled in a pass of its own.
 *
 * With a base in view a sixth of the picture is buildings and vehicles, and nearly all of it
 * mirrors nothing: the reflection to put in and the sky to take out are both multiplied by
 * zero. Those pixels used to send their rays all the same, 9.6 ms of a 36 ms frame on a Steam
 * Deck. Leaving early in the shader only halves that: a graphics chip hands pixels back in
 * order, so the few that do need rays, dotted all over the screen, hold up the rest.
 * So this copies the picture and writes a depth of 1 where rays are wanted and 0 elsewhere,
 * and the rays are drawn at a half with the depth test on, which stops every other pixel
 * before its shader starts. */
static const char* SSR_PICK_FS=R"(#version 120
varying vec2 uv;uniform sampler2D uSSRScene,uSSRDepth,uSSRMaterial,uSSRSky,uSSRNormal;
void main(){vec4 sky=texture2D(uSSRSky,uv);gl_FragColor=texture2D(uSSRScene,uv);
 bool rays=sky.a>0.&&texture2D(uSSRMaterial,uv).a<.92&&texture2D(uSSRDepth,uv).r<.999999&&(texture2D(uSSRNormal,uv).a>0.||max(sky.r,max(sky.g,sky.b))>0.);
 gl_FragDepth=rays?1.:0.;
})";
/* fx_fullscreen_quad with the depth buffer in use: written whole, or tested at a half. */
static void fx_ssr_quad(bool pick){
 glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
 glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);glDepthMask(pick?GL_TRUE:GL_FALSE);glDepthFunc(pick?GL_ALWAYS:GL_LESS);
 glColor4f(1.f,1.f,1.f,1.f);glBegin(GL_QUADS);
 glTexCoord2f(0.f,0.f);glVertex3f(-1.f,-1.f,0.f);glTexCoord2f(1.f,0.f);glVertex3f(1.f,-1.f,0.f);glTexCoord2f(1.f,1.f);glVertex3f(1.f,1.f,0.f);glTexCoord2f(0.f,1.f);glVertex3f(-1.f,1.f,0.f);glEnd();
 glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);glPopMatrix();
 glDisable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LEQUAL);   /* as fx_fullscreen_quad and fx_shadow_stage leave them */
}
int g_ssrCaps=0,g_ssrLive=0;

bool fx_ssr_attach(FxRT*target){
 g_ssrLive=0;
 if(!g_fx.pbr_on||!fx_unified_lighting()||getenv("CNC3D_SSR_OFF"))return false;
 if(!g_ssrCaps){
  g_ssrDrawBuffers=(CncDrawBuffers)SDL_GL_GetProcAddress("glDrawBuffers");if(!g_ssrDrawBuffers)g_ssrDrawBuffers=(CncDrawBuffers)SDL_GL_GetProcAddress("glDrawBuffersARB");
  g_ssrMipmap=(CncGenerateMipmap)SDL_GL_GetProcAddress("glGenerateMipmap");if(!g_ssrMipmap)g_ssrMipmap=(CncGenerateMipmap)SDL_GL_GetProcAddress("glGenerateMipmapEXT");
  GLint count=0;glGetIntegerv(0x8824,&count);g_ssrCaps=g_ssrDrawBuffers&&g_ssrMipmap&&count>=4?1:-1;
  printf("FX|ssr|capability=%d|draw-buffers=%d\n",g_ssrCaps,count);
 }
 if(g_ssrCaps<0)return false;
 FxRT* maps[]={&g_ssrMaterial,&g_ssrSky,&g_ssrNormal};
 for(int i=0;i<3;i++)if(!fx_rt_init(maps[i],target->w,target->h,FX_RT_COLOUR|FX_RT_FLOAT,GL_NEAREST)||!maps[i]->hdr){fx_rt_bind(target);return false;}
 fx_rt_bind(target);
 for(int i=0;i<3;i++)fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+i+1,GL_TEXTURE_2D,maps[i]->tex,0);
 GLenum bufs[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT0+1,GL_COLOR_ATTACHMENT0+2,GL_COLOR_ATTACHMENT0+3};g_ssrDrawBuffers(4,bufs);
 if(fx_glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){GLenum one=GL_COLOR_ATTACHMENT0;g_ssrDrawBuffers(1,&one);for(int i=1;i<4;i++)fx_glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0+i,GL_TEXTURE_2D,0,0);return false;}
 g_ssrLive=1;return true;
}

const FxRT* fx_ssr_apply(const FxRT*source,GLuint depth,const float*vp,const float*inv,const float*eye,int linear){
 if(!g_ssrLive||source!=&g_fxLit||!g_fx.pbr_on||!fx_unified_lighting()||getenv("CNC3D_SSR_OFF"))return source;
 if(!g_ssrProgram){
  const char*head="#version 120\n#extension GL_ARB_shader_texture_lod : enable\nvarying vec2 uv;uniform sampler2D uSSRMaterial,uSSRSky,uSSRNormal;uniform vec3 uSSRTint;\n";
  const char*body=R"(
vec3 encode(vec3 c){return uSSRLinear==1?c:mix(c*12.92,1.055*pow(max(c,vec3(0)),vec3(1./2.4))-.055,vec3(greaterThan(c,vec3(.0031308))));}
void main(){vec4 scene=texture2D(uSSRScene,uv),m=texture2D(uSSRMaterial,uv),sky=texture2D(uSSRSky,uv);gl_FragColor=scene;
 if(sky.a<=0.||m.a>=.92)return;float d=texture2D(uSSRDepth,uv).r;if(d>=.999999)return;
 vec4 normalWeight=texture2D(uSSRNormal,uv);vec3 P=ssr_world(uv,d),N=normalize(normalWeight.xyz*2.-1.),V=normalize(uSSREye-P);
 vec4 hit=ssr_radiance(P,N,V,m.a);if(hit.a<=0.)return;
 float nv=max(dot(N,V),.0001);vec4 r=m.a*vec4(-1.,-.0275,-.572,.022)+vec4(1.,.0425,1.04,-.04);float a=min(r.x*r.x,exp2(-9.28*nv))*r.x+r.y;vec2 brdf=vec2(-1.04,1.04)*a+r.zw;
 vec3 replacement=hit.rgb*(m.rgb*brdf.x+brdf.y)*sky.a*normalWeight.a*uSSRTint;
 gl_FragColor=vec4(encode(max(vec3(0),ssr_decode(scene.rgb)+(replacement-sky.rgb)*hit.a)),scene.a);
})";
  size_t n=strlen(head)+strlen(CNC3D_SCREEN_REFLECTIONS_GLSL)+strlen(body)+1;char*s=(char*)malloc(n);if(!s)return source;strcpy(s,head);strcat(s,CNC3D_SCREEN_REFLECTIONS_GLSL);strcat(s,body);g_ssrProgram=fx_program(s,"material-screen-reflections");free(s);if(!g_ssrProgram)return source;fprintf(stderr,"FX|ssr|ready|current-frame roughness-filtered material reflections\n");
 }
 if(!g_ssrPickProgram&&!g_ssrPickTried){g_ssrPickTried=true;g_ssrPickProgram=fx_program(SSR_PICK_FS,"reflection-pick");}
 if(!fx_rt_init(&g_ssrResult,source->w,source->h,FX_RT_COLOUR|FX_RT_DEPTH|(source->hdr?FX_RT_FLOAT:0),GL_LINEAR))return source;
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,source->tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);g_ssrMipmap(GL_TEXTURE_2D);
 fx_glUseProgram(g_ssrProgram);fx_set1i(g_ssrProgram,"uSSROn",1);fx_set1i(g_ssrProgram,"uSSRLinear",linear);float overcast=rain_overcast();fx_set3f(g_ssrProgram,"uSSRTint",1.f-.20f*overcast,1.f-.18f*overcast,1.f-.14f*overcast);fx_set2f(g_ssrProgram,"uSSRSize",source->w,source->h);
 fx_setmat(g_ssrProgram,"uSSRVP",vp);fx_setmat(g_ssrProgram,"uSSRInvVP",inv);fx_set3f(g_ssrProgram,"uSSREye",eye[0],eye[1],eye[2]);
 float a[3],b[3],n=0;for(int i=0;i<3;i++){a[i]=(inv[12+i]-inv[8+i])/(inv[15]-inv[11]);b[i]=(inv[12+i]+inv[8+i])/(inv[15]+inv[11]);n+=(b[i]-a[i])*(b[i]-a[i]);}n=sqrtf(n);fx_set3f(g_ssrProgram,"uSSRForward",(b[0]-a[0])/n,(b[1]-a[1])/n,(b[2]-a[2])/n);
 const char*names[]={"uSSRScene","uSSRDepth","uSSRMaterial","uSSRSky","uSSRNormal"};GLuint tex[]={source->tex,depth,g_ssrMaterial.tex,g_ssrSky.tex,g_ssrNormal.tex};
 for(int i=0;i<5;i++){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,tex[i]);fx_set1i(g_ssrProgram,names[i],i);}glActiveTexture(GL_TEXTURE0);
 fx_rt_bind(&g_ssrResult);
 if(g_ssrPickProgram){
  fx_glUseProgram(g_ssrPickProgram);for(int i=0;i<5;i++)fx_set1i(g_ssrPickProgram,names[i],i);fx_ssr_quad(true);
  fx_glUseProgram(g_ssrProgram);fx_ssr_quad(false);
 }else fx_fullscreen_quad();   /* every pixel through the ray shader, as it was */
 fx_glUseProgram(0);
 glBindTexture(GL_TEXTURE_2D,source->tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
 for(int i=4;i>=0;i--){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,0);}return &g_ssrResult;
}

/* ---------- atmosphere_glsl.h ---------- */

const char* ATMOSPHERE_FS_HEADER =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uDepth, uVisibility;\n"
    "uniform vec2 uMapSize, uWind, uDrift;\n"
    "uniform float uDensity, uHeight, uScale, uScatter, uFalloff;\n"
    "uniform vec3 uAirColour;\n"
    "uniform int uNLights;\n"
    "uniform vec4 uLightPos[24], uLightCol[24];\n"
    /* The current field light is independent of the transient 24-light budget. */
    "uniform sampler2D uTibField;\n"
    "uniform float uTibInv, uTibLight, uTibLightH, uTibPulse, uTibTime;\n"
    "uniform vec3 uTibCol; uniform vec2 uTibH;\n";

/* ---- LIGHT SHAFTS ----------------------------------------------------------------
   Compiled in only for the shafts programs (atmosphere_mod.h), which put this block
   between FX_COMMON and the bodies below; without it the bodies preprocess to exactly
   the programs they were, so the master dial off draws the same pixels.

   THE PICTURE ALREADY SHOWS SUNLIT AIR. The ground's colours, the grade and the
   weather were all tuned with the air between camera and ground taken as lit, so in
   the open this feature changes nothing at all. What it adds is the other case: air
   the sun does not reach. At every march step shaftShade() asks whether the sun gets
   there, through the same sun shadow map, terrain shadow map and cloud deck the light
   pass reads for surfaces, and the sun's share of that step's light goes away, so a
   shadow cast on the ground continues up through the air to whatever cast it.

   Two media take it. The weather (mist, dust) keeps its own light and loses the sun's
   share of it in shadow. A thin lower haze, which has no light of its own to draw,
   only absorbs there: its sunlit glow is taken to match what lies behind it, so where
   it is lit it leaves the pixel alone, and where it is shadowed the glow is gone and
   only its extinction is left. That darkens by a fraction, which keeps hue and
   saturation and never pulls the view toward a grey; the haze cannot lift a shadow or
   flatten the contrast of lit ground.

   One nearest tap per step, not the surface's twelve-tap disc: the march's own jitter
   and the wider resolve below already average far more positions than a disc would,
   and air has no texel it stands in, so no normal offset either.

   Under linear light (uLinOn) the composite below encodes the scene, lays the air over
   it as tuned and decodes the result, so the haze's extinction and the weather's
   shadowed glow act on display values exactly as in the gamma chain and the same
   densities give the same depth of shadow. The volume is a float target then
   (fx_hdr_want), so a faint haze's transmittance is no longer rounded to 1/255. */
const char* ATMOSPHERE_SHAFTS_FS =
    "#define AIR_SHAFTS 1\n"
    "uniform sampler2D uShaftShadow, uShaftTerrainShadow, uShaftCloud;\n"
    "uniform mat4 uShaftSunVP;\n"
    "uniform vec3 uShaftSunDir;\n"
    "uniform int uShaftShadowOn, uShaftTerrainOn, uShaftCloudOn;\n"
    "uniform float uShaftBias, uShaftTerrainStrength, uShaftStrength, uShaftG, uShaftPhase0;\n"
    "uniform float uShaftCStrength, uShaftCEdge, uShaftCWidth, uShaftCInvScale, uShaftCDrift, uShaftCHeight;\n"
    "uniform vec2 uShaftCDir;\n"
    "uniform float uShaftHaze, uShaftHazeHeight;\n"
    /* How much of the sun reaches a point in the air: 1 in the open, 0 behind a caster
       or a hill, and less under a cloud. Outside the shadow map's box the air is lit,
       the same answer the light pass gives a surface there. */
    "float shaftSun(vec3 p) {\n"
    "    float lit = 1.0;\n"
    "    if (uShaftShadowOn == 1) {\n"
    "        vec4 sc = uShaftSunVP * vec4(p, 1.0);\n"
    "        vec3 s = (sc.xyz / sc.w) * 0.5 + 0.5;\n"
    "        if (s.x > 0.001 && s.x < 0.999 && s.y > 0.001 && s.y < 0.999 && s.z < 1.0) {\n"
    "            float blocked = (s.z - uShaftBias > texture2D(uShaftShadow, s.xy).r) ? 1.0 : 0.0;\n"
    "            if (uShaftTerrainOn == 1)\n"
    "                blocked = max(blocked, (s.z - uShaftBias > texture2D(uShaftTerrainShadow, s.xy).r)\n"
    "                                       ? uShaftTerrainStrength : 0.0);\n"
    "            lit = 1.0 - blocked;\n"
    "        }\n"
    "    }\n"
    /* The cloud deck, found the way the light pass finds it: walk back along the sun
       to the deck's height and read the mask there. This read sits in a loop after
       per-pixel early returns, where an implicit derivative is undefined, so the CPU
       side switches the mask to its base level for this pass and no mip is chosen. */
    "    if (uShaftCloudOn == 1) {\n"
    "        float dy = max(-uShaftSunDir.y, 0.25);\n"
    "        float t = max(uShaftCHeight - p.y, 0.0) / dy;\n"
    "        vec2 g = p.xz - uShaftSunDir.xz * t;\n"
    "        vec2 q = vec2(dot(g, uShaftCDir), dot(g, vec2(-uShaftCDir.y, uShaftCDir.x))) * uShaftCInvScale;\n"
    "        q.x -= uShaftCDrift;\n"
    "        float m = texture2D(uShaftCloud, q).r;\n"
    "        lit *= 1.0 - uShaftCStrength * smoothstep(uShaftCEdge - uShaftCWidth, uShaftCEdge + uShaftCWidth, m);\n"
    "    }\n"
    "    return lit;\n"
    "}\n"
    /* A Henyey-Greenstein lobe along this pixel's ray, over the lobe's mean across the
       view (uShaftPhase0, found on the CPU). It scales only how deep the air's shadows
       go, never lit air: the camera's yaw does not turn in play, so a lobe on all of
       the air's light would be one fixed left-to-right ramp over every screen.
       uShaftSunDir is the way the light travels, -rd the way it leaves toward the eye. */
    "float shaftPhase(vec3 rd) {\n"
    "    float k = 1.0 + uShaftG*uShaftG - 2.0*uShaftG*dot(uShaftSunDir, -rd);\n"
    "    return clamp(pow(uShaftPhase0 / max(k, 1e-4), 1.5), 0.0, 4.0);\n"
    "}\n"
    /* The share of the sun's light missing at p: 0 in the open, up to 1 in full shadow. */
    "float shaftShade(vec3 p, float phase) {\n"
    "    return min(uShaftStrength * (1.0 - shaftSun(p)) * phase, 1.0);\n"
    "}\n"
    /* Interleaved gradient noise: a fixed function of the pixel whose neighbours fill
       the interval evenly, so the 4x4 resolve averages the march's start offsets into
       a smooth result where per-pixel white noise left grain, and twelve fixed starts
       left bands. No time in it, so a still frame is the same frame twice. */
    "float shaftJitter() {\n"
    "    return fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));\n"
    "}\n";

const char* ATMOSPHERE_FS_BODY =
    /* A fixed hash of lattice corners, interpolated in all three axes. Reducing
       coordinates before hashing makes the lattice tile exactly at 64, including
       its negative side. The two octave drifts are folded separately on the CPU. */
    "float airHash(vec3 p) {\n"
    "    p = mod(p, 64.0);\n"
    "    p = fract(p * vec3(0.1031, 0.1030, 0.0973));\n"
    "    p += dot(p, p.yxz + 33.33);\n"
    "    return fract((p.x + p.y) * p.z);\n"
    "}\n"
    "float airNoise(vec3 p) {\n"
    "    vec3 i = floor(p), f = fract(p); f = f*f*(3.0-2.0*f);\n"
    "    float a = mix(airHash(i), airHash(i+vec3(1,0,0)), f.x);\n"
    "    float b = mix(airHash(i+vec3(0,1,0)), airHash(i+vec3(1,1,0)), f.x);\n"
    "    float c = mix(airHash(i+vec3(0,0,1)), airHash(i+vec3(1,0,1)), f.x);\n"
    "    float d = mix(airHash(i+vec3(0,1,1)), airHash(i+vec3(1,1,1)), f.x);\n"
    "    return mix(mix(a,b,f.y), mix(c,d,f.y), f.z);\n"
    "}\n"
    "void main() {\n"
    "    float depth = texture2D(uDepth, uv).r;\n"
    "    vec3 P = fx_world(uv, min(depth, 0.999989));\n"
    "    float visible = texture2D(uVisibility, (P.xz+0.5)/(uMapSize+1.0)).r;\n"
    "    gl_FragColor = vec4(0,0,0,1);\n"
    "    if (depth >= 0.99999 || visible < 0.001) return;\n"
    /* Rays start at each pixel's near plane, so orthographic and perspective views
       both march their actual view ray rather than fanning out from one eye point. */
    "    vec3 start = fx_world(uv, 0.0);\n"
    "    vec3 delta = P - start; float len = length(delta);\n"
    "    vec3 rd = delta / max(len, 1e-5);\n"
    "#ifdef AIR_SHAFTS\n"
    /* LIGHT SHAFTS: the haze lives inside the weather's slab when there is weather,
       so the weather is marched over the same span in the same twelve steps as
       without shafts, and over its own span when there is none. */
    "    float top = 4.0 * (uDensity > 0.0 ? uHeight : uShaftHazeHeight), bottom = -0.5;\n"
    "#else\n"
    "    float top = 4.0 * uHeight, bottom = -0.5;\n"
    "#endif\n"
    "    float enter = 0.0, leave = len;\n"
    "    if (abs(rd.y) < 1e-5) {\n"
    "        if (start.y < bottom || start.y > top) return;\n"
    "    } else {\n"
    "        float a = (bottom - start.y)/rd.y, b = (top - start.y)/rd.y;\n"
    "        enter = max(0.0, min(a,b)); leave = min(len, max(a,b));\n"
    "    }\n"
    "    if (leave <= enter) return;\n"
    "    float dt = (leave - enter)/12.0;\n"
    "#ifdef AIR_SHAFTS\n"
    "    float jitter = shaftJitter();\n"
    "    float shaftPh = shaftPhase(rd);\n"
    "#else\n"
    "    float jitter = airHash(vec3(floor(gl_FragCoord.xy), 19.0));\n"
    "#endif\n"
    "    vec2 crosswind = vec2(-uWind.y, uWind.x);\n"
    "    float trans = 1.0; vec3 scatter = vec3(0);\n"
    "    for (int step = 0; step < 12; step++) {\n"
    "        vec3 sp = start + rd * (enter + (float(step) + jitter)*dt);\n"
    "#ifdef AIR_SHAFTS\n"
    /* The weather's density, only where there is weather; its light loses the sun's
       share where the sun is not. The haze takes no part in the light below (local
       lights and Tiberium scatter in the weather alone, by the weather's own dial): it
       only absorbs, and only the shaded share of it, in hazeKeep. */
    "        float density = 0.0;\n"
    "        if (uDensity > 0.0) {\n"
    "            vec3 q = vec3(dot(sp.xz,uWind), sp.y*2.0, dot(sp.xz,crosswind))/uScale;\n"
    "            float broad = airNoise(q - vec3(uDrift.x,0,0));\n"
    "            float fine = airNoise(q*2.7 - vec3(uDrift.y,0,0) + vec3(17,9,23));\n"
    "            float wisp = smoothstep(0.25,0.8,broad*0.7+fine*0.3);\n"
    "            density = uDensity * wisp * exp(-max(sp.y,0.0)/uHeight);\n"
    "        }\n"
    "        float opacity = 1.0 - exp(-density*dt);\n"
    "        float shade = shaftShade(sp, shaftPh);\n"
    "        float hazeKeep = exp(-uShaftHaze * exp(-max(sp.y,0.0)/uShaftHazeHeight) * shade * dt);\n"
    "        vec3 light = uAirColour * (1.0 - shade);\n"
    "#else\n"
    "        vec3 q = vec3(dot(sp.xz,uWind), sp.y*2.0, dot(sp.xz,crosswind))/uScale;\n"
    "        float broad = airNoise(q - vec3(uDrift.x,0,0));\n"
    "        float fine = airNoise(q*2.7 - vec3(uDrift.y,0,0) + vec3(17,9,23));\n"
    "        float wisp = smoothstep(0.25,0.8,broad*0.7+fine*0.3);\n"
    "        float density = uDensity * wisp * exp(-max(sp.y,0.0)/uHeight);\n"
    "        float opacity = 1.0 - exp(-density*dt);\n"
    "        vec3 light = uAirColour;\n"
    "#endif\n"
    "        for (int i = 0; i < 24; i++) {\n"
    "            if (i >= uNLights) break;\n"
    "            vec3 L = uLightPos[i].xyz - sp;\n"
    "            float radius = max(uLightPos[i].w,1e-4);\n"
    "            float dist2 = dot(L,L);\n"
    "            if (dist2 < radius*radius) {\n"
    "                float att = pow(max(0.0,1.0-sqrt(dist2)/radius), uFalloff);\n"
    "                light += uLightCol[i].rgb * uLightCol[i].w * att * uScatter;\n"
    "            }\n"
    "        }\n"
    "        if (uTibLight > 0.0 && uScatter > 0.0) {\n"
    "            vec4 field = texture2D(uTibField, sp.xz*uTibInv);\n"
    "            float above = max(sp.y-(uTibH.x+field.b*uTibH.y),0.0);\n"
    "            float phase = dot(sp.xz,vec2(0.17,0.23));\n"
    "            float pulse = 1.0-uTibPulse*0.3+uTibPulse*0.3*sin(6.2831853*(0.21*uTibTime+phase));\n"
    "            light += uTibCol*field.r*exp(-above/uTibLightH)*pulse*uTibLight*uScatter;\n"
    "        }\n"
    "        scatter += trans * opacity * light;\n"
    "#ifdef AIR_SHAFTS\n"
    "        trans *= (1.0-opacity) * hazeKeep;\n"
    "#else\n"
    "        trans *= 1.0-opacity;\n"
    "#endif\n"
    "    }\n"
    "    gl_FragColor = vec4(scatter, trans);\n"
    "}\n";

const char* ATMOSPHERE_COMPOSITE_HEADER =
    "#version 120\n"
    "varying vec2 uv;\n"
    "uniform sampler2D uScene, uVolume, uDepth, uVisibility;\n"
    "uniform vec2 uVolumeSize, uMapSize;\n"
    /* LINEAR LIGHT (fx_post.h, fx_lin_over): with uLinOn 1 the scene is linear radiance
       in a float target. The air was tuned as a layer over gamma encoded colour, and the
       same layer over linear values reads several times thicker on dark ground, so the
       scene is encoded for the composite and the result decoded again. */
    "uniform int uLinOn;\n";

const char* ATMOSPHERE_COMPOSITE_BODY =
    "void main() {\n"
    "    vec3 scene = texture2D(uScene,uv).rgb;\n"
    "    if (uLinOn == 1) scene = pow(max(scene, vec3(0.0)), vec3(1.0 / 2.2));\n"
    "    float d = texture2D(uDepth,uv).r;\n"
    "    vec3 P = fx_world(uv,min(d,0.999989));\n"
    "    float visibility = texture2D(uVisibility,(P.xz+0.5)/(uMapSize+1.0)).r;\n"
    /* Fetch exact half-resolution texel centres, never a filtered volume across a
       silhouette. Weight by view depth and bilinear footprint, with closest-depth
       fallback where all four neighbours belong to a different surface. */
    "    vec2 pixel = uv*uVolumeSize-0.5, base = floor(pixel), f = fract(pixel);\n"
    "    float target = length(P-fx_world(uv,0.0));\n"
    "    vec4 air = vec4(0), best = vec4(0,0,0,1);\n"
    "    float sum = 0.0, closest = 1e20;\n"
    "#ifdef AIR_SHAFTS\n"
    /* LIGHT SHAFTS: sixteen texels under a tent two texels wide rather than the four
       of a bilinear footprint, still weighted by depth. The march's start offsets are
       a pattern that only averages out over a neighbourhood; this is that average. */
    "    for (int y = -1; y < 3; y++) for (int x = -1; x < 3; x++) {\n"
    "        vec2 offset = vec2(float(x),float(y));\n"
    "        vec2 weights = max(vec2(0.0), 1.0-abs(offset-f)*0.5);\n"
    "#else\n"
    "    for (int y = 0; y < 2; y++) for (int x = 0; x < 2; x++) {\n"
    "        vec2 offset = vec2(float(x),float(y));\n"
    "#endif\n"
    "        vec2 tap = clamp((base+offset+0.5)/uVolumeSize,0.5/uVolumeSize,1.0-0.5/uVolumeSize);\n"
    "        float td = texture2D(uDepth,tap).r;\n"
    "        float dist = length(fx_world(tap,min(td,0.999989))-fx_world(tap,0.0));\n"
    "        float error = abs(dist-target);\n"
    "        vec4 v = texture2D(uVolume,tap);\n"
    "        if (error < closest) { closest = error; best = v; }\n"
    "#ifndef AIR_SHAFTS\n"
    "        vec2 weights = mix(1.0-f,f,offset);\n"
    "#endif\n"
    "        float w = weights.x*weights.y * exp(-error*8.0);\n"
    "        air += v*w; sum += w;\n"
    "    }\n"
    "    air = sum > 1e-5 ? air/sum : best;\n"
    "    if (d >= 0.99999) visibility = 0.0;\n"
    "    vec3 outc = mix(scene, scene*air.a+air.rgb,visibility);\n"
    "    if (uLinOn == 1) outc = pow(max(outc, vec3(0.0)), vec3(2.2));\n"
    "    gl_FragColor = vec4(outc,1.0);\n"
    "}\n";
