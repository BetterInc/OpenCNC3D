/* ---- THE FIXED CARTRIDGE BUILDINGS (Enhanced only) ---------------------------------
 *
 * WHAT THEY ARE. The cartridge's building models were made for a camera that looks from
 * the south and never turns, so their north sides are missing, round parts are half
 * built, and the textures are 8 to 64 texels a side. tools/art/n64fix/ repairs one model
 * at a time: it completes the hidden sides, roughly doubles the triangles where that
 * reads as smoother, and raises the textures 4x. A repaired model is reviewed beside the
 * cartridge's and, once approved, baked by tools/art/n64fix/bake_enhanced.py into
 * n64fix/<TYPE>.n64x beside the missions. The file layout is documented at the top of
 * that script.
 *
 * WHAT THIS FILE DOES WITH THEM. Under Enhanced, a finished and healthy building of an
 * approved type draws the fixed mesh INSTEAD of the cartridge's, and through the SAME
 * pack-mesh path: draw_mesh with the same facing, ground, shroud, house colour, parts,
 * node animation, tint and flash. That is possible because the repair keeps the
 * cartridge's rendering model on purpose: texture times baked vertex colour, the same
 * parts with the same pivots, positions already posed the way the pack's are. So the
 * fixed model is appended to the mission pack as one more PackMesh, and its textures as
 * more PackTex entries, and nothing downstream can tell it from a cartridge model.
 *
 * The file carries the cartridge's own per-face wrap (mirror, clamp) where the baker
 * could read one off the cartridge model, so a texture the cartridge mirrors is
 * mirrored here too; set_wrap applies it per triangle exactly as for a pack model.
 *
 * WHAT IS BORROWED FROM THE CARTRIDGE AT LOAD, rather than stored in the file, so that
 * there is exactly one copy of each: the parts' roles and pivots, the animation clips,
 * frames and visibility, and the ground-shadow faces (MODE_SHADOW, the plate under the
 * footprint, which the repair never touches). The shadow faces go at the end of their
 * own part's run so the part cursor in draw_mesh still meets the parts in order.
 *
 * THE TEXTURE BOOKS. Six structures animate a surface by swapping its texture per time
 * slot (the Construction Yard's fans, the Refinery's light and storage strip, the
 * Helipad's lights, the Repair Bay's plates, the Silo's fill readout). The pack's book
 * meshes are cartridge triangles drawn over the base model's own copy of them, and the
 * repair moved most of those triangles, so over a fixed base they would land on nothing
 * or paint the cartridge's shape back. Each of the six is a pure texture swap, so the
 * baker records it as one: in slot k the fixed triangles textured `from` take texture
 * slotTex[k]. n64fix_attach turns that into one mesh per image, and draw_object_mesh
 * draws it where it would have drawn the cartridge's slot, which texbook_mesh_for still
 * chooses. The images were raised 4x the same way the fixed textures were.
 *
 * WHAT STAYS THE CARTRIDGE'S, and why. Construction and selling reveal the model
 * section by section in the cartridge's display-list order, the damage overlay is
 * drawn on top of the cartridge shell, and the collapse sheds and shatters the
 * cartridge's own section list. None of those orders exists for the fixed mesh, so a
 * building that is going up, being sold, below half health (the rule that draws the
 * damage overlay), dying or shattering keeps the cartridge model for as long as that
 * lasts, and the model visibly changes when it enters or leaves one of those states. Classic always keeps it. So does any type
 * with no approved file, and any type whose cartridge model in this pack does not have
 * the part count the file was made for.
 *
 * PRECEDENCE. The authored art set under F5 Experimental Art (models3d/<TYPE>.c3m, which
 * has a Construction Yard) is asked first by draw_object_mesh and answers the whole
 * object when its switch is on; this set is only asked when that one declined. So the
 * order is authored model, then fixed cartridge model, then cartridge model.
 *
 * TIER 1. Enhanced does not exist on the Win98 build, so neither does this. The meshes
 * themselves would draw there unchanged (fixed function, textures at most 256 a side);
 * what they would cost is texture memory, 4.7 MB of RGBA for the 22 types approved.
 *
 * THE DATABASE TAB turns a type's model on its own, with no building behind it and so
 * no build or damage state, and under Enhanced it turns the fixed one
 * (n64fix_codex_mesh). The turntable is where a missing north side shows most.
 * ---------------------------------------------------------------------------------- */

struct N64FixGroup {
    int part, tex;                   /* tex indexes N64FixModel::tex, -1 untextured */
    unsigned char mode, wrap;
    std::vector<PackVert> v;         /* three per triangle                          */
};
struct N64FixTex {
    int w, h;
    std::vector<unsigned char> base, gdi;   /* gdi empty when the decodes agree */
};
/* A texture book carried over to the fixed mesh: in slot k, every triangle drawn with
   texture `from` draws slotTex[k] instead. Indices are into N64FixModel::tex. */
struct N64FixBook {
    char letter;                     /* T U V W, as in the pack's <TYPE><letter><slot> */
    int from;
    std::vector<int> slotTex;
};
struct N64FixModel {
    std::string type;
    int nparts;
    std::vector<N64FixTex> tex;
    std::vector<N64FixGroup> group;
    std::vector<N64FixBook> book;
};

extern std::vector<N64FixModel> g_n64fix;
extern bool g_n64fixLoaded;
/* --non64fix clears it: the A/B for every judgement about this art. */
extern bool g_n64fixOn;
/* Cartridge mesh index in the CURRENT pack -> the fixed mesh appended to it, or -1.
   Rebuilt by n64fix_attach on every pack load, because pack_free renumbers every
   index; the entries are checked against the pack before use for the same reason.
   g_n64fixBookOf is the same map for the texture books: a cartridge book slot's mesh
   -> the fixed book mesh that stands in for it over a fixed base, or -1 where that
   slot shows the base's own image and there is nothing to draw over it. */
extern std::vector<int> g_n64fixOf;
extern std::vector<int> g_n64fixBookOf;
/* THE OBSERVER. draw_object_mesh sets g_n64fixLast to whether the base model it just
   drew was a fixed one; the tactical view's solid pass counts it into g_n64fixDrawn,
   which is zeroed with the frame and read by the n64fixdump verb. So what is asserted
   is what was submitted on the pass the player sees, not a decision recomputed beside
   the draw, and a picture that happens to look right cannot stand in for it. */
extern bool g_n64fixLast;
extern int  g_n64fixDrawn;

bool n64fix_read_one(const char* path, N64FixModel& m);

void n64fix_load(const char* dir);

GLuint n64fix_upload(const std::vector<unsigned char>& px, int w, int h, bool bled = false);

void n64fix_attach(void);

int n64fix_mesh_for(int mi, const SimObject& o);

/* The book slot to draw over a FIXED base, given the cartridge's slot mesh for this
   moment (texbook_mesh_for chose it, so the clock and the silo, helipad, repair bay and
   refinery readouts are unchanged). -1: nothing to draw, the base shows this image. */
static int n64fix_book_for(int tb)
{
    if (tb < 0 || tb >= (int)g_n64fixBookOf.size())
        return -1;
    const int fb = g_n64fixBookOf[tb];
    return (fb >= 0 && fb < (int)g_pack.mesh.size()) ? fb : -1;
}
