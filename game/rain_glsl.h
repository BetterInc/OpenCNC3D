/* ====================================================================================
 *  rain_glsl.h -- the one piece of shader text the rain shares between passes.
 *
 *  TIER 2 ONLY, AND OURS. Nothing here is decoded from the cartridge; the console has
 *  no weather. This header exists because the same drop-impact ripple is wanted in
 *  programs that live in different files: the light pass (fx_post.h), which bends the
 *  normal of every upward-facing wet surface with it, the sea's surface (water_mod.h),
 *  which adds it on top of the wave field, and the wave field's own step, which uses
 *  the hashes to scatter drops. One function, spelled once.
 *
 *  THE RIPPLE IS PROCEDURAL, NOT A TEXTURE. A ring texture would need an animated
 *  atlas (frames of an expanding ring) and a seam-free tiling of it; a lattice of cells
 *  each holding one jittered ring on its own clock needs neither, costs nine cell
 *  evaluations per pixel, and never repeats visibly because every cell's phase is its
 *  own. The function returns the SLOPE of the ring field (d height / d xz), which is
 *  what a normal wants, so the caller adds it to n.xz and renormalises.
 *
 *  DETERMINISM, AND THE FOLD. Time is whatever the caller passes, and every caller
 *  passes the engine clock folded to this function's own period: two --shot runs of
 *  the same script ring the same rings, and a long session cannot coarsen the phase.
 *  The fold works because each cell's ring rate is one of THREE multiples of the base
 *  rate (1, 1.25, 1.5), never a continuous value: over a period of 4/rate seconds
 *  every cell completes a whole number of rings (4, 5 or 6), so fmodf(t, 4/rate) on
 *  the host leaves every phase exactly where it was. Variety comes from each cell's
 *  own phase offset, which folds for free. A continuous per-cell rate would have no
 *  common period and no fold, which is the trap the cloud drift recorded.
 * ==================================================================================== */
#ifndef OPENCNC3D_RAIN_GLSL_H
#define OPENCNC3D_RAIN_GLSL_H

#include <stdlib.h>
#include <string.h>

extern const char* RAIN_GLSL_RIPPLE;

extern const char* RAIN_GLSL_PUDDLE;

char* rain_glsl_source(const char* body);

#endif /* OPENCNC3D_RAIN_GLSL_H */
