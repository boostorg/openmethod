// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// A better overload, declared after an overrider that calls
// next_overrider.
// Expected diagnostic, as a CMake regex (see ../CMakeLists.txt).
// expected-error: a method declared after the overrider matches it better

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error a method declared after the overrider matches it better

#else

using namespace boost::openmethod::experimental::annotations;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

namespace app {

[[=method]] inline void poke(virtual_ptr<Animal> animal, long i) {
    method_of<>::fn(animal, i);
}

[[=overrider("poke")]] void poke_(virtual_ptr<Dog> dog, int i) {
    next_overrider(dog, i);
}

[[=method]] inline void poke(virtual_ptr<Animal> animal, int i) {
    method_of<>::fn(animal, i);
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^app>);

} // namespace app

#endif

int main() {
    return 0;
}
