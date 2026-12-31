/* ====================================================================================
 *  grass_draw.h -- THE GRASS SHADER PAIR AND THE PER-FRAME DRAW PATH.
 *  ENHANCED / TIER 2 ONLY.  CLASSIC AND THE WIN98 BUILD NEVER REACH A LINE OF IT.
 *
 *  This file owns exactly three things:
 *    1. GRASS_VS and GRASS_FS, GLSL 1.20.
 *    2. grass_draw(), the world-pass draw, and the state it takes and gives back.
 *    3. The LOD cut-off and the per-tile cull.
 *
 *  It owns NOTHING else. The vertex buffer, the index buffer, the tile table, the
 *  position scale and the ground-colour field are built by grass_bake.h; the crush,
 *  cover and shroud field is built by grass_field.h. Both are consumed here by name
 *  and nothing from either is redeclared. Include order is
 *      grass_bake.h  ->  grass_field.h  ->  grass_draw.h
 *  and the two #error guards below enforce it, because the renderer's headers are one
 *  translation unit of file-static state: a second declaration would be a second
 *  object rather than a reference to the first.
 *
 *  ------------------------------------------------------------------------------
 *  THE SCREEN SCALE, WHICH IS WHY EVERYTHING HERE IS AS SMALL AS IT IS
 *
 *  At 1280x720 a cell is 47.06 px across at the far end of the zoom range and
 *  82.35 px at the near end. A 0.13-cell blade, foreshortened by the camera's own
 *  pitch (52.71 deg far, 44.69 deg near), is therefore 3.71 to 7.61 SCREEN PIXELS
 *  tall. A 0.045-cell card is 2.12 to 3.71 px wide face-on, and because the yaw is
 *  baked per blade its average on-screen width is 2/pi of that, 1.35 to 2.36 px.
 *
 *  Every decision below falls out of those four numbers:
 *    two triangles a blade, because nine would be one triangle per pixel of height;
 *    a soft ramp instead of an alpha test, because a hard cut on a 2 px column
 *      crawls as the camera pans and there is no multisample buffer in this context
 *      to resolve it (the GL attributes ask for double buffer, 24-bit depth and
 *      8/8/8 colour and nothing else), and that ramp is sized PER TILE out of these
 *      same pixels rather than as a fraction of the blade, because a ramp narrower
 *      than one sample is the hard cut it was meant to replace;
 *    and no per-blade lighting at all, because a 4 px feature has no light response
 *      worth computing.
 *
 *  ------------------------------------------------------------------------------
 *  THE KEYSTONE:  GRASS WRITES NO DEPTH, SO THE GROUND LIGHTS IT.
 *
 *  The blade is alpha blended with GL_DEPTH_TEST ON and glDepthMask(GL_FALSE), and
 *  no alpha test. Because it writes no depth, the pixel's depth still belongs to the
 *  terrain triangle behind it, so fx_draw_terrain_normals (game/cnc_eyes.cpp:19963)
 *  fills the ground-normal buffer at that pixel with the ground's own corner normal
 *  at alpha 1.0, and the light pass reads ground = 1.0 (game/fx_post.h:233) and
 *  applies the ground's one-sun lambert (game/fx_post.h:333-337) and the ground's own
 *  SSAO weight (game/fx_post.h:375) to the grass exactly as to the bare ground beside
 *  it. That is the whole lighting model.
 *
 *  TWO CONSEQUENCES, BOTH LOAD BEARING:
 *
 *  (a) THERE IS NO N DOT L ANYWHERE IN GRASS_FS. Adding one would multiply two suns
 *      together, which is the bug the tree pass had to be rescued from
 *      (game/cnc_eyes.cpp:8164-8166 records it).
 *
 *  (b) GRASS IS NOT DRAWN INTO fx_draw_terrain_normals. There is deliberately no
 *      grass_draw_normals() in this file. tree3d_draw_normals exists because a tree
 *      writes depth and would otherwise punch a hole in the buffer; grass cannot,
 *      because it never wins the depth write.
 *
 *  THE KEYSTONE INVERTS WHEREVER A BLADE OVERLAPS A SILHOUETTE, and it inverts TWO
 *  WAYS, because the ground-normal buffer has three states and not two
 *  (game/fx_post.h:251-253).
 *
 *    gn.a 0, NOTHING DREW HERE: the building, the unit, the sea, the void. The ground
 *      lambert (game/fx_post.h:352-355) is skipped and the SSAO weight is 1.0 against
 *      the 0.5 the blade beside it gets (game/fx_state.h:1115), which is a DARK halo
 *      one blade tall around every structure.
 *    gn.a 0.5, THE FOLIAGE STATE, which the trees stamp into the same buffer
 *      (game/cnc_eyes.cpp:8165). The lambert is skipped just the same, and the weight
 *      is ssao_foliage 0.35 (game/fx_state.h:1046), so this halo is a LIGHT one.
 *
 *  THE FIX IS GEOMETRIC AND IT IS IN TWO PLACES, NEITHER OF THEM THIS SHADER:
 *
 *    STATIC EDGES  water, cliffs, roads and the map rim. grass_bake.h measures the
 *      distance from each blade's root to the nearest blocked cell and bakes it into
 *      the vertex as `sd`. THIS FILE fades the blade out over uSkirt, the live blade
 *      height turned into ground cells by the camera's own tilt, h*cot(pitch), so the
 *      cleared band covers exactly one blade's worth of screen height at whatever the
 *      slider is set to and no more.
 *    MOVING EDGES  buildings and vehicles. grass_field.h's COVER channel carries the
 *      footprint plus a skirt of its own, sized from the flattest camera the rig
 *      reaches rather than from the live pitch so that it cannot breathe with the zoom,
 *      and this file kills the blade there.
 *
 *  AND TREES ARE IN NEITHER OF THEM. THAT HALO IS OPEN, NOT CLOSED. The static mask is
 *  the terrain art's own green texels plus the water veto plus the map border and
 *  carries no object term at all; the COVER channel is the building footprint grid plus
 *  K_UNIT hulls. A tree is K_TERRAIN, and it is alpha tested and depth written in the
 *  cutout pass (game/cnc_eyes.cpp:20840), which is BEFORE this pass
 *  (game/cnc_eyes.cpp:20874), so a blade standing on the camera side of a trunk or
 *  under the lower rim of a canopy blends over it and still passes its depth test. On
 *  level ground the lambert is 1.0 on both sides and only the occlusion weight differs,
 *  a few percent. On a slope facing away the grass beside the tree is multiplied by
 *  sun_floor 0.55 (game/fx_state.h:1040) and the fringe over the tree by 1.0, an 82
 *  percent step, so every tree on a shaded hillside wears a bright rim of grass around
 *  its foot and every tree on a sunlit one a darker rim. CLOSING IT IS A STAMP AND NOT
 *  A SHADER TERM: either the tick half claims each tree through grass_crush_note_rect,
 *  the extra-ground hook grass_field.h already exposes and nothing yet calls, or the
 *  bake blocks the cells a tree stands in, which is the cheaper of the two because a
 *  tree does not move.
 *
 *  SO: a halo at a wall's foot is the skirt or the cover channel, and a halo at a
 *  tree's foot is the tree claim that is not yet made. Neither one is fixable in the
 *  fragment stage and neither must be chased there.
 *
 *  ------------------------------------------------------------------------------
 *  THE STATE CONTRACT.  READ THIS BEFORE MOVING THE CALL.
 *
 *  CALLED FROM: draw_frame, immediately after the two infantry sprite loops and the
 *  glDisable pair that closes them, and immediately before the combat effects. That
 *  slot is chosen and not inherited, and it is BELOW the sprites on purpose.
 *
 *  IT USED TO SIT AT THE END OF PASS 5, one line after the cutout walls, and that put
 *  the grass under the infantry. A blade writes no depth and so cannot occlude anything
 *  drawn after it; every sprite pass is after it; so a rifleman standing in a field was
 *  painted over the blades in front of his own boots. Moving the pass down rather than
 *  moving four sprite blocks up is the smaller change and the one that breaks nothing:
 *  the men are alpha tested with depth writes ON, so the depth test now decides, and a
 *  blade behind a man is rejected while a blade in front of him covers him.
 *
 *  WHAT IS BEHIND IT NOW, all wanted: every opaque body and every cutout, which wrote
 *  depth long before; the translucent model faces of pass 5b, which write none, so a
 *  blade nearer than a windscreen draws over it while a blade behind the vehicle is
 *  rejected by the vehicle's own opaque depth; and the infantry ground shadows, which a
 *  blade standing in front of should cover.
 *
 *  WHAT IS STILL IN FRONT OF IT, also all wanted: the combat effects, the shroud
 *  blanket, and the whole UI. THE SHROUD ONE IS LOAD BEARING. The blanket rides just
 *  above the ground with its own depth writes off, so it composites OVER a blade rather
 *  than being rejected by one, and that is what makes the field's shroud channel a
 *  colour term instead of a sorting problem. Moving this pass below the blanket would
 *  put lit grass on unexplored map.
 *
 *  It is still a long way before fx_world_end, so the whole post chain runs over the
 *  finished picture.
 *
 *  grass_crush_sim() must have run THIS FRAME, and it belongs on the line immediately
 *  above the grass_draw() call, in this slot and not in the ground group. A blade is
 *  blended and depth tested against hulls; drawn with the ground decals, before a
 *  single unit or building has written depth, every blade in the game would paint over
 *  every hull standing in it.
 *
 *  AND IT BELONGS INSIDE THE SAME GATE AS THE DRAW, because the field is not free. It is
 *  one RGBA16F target, 7.51 MiB on a mission map and 32.00 MiB at the cap
 *  (grass_field.h:188-193), plus a decay pass and the shroud rows every engine tick.
 *  grass_crush_sim asks only for g_fxActive, its own entry points and a live grid
 *  (grass_field.h:1025-1028), so left ungated it builds and steps that whole field for a
 *  map where grass_draw declines on its second line and not one blade will ever appear.
 *  Both refusals that matter are known BEFORE the sim: the feature's own dial, and
 *  whether a field was baked at all. grass_bake turns away a grid over GRASS_GRID_MAX and
 *  a vertex buffer over GRASS_VBO_BUDGET (grass_bake.h:79-87), which today is every map
 *  above 64 cells a side, and leaves g_grassHave 0. So the call site reads
 *
 *      if (g_fxActive && g_fx.grass) {
 *          grass_bake_sync(grass_bake_cfg_default());
 *          if (g_grassHave && grass_crush_sim())
 *              grass_draw();
 *      }
 *
 *  grass_bake_sync stays OUTSIDE the g_grassHave test because it is the call that SETS
 *  g_grassHave: test it first and the bake never runs, and there is never any grass.
 *
 *  THE STATE IT FINDS THERE, and every bit of it is put back:
 *    GL_DEPTH_TEST   enabled, GL_LEQUAL      (set once at game/cnc_eyes.cpp:20544-20545)
 *    GL_DEPTH_WRITEMASK  GL_TRUE
 *    GL_ALPHA_TEST   DISABLED                (the sprite pass above turns it on at
 *                                             GREATER 0.5 for the men and turns it off
 *                                             again on its way out, two lines above this
 *                                             call. It is read back and restored either
 *                                             way, so the pass does not care which it
 *                                             finds; what it must not do is assume.)
 *    GL_BLEND        disabled
 *    GL_CULL_FACE    disabled at frame start, but an object pass may have moved it
 *    GL_POLYGON_OFFSET_FILL  disabled
 *
 *  WHAT grass_draw CHANGES AND RESTORES, ONE FOR ONE:
 *    depth write         -> GL_FALSE, restored from glGetBooleanv(GL_DEPTH_WRITEMASK)
 *    GL_BLEND            -> on, SRC_ALPHA / ONE_MINUS_SRC_ALPHA, restored from
 *                           glIsEnabled + glGetIntegerv(GL_BLEND_SRC / GL_BLEND_DST)
 *    GL_ALPHA_TEST       -> off, restored from glIsEnabled
 *    GL_CULL_FACE        -> off, restored from glIsEnabled
 *    GL_POLYGON_OFFSET_FILL -> on at (-1,-1), enable and both floats restored
 *    the three client array enables, each restored from glIsEnabled
 *    GL_CURRENT_COLOR    restored from glGetFloatv
 *    the bound program   -> 0, which is also what it found: every shader pass in this
 *                           renderer ends by unbinding
 *    ARRAY_BUFFER and ELEMENT_ARRAY_BUFFER unbound, and nothing else in the tree binds
 *                           a buffer at all, so 0 is the caller's value here too
 *
 *  THE ONE THING IT DOES NOT PUT BACK IS THE TWO TEXTURE BINDINGS. Units 1 and 0 are
 *  left UNBOUND rather than restored, with the active unit back at GL_TEXTURE0, so that
 *  is the one item an audit of entry state against exit state will find changed. It is
 *  the idiom the other shader passes here use, and it is safe because every draw after
 *  this one binds its own texture before it draws, and a unit left enabled over an
 *  unbound name samples an incomplete texture, which behaves as if texturing were off
 *  for that unit. A later pass that expected to INHERIT a binding would break at this
 *  seam: give it one and both units have to be read back on the way in with
 *  glActiveTexture + glGetIntegerv(GL_TEXTURE_BINDING_2D) and put back on the way out.
 *
 *  IT DOES NOT TOUCH: the depth func, either matrix stack (the blade is transformed
 *  by gl_ModelViewProjectionMatrix, the world's own), the texture environment, the
 *  viewport, the framebuffer binding, or GL_TEXTURE_2D's enable. A GLSL program is
 *  bound for the whole pass, so the fixed-function texture enable cannot affect what
 *  the samplers read, and leaving it alone is one less bit to get wrong.
 *
 *  glIsEnabled + glGetIntegerv, not glPushAttrib: glPushAttrib appears ZERO times
 *  across the renderer and the house idiom is the explicit query.
 *
 *  IT NEVER CALLS fx_fullscreen_quad. That helper disables the depth test, blend, the
 *  alpha test and culling, restores none of them, and forces the depth mask back to
 *  GL_TRUE (game/fx_gl.h:419-441). Called from inside the world pass it would turn
 *  this pass's blend into an overwrite and hand the rest of the frame a depth mask
 *  the caller did not ask for. That trap has already shipped one bug in this project
 *  (the flashing shadows), so it is named here rather than assumed known.
 *
 *  WHY THE POLYGON OFFSET. The root vertex sits exactly on the terrain triangle's
 *  plane, so its window depth and the terrain's interpolated depth are the same value
 *  up to the last bits of two different arithmetic paths. glDepthFunc is GL_LEQUAL so
 *  a tie passes, but roughly half the root fragments land one ulp over and are
 *  rejected, which stipples the bottom scanline of every blade: precisely the band the
 *  root fade exists to soften. Depth WRITES being off does not help, because it is the
 *  TEST that rejects. This engine has written the same fix four times and says so each
 *  time; the closest precedent is the ground-normal pass, which runs glPolygonOffset
 *  with the depth mask already GL_FALSE (game/fx_post.h:919-923).
 *
 *  ------------------------------------------------------------------------------
 *  DETERMINISM.  Gate G36c requires five --shot runs to produce identical digests.
 *
 *  The only clock is engine_time() (game/cnc_eyes.cpp:2995), and it does not even
 *  reach the shader: the host folds three wind phases into [0,1) in DOUBLE, from
 *  (double)g_engineFrame + (double)g_tickAlpha, before a float ever sees the product.
 *  Nothing else in this pass varies with time. There is no hash in either shader
 *  either: the blade's own height, bearing and beat are BAKED bytes from the bake's
 *  integer hash of (cell x, cell y, slot), so two runs of the same script hand the
 *  same numbers to the same blades by construction.
 *
 *  ------------------------------------------------------------------------------
 *  WHAT WAS MEASURED RATHER THAN ASSUMED, on GL 2.1 ATI-7.1.6 / Radeon PRO W6800X:
 *
 *    GRASS_VS and GRASS_FS compile and link, and every uniform below resolves; none is
 *      optimised away, so every dial reaches the picture.
 *    The three arrays draw from a buffer object with no GL error and real pixels on
 *      the screen: GL_SHORT x3 through glVertexPointer, GL_SHORT x3 through
 *      glTexCoordPointer (GL_UNSIGNED_BYTE there is rejected outright with
 *      GL_INVALID_ENUM and no message) and GL_UNSIGNED_BYTE x4 through glColorPointer,
 *      interleaved at a 16-byte stride.
 *    Two vertex-stage texture2DLod fetches run with GL_LINEAR filtering;
 *      GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS is 16.
 *    sizeof(GrassVert) is 16 with the root at 0, the corner triple at 6 and the colour
 *      at 12, which is what the three pointer offsets below assume.
 *    Every state query the restore block depends on reads back correctly:
 *      GL_DEPTH_WRITEMASK, GL_BLEND_SRC, GL_BLEND_DST, GL_POLYGON_OFFSET_FACTOR,
 *      GL_POLYGON_OFFSET_UNITS and GL_CURRENT_COLOR.
 * ==================================================================================== */
