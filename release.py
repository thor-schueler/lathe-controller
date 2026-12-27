"""
Raises the version in version.h and commits it, similar to npm version. It never pushes.

  python release.py patch    0.4.0 -> 0.4.1
  python release.py minor    0.4.1 -> 0.5.0
  python release.py major    0.5.0 -> 1.0.0
  python release.py tag      tags the version that is already on master

On master, the new commit is also tagged. On any other branch it is not, because merging a pull request
can create a different commit. After the merge, update master and run "python release.py tag" there.
"""
import re
import sys

from build_number import VERSION_H, git, read_version, uncommitted_changes, version_commit

RELEASE_BRANCH = "master"
PARTS = ("major", "minor", "patch")


def tag_name(version):
    return "v" + ".".join(map(str, version))


def check_tag_is_free(tag):
    if git("tag", "--list", tag):
        sys.exit(f"The tag {tag} already exists.")


def bump(version, part):
    """Returns the version with one part raised and the parts after it set to 0."""
    index = PARTS.index(part)
    return version[:index] + [version[index] + 1] + [0] * (len(PARTS) - index - 1)


def write_version(version):
    # Work on bytes to keep the line endings of the file.
    text = VERSION_H.read_bytes()
    for part, value in zip(PARTS, version):
        text = re.sub(rf"(#define FW_VERSION_{part.upper()}\s+)\d+".encode(),
                      lambda match: match.group(1) + str(value).encode(), text)
    VERSION_H.write_bytes(text)


def release(part, on_master):
    if uncommitted_changes():
        sys.exit("There are uncommitted changes. Commit or stash them first.")

    version = bump(read_version(), part)
    tag = tag_name(version)
    check_tag_is_free(tag)

    write_version(version)
    git("commit", "-m", f"chore(release): {tag[1:]}", "--", "version.h")
    print(f"Committed release {tag[1:]}.")

    if on_master:
        create_tag(tag, "HEAD")
    else:
        print(f"Not tagged, because this branch is not {RELEASE_BRANCH}. After merging it, update "
              f"{RELEASE_BRANCH} and run there: python release.py tag")


def create_tag(tag, commit):
    git("tag", "-a", tag, "-m", f"Release {tag[1:]}", commit)
    print(f"Tagged {git('rev-parse', '--short=7', commit)} as {tag}. To publish it:\n"
          f"  git push --atomic origin {RELEASE_BRANCH} {tag}")


def main():
    if len(sys.argv) != 2 or sys.argv[1] not in (*PARTS, "tag"):
        sys.exit(__doc__.strip())

    on_master = git("branch", "--show-current") == RELEASE_BRANCH
    if sys.argv[1] != "tag":
        release(sys.argv[1], on_master)
    elif not on_master:
        sys.exit(f"Switch to {RELEASE_BRANCH} first, so that the tag is on the merged commit.")
    else:
        tag = tag_name(read_version())
        check_tag_is_free(tag)
        create_tag(tag, version_commit())


if __name__ == "__main__":
    main()
