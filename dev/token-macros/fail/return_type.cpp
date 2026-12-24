// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider whose return type does not convert to the method's.
// Expected diagnostic, as a regex (see check_fail.py).
// expected-error: overrider return type is not convertible to method return type

#include "token_macros.hpp"
struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};
struct R : boost::openmethod::default_registry::with<> {};
using boost::openmethod::declare_method;
using boost::openmethod::override_method;
using boost::openmethod::virtual_ptr;
declare_method!(auto poke(virtual_ptr<Animal>) -> void);
override_method!{ auto poke(virtual_ptr<Dog>) -> int { return 1; } };
int main() {}
