# Arcade Plus

In Preview 14 development builds, select **Arcade Plus** on the start
screen or **Change Mode → Arcade Plus** during a run. Starting a challenge
or playing a recording ends the current run. Use **Restart Run** or F5 to
retry. On the results screen, choose **Retry** or **Main Menu**.

## Time Attack

Fly from the Stage 1 Practice entry to Stage 2. The timer starts after
the hidden Practice startup and stops on the board frame that advances
the stage. Lost time during a crash counts. Leaving flight or running out
of aircraft before reaching Stage 2 ends the attempt without a record.
The fastest completed time wins.

## Survival

Start at the same Stage 1 entry. Losing an aircraft ends the run, even
with lives left. Score 10,000 points in the first wave, 20,000 new points
in the second, 30,000 in the third and so on. Surplus points do not carry
over. Each wave lasts about 20 seconds, rounded to a whole number of
board frames. The HUD shows the wave, points earned against the current
target and time remaining. The longest run wins.

Both challenges use the arcade board clock. Pause and menus stop the
timer. Changing display refresh does not change the result. Personal
bests use integer frame counts. Each mode, route, ruleset version and
set of DIP switches has its own file beside the settings file. Visual
options do not split the records. Interactive rearming is off in these
modes. This first version stores local records only.

## Replays

The browser reads existing cold-boot recordings made with `--record`.
Each recording needs its matching `.json` sidecar. Put both files in
`replays` beside your settings file or use **Open Folder** on desktop.
For example, with a built executable and local ROMs, run the following
from the repository root using an unused recording name.

```sh
mkdir -p build/replays
build/afterburner2-release --settings-file build/plus.cfg --record build/replays/flight.phys
build/afterburner2-release --settings-file build/plus.cfg
```

Play Arcade in the first session and quit. In the second, open **Arcade
Plus → Replays** and choose **FLIGHT.PHYS**. The browser shows duration,
the main CPU ROM hash prefix and the three recorded DIP bytes. All
AB2PHYS1 files start at cold boot. The format does not store a stage
index, a final score or a video. The original coin and start inputs play
back at their recorded times. Allow the boot sequence to finish.

The browser checks the native JSON sidecar against all seven ROM regions
and the recorded switches. Before starting, it validates the full input
sequence, including frame numbers and ADC channels. A file can contain
up to one million frames and 64 MB. Playback uses the recorded switches
without saving them to your preferences. Live flight controls are ignored.
Results report the score and board frames reached by playback.

Use standard arcade settings for recordings. AB2PHYS1 does not describe
frontend gameplay extensions such as interactive rearming. Practice,
custom stages and Arcade Plus cannot be recorded with this cold-boot
format. Keep the original recording and sidecar together without editing
the metadata.
