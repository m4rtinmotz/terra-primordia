#pragma once
// Extra biome creatures: procedural low-poly meshes + behaviour hints.
// Mesh conventions are those of fauna.cpp / SH_CREATURE_VS:
//   local space +Z forward, +Y up, ground at y = 0 (flyers: centred on y = 0), +X = left side;
//   parts: 0 body, 1 front-left / left leg, 2 front-right / right leg, 3 back-left, 4 back-right,
//          5 tail, 6 neck+head (pitch, headDown > 0 lowers it), 7 left wing(s), 8 right wing(s).
// Big creatures are built at real-world size (instance scale ~1). The small ones (dragonfly,
// lizard, frog) are stored at 10x real size and need an instance scale of ~0.1 (see
// creatureMeshUnitExtra() and the scaleMin/scaleMax hints), because the creature shader adds a
// fixed 0.04-unit body bob. Everything depends only on the seed.
#include <cstdint>
#include "creature_types.h"

struct CMesh;  // defined in fauna.h (CVtx / CMesh)

CMesh buildRunner(uint32_t seed);     // ornithomimid, ~2 m to the head, biped
CMesh buildStego(uint32_t seed);      // plated quadruped, ~3 m to the top of the plates
CMesh buildDragonfly(uint32_t seed);  // Meganeura, ~0.7 m wingspan (x10 mesh), centred on origin (flyer)
CMesh buildCroc(uint32_t seed);       // crocodilian, ~4 m long, low
CMesh buildLizard(uint32_t seed);     // ~0.4 m lizard (x10 mesh)
CMesh buildMammoth(uint32_t seed);    // woolly mammoth, ~3.2 m at the shoulder
CMesh buildFrog(uint32_t seed);       // ~0.12 m frog, sitting (x10 mesh)

// World metres per mesh unit at instance scale 1 (0.1 for dragonfly/lizard/frog, 1 otherwise).
float creatureMeshUnitExtra(int type);

// Dispatcher for CR_RUNNER..CR_FROG (returns an empty mesh for other types).
// Uses the same per-type seed mixing as buildCreature() in fauna.cpp.
CMesh buildCreatureExtra(int type, uint32_t seed);

// Behaviour hints, same meaning as the CP table in fauna.cpp.
struct CreatureHint {
  int type;               // CR_*
  const char* name;       // French display name (UTF-8)
  float walk, run, flee;  // m/s (flee = player distance that triggers flight, 0 = never flees)
  float strideK;          // phase rate like fauna.cpp: phase += speed * strideK / instanceScale
  float turnRate;         // rad/s
  float minHeightAboveWater;  // ground height relative to water level (negative = can wade)
  float maxSlope;         // 1 - normal.y
  int groupMin, groupMax;
  float scaleMin, scaleMax;  // instance scale (already includes creatureMeshUnitExtra)
  float wanderRadius;     // m
  bool flying;
  float flyHeight;        // m above ground/water for flyers (0 otherwise)
};

static const int CREATURE_HINTS_EXTRA_FIRST = CR_RUNNER;
static const int CREATURE_HINTS_EXTRA_COUNT = CR_FROG - CR_RUNNER + 1;
// Indexed by (type - CR_RUNNER).
extern const CreatureHint CREATURE_HINTS_EXTRA[CREATURE_HINTS_EXTRA_COUNT];
// nullptr if type is not one of the extra creatures.
const CreatureHint* creatureHintExtra(int type);
