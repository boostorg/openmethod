// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Methods whose virtual parameters belong to different registries, each with
// its own rtti policy. `zoo_registry` and `garage_registry` identify classes
// by a number stored in the object, and give the same numbers to unrelated
// classes: a registry that looked up another's type_ids in its own tables
// would find the wrong class. `space_registry` uses standard RTTI.

#include <boost/openmethod.hpp>
#include <boost/openmethod/policies/throw_error_handler.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>
#include <boost/openmethod/initialize.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <typeinfo>

#define BOOST_TEST_MODULE mixed_registries
#include <boost/test/unit_test.hpp>

using namespace boost::openmethod;

namespace {

auto next_non_polymorphic_id() -> std::size_t {
    static std::size_t counter = 0;

    return (std::size_t(1) << (sizeof(std::size_t) * 8 - 1)) | ++counter;
}

template<typename T>
auto non_polymorphic_static_type() -> std::size_t {
    static std::size_t value = next_non_polymorphic_id();

    return value;
}

// Classes derived from `Root` carry their type number in `type`.
template<class Root>
struct number_rtti : policies::rtti {
    template<class Registry>
    struct fn : defaults {
        template<class T>
        static constexpr bool is_polymorphic = std::is_base_of_v<Root, T>;

        template<typename T>
        static auto static_type() -> type_id {
            if constexpr (is_polymorphic<T>) {
                return type_id(T::static_type);
            } else {
                return type_id(non_polymorphic_static_type<T>());
            }
        }

        template<typename T>
        static auto dynamic_type(const T& obj) -> type_id {
            if constexpr (is_polymorphic<T>) {
                return type_id(obj.type);
            } else {
                return type_id(non_polymorphic_static_type<T>());
            }
        }

        template<class Stream>
        static void type_name(type_id type, Stream& stream) {
            auto index = reinterpret_cast<std::size_t>(type);
            stream << (index >= 1 && index <= 3 ? Root::names[index - 1] : "?");
        }

        static auto type_index(type_id type) -> type_id {
            return type;
        }
    };
};

struct Animal {
    static constexpr std::size_t static_type = 1;
    static constexpr const char* names[] = {"Animal", "Dog", "Cat"};
    std::size_t type;

    explicit Animal(std::size_t type = static_type) : type(type) {
    }
};

struct Dog : Animal {
    static constexpr std::size_t static_type = 2;

    Dog() : Animal(static_type) {
    }
};

struct Cat : Animal {
    static constexpr std::size_t static_type = 3;

    Cat() : Animal(static_type) {
    }
};

// Same type numbers as the animals.
struct Vehicle {
    static constexpr std::size_t static_type = 1;
    static constexpr const char* names[] = {"Vehicle", "Car", "Truck"};
    std::size_t type;

    explicit Vehicle(std::size_t type = static_type) : type(type) {
    }
};

struct Car : Vehicle {
    static constexpr std::size_t static_type = 2;

    Car() : Vehicle(static_type) {
    }
};

struct Truck : Vehicle {
    static constexpr std::size_t static_type = 3;

    Truck() : Vehicle(static_type) {
    }
};

struct Planet {
    virtual ~Planet() = default;
};

struct Earth : Planet {};
struct Mars : Planet {};

// Writes to `capture` when set, else to `std::cerr`.
struct tee_stream {
    std::ostringstream* capture = nullptr;
};

template<typename T>
auto operator<<(tee_stream& os, const T& value) -> tee_stream& {
    if (os.capture) {
        *os.capture << value;
    } else {
        std::cerr << value;
    }

    return os;
}

inline auto operator<<(tee_stream& os, void (*value)()) -> tee_stream& {
    return os << reinterpret_cast<const void*>(value);
}

struct tee_output : policies::output {
    template<class Registry>
    struct fn {
        struct state {
            tee_stream os;
        };

