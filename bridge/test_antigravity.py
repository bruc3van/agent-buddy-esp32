import json
import os
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.request
from pathlib import Path

import agent_bridge as bridge

HERE = Path(__file__).resolve().parent


class AntigravityIntegration(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.home = Path(tmp.name)
        self.env = dict(os.environ, HOME=tmp.name, USERPROFILE=tmp.name)
        self.gemini = self.home / ".gemini"
        self.brain = self.gemini / "antigravity" / "brain"
        self.brain.mkdir(parents=True)
        self.hooks = self.gemini / "config" / "hooks.json"
        self.hooks.parent.mkdir()

    def configure(self, action):
        subprocess.run([sys.executable, str(HERE / "buddy.py"), "hooks", action, "--antigravity"],
                       check=True, env=self.env)
        return json.loads(self.hooks.read_text())

    def test_quota_windows(self):
        quota = bridge.agy_usage([
            {"buckets": [{"id": "gemini-weekly", "remaining_fraction": 0, "reset_time": "2026-12-20T01:13:49Z"},
                         {"id": "gemini-5h", "remaining_fraction": 0.995685, "reset_time": "2026-12-13T16:14:58Z"}]},
            {"buckets": [{"id": "3p-5h", "remaining_fraction": 1}, {"id": "3p-weekly", "remaining_fraction": 0.096}]}
        ])
        self.assertEqual(quota["3p"], {"h5": 0, "d7": 90.4})
        self.assertEqual(quota["gemini"]["h5"], 0.4315)
        self.assertEqual(quota["gemini"]["d7"], 100)
        self.assertEqual(quota["gemini"]["h5r"], 1797178498)
        self.assertEqual(bridge.agy_usage([]), {})

    def test_install_uninstall(self):
        other = {"lint": {"enabled": False, "Stop": [{"command": "echo {}"}]}}
        self.hooks.write_text(json.dumps(other))
        cfg = self.configure("on")
        self.assertEqual(self.configure("on"), cfg)
        self.assertEqual(len(list(self.hooks.parent.glob("*.bak-*"))), 1)
        group = cfg["agent-buddy"]
        self.assertEqual(group["PreToolUse"][0]["matcher"], ".*")
        self.assertIn("agy_hook.py", group["Stop"][0]["command"])
        self.assertEqual(self.configure("off"), other)
        self.assertFalse((self.gemini / "antigravity-cli").exists())

    def test_desktop_hooks(self):
        bridge.link = bridge.Links()
        with bridge.ThreadingHTTPServer(("127.0.0.1", 0), bridge.Handler) as server:
            bridge.PORT = server.server_port
            url = f"http://127.0.0.1:{bridge.PORT}"
            worker = threading.Thread(target=server.serve_forever, daemon=True)
            worker.start()
            try:
                def send(name, sid, **fields):
                    path = self.brain / sid / ".system_generated/logs/transcript_full.jsonl"
                    data = {"conversationId": sid, "cwd": "/work/sample", "modelName": "gemini-test", "transcriptPath": str(path)}
                    data.update(fields)
                    proc = subprocess.run([sys.executable, "-c", "import agy_hook,sys;agy_hook.main(*sys.argv[1:])",
                                           name, url + "/antigravity"], input=json.dumps(data), text=True, cwd=HERE,
                                          check=True, capture_output=True, env=self.env)
                    result = json.loads(proc.stdout)
                    if name == "PreToolUse":
                        self.assertEqual(result, {"decision": "allow"})
                    with urllib.request.urlopen(url + "/status") as response:
                        return json.load(response)["antigravity"]

                self.assertEqual(send("PreInvocation", "other", transcriptPath="/cli/log")["sessions"], 0)
                self.assertEqual(send("PreInvocation", "child", rootConversationId="main")["sessions"], 0)
                plain = self.brain / "main/.system_generated/logs/transcript.jsonl"
                self.assertEqual(send("SessionStart", "main", transcriptPath=str(plain))["detail"], "新会话已开始")
                turn = send("PreInvocation", "main")
                self.assertEqual(turn["state"], "thinking")
                self.assertEqual(turn["proj"], "sample")
                self.assertEqual(turn["model"], "gemini-test")
                command = {"name": "run_command", "args": {"CommandLine": "npm test"}}
                work = send("PreToolUse", "main", toolCall=command)
                self.assertEqual((work["label"], work["detail"]), ("运行命令", "npm test"))
                send("PostToolUse", "main", toolCall=command, error="exit 1")
                self.assertEqual(send("PreInvocation", "main")["started"], turn["started"])
                edit = {"name": "edit_file", "args": {"Path": "/tmp/main.py", "Replacement": "private"}}
                self.assertEqual(send("PreToolUse", "main", toolCall=edit)["detail"], "main.py")
                ask = {"name": "ask_question", "args": {"questions": [{"question": "选哪个？"}]}}
                self.assertEqual(send("PreToolUse", "main", toolCall=ask)["detail"], "选哪个？")
                other = send("PreInvocation", "other")
                self.assertEqual((other["state"], other["sessions"]), ("waiting", 2))
                send("PostToolUse", "main", toolCall=ask)
                send("Stop", "other", terminationReason="USER_CANCELED")
                self.assertEqual(send("Stop", "main", fullyIdle=False)["dn"], 0)
                log = self.brain / "main/.system_generated/logs/transcript_full.jsonl"
                log.parent.mkdir(parents=True)
                log.write_text('{"type":"PLANNER_RESPONSE","input_tokens":500}\n{"type":"USER_INPUT"}\n'
                               '{"type":"PLANNER_RESPONSE","input_tokens":13,"output_tokens":8,"cache_read_tokens":7}\n'
                               '{"type":"PLANNER_RESPONSE","input_tokens":19,"output_tokens":2}\n')
                done = send("Stop", "main", terminationReason="NO_TOOL_CALL", fullyIdle=True)
                self.assertEqual((done["state"], done["dn"], done["tin"], done["tout"], done["cache"]),
                                 ("done", 1, "32", "10", "7"))
                self.assertEqual(send("Stop", "main")["dn"], 1)
                send("PreInvocation", "main")
                failure = send("Stop", "main", terminationReason="ERROR")
                self.assertEqual((failure["state"], failure["dn"]), ("error", 1))
                bridge.set_agent_mask(7)
                self.assertEqual(send("PreInvocation", "muted")["sessions"], 0)
                bridge.set_agent_mask(8)
                self.assertEqual(send("PreInvocation", "only")["sessions"], 1)
                send("Stop", "only", terminationReason="USER_CANCELED")
            finally:
                server.shutdown()
                worker.join()
                bridge.set_agent_mask(bridge.ALL_AGENTS)


if __name__ == "__main__":
    unittest.main()
