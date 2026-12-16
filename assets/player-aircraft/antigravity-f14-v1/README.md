# Antigravity F-14 player-aircraft pack

Launch from the repository root:

```sh
./afterburner2 --player-aircraft assets/player-aircraft/antigravity-f14-v1/antigravity-f14.aircraft
```

The pack keeps 18 original 1440×564 RGBA PNGs from `unique_22/` in the
user-supplied `afterburner_f14_sprites_1440x564.zip`. ImageGen produced the
pitch 2 rear bank using the adjacent shallow bank as a color reference, and
the three pitch 4 views using the detailed pitch 3 bank as a style reference.
The pitch 4 airframes use the blue-gray paint and projected main-wing sweep of pitch 3.

| Root | View | Texture size |
| --- | --- | --- |
| `0x103c0` | Pitch 2, bank 2 | 2004×785 |
| `0x10140` | Pitch 4, level | 1122×438 |
| `0x102d0` | Pitch 4, shallow | 1122×460 |
| `0x10460` | Pitch 4, steep | 1122×504 |

Pitch and bank select the original ROM root. The renderer reflects the art for
negative banks, covering 55 signed selections and five native levels of detail per root.

Registration centers each opaque silhouette on the corresponding original
sprite silhouette. The pitch 4 views use separate horizontal and vertical
scales to keep the wingspan close to pitch 3 at the original pitch 4 height.
All 22 poses register both exhaust nozzles. The renderer moves the native
flame art to the authored nozzles in presentation, using the active mirrored
bank and level of detail.

See the [aircraft pack format](../../../docs/SPRITE_REPLACEMENT.md) for
registration and the fallback rules.
