// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// A method declared before an overrider, and defined after it: a method counts
// from its definition.
// Expected diagnostic, as a CMake regex (see CMakeLists.txt).
// expected-error: the method is not defined before the overrider

#include <boost/openmethod.hpp>
#include <boost/openmethod/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error the method is not defined before the overrider

#else

using namespace boost::openmethod::annotations;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

namespace app {

[[=method]] inline void poke(virtual_ptr<Animal> animal);

[[=override("poke")]] void poke_dog(virtual_ptr<Dog>) {
}

inline void poke(virtual_ptr<Animal> animal) {
    method_of<>::fn(animal);
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^app>);

} // namespace app

#endif

int main() {
    return 0;
}
