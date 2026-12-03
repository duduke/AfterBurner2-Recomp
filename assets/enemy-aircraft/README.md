# HD enemy aircraft packs

Pass a registered manifest to `--enemy-aircraft`. See the
[launch examples and pack format](../../docs/SPRITE_REPLACEMENT.md#hd-enemy-aircraft).

The `sub-01e5b0-v1`, `sub-018af0-v1`, `sub-019a40-v1`, and
`sub-019cc0-v1` packs use the original procedural artwork generated from
Antigravity's renderer in `remaining-enemy-aircraft-65-sprites.zip`.
Registration trims transparent canvas padding while preserving the authored
image pixels, and fits the art to each of the five visible ROM frame extents.
The arcade's descriptor flags provide mirrored banks.
