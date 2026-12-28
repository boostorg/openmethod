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
#include <boost/openmethod/policies/throw_error_handler.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>

#define BOOST_TEST_MODULE annotations
#include <boost/test/unit_test.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

BOOST_AUTO_TEST_CASE(reflection_not_supported) {
    BOOST_TEST_MESSAGE("compiler does not support C++26 reflection");
}

#else

#include <sstream>
#include <string>
#include <vector>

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
    return method_of<>::fn(animal);
}

[[=open_method]] std::string poke(virtual_ptr<Matrix> matrix) {
    return method_of<>::fn(matrix);
}

[[=open_method]] std::string poke(virtual_ptr<Animal> animal, int i) {
    return method_of<>::fn(animal, i);
}

[[=open_method]] std::string poke(virtual_ptr<Animal> animal, long i) {
    return method_of<>::fn(animal, i);
}

[[=open_method]]
std::string poke(virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    return method_of<>::fn(a, b);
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
    return "bulldog " + next(dog);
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
    return "dog bulldog " + next(a, b);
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
    method_of<>::fn(node, os);
}

[[=overrides("postfix")]]
void postfix_(virtual_ptr<const Variable> var, std::ostream& os) {
    os << var->value;
}

[[=overrides("postfix")]]
void postfix_(virtual_ptr<const Plus> plus, std::ostream& os) {
    postfix(plus->left, os);
    os << ' ';
    postfix(plus->right, os);
    os << " +";
}

