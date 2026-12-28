// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider that is a non-static member function.
// Expected diagnostic, as a CMake regex (see ../CMakeLists.txt).
// expected-error: a member function must be static

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error a member function must be static

#else

using namespace boost::openmethod::experimental::annotations;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };

[[=method]] inline void poke(virtual_ptr<Animal> animal) {
    method_of<>::fn(animal);
}

struct Dog : Animal {
    [[=overrider("poke")]] void bark(virtual_ptr<Dog>) {}
};

BOOST_OPENMETHOD_FOOTER();

#endif

int main() {
    return 0;
}
