#!/usr/bin/env python3
"""Retained negative controls for passive player-art identity and ownership."""

from datetime import datetime, timezone
from pathlib import Path
import json
import os
import shlex
import subprocess
import tempfile
import uuid


ROOT = Path(__file__).resolve().parents[2]
HEADERS = {
    name: (ROOT / "src/main/hwvideo" / name).read_text()
    for name in ("player_aircraft.hpp", "wide_scene.hpp")
}
MUTATIONS = [
    ("palette-identity", "player_aircraft.hpp", "!valid_palette", "false",
     "nonmatching descriptor lost Original fallback"),
    ("refuel-owner", "player_aircraft.hpp", "identity.owner==SpriteOwner::player_refuel",
     "identity.frame!=0", "unowned refueling palette replaced another sprite"),
    ("refuel-frame", "player_aircraft.hpp", "(refuel || recovery || carrier) && frame.address!=identity.frame",
     "(recovery || carrier) && frame.address!=identity.frame", "refueling descriptor matched an unselected frame"),
    ("refuel-shade", "wide_scene.hpp", "draw.tint=colors[draw.palette*16+14]&0xffffff;", "draw.tint=0xffffff;",
     "HD airframe lost the live refueling shade"),
    ("source-start", "player_aircraft.hpp",
     "if(d[1]!=uint16_t(row_start+skipped_words) && d[1]!=uint16_t(row_start-skipped_words))continue;",
     "if(false)continue;",
     "neutral family direction or LOD did not match"),
    ("horizontal-flip", "player_aircraft.hpp", "backwards!=leftwards", "backwards==leftwards",
     "player source flips disagree with hardware directions"),
    ("partial-frontier", "player_aircraft.hpp", "unsigned(clip_top),unsigned(clip_bottom)",
     "unsigned(clip_top),unsigned(clip_bottom-1)", "partial-render clipping moved the player origin"),
    ("native-suppression", "wide_scene.hpp", "player_bank[selected*16]|=0x40;",
     "player_bank[selected*16]|=0;", "detachment did not suppress the original aircraft"),
    ("later-raw-owner", "wide_scene.hpp", "visibility[i]=0;", "visibility[i]=visibility[i];",
     "later raw sprite did not occlude replacement"),
    ("custom-hud-priority", "wide_scene.hpp", "visibility[mask_index(x,y)]=priority_mark>(priority[wide]|text);",
     "visibility[mask_index(x,y)]=priority_mark>priority[wide];",
     "custom HUD detachment changed native text ownership over player"),
    ("detached-hud-conflict", "wide_scene.hpp", "!original_hud && priority_mark>4", "false",
     "detached HUD priority conflict lost Original fallback"),
    ("shadow-fallback", "wide_scene.hpp", "if(unsupported_effect || (!visible_aircraft && exhaust_shifts.empty()))",
     "if(!visible_aircraft && exhaust_shifts.empty())", "later shadow overlap lost Original fallback"),
    ("translucent-overlap", "wide_scene.hpp", "if(authored && effect && !shadow)return;",
     "if(false)return;", "translucent effect cut a hole in the aircraft mask"),
    ("registered-root-admission", "player_aircraft.hpp",
     "std::find(supported_roots.begin(),supported_roots.end(),frame.root)==supported_roots.end()", "false",
     "missing authored pose lost Original fallback"),
    ("gentle-rom-pointers", "player_aircraft.hpp",
     "pointer(row-delta)==bank_root", "true",
     "inconsistent gentle-bank ROM pointers were accepted"),
    ("missing-final-pitch", "player_aircraft.hpp", "pitch<pitch_count", "pitch<pitch_count-1",
     "highest pitch repeated-bank family did not match exactly once"),
    ("duplicate-bank-root", "player_aircraft.hpp",
     "std::find(roots.begin(),roots.end(),family_root)!=roots.end()", "false",
     "highest pitch repeated-bank family did not match exactly once"),
    ("gentle-root-identity", "player_aircraft.hpp", ",0,frame.root};", ",0,0x100a0};",
     "gentle-bank ROM family identity changed"),
    ("native-boundary-fallback", "wide_scene.hpp",
     "if(crosses_edge && !wide_mask)return fallback();", "if(false)return fallback();",
     "aircraft crossing native horizontal boundary lost Original fallback"),
    ("motion-crosses-later-sprite", "wide_scene.hpp",
     "if(clear && x>=clear_left && x<clear_right && int(y)>=clear_top && int(y)<clear_bottom)clear=false;", "",
     "aircraft motion crossed a later sprite"),
]