[[=overrides("postfix")]]
void postfix_(virtual_ptr<const BigPlus> plus, std::ostream& os) {
    os << '[';
    next(plus, os);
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

// `register_classes` finds annotated methods, and registers the classes they
// dispatch on, with those that derive from them.
namespace scan {

struct Animal {
    virtual ~Animal() = default;
};

struct Dog : Animal {};

struct Plant {
    virtual ~Plant() = default;
};

struct Rose : Plant {};

struct Mineral {
    virtual ~Mineral() = default;
};

struct Quartz : Mineral {};

[[=open_method]]
std::string find(int, virtual_ptr<Animal> animal, virtual_ptr<Plant> plant) {
    return method_of<>::fn(0, animal, plant);
}

[[=overrides("find")]]
std::string find_(int, virtual_ptr<Dog>, virtual_ptr<Rose>) {
    return "sniff";
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^scan>);
BOOST_OPENMETHOD_REGISTER_CLASSES(^^scan);

BOOST_AUTO_TEST_CASE(scan_finds_annotated_methods) {
    using registry = boost::openmethod::default_registry;

    boost::openmethod::initialize();

    Dog dog;
    Rose rose;

    BOOST_TEST(find(0, dog, rose) == "sniff");
    BOOST_TEST(registry::static_vptr<Animal> != nullptr);
    BOOST_TEST(registry::static_vptr<Plant> != nullptr);
    BOOST_TEST(registry::static_vptr<Mineral> == nullptr);
    BOOST_TEST(registry::static_vptr<Quartz> == nullptr);
}

} // namespace scan

// In a lambda, the function has to be specified.
namespace lambdas {

[[=open_method]] std::string poke(virtual_ptr<ast::Node> node) {
    constexpr auto self = std::meta::access_context::current().scope();

    return [&] { return method_of<self>::fn(node); }();
}

[[=overrides("poke")]] std::string poke_(virtual_ptr<ast::Plus>) {
    return "plus";
}

[[=overrides("poke")]] std::string poke_(virtual_ptr<ast::BigPlus> plus) {
    constexpr auto self = std::meta::access_context::current().scope();

    return [&] { return "big " + next<self>(plus); }();
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^lambdas>);

BOOST_AUTO_TEST_CASE(in_a_lambda) {
    boost::openmethod::initialize();

    ast::Variable a{1};
    ast::BigPlus big{a, a};

    BOOST_TEST(poke(big) == "big plus");
}

} // namespace lambdas

// Looking up the method.
namespace lookup {

struct Animal {
    virtual ~Animal() = default;
};

struct Dog : Animal {};

[[=open_method]] std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

namespace enclosing {

// Not a method: it hides nothing.
void bark(int) {
}

namespace inner {

[[=overrides("bark")]] std::string bark_(int, virtual_ptr<Dog>);

} // namespace inner
} // namespace enclosing

[[=open_method]] std::string bark(int i, virtual_ptr<Animal> animal) {
    return method_of<>::fn(i, animal);
}

namespace enclosing::inner {

std::string bark_(int, virtual_ptr<Dog>) {
    return "woof";
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^enclosing::inner>);

} // namespace enclosing::inner

[[=overrides("poke")]] std::string poke_(virtual_ptr<Dog>) {
    return "bark";
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^lookup>);
BOOST_OPENMETHOD_CLASSES(Animal, Dog);

BOOST_AUTO_TEST_CASE(enclosing_namespaces) {
    boost::openmethod::initialize();

    Dog dog;

    BOOST_TEST(poke(dog) == "bark");
    BOOST_TEST(bark(0, dog) == "woof");
}

} // namespace lookup

// A method in an inner namespace hides those of the same name further out: the
// outer `poke` would be ambiguous with the inner one.
namespace hiding {

[[=open_method]] std::string poke(virtual_ptr<ast::Node> node) {
    return method_of<>::fn(node);
}

namespace inner {

[[=open_method]] std::string poke(virtual_ptr<ast::Node> node) {
    return method_of<>::fn(node);
}

[[=overrides("poke")]] std::string poke_(virtual_ptr<ast::Variable>) {
    return "inner";
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^inner>);

BOOST_AUTO_TEST_CASE(inner_method_hides_outer) {
    boost::openmethod::initialize();

    ast::Variable variable{1};

    BOOST_TEST(poke(variable) == "inner");
}

} // namespace inner
} // namespace hiding

// ADL: the namespace of a base, of the argument of a class template, of an
// enumeration, and of the class a pointer points to.
namespace adl_shapes {

struct Shape {
    virtual ~Shape() = default;
};

[[=open_method]] int sides(virtual_ptr<Shape> shape) {
    return method_of<>::fn(shape);
}

} // namespace adl_shapes

namespace adl_enum {

enum class unit { metre };

[[=open_method]] int length(virtual_ptr<adl_shapes::Shape> shape, unit u) {
    return method_of<>::fn(shape, u);
}

} // namespace adl_enum

namespace adl_pointer {

struct Pen {};

[[=open_method]]
int draw(virtual_ptr<adl_shapes::Shape> shape, const Pen* pen) {
    return method_of<>::fn(shape, pen);
}

} // namespace adl_pointer

namespace adl_template {

struct Color {};

[[=open_method]]
int paint(virtual_ptr<adl_shapes::Shape> shape, std::vector<Color> colors) {
    return method_of<>::fn(shape, colors);
}

} // namespace adl_template

namespace adl_app {

struct Square : adl_shapes::Shape {};

BOOST_OPENMETHOD_CLASSES(adl_shapes::Shape, Square);

[[=overrides("sides")]] int sides_(virtual_ptr<Square>) {
    return 4;
}

[[=overrides("length")]] int length_(virtual_ptr<Square>, adl_enum::unit) {
    return 5;
}

[[=overrides("draw")]]
int draw_(virtual_ptr<Square>, const adl_pointer::Pen*) {
    return 6;
}

[[=overrides("paint")]]
int paint_(virtual_ptr<Square>, std::vector<adl_template::Color> colors) {
    return static_cast<int>(colors.size());
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^adl_app>);

BOOST_AUTO_TEST_CASE(argument_dependent_lookup) {
    boost::openmethod::initialize();

    Square square;
    adl_pointer::Pen pen;

    BOOST_TEST(sides(square) == 4);
    BOOST_TEST(length(square, adl_enum::unit::metre) == 5);
    BOOST_TEST(draw(square, &pen) == 6);
    BOOST_TEST(paint(square, std::vector<adl_template::Color>(7)) == 7);
}

} // namespace adl_app

namespace registries {

struct zoo_registry :
    boost::openmethod::default_registry::with<
        boost::openmethod::policies::vptr_map<>>::
        without<boost::openmethod::policies::type_hash> {};

struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};
struct Plant { virtual ~Plant() = default; };
struct Rose : Plant {};

using animal_ptr = virtual_ptr<Animal, zoo_registry>;
using dog_ptr = virtual_ptr<Dog, zoo_registry>;

// Not the default registry: it would then depend on `zoo_registry`, in all the
// tests.
struct garden_registry : zoo_registry::with<
                             boost::openmethod::policies::throw_error_handler> {
};

// The parameter specifies the registry.
[[=open_method]] std::string poke(animal_ptr animal) {
    return method_of<>::fn(animal);
}

// The parameters use two registries: the annotation must choose. An alias is
// accepted.
using garden = garden_registry;

[[=open_method(^^garden)]]
std::string find(animal_ptr animal, virtual_ptr<Plant, garden> plant) {
    return method_of<>::fn(animal, plant);
}

// The parameter uses another registry than the method.
[[=open_method(^^garden)]] std::string chase(animal_ptr animal) {
    return method_of<>::fn(animal);
}

[[=overrides("poke")]] std::string poke_(dog_ptr) {
    return "bark";
}

[[=overrides("find")]]
std::string find_(animal_ptr, virtual_ptr<Rose, garden>) {
    return "rose";
}

[[=overrides("find")]]
std::string find_(dog_ptr dog, virtual_ptr<Rose, garden> rose) {
    return "sniff " + next(dog, rose);
}

[[=overrides("chase")]] std::string chase_(dog_ptr) {
    return "run";
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^registries>);
BOOST_OPENMETHOD_CLASSES(Animal, Dog, zoo_registry);
// Finds the classes through `find`.
BOOST_OPENMETHOD_REGISTER_CLASSES(^^registries, ^^garden_registry);

BOOST_AUTO_TEST_CASE(method_in_a_specified_registry) {
    boost::openmethod::initialize<zoo_registry>();
    boost::openmethod::initialize<garden_registry>();

    Dog dog;
    Rose rose;

    BOOST_TEST(poke(dog) == "bark");
    BOOST_TEST(find(dog, rose) == "sniff rose");
    BOOST_TEST(chase(dog) == "run");
}

} // namespace registries

#endif
