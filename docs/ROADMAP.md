# Roadmap

Updated **2026-12-20**. After Burner II is playable through all 23 stages.
A manual Normal / three-ship clear and a separate Easy / 99-credit recording
cover natural progression. A recorded standard single-credit clear and
continuous whole-credit MAME comparison remain the primary fidelity gates.
See the [fidelity plan](FIDELITY_PLAN.md).

[Preview 14 Arcade Plus](ARCADE_PLUS.md) adds Stage 1 Time Attack, one-life
Survival and playback of local cold-boot recordings. The Preview 14 release combines Arcade Plus with Preview 13 Living Skies
and the Preview 12 features.

**Preview 12 on main** adds [six custom missions](CUSTOM_STAGES.md#custom-missions-and-campaign)
with briefings, results, medals, local records and a linked campaign.
[Smooth Flight](ENHANCEMENT_PLAN.md#smooth-flight) adds graphics profiles, selectable rates and interpolation for tracked HD objects.
Eight packs now use [updated object artwork](CUSTOM_STAGES.md#custom-object-artwork).
Manual balance review and platform playtesting remain open.
The pitch 4 HD poses now match the pitch 3 [palette](ENGINE_NOTES.md#pitch-4-flight-colors) and [wing sweep](ENGINE_NOTES.md#pitch-4-wing-sweep).

[Preview 11](https://github.com/duduke/AfterBurner2-Recomp/releases/tag/v0.1.0-preview.11)
adds HD Complete selection, custom sprite mappings, updated F-14 art and
faster Advanced switches. The
[Preview 8 release](https://github.com/duduke/AfterBurner2-Recomp/releases/tag/v0.1.0-preview.8)
provides the Linux ARM64 download.

See the [HD Complete performance pass](ENGINE_NOTES.md#preview-11-hd-complete-performance-pass)
for the Mac resolution sweep and Android menu timings. Physical Android
graphics memory and sustained 4K pacing remain follow-up checks.

## Preview milestones

Status reviewed **2026-12-21**. Preview 16 adds spatial audio and carrier approaches. Later targets are
proposals. Arcade fidelity work continues alongside every preview.

| Release | Theme | Status and next decision |
| --- | --- | --- |
| 11 | HD Complete and smoother startup | **Published.** [Release notes](RELEASE_NOTES.md) and [measurements](ENGINE_NOTES.md#preview-11-hd-complete-performance-pass) |
| 12 | Custom Missions | **Scripted coverage complete.** Review the six missions as one campaign with human players. |
| 12 | Smooth Flight | **Implemented locally.** [Motion, pacing and presets](ENHANCEMENT_PLAN.md#smooth-flight) need hardware qualification. |
| 13 | Living Skies | **Included in Preview 14.** [Optional atmospheric layers](SPRITE_REPLACEMENT.md#living-skies) and roll-aware lighting. |
| 14 | Arcade Plus | **Included in Preview 14.** [Time Attack, Survival and replay playback](ARCADE_PLUS.md). |
| 15 | Ocean and F-14 | **Published and closed.** [Rolling sea, horizon smoothing and aircraft effects](RELEASE_NOTES.md). The later sea conditions are on main for the next release. |
| 16 | Spatial audio | **[Preview 16](RELEASE_NOTES.md).** [Five presets, flight effects, environmental acoustics and dynamic mixing](SPATIAL_AUDIO_PLAN.md#preview-16-flight-sound). [Carrier approach instruments and controls](CUSTOM_STAGES.md#carrier-approach-instruments) passed the Stage 23 and custom recovery checks. Physical listening and platform checks remain open. |
| Future | Platform optimization and compatibility | **Proposed.** Tune handheld performance, controls and distribution on real devices. |
| 1.0 | Fidelity and stability | **Open.** Close the acceptance items below and the [fidelity plan](FIDELITY_PLAN.md). |

### Completed through Preview 11

- [x] Make all 23 arcade stages playable and provide Practice, Shuffle and custom stage loading.
- [x] Deliver optional widescreen and HD aircraft, scenery, horizon, effects, HUD and overlays. Preserve the original SEGA footer.
- [x] Add HD Complete, per-group Advanced switches and desktop custom mapping files with a [sprite pack guide](SPRITE_REPLACEMENT.md).
- [x] Revise F-14 flight, damage and tumble poses and align the flames during steep banks.
- [x] Prepare Mac textures before playback and reuse unchanged scene uploads during Advanced edits. Measure 1080p, 1440p and 4K targets on the M1 Pro.
- [x] Provide the optional FPS and detailed performance overlay through F3 or Settings → Diagnostics → Performance.
- [x] Publish Apple Silicon, Android ARM64, Windows x64 and Linux x86-64 / Steam Deck builds. Windows remains unsigned.

### Preview 12 mission progress

Checked items here describe the **unreleased development build**. The
[Preview 11 catalog](https://github.com/duduke/AfterBurner2-Recomp/blob/v0.1.0-preview.11/docs/CUSTOM_STAGES.md#bundled-stages-by-completion-status)
had eight scripted sequence clears, two objective clears, one landing
assessment and eight unverified completions. The development count is now
**8 sequence clears + 6 objective clears + 5 standalone exits = 19 stages**.

- [x] Implement briefings, success and failure screens, medal grades, local personal bests, retry, restart and a linked campaign.
- [x] Clear Night Raid, Naval Assault, Storm Front, Urban Trench, Leviathan and Carrier Recovery in separate scripted Mac runs. Carrier Recovery includes a trap, rearm and launch. A missed deck also exercised failure.
- [ ] Record an uninterrupted human campaign clear. Review deadlines, Leviathan balance, failure and retry paths, landing grades and controller feel across platforms.
- [x] Verify completion of Canyon Combat, Twilight Trench Run, Iron Trench, Sunset Strike and Player Runway Landing. Keep the [stage catalog](CUSTOM_STAGES.md#bundled-stages-by-completion-status) current.

### Preview 12 Smooth Flight

- [x] Carry forward the Preview 11 FPS and detailed performance views.
- [x] Separate 60, 90 and 120 Hz presentation requests from resolution and arcade timing.
- [x] Track HD aircraft, scenery and moving effects across completed frames.
- [x] Add Arcade, HD, HD Smooth, Ultra, Steam Deck and Custom graphics presets.
- [x] Bound software reflection caching and reuse HD uploads across compatible presets.
- [x] Recheck 1440p pacing and 4K audio on the M1 Pro after parallel shading and large-display buffering. [Follow-up measurements](ENGINE_NOTES.md#mac-pacing-and-audio-follow-up)
- [ ] Qualify sustained 4K scanout, physical input latency, Steam Deck thermals and battery use. See [Mac results](ENGINE_NOTES.md#preview-12-smooth-flight).

### Preview 13 Living Skies

- [x] Add independent cloud, haze, storm, ripple and reflection controls plus original, sunset and night lighting.
- [x] Drive atmospheric motion from completed board frames. Keep the original look as the default and preserve keyed custom skies.
- [x] Check Stage 1 banks and [measure Stages 18 and 22 on Mac](ENGINE_NOTES.md#mac-flight-measurements).
- [x] Restore the HD Stage 18 foreground missile and [trace frame intervals on Mac](ENGINE_NOTES.md#stage-18-missile-and-frame-pacing).
- [ ] Review the effects across all stages, including land-to-water transitions and custom backdrops.
- [x] Add and check optional engine heat distortion, smoke persistence, wing condensation, explosion lighting and camera vibration in flight.

### Preview 14 Arcade Plus

- [x] Compare Stage 1 Time Attack runs by board frame with separate local bests for each ruleset and DIP configuration.
- [x] Browse and replay cold-boot AB2PHYS1 recordings with ROM and input checks.
- [x] Add one-life Survival with rising score targets every 20 seconds.
- [x] Launch the offline [stage editor](CUSTOM_STAGES.md#stage-editor) from Custom Stage, edit timelines and scenery, and load saved JSON in the game.
- [ ] Playtest Survival targets and check replay selection on handheld hardware.

### Before 1.0

- [ ] Record a standard single-credit clear from cold boot and complete continuous whole-game MAME comparison.
- [ ] Close remaining collision, reset, high-score and persistence paths in the [acceptance queue](#next-acceptance-tasks).
- [ ] Audit HD transitions over a full playthrough and complete custom-stage playtesting.
- [ ] Measure sustained maximum-load pacing, memory, latency and audio stability, including physical 4K output.
- [ ] Validate physical Steam Deck, Windows, Linux and Android devices. Resolve [Windows signing and distribution](WINDOWS_SIGNING.md).

## Summarized roadmap

| Priority | Workstream | Next outcome |
| --- | --- | --- |
| 1 | [Arcade fidelity](FIDELITY_PLAN.md) | Record standard single-credit completion; extend continuous MAME CPU/device/RGB/audio and remaining lifecycle coverage |
| 2 | [Widescreen](WIDESCREEN_PLAN.md) | Extend shared-renderer performance and controller/scene audits; retain snapshot comparisons and sustained 16:9/16:10/21:9 checks and separate physical ultrawide acceptance |
| 3 | [Controls/feedback](HAPTICS_PLAN.md) and [audio](SPATIAL_AUDIO_PLAN.md) | Windows/Linux hardware acceptance, HOTAS calibration, physical speaker/HRTF tests and remaining sound classification; [object-based HRTF](SPATIAL_AUDIO_PLAN.md#object-based-hrtf-planned), with rendering implemented for supported sources; positive natural flybys, additional families and listening remain |
| 4 | Performance and distribution | Measure peak-load pacing/latency; establish additional GPU/platform and macOS packaging compatibility; [Android / Android TV port and real-device ADB testing](#android--android-tv-port-initial-implementation); [Linux x86-64 / ARM64 builds and remote testing](#linux-x86-64--arm64-builds-and-remote-testing) |
| 5 | [Display and assets](ENHANCEMENT_PLAN.md#display-and-assets) | Review registration and transitions for the [22-pose HD flight pack](SPRITE_REPLACEMENT.md) and measure 120 Hz scanout and latency on physical displays |
| 6 | [Gameplay extensions](ENHANCEMENT_PLAN.md#gameplay-and-content) | Playtest the six-mission campaign and remaining [custom stages](CUSTOM_STAGES.md#bundled-stages-by-completion-status). Evaluate local Time Attack |

This is a work order, not a schedule. Enhancements can proceed alongside fidelity
work; a feature release does not close whole-game or platform acceptance.
See [suggested next increments](ENHANCEMENT_PLAN.md#suggested-next-increments)
for concrete projects and [Engine Notes](ENGINE_NOTES.md) for dated evidence.

## Working on the remaining tasks (read this first)

These instructions are for anyone picking up the next task, including AI
assistants. The goal is gameplay **identical** to the arcade ROM, so the
bar is "matches MAME byte-for-byte", not "looks right".

**Where things are**

- [`docs/HARDWARE.md`](HARDWARE.md): the X-Board hardware, from MAME's
  `segaxbd.cpp` and the `segaic16` chips.
- [`docs/ENGINE_NOTES.md`](ENGINE_NOTES.md): what's known about the 68000
  game code (addresses, RAM layout, routines), and the write-up of each
  verified port. Read "Oracle testing", "Sub CPU road generator" and
  "Video oracle" before starting.
- `src/main/engine/subbus.*`, `osubsprites.*`, `osubroad.*`: the
  reference examples of a verified port. Copy their structure.
- `tests/oracle_*.cpp` and `tools/oracle/*.lua`: the matching tests and
  MAME capture scripts. Copy these too.
- `docs/STAGE1_FIDELITY.md`: the retained historical reconstruction tests;
  these do not drive the live application.

**Rules**

1. **Never invent behaviour.** Every number, table, timing and branch
   comes from the ROM disassembly. If something isn't understood yet, leave
   it unported and say so; don't fill the gap with a plausible guess. The
   historical Stage 1 reconstruction is retained only for regression checks;
   do not use its guessed rules to fill gaps in the live translated game.
2. **Translate instruction by instruction**, keeping the arcade's memory
   layout: the ported code reads and writes the same addresses through a
   bus object (`SubBus` and `MainBus`). Comment each block
   with the ROM address it came from. Refactoring into readable code comes
   later, once a test pins the behaviour.
3. **Every port gets an oracle test before it's wired into the game.** A
   Lua script captures the state before and the writes after the routine
   in MAME, and a C++ test replays the "before" state through the port and
   compares. Report results as "N of M identical, K skipped (reason)".
4. **Prove each new or changed oracle can fail.** Run relevant deliberate
   mutations against a passing baseline before accepting the port or test
   change. Retain earlier mutations; use the validation cadence below rather
   than rebuilding every unchanged mutant during each edit. Check coverage
   too: a path the capture never exercised is unverified, and must be listed
   as such in `ENGINE_NOTES.md`.
5. **Never commit ROM data or captures.** ROMs live in `roms/`, captures in
   `build/oracle/`; both are gitignored. Don't paste ROM bytes or large
   tables into source files either: read them from the ROM at runtime.
6. **Keep the docs current**: tick roadmap items off with their results,
   and add what you learned to `ENGINE_NOTES.md`.
7. **Validate the affected functionality.** Daily development and presentation,
   UI, packaging and documentation work use the main-functionality checks below.
   At the user's explicit direction (2026-11-05), run the complete gate only
   when the change affects native execution or emulated hardware behavior. Retain all fixtures, comparisons and mutations;
   a main-functionality pass is not whole-host fidelity acceptance.

**Validation cadence**

| Change or gate | Required validation |
| --- | --- |
| Documentation only | `git diff --check`; inspect changed links, commands and policy consistency. |
| Daily work, non-engine merges and releases | Run `python3 tools/workflow.py run main` plus checks for affected functionality and relevant build/smoke. Releases also verify the extracted package, notices, source identity and platform launches. No automatic full oracle/mutation run. |
| Presentation, input, playback or UI changes | Main profile plus affected geometry, image/audio, lifecycle or platform checks. Verify changed comparison gates against a passing baseline and relevant deliberate mutations. |
| Haptics, presentation audio metadata, and read-only presentation observers/hooks (including in GameSession or engine headers) | Main profile, affected cue/sequence and motor/mixer/lifecycle checks, and relevant build/smoke. New or changed native cue interpretation needs focused independent MAME coverage, relevant rejected mutations, and paired native RGB/PCM/time checks for the affected path. No automatic `required`, `oracle-test`, or unrelated CPU/device mutation run. |
| Changes affecting native execution or emulated hardware behavior: CPU/flags/timing, bus, scheduler, emulated devices, native game logic, literal ports, or generators that alter that execution/behavior | Complete `required` profile (`test`, `verify-stage1`, `oracle-test`) with all retained mutations; independent MAME baselines, relevant operand/branch coverage and affected natural recordings. Engine acceptance milestones also run supplemental `full` and applicable complete natural recordings. |
| New or changed literal ports, fixtures or comparison gates | Relevant independent MAME baselines, coverage and rejected mutations before wiring/acceptance. Recovery ports retain/replay the complete corpus with its manifest/branch gate. The complete gate applies only if the change also affects native execution or emulated hardware behavior. |

**Full-gate trigger: only changes affecting native execution or emulated hardware
behavior.** This is the user's explicit testing preference. Editing an engine
header, a fixture, a comparison gate, or instrumentation is not sufficient by
itself. Test-only changes still require their focused baselines, coverage and
rejected mutations; they do not independently trigger the whole suite.

Classify changes by their effect, not their directory, filename, or use of a
trace callback. Reading existing game state, adding passive cue/ownership metadata,
and tuning rumble or presentation playback do not count as core engine changes
when they leave CPU execution, emulated bus/device state, native game logic,
clocks and exported native PCM unchanged. The stage-23 landing rumble correction
falls in this presentation-observer category. Its full-gate runs are retained as
historical evidence, not a precedent requiring them for future haptic work.
If a task also changes execution, scheduling, bus/device behavior or native
logic, the core engine row still applies to that change.

There is no merge-count, release, milestone, or file-location trigger for full
oracle/mutation testing. Only a change affecting native execution or emulated
hardware behavior triggers it; other work uses the main profile and affected
checks (documentation-only work uses inspection).

Reuse an earlier pass only while its relevant sources and transitive
dependencies, compiler/options, fixtures, capture probe and comparison/mutation
harness are unchanged. Cite its log and scope explicitly; do not present it
as a new run or carry it across an affected change. A failure requires repair
and rerunning the failed gate and dependent checks. When an engine change requires a complete run, a focused
repair does not replace that gate. Existing tools do not implement automatic result caching.

The current `oracle-test` includes all retained mutation checks, so the full
regression gates above still execute them. Selective mutations are for focused
work; splitting the full regression and mutation commands or adding validated
hash-based caching is separate tooling work. Never delete fixtures, weaken
comparisons or skip unexplained failures to meet this cadence.

**Commands** (from the repository root)

```bash
make -j4                    # build the game: ./afterburner2
python3 tools/workflow.py run main  # daily main functionality (needs roms/)
make test                   # retained ROM-free suite
make verify-stage1          # Stage 1 integration suite (needs roms/)
make oracle-capture         # record MAME reference captures into build/oracle/
make oracle-test            # check the ports against those captures

# Disassemble: build a flat CPU image, then a linear listing of a range
python3 tools/build_rom_image.py maincpu "$TMPDIR/main.bin"    # or subcpu
python3 tools/m68k_disasm.py "$TMPDIR/main.bin" 144A2 14820
```

`make oracle-capture` needs a MAME binary and the `aburner2` ROM set: set
`MAME=` and `ROMPATH=` (defaults are in `tools/oracle/capture.sh`). The
scripts were written for MAME 0.287. The disassembler is linear and
deliberately incomplete: "unknown opcode" on a real execution path means
the decoder needs extending; in a data table it's expected.

**Oracle lessons learned (avoid repeating them)**

- Compare **write sets**, not whole RAM snapshots: log only the CPU under
  test's own writes (filter on `CURPC`), so the other CPU's concurrent
  writes can't cause false failures. A record is a race, and is skipped,
  only if the other CPU changed a byte the port actually read.
- Exclude stack areas: exception frames are pushed while the PC still
  points at the interrupted instruction, so no PC filter catches them.
- Keep Lua tap handles in global variables, or they get garbage-collected
  and silently stop firing. `screen:vpos()` isn't available; derive scan
  lines from `manager.machine.time` (64 us per line).
- In a frame notifier, `screen:pixels()` is the image drawn from the state
  at the *previous* notifier, converted through the *current* palette.
- For IRQ mask fixtures, execute a real SR-writing instruction. MAME's
  debugger SR setter does not update pending interrupt selection.
- Start each MAME run with fresh NVRAM and config (`capture.sh` does), or
  boot isn't deterministic.
- The game logic runs at 30 Hz with an interpolated sprite list on the
  in-between frames. Don't port anything at 60 Hz.

## Current checkpoint

| Scope | Status and evidence |
| --- | --- |
| Published packages | Preview 11 covers Apple Silicon / macOS 26+, Android ARM64, Linux x86-64 / Steam Deck and the unsigned experimental Windows x64 base. The Windows artwork and stages are available as a separate ZIP. Preview 8 provides the Linux ARM64 download. Trusted Windows signing and broader physical device acceptance remain open. [Release notes](RELEASE_NOTES.md) · [Windows signing](WINDOWS_SIGNING.md) |
| GitHub `main` | Arcade, Practice and Shuffle, integrated rendering, Original / 16:9 / 16:10 / 21:9, GPU sprite filters, HUD/CRT, calibration, and platform-dependent haptics and spatial audio. Custom stages, external packs, interactive rearm, tanker discovery and Android's revised weapon layout are also on `main`. The real-ROM custom-stage regression passed. [Custom-stage catalog](CUSTOM_STAGES.md#bundled-stages-by-completion-status) · [Tanker regression](ENGINE_NOTES.md#tanker-stage-discovery-2026-11-29) |
| Source | The bundled HD F-14 uses the detailed Antigravity art for 22 flight poses, mirrored banks, post-crash recovery, carrier launch and refueling. Checks covered all 275 flight pose/LOD combinations, 75 carrier pose/LOD/palette combinations and a 3,000-frame native replay. [Aircraft pack](SPRITE_REPLACEMENT.md) · [Validation](ENGINE_NOTES.md#detailed-f-14-during-carrier-launch-2026-12-11) |
| Source | The opt-in HD enemy pack covers all 35 `sub_011530` poses, mirrored banks and five distance records per pose. Real-ROM flight and focused presentation checks passed on the Mac software renderer. [Enemy pack](SPRITE_REPLACEMENT.md#hd-enemy-aircraft) · [Validation](ENGINE_NOTES.md#hd-enemy-aircraft-for-sub_011530-2026-12-03) |
| Source | The Stage 1 head-on HD pack covers seven `sub_01e7e0` poses, mirrored banks and five distance records per pose. [Pack and verification](SPRITE_REPLACEMENT.md#hd-enemy-aircraft) |
| Source | The four remaining fixed-wing enemy packs cover 65 poses and all 325 distance records, with mirrored banks. All four were exercised in real-ROM flight on the Mac software renderer. [Pack launch examples](SPRITE_REPLACEMENT.md#hd-enemy-aircraft) |
| Source | The helicopter HD pack covers 20 `sub_018000` poses and five distance records per pose. Graphics settings can select the HD F-14 and one enemy pack. Stage 18 flight and focused checks passed on the Mac software renderer. [Sprite replacements](SPRITE_REPLACEMENT.md#sprite-replacements-submenu) |
| Source | HD ground targets cover 11 families and 55 distance records, with an independent Sprite Replacements toggle. Mac real-ROM flights in Stages 5, 8, 13 and 17 exercised all 11 families. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-ground-targets) |
| Source | The HD missile and explosion packs register 395 frames. Revised art passed Mac real-ROM flights in Stages 2, 5 and 7, with original missile shadow pixels verified. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-missiles-and-explosions) |
| Source | Independent tanker and carrier HD toggles cover 12 tanker records and five carrier distance records. The HD F-14 also covers the player airframe's three alternate refueling palettes. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-tanker-and-carrier) |
| Source | The HD ground-service pack registers 60 crew and vehicle records with an independent toggle. It includes the revised chase car and racing motorcycle. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-ground-service) |
| Source | The Scenery toggle covers 29 tree, foliage and architecture families, including 131 banks and 655 distance records. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-trees-and-buildings) |
| Source | The remaining scenery pack adds 14 terrain and atmospheric families with 230 frame registrations under the existing Scenery toggle. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-terrain-and-atmospheric-scenery) |
| Source | The HD afterburner pack registers 90 distinct exhaust frame IDs under an independent toggle. The renderer check exercises both flame phases, mirrored banks, and all five LODs. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-afterburner-flames) |
| Source | The HD Vulcan tracer and targeting packs add 32 ROM frame registrations and independent Sprite Replacements toggles, with original shadow ownership preserved. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-vulcan-tracers-and-targeting-sprites) |
| Source | The optional HD F-14 damage and crash pack covers 265 player-only airframe frames and 20 detached metal overlays, including mirrored banks and all five distance records. Real-ROM replays verified HD crash effects at the clipped viewport edge. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-f-14-damage-and-crash) · [Replay results](ENGINE_NOTES.md#hd-crash-effects-at-the-viewport-edge-2026-12-12) |
| Source | Rolling Horizon adds palette-aware haze and distant clouds. Cast Shadows uses 15 HD ground-projected masks. [Sprite replacements](SPRITE_REPLACEMENT.md#detailed-rolling-horizon-and-cast-shadows) |
| Source | Arcade Overlays covers 123 sprite frames, 218 text tiles, and 98 attract-scoreboard tiles plus the blank spacer. [Sprite replacements](SPRITE_REPLACEMENT.md#hd-arcade-overlays) |
| Source | Gameplay HUD covers 55 instrument tiles, including the four STAGE label tiles, and all 18 moving radar marker frames in both flash palettes. [Gameplay HUD](SPRITE_REPLACEMENT.md#hd-gameplay-hud) |
| Source | Optional 60/90/120 Hz presentation interpolates the camera, player and tracked HD objects on the fixed arcade clock. Physical scanout and latency remain open. [Mac validation](ENGINE_NOTES.md#camera-and-aircraft-interpolation-at-1440p-2026-11-30) |
| Platform acceptance | Sustained peak-load work remains open across platforms. The Android touch change passed host checks and ARM64 APK packaging; physical review of the new layout remains open. Linux VM checks remain bounded and Windows signed-package acceptance is pending. [Android](ANDROID.md) · [Linux](LINUX.md) · [Windows performance](WINDOWS_PERFORMANCE.md) |

Dated implementation details, including layered haptics, object audio and the
corrected-ground default, are retained in [Engine Notes](ENGINE_NOTES.md).

## Next acceptance tasks

On 2026-10-15, the user reported finishing the game from start to finish on
macOS with the saved Normal / three-ship configuration and current enhancements.
See [the manual completion settings](ENGINE_NOTES.md#user-reported-macos-completion-2026-10-15).
This supplies manual completion evidence; an input recording and independent
whole-credit comparison remain outstanding.

1. **Standard single-credit completion.** Record a successful default three-ship
   run from cold boot with Interactive Rearm off for the arcade baseline.
   Preserve the declared settings and physical inputs. The Easy / 99-credit
   recording already covers natural progression and the named transitions.
2. **Remaining transition paths:** the default failure, continue and scoring
   recordings pass. Extend collision-cause, high-score name entry, NVRAM
   persistence and alternate carrier/lifecycle coverage, reporting actual
   states/actions rather than assuming requested inputs succeeded.
3. **Close newly exposed instruction paths:** translate from ROM, add
   independent MAME fixtures and rejected mutations, preserve older coverage,
   then repeat the affected gameplay and required regression gates.
4. **Whole-credit comparison:** extend the passive MAME oracle to the same
   sustained physical-input runs; compare CPU/bus, device, RGB and audio state
   without supplied execution or replacement state.
5. **Configuration and lifecycle coverage:** test alternate DIP settings,
   additional operands/branch outcomes, and hardware reset/suspend paths.
6. **Sustained performance:** measure representative and peak-load stages with
   rendering, audio and presentation active. Optimization must preserve update
   order and observed behavior; finite benchmarks do not guarantee 60 fps.

Enhancements can be developed alongside this work using the contracts in
[ENHANCEMENT_ARCHITECTURE.md](ENHANCEMENT_ARCHITECTURE.md). Keep an original
mode as the regression reference; new features do not close full-game coverage.

Practice and Shuffle are implemented; complete Practice entry-state fidelity,
Time Attack and natural whole-credit acceptance remain open. Retained Shuffle
MAME comparisons cover 100,000 frame observations across all stages, ending,
ranking and attract. See [Practice](PRACTICE_MODE.md), [Shuffle](SHUFFLE_MODE.md)
and their linked evidence for exact finite scope.

<a name="object-based-spatial-audio-planned"></a>
## Object-based spatial audio

Experimental rendering is implemented for supported sources (5 November 2026).
Owned FM/PCM contributions use a bounded 24-direction grid per chip, with causal
movement carried in queued samples. Native PCM, sound triggers and clock/device
behavior stay unchanged. Player missiles, firing aircraft and target-lock
attachments have natural ownership/trajectory evidence; world explosion
coordinates have independent directed MAME projection witnesses.

Natural FM/PCM coverage passes across 8,000- and 12,000-frame recordings, with
paired native RGB/PCM/time and production loopback comparisons. The 12,000-frame
recording observes 355 real flyby comparisons and zero eligible unsigned depth
conditions. Positive natural `$6E/$6F` remains open; no command or engine loop is
invented to fill it. Remaining work includes additional typed families,
verified pursuer/voice contracts, listening and physical platform acceptance.
See [rendering evidence](ENGINE_NOTES.md#playback-aligned-object-hrtf-rendering-2026-11-05)
and the [spatial audio plan](SPATIAL_AUDIO_PLAN.md#object-based-hrtf-planned).

## Android / Android TV port (initial implementation)

2026-11-07: Android music and shader ZIP imports now copy selected provider files
into private libraries. Host import/menu/lifecycle checks and ARM64 packaging
are recorded in [the import record](ENGINE_NOTES.md#android-content-imports-2026-11-07).
External Slang playback remains unavailable on Android; physical provider and
phone/TV import acceptance remain open.

2026-11-02 TCL TV check: wireless ADB pairing/connection succeeded, but the
Android 14 G08 OS supports only 32-bit ARM and rejects the ARM64 Preview 6 APK
with `INSTALL_FAILED_NO_MATCHING_ABIS`. Add and validate `armeabi-v7a` packaging
before gameplay testing on that device; TV acceptance remains open. See the
[compatibility record](ENGINE_NOTES.md#tcl-android-tv-abi-compatibility-check-2026-11-02).

The shared C++/SDL3 host has ARM64 packaging, phone/tablet multi-touch controls,
TV launcher integration, controller/remote menus and private ROM ZIP import.
The first SM-S908E / Android 16 smoke covered import, relaunch, touch Stage 1
entry and Home/surface-loss/resume. See [Android build and device acceptance](ANDROID.md).

- [x] Set up a working JDK, Android SDK/NDK, Gradle and ADB; pin build toolchain
  and dependency versions and document reproducible macOS build/install commands
  (`tools/android.py`; platform-tools is a rolling host-only deployment package).
- [x] Add Android activity/manifest and native shared-library packaging through
  SDL3/CMake; package required notices without ROMs or captures. ARM64 APK
  cross-build and manifest/signature/16 KiB packaging checks pass; see the
  [1 November implementation record](ENGINE_NOTES.md#android-host-and-touch-controls-2026-11-01).
- [x] Add handheld multi-touch steering, throttle, weapons, coin/start and menu
  controls, including a spring-centered throttle slider, round top-center buttons
  and a gamepad-style joystick, plus a Hide/Show toggle beside Menu. The
  November 29 layout places GUN and MSL above the throttle and passed the
  host adapter regression, 11 mutations and ARM64 APK packaging.
- [x] Add private ROM import, app storage, saved settings, Back navigation,
  pause/resume and renderer reset recovery.
- [x] Add Android TV launcher and manifest support for controller/remote use.
- [x] Add Android ARM64 cooperative CPU continuations. On the SM-S908E,
  the 7,200-frame comparison improved from 53.33 to 59.63 FPS at the same
  59.637 Hz arcade cadence. Device continuation checks and independent
  121-frame cold and 781-frame expanded MAME replays passed.
  See the [Android optimization record](ENGINE_NOTES.md#android-arm64-cooperative-performance-2026-11-01).
- [ ] Validate the current touch layout on physical phones and tablets,
  including cutouts, simultaneous controls and reach. Extend storage,
  high-score/NVRAM, audio interruption and surface recreation checks.
- [ ] On a compatible TV, verify startup, ROM import, all menus with only a
  controller/remote, gameplay mapping and controller reconnect.
- [ ] When the user provides ADB access to a real device, install and launch
  builds, collect logs/screenshots and run repeatable startup, storage, lifecycle,
  input and gameplay checks. Record device model, Android version, ABI, GPU,
  build identity and exact test scope; phone and TV acceptance remain separate.
- [ ] Run device-side deterministic replays against independent MAME references
  for CPU/bus/device, RGB and audio observations. Follow the validation cadence
  above, reserving full regression and retained mutations for engine changes;
  platform-only acceptance uses main functionality and affected device checks.
- [ ] Measure sustained representative and peak-load gameplay on target hardware,
  including frame pacing, thermal throttling and audio stability. Obtain user
  checks of controller feel, perceived latency, listening quality and TV display
  behavior; ADB checks alone do not close physical hardware acceptance.

Record implementation and device evidence in ENGINE_NOTES as work proceeds.
Lower-cost TV performance, optional shaders/spatial audio and broader device/ABI
support remain unverified until measured on the corresponding hardware.

## Linux x86-64 / ARM64 builds and remote testing

Preview 8 includes separate ROM-free x86-64 and ARM64 packages with the shared
C++/SDL3 engine, matching source companions and checksums. In the initial
Preview 7 validation, the Ubuntu 26.04.1 VMware x86-64 build targeted Valve's
sniper SDK / glibc 2.31. The Debian forky QEMU ARM64 build targeted a pinned
Debian 12 SDK / glibc 2.36. Both passed the complete main profile, continuation and ROM startup
checks, extracted SDK/host/X11/Wayland launches, and an independent MAME cold
replay: **121 of 121 frames identical, 0 skipped per architecture**.
These are finite architecture-native VM checks, not bare hardware acceptance.
Quiet Stage 7 samples are only **11.7 FPS x86-64** and **5.76 FPS ARM64** on
their different VMs/viewports, with audio underruns; neither establishes real-time
playback or a cross-architecture performance comparison. See
[build and validation](LINUX.md), the
[x86-64 record](ENGINE_NOTES.md#linux-x86-64--steam-deck-packaging-2026-11-03) and
[ARM64 record](ENGINE_NOTES.md#linux-arm64-preview-2026-11-03).
Physical Deck/ARM64 controls, lifecycle, audio and sustained performance remain open.

- [x] Establish versioned build environments for both architectures, including
  SDL3 and optional OpenAL Soft dependencies. Declare supported distributions
  and minimum glibc/runtime requirements; document build and packaging commands.
- [x] Produce architecture-specific packages with required assets, dependency
  notices, source/build identity and checksums; exclude ROMs and captures.
- [x] When the user provides SSH access, sync the intended source revision,
  build and run regression/oracle checks with locally supplied ROMs and fixtures,
  collect logs and retrieve packages. Keep ROMs/captures ignored and record host
  architecture, distribution, compiler, dependencies and exact test scope.
- [x] Run native deterministic replays on both x86-64 and ARM64 against
  independent MAME references for CPU/bus/device, RGB and audio observations.
  Apply the validation cadence above, reserving full regression and retained
  mutations for engine changes; platform-only acceptance uses main functionality
  and affected device checks. Initial scope is the 121-frame independent cold
  fixture on each VM; expanded/natural and physical hardware acceptance remain open.
- [ ] Validate Wayland/X11 startup, ROM picking, settings/NVRAM persistence,
  fullscreen/resize, audio routing and controller disconnect/reconnect. Use an
  accessible active desktop/GPU/audio session for graphical remote testing;
  headless SSH checks alone do not establish desktop hardware acceptance.
- [ ] Measure the worker-thread CPU continuation fallback on each architecture;
  implement faster Linux continuation backends if needed without changing
  CPU/bus timing. CMake Linux builds now share the Windows Vulkan Slang and
  GPU composition backend; validate sustained shader performance on physical
  hardware and retain the documented optional runtime/backend limitations.
- [ ] Measure sustained representative and peak-load pacing and audio stability
  on native hardware of both architectures. Obtain physical controller-feel,
  perceived-latency and listening checks; VM, cross-build and emulated results
  do not establish native hardware performance or acceptance.

Record implementation and remote/native evidence in ENGINE_NOTES as work
proceeds. Keep x86-64 and ARM64 acceptance separate, with explicit GPU, desktop
session and hardware coverage limits.

## Phase overview

| Phase | Status |
| --- | --- |
| 1: Scaffold | Complete |
| 2: Video hardware | Implemented; finite MAME raster/ownership coverage passes |
| 3a–3d: buses, scene, input, objects and host | Live translated host; declared independent corpora pass, unobserved paths remain open |
| 3e: stages and game flow | All 23 directed slots and a natural ending transition stream pass; broader lifecycle acceptance remains |
| 3f: full-game equivalence | Continuous whole-credit CPU/device/RGB/audio comparison open |
| 4: Audio | Original Z80/YM2151/SegaPCM and declared MAME audio corpora pass; full-credit contexts remain |
| 5: Enhancements | Practice/Shuffle, filters/opacity, HUD/CRT, remapping, music, basic rumble, OpenAL and 16:9/16:10/21:9 source previews implemented; broader acceptance remains |

Focused enhancement plans are linked from the [documentation guide](README.md).
Detailed ROM discoveries and earlier checkpoints remain in ENGINE_NOTES and Git
history; ROMs, recordings and captures must remain ignored.