        static auto& stream() {
            return Registry::template state<tee_output>().os;
        }
    };
};

// Runs `initialize<Registry>` with the trace on, and returns the trace.
template<class Registry>
auto traced_initialize() -> std::string {
    std::ostringstream os;
    auto& stream = Registry::output::stream();
    stream.capture = &os;

    try {
        initialize<Registry>(trace(true));
    } catch (...) {
        stream.capture = nullptr;

        throw;
    }

    stream.capture = nullptr;

    return os.str();
}

auto contains(const std::string& text, const char* what) -> bool {
    return text.find(what) != std::string::npos;
}

struct zoo_registry :
    default_registry::with<number_rtti<Animal>>::without<policies::type_hash> {
};

// Checked, because it holds methods with parameters in `zoo_registry`.
struct garage_registry :
    default_registry::with<number_rtti<Vehicle>>::without<policies::type_hash>::
        with<
            policies::runtime_checks, policies::throw_error_handler,
            tee_output> {};

struct space_registry :
    default_registry::with<policies::throw_error_handler> {};

// Holds methods only; every parameter is foreign. `vptr_map` sets it apart from
// `space_registry` when `default_registry` has `runtime_checks`: two registries
// with the same policies are the same registry.
struct arbiter_registry :
    default_registry::with<
        policies::vptr_map<>, policies::runtime_checks,
        policies::throw_error_handler,
        tee_output>::without<policies::type_hash> {};

static_assert(!detail::same_registry<arbiter_registry, space_registry>::value);

BOOST_OPENMETHOD_CLASSES(Animal, Dog, Cat, zoo_registry);
BOOST_OPENMETHOD_CLASSES(Vehicle, Car, Truck, garage_registry);
BOOST_OPENMETHOD_CLASSES(Planet, Earth, Mars, space_registry);

// -----------------------------------------------------------------------------
// A method of the registry of its parameter, sharing the v-tables with the
// foreign parameters below.

BOOST_OPENMETHOD(kind, (virtual_<const Animal&>), std::string, zoo_registry);

BOOST_OPENMETHOD_OVERRIDE(kind, (const Animal&), std::string) {
    return "animal";
}

BOOST_OPENMETHOD_OVERRIDE(kind, (const Dog&), std::string) {
    return "dog";
}

BOOST_OPENMETHOD_OVERRIDE(kind, (const Cat&), std::string) {
    return "cat";
}

// -----------------------------------------------------------------------------
// Foreign first parameter: its entry, a pointer into the method's dispatch
// table, is written in the v-tables of `zoo_registry`.

BOOST_OPENMETHOD(
    run_over, (virtual_<const Animal&, zoo_registry>, virtual_<const Vehicle&>),
    std::string, garage_registry);

BOOST_OPENMETHOD_OVERRIDE(
    run_over, (const Animal&, const Vehicle&), std::string) {
    return "animal, vehicle";
}

BOOST_OPENMETHOD_OVERRIDE(run_over, (const Dog&, const Car&), std::string) {
    return "dog, car";
}

BOOST_OPENMETHOD_OVERRIDE(run_over, (const Cat&, const Truck&), std::string) {
    return "cat, truck";
}

// Two equally good overriders for (Dog, Truck).
BOOST_OPENMETHOD_OVERRIDE(
    run_over, (const Dog& dog, const Vehicle& vehicle), std::string) {
    return "dog, vehicle -> " + next(dog, vehicle);
}

BOOST_OPENMETHOD_OVERRIDE(
    run_over, (const Animal&, const Truck&), std::string) {
    return "animal, truck";
}

// -----------------------------------------------------------------------------
// Foreign second parameter.

BOOST_OPENMETHOD(
    carry, (virtual_<const Vehicle&>, virtual_<const Animal&, zoo_registry>),
    std::string, garage_registry);

BOOST_OPENMETHOD_OVERRIDE(carry, (const Car&, const Dog&), std::string) {
    return "car, dog";
}

BOOST_OPENMETHOD_OVERRIDE(carry, (const Truck&, const Animal&), std::string) {
    return "truck, animal";
}

// -----------------------------------------------------------------------------
// A uni-method on a foreign parameter, in a registry that has no classes.

BOOST_OPENMETHOD(
    horn, (virtual_<const Vehicle&, garage_registry>), std::string,
    arbiter_registry);

BOOST_OPENMETHOD_OVERRIDE(horn, (const Car&), std::string) {
    return "beep";
}

BOOST_OPENMETHOD_OVERRIDE(horn, (const Truck&), std::string) {
    return "honk";
}

// -----------------------------------------------------------------------------
// Three registries, three rtti policies, and the `virtual_ptr` shapes.

BOOST_OPENMETHOD(
    land,
    (virtual_ptr<const Animal, zoo_registry>,
        const virtual_ptr<const Vehicle, garage_registry>&,
        virtual_<const Planet&, space_registry>),
    std::string, arbiter_registry);

BOOST_OPENMETHOD_OVERRIDE(
    land,
    (virtual_ptr<const Animal, zoo_registry>,
        const virtual_ptr<const Vehicle, garage_registry>&, const Planet&),
    std::string) {
    return "animal, vehicle, planet";
}

BOOST_OPENMETHOD_OVERRIDE(
    land,
    (virtual_ptr<const Dog, zoo_registry>,
        const virtual_ptr<const Car, garage_registry>&, const Earth&),
    std::string) {
    return "dog, car, earth";
}

BOOST_OPENMETHOD_OVERRIDE(
    land,
    (virtual_ptr<const Cat, zoo_registry>,
        const virtual_ptr<const Truck, garage_registry>&, const Mars&),
    std::string) {
    return "cat, truck, mars";
}

// Never called with success: for the content of the error.
BOOST_OPENMETHOD(
    visit,
    (virtual_<const Planet&, space_registry>, int,
        virtual_ptr<const Animal, zoo_registry>),
    void, arbiter_registry);

BOOST_OPENMETHOD_OVERRIDE(
    visit, (const Mars&, int, virtual_ptr<const Cat, zoo_registry>), void) {
}

template<class Error, class Fn>
auto throws(Fn fn) -> bool {
    try {
        fn();
    } catch (const Error&) {
        return true;
    }

    return false;
}

// A registry whose classes change after it is initialized. `arbiter_registry`
// has a method that dispatches in it.
struct Shape {
    virtual ~Shape() {
    }
};

struct Named {
    virtual ~Named() {
    }
};

struct Circle : Shape, Named {};

struct shape_registry :
    default_registry::with<policies::vptr_map<>>::without<policies::type_hash> {
};

static_assert(!detail::same_registry<shape_registry, arbiter_registry>::value);

BOOST_OPENMETHOD_CLASSES(Shape, Circle, shape_registry);

BOOST_OPENMETHOD(
    paint, (virtual_<const Shape&, shape_registry>), std::string,
    arbiter_registry);

BOOST_OPENMETHOD_OVERRIDE(paint, (const Shape&), std::string) {
    return "shape";
}

BOOST_OPENMETHOD_OVERRIDE(paint, (const Circle&), std::string) {
    return "circle";
}

// -----------------------------------------------------------------------------
// Registries for the errors that a method's registry reports through the
// registry of its parameter. They cannot be initialized, so they are apart
// from the others; `unique` makes each a registry of its own.

struct unique_category {
    using category = unique_category;
};

template<int>
struct unique : unique_category {
    template<class Registry>
    struct fn {};
};

struct Fruit {
    virtual ~Fruit() {
    }
};

struct Apple : Fruit {};

struct fruit_registry :
    default_registry::with<unique<1>, policies::throw_error_handler> {};

struct peeler_registry :
    default_registry::with<unique<2>, policies::throw_error_handler> {};

// `Apple` is not registered.
BOOST_OPENMETHOD_CLASSES(Fruit, fruit_registry);

BOOST_OPENMETHOD(
    peel, (virtual_<const Fruit&, fruit_registry>), void, peeler_registry);

BOOST_OPENMETHOD_OVERRIDE(peel, (const Apple&), void) {
}

struct Tool {
    virtual ~Tool() {
    }
};

struct Hammer : Tool {};

struct tool_registry :
    default_registry::with<unique<3>, policies::throw_error_handler> {};

struct workshop_registry :
    default_registry::with<unique<4>, policies::throw_error_handler> {};

// `Hammer` is registered without its base.
BOOST_OPENMETHOD_CLASSES(Tool, tool_registry);
BOOST_OPENMETHOD_CLASSES(Hammer, tool_registry);

BOOST_OPENMETHOD(
    use, (virtual_<const Tool&, tool_registry>), void, workshop_registry);

BOOST_OPENMETHOD_OVERRIDE(use, (const Hammer&), void) {
}

struct orchard_registry :
    default_registry::with<
        unique<5>, policies::throw_error_handler, tee_output> {};

struct picker_registry : default_registry::with<unique<6>> {};

// `Fruit`, the class of the parameter, is not registered.
BOOST_OPENMETHOD_CLASSES(Apple, orchard_registry);

BOOST_OPENMETHOD(
    pick, (virtual_<const Fruit&, orchard_registry>), void, picker_registry);

BOOST_OPENMETHOD_OVERRIDE(pick, (const Apple&), void) {
}

// -----------------------------------------------------------------------------
// Each pair of bases has a common derived class, so the three methods use
// three slots, and the class that has the first and the last has a hole.

struct Red {
    virtual ~Red() {
    }
};

struct Green {
    virtual ~Green() {
    }
};

struct Blue {
    virtual ~Blue() {
    }
};

struct Yellow : Red, Green {};
struct Cyan : Green, Blue {};
struct Magenta : Red, Blue {};

struct color_registry : default_registry::with<unique<7>, tee_output> {};

BOOST_OPENMETHOD_CLASSES(
    Red, Green, Blue, Yellow, Cyan, Magenta, color_registry);

BOOST_OPENMETHOD(red, (virtual_<const Red&>), void, color_registry);
BOOST_OPENMETHOD(green, (virtual_<const Green&>), void, color_registry);
BOOST_OPENMETHOD(blue, (virtual_<const Blue&>), void, color_registry);

BOOST_OPENMETHOD_OVERRIDE(red, (const Red&), void) {
}

BOOST_OPENMETHOD_OVERRIDE(green, (const Green&), void) {
}

BOOST_OPENMETHOD_OVERRIDE(blue, (const Blue&), void) {
}

void initialize_all() {
    initialize<shape_registry>(trace::from_env());
    initialize<zoo_registry>(trace::from_env());
    initialize<space_registry>(trace::from_env());
    initialize<garage_registry>(trace::from_env());
    initialize<arbiter_registry>(trace::from_env());
}

} // namespace

