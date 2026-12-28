// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// clang-format off

#include <boost/openmethod/experimental/annotations.hpp>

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

#include <boost/openmethod/experimental/annotations.hpp>
#include <boost/openmethod/initialize.hpp>

using boost::openmethod::virtual_ptr;
using namespace boost::openmethod::experimental::annotations;

// tag::friends[]
class Animal {
  public:
    Animal(std::string name) : name(name) {}
    virtual ~Animal() = default;

  protected:
    std::string name;

    friend struct meet_overriders;
};

class Cat : public Animal {
    using Animal::Animal;

    friend void hiss(std::ostream&, virtual_ptr<Cat>);
};

class Dog : public Animal {
    using Animal::Animal;

    friend void bark(std::ostream&, virtual_ptr<Dog>);
};
// end::friends[]

[[=method]]
inline void poke(std::ostream& os, virtual_ptr<Animal> animal) {
    method_of<>::fn(os, animal);
}

[[=method]]
inline void meet(
    std::ostream& os, virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
    method_of<>::fn(os, a, b);
}

// tag::functions[]
[[=overrider("poke")]]
void hiss(std::ostream& os, virtual_ptr<Cat> cat) {
    os << cat->name << " hisses";
}

[[=overrider("poke")]]
void bark(std::ostream& os, virtual_ptr<Dog> dog) {
    os << dog->name << " barks";
}
// end::functions[]

// tag::member[]
class Bulldog : public Dog {
    using Dog::Dog;

    int teeth = 42;

    [[=overrider("poke")]]
    static void show_teeth(std::ostream& os, virtual_ptr<Bulldog> dog) {
        next_overrider(os, dog);
        os << " and shows " << dog->teeth << " teeth";
    }
};
// end::member[]

// tag::class[]
struct meet_overriders {
    [[=overrider("meet")]]
    static void ignore(
        std::ostream& os, virtual_ptr<Animal> a, virtual_ptr<Animal> b) {
        os << a->name << " and " << b->name << " ignore each other";
    }

    [[=overrider("meet")]]
    static void chase(
        std::ostream& os, virtual_ptr<Dog> dog, virtual_ptr<Cat> cat) {
        os << dog->name << " chases " << cat->name;
    }
};
// end::class[]

static boost::openmethod::footer<> registrar;

auto main() -> int {
    boost::openmethod::initialize();

    std::unique_ptr<Animal> felix = std::make_unique<Cat>("Felix");
    std::unique_ptr<Animal> snoopy = std::make_unique<Dog>("Snoopy");
    std::unique_ptr<Animal> hector = std::make_unique<Bulldog>("Hector");

    poke(std::cout, *felix); // Felix hisses
    std::cout << ".\n";

    poke(std::cout, *snoopy); // Snoopy barks
    std::cout << ".\n";

    poke(std::cout, *hector); // Hector barks and shows 42 teeth
    std::cout << ".\n";

    meet(std::cout, *snoopy, *felix); // Snoopy chases Felix
    std::cout << ".\n";

    meet(std::cout, *felix, *hector); // Felix and Hector ignore each other
    std::cout << ".\n";

    return 0;
}
// end::content[]

#endif
