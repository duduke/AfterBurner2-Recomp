# HD Gameplay HUD

An optional 51-tile atlas for the gameplay score, hits, speed, missiles,
and radar. Enable it under Sprite Replacements → Gameplay HUD.

| Instrument | Native tile IDs |
| --- | --- |
| Score frame and label | `081–088`, `091–093` |
| Hits label | `0D1–0D4` |
| Score and hits digits | `030–039` |
| Speed scale and fill | `107–115`, `1F8–1FA` |
| Missile inventory | `1FB–1FE` |
| Radar corners | `05B–05E` |

Each 96×96 cell is indexed by its hexadecimal tile ID in a 16-column atlas.
Red encodes the native pen, green encodes lighting, blue `A5` tags the
lighting channel, and alpha encodes coverage. The renderer applies the
current hardware palette for each partial scanline clip. The moving radar
marker is drawn by the native sprite layer. Arcade Overlays has its own toggle.
