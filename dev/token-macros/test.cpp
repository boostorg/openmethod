#include "token_macros.hpp"
#include <boost/openmethod/initialize.hpp>
#include <boost/openmethod/interop/std_unique_ptr.hpp>

#include <cstdio>
#include <map>
#include <memory>
#include <string>

using boost::openmethod::declare_method;
using boost::openmethod::override_method;
using boost::openmethod::virtual_;
using boost::openmethod::virtual_ptr;

int failures = 0;

#define CHECK(...)                                                             \
    ((__VA_ARGS__) ? void()                                                    \
                   : (++failures,                                              \
                      void(std::printf("%d: %s\n", __LINE__, #__VA_ARGS__))))

struct Animal { virtual ~Animal() = default; };
struct Cat : Animal {};
struct Dog : Animal {};
struct Bulldog : Dog {};
BOOST_OPENMETHOD_CLASSES(Animal, Cat, Dog, Bulldog);

// next, has_next, commas in the body
declare_method!(auto poke(virtual_ptr<Animal>, std::string prefix) -> std::string);

override_method!{
    auto poke(virtual_ptr<Dog>, std::string prefix) -> std::string {
        std::string a = "bark", b = has_next() ? "!" : ".";
        return prefix + a + b;
    }
};

override_method!{
    auto poke(virtual_ptr<Bulldog> dog, std::string prefix) -> std::string {
        return next(dog, prefix) + (has_next() ? " bite" : "");
    }
};

// same name, another arity; two virtual parameters; leading return type
declare_method!(std::string poke(virtual_ptr<Animal>, virtual_ptr<Animal>));

override_method!{
    std::string poke(virtual_ptr<Animal>, virtual_ptr<Animal>) { return "ignore"; }
};
override_method!{
    std::string poke(virtual_ptr<Dog>, virtual_ptr<Cat>) { return "chase"; }
};

// comma in the return type, virtual_ parameter, inline overrider
declare_method!(auto info(virtual_<const Animal&>) -> std::map<int, int>);

override_method!{
    inline auto info(const Dog&) -> std::map<int, int> { return {{1, 2}}; }
};

// move-only argument
declare_method!(auto adopt(boost::openmethod::unique_virtual_ptr<Animal>) -> bool);

override_method!{
    auto adopt(boost::openmethod::unique_virtual_ptr<Dog> dog) -> bool {
        return dog.get() != nullptr;
    }
};

// interoperation with the preprocessor macros, both ways
BOOST_OPENMETHOD(classic, (virtual_ptr<Animal>), int);
override_method!{ auto classic(virtual_ptr<Dog>) -> int { return 1; } };
BOOST_OPENMETHOD_OVERRIDE(classic, (virtual_ptr<Bulldog> dog), int) {
    return 10 + next(dog);
}
declare_method!(auto modern(virtual_ptr<Animal>) -> int);
BOOST_OPENMETHOD_OVERRIDE(modern, (virtual_ptr<Dog>), int) { return 2; }

// across namespaces: by ADL, and by qualified name when ADL cannot help
namespace shapes {
struct Shape { virtual ~Shape() = default; };
declare_method!(auto sides(virtual_ptr<Shape>) -> int);
}
namespace methods {
declare_method!(auto legs(virtual_ptr<Animal>) -> int);
}
namespace app {
struct Square : shapes::Shape {};
BOOST_OPENMETHOD_CLASSES(shapes::Shape, Square);
override_method!{ auto sides(virtual_ptr<Square>) -> int { return 4; } };
override_method!{ auto methods::legs(virtual_ptr<Dog>) -> int { return 4; } };
}

// another registry
struct other_registry
    : boost::openmethod::registry<
          boost::openmethod::policies::std_rtti,
          boost::openmethod::policies::fast_perfect_hash,
          boost::openmethod::policies::vptr_vector> {};
BOOST_OPENMETHOD_CLASSES(Animal, Dog, other_registry);
declare_method!(auto other(virtual_ptr<Animal, other_registry>) -> int; other_registry);
override_method!{ auto other(virtual_ptr<Dog, other_registry>) -> int { return 7; } };

// overloaded methods: same arity and other types, another hierarchy, two
// virtual parameters
struct Plant { virtual ~Plant() = default; };
struct Rose : Plant {};
BOOST_OPENMETHOD_CLASSES(Plant, Rose);

declare_method!(auto nudge(virtual_ptr<Animal>, int) -> std::string);
declare_method!(auto nudge(virtual_ptr<Animal>, const std::string&) -> std::string);
declare_method!(auto nudge(virtual_ptr<Plant>) -> std::string);
declare_method!(auto nudge(virtual_ptr<Animal>, virtual_ptr<Plant>) -> std::string);

override_method!{ auto nudge(virtual_ptr<Dog>, int i) -> std::string { return "dog " + std::to_string(i); } };
override_method!{ auto nudge(virtual_ptr<Dog>, const std::string& s) -> std::string { return "dog " + s; } };
override_method!{ auto nudge(virtual_ptr<Rose>) -> std::string { return "rose"; } };
override_method!{ auto nudge(virtual_ptr<Dog>, virtual_ptr<Rose>) -> std::string { return "dog and rose"; } };

int main() {
    boost::openmethod::initialize();
    boost::openmethod::initialize<other_registry>();

    Animal animal; Cat cat; Dog dog; Bulldog bulldog; app::Square square;
    CHECK(poke(dog, "a ") == "a bark.");
    CHECK(poke(bulldog, "") == "bark. bite");
    CHECK(poke(dog, cat) == "chase");
    CHECK(poke(bulldog, cat) == "chase");
    CHECK(poke(cat, dog) == "ignore");
    CHECK(info(dog) == std::map<int, int>{{1, 2}});
    CHECK(adopt(boost::openmethod::make_unique_virtual<Bulldog>()));
    CHECK(classic(dog) == 1);
    CHECK(classic(bulldog) == 11);
    CHECK(modern(bulldog) == 2);
    CHECK(sides(square) == 4);
    CHECK(methods::legs(bulldog) == 4);
    CHECK(other(virtual_ptr<Animal, other_registry>(dog)) == 7);
    {
        Rose rose;
        Animal& a = dog;
        Plant& p = rose;
        CHECK(nudge(a, 1) == "dog 1");
        CHECK(nudge(a, std::string("x")) == "dog x");
        CHECK(nudge(p) == "rose");
        CHECK(nudge(a, p) == "dog and rose");
    }
    std::printf("%d failures\n", failures);

    return failures;
}
