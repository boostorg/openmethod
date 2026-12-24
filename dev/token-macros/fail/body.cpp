#include "token_macros.hpp"
struct Animal { virtual ~Animal() = default; };
struct Dog : Animal {};
struct R : boost::openmethod::default_registry::with<> {};
using boost::openmethod::declare_method;
using boost::openmethod::override_method;
using boost::openmethod::virtual_ptr;
declare_method!(auto poke(virtual_ptr<Animal>) -> void);
override_method!{
    auto poke(virtual_ptr<Dog> dog) -> void {
        dog->bark();
    }
};
int main() {}
