/* ====================================================================================
 *  snow_mod.h -- SNOWFALL UNDER ENHANCED, on Red Alert's snow maps.
 *
 *  TIER 2 ONLY, AND OURS. Neither game has weather of any kind; nothing here is decoded
 *  from a disc or a cartridge. It is an authored addition with the same standing as the
 *  rain (rain_mod.h), whose design it follows. CLASSIC, Win98 and any frame the post
 *  chain cannot run draw exactly what they drew before this file existed: the one entry
 *  point returns at once unless the chain is live and the snow switch is on.
 *
 *  WHERE IT FALLS. Only on Red Alert's SNOW theater (pack theater RASNOW, with the Red
 *  Alert module loaded). Never in Tiberian Dawn, whose winter maps are frost on grass
 *  rather than snow cover, never on Red Alert's temperate or interior maps, and never on
 *  the editor's SNOW theater. The switch and its dials are one setting for every
 *  theater; the theater alone decides where the snow shows, so a map change never needs
 *  a saved setting to move.
 *
 *  ONE DRAW CALL, NOTHING UPLOADED PER FRAME. A fixed lattice of small round sprites,
 *  built once into a static vertex buffer, holds only SEEDS; a vertex shader turns a
 *  seed and the engine clock into a flake's position, the way the rain's streaks are
 *  placed:
 *
 *    - a flake's LANDING POINT sits on a periodic lattice, and the shader picks the copy
 *      nearest the middle of the view, so panning does not drag the snow with it. The
 *      copy changes half a period from the middle, which is always off screen;
 *    - its HEIGHT is a phase of the fall that the clock advances, measured from the REAL
 *      GROUND under the point it lands on (a small height texture of the map, below), so
 *      the fall is the same length over a hill as over a valley and ends on the ground;
 *    - the WIND carries it sideways in proportion to the height still to fall, so every
 *      flake drifts at one steady speed along one bearing and still lands on its point;
 *    - its FLUTTER is a small sideways circle with its own phase and rate, a whole number
 *      of turns per fall, so it lands exactly where the circle started;
 *    - once down it COMES TO REST: it stays where it landed, without drift or flutter,
 *      and fades out over snow_settle seconds (a third of a second on open water, which
 *      would not hold it), then is back at the top of the volume with the same seed.
 *      Only when the lattice cannot hold that many resting flakes on top of the falling
 *      ones (a heavy snow left to lie long, or a fast one) is the rest shortened, never
 *      the number in the air (snow_settle_held).
 *
 *  THE GROUND UNDER THE SNOW. The renderer's own answer to "how high is the ground
 *  here", terrain_y (corner heights, the building pads, the Enhanced relief and the
 *  water's surface, the function that stands units, props and trees on the map), is
 *  sampled four times a cell over the play rectangle into a 16-bit height texture once
 *  a map is loaded, and again whenever any of those inputs moves: a building's pad only
 *  where the ground moved, anything else whole. The vertex shader reads it with
 *  texture2DLod. A GL with no vertex texture units links a shader without that read and
 *  keeps the old answer, the terrain's zero. A flake is lifted by its own radius and,
 *  from a couple of its widths above the ground down to where it lies, its depth is drawn
 *  up to a flake's width toward the eye, so the ground it lies on does not swallow its
 *  lower half, while a hill in front of it still hides it.
 *
 *  A ZOOM CHANGES SIZES AND COUNTS, NEVER POSITIONS. The lattice period is fixed in
 *  cells, sized for the farthest view the camera rig allows, and the phase of every
 *  fall runs against the height dial rather than the zoomed height; so a zoom step,
 *  which arrives every frame while the zoom is held, moves a flake only by the change in
 *  its drawn height (the volume follows the zoom) and in the wind's slant over it, a
 *  small fraction of a cell for a step. What the zoom does change is how many
 *  of the lattice are drawn: zoomed in, the same period holds more flakes than the view
 *  needs, so more of them are drawn and the count on screen stays about the same at
 *  every zoom. The extra flakes fade in and out one by one at the end of the drawn
 *  range, so a zoom thins or fills the snow instead of reshuffling it.
 *
 *  A FLAKE HAS A SIZE IN THE WORLD AND A FLOOR ON SCREEN. Its size is in cells, so a
 *  near flake is larger than a far one, scaled with the zoom so that the snow looks
 *  the same at every zoom. A flake that would project smaller than a pixel and a
 *  half is drawn at that floor with its alpha reduced by the area it lost: the same
 *  amount of light lands on the screen, and a far flake stays a faint dot instead of
 *  flickering in and out as the anti-aliasing jitter moves it across pixel centres.
 *
 *  WHERE IT IS DRAWN, and why there. Inside the world pass, after every object and
 *  effect and with the rain, BEFORE the shroud blanket (so the blanket's black covers
 *  the snow over unexplored ground, as it covers an object; the soft rim of the
 *  Enhanced fog is a mask the snow does not read, so a faint flake can show through
 *  it, as a raindrop can) and between the two scene
 *  copies the anti-aliasing takes around the effects, so the reactive mask counts every
 *  flake as an effect and the blend takes it from the current frame instead of smearing
 *  it into a trail behind its motion (fx_taa_snapshot, fx_post.h). Depth-tested against
 *  the world with depth writes off: a hill or a building hides the snow behind it.
 *
 *  The light pass therefore shades a flake's pixels as the ground behind it, as it does
 *  the rain's. That is accepted on purpose. The alternatives were a draw after the light
 *  pass, which falls outside both the shroud and the reactive mask and would need its
 *  own copy of each, or a flag in the scene's alpha for the light pass to undo, which
 *  touches every lighting term in that shader for one weather feature. What the shading
 *  does in practice is mild: on a snow map the ground behind most flakes is snow, which
 *  the light pass keeps at its own brightness in the sun and cools to a blue grey in
 *  shade; a flake over a cast shadow takes the shadow's tone and stays as much brighter
 *  than the shadow as it is brighter than open snow, which reads as a flake falling
 *  through the shade. The flake colour is set a little below white, so that a sunward
 *  slope, which the light pass lifts above level ground, can carry a flake's core to
 *  white but not into the bloom's halo.
 *
 *  DETERMINISM. The only clock is g_fxTime (engine ticks and the frame's interpolation),
 *  FOLDED to each speed's own cycle before it is handed over (snow_time); the only random
 *  numbers are a fixed LCG run once at boot. Two --shot runs of one script are one
 *  picture. Being the engine's clock, it stops when the game is paused, runs faster at a
 *  faster game speed and steps once a tick when smooth animation is off, as the rain and
 *  every other effect on the world does.
 *
 *  EVERY NUMBER IS A DIAL in fx_state.h ("3d2  SNOWFALL  (ours)"), in the F5 panel's
 *  WEATHER tab. snow_fx 0 draws nothing.
 * ==================================================================================== */
