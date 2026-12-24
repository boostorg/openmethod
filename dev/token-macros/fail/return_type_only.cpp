// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Two methods that differ only in their return type.
// Expected diagnostic, as a regex (see check_fail.py).
// expected-error: functions that differ only in their return type cannot be overloaded

#include "token_macros.hpp"

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

using boost::openmethod::declare_method;
using boost::openmethod::override_method;
using boost::openmethod::virtual_ptr;

declare_method!(auto poke(virtual_ptr<Animal>) -> void);
declare_method!(auto poke(virtual_ptr<Animal>) -> int);

int main() {}
