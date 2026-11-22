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
  CR_COUNT
};
