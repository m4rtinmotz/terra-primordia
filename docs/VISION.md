# Terra Primordia: vision

## In one sentence
A living diorama of deep time: an endless prehistoric Earth you wander through on foot, where the only goal
is to look, listen and keep walking towards the next horizon.

## Mood
- **Contemplative, never hostile.** No combat, no fail state, no inventory, no score. Animals are indifferent or shy.
  Danger exists only as a feeling of scale: a sauropod herd crossing a river, a storm front on the plateau.
- **Wonder through scale and quiet.** Long sight lines, slow light changes, wind in the grass, distant calls.
  The world should regularly reward curiosity ("what is on that ridge?") with a view, a landmark or an animal.
- **Readable, natural, a little mysterious.** Rare traces of a vanished presence (cairns, stone circles, temples
  swallowed by the jungle) hint at a story the game never tells explicitly.
- **Minimal interface.** A biome name fading in, a discovery whispered at the bottom of the screen. Nothing else.

## Visual direction
- Today: stylized low-poly, flat/soft shading, vertex colours, strong atmosphere (fog, mist, golden hours).
- Direction: **progressively more realistic rendering without losing legibility**. Each step should make light,
  air and materials more believable, not add noise:
  1. Atmosphere first: physically based sky and aerial perspective, height fog banks in valleys, volumetric
     clouds and god rays, weather.
  2. Materials: terrain texture splatting (sand ripples, rock strata, moss, snow) instead of vertex colours only,
     water with reflections/refraction and shore waves, wet surfaces after rain.
  3. Vegetation: denser canopies with leaf cards and impostors for distant forests, seasonal colour.
  4. Lighting: ambient occlusion, better indirect light, night skies with a real Milky Way.
- Colour identity per biome must survive every rendering upgrade: golden savanna, red desert, deep jungle green,
  blue-grey taiga, white snowy highlands with blue ice, olive marshes, pale tundra.

## World design principles
- **Infinite and deterministic.** Static content (terrain, water, vegetation, structures) is a pure function of
  the seed and the coordinates, so the same world can be shared later. Graphics settings only change how it is
  drawn (draw distance, density thinning of non-colliding plants, horizon, shadows).
- **Every biome has its own landform, not only its own colour.** Relief, vegetation, landmarks, fauna and sound
  are designed together: a savanna is open plains and buttes, acacias, termite mounds and ceratopsian herds; the
  snowy highlands are craggy peaks, frozen lakes, ice spires, igloo camps, woolly rhinoceroses and ibexes.
- **Living, not scripted.** Animals are simulated by the engine at runtime around the player (not seeded), with
  herds, schools and flocks that come and go. This is what a future server will own in multiplayer.
- **Rhythm of a walk.** Landmarks every few hundred metres, rarer sites every kilometre or two, a new biome every
  kilometre or two (classic biome sizes, not vast regions), a coast or a snowy highland on the horizon often.
- **Full of life.** Animals everywhere: herds in the open, small life close by (foxes, lizards, frogs,
  butterflies), birds overhead, fish in the water.

## Long-term thread
- **Deep time.** Today the world mixes eras on purpose (dinosaurs, synapsids and mammoths side by side). A later
  step is to give worlds or regions an *epoch*: Carboniferous coal swamps with giant insects, Jurassic fern
  prairies, Cretaceous flowering forests, Ice Age steppes. Same engine, different palettes of species and climate.
- **Weather and seasons**: rain and storms moving across the land, snow that settles, dry and wet seasons that
  change the savanna and the rivers.
- **A naturalist's notebook** (optional, never mandatory): animals and landmarks you have seen are sketched into a
  journal. A gentle sense of discovery, no completion pressure.
- **Roguelike mode (planned, design open).** A later, optional mode built on the same world: runs, gentle
  goals and meaningful choices, while the free contemplative walk stays the heart of the game.
- **Multiplayer (planned).** A shared seed, a server that owns time of day, weather and fauna; other walkers seen
  as quiet silhouettes; maybe small shared gestures (stacking a cairn stone). The deterministic world keeps the
  bandwidth tiny: only animals, players and weather need to be sent.