#ifndef OPENCNC3D_GRASS_DRAW_H
#define OPENCNC3D_GRASS_DRAW_H

#ifndef OPENCNC3D_GRASS_BAKE_H
#error "grass_draw.h consumes grass_bake.h; include grass_bake.h first"
#endif
#ifndef OPENCNC3D_GRASS_CRUSH_FIELD_H
#error "grass_draw.h consumes grass_field.h; include grass_field.h first"
#endif

/* Two triangles and four vertices a blade, which is the locked blade. The bake writes
   the corners as 0 root-left, 1 root-right, 2 tip-left, 3 tip-right and its shared
   index list draws (0,1,2) and (2,1,3). Guarded in case the bake later names them. */
#ifndef GRASS_VPB
#define GRASS_VPB 4
#endif
#ifndef GRASS_IPB
#define GRASS_IPB 6
#endif

/* ---------------------------------------------------------------------------------- *
 *  WHAT THIS FILE READS FROM ITS TWO SUPPLIERS, so a change on either side breaks
 *  loudly here rather than quietly in the picture.
 *
 *  FROM grass_bake.h
 *    struct GrassVert {                                       16 bytes, offsets 0/6/12
 *        GLshort px, py, pz;      the ROOT, identical on the four corners, in
 *                                 g_grassPosScale units a cell   -> gl_Vertex.xyz
 *        GLshort side, b2t, sd;   the corner across the card (+-GRASS_SIDE_ONE), up the
 *                                 card (0..GRASS_B2T_ONE), and the root's distance to
 *                                 the nearest static silhouette edge in GRASS_SD_STEP
 *                                 units a cell            -> gl_MultiTexCoord0.xyz
 *        GLubyte hgt, yaw, phase, slot;
 *                                 the blade's own height draw (0..255 of the variation
 *                                 range), its bearing (0..255 of a turn), its wind beat
 *                                 (0..255 of a cycle), and its slot as the byte
 *                                 round(255 * slot / 127)               -> gl_Color
 *    };
 *    struct GrassTile { unsigned short cx, cy; unsigned int vert0, blades;
 *                       float y0, y1; unsigned short cum[GRASS_SLOTS]; };
 *      cum[i] is the number of blades in the tile whose slot is i OR LOWER, so
 *      cum[GRASS_SLOTS-1] is the tile total and full density is expressible.
 *    GRASS_TILE, GRASS_SLOTS, GRASS_SIDE_ONE, GRASS_B2T_ONE, GRASS_SD_STEP
 *    g_grassVBO, g_grassIBO, g_grassGroundTex, g_grassTile, g_grassPosScale,
 *    g_grassHave, g_grassBufReady, gr_glBindBuffer
 *
 *  FROM grass_field.h
 *    grass_crush_ready()  1 when the field exists
 *    grass_crush_tex()    the RGBA16F field: R press, G cover, B shroud, A trample
 *
 *  WHY THE SHROUD RIDES IN THAT FIELD RATHER THAN IN DRAW ORDER. The shroud blanket
 *  rides 0.11 world units above the ground (SHROUD_BLACK_Y 0.050 at
 *  game/shroud_mod.h:363 plus the 0.06 pad, stated at game/shroud_mod.h:642-643), it is
 *  drawn after this pass, and its own depth writes are off. Draw order is therefore not
 *  the failure: the blade wrote no depth either (the keystone above), so the pixel's
 *  depth still belongs to the terrain, the blanket rides nearer than that and passes,
 *  and it covers a blade exactly as it covers the bare ground beside it. The failure is
 *  that the blanket is TRANSLUCENT by design. A mapped-but-unseen cell is covered at
 *  SHROUD_DARK_ALPHA 0.45 (game/shroud_mod.h:358), which leaves 55% of whatever lies
 *  under it showing, and the feather band is capped at SHROUD_SOFT_MAXA 0.784
 *  (game/shroud_mod.h:486), which still leaves 21.6% along the whole reveal perimeter.
 *  A blade not darkened before the blanket lands stands at full brightness over ground
 *  that the same coverage byte has correctly dimmed. Multiplying the blade by the
 *  field's B channel is that darkening, and it cannot disagree with the blanket about
 *  where the edge is because it is the same per-corner coverage array the blanket's own
 *  vertex fade uses (game/shroud_mod.h:567, and the account at
 *  game/cnc_eyes.cpp:6895-6907 of why the terrain takes the same byte).
 * ---------------------------------------------------------------------------------- */

