// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// The name is that of an ordinary function.
// Expected diagnostic, as a regex (see check.py).
// expected-error: no method has this name

#include "annotations.hpp"

using boost::openmethod::method_of;
using boost::openmethod::next;
using boost::openmethod::open_method;
using boost::openmethod::overrides;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

namespace app {

void poke(virtual_ptr<Animal>) {}

[[=overrides(^^app, "poke")]] void poke_(virtual_ptr<Dog>) {}

static boost::openmethod::register_overriders<^^app> overriders;

} // namespace app

int main() {}
