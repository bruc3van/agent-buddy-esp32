import json
import tempfile
import unittest
from pathlib import Path

import agent_bridge as bridge


class CodexApprovalIntegration(unittest.TestCase):
    def test_permission_request_uses_current_turn(self):
        sid = "codex-test"
        self.addCleanup(bridge.handle_hook, {"session_id": sid, "hook_event_name": "SessionEnd"}, "codex")
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / f"rollout-{sid}.jsonl"
            turns = ("auto_review", "user", "guardian_subagent")
            with path.open("w") as transcript:
                for turn, reviewer in enumerate(turns):
                    payload = {"turn_id": str(turn), "approvals_reviewer": reviewer}
                    print(json.dumps({"type": "turn_context", "payload": payload}), file=transcript)

            event = {"session_id": sid, "transcript_path": str(path), "tool_name": "Bash", "tool_input": {"command": "pwd"}}
            request = dict(event, hook_event_name="PermissionRequest")
            bridge.handle_hook(dict(event, hook_event_name="PreToolUse"), "codex")
            for turn in ("0", "2"):
                bridge.handle_hook(dict(request, turn_id=turn), "codex")
                self.assertEqual(bridge.aggregate("codex")["state"], "working")
                self.assertNotIn(sid, bridge.alert_at)

            bridge.handle_hook(dict(request, turn_id="1"), "codex")
            self.assertEqual(bridge.aggregate("codex")["state"], "waiting")
            self.assertIn(sid, bridge.waiting_since)
            bridge.handle_hook(dict(event, hook_event_name="PostToolUse"), "codex")
            self.assertNotIn(sid, bridge.waiting_since)

            bridge.handle_hook(dict(request, turn_id="missing"), "codex")
            self.assertEqual(bridge.aggregate("codex")["label"], "等你确认")
            bridge.handle_hook(dict(event, hook_event_name="PreToolUse", tool_name="request_user_input_async"), "codex")
            bridge.handle_hook(dict(request, turn_id="2"), "codex")
            self.assertEqual(bridge.aggregate("codex")["label"], "等你回复")