BOOST_AUTO_TEST_CASE(parameter_registry_first) {
    // `garage_registry` holds methods with a parameter in `zoo_registry`,
    // which has not been initialized yet.
    BOOST_TEST(throws<parameter_registry_not_initialized>([] {
        initialize<garage_registry>();
    }));

    initialize_all();
}

BOOST_AUTO_TEST_CASE(dispatch) {
    initialize_all();

    Animal animal;
    Dog dog;
    Cat cat;
    Vehicle vehicle;
    Car car;
    Truck truck;
    Earth earth;
    Mars mars;

    BOOST_TEST(kind(animal) == "animal");
    BOOST_TEST(kind(dog) == "dog");
    BOOST_TEST(kind(cat) == "cat");

    BOOST_TEST(run_over(animal, vehicle) == "animal, vehicle");
    BOOST_TEST(run_over(dog, car) == "dog, car");
    BOOST_TEST(run_over(cat, truck) == "cat, truck");
    BOOST_TEST(run_over(cat, car) == "animal, vehicle");
    BOOST_TEST(run_over(dog, vehicle) == "dog, vehicle -> animal, vehicle");
    BOOST_TEST(run_over(animal, truck) == "animal, truck");
    BOOST_TEST(throws<ambiguous_call>([&] { run_over(dog, truck); }));

    BOOST_TEST(carry(car, dog) == "car, dog");
    BOOST_TEST(carry(truck, cat) == "truck, animal");
    BOOST_TEST(throws<no_overrider>([&] { carry(car, cat); }));
    BOOST_TEST(throws<no_overrider>([&] { carry(vehicle, dog); }));

    BOOST_TEST(horn(car) == "beep");
    BOOST_TEST(horn(truck) == "honk");
    BOOST_TEST(throws<no_overrider>([&] { horn(vehicle); }));

    BOOST_TEST(
        land(
            virtual_ptr<const Animal, zoo_registry>(dog),
            virtual_ptr<const Vehicle, garage_registry>(car),
            earth) == "dog, car, earth");
    BOOST_TEST(
        land(
            virtual_ptr<const Animal, zoo_registry>(cat),
            virtual_ptr<const Vehicle, garage_registry>(truck),
            mars) == "cat, truck, mars");
    BOOST_TEST(
        land(
            virtual_ptr<const Animal, zoo_registry>(dog),
            virtual_ptr<const Vehicle, garage_registry>(car),
            mars) == "animal, vehicle, planet");
}

