#!/usr/bin/env python3
"""Adds a release to the AltStore and SideStore source in altstore/source.json.

    scripts/altstore-source.py <version> <build number> <path to the IPA> <release notes file>

The newest version goes first, because AltStore treats the first entry as the latest.
"""
import datetime
import hashlib
import json
import pathlib
import re
import sys

REPO = "ChronoStriker1/vndegen"
ROOT = pathlib.Path(__file__).resolve().parent.parent
SOURCE = ROOT / "altstore" / "source.json"


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for chunk in iter(lambda: file.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def ios_target():
    return re.search(r'^\s*iOS:\s*"([0-9.]+)"', (ROOT / "project.yml").read_text(), re.MULTILINE).group(1)


def main():
    version, build, ipa, notes = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3]), pathlib.Path(sys.argv[4])
    source = json.loads(SOURCE.read_text())
    app = source["apps"][0]
    app["versions"] = [v for v in app["versions"] if v["version"] != version]
    app["versions"].insert(0, {
        "version": version,
        "buildVersion": build,
        "date": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "localizedDescription": notes.read_text().strip(),
        "downloadURL": f"https://github.com/{REPO}/releases/download/v{version}/{ipa.name}",
        "size": ipa.stat().st_size,
        "sha256": sha256(ipa),
        "minOSVersion": ios_target(),
    })
    SOURCE.write_text(json.dumps(source, indent=2, ensure_ascii=False) + "\n")


if __name__ == "__main__":
    main()
