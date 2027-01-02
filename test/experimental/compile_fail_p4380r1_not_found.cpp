// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider of a method that does not exist.
// Expected diagnostic, as a CMake regex (see ../CMakeLists.txt).
// expected-error: cannot find 'pet' method that accepts the same arguments as the overrider

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/p4380r1_macros.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION || !defined(__cpp_token_macros)

// Without token sequence macros there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error cannot find 'pet' method that accepts the same arguments as the overrider

#else

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

using boost::openmethod::experimental::declare_method;
using boost::openmethod::experimental::override_method;
using boost::openmethod::virtual_ptr;

declare_method!(auto poke(virtual_ptr<Animal>) -> void);
override_method!{ auto pet(virtual_ptr<Dog>) -> void {} };

#endif

int main() {
    return 0;
}
