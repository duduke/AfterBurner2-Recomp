#!/usr/bin/env python3
"""Check cold Metal launches with a real Mac display, CoreAudio and local ROMs."""
import argparse
import csv
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
FRAMES = 125
SETTINGS = """AB2SETTINGS1
viewport=16:9
enemy-sprite-pack=sub-011530
hd-player-sprite=1
hd-player-damage-sprites=1
hd-scenery-sprites=1
hd-ground-service-sprites=1
hd-ground-sprites=1
hd-tanker-sprites=1
hd-carrier-sprites=1
hd-missile-sprites=1
hd-explosion-sprites=1
hd-afterburner-sprites=1
hd-targeting-sprites=1
hd-vulcan-sprites=1
hd-arcade-overlays=1
hd-gameplay-hud=1
clouds=1
trails=1
explosions=1
afterburner=1
detailed-horizon=1
detailed-shadows=1
"""


def check(trace):
    with trace.open() as stream:
        rows = list(csv.DictReader(stream))
    log = trace.with_suffix(".log").read_text()
    if len(rows) != FRAMES or any(int(row["paused"]) or
            int(row["frame"]) != int(rows[0]["frame"]) + i for i, row in enumerate(rows)):
        raise ValueError(f"{trace}: expected {FRAMES} consecutive unpaused board frames")
    for marker in ("Native renderer: gpu backend=metal", "Player-aircraft HD pack:",
                   "Enemy HD packs:"):
        if marker not in log:
            raise ValueError(f"{trace}: missing {marker}")
    profiles = [dict(field.split("=", 1) for field in line.split()[2:] if "=" in field)
                for line in log.splitlines() if line.startswith("Application performance:")]
    if not profiles or not any(float(p["audio_buffer_ms"]) > 0 for p in profiles):
        raise ValueError(f"{trace}: no buffered audio reported")
    worst = max(float(row["total_ms"]) for row in rows)
    present = max(float(row["present_ms"]) for row in rows)
    underruns = max(int(p["audio_underruns"]) for p in profiles)
    print(f"{trace.name}: fourth frame {float(rows[3]['total_ms']):.2f} ms, "
          f"worst frame {worst:.2f} ms, worst present {present:.2f} ms, "
          f"underruns {underruns}")
    # Two board periods. Include the initial queue fill and the first reuse.
    return (worst <= 2 * 16.768 and not underruns and
            "SDL playback request lacked source data" not in log)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=ROOT / "build/afterburner2-release")
    parser.add_argument("--check", nargs="+", type=Path, help="analyze saved CSV/log pairs")
    args = parser.parse_args()
    traces = args.check
    if not traces:
        folder = Path(tempfile.mkdtemp(prefix="mac-hd-startup-", dir=ROOT / "build"))
        print(folder, flush=True)
        traces = []
        for i, stage in enumerate((18, 22, 18), 1):
            trace = folder / f"{i}-stage-{stage}.csv"
            settings = trace.with_suffix(".cfg")
            settings.write_text(SETTINGS)
            with trace.with_suffix(".log").open("w") as log:
                subprocess.run([args.binary.resolve(), "--profile", "--stage", str(stage),
                                "--settings-file", settings, "--frames", str(FRAMES)],
                               cwd=ROOT, env=dict(os.environ, SDL_AUDIO_DRIVER="coreaudio",
                                                  AB2_FRAME_TIMINGS=str(trace)),
                               stdout=log, stderr=subprocess.STDOUT, check=True)
            traces.append(trace)
    results = [check(trace) for trace in traces]
    return 0 if all(results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
