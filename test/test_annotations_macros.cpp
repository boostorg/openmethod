// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Annotations and macros together: an overrider declared one way, for a method
// declared the other way.

#include <boost/openmethod.hpp>
#include <boost/openmethod/annotations.hpp>
#include <boost/openmethod/initialize.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>

#define BOOST_TEST_MODULE annotations_macros
#include <boost/test/unit_test.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

BOOST_AUTO_TEST_CASE(reflection_not_supported) {
    BOOST_TEST_MESSAGE("this compiler has no C++26 reflection");
}

#else

#include <string>
#include <type_traits>

// clang-format off

using namespace boost::openmethod::annotations;
using boost::openmethod::virtual_;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};
struct Bulldog : Dog {};

namespace zoo {

struct Fish { virtual ~Fish() = default; };
struct Shark : Fish {};

} // namespace zoo

namespace garden {

struct registry :
    boost::openmethod::default_registry::with<
        boost::openmethod::policies::vptr_map<>>::
        without<boost::openmethod::policies::type_hash> {};

struct Plant { virtual ~Plant() = default; };
struct Rose : Plant {};

} // namespace garden

// -----------------------------------------------------------------------------
// Methods declared with the macro, overriders declared as annotated functions.

namespace macro_methods {

BOOST_OPENMETHOD(poke, (virtual_ptr<Animal>), std::string);
BOOST_OPENMETHOD(poke, (virtual_ptr<Animal>, int), std::string);
BOOST_OPENMETHOD(pet, (virtual_<Animal&>, std::string), std::string);

[[=override("poke")]] std::string poke_animal(virtual_ptr<Animal>) {
    return "ignore";
}

[[=override("poke")]] std::string poke_dog(virtual_ptr<Dog> dog) {
    return "bark, " + next_overrider(dog);
}

[[=override("poke")]] std::string poke_dog_times(virtual_ptr<Dog>, int times) {
    return "bark x" + std::to_string(times);
}

[[=override("pet")]] std::string pet_dog(Dog&, std::string how) {
    return "wag " + how;
}

static_assert(
    std::is_same_v<
        detail::function_method<detail::overridden_method<^^poke_dog>>,
        BOOST_OPENMETHOD_TYPE(poke, (virtual_ptr<Animal>), std::string)>);
static_assert(
    std::is_same_v<
        detail::function_method<detail::overridden_method<^^poke_dog_times>>,
        BOOST_OPENMETHOD_TYPE(poke, (virtual_ptr<Animal>, int), std::string)>);

} // namespace macro_methods

namespace zoo {

BOOST_OPENMETHOD(feed, (virtual_ptr<Fish>), std::string);

} // namespace zoo

namespace garden {

BOOST_OPENMETHOD(
    water, (virtual_ptr<Plant, registry>), std::string, registry);

[[=override("water")]] std::string water_rose(virtual_ptr<Rose, registry>) {
    return "bloom";
}

} // namespace garden

namespace keepers {

// Found by naming the namespace.
[[=override(^^zoo, "feed")]] std::string feed_fish(virtual_ptr<zoo::Fish>) {
    return "flakes";
}

// Found in the namespace of `Shark`.
[[=override("feed")]] std::string feed_shark(virtual_ptr<zoo::Shark> shark) {
    return "meat, " + next_overrider(shark);
}

} // namespace keepers

// -----------------------------------------------------------------------------
// Methods declared as annotated functions, overriders declared with the macros.

namespace annotated_methods {

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

[[=method]] inline std::string poke(virtual_ptr<Animal> animal, int times) {
    return method_of<>::fn(animal, times);
}

BOOST_OPENMETHOD_OVERRIDE(poke, (virtual_ptr<Animal>), std::string) {
    return "ignore";
}

BOOST_OPENMETHOD_OVERRIDE(poke, (virtual_ptr<Dog> dog), std::string) {
    return "bark, " + next(dog);
}

BOOST_OPENMETHOD_OVERRIDE(poke, (virtual_ptr<Dog>, int times), std::string) {
    return "bark x" + std::to_string(times);
}

BOOST_OPENMETHOD_DECLARE_OVERRIDER(
    poke, (virtual_ptr<Bulldog> dog), std::string);

BOOST_OPENMETHOD_DEFINE_OVERRIDER(
    poke, (virtual_ptr<Bulldog> dog), std::string) {
    return "bite, " + next(dog);
}

BOOST_OPENMETHOD_INLINE_OVERRIDE(
    poke, (virtual_ptr<Bulldog>, int times), std::string) {
    return "bite x" + std::to_string(times);
}

} // namespace annotated_methods

namespace zoo {

[[=method]] inline std::string groom(virtual_ptr<Fish> fish) {
    return method_of<>::fn(fish);
}

} // namespace zoo

