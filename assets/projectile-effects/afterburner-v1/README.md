# F-14 afterburner flames

The 90 refined flame textures build on four original Gemini Antigravity
drawings for the two phases and their short and long silhouettes. They add
layered orange filaments and hotter flowing cores. Each texture retains the
original canvas, transparency mask, and registered nozzle glow at six pixels
per native pixel. Both manifests still select palette `$80`. Shared ROM
records use the same PNG across selector entries.

When the player pack supplies aligned nozzles and a forward point, the
renderer builds two shared plume profiles at load time. A bright core
runs inside a tapered orange-red envelope. Both jets follow the projected
fuselage even when the ROM selects different frames for the two engines.
The PNGs remain the fallback for aircraft without these points.

Enable **Afterburner Flames** under **Settings → Graphics → Sprite
Replacements**. Both phases load together. The resolution fits the existing
scene texture budget alongside the other bundled packs.
