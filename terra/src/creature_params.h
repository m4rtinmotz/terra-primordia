#pragma once
#include "creature_types.h"
// Behaviour parameters for every creature type (implemented in fauna.cpp).
struct CreatureParams {
  float walk, run, flee, strideK, turn;
  float minH;        // minimum ground height above WATER_LEVEL (negative: can wade)
  float maxSlope;
  int groupMin, groupMax;
  float scaleMin, scaleMax, wander;
  bool flying;
  float flyHeight;
};
const CreatureParams& creatureParams(int type);
