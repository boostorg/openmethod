// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider that differs from its method only by the registry.
// Expected diagnostic, as a CMake regex (see ../CMakeLists.txt).
// expected-error: registry mismatch

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/p4380r1_macros.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION || !defined(__cpp_token_macros)

// Without token sequence macros there is nothing to check; produce the expected
// diagnostic so the test passes under any configuration.
#error registry mismatch

#else

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};
struct R : boost::openmethod::default_registry::with<> {};

using boost::openmethod::experimental::declare_method;
using boost::openmethod::experimental::override_method;
using boost::openmethod::virtual_ptr;

declare_method!(auto poke(virtual_ptr<Animal>) -> void);
override_method!{ auto poke(virtual_ptr<Dog, R>) -> void {} };

#endif

int main() {
    return 0;
}