// Each argument is identified by the rtti policy of the registry its parameter
// dispatches in.
BOOST_AUTO_TEST_CASE(bad_call_type_ids) {
    initialize_all();

    Dog dog;
    Truck truck;
    Earth earth;

    try {
        run_over(dog, truck);
        BOOST_FAIL("should have thrown");
    } catch (const ambiguous_call& error) {
        BOOST_TEST(error.arity == 2u);
        BOOST_TEST((error.types[0] == type_id(Dog::static_type)));
        BOOST_TEST((error.types[1] == type_id(Truck::static_type)));
    }

    try {
        visit(earth, 42, virtual_ptr<const Animal, zoo_registry>(dog));
        BOOST_FAIL("should have thrown");
    } catch (const no_overrider& error) {
        // The virtual arguments only.
        BOOST_TEST(error.arity == 2u);
        BOOST_TEST((error.types[0] == type_id(&typeid(Earth))));
        BOOST_TEST((error.types[1] == type_id(Dog::static_type)));
    }
}

BOOST_AUTO_TEST_CASE(parameter_registry_initialized_again) {
    initialize_all();

    Dog dog;
    Car car;

    BOOST_TEST(run_over(dog, car) == "dog, car");

    // Clears the entries of `garage_registry`'s methods in the v-tables of
    // `zoo_registry`.
    initialize<zoo_registry>();
    BOOST_TEST(kind(dog) == "dog");
    BOOST_TEST(throws<parameter_registry_not_initialized>([&] {
        run_over(dog, car);
    }));
    BOOST_TEST(
        throws<parameter_registry_not_initialized>([&] { carry(car, dog); }));

    // Methods on parameters of other registries are not affected.
    BOOST_TEST(horn(car) == "beep");

    initialize<garage_registry>();
    BOOST_TEST(run_over(dog, car) == "dog, car");
    BOOST_TEST(carry(car, dog) == "car, dog");
}

