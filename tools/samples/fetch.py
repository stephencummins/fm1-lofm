#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fetches the recordings tools/samples/drums.txt and vcsl.txt name into build/samples-src/ (never committed), each
library at the commit its file's header pins, and stops unless the library's LICENSE is the CC0 1.0 text."""
import hashlib, os, re, subprocess, sys, urllib.parse

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
CC0 = "a2010f343487d3f7618affe54f789f5487602331c0a8d03f49e9a7c547cf0499"


def get(url, out):
    subprocess.run(["curl", "-fsSL", "--retry", "3", url, "-o", out], check=True)


def library(manifest, sub):
    text = open(os.path.join(ROOT, "tools", "samples", manifest)).read()
    repo, sha = re.search(r"^# https://github.com/(\S+) at ([0-9a-f]{40})$", text, re.M).groups()
    raw = f"https://raw.githubusercontent.com/{repo}/{sha}/"
    d = os.path.join(ROOT, "build", "samples-src", sub)
    os.makedirs(d, exist_ok=True)
    get(raw + "LICENSE", os.path.join(d, "LICENSE"))
    got = hashlib.sha256(open(os.path.join(d, "LICENSE"), "rb").read()).hexdigest()
    if got != CC0:
        sys.exit(f"{repo}: its LICENSE is not the CC0 1.0 text expected ({got})")
    files = []
    for line in text.splitlines():
        if line.startswith("#") or not line.strip():
            continue
        if "|" in line:
            files.append(line.split("|")[4].strip())
        else:
            files += line.split()[3:5]
    for f in files:
        out = os.path.join(d, f.replace("/", "_"))
        if not (os.path.exists(out) and os.path.getsize(out)):
            get(raw + urllib.parse.quote(f), out)
    print(f"{repo}: {len(files)} files in build/samples-src/{sub} (CC0 1.0 checked)")


library("drums.txt", "rusty")
library("vcsl.txt", "vcsl")
