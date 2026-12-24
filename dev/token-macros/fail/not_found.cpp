// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider of a method that does not exist.
// Expected diagnostic, as a regex (see check_fail.py).
// expected-error: cannot find 'pet' method that accepts the same arguments as the overrider

#include "token_macros.hpp"
struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};
struct R : boost::openmethod::default_registry::with<> {};
using boost::openmethod::declare_method;
using boost::openmethod::override_method;
using boost::openmethod::virtual_ptr;
declare_method!(auto poke(virtual_ptr<Animal>) -> void);
override_method!{ auto pet(virtual_ptr<Dog>) -> void {} };
int main() {}
