// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider that two overloaded methods accept equally well.
// Expected diagnostic, as a regex (see check_fail.py).
// expected-error: cannot find .poke. method that accepts the same arguments as the overrider

#include "token_macros.hpp"

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

using boost::openmethod::declare_method;
using boost::openmethod::override_method;
using boost::openmethod::virtual_ptr;

declare_method!(auto poke(virtual_ptr<Animal>, long) -> void);
declare_method!(auto poke(virtual_ptr<Animal>, double) -> void);

// int converts to long and to double: neither is better.
override_method!{ auto poke(virtual_ptr<Dog>, int) -> void {} };

int main() {}
