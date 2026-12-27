// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// A better overload, declared after an overrider that calls next.
// Expected diagnostic, as a regex (see check.py).
// expected-error: a method declared after the overrider matches it better

#include "annotations.hpp"

using boost::openmethod::method_of;
using boost::openmethod::next;
using boost::openmethod::open_method;
using boost::openmethod::overrides;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

namespace app {

[[=open_method]] void poke(virtual_ptr<Animal> animal, long i) {
    method_of<^^animal>::fn(animal, i);
}

[[=overrides(^^app, "poke")]] void poke_(virtual_ptr<Dog> dog, int i) {
    next<^^dog>(dog, i);
}

[[=open_method]] void poke(virtual_ptr<Animal> animal, int i) {
    method_of<^^animal>::fn(animal, i);
}

static boost::openmethod::register_overriders<^^app> overriders;

} // namespace app

int main() {}
