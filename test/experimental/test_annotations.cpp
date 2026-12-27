// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Tests for methods and overriders declared as annotated functions. Without a
// compiler that supports C++26 reflection there is nothing to test, and the
// whole file reduces to one test case that says so.

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>
#include <boost/openmethod/initialize.hpp>

#define BOOST_TEST_MODULE annotations
#include <boost/test/unit_test.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

BOOST_AUTO_TEST_CASE(reflection_not_supported) {
    BOOST_TEST_MESSAGE("compiler does not support C++26 reflection");
}

#else

#include <sstream>
#include <string>

using boost::openmethod::virtual_ptr;
using namespace boost::openmethod::experimental;

// Overloaded methods: same arity and other types, another hierarchy, two
// virtual parameters; an ordinary function of the same name; and overriders in
// another namespace than the methods.
namespace overloads {

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};
struct Bulldog : Dog {};
struct Matrix { virtual ~Matrix() = default; };
struct Diagonal : Matrix {};

BOOST_OPENMETHOD_CLASSES(Animal, Dog, Bulldog, Matrix, Diagonal);

namespace app {

[[=open_method]] std::string poke(virtual_ptr<Animal> animal) {
    return method_of<^^animal>::fn(animal);
}

[[=open_method]] std::string poke(virtual_ptr<Matrix> matrix) {
    return method_of<^^matrix>::fn(matrix);
}

[[=open_method]] std::string poke(virtual_ptr<Animal> animal, int i) {
    return method_of<^^animal>::fn(animal, i);
}

[[=open_method]] std::string poke(virtual_ptr<Animal> animal, long i) {
    return method_of<^^animal>::fn(animal, i);
}

[[=open_method]]
std::string poke(virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    return method_of<^^a>::fn(a, b);
}

// Not a method: a better match for a Bulldog, that must be ignored.
std::string poke(virtual_ptr<Bulldog>, char) {
    return "function";
}

} // namespace app

namespace ext {

[[=overrides(^^app, "poke")]] std::string poke_(virtual_ptr<Dog>) {
    return "dog";
}

[[=overrides(^^app, "poke")]] std::string poke_(virtual_ptr<Bulldog> dog) {
    return "bulldog " + next<^^dog>(dog);
}

[[=overrides(^^app, "poke")]] std::string poke_(virtual_ptr<Diagonal>) {
    return "diagonal";
}

[[=overrides(^^app, "poke")]] std::string poke_(virtual_ptr<Dog>, int) {
    return "dog int";
}

[[=overrides(^^app, "poke")]] std::string poke_(virtual_ptr<Dog>, long) {
    return "dog long";
}

[[=overrides(^^app, "poke")]]
std::string poke_(virtual_ptr<Dog>, virtual_ptr<Animal>) {
    return "dog animal";
}

[[=overrides(^^app, "poke")]]
std::string poke_(virtual_ptr<Dog> a, virtual_ptr<Bulldog> b) {
    return "dog bulldog " + next<^^a>(a, b);
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^ext>);

} // namespace ext

BOOST_AUTO_TEST_CASE(overloaded_methods) {
    boost::openmethod::initialize();

    Dog dog;
    Bulldog bulldog;
    Diagonal diagonal;

    BOOST_TEST(app::poke(dog) == "dog");
    BOOST_TEST(app::poke(bulldog) == "bulldog dog");
    BOOST_TEST(app::poke(diagonal) == "diagonal");
    BOOST_TEST(app::poke(bulldog, 1) == "dog int");
    BOOST_TEST(app::poke(bulldog, 1L) == "dog long");
    BOOST_TEST(app::poke(dog, dog) == "dog animal");
    BOOST_TEST(app::poke(dog, bulldog) == "dog bulldog dog animal");
}

} // namespace overloads

// A method that returns nothing, with a non-virtual parameter taken by
// reference, called from its own overriders.
namespace ast {

struct Node {
    virtual ~Node() = default;
};

struct Variable : Node {
    explicit Variable(int value) : value(value) {
    }

    int value;
};

struct Plus : Node {
    Plus(const Node& left, const Node& right) : left(left), right(right) {
    }

    const Node& left;
    const Node& right;
};

struct BigPlus : Plus {
    using Plus::Plus;
};

BOOST_OPENMETHOD_CLASSES(Node, Variable, Plus, BigPlus);

[[=open_method]]
void postfix(virtual_ptr<const Node> node, std::ostream& os) {
    method_of<^^node>::fn(node, os);
}

[[=overrides(^^ast, "postfix")]]
void postfix_(virtual_ptr<const Variable> var, std::ostream& os) {
    os << var->value;
}

[[=overrides(^^ast, "postfix")]]
void postfix_(virtual_ptr<const Plus> plus, std::ostream& os) {
    postfix(plus->left, os);
    os << ' ';
    postfix(plus->right, os);
    os << " +";
}

[[=overrides(^^ast, "postfix")]]
void postfix_(virtual_ptr<const BigPlus> plus, std::ostream& os) {
    os << '[';
    next<^^plus>(plus, os);
    os << ']';
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^ast>);

BOOST_AUTO_TEST_CASE(recursive_method) {
    boost::openmethod::initialize();

    Variable a{2}, b{3};
    Plus plus{a, b};
    BigPlus big{a, plus};

    std::ostringstream os;
    postfix(big, os);
    BOOST_TEST(os.str() == "[2 2 3 + +]");
}

} // namespace ast

#endif
