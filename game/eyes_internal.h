/* eyes_internal.h -- everything the parts of the game view share.

   The game view used to be one file, cnc_eyes.cpp, of 55,000 lines. It is now the
   eyes_*.cpp files listed in eyes_sources.txt. Each of them starts with this header.

   Rules that keep this working:
   - a header holds types, macros, constants, declarations and small functions;
   - a variable that can change is `extern` here and defined in one .cpp;
   - a variable that is set up by code when the program starts is defined in
     eyes_globals.cpp, because its place in the order matters.

   The order below matters too: gl_state_cache.h, for example, replaces the gl* calls of
   everything after it. */
#ifndef EYES_INTERNAL_H
#define EYES_INTERNAL_H

#define OPENCNC3D_EYES_PARTS 1

/* Nothing here uses Intel's intrinsics, and SDL.h would read 90,000 lines of them into
   every part. */
#ifndef SDL_DISABLE_IMMINTRIN_H
#define SDL_DISABLE_IMMINTRIN_H
#endif

#include "eyes_decl_base.h"
#include "eyes_decl_world.h"
#include "eyes_decl_units.h"
#include "eyes_decl_match.h"
#include "eyes_decl_input.h"
#include "eyes_decl_app.h"

#endif /* EYES_INTERNAL_H */
