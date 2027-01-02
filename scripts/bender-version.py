"""AI-authored release planning for trusted Bender master builds."""
import argparse
import os
from pathlib import Path
import re
import subprocess


def trusted(env):
    return (env.get("GITHUB_REPOSITORY") == "metacritical/Bender"
            and env.get("GITHUB_EVENT_NAME") == "push"
            and env.get("GITHUB_REF") == "refs/heads/master")


def git(*args):
    return subprocess.check_output(["git", *args], encoding="utf8", errors="replace").strip()


def impact(message):
    subject = message.splitlines()[0] if message else ""
    if (re.match(r"^[\w-]+(?:\([^)]*\))?!:", subject)
            or re.search(r"(?im)^BREAKING[ -]CHANGE:", message)
            or re.match(r"(?i)^(breaking:|major:|break compatibility\b)", subject)):
        return 2
    if re.match(r"(?i)^(feat(?:ure)?(?:\([^)]*\))?:|minor:|(?:add|introduce|implement|enable|support)\b)", subject):
        return 1
    return 0


def plan():
    if git("rev-parse", "--is-shallow-repository") != "false":
        raise SystemExit("Full Git history and release tags required")
    tags = {}
    previews = {}
    for tag in git("tag", "--list", "v*").splitlines():
        preview = re.fullmatch(r"v(\d+\.\d+\.\d+)-(alpha|beta|rc)\.\d+", tag)
        if preview:
            previews[git("rev-parse", tag + "^{commit}")] = preview.groups()
        if re.fullmatch(r"v(?:0|[1-9]\d*)(?:\.(?:0|[1-9]\d*)){2}", tag):
            key = git("rev-parse", tag + "^{commit}")
            tags[key] = max(tags.get(key, ()), tuple(map(int, tag[1:].split("."))))
    previous = None
    for distance, commit in enumerate(git("rev-list", "--first-parent", "HEAD").splitlines()):
        if commit in tags:
            break
        if not previous and commit in previews:
            previous = (commit, *previews[commit])
    else:
        raise SystemExit("No stable Bender tag on first-parent history")
    major, minor, patch = tags[commit]
    if not distance:
        return f"{major}.{minor}.{patch}", "already tagged"
    messages = git("log", "--format=%B%x00", commit + "..HEAD").split("\0")
    level = max(impact(m.strip()) for m in messages)
    target = (f"{major+1}.0.0" if level == 2 else
              f"{major}.{minor+1}.0" if level == 1 else f"{major}.{minor}.{patch+1}")
    stage = "alpha"
    if previous:
        rev, last_target, last_stage = previous
        if rev == git("rev-parse", "HEAD"):
            raise SystemExit("Already tagged")
        changes = git("log", "--format=%B%x00", rev + "..HEAD").split("\0")
        if last_target == target and not any(impact(m.strip()) for m in changes):
            stage = {"alpha": "beta", "beta": "rc", "rc": "stable"}[last_stage]
    return version(target, distance, stage), ("patch", "minor", "major")[level]


def version(target, distance, stage):
    return target if not distance or stage == "stable" else f"{target}-{stage}.{distance}"


def verify_tag(env):
    """A pushed release tag packages an existing master revision unchanged."""
    tag = env.get("GITHUB_REF", "").removeprefix("refs/tags/")
    if (env.get("GITHUB_REPOSITORY") != "metacritical/Bender"
            or env.get("GITHUB_EVENT_NAME") != "push"
            or env.get("GITHUB_REF") != "refs/tags/" + tag
            or not re.fullmatch(r"v(?:0|[1-9][0-9]*)(?:\.(?:0|[1-9][0-9]*)){2}(?:-(?:alpha|beta|rc)\.[0-9]+)?", tag)):
        raise SystemExit("Expected a Bender release tag push")
    head = git("rev-parse", "HEAD")
    if (head != env.get("GITHUB_SHA") or head != git("rev-parse", "refs/tags/" + tag + "^{commit}")
            or git("merge-base", head, "origin/master") != head):
        raise SystemExit("Tag must identify this verified revision on master")
    if (f'#define BENDER_VERSION "{tag[1:]}"' not in Path("src/conf/benderconf.h").read_text().splitlines()
            or f"  version : '{tag[1:]}')" not in Path("meson.build").read_text().splitlines()):
        raise SystemExit("Tag must match the compiler and Meson versions")
    return tag


def packages(value):
    tag = "v" + value
    base = "https://github.com/metacritical/Bender/releases"
    label = "Preview" if "-" in tag else "Bender"
    links = [f"**[{label} {tag}]({base}/tag/{tag})**"]
    for arch, name in [("arm64", "Apple silicon"), ("x86_64", "Intel")]:
        url = f"{base}/download/{tag}/bender-{tag}-macos-{arch}.tar.gz"
        links.append(f"[macOS {name}]({url}) ([SHA-256]({url}.sha256))")
    return " · ".join(links)


def stamp(value):
    # Only in the disposable CI checkout. Keep Make and Meson in sync.
    header = Path("src/conf/benderconf.h")
    meson = Path("meson.build")
    text = header.read_text()
    base, _, extra = value.partition("-")
    fields = dict(zip(("_MAJOR", "_MINOR", "_PATCH"), base.split(".")))
    fields["_EXTRA"] = '"-' + extra + '"' if extra else '""'
    fields[""] = f'"{value}"'
    for suffix, field in fields.items():
        prefix = "#define BENDER_VERSION" + suffix + " "
        text, n = re.subn("^" + prefix + ".*$", prefix + field, text, flags=re.M)
        if n != 1:
            raise SystemExit("Unexpected header: " + prefix)
    project, n = re.subn(r"(?m)^  version : '[^']+'\)", f"  version : '{value}')", meson.read_text())
    if n != 1:
        raise SystemExit("Unexpected Meson project version")
    readme = Path("README.md")
    updated, n = re.subn(r"(?<=<!-- release-packages -->\n)[^\n]+(?=\n<!-- /release-packages -->)",
                         packages(value), readme.read_text(encoding="utf8"))
    if n != 1:
        raise SystemExit("Expected one README package block")
    readme.write_text(updated, encoding="utf8")
    header.write_text(text)
    meson.write_text(project)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    modes = parser.add_mutually_exclusive_group()
    modes.add_argument("--stamp", action="store_true")
    modes.add_argument("--verify-tag", action="store_true")
    args = parser.parse_args()
    if args.verify_tag:
        tag = verify_tag(os.environ)
        with open(os.environ["GITHUB_OUTPUT"], "a") as output:
            print("tag=" + tag, file=output)
        raise SystemExit(0)
    if os.getenv("GITHUB_ACTIONS") or args.stamp:
        if not trusted(os.environ) or git("rev-parse", "HEAD") != os.getenv("GITHUB_SHA"):
            raise SystemExit("Version automation requires an upstream master push at HEAD")
    value, reason = plan()
    if args.stamp:
        if reason == "already tagged" or git("tag", "--list", "v" + value):
            raise SystemExit("Refusing to replace an existing tag")
        stamp(value)
        with open(os.environ["GITHUB_OUTPUT"], "a") as output:
            print(f"tag=v{value}", file=output)
    print(f"{value} ({reason})")
