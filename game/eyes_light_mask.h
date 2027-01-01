/* eyes_light_mask.h -- what the other parts of the game view may use of light_tiles.h,
   seen_mask.h and gtao_fast.h. The three are compiled once, in eyes_light_mask.cpp. */
#ifndef EYES_LIGHT_MASK_H
#define EYES_LIGHT_MASK_H

/* The lists a pass was given, as it set them for the whole screen. Any may be empty. */
struct LtLists {
    int nl; const float *lp, *lc, *gp;         /* fires and flashes, and the flashes' flames */
    int ns; const float *sa, *sb, *sc;         /* vehicle lamps */
    float tibLight, tibFog;                    /* the field's two strengths */
};
void light_tiles_field(const unsigned char* rgba, int side, float lo, float hi);
void light_tiles_draw(GLuint prog, int w, int h, const float vp[16], const float inv[16],
                      const float eye[3], const LtLists& L);

struct SeenBar { GLuint tex; float x0, y0, x1, y1, u, v; };   /* in the picture, 0..1 from its lower left */
extern SeenBar g_seenBar;
void seen_shutdown(void);
void seen_build(int w, int h, bool masked, GLuint mask);
void seen_begin(const FxRT* target, float grey);
void seen_end(void);

GLuint gtao_fast_program(GLuint original, int w, int h, const float M[16], const float eye[3]);
void gtao_fast_shutdown(void);

#endif
