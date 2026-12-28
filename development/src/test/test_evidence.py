"""Negative controls for distinguishing a clean Skyrim exit from a completed scenario."""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_exit import NEXUS, UNAVAILABLE, check_grab, check_probe, check_stock, verify_close


class ExitEvidence(unittest.TestCase):
    def setUp(self):
        self.probe = dict(version=2, pid=321, armed=15, changed=15, invalid=0, finished=1,
                          activeCount=6, drivingMask=0)
        self.termination = dict(kind="normal_close", identityVerified=True, exitCodeAvailable=True,
                                exitCode=0, forcedGameStop=False)
        self.state = dict(gameTermination=self.termination.copy(), scenarioResult="passed",
                          restored=True, done=True)
        self.result = dict(gameTermination=self.termination.copy(), scenarioResult="passed",
                           result="passed", outcomes=dict(game=dict(status="normal_close", faultEvidence=[])),
                           heartbeatHealth=dict(healthy=True), saveCustody=dict(status="unchanged"),
                           restored=True, restoreErrors=[], collectionComplete=True, collectionErrors=[])
        self.receipt = dict(result="passed", restored=True, launchNoticeClosed=True)

    def close(self):
        verify_close(self.state, self.result, self.receipt, self.termination)

    def test_active_list_and_legacy(self):
        self.close()
        check_probe(self.probe, 321, 15, 15)
        legacy = dict(version=1, pid=321, armed=7, changed=7, invalid=0, finished=1)
        check_probe(legacy, 321, 7, 7, version=1)
        with self.assertRaises(ValueError):
            check_probe(legacy, 321, 15, 7)

    def test_nexus_assets_and_first_run(self):
        files = [dict(path=k, sha256=v, status="verified") for mod in NEXUS.values()
                 for k, v in mod["files"].items()]
        self.assertEqual(check_stock(files, False, True), dict(original=21, firstRunDisabled=False))
        higgs = [f for f in files if f["path"] in NEXUS["HIGGS 1.10.10"]["files"]]
        self.assertEqual(check_stock(higgs, True)["original"], 4)
        ini, = [f for f in files if f["path"] == "SKSE/Plugins/vrik.ini"]
        ini["sha256"] = NEXUS["VRIK 0.8.9"]["calibratedIniSha256"]
        self.assertEqual(check_stock(files, False), dict(original=20, firstRunDisabled=True))
        with self.assertRaises(ValueError):
            check_stock(files, False, True)
        for item in files:
            with self.subTest(file=item["path"]), self.assertRaises(ValueError):
                check_stock([dict(f, sha256="0" * 64) if f is item else f for f in files], False)
        with self.assertRaises(ValueError):
            check_stock(files + [files[0]], False)
        with self.assertRaises(ValueError):
            check_stock(files[1:], False)

    def test_idle_map(self):
        idle = dict(self.probe, changed=7, activeCount=0)
        check_probe(idle, 321, 15, 7)
        with self.assertRaises(ValueError):
            check_probe(idle, 321, 15, 15)
        with self.assertRaises(ValueError):
            check_probe(dict(idle, activeCount=1), 321, 15, 7)

    def test_no_unsupported_owners_or_unverified_counts(self):
        for name, value in (("drivingMask", 1), ("drivingMask", 2), ("drivingMask", 3),
                            ("drivingMask", UNAVAILABLE), ("activeCount", 0), ("activeCount", -1),
                            ("activeCount", UNAVAILABLE)):
            with self.subTest(field=name, number=value), self.assertRaises(ValueError):
                check_probe(dict(self.probe, **{name: value}), 321, 15, 7)

    def test_exact_grip_and_release(self):
        placed = {"reference": {"id": "0xFF000001"}}
        held = dict(called=True, returnedType="ObjectReference", returned={"formId": "0xff000001"})
        released = dict(called=True, returnedType="none", returned=None)
        self.assertEqual(check_grab(placed, held, released), "0xFF000001")
        with self.assertRaises(ValueError):
            check_grab(placed, dict(held, returned={"formId": "0xFF000002"}), released)
        with self.assertRaises(ValueError):
            check_grab(placed, held, held)

    def test_higgs_without_grab(self):
        notice = dict(self.probe, armed=3, changed=1, activeCount=UNAVAILABLE, drivingMask=UNAVAILABLE)
        check_probe(notice, 321, 3, 1)
        with self.assertRaises(ValueError):
            check_probe(notice, 321, 3, 3)

    def test_stale_or_incomplete(self):
        for key, value in (("pid", 654), ("armed", 3), ("changed", 5), ("invalid", 1),
                           ("changed", 31), ("finished", 0), ("version", 1)):
            with self.subTest(field=key, value=value), self.assertRaises(ValueError):
                check_probe(dict(self.probe, **{key: value}), 321, 15, 15)

    def test_no_forced_or_nonzero_exit(self):
        for key, value in (("kind", "forced_stop"), ("identityVerified", False), ("exitCode", 0xc0000005),
                           ("exitCodeAvailable", False), ("forcedGameStop", True)):
            row = dict(self.termination, **{key: value})
            with self.subTest(field=key), self.assertRaises(ValueError):
                verify_close(dict(self.state, gameTermination=row), dict(self.result, gameTermination=row),
                             self.receipt, row)

    def test_no_cross_run_evidence(self):
        self.state["gameTermination"]["exitCode"] = 1
        with self.assertRaises(ValueError):
            self.close()

    def test_no_hidden_faults(self):
        for field, value in (("outcomes", dict(game=dict(status="normal_close", faultEvidence=["crash_logger"]))),
                             ("heartbeatHealth", dict(healthy=False)), ("scenarioResult", "failed"),
                             ("saveCustody", dict(status="modified")), ("restoreErrors", ["profile"]),
                             ("collectionComplete", False), ("collectionErrors", ["missing log"])):
            result = deepcopy(self.result)
            result[field] = value
            with self.subTest(field=field), self.assertRaises(ValueError):
                verify_close(self.state, result, self.receipt, self.termination)

    def test_still_queued(self):
        self.receipt["launchNoticeClosed"] = False
        with self.assertRaises(ValueError):
            self.close()


if __name__ == "__main__":
    unittest.main()
