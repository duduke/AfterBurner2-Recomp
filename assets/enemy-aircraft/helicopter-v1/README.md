# HD enemy helicopter pack

The 20 images are original helicopter artwork from
`enemy-helicopter-sub-018000-hd-20-sprites.zip`. Antigravity CLI generated the
mesh, and the renderer used a fixed scale and pivot for four elevation rows and
five bank poses. The sprites retain their authored resolution inside the
trimmed PNG canvases.

Choose **Settings → Graphics → Sprite Replacements → Enemy Aircraft →
Helicopters**. To start directly at an encounter, run from the repository root.

```sh
./afterburner2 --stage 18 --enemy-aircraft assets/enemy-aircraft/helicopter-v1/helicopter.aircraft
```

The manifest registers all five distances for each pose. The original hardware
descriptor chooses the bank reflection and distance.
