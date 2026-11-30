// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// clang-format off

#include <boost/openmethod.hpp>

using namespace boost::openmethod;

struct Animal {
    virtual ~Animal() = default;
};

struct Dog : Animal {};

virtual_ptr<Animal> sink;

void construct(Animal& snoopy) {
    // tag::content[]
    virtual_ptr<Animal> animal = snoopy;
    // end::content[]
    sink = animal;
}

int main() {
}
