// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// The cone of a parameter's class, as its registry publishes it to the method's,
// when multiple inheritance keeps it from being a range of the classes. The
// same method is declared in the registry of its classes, and in another one:
// every call must have the same outcome in both.

#include <boost/openmethod.hpp>
#include <boost/openmethod/policies/throw_error_handler.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>
#include <boost/openmethod/initialize.hpp>

#include <string>
#include <vector>

#define BOOST_TEST_MODULE mixed_registries_multiple_inheritance
#include <boost/test/unit_test.hpp>

using namespace boost::openmethod;

struct class_registry :
    default_registry::with<policies::throw_error_handler> {};

struct method_registry :
    default_registry::with<
        policies::vptr_map<>,
        policies::throw_error_handler>::without<policies::type_hash> {};

static_assert(!detail::same_registry<class_registry, method_registry>::value);

struct Root {
    virtual ~Root() = default;
};

// `Both` is numbered under `Left`, before `Right`: the cone of `Right` is not a
// range, and `Right` does not come first in it.
struct Left : virtual Root {};
struct Right : virtual Root {};
struct Both : Left, virtual Right {};
struct RightOnly : virtual Right {};
struct Join : Both, RightOnly {};
struct Leaf : Both {};

BOOST_OPENMETHOD_CLASSES(
    Root, Left, Right, Both, RightOnly, Join, Leaf, class_registry);

#define MAKE_METHODS(ID, REGISTRY)                                             \
    BOOST_OPENMETHOD(                                                          \
        ID##_root,                                                             \
        (virtual_<Root&, class_registry>, virtual_<Root&, class_registry>),    \
        std::string, REGISTRY);                                                \
                                                                               \
    BOOST_OPENMETHOD_OVERRIDE(ID##_root, (Root&, Root&), std::string) {        \
        return "Root, Root";                                                   \
    }                                                                          \
                                                                               \
    BOOST_OPENMETHOD_OVERRIDE(ID##_root, (Left & a, Root & b), std::string) {  \
        return "Left, Root > " + next(a, b);                                   \
    }                                                                          \
                                                                               \
    BOOST_OPENMETHOD_OVERRIDE(ID##_root, (Root & a, Right & b), std::string) { \
        return "Root, Right > " + next(a, b);                                  \
    }                                                                          \
                                                                               \
    BOOST_OPENMETHOD_OVERRIDE(ID##_root, (Both & a, Both & b), std::string) {  \
        return "Both, Both > " + next(a, b);                                   \
    }                                                                          \
                                                                               \
    BOOST_OPENMETHOD(                                                          \
        ID##_right,                                                            \
        (virtual_<Right&, class_registry>, virtual_<Right&, class_registry>),  \
        std::string, REGISTRY);                                                \
                                                                               \
    BOOST_OPENMETHOD_OVERRIDE(ID##_right, (Right&, Right&), std::string) {     \
        return "Right, Right";                                                 \
    }                                                                          \
                                                                               \
    BOOST_OPENMETHOD_OVERRIDE(                                                 \
        ID##_right, (Both & a, Right & b), std::string) {                      \
        return "Both, Right > " + next(a, b);                                  \
    }                                                                          \
                                                                               \
    BOOST_OPENMETHOD_OVERRIDE(                                                 \
        ID##_right, (RightOnly & a, RightOnly & b), std::string) {             \
        return "RightOnly, RightOnly > " + next(a, b);                         \
    }                                                                          \
                                                                               \
    BOOST_OPENMETHOD_OVERRIDE(ID##_right, (Join & a, Leaf & b), std::string) { \
        return "Join, Leaf > " + next(a, b);                                   \
    }

MAKE_METHODS(native, class_registry)
MAKE_METHODS(foreign, method_registry)

template<class Fn>
auto outcome(Fn fn) -> std::string {
    try {
        return fn();
    } catch (const no_overrider&) {
        return "no overrider";
    } catch (const ambiguous_call&) {
        return "ambiguous";
    }
}

BOOST_AUTO_TEST_CASE(same_outcome_in_another_registry) {
    initialize<class_registry>();
    initialize<method_registry>();

    Root root;
    Left left;
    Right right;
    Both both;
    RightOnly right_only;
    Join join;
    Leaf leaf;

    std::vector<Root*> roots{
        &root, &left, &right, &both, &right_only, &join, &leaf
    };
    std::vector<Right*> rights{&right, &both, &right_only, &join, &leaf};

    for (auto a : roots) {
        for (auto b : roots) {
            BOOST_TEST(outcome([&] {
                return foreign_root(*a, *b);
            }) == outcome([&] { return native_root(*a, *b); }));
        }
    }

    for (auto a : rights) {
        for (auto b : rights) {
            BOOST_TEST(outcome([&] {
                return foreign_right(*a, *b);
            }) == outcome([&] { return native_right(*a, *b); }));
        }
    }

    // The comparison is not between two failures.
    BOOST_TEST(foreign_right(both, right) == "Both, Right > Right, Right");
    BOOST_TEST(
        foreign_right(right_only, right_only) ==
        "RightOnly, RightOnly > Right, Right");
    BOOST_TEST(foreign_root(left, left) == "Left, Root > Root, Root");
}
