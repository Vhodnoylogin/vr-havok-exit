"""Extend Skyrim Autotest VR's vr-realm-smoke.json with the agreed right-hand HIGGS exit control."""
from __future__ import annotations
import argparse
import json
from pathlib import Path


def pose(name, grip, position, duration):
    def metres(xyz):
        return {"units": "metres", "xyz": xyz}

    command = dict(action="pose_and_grip", hand="right", grip=grip, durationSeconds=duration,
                   trackingPosition=metres(position), trackingOrientation={"quaternionXYZW": [0, 0, 0, 1]},
                   otherHandPosition=metres([-0.32, 1.08, -0.34]), referenceHeadPosition=metres([0, 1.65, 0]))
    return {"name": name, "tool": "platform", "args": {"operation": "controller.perform", "request": command},
            "timeout": 20, "assert": [{"path": "inputIssued", "equals": True}]}


def held(name):
    return dict(name=name, tool="papyrus", args=dict(action="call", script="HiggsVR", function="GetGrabbedObject",
                                                      args=[False], timeoutMs=3000), timeout=20, observe=True)


def extend(scenario):
    if (scenario["cell"] != "RealmLorkhan" or scenario["startMode"] != "new-game" or
            scenario["requireSaveCustody"] is not True or len(scenario["steps"]) != 2):
        raise ValueError("Supply the unmodified new-game Realm smoke scenario")
    carried = [0.115, 0.737, 0.135]
    place = dict(action="create_fixture_reference", item={"plugin": "Skyrim.esm", "localId": "03EADD"},
                 quantityItems=1, referenceTag="potion", placement="settled reachable surface")
    grab = dict(action="place_fixture_reference_in_hand", hand="right", referenceTag="potion",
                keepGripClosed=True, settleSeconds=0.7, requireQuantity=False)
    return dict(scenario, name="VR Havok exit - stock-grab", steps=[
        *scenario["steps"],
        pose("Free right hand potion", "open", [0.29, 1.06, -0.32], 0.35),
        dict(name="Place one potion", tool="platform", args=dict(operation="object.perform", request=place),
             timeout=30, observe=True),
        {"name": "Request HIGGS grip potion", "tool": "platform",
         "args": {"operation": "object.perform", "request": grab}, "timeout": 20,
         "assert": [{"path": "hand.matchesRequestedReference", "equals": True}]},
        held("Read HIGGS hold potion"),
        pose("Move held bottle potion", "closed", carried, 0.5),
        pose("Release held object potion", "open", carried, 0.55),
        held("Read empty HIGGS hand")
    ])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("realm", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    document = extend(json.loads(args.realm.read_bytes()))
    with args.output.open("x", encoding="utf-8") as f:
        json.dump(document, f, indent=2)