extern const char* GRASS_VS;

extern const char* GRASS_FS;

/* ---------------------------------------------------------------------------------- *
 *  3. THE PROGRAM, AND THE THREE UNIFORM LOCATIONS THAT ARE SET PER TILE.
 *
 *  fx_program (game/fx_gl.h) always links FX_VS and tree3d_link always links TREE_VS,
 *  so the grass needs its own two-source linker. It is tree3d_link
 *  (game/cnc_eyes.cpp:7969-7994) with the vertex source passed in.
 *
 *  uEdge, uRootAlpha and uLit are looked up ONCE and set through fx_glUniform1f
 *  directly. fx_set1f does a glGetUniformLocation on every call, which is a driver
 *  string lookup; at 84 visible tiles that would be 252 of them a frame for three
 *  numbers. Those three are here because each of them genuinely CARRIES a per-tile
 *  value: the two ramp widths are pixels turned into fractions of the blade the tile
 *  actually shows, and the light is the tile's own terrain shade whenever the ground is
 *  not going down flat. Anything that cannot change inside the pass goes up once above
 *  the loop with the other dials instead, and the LOD cut-off is no longer among these
 *  at all: it is read per blade in the vertex stage from one pass-level ramp.
 * ---------------------------------------------------------------------------------- */
/* WHERE THE POINTER IS STANDING, handed IN rather than read.
   The renderer's cursor lives a long way below this header's include point, so this file
   cannot see it and must not try. The host sets these three immediately before it calls
   grass_draw, exactly as it hands the field its recorded ticks, and the strength is the
   switch: left at zero, which is where it starts and where every headless run leaves it,
   the whole term multiplies out and a screenshot cannot depend on a mouse. */
