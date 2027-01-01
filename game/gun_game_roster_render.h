#pragma once

// The TD brain draws the original SHP frames using its normal object layers.
// Keep only the nine roster types here, including turret and rotor records.
//
// THE FUNPARK DINOSAURS take the same road. TREX, TRIC, STEG and RAPT have no model on
// the cartridge or in the remaster set, so the 3D modes stand their 1995 SHP frames up as
// cards, the frame the engine itself would draw (facing and walk or bite stage) and the
// same art Classic draws, rather than a grey fallback box. The VISCEROID is one of them:
// the cartridge left it out too, and it stood on the tiberium as a box in house colour.
static bool td_dino_name(const char* code)
{
    return !strcmp(code, "TREX") || !strcmp(code, "TRIC") || !strcmp(code, "STEG")
        || !strcmp(code, "RAPT") || !strcmp(code, "VICE");
}

static bool card_layer_name(const char* code)
{
    return gun_ra_name(code) || (!g_raModule && td_dino_name(code));
}

extern std::vector<CNCObjectStruct> g_gunRaLayers;
extern int g_gunRaLayerFrame;

void gun_ra_layers();

static const CNCObjectStruct* gun_ra_body(const SimObject& o)
{
    gun_ra_layers();
    for (const auto& item : g_gunRaLayers)
        if (!item.SubObject && item.ID == o.id && !strcmp(item.TypeName, o.type)) return &item;
    return nullptr;
}

static void gun_ra_center(const SimObject& o, const Dos2DShape* shape, int frame, float out[3])
{
    ra3d_stand(shape, frame, o.wx, o.wz, out);
    out[1] += o.kind == K_AIRCRAFT ? o.alt / 24.0f : o.kind == K_UNIT ? o.alt / 256.0f : 0.0f;
}

void gun_ra_roll_card(const SimObject& o, const CNCObjectStruct& body, const float center[3]);

static bool gun_ra_sprite_fallback(const SimObject& o)
{
    if (!g_raModule && td_dino_name(o.type)) return world_mesh_for(o) < 0;
    if (!g_sb.GunPlayers || !gun_ra_name(o.type)) return false;
    const int model = evhc_for(o);
    return model < 0 || !evhc_resident(g_evhc[model], false);
}

/* A DINOSAUR'S DEATH is an animation of its own SHP (anim.cpp: TRIC, TREX, STEG and RAPT
   name both the unit's art and its death), drawn by 1995 through Map.UnitShadow. The unit
   is gone from the object list the moment it dies, so its death is stood up from the
   engine's animation records, the ones Classic draws it from. */
static bool td_dino_death(const EfxAnim& a)
{
    if (g_raModule || !td_dino_name(a.name)) return false;
    const Dos2DShape* shape = dos2d_shape(a.name);
    return shape && a.stages > 0 && a.stage >= 0 && a.stage < a.stages
        && a.start + a.stage >= 0 && a.start + a.stage < shape->frames
        && !shroud_cell_hidden((int)floorf(a.wx), (int)floorf(a.wz));
}

void gun_ra_draw();
