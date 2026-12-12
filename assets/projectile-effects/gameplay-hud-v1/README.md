# HD Gameplay HUD

An optional 55-tile atlas for the gameplay score, hits, speed, missiles,
radar, and STAGE label. Enable it under Sprite Replacements → Gameplay HUD.

| Instrument | Native tile IDs |
| --- | --- |
| Score frame and label | `081–088`, `091–093` |
| Hits label | `0D1–0D4` |
| Score and hits digits | `030–039` |
| Speed scale and fill | `107–115`, `1F8–1FA` |
| Missile inventory | `1FB–1FE` |
| Radar corners | `05B–05E` |
| STAGE label | `120–123` |

Each 96×96 cell is indexed by its hexadecimal tile ID in a 16-column atlas.
Red encodes the native pen, green encodes lighting, blue `A5` tags the
lighting channel, and alpha encodes coverage. The renderer applies the
current hardware palette for each partial scanline clip.

Gameplay HUD also selects the moving radar marker artwork. The two
manifests each register 18 sprite IDs for one native flash palette,
`1D` or `1E`. The stock flight pip uses `010A00`. The alternate scale
selector supplies the other 17 frames. The original request handler
controls placement, flash timing, scale and priority. The marker stays
anchored to the HUD across camera motion. Each PNG keeps 12 texels per
native pixel, with offsets in the manifest that place the cropped artwork
on its original canvas.

With both Gameplay HUD and Targeting Sprites enabled, the Gameplay HUD
marker is used alongside the existing HD lock sprites. Targeting Sprites
by itself retains its original pack.
