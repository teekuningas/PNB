#!/usr/bin/env python3
"""The screen matrix's geometry audit, on pictures made up here: each fault it names is found, and what is no fault
(a scrolled text clipped to its pane, a label inside its button, a shadow) is left alone.

    python3 tools/visual/test_matrix_audit.py
"""

import tempfile
import unittest
from pathlib import Path

import matrix_audit


def picture(*lines):
    """A geometry.tsv of one shot on a 1000x500 picture whose safe part starts 40 units in from the left."""
    rows = ["s\tframe\t0\t0\t1000\t500\t\t\t\t\t", "s\tsafe\t40\t0\t960\t500\t\t\t\t\t"]
    rows += [f"s\t{line}" for line in lines]
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "geometry.tsv"
        path.write_text("\n".join(rows) + "\n", encoding="utf-8")
        return matrix_audit.read_geometry(path)["s"]


def kinds(*lines):
    return sorted(kind for kind, _ in matrix_audit.geometry_faults(picture(*lines)))


class GeometryAudit(unittest.TestCase):
    def test_a_calm_picture_has_no_fault(self):
        self.assertEqual(kinds(
            "control\t100\t100\t200\t60\t\t\t\t\tPlay",
            "text\t120\t110\t80\t40\t\t\t\t\tPlay",
            "control\t320\t100\t200\t60\t\t\t\t\tBack",
            "text\t340\t110\t80\t40\t\t\t\t\tBack",
        ), [])

    def test_a_text_off_the_picture_and_under_the_device(self):
        self.assertEqual(kinds("text\t950\t10\t80\t30\t\t\t\t\tWide words"), ["text off the picture"])
        self.assertEqual(kinds("text\t10\t10\t80\t30\t\t\t\t\tBy the camera"), ["text under the device"])

    def test_texts_over_each_other_but_not_a_shadow(self):
        self.assertEqual(kinds(
            "text\t100\t100\t120\t30\t\t\t\t\tTAUKO",
            "text\t150\t110\t120\t30\t\t\t\t\tReady",
        ), ["text over text"])
        self.assertEqual(kinds(
            "text\t100\t100\t120\t30\t\t\t\t\tTitle",
            "text\t102\t102\t120\t30\t\t\t\t\tTitle",
        ), [])

    def test_a_text_spilling_out_of_its_control(self):
        self.assertEqual(kinds(
            "control\t100\t100\t100\t60\t\t\t\t\tStart",
            "text\t120\t110\t140\t40\t\t\t\t\tStart Season",
        ), ["text out of its control"])

    def test_controls_over_each_other_and_off_the_picture(self):
        self.assertEqual(kinds(
            "control\t100\t100\t200\t60\t\t\t\t\tKallo",
            "control\t100\t140\t200\t60\t\t\t\t\tExport",
        ), ["control over control"])
        self.assertEqual(kinds("control\t900\t100\t200\t60\t\t\t\t\tFar"), ["control off the picture"])
        self.assertEqual(kinds("control\t10\t100\t80\t60\t\t\t\t\tNotch"), ["control under the device"])

    def test_a_text_scrolled_in_its_pane_counts_only_where_it_shows(self):
        # Half of the row's words lie past the pane's foot, under the dock's button: the clip hides that half.
        self.assertEqual(kinds(
            "text\t100\t180\t120\t40\t100\t0\t400\t200\tKallo",
            "control\t100\t210\t200\t60\t\t\t\t\tExport",
            "text\t120\t220\t80\t30\t\t\t\t\tExport",
        ), [])
        # Wholly scrolled away, it is not in the picture at all.
        self.assertEqual(kinds("text\t100\t600\t120\t40\t100\t0\t400\t200\tGone"), [])


if __name__ == "__main__":
    unittest.main()