#ifndef OPENCNC3D_SNOW_MOD_H
#define OPENCNC3D_SNOW_MOD_H

/* The lattice. SNOW_DENSE flakes is the heaviest snow in a lattice cut tight to the
   view; the amount dial takes a square law of it. The array holds more, because the
   period is sized for the farthest view and a nearer one draws more of it to keep the
   count on screen (see the header), and because a flake spends part of its cycle at
   rest, so more are drawn to keep as many in the air. Each sprite is four vertices of
   eight floats in one static buffer: 65536 sprites is 8 MiB, made once. The seeds of
   the first 32768 are the ones a smaller lattice had, so those flakes did not move.
   It holds the default amount resting the longest the dial allows at the nearest zoom
   (about 62,600); beyond that the rest gives way (snow_settle_held), not the falling snow. */
#define SNOW_DENSE   6000
#define SNOW_LATTICE 65536
/* height samples a cell in the ground texture */
#define SNOW_GROUND_RES 4
/* the drawn range ends in a ramp 64 flakes long (the shader's uCount term), so the
   count moves smoothly; the draw takes that many more than the count */
#define SNOW_COUNT_RAMP 64

extern GLuint g_snowProg;
extern int    g_snowProgTried;
extern std::vector<float> g_snowVerts;    /* 8 floats a vertex: four seeds, the corner, two more */
extern GLuint g_snowBuf;              /* the same, in a static vertex buffer           */
extern int    g_snowBufTried;
extern int    g_snowLogged;          /* last state written to stderr, so it is once  */
extern GLuint g_snowGroundTex;        /* the ground's height, SNOW_GROUND_RES a cell   */
extern int    g_snowGroundW, g_snowGroundH;
extern int    g_snowGroundOk;
extern unsigned g_snowGroundKey[12];      /* what the texture was built from               */
extern float  g_snowGroundUV[4];          /* world x, z to texture u, v: x*a + b           */
extern float  g_snowGroundLo, g_snowGroundSpan;   /* 0..1 back to cells  */
extern int    g_snowVtu;             /* vertex texture units, asked once              */
extern std::vector<unsigned short> g_snowGroundPx;   /* the texture's texels, for a patch */
extern unsigned g_snowGroundSeq;      /* the ground stamp (g_groundSeq) it is current to */
extern int    g_snowGroundLoose;      /* the relief moved off a pad change: next is whole */
extern unsigned g_snowWatchPad, g_snowWatchSurf;
extern float  g_snowSettle;        /* the rest this frame, from snow_settle_held    */
extern float  g_snowSettleLogged;
extern int    g_snowWaterLogged;

