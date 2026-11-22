// v3 land creatures.
// STUB: empty meshes until the real builders land.
#include "creatures_new.h"
#include "fauna.h"

CMesh buildCeratops(uint32_t seed) { (void)seed; return CMesh(); }
CMesh buildSailback(uint32_t seed) { (void)seed; return CMesh(); }
CMesh buildIbex(uint32_t seed) { (void)seed; return CMesh(); }
CMesh buildDuckbill(uint32_t seed) { (void)seed; return CMesh(); }

float creatureMeshUnitNew(int type) { return (type == CR_FISH || type == CR_CRAB) ? 0.1f : 1.0f; }

CMesh buildCreatureNew(int type, uint32_t seed) {
  switch (type) {
    case CR_FISH: return buildFish(seed);
    case CR_PLESIO: return buildPlesio(seed);
    case CR_TURTLE: return buildTurtle(seed);
    case CR_CRAB: return buildCrab(seed);
    case CR_CERATOPS: return buildCeratops(seed);
    case CR_SAILBACK: return buildSailback(seed);
    case CR_IBEX: return buildIbex(seed);
    case CR_DUCKBILL: return buildDuckbill(seed);
    default: return CMesh();
  }
}
