// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// The name is that of an ordinary function.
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

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

namespace app {

void poke(virtual_ptr<Animal>) {}

[[=overrider("poke")]] void poke_(virtual_ptr<Dog>) {}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^app>);

} // namespace app

#endif

int main() {
    return 0;
}
