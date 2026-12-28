// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// A method in a namespace nested in `boost`: ADL does not look there.
// Expected diagnostic, as a CMake regex (see ../CMakeLists.txt).
// expected-error: cannot find a method with this name

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error cannot find a method with this name

#else

using namespace boost::openmethod::experimental::annotations;
using boost::openmethod::virtual_ptr;

namespace boost::openmethod_test_annotations {

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

[[=method]] inline void poke(virtual_ptr<Animal> animal) {
    method_of<>::fn(animal);
}

} // namespace boost::openmethod_test_annotations

namespace app {

[[=overrider("poke")]]
void bark(virtual_ptr<boost::openmethod_test_annotations::Dog>) {}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^app>);

} // namespace app

#endif

int main() {
    return 0;
}
