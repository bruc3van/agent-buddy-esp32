import base64
import hashlib
import hmac
import json
import os
import secrets
import socket
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.error
import urllib.request
from pathlib import Path

from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey

import agent_bridge as bridge
import agy_hook

HERE = Path(__file__).resolve().parent


class OnboardingIntegration(unittest.TestCase):
    def test_agy_hook_normalized_paths(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            brain = root / "brain"
            logs = brain / "conv-1" / ".system_generated" / "logs"
            logs.mkdir(parents=True)
            link_brain = root / "brain-link"
            os.symlink(brain, link_brain)

            orig_brain = agy_hook.BRAIN
            agy_hook.BRAIN = link_brain
            try:
                ev = agy_hook.event_data(
                    "SessionStart",
                    {
                        "conversationId": "conv-1",
                        "transcriptPath": str(logs / "transcript.jsonl"),
                        "cwd": str(root),
                    },
                )
                self.assertIsNotNone(ev)
                self.assertEqual(ev["session_id"], "conv-1")

                cli_ev = agy_hook.event_data(
                    "SessionStart",
                    {
                        "conversationId": "conv-1",
                        "transcriptPath": str(root / "cli" / "transcript.jsonl"),
                    },
                )
                self.assertIsNone(cli_ev)
            finally:
                agy_hook.BRAIN = orig_brain

    def test_buddy_hooks_detection_and_messages(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            env = dict(os.environ, HOME=tmp, USERPROFILE=tmp, PATH="")
            r = subprocess.run(
                [sys.executable, str(HERE / "buddy.py"), "hooks", "on"],
                capture_output=True,
                text=True,
                env=env,
                check=False,
            )
            self.assertFalse((home / ".claude" / "settings.json").exists())
            if not Path("/Applications/Claude.app").exists():
                self.assertIn("没装 Claude Code，跳过", r.stdout)
            if Path("/Applications/Antigravity.app").exists():
                self.assertIn("检测到 Antigravity 桌面版但还没打开过", r.stdout)
            else:
                self.assertIn("没装 Antigravity，跳过", r.stdout)

            (home / ".gemini" / "antigravity").mkdir(parents=True)
            r1 = subprocess.run(
                [sys.executable, str(HERE / "buddy.py"), "hooks", "on", "--antigravity"],
                capture_output=True,
                text=True,
                env=env,
                check=True,
            )
            self.assertIn("Antigravity 桌面版 hooks 已注册", r1.stdout)
            r2 = subprocess.run(
                [sys.executable, str(HERE / "buddy.py"), "hooks", "on", "--antigravity"],
                capture_output=True,
                text=True,
                env=env,
                check=True,
            )
            self.assertIn("Antigravity 桌面版 hooks 已是最新", r2.stdout)

            web_prof = home / ".dsh" / "profiles" / "web"
            web_prof.mkdir(parents=True)
            (web_prof / "package.json").write_text('{"name":"web"}\n')
            r3 = subprocess.run(
                [sys.executable, str(HERE / "buddy.py"), "hooks", "on"],
                capture_output=True,
                text=True,
                env=env,
                check=False,
            )
            self.assertNotEqual(r3.returncode, 0)
            self.assertTrue("缺少 @deepseek-ai/dsh-hooks-claude-code" in r3.stdout or "安装插件失败" in r3.stdout)
            self.assertFalse((web_prof / "cordis.patch.yml").exists())

    def test_bridge_http_config_and_wifi_pair_ip(self):
        with tempfile.TemporaryDirectory() as tmp:
            orig_cfg = bridge.CONFIG_FILE
            orig_dev = bridge.DEVICE_FILE
            orig_port = bridge.NET_PORT
            orig_link = bridge.link
            orig_http_port = bridge.PORT
            bridge.CONFIG_FILE = os.path.join(tmp, "config.json")
            bridge.DEVICE_FILE = os.path.join(tmp, "device.json")
            bridge.link = bridge.Links()

            try:
                bridge.save_config({"port": "COM12", "net": "dial"})
                self.assertEqual(bridge.load_config()["port"], "COM12")
                self.assertEqual(bridge.net_mode(), "dial")

                with bridge.ThreadingHTTPServer(("127.0.0.1", 0), bridge.Handler) as server:
                    bridge.PORT = server.server_port
                    base = f"http://127.0.0.1:{bridge.PORT}"
                    th = threading.Thread(target=server.serve_forever, daemon=True)
                    th.start()
                    try:
                        with urllib.request.urlopen(base + "/status") as resp:
                            st = json.load(resp)
                            self.assertIn("ports", st)

                        req_wifi = urllib.request.Request(
                            base + "/wifi",
                            data=json.dumps({"ssid": "lab", "pass": "12345678"}).encode(),
                            headers={"Content-Type": "application/json"},
                            method="POST",
                        )
                        with self.assertRaises(urllib.error.HTTPError) as ctx:
                            urllib.request.urlopen(req_wifi)
                        self.assertEqual(ctx.exception.code, 400)
                        ctx.exception.close()

                        req_toast = urllib.request.Request(
                            base + "/toast?title=Test&body=Hello",
                            data=b"{}",
                            headers={"Content-Type": "application/json"},
                            method="POST",
                        )
                        with self.assertRaises(urllib.error.HTTPError) as ctx2:
                            urllib.request.urlopen(req_toast)
                        self.assertEqual(ctx2.exception.code, 503)
                        ctx2.exception.close()
                    finally:
                        server.shutdown()
                        th.join()

                # 用真实本地 TCP 服务器模拟板端验证 wifi_pair_cli(target_ip="127.0.0.1")
                bid = "a1b2c3"
                nb = secrets.token_hex(16)
                srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
                srv.bind(("127.0.0.1", 0))
                srv.listen(1)
                bridge.NET_PORT = srv.getsockname()[1]
                board_seen = {}

                def board_peer():
                    conn, _ = srv.accept()
                    with conn:
                        conn.sendall(f"BUDDY/2 {bid} {nb}\n".encode())
                        line = b""
                        while not line.endswith(b"\n"):
                            line += conn.recv(1024)
                        pair_line = line.decode().strip()
                        parts = pair_line.split()
                        pub_h = bytes.fromhex(parts[2])
                        sk_b = X25519PrivateKey.generate()
                        pub_b = sk_b.public_key().public_bytes_raw()
                        sh = sk_b.exchange(X25519PublicKey.from_public_bytes(pub_h))
                        mac = hmac.new(sh, f"sas|{bid}|{nb}|{pair_line}|{pub_b.hex()}".encode(), hashlib.sha256).digest()
                        board_seen["sas"] = int.from_bytes(mac[:4], "big") % 1000000
                        conn.sendall(f"PAIRKEY {pub_b.hex()}\n".encode())
                        conn.sendall(b"PAIROK\n")

                bt = threading.Thread(target=board_peer, daemon=True)
                bt.start()
                try:
                    rc = bridge.wifi_pair_cli("127.0.0.1")
                    self.assertEqual(rc, 0)
                    bt.join(timeout=3)
                    dev = bridge.load_device()
                    self.assertIsNotNone(dev)
                    self.assertEqual(dev["board_id"], bid)
                    self.assertEqual(dev["ip"], "127.0.0.1")
                    self.assertEqual(len(base64.b64decode(dev["key"])), 32)
                    self.assertIn("sas", board_seen)
                finally:
                    srv.close()
            finally:
                bridge.CONFIG_FILE = orig_cfg
                bridge.DEVICE_FILE = orig_dev
                bridge.NET_PORT = orig_port
                bridge.link = orig_link
                bridge.PORT = orig_http_port


if __name__ == "__main__":
    unittest.main()