extern float g_grassTouchX, g_grassTouchZ, g_grassTouchS;

static void grass_touch_set(float wx, float wz, float strength)
{
    g_grassTouchX = wx; g_grassTouchZ = wz;
    g_grassTouchS = strength > 0.0f ? strength : 0.0f;
}

extern GLuint g_grassProg;
extern int    g_grassProgTried;
extern GLint  g_grassLocEdge;
extern GLint  g_grassLocRootAlpha;
extern GLint  g_grassLocLit;

GLuint grass_link(const char* vs_src, const char* fs_src, const char* label);

GLuint grass_prog(void);

void grass_wind_phases(float* p1, float* p2, float* p3);

void grass_lod_ramp(float* far_, float* invBand, float* den);

unsigned grass_tile_lod(const GrassTile& t);

/* ---------------------------------------------------------------------------------- *
 *  6. THE PER-TILE CULL.
 *
 *  The SAME box draw_terrain's own cells are tested against, asked once for sixteen
 *  cells instead of sixteen times: g_cullX0..g_cullZ1 with cell_in_view's 2-cell float
 *  slop (game/cnc_eyes.cpp:6467-6475), plus the blade's own reach so a tile whose grass
 *  leans into frame from just outside the box is not clipped at the screen edge.
 *
 *  IT IS THAT BOX AND NOT THE TIGHTER g_viewX0..g_viewZ1 RECT ON PURPOSE. The cull box
 *  is the union over the terrain's own height bracket and is a PROVEN superset of every
 *  visible surface point (the proof is written out at game/cnc_eyes.cpp:6425-6440); the
 *  view rect is the y = 0 trapezoid's bounding box and under-covers raised ground. Grass
 *  culled where the ground under it still draws is a bald patch at the top of the screen
 *  that grows and shrinks as you scroll. The tighter rect saves roughly a third of the
 *  tiles, which is a fraction of a static-VBO draw and not worth a second correctness
 *  proof over eight height planes.
 *
 *  It honours g_cullOn, g_cullValid and g_clip_to_map exactly as cell_in_view does, so
 *  --noclip and the editor's free camera behave here the way they behave for the ground.
 * ---------------------------------------------------------------------------------- */
