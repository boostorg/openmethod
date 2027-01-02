#!/bin/bash
# Copyright (c) 2017-2026 Jean-Louis Leroy
# Distributed under the Boost Software License, Version 1.0.
# See accompanying file LICENSE_1_0.txt
# or copy at http://www.boost.org/LICENSE_1_0.txt)

# Build and run the tests of experimental/p4380r1_macros.hpp with the clang fork
# that implements P4380R1, which Compiler Explorer calls "barry prototypes".
#
# Usage: BOOST_SRC_DIR=/path/to/boost dev/test-p4380r1.sh [build-dir]
#
# CLANG_BARRY names the unpacked compiler, the directory that holds bin/ and lib/.

set -euo pipefail

root_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
boost_dir="${BOOST_SRC_DIR:-$root_dir/../..}"
clang="${CLANG_BARRY:-$HOME/opt/clang-barry-20261224/clang-barry-clang-trunk-20261224}"

if [ $# -gt 0 ]; then
    build_dir="$1"
else
    build_dir="$(mktemp -d)"
    trap 'rm -rf "$build_dir"' EXIT
fi

# The fork comes with its own libc++, which it does not find by itself.
config_dir="$(dirname "$(ls "$clang"/include/*/c++/v1/__config_site)")"
lib_dir="$(dirname "$(ls "$clang"/lib/*/libc++.so)")"
link_flags="-stdlib=libc++ -L$lib_dir -Wl,-rpath,$lib_dir"

cmake -S "$root_dir" -B "$build_dir" -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_COMPILER="$clang/bin/clang++" \
    -DCMAKE_CXX_FLAGS="-nostdinc++ -isystem $clang/include/c++/v1 -isystem $config_dir" \
    -DCMAKE_EXE_LINKER_FLAGS="$link_flags" \
    -DCMAKE_SHARED_LINKER_FLAGS="$link_flags" \
    -DBOOST_SRC_DIR="$boost_dir" \
    -DBOOST_OPENMETHOD_BUILD_TESTS=ON \
    -DBOOST_OPENMETHOD_ENABLE_REFLECTION=ON > /dev/null
cmake --build "$build_dir" --target boost_openmethod-test_p4380r1_macros
ctest --test-dir "$build_dir" -R p4380r1 -j "$(nproc)" --output-on-failure
