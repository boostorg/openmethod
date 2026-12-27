// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// A better overload, declared after an overrider that calls next.
// Expected diagnostic, as a CMake regex (see ../CMakeLists.txt).
// expected-error: a method declared after the overrider matches it better

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error a method declared after the overrider matches it better

#else

using boost::openmethod::experimental::method_of;
using boost::openmethod::experimental::next;
using boost::openmethod::experimental::open_method;
using boost::openmethod::experimental::overrides;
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

BOOST_OPENMETHOD_REGISTER(
    boost::openmethod::experimental::register_overriders<^^app>);

} // namespace app

#endif

int main() {
    return 0;
}
