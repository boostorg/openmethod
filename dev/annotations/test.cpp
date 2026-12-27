// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Overloaded methods: same arity and other types, another hierarchy, two
// virtual parameters, a method in another namespace, and an ordinary function
// of the same name. Build it as ast.cpp.

#include "annotations.hpp"
#include <boost/openmethod/initialize.hpp>
#include <boost/openmethod/macros.hpp>

#include <cstdio>
#include <string>

using boost::openmethod::method_of;
using boost::openmethod::next;
using boost::openmethod::open_method;
using boost::openmethod::overrides;
using boost::openmethod::virtual_ptr;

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

[[maybe_unused]] static boost::openmethod::register_overriders<^^ext> overriders;

} // namespace ext

int main() {
    boost::openmethod::initialize();

    int failed = 0;
    auto check = [&](const std::string& actual, const char* expected) {
        if (actual != expected) {
            std::printf("got '%s', not '%s'\n", actual.c_str(), expected);
            ++failed;
        }
    };

    Dog dog;
    Bulldog bulldog;
    Diagonal diagonal;

    check(app::poke(dog), "dog");
    check(app::poke(bulldog), "bulldog dog");
    check(app::poke(diagonal), "diagonal");
    check(app::poke(bulldog, 1), "dog int");
    check(app::poke(bulldog, 1L), "dog long");
    check(app::poke(dog, dog), "dog animal");
    check(app::poke(dog, bulldog), "dog bulldog dog animal");

    std::puts(failed ? "FAILED" : "passed");

    return failed;
}
