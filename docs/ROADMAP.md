# Roadmap

Changelogs live in the GitHub releases; this file only says where we are and what may come.

## Where we are
- v4.5.0 released (2026-11-24). `--worldhash` (seed 42) bdaf8ed93f6497e6.
- Build reworked after v4.5.0 (CMake presets, cpack archives, `terra/glfw.sh`): no game change.
- The repository is public since 2026-12-02, under the MIT License (`LICENSE`, also shipped in the archives;
  the Windows one adds the mingw-w64 runtime's notices).
- Code check (2026-12-02): ASan/UBSan and TSan clean, no dead code; stricter warnings (`-Wshadow`...) fixed and
  made permanent. Renames only: same world hash, pixel-identical renders.

## Direction
A multiplayer mode (shared seed, a server owning time, weather and fauna) and a roguelike mode, both built on
the existing world; the exact shape is still open. For now the game is the world itself: exploration, animals,
weather.

## Ideas
- **Deep time:** worlds or regions with an epoch (Carboniferous swamps, Jurassic fern prairies, Ice Age steppes).
- **Seasons:** dry and wet seasons, snow that settles.
- **A naturalist's notebook** (optional): animals and landmarks seen are sketched into a journal.
