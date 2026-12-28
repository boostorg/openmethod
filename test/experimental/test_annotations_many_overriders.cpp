// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Many overriders, in a global namespace that holds the thousands of functions
// that the headers of the C library declare. A constant evaluation is only
// allowed so many operations: finding the methods must not take a walk through
// all these functions for each overrider.

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>
#include <boost/openmethod/initialize.hpp>

#define BOOST_TEST_MODULE annotations_many_overriders
#include <boost/test/unit_test.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

BOOST_AUTO_TEST_CASE(reflection_not_supported) {
    BOOST_TEST_MESSAGE("this compiler has no C++26 reflection");
}

#else

#include <boost/preprocessor/cat.hpp>
#include <boost/preprocessor/repetition/repeat.hpp>

// clang-format off

using namespace boost::openmethod::experimental::annotations;
using boost::openmethod::virtual_ptr;

struct Animal { virtual ~Animal() = default; };

[[=method]] inline int poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

#define ANIMAL(z, n, unused)                                                   \
    struct BOOST_PP_CAT(Animal, n) : Animal {};                                \
                                                                               \
    [[=overrider("poke")]]                                                     \
    int BOOST_PP_CAT(poke_, n)(virtual_ptr<BOOST_PP_CAT(Animal, n)>) {         \
        return n;                                                              \
    }

BOOST_PP_REPEAT(64, ANIMAL, ~)

BOOST_OPENMETHOD_FOOTER();

BOOST_AUTO_TEST_CASE(many_overriders) {
    boost::openmethod::initialize();

    Animal0 first;
    Animal63 last;

    BOOST_TEST(poke(first) == 0);
    BOOST_TEST(poke(last) == 63);
}

#endif
