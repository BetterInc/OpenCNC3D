/* ====================================================================================
 *  distfog_mod.h -- OpenCNC3D distance fog, Enhanced only.
 *
 *  WHAT IT DRAWS. The far part of the view sinks into a pale haze of the theater's own
 *  colour while the ground near the middle of the screen keeps its full colour and
 *  contrast. Under this tilted camera "far" is the top of the screen, so the picture
 *  gains the atmospheric depth of a later 3D RTS: a dusty warm haze over the desert, a
 *  cool damp one over temperate grass. Neither the cartridge nor the 1995 game draws
 *  anything like it; it is an addition, authored here.
 *
 *  WHERE IT IS DRAWN. One block at the end of the light pass (fx_post.h), which already
 *  has the world position behind every pixel. This file only decides the numbers that
 *  block is handed: whether the fog is live, the theater's thickness and colour, and the
 *  distance from the eye at which it begins.
 *
 *  THE DISTANCE IS MEASURED FROM THE GROUND THE CAMERA LOOKS AT, not from the eye. From
 *  this rig the nearest and the farthest ground on screen differ by only a few cells
 *  against a much longer eye distance, so a fog that starts at the eye washes the whole
 *  frame one even tint (the rain's haze learned this first). Starting it at the look-at
 *  point plus a dial leaves the middle of the view clear, and because the start follows
 *  the camera, zooming keeps the same layout of clear middle and hazy top.
 *
 *  ONE SET OF DIALS PER THEATER: Temperate and Desert. Any other theater draws no fog,
 *  rather than borrowing a colour made for different ground.
 *
 *  TIER 1. A Voodoo 2 has hardware fog (Glide's fog table, OpenGL's GL_FOG on the
 *  fixed pipeline), which can draw the same linear ramp from the same start and depth
 *  per vertex; the per-pixel luminance gate that keeps the shroud black has no
 *  fixed-function equivalent there, so the shroud would take the fog too.
 * ==================================================================================== */
#ifndef OPENCNC3D_DISTFOG_MOD_H
#define OPENCNC3D_DISTFOG_MOD_H

/* The engine's TheaterType: DESERT 0, JUNGLE 1, TEMPERATE 2, WINTER 3. */
enum { DFOG_TH_DESERT = 0, DFOG_TH_TEMPERATE = 2 };

/* What the last frame logged, so the FX| line is written once per change rather than
   once per frame. */
extern int   g_dfogSaidOn, g_dfogSaidTh;
extern float g_dfogSaidNear, g_dfogSaidFar;

float distfog_top_edge_dist(float gy);

#endif /* OPENCNC3D_DISTFOG_MOD_H */
