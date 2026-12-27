// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// EXPERIMENTAL: this may change, or go away, in any release.
//
// Methods and overriders as annotated functions. It needs C++26 reflection;
// without it, this header declares nothing. In namespace `app`:
//
//     [[=open_method]] void poke(virtual_ptr<Animal> animal) {
//         return method_of<^^animal>::fn(animal);
//     }
//
//     [[=overrides(^^app, "poke")]]
//     void poke_(virtual_ptr<Dog> dog) { next<^^dog>(dog); }
//
//     BOOST_OPENMETHOD_REGISTER(register_overriders<^^app>);
//
// `overrides` takes the namespace and the name of the method, because an
// overloaded function cannot be reflected by name. The parameters of the
// overrider select the overload. `register_overriders` registers the overriders
// declared above it.

#ifndef BOOST_OPENMETHOD_EXPERIMENTAL_ANNOTATIONS_HPP
#define BOOST_OPENMETHOD_EXPERIMENTAL_ANNOTATIONS_HPP

#include <boost/openmethod/core.hpp>

#if BOOST_OPENMETHOD_HAS_REFLECTION

#include <meta>
#include <string_view>
#include <utility>
#include <vector>

namespace boost::openmethod::experimental {

struct open_method_t {};
inline constexpr open_method_t open_method{};

struct overrides {
    std::meta::info scope;
    const char* name;

    consteval overrides(std::meta::info scope, std::string_view name) :
        scope(scope), name(std::define_static_string(name)) {
    }
};

namespace detail {

template<std::meta::info Function>
struct function_id;

template<std::meta::info Function>
using function_method =
    method<function_id<Function>, typename [: type_of(Function) :]>;

consteval auto has_annotation(std::meta::info function, std::meta::info type)
    -> bool {
    return !annotations_of_with_type(function, type).empty();
}

// Overload resolution on the overrider's parameter types finds the method: a
// guide has one call operator per method of that name, with the parameters of
// the method, that returns a `located` for it.
template<std::meta::info Method>
struct located {};

template<std::meta::info Method, typename... Parameters>
struct candidate {
    auto operator()(Parameters...) const -> located<Method>;
};

template<class... Candidates>
struct guide : Candidates... {
    using Candidates::operator()...;
};

consteval auto parameter_types(std::meta::info function)
    -> std::vector<std::meta::info> {
    std::vector<std::meta::info> types;

    for (auto parameter : parameters_of(function)) {
        types.push_back(type_of(parameter));
    }

    return types;
}

consteval auto locate_method(std::meta::info overrider) -> std::meta::info {
    auto found = annotations_of_with_type(overrider, ^^overrides);

    if (found.empty()) {
        throw std::meta::exception(
            "next: not in a function annotated with `overrides`", overrider);
    }

    auto target = extract<overrides>(found[0]);
    auto arguments = parameter_types(overrider);
    std::vector<std::meta::info> candidates;
    bool viable = false;

    for (auto member :
         members_of(target.scope, std::meta::access_context::unchecked())) {
        if (!is_function(member) || !has_identifier(member) ||
            identifier_of(member) != target.name ||
            !has_annotation(member, ^^open_method_t)) {
            continue;
        }

        std::vector<std::meta::info> args{std::meta::reflect_constant(member)};
        args.append_range(parameter_types(member));
        candidates.push_back(substitute(^^candidate, args));
        viable = viable || is_invocable_type(candidates.back(), arguments);
    }

    if (candidates.empty()) {
        throw std::meta::exception(
            "overrides: no method has this name", overrider);
    }

    if (!viable) {
        throw std::meta::exception(
            "overrides: no method accepts the same arguments as the overrider",
            overrider);
    }

    auto guide_type = substitute(^^guide, candidates);

    if (!is_invocable_type(guide_type, arguments)) {
        throw std::meta::exception(
            "overrides: several methods accept the arguments of the overrider "
            "equally well",
            overrider);
    }

    return extract<std::meta::info>(
        template_arguments_of(invoke_result(guide_type, arguments))[0]);
}

// The answer is computed once per overrider, where it is first needed: in its
// body, if it calls `next`. `annotated_overrides` asks again, and refuses an
// answer that has changed.
template<std::meta::info Overrider>
inline constexpr std::meta::info overridden_method = locate_method(Overrider);

template<std::meta::info Overrider>
using annotated_override = typename function_method<
    overridden_method<Overrider>>::template override<&[: Overrider :]>;

consteval auto annotated_overrides(std::meta::info scope) -> std::meta::info {
    std::vector<std::meta::info> registrars;

    for (auto member :
         members_of(scope, std::meta::access_context::unchecked())) {
        if (!is_function(member) || !has_annotation(member, ^^overrides)) {
            continue;
        }

        auto argument = std::meta::reflect_constant(member);

        if (extract<std::meta::info>(
                substitute(^^overridden_method, {argument})) !=
            locate_method(member)) {
            throw std::meta::exception(
                "overrides: a method declared after the overrider matches it "
                "better than the one its call to `next` uses",
                member);
        }

        registrars.push_back(substitute(^^annotated_override, {argument}));
    }

    return substitute(^^openmethod::detail::tuple, registrars);
}

} // namespace detail

// `Parameter` is any parameter of the calling function: the function it belongs
// to is the method. The name of the function would not do, if it is overloaded.
template<std::meta::info Parameter>
using method_of = detail::function_method<parent_of(Parameter)>;

// Like every registrar, an object of this class must be static.
template<std::meta::info Namespace>
struct register_overriders {
    typename [: detail::annotated_overrides(Namespace) :] registrars;
};

// `Parameter` is any parameter of the calling overrider.
template<std::meta::info Parameter, typename... Args>
auto next(Args&&... args) -> decltype(auto) {
    constexpr auto overrider = parent_of(Parameter);

    return detail::function_method<detail::overridden_method<overrider>>::
        template next<&[: overrider :]>(std::forward<Args>(args)...);
}

} // namespace boost::openmethod::experimental

#endif

#endif
