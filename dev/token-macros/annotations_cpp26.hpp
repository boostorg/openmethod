// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// PROTOTYPE. Methods and overriders as ordinary functions, in standard C++26:
// reflection and annotations, no token injection.
//
//     inline void poke(virtual_ptr<Animal> animal) {
//         return method_of<^^poke>::fn(animal);
//     }
//
//     [[=overrides(^^poke)]]
//     void poke_(virtual_ptr<Dog> dog) { next<^^dog>(dog); }
//
//     static register_overriders<^^the_enclosing_namespace> registrar;
//
// `register_overriders` registers the overriders declared above it.

#ifndef BOOST_OPENMETHOD_ANNOTATIONS_CPP26_HPP
#define BOOST_OPENMETHOD_ANNOTATIONS_CPP26_HPP

#include <boost/openmethod/core.hpp>

#include <meta>
#include <utility>
#include <vector>

namespace boost::openmethod {

namespace detail {

template<std::meta::info Function>
struct function_id;

} // namespace detail

template<std::meta::info Function>
using method_of =
    method<detail::function_id<Function>, typename [: type_of(Function) :]>;

struct overrides {
    std::meta::info method;

    consteval explicit overrides(std::meta::info method) : method(method) {
    }
};

namespace detail {

template<std::meta::info Method, std::meta::info Overrider>
using annotated_override =
    typename method_of<Method>::template override<&[: Overrider :]>;

consteval auto overridden_method(std::meta::info overrider) -> std::meta::info {
    auto found = annotations_of_with_type(overrider, ^^overrides);

    if (found.empty()) {
        throw std::meta::exception(
            "next: not in a function annotated with `overrides`", overrider);
    }

    return extract<overrides>(found[0]).method;
}

consteval auto annotated_overrides(std::meta::info ns) -> std::meta::info {
    std::vector<std::meta::info> registrars;

    for (auto member :
         members_of(ns, std::meta::access_context::unchecked())) {
        if (!is_function(member)) {
            continue;
        }

        for (auto annotation : annotations_of_with_type(member, ^^overrides)) {
            registrars.push_back(substitute(
                ^^annotated_override,
                {std::meta::reflect_constant(
                     extract<overrides>(annotation).method),
                 std::meta::reflect_constant(member)}));
        }
    }

    return substitute(^^tuple, registrars);
}

} // namespace detail

// Like every registrar, an object of this class must be static.
template<std::meta::info Namespace>
struct register_overriders {
    typename [: detail::annotated_overrides(Namespace) :] registrars;
};

// `Parameter` is any parameter of the calling overrider; the function it
// belongs to is the overrider.
template<std::meta::info Parameter, typename... Args>
auto next(Args&&... args) -> decltype(auto) {
    constexpr auto overrider = parent_of(Parameter);

    return method_of<detail::overridden_method(overrider)>::template next<
        &[: overrider :]>(std::forward<Args>(args)...);
}

} // namespace boost::openmethod

#endif
