"""Fetch only the toolchains omitted from this OnePlus 15 source tree."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time
import xml.etree.ElementTree as ET

PREBUILTS = Path("kernel_platform/prebuilts")
BUILD = Path("kernel_platform/build")


def fetch(path, url, revision):
    if not re.fullmatch(r"[0-9a-f]{40}", revision):
        raise ValueError(f"Expected a pinned commit for {path}, got {revision}")
    print(f"Fetching {path} at {revision}", flush=True)
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as temp:
        git = ["git", "-C", temp]
        subprocess.run([*git, "init", "-q"], check=True)
        for attempt in range(3):
            try:
                subprocess.run(
                    [*git, "fetch", "--depth=1", "--no-tags", url, revision],
                    check=True,
                )
                break
            except subprocess.CalledProcessError:
                if attempt == 2:
                    raise
                time.sleep(10 * (attempt + 1))
        subprocess.run([*git, "checkout", "-q", "--detach", revision], check=True)
        shutil.rmtree(Path(temp) / ".git")
        Path(temp).rename(path)


def sync(links_only):
    manifest = ET.parse("oneplus_15.xml")
    remotes = {r.attrib["name"]: r.attrib["fetch"] for r in manifest.findall("remote")}
    defaults = manifest.find("default").attrib
    projects = 0
    for project in manifest.findall("project"):
        attrs = project.attrib
        path = Path(attrs["path"])
        if PREBUILTS not in path.parents:
            continue
        if ".." in path.parts:
            raise ValueError(f"Invalid project path: {path}")
        projects += 1
        if not links_only:
            remote = remotes[attrs.get("remote", defaults["remote"])]
            url = f"{remote.rstrip('/')}/{attrs['name']}"
            if remote.startswith("https://git.codelinaro.org/"):
                url += ".git"
            fetch(path, url, attrs["revision"])
        if not path.is_dir():
            raise FileNotFoundError(path)
        for link in project.findall("linkfile"):
            dest = Path(link.attrib["dest"])
            src = path / link.attrib["src"]
            if (
                BUILD not in dest.parents
                or ".." in dest.parts
                or not src.resolve().is_relative_to(path.resolve())
            ):
                raise ValueError(f"Invalid link: {dest} -> {src}")
            if not src.exists():
                raise FileNotFoundError(src)
            # The GCC sysroot link is already tracked in the kernel repository.
            if dest.is_symlink() and dest.resolve() == src.resolve():
                continue
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.symlink_to(os.path.relpath(src, dest.parent))
    if not projects:
        raise ValueError(f"No projects under {PREBUILTS} in oneplus_15.xml")
    print(f"Prepared {projects} prebuilt projects")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--links-only", action="store_true", help="Use restored prebuilts")
    sync(parser.parse_args().links_only)
