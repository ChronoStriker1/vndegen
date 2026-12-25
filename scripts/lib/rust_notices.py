import json
import os
import re
import sys

LICENSE_FILE = re.compile(r"(?i)^(licen[cs]e|copying|notice|unlicense|copyright)")


def write_notice(out, name, text):
    with open(os.path.join(out, name + ".txt"), "w") as f:
        f.write(text)


def collect_crate_notices(
    work, out, prefix, *, texts=None, accepted=(), exclude_prefix=None, own_source=None, only_prefix=None
):
    meta = json.load(open(os.path.join(work, "metadata.json")))
    packages = {(p["name"], p["version"]): p for p in meta["packages"]}
    only_real = os.path.realpath(only_prefix) + os.sep if only_prefix else None
    missing = []
    seen = set()
    for line in open(os.path.join(work, "crates.txt")):
        parts = line.split()
        if len(parts) < 2 or (parts[0], parts[1]) in seen:
            continue
        seen.add((parts[0], parts[1]))
        package = packages[(parts[0], parts[1].lstrip("v"))]
        manifest = os.path.realpath(package["manifest_path"]) if only_real else package["manifest_path"]
        folder = os.path.dirname(manifest)
        if exclude_prefix and folder.startswith(exclude_prefix + os.sep):
            continue
        if only_real and not folder.startswith(only_real):
            continue
        files = sorted(f for f in os.listdir(folder) if LICENSE_FILE.match(f) and os.path.isfile(os.path.join(folder, f)))
        title = f"{package['name']} {package['version']}"
        if own_source and (folder == own_source or (folder.startswith(own_source + os.sep) and not files)):
            continue
        header = f"{title}, {package.get('repository') or package.get('homepage') or 'crates.io'}\n"
        if files:
            body = "\n\n".join(open(os.path.join(folder, f), errors="replace").read() for f in files)
        else:
            expression = package.get("license") or ""
            chosen = next((spdx for spdx in accepted if re.search(rf"\b{re.escape(spdx)}\b", expression)), None)
            if not chosen:
                missing.append(f"{title} ({expression or 'no license'})" if accepted else title)
                continue
            authors = ", ".join(re.sub(r"\s*<[^>]*>", "", a) for a in package.get("authors") or []) or f"the {package['name']} authors"
            body = f"License: {expression}, used under {chosen}.\n\n"
            if chosen in ("MIT", "Zlib"):
                body += f"Copyright (c) {authors}\n\n"
            body += open(os.path.join(texts, chosen + ".txt")).read()
        write_notice(out, f"{prefix} - {title}", header + "\n" + body)
    if missing:
        sys.exit("error: no license text for " + ", ".join(missing))
    return meta
