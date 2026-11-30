# Antigravity F-14 player-aircraft pack

Launch from the repository root:

```sh
./afterburner2 --player-aircraft assets/player-aircraft/antigravity-f14-v1/antigravity-f14.aircraft
```

This pack uses the 22 original 1440×564 RGBA PNGs from `unique_22/` in the
user-supplied `afterburner_f14_sprites_1440x564.zip`. Files are renamed by the
game's root IDs. Their PNG bytes are preserved. Pitch and bank select the
original ROM root, and the renderer reflects the art for negative banks, covering
55 signed selections and five native levels of detail per root.

Registration centers each opaque silhouette on the corresponding original
sprite silhouette. It uses one scale per pose to preserve the authored aspect
ratio. As a result, some steep poses are narrower than the original sprite.
All 22 poses register both exhaust nozzles. The renderer moves the native
flame art to the authored nozzles in presentation, using the active mirrored
bank and level of detail. The original PNGs stay intact.

See the [aircraft pack format](../../../docs/SPRITE_REPLACEMENT.md) for
registration and the fallback rules.
