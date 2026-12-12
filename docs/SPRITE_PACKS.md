# Using and creating sprite packs

Open **Settings → Graphics → Sprite Replacements → Select Sprite Pack**.

- **HD Complete** loads the bundled [HD mapping](../assets/hd.spritepack) and enables every category, including all seven enemy aircraft families.
- **Browse…** on desktop opens one `.spritepack` file. Keep the file and its artwork together on disk. The game remembers the path.
- **Original** clears the replacement switches. Command-line aircraft overrides still apply for the current launch.

Return to **Sprite Replacements → Advanced** to turn individual categories off or back on. For example, select HD Complete and switch **Helicopters** and **Gameplay HUD** to Original. Other jets and targeting artwork stay enabled. Switches survive a restart. Selecting the pack again restores every category it provides and reloads the files. Existing individual preferences remain available until you choose a pack.

Android includes HD Complete and Advanced. Browsing external pack folders is currently a desktop feature.

## Make a player pack in five minutes

1. Create a folder named `Blue Flight` somewhere writable. Copy the entire `assets/player-aircraft/antigravity-f14-v1` folder into it. Rename that copy to `jet`.
2. Create a plain text file named `Blue Flight.spritepack` in the outer folder. Check that your editor has not added a second extension such as `.txt`.

   ```text
   sprite-pack 1
   player "jet/antigravity-f14.aircraft"
   ```

3. Edit a copy of the art in `jet/pose-100a0.png` for level flight. Save the edited PNG at that filename, keeping its transparent background, dimensions and alignment. Leave the other images in place.
4. Choose **Browse…** and open `Blue Flight.spritepack`. Verify your change in level flight, then bank both ways. This example replaces only the player. To keep the rest of the HD set, copy the full `assets` directory to a writable location and edit its `hd.spritepack` instead.
5. To share your work, distribute the outer folder with its relative layout intact. Recipients should extract it before selecting the file. Include only material you have permission to distribute. Never include ROMs or game captures.

For a working example with two categories, open [flight-demo.spritepack](../assets/flight-demo.spritepack) directly from the desktop file picker. It uses the player and both flame phases.

## How mapping files work

The first non-comment line is `sprite-pack 1`. Each following line has a category key and a path in double quotes. Use forward slashes. Paths start in the mapping file's directory and must stay inside it, including through symlinks. Blank lines and lines starting with `#` are ignored. A mapping can contain up to 128 entries in 64 KiB of UTF-8 text.

A pack enables the categories it lists. Omit a category to leave its original artwork in use. Repeat a scene category for each distinct manifest it needs. Use only one player manifest, one file per atlas key and one folder per environment key. The complete mapping is the reference for the exact filenames.

| Key | What to supply |
| --- | --- |
| `player` | One player `.aircraft` manifest |
| `sub-011530`, `sub-01e7e0` | Tail-view and head-on jets respectively |
| `sub-01e5b0`, `sub-018af0`, `sub-019a40`, `sub-019cc0` | Additional jet families, one key per family |
| `sub-018000` | Helicopters |
| `ground`, `service`, `tanker`, `carrier` | Ground targets, service vehicles and crew, tanker, carrier |
| `scenery` | One or more foliage, building or terrain manifests |
| `missiles`, `explosions`, `flames`, `vulcan` | Effect manifests. Keep both flame phases together |
| `damage` | Player damage manifests, including the separate debris files |
| `targeting` | Standalone targeting manifests, including flash variants |
| `target-lock` | Alternate targeting manifest used when Gameplay HUD is on. Include this to avoid duplicate radar registrations when using the bundled targeting files |
| `hud` and `hud-atlas` | Radar marker manifests and a gameplay tile PNG. Include both keys |
| `overlays`, `text-atlas`, `scoreboard-atlas` | Overlay manifests and the two arcade tile PNGs. Include all three keys |
| `horizon` | Folder containing `horizon.png`, `road.png`, `sky.png` and optional `distant-clouds.png` |
| `shadows` | Folder of 15 black masks with transparency, named by frame ID |

## Registering new images

The mapping chooses manifests. Each `.aircraft` manifest associates frame IDs with image files, dimensions, placement and optional palette, nozzle and level-of-detail (LOD) data. Start with the corresponding bundled manifest so you retain the correct frame IDs. Image paths are relative to **that manifest**, even if it is inside a subfolder.

```text
aircraft-pack 1
pose 0x10000 "pose-10000.png" 0 0 1440 564 120 47 720 282 60 23 13.2 13.2
nozzle 0x10000 "left" 590 258 43 27.5
nozzle 0x10000 "right" 846 258 78.59 27.59
align-exhaust 0x10000
```

After the filename, the numbers give the image rectangle (x, y, width, height), native frame size, image pivot, native pivot and image pixels per native unit on each axis. In this example, image point (720, 282) lands at native point (60, 23). If you double the image resolution, double the image rectangle, image pivot, image nozzle coordinates and both scale values. Keep native coordinates and frame IDs unchanged.

- Use transparent PNGs with some visible pixels. Keep each image at or below 4096 × 4096. A manifest supports up to 64 poses. Use separate manifests for larger scene groups.
- Preserve the unmirrored orientation. Test both directions and near and distant views. Move the first two coordinates on each nozzle line if the painted engine centers move.
- Use the bundled tile atlases as templates. Each atlas is a 16-column by 32-row grid of square tiles. Red stores palette pen indices 1–7 on visible pixels and alpha stores coverage. Retain the other channels for shading. Preserve the scoreboard's 98 visible cells and transparent spacer at 0x20.
- Keep the dimensions, channels and filenames of the supplied environment art and shadow masks. For additional registration examples, see the [sprite format reference](https://github.com/duduke/AfterBurner2-Recomp/blob/main/docs/SPRITE_REPLACEMENT.md).

## Troubleshooting

**Invalid Sprite Pack** means the mapping could not be read. Check the header, spelling, path case, missing files and required atlas groups. **Sprite Pack Unavailable** can indicate a malformed manifest, duplicate frame and palette, unsupported frame, bad image or texture budget limit. Launch from a terminal for the specific loader error. A failed menu selection keeps the previous pack active.

If an edit does not appear, use Browse again to reload the file, check Advanced and confirm that no `--player-aircraft` or `--enemy-aircraft` override is active. A moved pack must be selected at its new location. Test a small pack first on devices with limited memory.
