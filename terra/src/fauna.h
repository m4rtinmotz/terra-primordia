#pragma once
#include <vector>
#include <unordered_map>
#include "mathx.h"
#include "creature_types.h"
#include "creature_params.h"

class ChunkManager;
struct ChunkCPU;
struct HerdSpawn;

// Vertex for animated creatures: part-based skeletal-lite animation in the vertex shader.
struct CVtx {
  float px, py, pz;
  float nx, ny, nz;
  float r, g, b;
  float vx, vy, vz;  // pivot of the part
  float part;        // 0 body,1..4 legs,5 tail,6 neck/head,7/8 wings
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
  vec3 anchor;      // home point (dragonflies, frogs)
  Rng rng{1};
};

struct Herd {
  uint64_t id = 0;   // chunk key ^ spawn index: identifies the deterministic spawn
  int type = 0;
  vec3 center;
  vec3 home;      // spawn point (despawn is decided from it, like the activation)
  float timer = 0;
  bool alive = false;
};

struct Bird {
  vec3 pos, vel;
  float phase = 0, flap = 1, glideTimer = 0, roll = 0;
  int flock = 0;
  float scale = 1, tint = 0.5f;
};
struct Flock {
  uint64_t region = 0;
  vec3 home, target;
  float timer = 0, altitude = 50;
  bool alive = false;
  Rng rng{1};
};
struct Ptero {
  uint64_t region = 0;
  vec3 center;
  float radius = 60, angle = 0, height = 90, speed = 11;
  float phase = 0, flapTimer = 0, flap = 0, scale = 1, dir = 1;
  Rng rng{1};
};

struct Fauna {
  const ChunkManager* cm = nullptr;
  uint32_t seed = 0;
  double originX = 0, originZ = 0;
  vec3 playerPos, camFwd{1, 0, 0};
  std::vector<Animal> animals;
  std::vector<Herd> herds;
  std::unordered_map<uint64_t, int> activeSpawns;  // spawn id -> herd index
  std::vector<Bird> birds;
  std::vector<Flock> flocks;
  std::vector<Ptero> pteros;
  std::vector<CreatureInstance> inst[CR_COUNT];
  float accum = 0;
  int fleeEvents = 0;   // incremented when something starts fleeing (for audio)

  void init(const ChunkManager* c, uint32_t worldSeed);
  // dt: real frame time; simulation runs at a fixed 30 Hz step
  void update(float dt, vec3 player, vec3 viewDir, float night);
  void rebase(float dx, float dz);  // origin moved by (dx,dz): shift every local position by -(dx,dz)
  void clear();

 private:
  void step(float dt, float night);
  float groundH(float x, float z) const;
  float waterH(float x, float z) const;
  bool validGround(int type, float x, float z) const;
  bool inView(float x, float z, float maxDist) const;
  void spawnFromChunks();
  void spawnHerd(const HerdSpawn& hs, const ChunkCPU& c, uint64_t id);
  void updateAnimal(Animal& a, float dt);
  void updateFlyer(Animal& a, float dt);
  void manageFlocks();
  void updateBirds(float dt);
  void updatePteros(float dt);
  void buildInstances();
};
