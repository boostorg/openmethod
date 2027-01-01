// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Tests for methods and overriders declared as annotated functions. Without a
// compiler that supports C++26 reflection there is nothing to test, and the
// whole file reduces to one test case that says so.

#include <boost/openmethod.hpp>
#include <boost/openmethod/annotations.hpp>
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
using namespace boost::openmethod::annotations;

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

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

[[=method]] inline std::string poke(virtual_ptr<Matrix> matrix) {
    return method_of<>::fn(matrix);
}

[[=method]] inline std::string poke(virtual_ptr<Animal> animal, int i) {
    return method_of<>::fn(animal, i);
}

[[=method]] inline std::string poke(virtual_ptr<Animal> animal, long i) {
    return method_of<>::fn(animal, i);
}

[[=method]]
inline std::string poke(virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    return method_of<>::fn(a, b);
}

// Not a method: a better match for a Bulldog, that must be ignored.
std::string poke(virtual_ptr<Bulldog>, char) {
    return "function";
}

} // namespace app

namespace ext {

[[=override(^^app, "poke")]] std::string poke_(virtual_ptr<Dog>) {
    return "dog";
}

[[=override(^^app, "poke")]] std::string poke_(virtual_ptr<Bulldog> dog) {
    return "bulldog " + next_overrider(dog);
}

[[=override(^^app, "poke")]] std::string poke_(virtual_ptr<Diagonal>) {
    return "diagonal";
}

[[=override(^^app, "poke")]] std::string poke_(virtual_ptr<Dog>, int) {
    return "dog int";
}

[[=override(^^app, "poke")]] std::string poke_(virtual_ptr<Dog>, long) {
    return "dog long";
}

[[=override(^^app, "poke")]]
std::string poke_(virtual_ptr<Dog>, virtual_ptr<Animal>) {
    return "dog animal";
}

[[=override(^^app, "poke")]]
std::string poke_(virtual_ptr<Dog> a, virtual_ptr<Bulldog> b) {
    return "dog bulldog " + next_overrider(a, b);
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

[[=method]]
inline void postfix(virtual_ptr<const Node> node, std::ostream& os) {
    method_of<>::fn(node, os);
}

[[=override("postfix")]]
void postfix_(virtual_ptr<const Variable> var, std::ostream& os) {
    os << var->value;
}

[[=override("postfix")]]
void postfix_(virtual_ptr<const Plus> plus, std::ostream& os) {
    postfix(plus->left, os);
    os << ' ';
    postfix(plus->right, os);
    os << " +";
}

[[=override("postfix")]]
void postfix_(virtual_ptr<const BigPlus> plus, std::ostream& os) {
    os << '[';
    next_overrider(plus, os);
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

[[=method]]
inline std::string find(
    int, virtual_ptr<Animal> animal, virtual_ptr<Plant> plant) {
    return method_of<>::fn(0, animal, plant);
}

[[=override("find")]]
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

[[=method]] inline std::string poke(virtual_ptr<ast::Node> node) {
    constexpr auto self = std::meta::access_context::current().scope();

    return [&] { return method_of<self>::fn(node); }();
}

[[=override("poke")]] std::string poke_(virtual_ptr<ast::Plus>) {
    return "plus";
}

[[=override("poke")]] std::string poke_(virtual_ptr<ast::BigPlus> plus) {
    constexpr auto self = std::meta::access_context::current().scope();

    return [&] { return "big " + next_overrider<self>(plus); }();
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

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

[[=method]] inline std::string bark(int i, virtual_ptr<Animal> animal) {
    return method_of<>::fn(i, animal);
}

namespace enclosing {

// Not a method: it hides nothing.
void bark(int) {
}

namespace inner {

[[=override("bark")]] std::string bark_(int, virtual_ptr<Dog>);

} // namespace inner
} // namespace enclosing

namespace enclosing::inner {

std::string bark_(int, virtual_ptr<Dog>) {
    return "woof";
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^enclosing::inner>);

} // namespace enclosing::inner

[[=override("poke")]] std::string poke_(virtual_ptr<Dog>) {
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

// As in a call, an overrider sees only the methods that come before it.
namespace declaration_order {

struct Animal {
    virtual ~Animal() = default;
};

struct Dog : Animal {};

struct Plant {
    virtual ~Plant() = default;

    // Declared first as a friend, before the method: what counts is where
    // the annotation is.
    friend std::string poke_(virtual_ptr<Plant>);
};

struct Rose : Plant {};

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

[[=override("poke")]] std::string poke_(virtual_ptr<Animal>) {
    return "noise";
}

// The method for `Dog`, below, matches this overrider better. It comes after
// it: the overrider does not see it, here or where it is registered.
[[=override("poke")]] std::string poke_(virtual_ptr<Dog> dog) {
    return "bark, " + next_overrider(dog);
}

[[=method]] inline std::string poke(virtual_ptr<Plant> plant) {
    return method_of<>::fn(plant);
}

[[=override("poke")]] std::string poke_(virtual_ptr<Rose>) {
    return "prick";
}

[[=override("poke")]] std::string poke_(virtual_ptr<Plant>) {
    return "rustle";
}

[[=method]] inline std::string poke(virtual_ptr<Dog> dog) {
    return method_of<>::fn(dog);
}

[[=override("poke")]] std::string poke_dog(virtual_ptr<Dog>) {
    return "woof";
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^declaration_order>);
BOOST_OPENMETHOD_CLASSES(Animal, Dog, Plant, Rose);

BOOST_AUTO_TEST_CASE(methods_before_overriders) {
    boost::openmethod::initialize();

    Dog dog;
    Animal& animal = dog;
    Plant plant;
    Rose rose;

    BOOST_TEST(poke(animal) == "bark, noise");
    BOOST_TEST(poke(virtual_ptr<Dog>(dog)) == "woof");
    BOOST_TEST(poke(plant) == "rustle");
    BOOST_TEST(poke(rose) == "prick");
}

} // namespace declaration_order

// A method declared later in a nearer namespace hides nothing from an
// overrider that comes before it, and an overrider counts from its annotation,
// not from its body.
namespace nearer_method {

// In a namespace of their own: the lookup does not find `poke` through them.
namespace types {

struct Animal {
    virtual ~Animal() = default;
};

struct Dog : Animal {};
struct Cat : Animal {};

} // namespace types

[[=method]] inline std::string poke(virtual_ptr<types::Animal> animal) {
    return method_of<>::fn(animal);
}

[[=override("poke")]] std::string poke_(virtual_ptr<types::Animal>) {
    return "noise";
}

namespace app {
namespace inner {

[[=override("poke")]] std::string poke_(virtual_ptr<types::Dog> dog);

} // namespace inner

// From here on, a call to `poke` made in `app` finds this method only.
[[=method]] inline std::string poke(virtual_ptr<types::Cat> cat) {
    return method_of<>::fn(cat);
}

namespace inner {

std::string poke_(virtual_ptr<types::Dog> dog) {
    return "bark, " + next_overrider(dog);
}

[[=override("poke")]] std::string poke_(virtual_ptr<types::Cat>) {
    return "meow";
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^inner>);

} // namespace inner
} // namespace app

BOOST_OPENMETHOD_REGISTER(register_overriders<^^nearer_method>);
BOOST_OPENMETHOD_CLASSES(types::Animal, types::Dog, types::Cat);

BOOST_AUTO_TEST_CASE(method_declared_later_in_a_nearer_namespace) {
    boost::openmethod::initialize();

    types::Dog dog;
    types::Cat cat;

    BOOST_TEST(poke(dog) == "bark, noise");
    BOOST_TEST(poke(cat) == "noise");
    BOOST_TEST(app::poke(cat) == "meow");
}

} // namespace nearer_method

// A method in an inner namespace hides those of the same name further out: the
// outer `poke` would be ambiguous with the inner one.
namespace hiding {

[[=method]] inline std::string poke(virtual_ptr<ast::Node> node) {
    return method_of<>::fn(node);
}

namespace inner {

[[=method]] inline std::string poke(virtual_ptr<ast::Node> node) {
    return method_of<>::fn(node);
}

[[=override("poke")]] std::string poke_(virtual_ptr<ast::Variable>) {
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

[[=method]] inline int sides(virtual_ptr<Shape> shape) {
    return method_of<>::fn(shape);
}

} // namespace adl_shapes

namespace adl_enum {

enum class unit { metre };

[[=method]] inline int length(virtual_ptr<adl_shapes::Shape> shape, unit u) {
    return method_of<>::fn(shape, u);
}

} // namespace adl_enum

namespace adl_pointer {

struct Pen {};

[[=method]]
inline int draw(virtual_ptr<adl_shapes::Shape> shape, const Pen* pen) {
    return method_of<>::fn(shape, pen);
}

} // namespace adl_pointer

namespace adl_template {

struct Color {};

[[=method]]
inline int paint(
    virtual_ptr<adl_shapes::Shape> shape, std::vector<Color> colors) {
    return method_of<>::fn(shape, colors);
}

} // namespace adl_template

namespace adl_app {

struct Square : adl_shapes::Shape {};

BOOST_OPENMETHOD_CLASSES(adl_shapes::Shape, Square);

[[=override("sides")]] int sides_(virtual_ptr<Square>) {
    return 4;
}

[[=override("length")]] int length_(virtual_ptr<Square>, adl_enum::unit) {
    return 5;
}

[[=override("draw")]]
int draw_(virtual_ptr<Square>, const adl_pointer::Pen*) {
    return 6;
}

[[=override("paint")]]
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

// Like the scan of `register_classes`, the lookup does not look in `boost`,
// unless asked to.
namespace boost::openmethod_test_annotations {

struct Shape {
    virtual ~Shape() = default;
};

struct Circle : Shape {};

[[=method]] inline int sides(virtual_ptr<Shape> shape) {
    return method_of<>::fn(shape);
}

// In the namespace of the method.
[[=override("sides")]] int circle_sides(virtual_ptr<Circle>) {
    return 0;
}

BOOST_OPENMETHOD_REGISTER(
    register_overriders<^^boost::openmethod_test_annotations>);

} // namespace boost::openmethod_test_annotations

namespace excluded_namespaces {

using namespace boost::openmethod_test_annotations;

struct Square : Shape {};

BOOST_OPENMETHOD_CLASSES(Shape, Circle, Square);

// ADL would not find the method.
[[=override(^^boost::openmethod_test_annotations, "sides")]]
int square_sides(virtual_ptr<Square>) {
    return 4;
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^excluded_namespaces>);

BOOST_AUTO_TEST_CASE(method_in_boost) {
    boost::openmethod::initialize();

    Circle circle;
    Square square;

    BOOST_TEST(sides(circle) == 0);
    BOOST_TEST(sides(square) == 4);
}

} // namespace excluded_namespaces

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
[[=method]] inline std::string poke(animal_ptr animal) {
    return method_of<>::fn(animal);
}

// The parameters use two registries: the annotation must choose. An alias is
// accepted.
using garden = garden_registry;

[[=method(^^garden)]]
inline std::string find(animal_ptr animal, virtual_ptr<Plant, garden> plant) {
    return method_of<>::fn(animal, plant);
}

// The parameter uses another registry than the method.
[[=method(^^garden)]] inline std::string chase(animal_ptr animal) {
    return method_of<>::fn(animal);
}

[[=override("poke")]] std::string poke_(dog_ptr) {
    return "bark";
}

[[=override("find")]]
std::string find_(animal_ptr, virtual_ptr<Rose, garden>) {
    return "rose";
}

[[=override("find")]]
std::string find_(dog_ptr dog, virtual_ptr<Rose, garden> rose) {
    return "sniff " + next_overrider(dog, rose);
}

[[=override("chase")]] std::string chase_(dog_ptr) {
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
