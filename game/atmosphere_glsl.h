/* Moving air volumes. Analytical 3D noise avoids implicit texture derivatives inside
   a depth-dependent ray march. Scattering is integrated in front of opaque surfaces,
   with the same local light positions, colours and fade used by surface lighting. */
#ifndef OPENCNC3D_ATMOSPHERE_GLSL_H
#define OPENCNC3D_ATMOSPHERE_GLSL_H

extern const char* ATMOSPHERE_FS_HEADER;

extern const char* ATMOSPHERE_SHAFTS_FS;

extern const char* ATMOSPHERE_FS_BODY;

extern const char* ATMOSPHERE_COMPOSITE_HEADER;
extern const char* ATMOSPHERE_COMPOSITE_BODY;
#endif
