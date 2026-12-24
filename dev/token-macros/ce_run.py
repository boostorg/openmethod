#!/usr/bin/env python3
"""Compile and run files on Compiler Explorer's "barry prototypes" clang.

The headers of this worktree are sent along with each source, so what is tested
is `core.hpp` as it stands here. Compiler Explorer has no Boost for that
compiler, so the headers used from other Boost libraries are sent too, from the
tree in $BOOST_SRC_DIR. Everything sent goes to godbolt.org.

    BOOST_SRC_DIR=... dev/token-macros/ce_run.py FILE...
"""
import concurrent.futures
import json
import os
import re
import subprocess
import sys
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
INCLUDE = HERE.parents[1] / "include"
URL = "https://godbolt.org/api/compiler/clang_barry/compile"


def text(lines):
    return re.sub(
        r"\x1b\[[0-9;]*[mK]", "", "\n".join(x["text"] for x in lines or []))


def headers():
    boost = Path(os.environ["BOOST_SRC_DIR"]).resolve()
    probe = "".join(
        f"#include <boost/openmethod{h}.hpp>\n"
        for h in ("", "/initialize", "/interop/std_unique_ptr"))
    rule = subprocess.run(
        ["clang++-22", "-std=c++2c", "-stdlib=libc++", "-M", "-xc++", "-", f"-I{INCLUDE}",
         f"-I{boost}"],
        input=probe, capture_output=True, text=True, check=True).stdout
    found = {}

    for word in rule.replace("\\\n", " ").split():
        for root in (INCLUDE, boost):
            if word.startswith(f"{root}/"):
                found.setdefault(
                    word[len(str(root)) + 1:], Path(word).read_text())

    return [{"filename": k, "contents": v} for k, v in found.items()]


HEADERS = headers()


def run(name):
    files = list(HEADERS)
    files.append({
        "filename": "token_macros.hpp",
        "contents": (HERE / "token_macros.hpp").read_text()})
    body = {
        "source": Path(name).read_text(),
        "files": files,
        "options": {
            "userArguments": "-std=c++26 -freflection -Wall -I.",
            "compilerOptions": {"executorRequest": True},
            "filters": {"execute": True},
            "libraries": []}}
    request = urllib.request.Request(
        URL, json.dumps(body).encode(),
        {"Content-Type": "application/json", "Accept": "application/json",
         "User-Agent": "curl/8"})

    with urllib.request.urlopen(request, timeout=120) as response:
        reply = json.load(response)

    build = reply.get("buildResult", {})

    return (
        f"=== {name}: build {build.get('code')}, run {reply.get('code')}\n"
        + text(build.get("stderr")) + text(reply.get("stdout"))
        + text(reply.get("stderr")))


with concurrent.futures.ThreadPoolExecutor(4) as pool:
    for result in pool.map(run, sys.argv[1:]):
        print(result)
