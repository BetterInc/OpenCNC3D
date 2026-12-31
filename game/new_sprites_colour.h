/* Palette-only grading of native, unpremultiplied sprite pixels. No GL dependency. */
#ifndef OPENCNC3D_NEW_SPRITES_COLOUR_H
#define OPENCNC3D_NEW_SPRITES_COLOUR_H
#include <math.h>
struct NsGrade {
    float brightness, contrast, exposure, gamma, saturation;
};
static bool ns_grade_equal(const NsGrade& a,const NsGrade& b)
{
    return a.brightness==b.brightness&&a.contrast==b.contrast&&a.exposure==b.exposure&&
           a.gamma==b.gamma&&a.saturation==b.saturation;
}
static float ns_colour_clamp(float v) { return v<0?0:v>1?1:v; }
void ns_grade_colour(unsigned char rgba[4],const NsGrade& g);
#endif
