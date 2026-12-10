# Antigravity enemy jet pack

The 35 repainted poses build on the original replacement illustrations in
`enemy_jet_sub_011530_35_sprites_960x960.zip`. The repaint adds panel seams,
metal shading, and articulated nozzle detail. Each pose keeps its original
trimmed canvas and transparency mask, including the edges of the eight
poses that reached a source canvas boundary.

`enemy-jet.aircraft` identifies the poses by Sub CPU frame address and registers
each one to its five native distance frames. Registration uses the midpoint
and extent of each visible frame. Very small distance frames receive at least
one native pixel of artwork extent per axis before hardware zoom.

From the repository root, start in Stage 7 to see the replacement jets in flight.

```sh
./afterburner2 --stage 7 --enemy-aircraft assets/enemy-aircraft/antigravity-v1/enemy-jet.aircraft
```
