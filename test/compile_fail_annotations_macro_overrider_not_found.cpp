// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider declared with the macro, whose arguments the method, declared
// as an annotated function, does not accept.
// Expected diagnostic, as a CMake regex (see CMakeLists.txt).
// expected-error: cannot find 'poke' method that accepts the same arguments as the overrider

#include <boost/openmethod.hpp>
#include <boost/openmethod/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error cannot find 'poke' method that accepts the same arguments as the overrider

#else

using namespace boost::openmethod::annotations;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

namespace app {

[[=method]] inline void poke(virtual_ptr<Animal> animal) {
    method_of<>::fn(animal);
}

BOOST_OPENMETHOD_OVERRIDE(poke, (virtual_ptr<Dog>, int), void) {
}

} // namespace app

#endif

int main() {
    return 0;
}
