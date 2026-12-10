// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

#include "test_capture_errors.hpp"

#include <boost/openmethod/initialize.hpp>

#include "test_classes.hpp"

#define BOOST_TEST_MODULE dispatch_best_overrider
#include <boost/test/unit_test.hpp>

#include <string>

using namespace boost::openmethod;

using capture = capture_errors<test_registry>;

// "More specific" ignores the positions where the classes of two overriders
// are unrelated, as C++ overload resolution does, so it is not transitive.
// With the four overriders below and the arguments (E, E, E), all of which
// are applicable, s beats p and r, p beats q and r, but s and q are
// incomparable: q is better in the first position, s in the other two. No
// overrider is more specific than all the others, so the call is ambiguous -
// clang rejects the same overload set - whatever the order in which they
// were registered.

struct A {
    virtual ~A() {
    }
};

struct B : virtual A {};
struct C : virtual A {};
struct D : C {};
struct E : B, D {};

BOOST_OPENMETHOD_TEST_CLASSES(A, B, C, D, E);

// Registered in the order p, q, r, s.
BOOST_OPENMETHOD(pqrs, (virtual_<A&>, virtual_<B&>, virtual_<A&>), std::string);

BOOST_OPENMETHOD_OVERRIDE(pqrs, (B&, E&, B&), std::string) {
    return "p";
}

BOOST_OPENMETHOD_OVERRIDE(pqrs, (D&, B&, B&), std::string) {
    return "q";
}

BOOST_OPENMETHOD_OVERRIDE(pqrs, (B&, E&, A&), std::string) {
    return "r";
}

BOOST_OPENMETHOD_OVERRIDE(pqrs, (C&, E&, E&), std::string) {
    return "s";
}

// Registered in the order s, p, q, r.
BOOST_OPENMETHOD(spqr, (virtual_<A&>, virtual_<B&>, virtual_<A&>), std::string);

BOOST_OPENMETHOD_OVERRIDE(spqr, (C&, E&, E&), std::string) {
    return "s";
}

BOOST_OPENMETHOD_OVERRIDE(spqr, (B&, E&, B&), std::string) {
    return "p";
}

BOOST_OPENMETHOD_OVERRIDE(spqr, (D&, B&, B&), std::string) {
    return "q";
}

BOOST_OPENMETHOD_OVERRIDE(spqr, (B&, E&, A&), std::string) {
    return "r";
}

BOOST_AUTO_TEST_CASE(no_overrider_more_specific_than_all_others) {
    initialize();

    capture capture;
    E e;
    BOOST_CHECK_THROW(pqrs(e, e, e), ambiguous_call);
    BOOST_CHECK_THROW(spqr(e, e, e), ambiguous_call);
}

BOOST_AUTO_TEST_CASE(overrider_more_specific_than_all_others) {
    initialize();

    // p beats q and r, and s is not applicable.
    E e;
    B b;
    BOOST_TEST(pqrs(e, e, b) == "p");
    BOOST_TEST(spqr(e, e, b) == "p");
}

BOOST_OPENMETHOD_TEST_REGISTER_CLASSES();
