// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// next in a function that is not an overrider.
// Expected diagnostic, as a regex (see check.py).
// expected-error: not in a function annotated with

#include "annotations.hpp"

using boost::openmethod::method_of;
using boost::openmethod::next;
using boost::openmethod::open_method;
using boost::openmethod::overrides;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

namespace app {

void poke_(virtual_ptr<Dog> dog) {
    next<^^dog>(dog);
}

static boost::openmethod::register_overriders<^^app> overriders;

} // namespace app

int main() {}
