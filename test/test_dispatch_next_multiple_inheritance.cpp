// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

#include <boost/openmethod.hpp>
#include <boost/openmethod/initialize.hpp>

#include "test_classes.hpp"

#define BOOST_TEST_MODULE dispatch_next_multiple_inheritance
#include <boost/test/unit_test.hpp>

#include <string>

using namespace boost::openmethod;

// The next overrider depends on the arguments, not only on the overrider that
// calls it. f(B, Y) is the best overrider for both (B, Y) and (D, Y). Without
// it, (B, Y) would get f(A, X); (D, Y) would get f(C, X), which is more
// specific than f(A, X) and less specific than f(B, Y) - the first position,
// where B and C are unrelated, does not count.

struct A {
    virtual ~A() {
    }
};

struct B : virtual A {};
struct C : virtual A {};
struct D : B, C {};

struct X {
    virtual ~X() {
    }
};

struct Y : X {};

BOOST_OPENMETHOD_TEST_CLASSES(A, B, C, D, X, Y);

BOOST_OPENMETHOD(f, (virtual_<A&>, virtual_<X&>), std::string);

BOOST_OPENMETHOD_OVERRIDE(f, (A&, X&), std::string) {
    return "f(A, X)";
}

BOOST_OPENMETHOD_OVERRIDE(f, (B& b, Y& y), std::string) {
    return "f(B, Y) -> " + next(b, y);
}

BOOST_OPENMETHOD_OVERRIDE(f, (C& c, X& x), std::string) {
    return "f(C, X) -> " + next(c, x);
}

BOOST_AUTO_TEST_CASE(next_depends_on_arguments) {
    initialize();

    B b;
    C c;
    D d;
    Y y;

    BOOST_TEST(f(b, y) == "f(B, Y) -> f(A, X)");
    BOOST_TEST(f(d, y) == "f(B, Y) -> f(C, X) -> f(A, X)");
    BOOST_TEST(f(c, y) == "f(C, X) -> f(A, X)");
}

BOOST_OPENMETHOD_TEST_REGISTER_CLASSES();
