#pragma once
#include <vector>
#include <unordered_map>
#include "mathx.h"
#include "creature_types.h"
#include "creature_params.h"

class ChunkManager;
struct ChunkCPU;

// Vertex for animated creatures: part-based skeletal-lite animation in the vertex shader.
struct CVtx {
  float px, py, pz;
  float nx, ny, nz;
  float r, g, b;
  float vx, vy, vz;  // pivot of the part
  float part;        // 0 body,1..4 legs,5 tail,6 neck/head,7/8 wings,9/10 rear flippers
};
struct CMesh {
  std::vector<CVtx> v;
  std::vector<uint32_t> idx;
};

struct CreatureInstance {
  float x, y, z, yaw;   // render-local position
  float scale, phase, amp, head;
  float pitch, roll, lift, tint;
};

CMesh buildCreature(int type, uint32_t seed);

// All positions below are in the floating-origin local frame (absolute = origin + local).
struct Animal {
  int type = 0;
  vec3 pos;
  float yaw = 0, speed = 0;
  vec3 target;
  float timer = 0;
  int state = 0;  // 0 idle, 1 wander, 2 flee
  float phase = 0;
  float head = 0, headTarget = 0;
  float scale = 1, tint = 0.5f;
  float pitch = 0, lift = 0, liftV = 0;
  int herd = 0;
  bool grazing = false;
  float avoidTimer = 0;
  float fade = 0;
  vec3 anchor;      // home point (dragonflies, frogs); offset inside the school (fish)
  bool swim = false;  // moves in open water (fish, plesiosaurs, swimming turtles)
  float dive = 0;     // plesiosaur: >0 while diving
                      // ichthyosaur: seconds until the next leap
  float leapV = 0;    // ichthyosaur: vertical speed while airborne
  bool airborne = false;
  Rng rng{1};
  CreatureInstance prev{};  // drawn state at the previous simulation step (frame interpolation)
  bool hasPrev = false;
};

struct Herd {
  uint64_t id = 0;   // runtime id
  int type = 0;
  bool swim = false;
  vec3 center;
  vec3 home;      // spawn point (despawn is decided from it, like the activation)
  float timer = 0;
  bool alive = false;
};

struct Bird {
  vec3 pos, vel;
  float phase = 0, flap = 1, glideTimer = 0, roll = 0;
  int flock = 0;
  int type = CR_BIRD;  // CR_BIRD or CR_GULL (same flight model)
  float scale = 1, tint = 0.5f;
  CreatureInstance prev{};
  bool hasPrev = false;
};
struct Flock {
  uint64_t region = 0;
  vec3 home, target;
  float timer = 0, altitude = 50;
  bool alive = false;
  bool soar = false;          // a few large birds circling high on thermals instead of a flocking group
  bool sea = false;           // seabirds wheeling low over the coast (circling like 'soar', lower, flapping more)
  float radius = 60, dir = 1;
  Rng rng{1};
};
struct Ptero {
  uint64_t region = 0;
  vec3 center;
  float radius = 60, angle = 0, height = 90, speed = 11;
  float phase = 0, flapTimer = 0, flap = 0, scale = 1, dir = 1;
  Rng rng{1};
  CreatureInstance prev{};
  bool hasPrev = false;
};

struct Fauna {
  const ChunkManager* cm = nullptr;
  uint32_t seed = 0;
  double originX = 0, originZ = 0;
  vec3 playerPos, camFwd{1, 0, 0};
  std::vector<Animal> animals;
  std::vector<Herd> herds;
  std::unordered_map<uint64_t, float> siteVisits;  // structure id -> time its animals were last spawned
  Rng rt{1};          // runtime randomness (animals are NOT part of the deterministic world)
  uint64_t nextId = 1;
  float clock = 0;
  std::vector<Bird> birds;
  std::vector<Flock> flocks;
  std::vector<Ptero> pteros;
  std::vector<Ptero> raptors;  // soaring birds of prey (same circling model)
  std::vector<CreatureInstance> inst[CR_COUNT];
  float accum = 0;
  float nightLevel = 0;  // 0 day .. 1 night (fewer birds aloft at night)
  int fleeEvents = 0;   // incremented when something starts fleeing (for audio)
  std::vector<vec3> splashes;  // where something broke the water surface (leaps), consumed by the caller

  void init(const ChunkManager* c, uint32_t worldSeed);
  // dt: real frame time; simulation runs at a fixed 30 Hz step, the drawn instances are interpolated
  // between the last two steps so motion stays smooth at any frame rate
  void update(float dt, vec3 player, vec3 viewDir, float night);
  void rebase(float dx, float dz);  // origin moved by (dx,dz): shift every local position by -(dx,dz)
  void clear();

 private:
  void step(float dt, float night);
  float groundH(float x, float z) const;
  float waterH(float x, float z) const;
  bool validGround(int type, float x, float z, bool swim = false) const;
  bool inView(float x, float z, float maxDist) const;
  void populate();
  void populateSmall();
  void spawnSiteAnimals();
  int spawnHerdAt(int type, float x, float z, int count, bool swim);
  void updateAnimal(Animal& a, float dt);
  void updateSwimmer(Animal& a, float dt);
  void updateFlyer(Animal& a, float dt);
  void manageFlocks();
  void updateBirds(float dt);
  void updatePteros(float dt);
  CreatureInstance drawState(const Animal& a) const;
  CreatureInstance drawState(const Bird& b) const;
  CreatureInstance drawState(const Ptero& p, bool raptor) const;
  void snapshot();
  void buildInstances(float alpha);
};
