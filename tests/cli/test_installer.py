"""Exercise SDK installation without network access."""
import hashlib
import os
import platform
import subprocess
import tarfile
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


@unittest.skipUnless(platform.system() in ("Linux", "Darwin"), "Unix installer")
class InstallerTests(unittest.TestCase):
    def test_verified_sdk_and_checksum_failure(self):
        machine = platform.machine().lower()
        arch = {"x86_64": "x64", "aarch64": "arm64", "arm64": "arm64"}.get(machine)
        if not arch:
            self.skipTest("No SDK for this architecture")
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            sdk = root / "sdk"
            for name in ("bin/termage", "include/termage.h", "include/termage/termage.hpp",
                         "lib/cmake/termage/termageConfig.cmake"):
                path = sdk / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text("fixture\n")
            (sdk / "bin/termage").chmod(0o755)
            archive = root / "sdk.tar.gz"
            with tarfile.open(archive, "w:gz") as tar:
                tar.add(sdk, arcname=".")
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            checksum = root / "sdk.sha256"
            checksum.write_text(digest + "  sdk.tar.gz\n")
            tools = root / "tools"
            tools.mkdir()
            curl = tools / "curl"
            curl.write_text("""#!/usr/bin/env python3
import os, shutil, sys
args = sys.argv[1:]
out = args[args.index('-o') + 1]
if '-w' in args:
    shutil.copyfile(os.environ['CHECKSUM'], out)
    print('200', end='')
else:
    shutil.copyfile(os.environ['ARCHIVE'], out)
""")
            curl.chmod(0o755)
            env = dict(os.environ, PATH=str(tools) + os.pathsep + os.environ["PATH"],
                       CHECKSUM=str(checksum), ARCHIVE=str(archive))
            prefix = root / "install"
            command = ["sh", str(ROOT / "scripts/install.sh"), "--version", "1.2.3",
                       "--prefix", str(prefix)]
            result = subprocess.run(command, env=env, capture_output=True, timeout=20, check=False)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(os.access(prefix / "bin/termage", os.X_OK))
            self.assertTrue((prefix / "include/termage/termage.hpp").is_file())
            checksum.write_text("0" * 64 + "  sdk.tar.gz\n")
            env["CHECKSUM"] = str(checksum)
            result = subprocess.run(command[:-1] + [str(root / "rejected")], env=env, check=False,
                                    capture_output=True, timeout=20)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(b"checksum mismatch", result.stderr)
            self.assertFalse((root / "rejected").exists())


if __name__ == "__main__":
    unittest.main()
