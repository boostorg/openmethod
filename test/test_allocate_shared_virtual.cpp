// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

#include <boost/openmethod.hpp>
#include <boost/openmethod/interop/std_shared_ptr.hpp>
#include <boost/openmethod/initialize.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>

#include "test_classes.hpp"

#include <cstddef>
#include <memory>
#include <new>
#include <ostream>
#include <string>
#include <type_traits>
#include <utility>

#define BOOST_TEST_MODULE allocate_shared_virtual
#include <boost/test/unit_test.hpp>
#include <boost/test/tools/output_test_stream.hpp>

using namespace boost::openmethod;

struct counters {
    int allocations = 0;
    int deallocations = 0;
    std::size_t bytes = 0;
};

// A minimal allocator, stateful so that the test can see that the object was
// allocated through it, and not through `operator new`.
template<class T>
struct counting_allocator {
    using value_type = T;

    explicit counting_allocator(counters* count) : count(count) {
    }

    template<class U>
    counting_allocator(const counting_allocator<U>& other) :
        count(other.count) {
    }

    auto allocate(std::size_t n) -> T* {
        ++count->allocations;
        count->bytes += n * sizeof(T);

        return static_cast<T*>(::operator new(n * sizeof(T)));
    }

    void deallocate(T* p, std::size_t) noexcept {
        ++count->deallocations;
        ::operator delete(p);
    }

    template<class U>
    auto operator==(const counting_allocator<U>& other) const -> bool {
        return count == other.count;
    }

    template<class U>
    auto operator!=(const counting_allocator<U>& other) const -> bool {
        return count != other.count;
    }

    counters* count;
};

struct Animal {
    explicit Animal(std::string name) : name(std::move(name)) {
    }

    virtual ~Animal() = default;

    std::string name;
};

struct Dog : Animal {
    using Animal::Animal;
};

struct Cat : Animal {
    using Animal::Animal;
};

// Not a polymorphic class, and no method mentions it, so reflection has
// nothing to start from: it is registered explicitly under both standards.
struct Rock {
    int weight = 0;
};

BOOST_OPENMETHOD_TEST_CLASSES(Animal, Dog, Cat);
BOOST_OPENMETHOD_CLASSES(Rock);

struct map_registry :
    default_registry::with<policies::vptr_map<>>::without<policies::type_hash> {
};

BOOST_OPENMETHOD_CLASSES(Animal, Dog, Cat, map_registry);

namespace mapped {

// A method is what makes the registry build v-tables: without one, every
// `static_vptr` of `map_registry` would stay null.
BOOST_OPENMETHOD(
    poke, (virtual_ptr<Animal, map_registry>, std::ostream&), void);

BOOST_OPENMETHOD_OVERRIDE(
    poke, (virtual_ptr<Dog, map_registry> dog, std::ostream& os), void) {
    os << dog->name << " barks";
}

} // namespace mapped

BOOST_OPENMETHOD(poke, (virtual_ptr<Animal>, std::ostream&), void);

BOOST_OPENMETHOD_OVERRIDE(
    poke, (virtual_ptr<Dog> dog, std::ostream& os), void) {
    os << dog->name << " barks";
}

BOOST_OPENMETHOD_OVERRIDE(
    poke, (virtual_ptr<Cat> cat, std::ostream& os), void) {
    os << cat->name << " hisses";
}

BOOST_AUTO_TEST_CASE(allocator_is_used) {
    initialize();

    counters count;

    {
        auto snoopy = allocate_shared_virtual<Dog>(
            counting_allocator<Dog>(&count), "Snoopy");

        static_assert(
            std::is_same_v<decltype(snoopy), shared_virtual_ptr<Dog>>);

        BOOST_TEST(count.allocations == 1);
        BOOST_TEST(count.bytes >= sizeof(Dog));
        BOOST_TEST(count.deallocations == 0);
        BOOST_TEST(snoopy->name == "Snoopy");
        BOOST_TEST(snoopy.vptr() == default_registry::static_vptr<Dog>);
    }

    BOOST_TEST(count.deallocations == 1);
}

BOOST_AUTO_TEST_CASE(dispatch) {
    initialize();

    counters count;

    {
        boost::test_tools::output_test_stream os;
        shared_virtual_ptr<Animal> animal = allocate_shared_virtual<Dog>(
            counting_allocator<char>(&count), "Snoopy");
        poke(animal, os);
        BOOST_CHECK(os.is_equal("Snoopy barks"));
    }

    {
        boost::test_tools::output_test_stream os;
        shared_virtual_ptr<Animal> animal = allocate_shared_virtual<Cat>(
            counting_allocator<char>(&count), "Felix");
        poke(animal, os);
        BOOST_CHECK(os.is_equal("Felix hisses"));
    }

    BOOST_TEST(count.allocations == 2);
    BOOST_TEST(count.deallocations == 2);
}

BOOST_AUTO_TEST_CASE(const_class) {
    initialize();

    counters count;
    auto felix = allocate_shared_virtual<const Cat>(
        counting_allocator<char>(&count), "Felix");

    static_assert(
        std::is_same_v<decltype(felix), shared_virtual_ptr<const Cat>>);

    BOOST_TEST(count.allocations == 1);
    BOOST_TEST(felix->name == "Felix");
    BOOST_TEST(felix.vptr() == default_registry::static_vptr<Cat>);
}

BOOST_AUTO_TEST_CASE(non_polymorphic_class) {
    initialize();

    counters count;
    auto rock = allocate_shared_virtual<Rock>(counting_allocator<char>(&count));

    static_assert(std::is_same_v<decltype(rock), shared_virtual_ptr<Rock>>);

    BOOST_TEST(count.allocations == 1);
    BOOST_TEST(rock->weight == 0);
    BOOST_TEST(rock.vptr() == default_registry::static_vptr<Rock>);
}

BOOST_AUTO_TEST_CASE(explicit_registry) {
    initialize<map_registry>();

    counters count;
    auto snoopy = allocate_shared_virtual<Dog, map_registry>(
        counting_allocator<char>(&count), "Snoopy");

    static_assert(std::is_same_v<
        decltype(snoopy), shared_virtual_ptr<Dog, map_registry>>);

    BOOST_TEST(count.allocations == 1);
    BOOST_TEST(snoopy.vptr() == map_registry::static_vptr<Dog>);

    boost::test_tools::output_test_stream os;
    mapped::poke(snoopy, os);
    BOOST_CHECK(os.is_equal("Snoopy barks"));
}

BOOST_OPENMETHOD_TEST_REGISTER_CLASSES();