/* ---- is the snow on at all -------------------------------------------------------- */

/* Red Alert's snow theater, and only that. */
static int snow_theater(void)
{
    return g_raModule && !strcmp(g_pack.theater, "RASNOW");
}

static int snow_live(void)
{
    /* the chain must be running this frame: no chain, no snow, whatever the dial says */
    return g_fx.enabled && g_fx.snow_fx && g_fxActive && fx_gl_ready
        && g_fx.snow_amount > 0.0f && g_fx.snow_opacity > 0.0f && snow_theater();
}

/* ---- the clock, folded ------------------------------------------------------------------
   A flake falls at one of four speeds (0.75, 1.0, 1.25 and 1.5 times the dial), so its
   fall takes H / speed seconds, H the height dial (not the zoomed height, so nothing
   here moves with the zoom). It then lies on the ground for snow_settle seconds while
   it fades, and its cycle is the two together. Each speed is handed the engine clock
   folded by ITS OWN cycle, so every phase built from the folded clock is exactly the
   phase the unfolded clock would give and a long session cannot coarsen it; and no
   speed idles through part of a longer common cycle, invisible but still drawn. With
   snow_settle 0 the cycle is the fall alone, which is the snow as it was before a flake
   could rest. */
static float snow_ref_height(void)
{
    return g_fx.snow_height > 0.5f ? g_fx.snow_height : 0.5f;
}
static float snow_speed_dial(void)
{
    return g_fx.snow_speed > 0.05f ? g_fx.snow_speed : 0.05f;
}
static float snow_settle_dial(void)
{
    const float s = g_fx.snow_settle;
    return s > 0.0f ? (s < 10.0f ? s : 10.0f) : 0.0f;
}
/* seconds of the fall for speed class c, 0..3 */
static float snow_fall_secs(int c)
{
    return snow_ref_height() / (snow_speed_dial() * (0.75f + 0.25f * (float)c));
}
static float snow_cycle_secs(int c)
{
    return snow_fall_secs(c) + g_snowSettle;
}
static float snow_time(int c)
{
    return fmodf(g_fxTime, snow_cycle_secs(c));
}
float snow_air_share(float settle);
float snow_settle_held(float need, float cap);

/* ---- the flakes ---------------------------------------------------------------------- */

