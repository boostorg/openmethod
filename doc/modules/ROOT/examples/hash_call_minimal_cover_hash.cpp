// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// clang-format off

#include <boost/openmethod.hpp>
#include <boost/openmethod/policies/minimal_cover_hash.hpp>

using namespace boost::openmethod;

#if BOOST_OPENMETHOD_HAS_PEXT

// tag::content[]
struct custom_registry
    : default_registry::with<policies::minimal_cover_hash<>> {};
// end::content[]

struct Animal {
    virtual ~Animal() = default;
};

struct Dog : Animal {};

virtual_ptr<Animal, custom_registry> sink;

void construct(Animal& snoopy) {
    // tag::content[]
    virtual_ptr<Animal, custom_registry> animal = snoopy;
    // end::content[]
    sink = animal;
}

#endif

int main() {
}
