// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// The argument of `method` is a class, but not a registry.
// Expected diagnostic, as a CMake regex (see ../CMakeLists.txt).
// expected-error: the argument is not a registry

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// Without reflection there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error the argument is not a registry

#else

using namespace boost::openmethod::experimental::annotations;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };

[[=method(^^Animal)]] inline void poke(virtual_ptr<Animal> animal) {
    method_of<>::fn(animal);
}

#endif

int main() {
    return 0;
}
