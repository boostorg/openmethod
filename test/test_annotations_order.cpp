// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// An overrider sees the methods that come before it, whatever files and
// namespaces they are in. compile_fail_annotations_order.cpp includes the same
// two headers in the other order.

#include <boost/openmethod.hpp>

#include <string>

struct Cat {
    virtual ~Cat() = default;
};

// Before annotations.hpp is included, the macro does not record where the
// method is. It does not need to: no overrider can come before it.
BOOST_OPENMETHOD(stroke, (boost::openmethod::virtual_ptr<Cat>), std::string);

#include <boost/openmethod/annotations.hpp>
#include <boost/openmethod/initialize.hpp>

#define BOOST_TEST_MODULE annotations_order
#include <boost/test/unit_test.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

BOOST_AUTO_TEST_CASE(reflection_not_supported) {
    BOOST_TEST_MESSAGE("this compiler has no C++26 reflection");
}

#else

#include "test_annotations_order_methods.hpp"
#include "test_annotations_order_overriders.hpp"

[[=boost::openmethod::annotations::override("stroke")]]
std::string stroke_cat(boost::openmethod::virtual_ptr<Cat>) {
    return "purr";
}

BOOST_OPENMETHOD_FOOTER();

BOOST_AUTO_TEST_CASE(methods_in_earlier_headers) {
    boost::openmethod::initialize();

    zoo::Dog dog;
    Cat cat;

    BOOST_TEST(poke(dog) == "bark");
    BOOST_TEST(stroke(cat) == "purr");
}

#endif
