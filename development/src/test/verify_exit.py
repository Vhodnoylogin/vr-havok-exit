"""Verify a single restored Skyrim Autotest VR 0.5.1 run before deleting its working files."""
from __future__ import annotations
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys

NEXUS = json.loads(Path(__file__).with_name("nexus.json").read_bytes())
STOCK = {Path(path).name.casefold(): sha for mod in NEXUS.values()
         for path, sha in mod["files"].items() if path.casefold().endswith(".dll")}
GUARD = "vrhavokexit.dll"
HELPER = "vrhavokexit/vrhavokexitfinalizer.dll"
V1_HELPER = "7ad77ad02b6ec2f677cfa1b0bd492f24e11400f3398dfa4ef2d6503e6b413085"
UNAVAILABLE = 0xffffffff


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read(path):
    return json.loads(path.read_bytes())


def digest(data):
    return hashlib.sha256(data).hexdigest()


def check_stock(files, solo, first_run=False):
    """Check runtime winners against original archive contents, including scripts and meshes."""
    require(not (solo and first_run), "there is no VRIK INI in a HIGGS-only run")
    expected = NEXUS["HIGGS 1.10.10"]["files"] if solo else {
        path: sha for mod in NEXUS.values() for path, sha in mod["files"].items()}
    require(len(expected) == (4 if solo else 21), "incomplete stock inventory")
    calibrated = False
    for name, sha in expected.items():
        row, = [item for item in files if item["path"].casefold() == name.casefold()]
        if name == "SKSE/Plugins/vrik.ini" and not first_run and row["sha256"] != sha:
            sha = NEXUS["VRIK 0.8.9"]["calibratedIniSha256"]
            calibrated = True
        require(row["status"] == "verified" and row["sha256"] == sha, "unexpected Nexus file: " + name)
    return dict(original=len(expected) - int(calibrated), firstRunDisabled=calibrated)


def check_probe(probe, pid, armed, expected, version=2):
    require(version in (1, 2) and probe["version"] == version and probe["pid"] == pid,
            "probe is absent or belongs to a different build or process")
    require(probe["armed"] == armed and probe["invalid"] == 0 and probe["finished"] == 1,
            "wrong bindings, invalid object or no process detach")
    require(probe["changed"] & ~armed == 0 and probe["changed"] & expected == expected,
            "the requested shutdown paths were not all exercised")
    if version == 2:
        count, driving = probe["activeCount"], probe["drivingMask"]
        if armed & 8:
            require(type(count) is int and 0 <= count < UNAVAILABLE and bool(count) == bool(probe["changed"] & 8),
                    "list size disagrees with the shutdown action")
            require(driving == 0, "current ragdoll owner was not independently observed empty")
        else:
            require(count == driving == UNAVAILABLE, "unexpected PLANCK observation")


def check_grab(placed, held, released):
    reference = placed["reference"]["id"]
    require(re.fullmatch(r"0x[0-9A-Fa-f]{8}", reference) and int(reference, 16) != 0 and
            held["called"] is True and held["returnedType"] == "ObjectReference" and
            held["returned"]["formId"].casefold() == reference.casefold(), "HIGGS did not hold the placed reference")
    require(released["called"] is True and released["returnedType"] == "none" and released["returned"] is None,
            "HIGGS still held an object at exit")
    return reference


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


def verify(runner, case, suite, expected, route="main-menu-v1", first_run=False):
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
    solo = suite == "higgs"
    if expected is None:
        require(not (case / "probe.json").exists(), "cannot ignore an existing probe")
        probe = None  # Ordinary user path. Do not claim a particular detach action.
    else:
        probe = read(case / "probe.json")
    steps = [json.loads(line) for line in (run / "steps.jsonl").read_text(encoding="utf-8").splitlines()
             if "skse-predispatch-vfs-verified" in line]
    dispatch, = [s for s in steps if s["kind"] == "skse-predispatch-vfs-verified"]
    files = dispatch["observation"]["files"]
    stock = check_stock(files, solo, first_run)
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
        if name == HELPER and probe is not None:
            version = 1 if sha == V1_HELPER else 2
            check_probe(probe, pid, 3 if solo else (7 if version == 1 else 15), expected, version)
    script = read(run / "scenario.json")["steps"]
    require(script == read(case / "scenario.json")["steps"], "scenario differs from the one requested")
    planned = len(script)
    require(planned > 0 and {p.name for p in run.glob("step-*.json")} ==
            {f"step-{i:03d}.json" for i in range(planned)}, "incomplete scenario")
    quit_record = state["gracefulGameExit"]
    grabbed = None
    if suite == "stock" and planned == 9:
        require([script[i]["name"] for i in (3, 5, 8)] ==
                ["Place one potion", "Read HIGGS hold potion", "Read empty HIGGS hand"], "unexpected grip control")
        grabbed = check_grab(*(read(run / f"step-{i:03d}.json") for i in (3, 5, 8)))
    return dict(id=run.name, pid=pid, suite=suite, steps=planned, route=quit_record["command"],
                quit=quit_record["status"], mainMenu=quit_record.get("mainMenuOpenedObserved"),
                desktopQuit=quit_record.get("desktopQuit", {}).get("requestAttempted"),
                observedGone=quit_record["observedGone"], scenario=result["scenarioResult"],
                result=result["result"], code=termination["exitCode"], status=termination["kind"],
                forced=termination["forcedGameStop"], identityVerified=termination["identityVerified"],
                faults=result["outcomes"]["game"]["faultEvidence"], heartbeat=result["heartbeatHealth"]["healthy"],
                saves=result["saveCustody"]["status"], restored=result["restored"], errors=result["restoreErrors"],
                collectionComplete=result["collectionComplete"], closed=receipt["launchNoticeClosed"],
                probe=probe, modules=hashes, grabbed=grabbed, stock=stock)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runner", type=Path)
    parser.add_argument("case", type=Path)
    parser.add_argument("--suite", choices=("higgs", "stock", "core", "full"), required=True)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--require-bits", type=int, choices=range(1, 16))
    mode.add_argument("--no-probe", action="store_true", help="Only for a separate run without a probe mapping")
    parser.add_argument("--route", choices=("main-menu-v1", "console-qqq-grace-v1"), default="main-menu-v1")
    parser.add_argument("--first-run", action="store_true", help="Require the unmodified VRIK first-launch INI")
    a = parser.parse_args()
    print(json.dumps(verify(a.runner, a.case, a.suite, a.require_bits, a.route, a.first_run), sort_keys=True))
