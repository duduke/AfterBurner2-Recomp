"""Exercise negative controls against private copies of authored mission data."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PACKS = Path("assets/custom_stages/packs")
BINARY = ROOT / "build/mission_integration"


def check(name, expected):
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as folder:
        work = Path(folder)
        (work / "roms").symlink_to(ROOT / "roms", target_is_directory=True)
        copy = work / PACKS / name
        shutil.copytree(ROOT / PACKS / name, copy)
        path = copy / "stage.json"
        stage = json.loads(path.read_text())
        if name == "urban-trench":
            del stage["mission"]["hold_tick"]
        elif name == "night-raid":
            stage["mission"]["time_limit"] = 5
        else:
            raise ValueError(name)
        path.write_text(json.dumps(stage))
        result = subprocess.run([BINARY, name], cwd=work, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=300)
        if result.returncode != 1 or expected not in result.stdout or "unexpected mission outcome" not in result.stdout:
            raise SystemExit(f"{name} did not reject the intended mutation\n{result.stdout[-600:]}")
        print(f"{name} rejected as expected ({expected})", flush=True)


if __name__ == "__main__":
    check("night-raid", "OF 12 TARGETS NONE")
    check("urban-trench", "OBJECTIVE INCOMPLETE NONE")
