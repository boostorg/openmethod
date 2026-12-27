// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// A type-erased parameter that dispatches in a registry other than the
// method's. The classes of the values it holds are registered in the registry
// of the parameter.

#include <any>
#include <string>
#include <typeinfo>

#include <boost/openmethod.hpp>
#include <boost/openmethod/interop/std_any.hpp>
#include <boost/openmethod/policies/throw_error_handler.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>
#include <boost/openmethod/initialize.hpp>

#define BOOST_TEST_MODULE mixed_registries_std_any
#include <boost/test/unit_test.hpp>

using namespace boost::openmethod;

struct value_registry :
    default_registry::with<policies::vptr_map<>>::without<policies::type_hash> {
};

struct method_registry :
    default_registry::with<policies::throw_error_handler> {};

struct Animal {
    virtual ~Animal() = default;
};

struct Dog : Animal {};

BOOST_OPENMETHOD_CLASSES(Animal, Dog, method_registry);

BOOST_OPENMETHOD(
    feed, (virtual_<const Animal&>, virtual_<const std::any&, value_registry>),
    std::string, method_registry);

BOOST_OPENMETHOD_OVERRIDE(
    feed, (const Animal&, const std::string& food), std::string) {
    return "animal eats " + food;
}

BOOST_OPENMETHOD_OVERRIDE(feed, (const Dog&, const int& bones), std::string) {
    return "dog eats " + std::to_string(bones) + " bones";
}

BOOST_AUTO_TEST_CASE(any_in_another_registry) {
    initialize<value_registry>();
    initialize<method_registry>();

    Animal animal;
    Dog dog;

    BOOST_TEST(feed(animal, std::string("hay")) == "animal eats hay");
    BOOST_TEST(feed(dog, std::string("kibble")) == "animal eats kibble");
    BOOST_TEST(feed(dog, 2) == "dog eats 2 bones");

    try {
        feed(animal, 2);
        BOOST_FAIL("should have thrown");
    } catch (const no_overrider& error) {
        BOOST_TEST(error.arity == 2u);
        BOOST_TEST((error.types[0] == type_id(&typeid(Animal))));
        BOOST_TEST((error.types[1] == type_id(&typeid(int))));
    }
}
