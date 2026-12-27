"""
Tests build_number.py and release.py, each time in a new git repository that has a copy of them.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class VersionScripts(unittest.TestCase):
    def setUp(self):
        # the temporary folder can have read-only files from git, which Windows does not like to delete
        folder = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
        self.addCleanup(folder.cleanup)
        self.repository = Path(folder.name) / "repository"
        self.repository.mkdir()
        self.environment = {name: value for name, value in os.environ.items() if not name.startswith("GIT_")}
        # only use the settings from below, not those of the computer
        self.environment.update(GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1", PYTHONDONTWRITEBYTECODE="1")

        for name in ("build_number.py", "release.py", "version.h"):
            shutil.copy(ROOT / name, self.repository)
        self.write(".gitignore", "version_build.h\n")
        self.set_version(1, 2, 3)
        self.git("init", "-q", "-b", "master")
        self.git("config", "user.name", "Test")
        self.git("config", "user.email", "test@example.com")
        self.git("config", "core.autocrlf", "false")
        self.commit("first")

    def write(self, name, text):
        (self.repository / name).write_text(text)

    def git(self, *args):
        result = subprocess.run(["git", *args], cwd=self.repository, env=self.environment, capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        return result.stdout.strip()

    def commit(self, name):
        self.write("file.txt", name)
        self.git("add", "-A")
        self.git("commit", "-q", "-m", name)

    def run_script(self, *args, fails=False):
        result = subprocess.run([sys.executable, *args], cwd=self.repository, env=self.environment, capture_output=True, text=True)
        self.assertEqual(result.returncode != 0, fails, result.stdout + result.stderr)
        return result.stdout + result.stderr

    def set_version(self, *version):
        text = (self.repository / "version.h").read_text()
        for part, value in zip(("MAJOR", "MINOR", "PATCH"), version):
            text = re.sub(rf"(#define FW_VERSION_{part}\s+)\d+", rf"\g<1>{value}", text)
        self.write("version.h", text)

    def version(self):
        text = (self.repository / "version.h").read_text()
        return ".".join(re.findall(r"#define FW_VERSION_\w+\s+(\d+)", text))

    def build(self):
        """Returns the build number and the commit that build_number.py has written."""
        self.run_script("build_number.py")
        text = (self.repository / "version_build.h").read_text()
        return (int(re.search(r"FW_GIT_BUILD_NUMBER (\d+)", text)[1]), re.search(r'FW_GIT_BUILD_COMMIT "(.*)"', text)[1])

    # build_number.py

    def test_build_number_counts_commits_since_the_version(self):
        self.assertEqual(self.build()[0], 0)
        self.commit("second")
        self.commit("third")
        self.assertEqual(self.build(), (2, self.git("rev-parse", "--short=7", "HEAD")))
        self.set_version(1, 2, 4)
        self.commit("new version")
        self.assertEqual(self.build()[0], 0)

    def test_other_changes_to_version_h_do_not_count_as_a_new_version(self):
        self.commit("second")
        with open(self.repository / "version.h", "a") as file:
            file.write("\n// a comment\n")
        self.commit("comment")
        self.assertEqual(self.build()[0], 2)

    def test_merge_of_a_new_version_is_build_0(self):
        self.git("switch", "-q", "-c", "release")
        self.set_version(1, 3, 0)
        self.commit("new version")
        self.git("switch", "-q", "master")
        self.git("merge", "-q", "--no-ff", "-m", "merge", "release")
        self.assertEqual(self.build()[0], 0)

    def test_uncommitted_changes_are_marked(self):
        self.assertFalse(self.build()[1].endswith("*"))
        self.write("file.txt", "changed")
        self.assertTrue(self.build()[1].endswith("*"))

    def test_the_file_is_only_written_if_something_changed(self):
        self.build()
        output = self.repository / "version_build.h"
        os.utime(output, (1000, 1000))
        self.build()
        self.assertEqual(output.stat().st_mtime, 1000)
        self.commit("second")
        self.build()
        self.assertNotEqual(output.stat().st_mtime, 1000)

    def test_build_number_works_without_git(self):
        (self.repository / ".git").rename(self.repository.parent / "moved")
        self.assertEqual(self.build(), (0, "unknown"))

    def test_shallow_clone_is_refused(self):
        self.commit("second")
        clone = self.repository.parent / "clone"
        self.git("clone", "-q", "--depth", "1", self.repository.as_uri(), str(clone))
        self.repository = clone
        self.assertIn("git fetch --unshallow", self.run_script("build_number.py", fails=True))

    # release.py

    def test_release_raises_one_part_and_resets_the_next(self):
        for part, expected in (("patch", "1.2.4"), ("minor", "1.3.0"), ("major", "2.0.0")):
            with self.subTest(part):
                self.run_script("release.py", part)
                self.assertEqual(self.version(), expected)
                self.assertEqual(self.git("log", "-1", "--format=%s"), f"chore(release): {expected}")
                self.assertEqual(self.git("tag", "--points-at", "HEAD"), f"v{expected}")
                self.assertEqual(self.git("status", "--porcelain"), "")
                self.assertEqual(self.build()[0], 0)

    def test_release_on_a_branch_is_tagged_after_the_merge(self):
        self.git("switch", "-q", "-c", "release")
        self.run_script("release.py", "minor")
        self.assertEqual(self.git("tag"), "")
        self.assertIn("Switch to master", self.run_script("release.py", "tag", fails=True))

        self.git("switch", "-q", "master")
        self.git("merge", "-q", "--squash", "release")
        self.git("commit", "-q", "-m", "squashed")
        merged = self.git("rev-parse", "HEAD")
        self.commit("something else")
        self.run_script("release.py", "tag")
        self.assertEqual(self.git("rev-list", "-1", "v1.3.0"), merged)

    def test_release_is_refused_with_uncommitted_changes(self):
        self.write("file.txt", "changed")
        self.assertIn("uncommitted changes", self.run_script("release.py", "patch", fails=True))
        self.assertEqual(self.version(), "1.2.3")

    def test_release_is_refused_if_the_tag_exists(self):
        self.git("tag", "v1.2.4")
        self.assertIn("already exists", self.run_script("release.py", "patch", fails=True))
        self.assertEqual(self.version(), "1.2.3")

    def test_release_keeps_the_line_endings(self):
        path = self.repository / "version.h"
        path.write_bytes(path.read_bytes().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n"))
        self.commit("windows")
        self.run_script("release.py", "patch")
        self.assertNotIn(b"\n", path.read_bytes().replace(b"\r\n", b""))

    def test_release_explains_itself_without_a_valid_command(self):
        self.assertIn("python release.py minor", self.run_script("release.py", fails=True))
        self.run_script("release.py", "everything", fails=True)
        self.assertEqual(self.version(), "1.2.3")


if __name__ == "__main__":
    unittest.main()
