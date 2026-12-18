import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import buddy


class DshHooksTest(unittest.TestCase):
    def test_matrix_desktop_only(self):
        with tempfile.TemporaryDirectory() as root:
            env = dict(os.environ, HOME=root, USERPROFILE=root, LOCALAPPDATA=root)
            home = Path(root) / ".dsmatrix/dsh"
            profile = home / "profiles/desktop"
            profile.mkdir(parents=True)
            (profile / "package.json").write_text("{}")
            for pkg in (buddy.DSH_PLUGIN, buddy.DSH_PROTOCOL):
                module = profile / "node_modules" / pkg
                module.mkdir(parents=True)
                (module / "package.json").write_text('{"version":"0.3.0-rc.3"}')
            patch = profile / "cordis.patch.yml"
            hooks = home / "agent-buddy-hooks.json"
            other = "- id: ui-cua\n  config:\n    enabled: true\n"
            block = buddy.dsh_block(hooks.as_posix())
            legacy = block[block.index("- insert:"):block.rindex(buddy.DSH_MARK)].replace('"', '')
            patch.write_text(legacy + other, encoding="utf-8")
            cmd = [sys.executable, buddy.__file__, "hooks", "--dsmatrix"]
            for _ in range(2):
                subprocess.run(cmd + ["on"], env=env, check=True, capture_output=True)
                self.assertEqual(patch.read_text(encoding="utf-8"), other + block)
                self.assertEqual(json.loads(hooks.read_text(encoding="utf-8")), json.loads(buddy.dsh_hooks_json()))
            subprocess.run(cmd + ["off"], env=env, check=True, capture_output=True)
            self.assertEqual(patch.read_text(encoding="utf-8"), other)
            self.assertFalse(hooks.exists())
            self.assertFalse((Path(root) / ".dsh").exists())

    def test_repair_and_remove_duplicate_registration(self):
        with tempfile.TemporaryDirectory() as root:
            path = Path(root) / "cordis.patch.yml"
            block = buddy.dsh_block("C:/用户/agent-buddy-hooks.json")
            orphan = block[block.index("- insert:"):]
            other = "- insert:\n    - id: other\n      name: other\n"
            original = orphan + other + block.replace("5000\n", "5000\n\n")
            path.write_text(original, encoding="utf-8")
            changed, backup = buddy.dsh_patch_edit(str(path), True, block)
            self.assertTrue(changed)
            self.assertEqual(Path(backup).read_text(encoding="utf-8"), original)
            self.assertEqual(path.read_text(encoding="utf-8"), other + block)
            self.assertEqual(buddy.dsh_patch_edit(str(path), True, block), (False, None))
            buddy.dsh_patch_edit(str(path), False)
            self.assertEqual(path.read_text(encoding="utf-8"), other)

    def test_upgrade_bundle(self):
        with tempfile.TemporaryDirectory() as root:
            profile = Path(root) / "profiles" / "web"
            profile.mkdir(parents=True)
            bundle = Path(root) / "agent-buddy-bundle"
            bundle.mkdir()
            spec = "file:" + bundle.as_posix()
            manifest = {"dependencies": {buddy.DSH_BUNDLE: spec}}
            (profile / "package.json").write_text(json.dumps(manifest), encoding="utf-8")
            pkg = {"name": buddy.DSH_BUNDLE, "dependencies": {buddy.DSH_PLUGIN: "0.2.2-rc.3", "other": "1"}}
            path = bundle / "package.json"
            path.write_text(json.dumps(pkg), encoding="utf-8")
            for version in ("0.3.0-rc.1", "0.3.0"):
                self.assertEqual(buddy.dsh_bundle_spec(profile, bundle, version), spec)
                deps = json.loads(path.read_text(encoding="utf-8"))["dependencies"]
                self.assertEqual(deps, {buddy.DSH_PLUGIN: version, buddy.DSH_PROTOCOL: version, "other": "1"})
