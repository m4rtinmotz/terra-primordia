#pragma once
// Infinite world streaming: chunks of 128 m generated on worker threads around the player.
#include <memory>
#include <vector>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <unordered_map>
#include <atomic>
#include "worldgen.h"
#include "species.h"
#include "creature_types.h"
#include "gl.h"
#include "collision.h"

struct VegInstance {
  float x, y, z, scale;  // chunk-local position
  float rot, r, g, b;
};
struct TerrainVtx {
  float x, y, z;  // chunk-local
  int8_t nx, ny, nz, nw;
  uint8_t r, g, b, a;
  uint8_t ice, pad0, pad1, pad2;  // lake ice 0..255
};
// chunk-local; marsh = marshland biome weight (scum); sea = 1 on the sea coast (breaking waves), 0 on lakes and rivers
struct WaterVtx { float x, y, z, depth, marsh = 0.0f, sea = 0.0f; };

static const int CV = CHUNK_CELLS + 1;               // 65 vertices per side
static const int CHUNK_VERTS = CV * CV + 4 * CV;     // + skirts
static const int SUB = 4;                            // 4x4 sub-cells of 32 m
static const int NSUBC = SUB * SUB;
static const float SUB_SIZE = CHUNK_SIZE / SUB;
static const int BG = 19;                            // biome grid: 8 m lattice from -8 to 136 m
static const float BG_STEP = 8.0f;

struct SubRange { int start = 0, count = 0; float mn[3] = {0, 0, 0}, mx[3] = {0, 0, 0}; };
// Tree trunk: vertical cylinder at chunk-local x,z, world heights y0..y1; top != 0: low enough to stand on.
struct Collider { float x, z, r, y0, y1; uint32_t top; };
inline uint32_t colliderTop(float r, float h) { return h <= 1.2f + 1.2f * r ? 1u : 0u; }
// Rigid prop (rock, log, mound...): its species' collision mesh placed at chunk-local x,z (world y), turned by
// (c, s) = (cos, sin) of its yaw and scaled; r, y0, y1: horizontal reach and height range (broad phase).
struct PropCollider { float x, y, z, scale, c, s, r, y0, y1; int species; };
// Collision meshes of the rigid species (nullptr for plants), built once per world seed.
const std::vector<std::shared_ptr<CollisionMesh>>& speciesCollision(uint32_t seed);

struct StructPiece {
  StructureSite site;
  MeshData mesh;  // chunk-local positions
  float mn[3], mx[3];
};

struct ChunkCPU {
  int64_t cx = 0, cz = 0;
  double ox = 0, oz = 0;            // absolute origin of the chunk
  std::vector<float> h;             // CV*CV final heights
  std::vector<uint8_t> col;         // CV*CV*3 ground colours
  std::vector<uint8_t> mat;         // CV*CV*3 surface masks: rock, snow, sand (0..255)
  float temp = 0;                   // climate temperature at the chunk centre (tree line, snow line)
  float cont = 0;                   // continentalness at the chunk centre
  std::vector<float> biome;         // BG*BG*BI_COUNT
  float minH = 0, maxH = 0;
  std::vector<TerrainVtx> tverts;
  std::vector<WaterVtx> water;      // triangle list
  std::vector<VegInstance> veg;     // grouped by species, then sub-cell; each sub-cell sorted by rank
  std::vector<float> rank;
  SubRange ranges[NSPECIES][NSUBC];
  std::vector<Collider> colliders[NSUBC];        // tree trunks
  std::vector<PropCollider> props[NSUBC];        // rigid props
  float propReach = 0;                           // largest PropCollider::r
  std::vector<std::shared_ptr<CollisionMesh>> siteCol;  // rigid triangles of the structures centred here (chunk-local)
  std::vector<StructPiece> structs;   // structures whose centre lies in this chunk
  std::vector<StructureSite> sites;   // structures overlapping this chunk
  std::vector<StructSpawn> siteSpawns;  // animal hints of the structures centred here (chunk-local; runtime decides)

  float heightAt(float lx, float lz) const;
  vec3 normalAt(float lx, float lz) const;
  void biomeAt(float lx, float lz, float* w) const;
  vec3 colorAt(float lx, float lz) const;
  float matAt(float lx, float lz, int k) const;  // k: 0 rock, 1 snow, 2 sand, 3 ice -> 0..1 (nearest vertex)
};

struct GrassCPU {
  std::vector<VegInstance> inst;
  SubRange ranges[NSUBC];
};

