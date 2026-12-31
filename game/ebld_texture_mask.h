#ifndef EBLD_TEXTURE_MASK_H
#define EBLD_TEXTURE_MASK_H

static uint64_t ebld_all_texture_mask(const EbldModel& model)
{
    return model.tex.size() >= 64 ? ~uint64_t(0)
         : (uint64_t(1) << model.tex.size()) - 1;
}

static uint64_t ebld_texture_bit(const EbldModel& model, int texture)
{
    return texture >= 0 && texture < 64 && (size_t)texture < model.tex.size()
         ? uint64_t(1) << texture : 0;
}

void ebld_derive_texture_masks(EbldModel& model);

static bool ebld_stage_residency_enabled(const EbldModel& model)
{
    return !g_raModule && model.texOwner < 0 && model.nset >= 2 && model.tex.size() <= 64
        && mesh_perf_switch("OPENCNC3D_EBLD_STAGE_RESIDENCY");
}

static uint64_t ebld_texture_mask_for_stage(const EbldModel& model, int stage)
{
    if (!ebld_stage_residency_enabled(model) || stage < EB_INTACT || stage > EB_WRECKED)
        return ebld_all_texture_mask(model);
    return model.stageTextures[stage];
}

#endif
