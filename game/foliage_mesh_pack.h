/* Shared TREE3D4 mesh/atlas reader for scattered bushes and rocks.
   The imported tree instance and tree3d.pack were retired.
   Keep the shared format, GPU attributes and baker for foliage3d/rock3d only. */
#ifndef TREE3D_MOD_H
#define TREE3D_MOD_H

#include <zlib.h>

/* THE FOUR BAKED TERMS RIDE IN THE COLOUR ARRAY, one byte each. The vertex program
   needs sway, ao, thickness and the material flag, and a generic attribute would mean
   glBindAttribLocation, a hand-loaded glVertexAttribPointer and the location-zero
   aliasing hazard, for four numbers that are all a fraction between nothing and one.
   gl_Color is a standard client array, costs no extension, and eight bits is finer than
   anything the eye can find in an occlusion term. */
struct Tree3dModel {
    std::vector<float>         pos;   /* 3 per vertex */
    std::vector<float>         nrm;   /* 3 per vertex */
    std::vector<float>         uv;    /* 2 per vertex */
    std::vector<unsigned char> col;   /* 4 per vertex: sway, ao, thick, mat */
    std::vector<unsigned int>  idx;
    /* THE SAME MODEL IN GPU MEMORY, uploaded once on first draw (tree3d_gpu_ensure in
       cnc_eyes.cpp); zero until then and on any driver without buffer objects, where the
       arrays above are drawn from as before. Mutable because every draw path holds the
       model const. */
    mutable GLuint vbo, ibo;
    /* THE RIG, WHEN THE ARTIST SHIPPED ONE. Two bone indices and the first one's weight
       per vertex, as SHORTS, because glTexCoordPointer rejects GL_UNSIGNED_BYTE outright
       with GL_INVALID_ENUM and does it silently: a byte index would have arrived as a
       tree that never moved and no error to say why. 97 vertices in a hundred have a
       single influence, so the second slot is nearly always the first one again.
       frames holds nframes palettes of nbones matrices, each three vec4 rows ready for
       glUniform4fv with no transpose at draw time. */
    std::vector<short>         skin;  /* 3 per vertex: bone, bone, weight * 32767 */
    std::vector<float>         frames;
    int   nbones, nframes;
    float height, radius;
    int   set;                        /* which texture set this species uses */
};

/* The palette the shader carries. Fifty-four bones is the widest rig in the pack and
   sixty-four is the ceiling the bake refuses past, which costs 768 of the 4096 vertex
   uniform components this card reports. */
#define TREE3D_MAXBONES 64

/* HOW LONG ONE TURN OF THE AUTHORED SWAY IS. Every rig in the pack is 100 keys at the
   file's own frame rate, which comes out at 4.1667 seconds, and the bake decimates that
   to twenty frames. It is a constant rather than a per-model field because all sixteen
   agree; the day one does not, this becomes a float in the model record. */
#define TREE3D_LOOP_SECONDS 4.1667f

/* ONE TEXTURE SET PER SPECIES: foliage colour and normal, bark colour and normal.
   Foliage could have been atlased across every species, because a foliage atlas's UVs
   sit inside nought to one. BARK COULD NOT: a trunk's UVs on these models run from about
   minus nine to ten, because bark tiles up a trunk, and a tiling texture inside an atlas
   cell reads its neighbours. A birch's white bark against an oak's is also the first
   difference the eye finds. So the pack carries a set per species and a model says which
   one it uses. */
struct Tree3dSet { GLuint tex[4]; };

/* WHICH MODEL A CARTRIDGE NAME DRAWS. Picking by a hash of the cell is right when every
   tree is one species and wrong the moment T18 has to be an acacia because all 241 of
   its placements are on desert maps, and T05 a fir because all of its are temperate.
   The pack carries the decision; an unmapped name still falls back to the hash. */
struct Tree3dCode { char code[8]; int model; };

bool tree3d_read_sheet(FILE* f, GLuint tex, bool repeat, const char* what);

bool tree3d_load_into(const char* path, std::vector<Tree3dModel>& models,
                             std::vector<Tree3dSet>& sets, std::vector<Tree3dCode>& codes,
                             const char* who);

/* A tree's own settled character: which model, how big, which way round, how it leans
   and where in the wind's cycle it is. A hash of the CELL, never a random number and
   never the clock, so a wood looks the same on every run and two --shot runs of one
   script stay byte-identical. */
static unsigned tree3d_hash(int x, int y)
{
    unsigned h = (unsigned)(x * 73856093) ^ (unsigned)(y * 19349663);
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return h;
}

#endif /* TREE3D_MOD_H */