// A program whose modules share a registry may hold several copies of a
// method, one per module, each registering a record of its foreign parameters.
// Fake a second copy of `carry`: its parameter must share the slot of the
// first, rather than take one of its own.
BOOST_AUTO_TEST_CASE(parameter_registry_classes_changed) {
    initialize_all();

    Circle circle;
    BOOST_TEST(paint(circle) == "circle");

    {
        // As a module loaded now would: `Circle` again, with another base.
        // The lattice of `shape_registry` is no longer the one its v-tables
        // were built from.
        use_classes<Named, Circle, shape_registry> late{};

        BOOST_TEST(throws<parameter_registry_not_initialized>([] {
            initialize<arbiter_registry>(trace::from_env());
        }));

        initialize<shape_registry>(trace::from_env());
        initialize<arbiter_registry>(trace::from_env());
        BOOST_TEST(paint(circle) == "circle");
    }

    // As after unloading the module: a record `shape_registry` read is gone.
    BOOST_TEST(throws<parameter_registry_not_initialized>([] {
        initialize<arbiter_registry>(trace::from_env());
    }));

    initialize<shape_registry>(trace::from_env());
    initialize<arbiter_registry>(trace::from_env());
    BOOST_TEST(paint(circle) == "circle");
}

BOOST_AUTO_TEST_CASE(copies_share_the_slot) {
    using carry_method = BOOST_OPENMETHOD_TYPE(
        carry,
        (virtual_<const Vehicle&>, virtual_<const Animal&, zoo_registry>),
        std::string, garage_registry);
    auto& real = carry_method::fn;
    BOOST_TEST_REQUIRE(real.foreign_end - real.foreign_begin == 1);
    auto& real_param = *real.foreign_begin;

    std::size_t slots_strides[3] = {};
    detail::method_info copy{};
    copy.vp_begin = real.vp_begin;
    copy.vp_end = real.vp_end;
    copy.not_implemented = real.not_implemented;
    copy.ambiguous = real.ambiguous;
    copy.method_type_id = real.method_type_id;
    copy.return_type_id = real.return_type_id;
    copy.slots_strides_ptr = slots_strides;

    detail::foreign_parameter_info param{};
    param.param = real_param.param;
    param.host_classes = real_param.host_classes;
    param.host_generation = real_param.host_generation;
    param.vp_type = real_param.vp_type;
    param.type_index_equal = real_param.type_index_equal;
    param.type_index_hash = real_param.type_index_hash;
    param.type_name = real_param.type_name;
    param.method_name = real_param.method_name;
    param.missing_class = real_param.missing_class;
    param.missing_base = real_param.missing_base;
    param.method_state = real_param.method_state;
    param.same_method = real_param.same_method;
    param.method_type = real_param.method_type;
    copy.foreign_begin = &param;
    copy.foreign_end = &param + 1;

    garage_registry::state().methods.push_back(copy);
    zoo_registry::state().foreign_parameters.push_back(param);

    initialize_all();

    BOOST_TEST(param.slot == real_param.slot);
    BOOST_TEST(param.generation == real_param.generation);
    BOOST_TEST(param.class_record_count == real_param.class_record_count);
    BOOST_TEST(
        std::equal(slots_strides, slots_strides + 3, real.slots_strides_ptr));

    Car car;
    Dog dog;
    BOOST_TEST(carry(car, dog) == "car, dog");

    zoo_registry::state().foreign_parameters.remove(param);
    garage_registry::state().methods.remove(copy);
    initialize_all();
}

