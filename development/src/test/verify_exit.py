"""Verify a single restored Skyrim Autotest VR 0.5.1 run before deleting its working files."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

STOCK = {
    "higgs_vr.dll": "82105ee512767be621eadf73db038adf108c6cb3edb736838c60b78ffbc6a527",
    "activeragdoll.dll": "df207db9e469b0db71a73e4caef70808d80b6056e074652f014bd1404d6854d2",
    "vrik.dll": "37180b446a5b54b2a9e11d0153c7ae761b79125d83c98e962dfd047e5ecd7f16",
}
GUARD = "vrhavokexit.dll"
HELPER = "vrhavokexit/vrhavokexitfinalizer.dll"


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read(path):
    return json.loads(path.read_bytes())


def digest(data):
    return hashlib.sha256(data).hexdigest()


def check_probe(probe, pid, armed, expected):
    require(probe["version"] == 1 and probe["pid"] == pid, "probe is absent or belongs to a different process")
    require(probe["armed"] == armed and probe["invalid"] == 0 and probe["finished"] == 1,
            "wrong bindings, invalid object or no process detach")
    require(probe["changed"] & ~armed == 0 and probe["changed"] & expected == expected,
            "the requested shutdown paths were not all exercised")


def verify_close(state, result, receipt, termination):
    require(termination and termination == state["gameTermination"] == result["gameTermination"],
            "retained process evidence is inconsistent")
    require(termination["kind"] == "normal_close" and termination["identityVerified"] is True and
            termination["exitCodeAvailable"] is True and termination["exitCode"] == 0 and
            termination["forcedGameStop"] is False and not state.get("forcedGameStop"),
            "unverified, forced or abnormal exit")
    outcome = result["outcomes"]["game"]
    require(outcome["status"] == "normal_close" and outcome["faultEvidence"] == [], "fault at game exit")
    require(result["heartbeatHealth"]["healthy"] is True, "heartbeat unhealthy")
    require(receipt["result"] == result["result"] == result["scenarioResult"] == state["scenarioResult"] == "passed",
            "run or scenario failed")
    require(result["saveCustody"]["status"] == "unchanged" and receipt["launchNoticeClosed"] is True and
            receipt["restored"] is True and state["restored"] is True and result["restored"] is True and
            result["restoreErrors"] == [] and result["collectionComplete"] is True and
            result["collectionErrors"] == [] and state["done"] is True, "cleanup not verified")


def verify(runner, case, suite, expected, route="main-menu-v1"):
    # Use the same local runner and its OS process checks. A menu click by itself proves nothing.
    sys.path.insert(0, str(runner.resolve(strict=True)))
    from skyrim_autotest.game_shutdown import vr_exit

    receipt = json.loads((case / "managed.json").read_text(encoding="utf-8-sig").splitlines()[-1])
    run = Path(receipt["run"]).resolve(strict=True)
    config = read(case / "config.json")
    require(run.parent == Path(config["runtime"]).resolve() / "runs" and
            len(receipt["launchAttempts"]) == 1 and receipt["launchAttempts"][-1]["run"] == receipt["run"],
            "unexpected run path or retry")
    state = read(run / "state.json")
    result = read(run / "result.json")
    require(state["id"] == result["id"] == run.name and receipt["admissionId"] and
            state["admissionId"] == result["admissionId"] == receipt["admissionId"] ==
            receipt["launchAttempts"][0]["admissionId"], "mismatched receipts")
    require(state["configuration"]["vr_shutdown"] == config["vr_shutdown"] == route, "quit route changed")
    termination = vr_exit(state)
    verify_close(state, result, receipt, termination)
    pid = termination["game"]["pid"]
    probe = read(case / "probe.json")
    solo = suite == "higgs"
    check_probe(probe, pid, 3 if solo else 7, expected)
    steps = [json.loads(line) for line in (run / "steps.jsonl").read_text(encoding="utf-8").splitlines()
             if "skse-predispatch-vfs-verified" in line]
    dispatch, = [s for s in steps if s["kind"] == "skse-predispatch-vfs-verified"]
    files = dispatch["observation"]["files"]
    evidence = run / "evidence"
    index = (evidence / "manifest.json").read_bytes()
    checkpoint = state["finalCollectionCheckpoint"]
    require(checkpoint["collectionComplete"] is True and not checkpoint.get("collectionErrors") and
            digest(index) == checkpoint["manifestSha256"], "incomplete checkpoint or changed evidence manifest")
    log, = [row for row in json.loads(index) if row["name"].lower() == "sksevr.log"]
    content = (evidence / log["name"]).read_bytes()
    require(digest(content) == log["sha256"], "changed SKSE log")
    loaded = [s.casefold() for s in re.findall(
        r"^plugin [^\r\n]*[\\/](\w+\.dll) \([^\r\n]+\) loaded correctly\b",
        content.decode("utf-8", errors="replace"), re.M | re.I)]
    names = {"higgs_vr.dll", GUARD}
    if not solo:
        names |= {"activeragdoll.dll", "vrik.dll"}
    if suite in ("core", "full"):
        names |= {"bodyslots.dll", "vrifslotobserver.dll"}
    if suite == "full":
        names |= {"bodypouches.dll", "eitherhand.dll", "autotesthiggs.dll"}
    for name in {*STOCK, GUARD, "bodyslots.dll", "vrifslotobserver.dll", "bodypouches.dll",
                 "eitherhand.dll", "autotesthiggs.dll", "enginefixes.dll"}:
        require(loaded.count(name) == int(name in names), "unexpected SKSE modules: " + name)
    hashes = {}
    for name in (names | {HELPER}) - {"vrifslotobserver.dll", "autotesthiggs.dll"}:
        path = "skse/plugins/" + name
        row, = [x for x in files if x["path"].casefold() == path]
        staged, = [x for x in config["staged_plugins"] if x["destination"].casefold() == path]
        sha = digest(Path(staged["source"]).read_bytes())
        require(row["status"] == "verified" and row["sha256"] == sha == staged["sha256"] and
                sha == STOCK.get(name, sha), "VFS or source mismatch: " + name)
        hashes[name] = sha[:12]
    planned = len(read(run / "scenario.json")["steps"])
    require(planned > 0 and {p.name for p in run.glob("step-*.json")} ==
            {f"step-{i:03d}.json" for i in range(planned)}, "incomplete scenario")
    quit_record = state["gracefulGameExit"]
    return dict(id=run.name, pid=pid, suite=suite, steps=planned, route=quit_record["command"],
                quit=quit_record["status"], mainMenu=quit_record.get("mainMenuOpenedObserved"),
                desktopQuit=quit_record.get("desktopQuit", {}).get("requestAttempted"),
                observedGone=quit_record["observedGone"], scenario=result["scenarioResult"],
                result=result["result"], code=termination["exitCode"], status=termination["kind"],
                forced=termination["forcedGameStop"], identityVerified=termination["identityVerified"],
                faults=result["outcomes"]["game"]["faultEvidence"], heartbeat=result["heartbeatHealth"]["healthy"],
                saves=result["saveCustody"]["status"], restored=result["restored"], errors=result["restoreErrors"],
                collectionComplete=result["collectionComplete"], closed=receipt["launchNoticeClosed"],
                probe=probe, modules=hashes)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path)
    parser.add_argument("case", type=Path)
    parser.add_argument("--suite", choices=("higgs", "stock", "core", "full"), required=True)
    parser.add_argument("--require-bits", type=int, choices=range(1, 8), required=True)
    parser.add_argument("--route", choices=("main-menu-v1", "console-qqq-grace-v1"), default="main-menu-v1")
    a = parser.parse_args()
    print(json.dumps(verify(a.runner, a.case, a.suite, a.require_bits, a.route), sort_keys=True))
