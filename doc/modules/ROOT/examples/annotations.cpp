// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// clang-format off

#include <boost/openmethod.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

// There is nothing to show without C++26 reflection.
auto main() -> int {
    return 0;
}

#else

// tag::content[]
#include <iostream>
#include <memory>
#include <string>

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>
#include <boost/openmethod/initialize.hpp>

using boost::openmethod::virtual_ptr;
using boost::openmethod::experimental::method_of;
using boost::openmethod::experimental::next;
using boost::openmethod::experimental::open_method;
using boost::openmethod::experimental::overrides;
using boost::openmethod::experimental::register_overriders;

namespace animals {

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

BOOST_OPENMETHOD_REGISTER_CLASSES(^^animals, ^^Animal);

[[=open_method]]
void poke(std::ostream& os, virtual_ptr<Animal> animal) {
    method_of<^^animal>::fn(os, animal);
}

[[=open_method]]
void meet(std::ostream& os, virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    method_of<^^a>::fn(os, a, b);
}

} // namespace animals

namespace app {

using namespace animals;

[[=overrides("poke")]]
void hiss(std::ostream& os, virtual_ptr<Cat> cat) {
    os << cat->name << " hisses";
}

[[=overrides("poke")]]
void bark(std::ostream& os, virtual_ptr<Dog> dog) {
    os << dog->name << " barks";
}

[[=overrides("poke")]]
void bark_and_bite(std::ostream& os, virtual_ptr<Bulldog> dog) {
    next<^^dog>(os, dog);
    os << " and bites back";
}

[[=overrides("meet")]]
void ignore(std::ostream& os, virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    os << a->name << " and " << b->name << " ignore each other";
}

[[=overrides("meet")]]
void wag_tails(std::ostream& os, virtual_ptr<Dog>, virtual_ptr<Dog>) {
    os << "Both wag tails";
}

[[=overrides("meet")]]
void chase(std::ostream& os, virtual_ptr<Dog> dog, virtual_ptr<Cat> cat) {
    os << dog->name << " chases " << cat->name;
}

[[=overrides("meet")]]
void run_away(std::ostream& os, virtual_ptr<Cat> cat, virtual_ptr<Dog> dog) {
    os << cat->name << " runs away from " << dog->name;
}

BOOST_OPENMETHOD_REGISTER(register_overriders<^^app>);

} // namespace app

auto main() -> int {
    boost::openmethod::initialize();

    std::unique_ptr<animals::Animal> felix(new animals::Cat("Felix"));
    std::unique_ptr<animals::Animal> tom(new animals::Cat("Tom"));
    std::unique_ptr<animals::Animal> snoopy(new animals::Dog("Snoopy"));
    std::unique_ptr<animals::Animal> hector(new animals::Bulldog("Hector"));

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
