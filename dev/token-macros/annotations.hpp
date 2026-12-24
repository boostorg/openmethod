// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// PROTOTYPE. Methods and overriders as annotated functions, with C++26
// reflection and the token injection of P4380R1. Compiles only with the clang
// fork that Compiler Explorer calls "barry prototypes".
//
//     [[=open_method]] void poke(virtual_ptr<Animal>);
//     [[=overrides(^^poke)]] void poke_(virtual_ptr<Dog> dog) { next!(dog); }
//
//     consteval { scan(^^the_enclosing_namespace); }
//
// `scan` defines the methods and registers the overriders declared above it.
// It has to be called from the namespace that it scans: P4380R1 has no
// annotation hook for functions, which would make it unnecessary.

#ifndef BOOST_OPENMETHOD_ANNOTATIONS_HPP
#define BOOST_OPENMETHOD_ANNOTATIONS_HPP

#include <boost/openmethod/core.hpp>

#include <meta>

namespace boost::openmethod {

struct open_method_t {};
inline constexpr open_method_t open_method{};

struct overrides {
    std::meta::info method;

    consteval explicit overrides(std::meta::info method) : method(method) {
    }
};

namespace detail {

template<std::meta::info Method>
struct annotated_id;

template<std::meta::info Method>
using annotated_method =
    method<annotated_id<Method>, typename [:type_of(Method):]>;

template<std::meta::info Method, std::meta::info Overrider>
using annotated_override = typename annotated_method<
    Method>::template override<&[:Overrider:]>;

// Explicitly instantiated, once per overrider, to create its registrar.
template<class Registrar>
struct instantiate {
    static Registrar value;
};

template<class Registrar>
Registrar instantiate<Registrar>::value;

consteval auto method_type(std::meta::info method) -> std::meta::info {
    return dealias(
        substitute(^^annotated_method, {std::meta::reflect_constant(method)}));
}

consteval auto has_type(std::meta::info annotation, std::meta::info type)
    -> bool {
    return remove_cv(type_of(annotation)) == type;
}

consteval auto overridden_method(std::meta::info overrider) -> std::meta::info {
    for (auto annotation : annotations_of(overrider)) {
        if (has_type(annotation, ^^overrides)) {
            return extract<overrides>(annotation).method;
        }
    }

    throw "next! must be used directly in a function annotated with `overrides`";
}

consteval auto define_method(std::meta::info function) -> void {
    auto parameters = std::meta::list_builder(^^{ , });
    auto arguments = std::meta::list_builder(^^{ , });
    int i = 0;

    for (auto parameter : parameters_of(function)) {
        auto name = std::meta::id("p", i++);
        parameters += ^^{ \(type_of(parameter)) \(name) };
        arguments += ^^{ static_cast<decltype(\(name))&&>(\(name)) };
    }

    std::meta::token_sequence parameter_list = parameters;
    std::meta::token_sequence argument_list = arguments;

    queue_injection(^^{
        inline auto \(std::meta::id(identifier_of(function)))(
            \(parameter_list)) -> \(return_type_of(function)) {
            return \(method_type(function))::fn(\(argument_list));
        }
    });
}

consteval auto register_overrider(
    std::meta::info method, std::meta::info overrider) -> void {
    auto registrar = dealias(substitute(
        ^^annotated_override,
        {std::meta::reflect_constant(method),
         std::meta::reflect_constant(overrider)}));

    queue_injection(^^::, ^^{
        template struct ::boost::openmethod::detail::instantiate<
            \(registrar)>;
    });
}

} // namespace detail

consteval auto scan(std::meta::info ns) -> void {
    auto context = std::meta::access_context::unchecked();

    for (auto member : members_of(ns, context)) {
        if (!is_function(member)) {
            continue;
        }

        for (auto annotation : annotations_of(member)) {
            if (detail::has_type(annotation, ^^open_method_t)) {
                detail::define_method(member);
            } else if (detail::has_type(annotation, ^^overrides)) {
                detail::register_overrider(
                    extract<overrides>(annotation).method, member);
            }
        }
    }
}

__macro next(std::meta::token_sequence arguments) {
    auto overrider = std::meta::macro_expansion_context();
    auto method = detail::method_type(detail::overridden_method(overrider));

    return ^^{ \(method)::template next<&\(overrider)>(\(arguments)) };
}

} // namespace boost::openmethod

#endif
