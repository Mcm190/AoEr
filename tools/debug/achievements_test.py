"""Run synthetic UE5 achievement checks over a real RL_SESSION Unix socket. No game files or account required."""

import json
import os
import socket
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/build"))
import build  # noqa: E402


def run(tmp, *args):
    with socket.socket(socket.AF_UNIX) as server:
        name = str(tmp / ("pipe" + "".join(args)))
        server.bind(name)
        server.listen()
        server.settimeout(5)
        subprocess.run([tmp / "test", *args], cwd=tmp, env={**os.environ, "RL_SESSION": name}, check=True, timeout=10)
        with server.accept()[0] as conn, conn.makefile() as stream:
            lines = [json.loads(line) for line in stream]
    assert lines[0]["t"] == "hello" and lines[0]["game"] == "aoer"
    assert any(x["t"] == "save_loaded" for x in lines)
    return [x for x in lines if x["t"] == "event"]


def test(tmp):
    sdk = ROOT / "runtime/third_party/recomp_achievements"
    (tmp / "achievement_events.inc").write_text(build.achievement_events())
    includes = [tmp, sdk, sdk / "cjson", "runtime", "runtime/cpu", "runtime/core/base", "runtime/core/boot", "runtime/core/hacks"]
    subprocess.run(["clang", "-Wall", "-Wextra", "-Werror", *(f"-I{i}" for i in includes), "tools/debug/achievements_test.c",
                    sdk / "rl_achievements.c", sdk / "cjson/cJSON.c", "-o", tmp / "test", "-lpthread", "-lm"],
                   cwd=ROOT, check=True)
    catalog = json.loads((ROOT / "tools/build/achievements.json").read_text())
    events = catalog["achievements"]
    assert catalog["game"] == "aoer" and catalog["source"] == "events" and catalog["console"] == "switch2"
    assert len({e["id"] for e in events}) == len(events) == 44
    assert all(e["points"] in (5, 10, 25, 50) for e in events)

    # First run: partial progress ignored, 2 live events unlock and persist.
    got1 = run(tmp, "partial")
    assert [x["name"] for x in got1] == ["ach_quest_cleared_1", "ach_event_scene_1"]
    assert all(not x.get("earlier") for x in got1)

    # Second run: those 2 replay as earlier, remaining 41 unlock live, and ach_all_achieved auto-fires last.
    got2 = run(tmp, "all")
    assert len(got2) == 44 and got2[-1]["name"] == "ach_all_achieved" and not got2[-1].get("earlier")
    assert {x["name"] for x in got2} == {e["event"] for e in events}
    assert {x["name"] for x in got2 if x.get("earlier")} == {"ach_quest_cleared_1", "ach_event_scene_1"}

    # Third run: all 44 replay as earlier with ach_all_achieved last.
    got3 = run(tmp)
    assert len(got3) == 44 and all(x.get("earlier") for x in got3) and got3[-1]["name"] == "ach_all_achieved"
    print("44 Steam-parity achievement events verified, including UTF-16 decoding, persistence, and platinum auto-unlock")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        test(Path(directory))
