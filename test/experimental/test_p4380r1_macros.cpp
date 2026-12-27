// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Tests for the token sequence macros of P4380R1. Without a compiler that
// implements them there is nothing to test, and the whole file reduces to one
// test case that says so.

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/p4380r1_macros.hpp>
#include <boost/openmethod/initialize.hpp>
#include <boost/openmethod/interop/std_unique_ptr.hpp>

#define BOOST_TEST_MODULE p4380r1_macros
#include <boost/test/unit_test.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION || !defined(__cpp_token_macros)

BOOST_AUTO_TEST_CASE(token_macros_not_supported) {
    BOOST_TEST_MESSAGE("compiler does not support token sequence macros");
}

#else

#include <map>
#include <memory>
#include <string>

using boost::openmethod::virtual_;
using boost::openmethod::virtual_ptr;
using boost::openmethod::experimental::declare_method;
using boost::openmethod::experimental::override_method;

struct Animal { virtual ~Animal() = default; };
struct Cat : Animal {};
struct Dog : Animal {};
struct Bulldog : Dog {};
BOOST_OPENMETHOD_CLASSES(Animal, Cat, Dog, Bulldog);

// next, has_next, commas in the body
declare_method!(auto poke(virtual_ptr<Animal>, std::string prefix) -> std::string);

override_method!{
    auto poke(virtual_ptr<Dog>, std::string prefix) -> std::string {
        std::string a = "bark", b = has_next() ? "!" : ".";
        return prefix + a + b;
    }
};

override_method!{
    auto poke(virtual_ptr<Bulldog> dog, std::string prefix) -> std::string {
        return next(dog, prefix) + (has_next() ? " bite" : "");
    }
};

// same name, another arity; two virtual parameters; leading return type
declare_method!(std::string poke(virtual_ptr<Animal>, virtual_ptr<Animal>));

override_method!{
    std::string poke(virtual_ptr<Animal>, virtual_ptr<Animal>) { return "ignore"; }
};
override_method!{
    std::string poke(virtual_ptr<Dog>, virtual_ptr<Cat>) { return "chase"; }
};

// comma in the return type, virtual_ parameter, inline overrider
declare_method!(auto info(virtual_<const Animal&>) -> std::map<int, int>);

override_method!{
    inline auto info(const Dog&) -> std::map<int, int> { return {{1, 2}}; }
};

// move-only argument
declare_method!(auto adopt(boost::openmethod::unique_virtual_ptr<Animal>) -> bool);

override_method!{
    auto adopt(boost::openmethod::unique_virtual_ptr<Dog> dog) -> bool {
        return dog.get() != nullptr;
    }
};

// interoperation with the preprocessor macros, both ways
BOOST_OPENMETHOD(classic, (virtual_ptr<Animal>), int);
override_method!{ auto classic(virtual_ptr<Dog>) -> int { return 1; } };
BOOST_OPENMETHOD_OVERRIDE(classic, (virtual_ptr<Bulldog> dog), int) {
    return 10 + next(dog);
}
declare_method!(auto modern(virtual_ptr<Animal>) -> int);
BOOST_OPENMETHOD_OVERRIDE(modern, (virtual_ptr<Dog>), int) { return 2; }

// across namespaces: by ADL, and by qualified name when ADL cannot help
namespace shapes {
struct Shape { virtual ~Shape() = default; };
declare_method!(auto sides(virtual_ptr<Shape>) -> int);
}
namespace methods {
declare_method!(auto legs(virtual_ptr<Animal>) -> int);
}
namespace app {
struct Square : shapes::Shape {};
BOOST_OPENMETHOD_CLASSES(shapes::Shape, Square);
override_method!{ auto sides(virtual_ptr<Square>) -> int { return 4; } };
override_method!{ auto methods::legs(virtual_ptr<Dog>) -> int { return 4; } };
}

// another registry
struct other_registry
    : boost::openmethod::registry<
          boost::openmethod::policies::std_rtti,
          boost::openmethod::policies::fast_perfect_hash,
          boost::openmethod::policies::vptr_vector> {};
BOOST_OPENMETHOD_CLASSES(Animal, Dog, other_registry);
declare_method!(auto other(virtual_ptr<Animal, other_registry>) -> int; other_registry);
override_method!{ auto other(virtual_ptr<Dog, other_registry>) -> int { return 7; } };

// overloaded methods: same arity and other types, another hierarchy, two
// virtual parameters
struct Plant { virtual ~Plant() = default; };
struct Rose : Plant {};
BOOST_OPENMETHOD_CLASSES(Plant, Rose);

declare_method!(auto nudge(virtual_ptr<Animal>, int) -> std::string);
declare_method!(auto nudge(virtual_ptr<Animal>, const std::string&) -> std::string);
declare_method!(auto nudge(virtual_ptr<Plant>) -> std::string);
declare_method!(auto nudge(virtual_ptr<Animal>, virtual_ptr<Plant>) -> std::string);

override_method!{ auto nudge(virtual_ptr<Dog>, int i) -> std::string { return "dog " + std::to_string(i); } };
override_method!{ auto nudge(virtual_ptr<Dog>, const std::string& s) -> std::string { return "dog " + s; } };
override_method!{ auto nudge(virtual_ptr<Rose>) -> std::string { return "rose"; } };
override_method!{ auto nudge(virtual_ptr<Dog>, virtual_ptr<Rose>) -> std::string { return "dog and rose"; } };

BOOST_AUTO_TEST_CASE(token_macros) {
    boost::openmethod::initialize();
    boost::openmethod::initialize<other_registry>();

    Animal animal; Cat cat; Dog dog; Bulldog bulldog; app::Square square;
    BOOST_TEST(poke(dog, "a ") == "a bark.");
    BOOST_TEST(poke(bulldog, "") == "bark. bite");
    BOOST_TEST(poke(dog, cat) == "chase");
    BOOST_TEST(poke(bulldog, cat) == "chase");
    BOOST_TEST(poke(cat, dog) == "ignore");
    BOOST_TEST((info(dog) == std::map<int, int>{{1, 2}}));
    BOOST_TEST(adopt(boost::openmethod::make_unique_virtual<Bulldog>()));
    BOOST_TEST(classic(dog) == 1);
    BOOST_TEST(classic(bulldog) == 11);
    BOOST_TEST(modern(bulldog) == 2);
    BOOST_TEST(sides(square) == 4);
    BOOST_TEST(methods::legs(bulldog) == 4);
    BOOST_TEST((other(virtual_ptr<Animal, other_registry>(dog)) == 7));
    {
        Rose rose;
        Animal& a = dog;
        Plant& p = rose;
        BOOST_TEST(nudge(a, 1) == "dog 1");
        BOOST_TEST(nudge(a, std::string("x")) == "dog x");
        BOOST_TEST(nudge(p) == "rose");
        BOOST_TEST(nudge(a, p) == "dog and rose");
    }
}

#endif
