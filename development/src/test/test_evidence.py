"""Negative controls for distinguishing a clean Skyrim exit from a completed scenario."""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parent))
from verify_exit import check_probe, verify_close


class ExitEvidence(unittest.TestCase):
    def setUp(self):
        self.probe = dict(version=1, pid=321, armed=7, changed=7, invalid=0, finished=1)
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

    def test_all_three_paths(self):
        self.close()
        check_probe(self.probe, 321, 7, 7)

    def test_higgs_without_grab(self):
        notice = dict(self.probe, armed=3, changed=1)
        check_probe(notice, 321, 3, 1)
        with self.assertRaises(ValueError):
            check_probe(notice, 321, 3, 3)

    def test_stale_or_incomplete(self):
        for key, value in (("pid", 654), ("armed", 3), ("changed", 5), ("invalid", 1),
                           ("changed", 15), ("finished", 0), ("version", 2)):
            with self.subTest(field=key, value=value), self.assertRaises(ValueError):
                check_probe(dict(self.probe, **{key: value}), 321, 7, 7)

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
