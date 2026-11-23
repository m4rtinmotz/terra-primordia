#pragma once
// v3 creatures: procedural low-poly meshes for the sea, the coasts and new land herbivores.
// Same conventions as creatures_extra.h / fauna.cpp / SH_CREATURE_VS:
//   local space +Z forward, +Y up, ground at y = 0 (swimmers: centred on their swimming axis, y = 0
//   is the body centre line), +X = left side; parts: 0 body, 1 front-left / left leg, 2 front-right /
//   right leg, 3 back-left, 4 back-right, 5 tail, 6 neck+head (pitch, headDown > 0 lowers it),
//   7 left wing / flipper(s), 8 right wing / flipper(s), 9 / 10 left / right rear flipper
//   (beat like 7 / 8, a beat later).
// Meshes are built at real-world size (instance scale ~1), except fish, crabs and butterflies
// (small animals are stored at 10x size and drawn with an instance scale of ~0.1).
// Everything depends only on the seed.
#include <cstdint>
#include "creature_types.h"

struct CMesh;

CMesh buildFish(uint32_t seed);      // ~0.35 m reef fish (x10 mesh), centred on its body axis
CMesh buildFish2(uint32_t seed);     // second reef fish species, a colour scheme different from buildFish's
CMesh buildBigFish(uint32_t seed);   // large slender fish (x10 mesh, drawn at scale ~0.4: ~1.5 m)
CMesh buildPlesio(uint32_t seed);    // ~9 m plesiosaur, body axis at y = 0 (surface swimmer), 4 flippers
CMesh buildTurtle(uint32_t seed);    // ~3 m giant sea turtle, ground at y = 0 (also used while swimming)
CMesh buildCrab(uint32_t seed);      // ~0.3 m crab (x10 mesh), ground at y = 0
CMesh buildIchthyo(uint32_t seed);   // ~3.9 m ichthyosaur, body axis at y = 0, crescent tail fin on part 5
CMesh buildJelly(uint32_t seed);     // ~0.6 m jellyfish bell (halves on parts 7 / 8), tentacles below (part 6)
CMesh buildAmmonite(uint32_t seed);  // ~0.5 m coiled ammonite, swims shell first (+Z), tentacles on part 6
CMesh buildCeratops(uint32_t seed);  // ~2.4 m at the hips, ~7 m long frilled quadruped
CMesh buildSailback(uint32_t seed);  // ~3 m long sail-backed synapsid, low sprawling quadruped
CMesh buildIbex(uint32_t seed);      // ~0.9 m at the shoulder goat-antelope with curved horns
CMesh buildDuckbill(uint32_t seed);  // ~3.5 m at the hips crested hadrosaur, ~9 m long
CMesh buildRhino(uint32_t seed);     // ~1.7 m at the hump woolly rhinoceros, ~3.6 m long
CMesh buildFox(uint32_t seed);       // ~0.4 m at the shoulder fox (arctic white or red), bushy tail
CMesh buildDeer(uint32_t seed);      // ~2 m at the shoulder giant deer, palmate antlers on the males
CMesh buildButterfly(uint32_t seed); // ~8 cm butterfly (x10 mesh), wings on parts 7 / 8

// Dispatcher for CR_FISH and later types (returns an empty mesh for other types).
CMesh buildCreatureNew(int type, uint32_t seed);
