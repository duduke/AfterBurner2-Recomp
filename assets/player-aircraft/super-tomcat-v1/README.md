# F-14D Super Tomcat player-aircraft pack

Use the pack from the repository root:

```sh
./afterburner2 --player-aircraft assets/player-aircraft/super-tomcat-v1/super-tomcat.aircraft
```

The pack supplies level flight and the first gentle bank at the same pitch.
The renderer mirrors the bank for the opposite direction and uses the two
images across the matching ROM levels of detail. Other poses use the game's
original sprites. The renderer clips each pose to its native draw rectangle and
honors scene occlusion.

The level-flight art comes from the supplied Gemini-generated reference
sheet. The sprite extraction removes the sheet background and registers the
wing span and twin exhausts to the game's 120×47 reference frame. The gentle
bank uses the same drawing rotated 8° around the exhaust midpoint to keep the
markings, outlines and lighting consistent at the loader's first bank step.
Both sprites are 720×282 RGBA PNGs. The orange exhaust cores are painted into
the art. The engine draws its existing flames separately.

See the [player-aircraft format](../../../docs/SPRITE_REPLACEMENT.md) for
registration and renderer details.
