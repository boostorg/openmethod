// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// The registry of the method, initialized before the registry its parameter
// dispatches in.

#include <boost/openmethod.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>
#include <boost/openmethod/initialize.hpp>

#define BOOST_TEST_MODULE openmethod
#include <boost/test/unit_test.hpp>

#include "error_harness.hpp"

using namespace boost::openmethod;

// tag::classes[]
struct animal_registry :
    default_registry::with<policies::vptr_map<>>::without<policies::type_hash> {
};

struct Animal {
    virtual ~Animal() = default;
    using boost_openmethod_registry = animal_registry;
};
struct Dog : Animal {};

BOOST_OPENMETHOD_CLASSES(Animal, Dog);

BOOST_OPENMETHOD(poke, (virtual_ptr<Animal>), void, default_registry);

BOOST_OPENMETHOD_OVERRIDE(poke, (virtual_ptr<Dog>), void) {
    // ...
}
// end::classes[]

BOOST_AUTO_TEST_CASE(method_registry_first) {
    capture_cerr cerr;
    report_on_cerr();

    reporting([] {
        // tag::use[]
        // aborts with error message:
        // registry of virtual parameter #0 of
        // method<poke, ...> not initialized, or initialized again since
        initialize();
        // end::use[]
    });

    auto message = cerr.str();
    BOOST_TEST(message.find("registry of virtual parameter #0 of ") == 0u);
    BOOST_TEST(
        message.find(" not initialized, or initialized again since\n") !=
        std::string::npos);
}
