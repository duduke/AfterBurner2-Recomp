# Sprite extraction

Export the sprite frame records from your own extracted After Burner II ROMs:

```sh
python3 tools/workflow.py run extract-sprites
# Or choose a new output folder (must be under this repository's build/):
python3 tools/assets/extract_sprites.py --rom-dir roms --output build/sprites-review
```

The default output is `build/sprites/mapping.json` and one indexed PNG per
frame under `build/sprites/sprites/`. Existing output directories are refused
to protect edits. Choose another folder for subsequent exports. No third-party
Python packages or game build are required. The extractor needs the two Sub CPU
chips and sixteen sprite chips listed in [HARDWARE](HARDWARE.md).
ROM-derived images and mappings stay under ignored `build/`; never commit them.

The current ROM produces **2,931 structural frame-record candidates**. This is
a catalogue of candidate records, including smaller LOD art and aliases; it is
not a count of distinct gameplay objects. Discovery scans aligned 16-byte
records in Sub ROM `$10000..$1FFFF`, checks dimensions, bank bits, pitch and
reserved words, and rejects fill/nonrecords. It does not prove every record is
reachable or find art referenced outside this region. The decoded fields come
from Sub `$7B8..$9C8` and the existing sprite renderer, rather than visual guesses.

PNG indices preserve pens 1–14; transparent pens 0 and 15 become index 0. The
PNG palette is a **grayscale preview**, not the game's colors. Real colors are
selected dynamically by each sprite request and palette RAM. Pen 14 is retained
as an opaque index for inspection; its runtime shadow/highlight effect requires
the compositor. Images use the record width and last-row plus one, without
trimming or scaling. Rows follow the hardware format in its forward,
positive-pitch orientation, including end-word markers and 16-bit address wrap.
Runtime flips, zoom, shadows, palette animation and compositing are not baked in.

Each mapping entry contains:

| Field | Meaning |
| --- | --- |
| `id`, `frame_address` | Stable Sub CPU record identity, e.g. `sub_016500` |
| `image` | Relative path from the mapping file to the PNG |
| `bank`, `offset_words`, `pitch_words` | Original hardware asset location; offsets/pitches count 32-bit words |
| `width`, `height` | Export extent before runtime scaling/flips |
| `vertical_flip_offset_words` | Record's original vertical-flip adjustment |
| `pens_sha256` | Hash of uncompressed exported pen indices, row-major |
| `label`, `replacement` | Empty string/null for artist annotations and future replacement paths |
| `lod_candidates` | Candidate IDs at the signed offsets from the ROM LOD table |

The root records the schema, source filenames/sizes/SHA-256 hashes, discovery
limits, transparency conventions and all 64 LOD offsets read from Sub `$9E4`.
LOD links are arithmetic address candidates: only the game's original request
pointer establishes a true frame family. Names, animation sequences and palette
assignments remain unverified. Replacement fields are preparation for asset
authoring; the application does not consume this mapping as a replacement pack.
A separate opt-in [HD player-aircraft pack](SPRITE_REPLACEMENT.md) maps all 22
flight roots and their LODs directly from the runtime ROM.

## Prepare references for other replacements

Capture the part of the game where the object draws, using original artwork.
Give each run a distinct CSV filename, such as the stage and encounter name.

```sh
mkdir -p build/sprites-authoring
./afterburner2 --stage 7 --frames 300 --sprite-log build/sprites-authoring/stage-7.csv
python3 tools/assets/prepare_sprite_review.py \
  --log build/sprites-authoring/stage-7.csv \
  --select sub_011530 --output build/sprites-authoring/review
```

Run `extract-sprites` first if `build/sprites/mapping.json` is missing. Use
`--mapping` to select a different extraction. Repeat `--log` to compare
encounters and `--select` to draft multiple reviewed frame IDs. Omit selection
to browse the whole captured set. Open `review.html` for the reference sheet.
`catalog.json` records dimensions, candidate LODs, observed palettes and the
first sampled board frame for each pair. It lists unmatched CSV rows separately.
The review tool refuses to overwrite an existing output directory.

`--sprite-log` records the first occurrence of each frame and palette using the
unique descriptor start after applying the published orientation. Clipped starts,
aliases and unpublished descriptors may be absent. A matching descriptor is
evidence of a submitted sprite, and its owner, final visibility and place in an
animation still need review. The existing `--stage-sprite-log` retains its
custom-stage range-based matching and also feeds the review tool.

The draft is a `sprites` fragment for a test custom stage. Supply original art
at the proposed paths and merge the entries into that stage's JSON. The draft
keeps the board palette and targets the selected frame only. Add other poses
explicitly after checking aliases and distance changes. Inspect any shadow or
translucent effect before replacing it. The custom-stage route quantizes art to
native sprite pens. The `sub_011530` enemy jet family also has an
[opt-in full-color HD loader](SPRITE_REPLACEMENT.md#hd-enemy-aircraft).
See [custom-stage sprite overrides](CUSTOM_STAGES.md#what-external-assets-can-do).

Validation:

```sh
python3 tools/workflow.py run test-sprite-extraction verify-sprite-extraction -j 4
python3 tools/workflow.py run oracle-video-rolls -j 4
```

The first target is ROM-free and part of `make test`. The second compares every
candidate's unscaled pens to the unchanged `HWSprites` renderer and rejects four
retained mutations (nibble order, end marker, row pitch, bank). Its reference
inputs/outputs remain under `build/oracle/sprite-extraction/`. The video oracle
independently checks the renderer against the retained MAME roll capture. This
validates pixel decoding, not candidate reachability, semantic labels or palette
assignment; it does not close whole-game fidelity acceptance.