// The classes of a foreign parameter are named by the parameter's registry,
// and the method by its own.
BOOST_AUTO_TEST_CASE(trace_names_foreign_classes) {
    initialize<shape_registry>();
    initialize<zoo_registry>();
    initialize<space_registry>();

    // `zoo_registry` names its classes; `garage_registry` cannot: both number
    // their classes from 1.
    auto garage = traced_initialize<garage_registry>();
    BOOST_TEST(contains(garage, "Foreign parameters:"));
    BOOST_TEST(contains(garage, "horn"));
    BOOST_TEST(contains(garage, "class Animal"));
    BOOST_TEST(contains(garage, "dispatches in another registry"));
    BOOST_TEST(contains(garage, "Entries in the v-tables of other registries"));

    auto arbiter = traced_initialize<arbiter_registry>();
    BOOST_TEST(contains(arbiter, "class Vehicle"));
    BOOST_TEST(contains(arbiter, "class Animal"));
    BOOST_TEST(contains(arbiter, "dispatches in another registry"));
    BOOST_TEST(
        contains(arbiter, "Entries in the v-tables of other registries"));

    Car car;
    BOOST_TEST(horn(car) == "beep");
}

// An overrider for a class that the parameter's registry does not know: the
// error comes from the handler of the parameter's registry, with its type id.
BOOST_AUTO_TEST_CASE(foreign_overrider_class_not_registered) {
    initialize<fruit_registry>();

    try {
        initialize<peeler_registry>();
        BOOST_TEST_FAIL("missing_class expected");
    } catch (const missing_class& error) {
        BOOST_TEST(
            (fruit_registry::rtti::type_index(error.type) ==
                fruit_registry::rtti::type_index(
                    fruit_registry::rtti::static_type<Apple>())));
    }
}

BOOST_AUTO_TEST_CASE(foreign_overrider_class_without_its_base) {
    initialize<tool_registry>();

    try {
        initialize<workshop_registry>();
        BOOST_TEST_FAIL("missing_base expected");
    } catch (const missing_base& error) {
        BOOST_TEST(
            (tool_registry::rtti::type_index(error.base) ==
                tool_registry::rtti::type_index(
                    tool_registry::rtti::static_type<Tool>())));
        BOOST_TEST(
            (tool_registry::rtti::type_index(error.derived) ==
                tool_registry::rtti::type_index(
                    tool_registry::rtti::static_type<Hammer>())));
    }
}

// What an rtti policy may write through the type-erased stream.
BOOST_AUTO_TEST_CASE(erased_ostream_values) {
    std::string text;
    detail::erased_ostream os{
        [](void* context, std::string_view chunk) {
            static_cast<std::string*>(context)->append(chunk);
        },
        &text
    };

    os << "id " << std::size_t(42) << " at "
       << reinterpret_cast<const void*>(std::uintptr_t(0x2a));

    BOOST_TEST(text == "id 42 at 2a");
}

// The parameter's registry does not know the parameter's class: it finds out
// when it is initialized, before the method's registry is.
BOOST_AUTO_TEST_CASE(foreign_parameter_class_not_registered) {
    try {
        traced_initialize<orchard_registry>();
        BOOST_TEST_FAIL("missing_class expected");
    } catch (const missing_class& error) {
        BOOST_TEST(
            (orchard_registry::rtti::type_index(error.type) ==
                orchard_registry::rtti::type_index(
                    orchard_registry::rtti::static_type<Fruit>())));
    }
}

BOOST_AUTO_TEST_CASE(trace_shows_holes) {
    BOOST_TEST(contains(traced_initialize<color_registry>(), "empty\n"));
}
