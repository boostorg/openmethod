#!/usr/bin/env python3
# Copyright (c) 2017-2026 Jean-Louis Leroy
# Distributed under the Boost Software License, Version 1.0.
# See accompanying file LICENSE_1_0.txt
# or copy at http://www.boost.org/LICENSE_1_0.txt)
"""Run the tests of the prototype, with GCC 16.

ast.cpp and test.cpp must compile and run. Each fail/*.cpp must fail to
compile, and its diagnostics must match the regex in its `// expected-error:`
marker, as the library's own compile-fail tests do.

    BOOST_SRC_DIR=... dev/annotations/check.py

CXX names the compiler; it defaults to g++-16.
"""
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
MARKER = re.compile(r"//[ \t]*expected-error:[ \t]*(\S.*)")
AST = "2 3 + 4 * = 20\n[2 2 3 + 4 * +] = 22\n"

if "BOOST_SRC_DIR" not in os.environ:
    sys.exit("set BOOST_SRC_DIR to a Boost tree")

COMPILE = [
    os.environ.get("CXX", "g++-16"), "-std=c++26", "-freflection", "-Wall",
    "-Wextra", f"-I{HERE.parents[1] / 'include'}", f"-I{HERE}", "-isystem",
    os.environ["BOOST_SRC_DIR"]]


def run(command):
    return subprocess.run(
        command, capture_output=True, text=True, timeout=300)


def check_run(path, expected, scratch):
    exe = Path(scratch) / path.stem
    build = run([*COMPILE, str(path), "-o", str(exe)])

    if build.returncode or build.stderr:
        return build.stderr[:3000]

    result = run([str(exe)])

    if result.returncode or result.stdout != expected:
        return f"exit status {result.returncode}: {result.stdout}"


def check_fail(path):
    marker = MARKER.search(path.read_text())

    if not marker:
        return "no `expected-error` marker"

    build = run([*COMPILE, "-fsyntax-only", str(path)])

    if not build.returncode:
        return "compiled, but should not have"

    if not re.search(marker.group(1), build.stderr):
        return f"failed, but not with /{marker.group(1)}/:\n{build.stderr[:3000]}"


failed = 0

with (
    tempfile.TemporaryDirectory() as scratch,
    concurrent.futures.ThreadPoolExecutor(min(8, os.cpu_count())) as pool,
):
    jobs = {
        "ast.cpp": pool.submit(check_run, HERE / "ast.cpp", AST, scratch),
        "test.cpp": pool.submit(
            check_run, HERE / "test.cpp", "passed\n", scratch)}

    for path in sorted((HERE / "fail").glob("*.cpp")):
        jobs[f"fail/{path.name}"] = pool.submit(check_fail, path)

    for name, job in jobs.items():
        problem = job.result()
        print(f"{'FAIL' if problem else 'ok  '} {name}")

        if problem:
            failed += 1
            print(problem)

sys.exit(1 if failed else 0)
