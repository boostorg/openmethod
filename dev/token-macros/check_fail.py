#!/usr/bin/env python3
"""Run the compile-fail tests of the prototype.

Each fail/*.cpp must fail to compile, and its diagnostics must match the regex
in its `// expected-error:` marker, as the library's own compile-fail tests do.
Needs the clang fork that Compiler Explorer calls "barry prototypes", and the
Boost headers:

    BOOST_SRC_DIR=... dev/token-macros/check_fail.py [FILE...]

CLANG_BARRY names the unpacked compiler, the directory that holds bin/ and lib/;
it defaults to ~/opt/clang-barry-20261224/clang-barry-clang-trunk-20261224.
"""
import concurrent.futures
import os
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
INCLUDE = HERE.parents[1] / "include"
CLANG = Path(os.environ.get(
    "CLANG_BARRY",
    Path.home() / "opt/clang-barry-20261224/clang-barry-clang-trunk-20261224"))
MARKER = re.compile(r"//[ \t]*expected-error:[ \t]*(\S.*)")


def flags():
    config = next(CLANG.glob("include/*/c++/v1/__config_site")).parent
    libs = next(CLANG.glob("lib/*/libc++.so")).parent

    return [
        "-std=c++26", "-freflection", "-stdlib=libc++", "-nostdinc++",
        "-isystem", f"{CLANG}/include/c++/v1", "-isystem", str(config),
        f"-L{libs}", f"-I{INCLUDE}", f"-I{HERE}",
        "-isystem", os.environ["BOOST_SRC_DIR"], "-fsyntax-only",
        "-ferror-limit=0"]


def check(path):
    marker = MARKER.search(path.read_text())

    if not marker:
        return path, "no `expected-error` marker"

    run = subprocess.run(
        [f"{CLANG}/bin/clang++", *FLAGS, str(path)], capture_output=True,
        text=True, timeout=120)

    if run.returncode == 0:
        return path, "compiled, but should not have"

    if not re.search(marker.group(1), run.stderr):
        return path, (
            f"failed, but not with /{marker.group(1)}/:\n"
            + "\n".join(
                line for line in run.stderr.splitlines()
                if "error:" in line)[:1500])

    return path, None


if "BOOST_SRC_DIR" not in os.environ:
    sys.exit("set BOOST_SRC_DIR to a Boost tree")

FLAGS = flags()
files = [Path(f).resolve() for f in sys.argv[1:]] or sorted(
    (HERE / "fail").glob("*.cpp"))
failed = 0

with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
    for path, problem in pool.map(check, files):
        print(("FAIL " if problem else "ok   ") + path.name)

        if problem:
            failed += 1
            print("     " + problem.replace("\n", "\n     "))

print(f"{len(files) - failed} of {len(files)} passed")
sys.exit(1 if failed else 0)