static inline bool grass_tile_in_view(const GrassTile& t, float reach)
{
    if (!g_cullOn || !g_cullValid || !g_clip_to_map)
        return true;
    const float m = 2.0f + reach;
    const float x0 = (float)t.cx, x1 = x0 + (float)GRASS_TILE;
    const float z0 = (float)t.cy, z1 = z0 + (float)GRASS_TILE;
    return !(x1 < g_cullX0 - m || x0 > g_cullX1 + m ||
             z1 < g_cullZ0 - m || z0 > g_cullZ1 + m);
}

/* ---------------------------------------------------------------------------------- *
 *  8. WHAT IS DELIBERATELY NOT HERE, so nobody looks for it and nobody adds it back by
 *     accident.
 *
 *  NO grass_draw_normals(). Grass writes no depth, so it can never punch a hole in the
 *  ground-normal buffer, so it must not be drawn into it. Drawing it there with the
 *  foliage alpha 0.5 would EXCLUDE the grass from the ground lambert the terrain under
 *  it receives and swap its SSAO weight, which is the exact inversion the keystone note
 *  at the top of this file describes, applied deliberately over every ground pixel.
 *
 *  NO SUN CASTER. The sun map is 4096 texels and the penumbra disc is about ten of them
 *  across at the default box, so a 0.045-cell blade is under three texels and at most
 *  8 percent of the disc's area; the receiver normal offset alone is 18 percent of the
 *  blade's own height, so a blade would largely bias itself off its own shadow. It
 *  cannot resolve, so it is not paid for.
 *
 *  NO TRANSMISSION TERM. The sun coming through a blade lit from behind is a real thing
 *  and the blade design has a dial for it, but it is a second light term on a pass whose
 *  whole premise is that the ground has already lit it. Left out until somebody looks at
 *  the picture and asks for it, rather than shipped and then argued about.
 *
 *  NO GRASS IN THE WATER MIRROR. water_reflection_render draws draw_terrain and the
 *  caster list only (game/water_mod.h:207-238), so the reflection has bare ground where
 *  the shore has grass. That is a line for the gap log, not an oversight.
 *
 *  NO CM TINT AT THE ROOT. draw_terrain's combiner is (texel - tint) * lit
 *  (game/cnc_eyes.cpp:6498-6501) and g_grassGroundTex carries the texel alone, so on the
 *  packs that ship a nonzero CM layer the blade root is up to 25/255 brighter than the
 *  ground it grows out of. Closing it means the bake folding terrain_tint into the
 *  ground field, which is that file's call and not this one's. Registered, not hidden.
 * ---------------------------------------------------------------------------------- */

#endif /* OPENCNC3D_GRASS_DRAW_H */
