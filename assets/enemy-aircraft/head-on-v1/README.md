# Stage 1 head-on enemy pack

The seven detailed textures build on the illustrations from
`headon_enemy_sub_01e7e0_7_sprites_960x960.zip`. The repaint adds brushed metal,
panel seams, and layered canopy reflections while preserving the original
canvases and transparency masks. The manifest matches each base pose and four
smaller distance frames to the original sprite’s visible bounds. The renderer
follows the arcade descriptor’s reflection for opposite banks.

Run from the repository root.

```sh
./afterburner2 --stage 1 --enemy-aircraft assets/enemy-aircraft/head-on-v1/head-on.aircraft
```

The head-on wave follows the early tail-view encounters. Add `--profile` to
report the HD enemy frame IDs and orientations drawn during the run.
