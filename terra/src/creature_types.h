#pragma once
// Creature kinds (shared by fauna, structures spawn hints, audio).
enum CreatureType {
  CR_COMPY,      // small bipedal dinosaur
  CR_HOPPER,     // small furry hopping proto-mammal
  CR_PROTO,      // small beaked quadruped herbivore (herds)
  CR_SAUROPOD,   // giant long-necked herbivore
  CR_BIRD,       // flocking bird
  CR_PTERO,      // gliding pterosaur
  CR_RUNNER,     // ostrich-like bipedal runner (savanna/plains herds)
  CR_STEGO,      // plated quadruped (conifer/forest)
  CR_DRAGONFLY,  // giant dragonfly, flies low near water (marsh/ponds)
  CR_CROC,       // crocodilian resting on shores (marsh), slow
  CR_LIZARD,     // small fast lizard (desert/savanna)
  CR_MAMMOTH,    // woolly mammoth (tundra herds)
  CR_FROG,       // small frog near water (marsh/ponds)
  // --- v3: sea, coast and new land creatures (meshes in creatures_sea.cpp / creatures_land.cpp)
  CR_FISH,       // small reef fish, swims in schools under water (instance = one fish)
  CR_PLESIO,     // plesiosaur, long-necked marine reptile cruising at the surface of deep water
  CR_TURTLE,     // giant sea turtle (Archelon-like), swims near coasts, rests on beaches
  CR_CRAB,       // small crab scuttling on beaches and rocky shores
  CR_CERATOPS,   // frilled, horned quadruped herbivore (savanna / plains herds)
  CR_SAILBACK,   // sail-backed synapsid (Dimetrodon-like) basking in deserts
  CR_IBEX,       // sure-footed mountain goat-antelope (mountains, rocky slopes)
  CR_DUCKBILL,   // crested hadrosaur (forest / jungle / marsh edges), biped-quadruped
  CR_COUNT
};
