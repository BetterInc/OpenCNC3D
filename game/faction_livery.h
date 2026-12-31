/* Faction artwork is independent of the player's paint. FCLV0001 stores sparse,
   authored Gold-atlas/mask replacements, not a hue test or a newly drawn emblem.
   Three CRCs bind each entry to the exact approved GDI/Nod/mask texture bytes;
   a stale or malformed sidecar is ignored without changing the model or campaign. */
#ifndef FACTION_LIVERY_H
#define FACTION_LIVERY_H

static bool livery_faction_u32(FILE* f, uint32_t* value)
{
    unsigned char b[4];
    if (fread(b, 1, 4, f) != 4) return false;
    *value = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16)
           | ((uint32_t)b[3] << 24);
    return true;
}
static uint32_t livery_faction_crc(const std::vector<unsigned char>& v)
{
    return (uint32_t)crc32(0L, v.empty() ? Z_NULL : &v[0], (uInt)v.size());
}
void livery_faction_load(PackTex& tx, const char* model, unsigned texture,
                               const std::vector<unsigned char>& gold,
                               const std::vector<unsigned char>& nod,
                               const std::vector<unsigned char>& mask);
#endif