// Distant terrain (horizon): coarse tiles drawn beyond the loaded chunks, in nested levels: 1 km tiles
// (32 m cells), then 4 km (128 m) and 16 km (512 m) tiles, so highlands and coasts show far away. Pure rendering
// aid: built from the same deterministic base height and surface as the chunks, without vegetation.
static const int FAR_LEVELS = 3;
static const float FAR_TILE = 1024.0f;           // level 0 tile side; level L tiles are FAR_TILE * 4^L
static const int FAR_N = 32;                     // cells per tile side
static const int FAR_V = FAR_N + 1;
inline float farTileSize(int level) { return FAR_TILE * (float)(1 << (2 * level)); }
struct FarTileCPU {
  int level = 0;
  int64_t tx = 0, tz = 0;
  double ox = 0, oz = 0;
  float minH = 0, maxH = 0;
  std::vector<TerrainVtx> verts;                 // FAR_V*FAR_V + skirts
  std::vector<WaterVtx> water;
};
struct FarTile {
  int state = 0;                                 // 0 queued, 1 ready (cpu), 2 uploaded
  int level = 0;
  int64_t tx = 0, tz = 0;
  std::shared_ptr<FarTileCPU> cpu;
  GLuint vao = 0, vbo = 0, wvao = 0, wvbo = 0;
  int wcount = 0;
  double ox = 0, oz = 0;
  float minH = 0, maxH = 0;
};
std::shared_ptr<FarTileCPU> generateFarTile(const WorldGen& gen, int level, int64_t tx, int64_t tz);

struct GpuStruct { GLuint vao = 0, vbo = 0, ibo = 0, inst = 0; int count = 0; float mn[3], mx[3]; };

struct Chunk {
  enum State { QUEUED, RUNNING, READY, UPLOADED };
  State state = QUEUED;
  int64_t cx = 0, cz = 0;
  std::shared_ptr<const ChunkCPU> cpu;
  // GPU
  GLuint tvao = 0, tvbo = 0, wvao = 0, wvbo = 0, vegVbo = 0;
  int wcount = 0;
  std::vector<GpuStruct> structs;
  int drawCount[NSPECIES][NSUBC];
  float densityApplied = -1;
  int spTotal[NSPECIES];                 // drawn instances per species (after density)
  float spMn[NSPECIES][3], spMx[NSPECIES][3];  // union bounds per species
  // grass
  int grassState = 0;  // 0 none, 1 requested, 2 ready (cpu), 3 uploaded
  std::shared_ptr<const GrassCPU> grass;
  GLuint grassVbo = 0;
  float lastSeen = 0;
};

inline uint64_t chunkKey(int64_t cx, int64_t cz) { return ((uint64_t)(uint32_t)cx) | ((uint64_t)(uint32_t)cz << 32); }
uint32_t hash64(int64_t x, int64_t z, uint32_t salt);

// CPU generation (pure, deterministic)
std::shared_ptr<ChunkCPU> generateChunk(const WorldGen& gen, int64_t cx, int64_t cz);
std::shared_ptr<GrassCPU> generateGrass(const WorldGen& gen, const ChunkCPU& c);

class ChunkManager {
 public:
  const WorldGen* gen = nullptr;
  std::unordered_map<uint64_t, Chunk> chunks;
  std::unordered_map<uint64_t, FarTile> farTiles[FAR_LEVELS];
  float farRadius[FAR_LEVELS] = {};
  GLuint farIbo = 0;
  int farIdxCount = 0;
  float vegDensity = 1.0f;
  std::vector<std::shared_ptr<CollisionMesh>> propMeshes;  // speciesCollision of this world
  // distant terrain: level L keeps the tiles within radius[L] (0 = level off); call from the main thread
  void updateFar(double px, double pz, const float* radius, int maxUploads);
  bool farLevelReady(int level) const;  // every tile of that level is uploaded

  void init(const WorldGen* g, int threads);
  void shutdown();
  // main thread: request / upload / evict. Returns number of chunks uploaded this call.
  int update(double px, double pz, float loadRadius, float grassRadius, int maxUploads);
  bool ready(double x, double z, float radius) const;  // all chunks within radius uploaded

  const Chunk* find(int64_t cx, int64_t cz) const;
  float height(double x, double z) const;   // final terrain height (chunk data, or slow fallback)
  vec3 normal(double x, double z) const;
  void biome(double x, double z, float* w) const;
  float waterLevelAt(double x, double z) const;
  float material(double x, double z, int k) const;  // surface mask (0 rock, 1 snow, 2 sand), 0 if not loaded
  // Pushes a body (feet at feetY, given height and radius) sideways out of trunks, props and sites; what lies
  // within a step of the feet does not block but carries it. Returns the highest walkable surface under the body
  // (support, -1e9 if none) and the lowest surface over its head (ceiling, 1e9 if none).
  // fellFrom: feet height before this frame's fall (surfaces passed through are found).
  Contact resolveCollision(double& x, double& z, float feetY, float height, float radius, float fellFrom = -1e9f) const;
  const StructureSite* nearestSite(double x, double z, float maxDist) const;

  void applyDensity(Chunk& c, float density);

 private:
  struct Job { int type; int64_t cx, cz; float prio; std::shared_ptr<const ChunkCPU> src; };
  struct Result { int type; int64_t cx, cz; std::shared_ptr<ChunkCPU> chunk; std::shared_ptr<GrassCPU> grass; std::shared_ptr<FarTileCPU> far; };
  void freeFar(FarTile& t);
  std::vector<std::thread> workers;
  mutable std::mutex mtx;
  std::condition_variable cv;
  std::vector<Job> jobs;
  std::vector<Result> results;
  bool quit = false;
  std::atomic<int> running{0};
  double lastPx = 1e30, lastPz = 1e30;
  float time = 0;

  void workerLoop();
  void upload(Chunk& c);
  void uploadGrass(Chunk& c);
  void freeGpu(Chunk& c);
};
