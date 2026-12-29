// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// `BOOST_OPENMETHOD_FOOTER()` is the only registrar in this file: without
// arguments, it registers the overriders and the classes in every namespace, in
// the registries of all the methods.

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>
#include <boost/openmethod/initialize.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>

#define BOOST_TEST_MODULE annotations_footer
#include <boost/test/unit_test.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

BOOST_AUTO_TEST_CASE(reflection_not_supported) {
    BOOST_TEST_MESSAGE("this compiler has no C++26 reflection");
}

#else

#include <string>
#include <type_traits>

// clang-format off

using namespace boost::openmethod::experimental::annotations;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

[[=override("poke")]] std::string poke_animal(virtual_ptr<Animal>) {
    return "ignore";
}

// A method declared with the macro, in the same namespace.
BOOST_OPENMETHOD(feed, (virtual_ptr<Animal>), std::string);

BOOST_OPENMETHOD_OVERRIDE(feed, (virtual_ptr<Dog>), std::string) {
    return "bone";
}

namespace outer {

[[=override("poke")]] std::string poke_dog(virtual_ptr<Dog> dog) {
    return "bark, " + next_overrider(dog);
}

namespace inner {

struct Bulldog : Dog {};

[[=override("poke")]] std::string poke_bulldog(virtual_ptr<Bulldog> dog) {
    return "bite, " + next_overrider(dog);
}

} // namespace inner

} // namespace outer

namespace garden {

struct registry :
    boost::openmethod::default_registry::with<
        boost::openmethod::policies::vptr_map<>>::
        without<boost::openmethod::policies::type_hash> {};

struct Plant { virtual ~Plant() = default; };
struct Rose : Plant {};

[[=method(^^registry)]]
inline std::string water(virtual_ptr<Plant, registry> plant) {
    return method_of<>::fn(plant);
}

[[=override("water")]] std::string water_(virtual_ptr<Rose, registry>) {
    return "bloom";
}

} // namespace garden

// Classes that no method needs.
struct Rock { virtual ~Rock() = default; };
struct Pebble : Rock {};

BOOST_OPENMETHOD_FOOTER();

BOOST_AUTO_TEST_CASE(registers_overriders_and_classes) {
    boost::openmethod::initialize();
    boost::openmethod::initialize<garden::registry>();

    Dog dog;
    outer::inner::Bulldog bulldog;
    garden::Rose rose;

    BOOST_TEST(poke(dog) == "bark, ignore");
    BOOST_TEST(poke(bulldog) == "bite, bark, ignore");
    BOOST_TEST(feed(bulldog) == "bone");
    BOOST_TEST(garden::water(rose) == "bloom");
}

template<class Registry, class Class, class Compiler>
auto is_registered(const Compiler& compiler) -> bool {
    return compiler.class_map.count(
               Registry::rtti::type_index(
                   Registry::rtti::template static_type<Class>())) != 0;
}

// Like `register_classes`: the classes that the methods of a registry dispatch
// on, and the classes derived from them. Not every class the scan comes across.
BOOST_AUTO_TEST_CASE(registers_only_the_classes_of_the_methods) {
    using boost::openmethod::default_registry;

    auto animals = boost::openmethod::initialize();
    auto plants = boost::openmethod::initialize<garden::registry>();

    BOOST_TEST((is_registered<default_registry, Animal>(animals)));
    BOOST_TEST((is_registered<default_registry, Dog>(animals)));
    BOOST_TEST(
        (is_registered<default_registry, outer::inner::Bulldog>(animals)));
    BOOST_TEST((!is_registered<default_registry, Rock>(animals)));
    BOOST_TEST((!is_registered<default_registry, Pebble>(animals)));
    BOOST_TEST((!is_registered<default_registry, garden::Plant>(animals)));

    BOOST_TEST((is_registered<garden::registry, garden::Plant>(plants)));
    BOOST_TEST((is_registered<garden::registry, garden::Rose>(plants)));
    BOOST_TEST((!is_registered<garden::registry, Animal>(plants)));
    BOOST_TEST((!is_registered<garden::registry, Rock>(plants)));
}

// Without a method.
struct empty_registry : garden::registry::with<
                            boost::openmethod::policies::indirect_vptr> {};

BOOST_AUTO_TEST_CASE(arguments) {
    using boost::openmethod::footer;
    using boost::openmethod::register_classes;

    // The registry of the method in `garden`.
    using found = footer<^^garden>;
    static_assert(std::is_same_v<
                  decltype(found::classes),
                  register_classes<^^garden, ^^garden::registry>>);

    // Only the overriders of the methods in the specified registry.
    using specified = footer<^^garden::registry>;
    static_assert(std::is_same_v<
                  decltype(specified::classes),
                  register_classes<^^garden::registry>>);
    static_assert(
        std::is_same_v<
            decltype(specified::overriders), decltype(found::overriders)>);

    using empty = footer<^^empty_registry>;
    static_assert(
        std::is_same_v<
            decltype(empty::overriders), boost::openmethod::detail::tuple<>>);

    // Specifying all the registries is the same as specifying none.
    using all = footer<>;
    using listed = footer<
        {^^boost::openmethod::default_registry, ^^garden::registry}>;
    static_assert(
        std::is_same_v<
            decltype(all::overriders), decltype(listed::overriders)>);

    // `outer` declares no method.
    using none = footer<^^outer>;
    static_assert(
        std::is_same_v<decltype(none::classes), register_classes<^^outer>>);

    // A namespace nested in another one is not scanned twice.
    using nested = footer<{^^outer, ^^outer::inner}>;
    static_assert(
        std::is_same_v<
            decltype(none::overriders), decltype(nested::overriders)>);
}

#endif