namespace garden {

[[=method(^^registry)]]
inline std::string prune(virtual_ptr<Plant, registry> plant) {
    return method_of<>::fn(plant);
}

BOOST_OPENMETHOD_OVERRIDE(
    prune, (virtual_ptr<Rose, registry>), std::string) {
    return "snip";
}

} // namespace garden

namespace keepers {

// Found in the namespace of `Shark`.
BOOST_OPENMETHOD_OVERRIDE(groom, (virtual_ptr<zoo::Shark>), std::string) {
    return "carefully";
}

} // namespace keepers

// -----------------------------------------------------------------------------
// Two methods with the same name in the same namespace, one of each kind, and
// an overrider of the other kind for each.

namespace mixed {

BOOST_OPENMETHOD(greet, (virtual_ptr<Animal>), std::string);

[[=method]]
inline std::string greet(virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    return method_of<>::fn(a, b);
}

[[=override("greet")]] std::string greet_dog(virtual_ptr<Dog>) {
    return "woof";
}

BOOST_OPENMETHOD_OVERRIDE(
    greet, (virtual_ptr<Dog>, virtual_ptr<Dog>), std::string) {
    return "sniff";
}

} // namespace mixed

// -----------------------------------------------------------------------------
// An annotated overrider sees only the methods that come before it, whichever
// way they are declared.

namespace ordered {

BOOST_OPENMETHOD(greet, (virtual_ptr<Animal>), std::string);

[[=override("greet")]] std::string greet_dog(virtual_ptr<Dog>) {
    return "woof";
}

// This method matches the overrider above better, but comes after it.
BOOST_OPENMETHOD(greet, (virtual_ptr<Dog>), std::string);

[[=override("greet")]] std::string greet_dog_again(virtual_ptr<Dog>) {
    return "grr";
}

// A call to `greet` with a `Dog` is ambiguous.
inline std::string greet_animal(Animal& animal) {
    return BOOST_OPENMETHOD_TYPE(
        greet, (virtual_ptr<Animal>), std::string)::fn(animal);
}

inline std::string greet_dog(Dog& dog) {
    return BOOST_OPENMETHOD_TYPE(
        greet, (virtual_ptr<Dog>), std::string)::fn(dog);
}

} // namespace ordered

BOOST_OPENMETHOD_FOOTER();

BOOST_AUTO_TEST_CASE(annotated_overriders_of_macro_methods) {
    boost::openmethod::initialize();
    boost::openmethod::initialize<garden::registry>();

    Dog dog;
    Bulldog bulldog;
    zoo::Fish fish;
    zoo::Shark shark;
    garden::Rose rose;

    BOOST_TEST(macro_methods::poke(dog) == "bark, ignore");
    BOOST_TEST(macro_methods::poke(bulldog) == "bark, ignore");
    BOOST_TEST(macro_methods::poke(dog, 3) == "bark x3");
    BOOST_TEST(macro_methods::pet(dog, "a lot") == "wag a lot");
    BOOST_TEST(zoo::feed(fish) == "flakes");
    BOOST_TEST(zoo::feed(shark) == "meat, flakes");
    BOOST_TEST(garden::water(rose) == "bloom");
}

BOOST_AUTO_TEST_CASE(macro_overriders_of_annotated_methods) {
    boost::openmethod::initialize();
    boost::openmethod::initialize<garden::registry>();

    Animal animal;
    Dog dog;
    Bulldog bulldog;
    zoo::Shark shark;
    garden::Rose rose;

    BOOST_TEST(annotated_methods::poke(animal) == "ignore");
    BOOST_TEST(annotated_methods::poke(dog) == "bark, ignore");
    BOOST_TEST(annotated_methods::poke(bulldog) == "bite, bark, ignore");
    BOOST_TEST(annotated_methods::poke(dog, 3) == "bark x3");
    BOOST_TEST(annotated_methods::poke(bulldog, 2) == "bite x2");
    BOOST_TEST(zoo::groom(shark) == "carefully");
    BOOST_TEST(garden::prune(rose) == "snip");

    // An overrider can be called by name, as usual.
    BOOST_TEST(
        annotated_methods::BOOST_OPENMETHOD_OVERRIDER(
            poke, (virtual_ptr<Dog>), std::string)::fn(dog) ==
        "bark, ignore");
}

BOOST_AUTO_TEST_CASE(methods_of_both_kinds_with_the_same_name) {
    boost::openmethod::initialize();

    Dog dog;

    BOOST_TEST(mixed::greet(dog) == "woof");
    BOOST_TEST(mixed::greet(dog, dog) == "sniff");
}

BOOST_AUTO_TEST_CASE(macro_methods_before_annotated_overriders) {
    boost::openmethod::initialize();

    Dog dog;

    BOOST_TEST(ordered::greet_animal(dog) == "woof");
    BOOST_TEST(ordered::greet_dog(dog) == "grr");
}

#endif
