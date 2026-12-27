"""
Prebuild script: works out the build number from git and writes it to version_build.h.

The build number is the number of commits since the one that last changed the version in version.h. That
commit is build 0. The same commit always gives the same number. version_build.h is ignored by git, so a
build leaves nothing to check in. release.py changes the version.
"""
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
VERSION_H = ROOT / "version.h"
OUTPUT = ROOT / "version_build.h"


def git(*args):
    result = subprocess.run(["git", *args], cwd=ROOT, capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"git {args[0]} failed: {result.stderr.strip() or result.stdout.strip()}")
    return result.stdout.strip()


def read_version():
    """Returns [major, minor, patch] from version.h."""
    text = VERSION_H.read_text()
    return [int(re.search(rf"#define FW_VERSION_{part}\s+(\d+)", text).group(1))
            for part in ("MAJOR", "MINOR", "PATCH")]


def version_commit():
    """Returns the commit that brought the current version into this branch."""
    if git("rev-parse", "--is-shallow-repository") == "true":
        sys.exit("This clone has no full history, so commits cannot be counted. Run: git fetch --unshallow")

    # -G finds commits that added or removed a matching line, so other edits to version.h do not count.
    # -m --first-parent makes a merged pull request count as one change, made by its merge commit.
    return git("log", "-1", "--format=%H", "-m", "--first-parent", "-G", "#define FW_VERSION_", "--", "version.h")


def uncommitted_changes():
    # The VS Code Arduino extension rewrites c_cpp_properties.json, which does not affect the firmware.
    return git("status", "--porcelain", "--untracked-files=no", "--",
               ".", ":(exclude).vscode/c_cpp_properties.json")


def build_info():
    """Returns the build number and the short commit hash, with a * if there are uncommitted changes."""
    if not (ROOT / ".git").exists():
        # For example a ZIP download from GitHub.
        print("Not a git clone, so the build number is 0", file=sys.stderr)
        return 0, "unknown"

    number = int(git("rev-list", "--count", f"{version_commit()}..HEAD"))
    commit = git("rev-parse", "--short=7", "HEAD")
    return number, commit + ("*" if uncommitted_changes() else "")


def main():
    number, commit = build_info()
    content = (
        "// Written by build_number.py before each build. Do not edit or check in.\n"
        "#pragma once\n\n"
        f"#define FW_GIT_BUILD_NUMBER {number}\n"
        f'#define FW_GIT_BUILD_COMMIT "{commit}"\n'
    )

    # Leave the file alone if nothing changed, so version.cpp is not compiled again.
    if not OUTPUT.exists() or OUTPUT.read_text() != content:
        OUTPUT.write_text(content)

    print("Firmware version: {}.{}.{}.{}+{}".format(*read_version(), number, commit))


if __name__ == "__main__":
    main()
