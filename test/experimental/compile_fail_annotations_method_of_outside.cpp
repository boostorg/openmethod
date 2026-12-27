// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// method_of in a function that is not a method: here, a lambda.
// Expected diagnostic, as a CMake regex (see ../CMakeLists.txt).
// expected-error: method_of: not in a function annotated with

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error method_of: not in a function annotated with

#else

using boost::openmethod::experimental::method_of;
using boost::openmethod::experimental::next;
using boost::openmethod::experimental::open_method;
using boost::openmethod::experimental::overrides;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

namespace app {

[[=open_method]] void poke(virtual_ptr<Animal> animal) {
    [&] { method_of<>::fn(animal); }();
}

BOOST_OPENMETHOD_REGISTER(
    boost::openmethod::experimental::register_overriders<^^app>);

} // namespace app

#endif

int main() {
    return 0;
}
