# Antigravity enemy jet pack

This pack contains the 35 original replacement illustrations provided in
`enemy_jet_sub_011530_35_sprites_960x960.zip`. The PNGs were trimmed to the
aircraft and given transparent padding. The retained artwork is at its authored
resolution. Eight source poses have opaque pixels at their original canvas
edges. The crop preserves those edges as supplied.

`enemy-jet.aircraft` identifies the poses by Sub CPU frame address and registers
each one to its five native distance frames. Registration uses the midpoint
and extent of each visible frame. Very small distance frames receive at least
one native pixel of artwork extent per axis before hardware zoom.

From the repository root, start in Stage 7 to see the replacement jets in flight.

```sh
./afterburner2 --stage 7 --enemy-aircraft assets/enemy-aircraft/antigravity-v1/enemy-jet.aircraft
```