extern const char* SNOW_VS_BODY;

/* A soft round flake: a solid core a third of its radius across, easing out to nothing
   at the rim, so there is no hard edge to alias and a small flake still has a centre. */
extern const char* SNOW_FS;

void snow_boot(void);

/* THE TIGHT PERIOD for a view at eye distance `look`: the lattice that just covers it.
   The visible ground is about 2.7 to 3.2 times the eye's distance across on a 16:9
   window (the larger figure zoomed in, where the camera tilts down further), and wider
   in proportion on a wider one; 2.15 times the distance per unit of aspect is 3.8 on
   16:9, which keeps the re-tiling, half a period from the middle, off screen. The wind's
   and the flutter's reach are added, and it is never so small that the period shows. */
static float snow_zoom(float look)
{
    /* scaled against the standard view's distance, 13.3 cells */
    float zoom = look / 13.3f;
    if (zoom < 0.3f) zoom = 0.3f;
    if (zoom > 3.0f) zoom = 3.0f;
    return zoom;
}
/* THE VOLUME STAYS BELOW THE EYE. Zoomed in, the eye is only five cells above the ground,
   and a volume taller than that spends most of its flakes behind the camera or so close
   to it that they fade out. So the dial is the height at the standard zoom, the drawn
   height follows the zoom, and it never reaches past 0.45 of the eye's distance. */
static float snow_height_at(float look)
{
    float h = snow_ref_height() * snow_zoom(look);
    if (h > 0.45f * look) h = 0.45f * look;
    if (h < 0.5f) h = 0.5f;
    return h;
}
static float snow_period_at(float look, float aspect, float drift, float sway)
{
    float period = look * 2.15f * aspect + 2.0f * snow_height_at(look) * drift + 3.0f * sway + 2.0f;
    return period < 8.0f ? 8.0f : period;
}

/* THE GROUND UNDER THE SNOW, as a texture the vertex shader can read. terrain_y is
   sampled SNOW_GROUND_RES times a cell over the play rectangle (the snow fades out at
   its edge, and the texture's edge texels carry on beyond it) and stored as 16 bits
   over the range the samples cover. Rebuilt only when something terrain_y reads has
   moved: a new pack or ground generation, a building pad, the relief surface, the
   water plane, the terrain's base or the play rectangle. Measured: 45,000 samples on
   Soviet 1's snow map (74 by 38 cells) take under a millisecond, the 96 by 96 skirmish
   map about two. Linear filtering between samples a quarter cell apart follows the
   relief closely: over 200,000 random points the drawn ground stood above the texture
   by more than 0.02 cells at under 1 percent of them and by at most 0.12, on the
   sharpest rock, which a resting flake's lift and depth pull mostly cover.

   A PAD REDOES ONLY ITS CELLS. A building going down moves the pad epoch, and usually
   the relief around the pad with it; the ground's revision stamps (g_groundRev, issued
   by ground_rev_sync on exactly those frames) say which cells could have moved, so only
   their texels are sampled again and only the rows they lie in are sent. The whole
   texture is rebuilt instead when anything else in the key moved, when the stamps are
   not current or say "everything" (g_groundWholeSeq), when a new height falls outside
   the range the 16 bits were spread over, or when the relief moved on a frame the pads
   did not: the stamps owe such a move until the next pad change, so snow_ground_watch
   notes it every frame, drawn or not. */
static void snow_ground_watch(void)
{
    const unsigned pad = g_padEpoch, surf = terrain_surface_generation();
    if (surf != g_snowWatchSurf && pad == g_snowWatchPad) g_snowGroundLoose = 1;
    g_snowWatchPad = pad;
    g_snowWatchSurf = surf;
}
void snow_ground_send(int j0, int j1);
int snow_ground_patch(const unsigned* key);
int snow_ground_sync(void);

GLuint snow_link(void);

void snow_draw(void);

#endif /* OPENCNC3D_SNOW_MOD_H */
