# HD enemy helicopter pack

The 20 repainted textures build on the original helicopter artwork from
`enemy-helicopter-sub-018000-hd-20-sprites.zip`. They add riveted metal, blue
cockpit reflections, and machined rotor hubs. The four elevation rows and
five bank poses retain their original canvases, transparency masks and rotor
positions.

Choose **Settings → Graphics → Sprite Replacements → Enemy Aircraft →
Helicopters**. To start directly at an encounter, run from the repository root.

```sh
./afterburner2 --stage 18 --enemy-aircraft assets/enemy-aircraft/helicopter-v1/helicopter.aircraft
```

The manifest registers all five distances for each pose. The original hardware
descriptor chooses the bank reflection and distance.
