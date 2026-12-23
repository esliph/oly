import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import summarize


class SummarizeTest(unittest.TestCase):
    def setUp(self):
        self.temporaryDirectory = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporaryDirectory.cleanup)
        self.results = self.temporaryDirectory.name

    def writeRun(self, side, scenario, size, repetition, p50, worldHash=None, stepsOverridden=False, measures=None):
        directory = os.path.join(self.results, side)

        os.makedirs(directory, exist_ok=True)

        measures = dict(measures or {})

        if worldHash is not None:
            measures["worldHash"] = worldHash

        run = {
            "commit": side,
            "scenario": scenario,
            "size": size,
            "stepsOverridden": stepsOverridden,
            "step": {"p50": p50, "p99": p50 * 2, "max": p50 * 3},
            "systems": [],
            "flushes": [],
            "measures": measures,
        }

        with open(os.path.join(directory, f"{scenario}-{size}-{repetition}.json"), "w", encoding="utf-8") as handle:
            json.dump(run, handle)

    def readSummary(self):
        with open(os.path.join(self.results, "summary.md"), encoding="utf-8") as handle:
            return handle.read()

    def summarizeResults(self):
        return summarize.summarize(self.results, "A", "B")["S1-1000"]

    def testRatioIsTheMedianOfBOverTheMedianOfA(self):
        for repetition, (a, b) in enumerate(zip([100, 110, 120, 130], [200, 220, 240, 260]), start=1):
            self.writeRun("a", "S1", 1000, repetition, a)
            self.writeRun("b", "S1", 1000, repetition, b)

        result = self.summarizeResults()

        self.assertEqual(result["ratio"]["p50"], 2.0)
        self.assertEqual(result["pairs"]["p50"]["min"], 2.0)
        self.assertEqual(result["pairs"]["p50"]["max"], 2.0)
        self.assertEqual(result["pairs"]["p50"]["iqr"], 0.0)

    def testPairsIqrUsesInclusiveQuartiles(self):
        for repetition, b in enumerate([100, 110, 120, 130], start=1):
            self.writeRun("a", "S1", 1000, repetition, 100)
            self.writeRun("b", "S1", 1000, repetition, b)

        result = self.summarizeResults()

        self.assertAlmostEqual(result["pairs"]["p50"]["iqr"], 0.15, places=9)
        self.assertAlmostEqual(result["pairs"]["p50"]["min"], 1.0, places=9)
        self.assertAlmostEqual(result["pairs"]["p50"]["max"], 1.3, places=9)

    def testWorldHashEqualIsFalseWhenBDiffers(self):
        for repetition in (1, 2):
            self.writeRun("a", "S1", 1000, repetition, 100, worldHash="0x1")
            self.writeRun("b", "S1", 1000, repetition, 100, worldHash="0x2")

        self.assertFalse(self.summarizeResults()["worldHashEqual"])

    def testWorldHashEqualIsTrueWhenEveryRunAgrees(self):
        for repetition in (1, 2):
            self.writeRun("a", "S1", 1000, repetition, 100, worldHash="0x1")
            self.writeRun("b", "S1", 1000, repetition, 100, worldHash="0x1")

        self.assertTrue(self.summarizeResults()["worldHashEqual"])

    def testSummaryNamesTheStepOverride(self):
        self.writeRun("a", "S1", 1000, 1, 100, stepsOverridden=True)
        self.writeRun("b", "S1", 1000, 1, 100, stepsOverridden=True)

        summarize.summarize(self.results, "A", "B")

        self.assertIn("--steps", self.readSummary())

    def testSingleReportsTheMedianOfEachMeasure(self):
        for repetition, (size, nanoseconds) in enumerate(zip([10, 30, 20], [5, 1, 3]), start=1):
            measures = {"horde": {"bytes": size, "saveNanoseconds": nanoseconds}}

            self.writeRun("a", "S4", 1000, repetition, 100, measures=measures)

        summarize.main([self.results, "--single"])

        summary = self.readSummary()

        self.assertIn("horde.bytes | 20", summary)
        self.assertIn("horde.saveNanoseconds | 3", summary)
        self.assertNotIn("ratio", summary)

    def testCompareNamesRunsOneSideLacks(self):
        self.writeRun("a", "S1", 1000, 1, 100)
        self.writeRun("a", "S4", 1000, 1, 100)
        self.writeRun("b", "S1", 1000, 1, 100)

        summaries = summarize.summarize(self.results, "A", "B")

        self.assertEqual(list(summaries), ["S1-1000"])
        self.assertIn("## Listed by one commit only\n\n- S4-1000\n", self.readSummary())

    def testCompareNamesRunsTheHarnessSkipped(self):
        self.writeRun("a", "S1", 1000, 1, 100)
        self.writeRun("b", "S1", 1000, 1, 100)

        with open(os.path.join(self.results, "one-side.txt"), "w", encoding="utf-8") as handle:
            handle.write("S4 1000\n")

        summarize.summarize(self.results, "A", "B")

        self.assertIn("## Listed by one commit only\n\n- S4-1000\n", self.readSummary())

    def testCompareOrdersAScenarioWithASuffixAfterItsBase(self):
        self.writeRun("a", "S8", 2000, 1, 100)
        self.writeRun("b", "S8w", 2000, 1, 100)
        self.writeRun("b", "S10", 2000, 1, 100)

        summarize.summarize(self.results, "A", "B")

        self.assertIn("## Listed by one commit only\n\n- S8-2000\n- S8w-2000\n- S10-2000\n", self.readSummary())


if __name__ == "__main__":
    unittest.main()
