import json
import tempfile
import unittest
from pathlib import Path

import buddy


class DshHooksTest(unittest.TestCase):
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
