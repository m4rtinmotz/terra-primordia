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
  CR_IBEX,       // sure-footed goat-antelope (snowy highlands, rocky slopes)
  CR_DUCKBILL,   // crested hadrosaur (forest / jungle / marsh edges), biped-quadruped
  // --- v3.2: more sea life (meshes in creatures_sea.cpp)
  CR_FISH2,      // second reef fish species: schools in a colour scheme different from CR_FISH
  CR_BIGFISH,    // large lone fish (~1.5 m, grouper / coelacanth-like) cruising over shelves and reefs
  CR_RAPTOR,     // large soaring bird of prey circling over the highlands and cliffs
  // --- v4: ice-age mammals and ambient life (meshes in creatures_land.cpp)
  CR_RHINO,      // woolly rhinoceros (snowy highlands, tundra, taiga)
  CR_FOX,        // fox, arctic white or red, trots alone or in pairs (cold lands, forests, plains)
  CR_DEER,       // giant deer (Megaloceros) herds (taiga, plains, forest, tundra)
  CR_BUTTERFLY,  // butterflies fluttering over meadows, savanna and jungle clearings
  // --- v4.1: coasts
  CR_GULL,       // white seabird gliding and wheeling in small groups over beaches and coastal waters
  // --- v4.2: more sea life (meshes in creatures_sea.cpp)
  CR_ICHTHYO,    // ichthyosaur, dolphin-like pods cruising near the surface and leaping out of the water
  CR_JELLY,      // jellyfish drifting in loose swarms in the upper water
  CR_AMMONITE,   // coiled-shell cephalopod jetting slowly in small groups over the shelf
  CR_COUNT
};
// small schooling fish (CR_FISH, CR_FISH2) and every fish-bodied swimmer (+ CR_BIGFISH)
inline bool schoolFish(int t) { return t == CR_FISH || t == CR_FISH2; }
inline bool fishBody(int t) { return t == CR_FISH || t == CR_FISH2 || t == CR_BIGFISH; }
