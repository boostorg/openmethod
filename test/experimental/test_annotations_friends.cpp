// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Overriders that have access to the private members of classes: as friend
// functions, or as static member functions. `BOOST_OPENMETHOD_FOOTER()`, at the
// end of the file, finds them all, except those in the specializations of a
// class template.

#include <boost/openmethod.hpp>
#include <boost/openmethod/experimental/annotations.hpp>
#include <boost/openmethod/initialize.hpp>

#define BOOST_TEST_MODULE annotations_friends
#include <boost/test/unit_test.hpp>

#if !BOOST_OPENMETHOD_HAS_REFLECTION

BOOST_AUTO_TEST_CASE(reflection_not_supported) {
    BOOST_TEST_MESSAGE("this compiler has no C++26 reflection");
}

#else

#include <string>

// clang-format off

using namespace boost::openmethod::experimental::annotations;
using boost::openmethod::virtual_ptr;

// A class declares an overrider a friend.
namespace friend_function {

class Animal {
  public:
    virtual ~Animal() = default;
};

class Dog : public Animal {
    std::string secret = "dog";

    friend std::string bark(virtual_ptr<Dog>);
};

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

[[=overrider("poke")]] std::string bark(virtual_ptr<Dog> dog) {
    return "bark " + dog->secret;
}

BOOST_AUTO_TEST_CASE(overrider_is_a_friend_function) {
    boost::openmethod::initialize();

    Dog dog;

    BOOST_TEST(poke(dog) == "bark dog");
}

} // namespace friend_function

// A base class declares a friend an overrider for a derived class, which is
// incomplete at that point. As with the macros, GCC 16 then warns that the
// affinity of `Dog` was looked up too early; the library looks again once the
// class is complete.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsfinae-incomplete"
#endif

namespace friend_function_of_base {

class Dog;

class Animal {
  public:
    virtual ~Animal() = default;

  private:
    std::string secret = "animal";

    friend std::string bark(virtual_ptr<Dog>);
};

class Dog : public Animal {};

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

[[=overrider("poke")]] std::string bark(virtual_ptr<Dog> dog) {
    return "bark " + dog->secret;
}

BOOST_AUTO_TEST_CASE(overrider_is_a_friend_function_of_the_base) {
    boost::openmethod::initialize();

    Dog dog;

    BOOST_TEST(poke(dog) == "bark animal");
}

} // namespace friend_function_of_base

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

// Overriders are static member functions of the classes they need access to.
// They can be private.
namespace static_member {

class Animal {
  public:
    virtual ~Animal() = default;
};

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

class Dog : public Animal {
    std::string secret = "dog";

    [[=overrider("poke")]] static std::string bark(virtual_ptr<Dog> dog) {
        return "bark " + dog->secret;
    }
};

class Bulldog : public Dog {
    std::string secret = "bulldog";

    [[=overrider("poke")]] static std::string bite(virtual_ptr<Bulldog> dog) {
        return "bite " + dog->secret + ", " + next_overrider(dog);
    }
};

BOOST_AUTO_TEST_CASE(overrider_is_a_static_member_function) {
    boost::openmethod::initialize();

    Dog dog;
    Bulldog bulldog;

    BOOST_TEST(poke(dog) == "bark dog");
    BOOST_TEST(poke(bulldog) == "bite bulldog, bark dog");
}

} // namespace static_member

// Classes declare a friend a class that holds overriders. It may be nested in
// another class.
namespace friend_class {

class Animal {
  public:
    virtual ~Animal() = default;

  private:
    std::string secret = "animal";

    friend struct overriders;
};

class Dog : public Animal {};

class Cat : public Animal {
    std::string secret = "cat";

    friend struct overriders;
};

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

struct overriders {
    [[=overrider("poke")]] static std::string bark(virtual_ptr<Dog> dog) {
        return "bark " + dog->secret;
    }

    struct cats {
        [[=overrider("poke")]] static std::string hiss(virtual_ptr<Cat> cat) {
            return "hiss " + cat->secret;
        }
    };
};

BOOST_AUTO_TEST_CASE(overriders_in_a_friend_class) {
    boost::openmethod::initialize();

    Dog dog;
    Cat cat;

    BOOST_TEST(poke(dog) == "bark animal");
    BOOST_TEST(poke(cat) == "hiss cat");
}

} // namespace friend_class

// A class declares a friend all the specializations of a class template. The
// footer cannot find them: each one is registered.
namespace friend_template {

template<class...> struct poke_overriders;

class Animal {
  public:
    virtual ~Animal() = default;

  private:
    std::string secret = "animal";

    template<class...> friend struct poke_overriders;
};

class Dog : public Animal {};
class Cat : public Animal {};

[[=method]] inline std::string poke(virtual_ptr<Animal> animal) {
    return method_of<>::fn(animal);
}

template<> struct poke_overriders<Dog> {
    [[=overrider("poke")]] static std::string fn(virtual_ptr<Dog> dog) {
        return "bark " + dog->secret;
    }
};

BOOST_OPENMETHOD_REGISTER(register_overriders<^^poke_overriders<Dog>>);

template<> struct poke_overriders<Cat> {
    [[=overrider("poke")]] static std::string fn(virtual_ptr<Cat> cat) {
        return "hiss " + cat->secret;
    }
};

BOOST_OPENMETHOD_REGISTER(register_overriders<^^poke_overriders<Cat>>);

BOOST_AUTO_TEST_CASE(overriders_in_a_friend_template) {
    boost::openmethod::initialize();

    Dog dog;
    Cat cat;

    BOOST_TEST(poke(dog) == "bark animal");
    BOOST_TEST(poke(cat) == "hiss animal");
}

} // namespace friend_template

BOOST_OPENMETHOD_FOOTER();

#endif