def main():
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    logs = ROOT / "build/oracle/player-aircraft-mutations" / f"{stamp}-{uuid.uuid4().hex[:8]}"
    logs.mkdir(parents=True)
    (logs / "manifest.json").write_text(json.dumps(MUTATIONS, indent=2) + "\n")
    compiler = shlex.split(os.environ.get("CXX", "c++"))
    flags = shlex.split(os.environ.get("CXXFLAGS", "-std=c++20 -Wall -Wextra -O2"))
    sources = [
        "tests/player_aircraft_presentation.cpp", "src/main/romloader.cpp",
        "src/main/hwvideo/hwroad.cpp", "src/main/hwvideo/hwpalette.cpp",
        "src/main/hwvideo/hwtiles.cpp", "src/main/hwvideo/hwsprites.cpp",
    ]
    with tempfile.TemporaryDirectory(prefix="player-aircraft-mutations-", dir=ROOT / "build") as temporary:
        overlay = Path(temporary)
        (overlay / "hwvideo").mkdir()

        def build_and_run(name, replacements):
            for filename, source in HEADERS.items():
                (overlay / "hwvideo" / filename).write_text(replacements.get(filename, source))
            binary = overlay / name
            command = [
                *compiler, *flags, "-DAB2_PLAYER_AIRCRAFT_SYNTHETIC", "-pthread",
                "-I" + str(overlay), "-I" + str(ROOT / "src/main"),
                *(str(ROOT / path) for path in sources), "-o", str(binary),
            ]
            build_log = logs / f"{name}.build.log"
            with build_log.open("w") as log:
                log.write(shlex.join(command) + "\n")
                log.flush()
                built = subprocess.run(command, cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, timeout=120)
            if built.returncode:
                raise SystemExit(f"Player aircraft {name} build failed; see {build_log}")
            run_log = logs / f"{name}.run.log"
            with run_log.open("w") as log:
                result = subprocess.run([str(binary), "--synthetic"], cwd=ROOT,
                                        stdout=log, stderr=subprocess.STDOUT, timeout=30)
            return result.returncode, run_log

        status, baseline_log = build_and_run("baseline", {})
        if status:
            raise SystemExit(f"Player aircraft mutation baseline failed; see {baseline_log}")
        print(f"Player aircraft ROM-free baseline passed; full log: {baseline_log.relative_to(ROOT)}", flush=True)
        for name, filename, before, after, expected in MUTATIONS:
            source = HEADERS[filename]
            if source.count(before) != 1:
                raise SystemExit(f"Player aircraft mutation site changed: {name}")
            (logs / f"{name}.hpp").write_text(source.replace(before, after))
            status, run_log = build_and_run(name, {filename: source.replace(before, after)})
            if status != 1 or expected not in run_log.read_text():
                raise SystemExit(f"Player aircraft mutation did not reject as expected: {name}; see {run_log}")
            print(f"Player aircraft mutation rejected: {name}; full log: {run_log.relative_to(ROOT)}", flush=True)
    print(f"Player aircraft mutations: {len(MUTATIONS)} of {len(MUTATIONS)} rejected, 0 skipped; ROM-free baseline passed.")


if __name__ == "__main__":
    main()
