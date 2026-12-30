import os
import tempfile
import unittest
from pathlib import Path

from ue_blueprint_mcp.tools import e2e

LOG_LINES = [
    "2026.11.24-17.33.12.345 [Match] MyGameMode_0 SRV MatchStarted | players=2",
    "2026.11.24-17.33.13.001 [Player] PC_MyPlayerController_0 CLT ClaimRole | role=Human",
    "not a BPL line",
    "2026.11.24-17.40.00.000 [Match] MyGameMode_0 SRV MatchEnded | winner=TeamA",
]
EVENTS = e2e.parse_log_events(LOG_LINES)


class ParseLogEventsTests(unittest.TestCase):
    def test_extracts_category_and_event_and_skips_other_lines(self):
        self.assertEqual(
            EVENTS, [("Match", "MatchStarted"), ("Player", "ClaimRole"), ("Match", "MatchEnded")]
        )

    def test_widget_and_game_instance_events_have_no_network_role(self):
        lines = [
            "2026.12.26-12.44.46.275 [UI] MainMenuOverviewWidgetBP  Construct | ",
            "2026.12.26-13.21.06.63 [Match] MainGameInstance_C_0  LoadoutInit | details",
        ]
        self.assertEqual(
            e2e.parse_log_events(lines), [("UI", "Construct"), ("Match", "LoadoutInit")]
        )


class MatchExpectedInOrderTests(unittest.TestCase):
    def test_passes_when_expected_events_occur_in_order_with_gaps_allowed(self):
        matched, missing = e2e.match_expected_in_order(EVENTS, ["MatchStarted", "MatchEnded"])
        self.assertEqual(matched, ["MatchStarted", "MatchEnded"])
        self.assertIsNone(missing)

    def test_reports_first_event_that_is_out_of_order(self):
        matched, missing = e2e.match_expected_in_order(EVENTS, ["MatchEnded", "MatchStarted"])
        self.assertEqual(matched, ["MatchEnded"])
        self.assertEqual(missing, "MatchStarted")

    def test_category_qualifier_must_match(self):
        matched, missing = e2e.match_expected_in_order(EVENTS, ["Player:MatchStarted"])
        self.assertEqual(missing, "Player:MatchStarted")
        self.assertEqual(matched, [])


class SessionLogTests(unittest.TestCase):
    def test_picks_newest_log_written_since_launch(self):
        with tempfile.TemporaryDirectory() as tmp:
            logs = Path(tmp) / "Saved" / "Logs"
            logs.mkdir(parents=True)
            old, new = logs / "UniversalLogging_OLD.log", logs / "UniversalLogging_NEW.log"
            old.write_text("")
            new.write_text("")
            os.utime(old, (1000, 1000))
            os.utime(new, (2000, 2000))
            self.assertEqual(e2e._find_session_log([Path(tmp)], since=1500), new)
            self.assertIsNone(e2e._find_session_log([Path(tmp)], since=3000))

    def test_monitor_ignores_existing_logs_and_tracks_widget_events(self):
        with tempfile.TemporaryDirectory() as tmp:
            old = Path(tmp) / "UniversalLogging_OLD.log"
            old.write_text("2026 [UI] Widget  Click | old\n")
            try:
                result = e2e.monitor_standalone_log(
                    {"action": "begin", "log_dir": tmp, "expect": ["UI:Click"]}
                )
                self.assertEqual(result["state"], "waiting_for_log")
                old.write_text("2026 [UI] Widget  Click | changed\n")
                self.assertEqual(e2e.monitor_standalone_log({})["state"], "waiting_for_log")
                new = Path(tmp) / "UniversalLogging_NEW.log"
                new.write_text("2026 [UI] Widget  Click | new\n")
                status = e2e.monitor_standalone_log({})
                self.assertEqual(status["log"], str(new.resolve()))
                self.assertTrue(status["expectations_met"])
                self.assertEqual(status["recent_events"], [{"category": "UI", "event": "Click"}])
            finally:
                e2e.monitor_standalone_log({"action": "stop"})

    def test_monitor_requires_selection_if_multiple_new_logs_appear(self):
        with tempfile.TemporaryDirectory() as tmp:
            try:
                e2e.monitor_standalone_log({"action": "begin", "log_dir": tmp})
                first = Path(tmp) / "UniversalLogging_A.log"
                first.write_text("2026 [UI] Widget  Click | \n")
                self.assertTrue(e2e.monitor_standalone_log({})["success"])
                second = Path(tmp) / "UniversalLogging_B.log"
                second.write_text("2026 [UI] Widget  Click | \n")
                ambiguous = e2e.monitor_standalone_log({})
                self.assertFalse(ambiguous["success"])
                self.assertEqual(len(ambiguous["candidates"]), 2)
                self.assertEqual(
                    e2e.monitor_standalone_log({"log_file": str(second)})["log"],
                    str(second.resolve()),
                )
            finally:
                e2e.monitor_standalone_log({"action": "stop"})

    def test_monitor_matches_ordered_event_details_without_exposing_them_by_default(self):
        with tempfile.TemporaryDirectory() as tmp:
            try:
                e2e.monitor_standalone_log(
                    {
                        "action": "begin",
                        "log_dir": tmp,
                        "expect": [
                            "HubBeginPlay",
                            {"event": "HumanRoleSelectionClicked", "details_contains": "NewRow_2"},
                        ],
                    }
                )
                log = Path(tmp) / "UniversalLogging_NEW.log"
                log.write_text(
                    "2026 [Match] Mode SRV HubBeginPlay | \n"
                    "2026 [Match] Widget  HumanRoleSelectionClicked | NewRow_1\n"
                )
                status = e2e.monitor_standalone_log({})
                self.assertFalse(status["expectations_met"])
                self.assertNotIn("details", status["recent_events"][-1])
                with log.open("a") as stream:
                    stream.write("2026 [Match] Widget  HumanRoleSelectionClicked | NewRow_2\n")
                status = e2e.monitor_standalone_log({"include_details": True})
                self.assertTrue(status["expectations_met"])
                self.assertEqual(status["recent_events"][-1]["details"], "NewRow_2")
            finally:
                e2e.monitor_standalone_log({"action": "stop"})

    def test_monitor_rejects_invalid_expectations(self):
        with tempfile.TemporaryDirectory() as tmp:
            for expected in [[{"event": ""}], [{"event": "x", "details_contains": ""}], [":x"]]:
                result = e2e.monitor_standalone_log(
                    {"action": "begin", "log_dir": tmp, "expect": expected}
                )
                self.assertFalse(result["success"])


if __name__ == "__main__":
    unittest.main()
