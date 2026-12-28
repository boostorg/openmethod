// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// https://godbolt.org/z/jq69WvGhv

// clang-format off

#include <boost/openmethod/experimental/annotations.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// There is nothing to show without C++26 reflection.
auto main() -> int {
    return 0;
}

#else

// tag::content[]
#include <string>

struct Animal {
    Animal(std::string name) : name(name) {}
    std::string name;
    virtual ~Animal() = default;
};

struct Cat : Animal {
    using Animal::Animal;
};

struct Dog : Animal {
    using Animal::Animal;
};

struct Bulldog : Dog {
    using Dog::Dog;
};

#include <iostream>
#include <memory>

#include <boost/openmethod/experimental/annotations.hpp>
#include <boost/openmethod/initialize.hpp>

using boost::openmethod::virtual_ptr;
using namespace boost::openmethod::experimental::annotations;

[[=method]]
inline void poke(std::ostream& os, virtual_ptr<Animal> animal) {
    method_of<>::fn(os, animal); // drat! cannot be generated
}

[[=method]]
inline void meet(
    std::ostream& os, virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    method_of<>::fn(os, a, b); // and double drat!
}

[[=overrider("poke")]]
void hiss(std::ostream& os, virtual_ptr<Cat> cat) {
    os << cat->name << " hisses";
}

[[=overrider("poke")]]
void bark(std::ostream& os, virtual_ptr<Dog> dog) {
    os << dog->name << " barks";
}

[[=overrider("poke")]]
void bark_and_bite(std::ostream& os, virtual_ptr<Bulldog> dog) {
    next_overrider(os, dog);
    os << " and bites back";
}

[[=overrider("meet")]]
void ignore(std::ostream& os, virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    os << a->name << " and " << b->name << " ignore each other";
}

[[=overrider("meet")]]
void wag_tails(std::ostream& os, virtual_ptr<Dog>, virtual_ptr<Dog>) {
    os << "Both wag tails";
}

[[=overrider("meet")]]
void chase(std::ostream& os, virtual_ptr<Dog> dog, virtual_ptr<Cat> cat) {
    os << dog->name << " chases " << cat->name;
}

[[=overrider("meet")]]
void run_away(std::ostream& os, virtual_ptr<Cat> cat, virtual_ptr<Dog> dog) {
    os << cat->name << " runs away from " << dog->name;
}

static boost::openmethod::footer<> registrar;

auto main() -> int {
    boost::openmethod::initialize();

    std::unique_ptr<Animal> felix = std::make_unique<Cat>("Felix");
    std::unique_ptr<Animal> tom = std::make_unique<Cat>("Tom");
    std::unique_ptr<Animal> snoopy = std::make_unique<Dog>("Snoopy");
    std::unique_ptr<Animal> hector = std::make_unique<Bulldog>("Hector");

    poke(std::cout, *felix); // Felix hisses
    std::cout << ".\n";

    poke(std::cout, *snoopy); // Snoopy barks
    std::cout << ".\n";

    poke(std::cout, *hector); // Hector barks and bites back
    std::cout << ".\n";

    meet(std::cout, *felix, *snoopy); // Felix runs away from Snoopy
    std::cout << ".\n";

    meet(std::cout, *snoopy, *felix); // Snoopy chases Felix
    std::cout << ".\n";

    meet(std::cout, *snoopy, *hector); // Both wag tails
    std::cout << ".\n";

    meet(std::cout, *felix, *tom); // Felix and Tom ignore each other
    std::cout << ".\n";

    return 0;
}
// end::content[]

#endif
