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
//         return method_of<>::fn(animal);
//     }
//
//     [[=overrides("poke")]]
//     void poke_(virtual_ptr<Dog> dog) { next(dog); }
//
//     BOOST_OPENMETHOD_REGISTER(register_overriders<^^app>);
//
// `method_of<>` is the method declared by the function that contains it, and
// `next` calls the next overrider after the function that contains it. A lambda
// is a function too. To use them in one, get the function outside of it:
//
//     constexpr auto self = std::meta::access_context::current().scope();
//
// then pass it: `method_of<self>`, `next<self>(dog)`.
//
// The registry of a method is deduced from its parameters, as usual. To choose
// it, as a method must if its parameters use several registries, pass it to the
// annotation: `[[=open_method(^^my_registry)]]`.
//
// `BOOST_OPENMETHOD_REGISTER_CLASSES` finds these methods.
//
// `overrides` takes the name of the method, because an overloaded function
// cannot be reflected. The method is looked up like the function in a call
// `poke(dog)`, made where the overrider is declared: in the namespaces that
// enclose the overrider, innermost first, and in those associated with the
// types of its parameters (ADL). `overrides(^^ns, "poke")` looks in namespace
// `ns` only. The parameters of the overrider then select the overload.
//
// The lookup sees methods only: other functions, and using-declarations and
// using-directives, are ignored. So is namespace `std`, in ADL.
//
// `register_overriders` registers the overriders declared above it.

#ifndef BOOST_OPENMETHOD_EXPERIMENTAL_ANNOTATIONS_HPP
#define BOOST_OPENMETHOD_EXPERIMENTAL_ANNOTATIONS_HPP

#include <boost/openmethod/core.hpp>

#if BOOST_OPENMETHOD_HAS_REFLECTION

#include <meta>
#include <string_view>
#include <utility>
#include <vector>

namespace boost::openmethod {

// The scan of `register_classes` looks for these two annotations.
struct detail::method_registry_annotation {
    std::meta::info registry;
};

struct detail::method_annotation {
    consteval auto operator()(std::meta::info registry) const
        -> method_registry_annotation {
        if (!is_type(registry) || !is_class_type(registry) ||
            !is_registry_type(registry)) {
            throw std::meta::exception(
                "open_method: the argument is not a registry", registry);
        }

        return {dealias(registry)};
    }
};

namespace experimental {

inline constexpr openmethod::detail::method_annotation open_method{};

struct overrides {
    std::meta::info scope; // null: look the name up
    const char* name;

    consteval explicit overrides(std::string_view name) :
        overrides(std::meta::info{}, name) {
    }

    consteval overrides(std::meta::info scope, std::string_view name) :
        scope(scope), name(std::define_static_string(name)) {
    }
};

namespace detail {

template<std::meta::info Function>
struct function_id;

consteval auto has_annotation(std::meta::info function, std::meta::info type)
    -> bool {
    return !annotations_of_with_type(function, type).empty();
}

consteval auto method_type(std::meta::info function) -> std::meta::info {
    std::vector<std::meta::info> arguments{
        substitute(^^function_id, {std::meta::reflect_constant(function)}),
        type_of(function)};
    auto annotations = annotations_of_with_type(
        function, ^^openmethod::detail::method_registry_annotation);

    if (!annotations.empty()) {
        arguments.push_back(
            extract<openmethod::detail::method_registry_annotation>(
                annotations[0])
                .registry);
    }

    return substitute(^^method, arguments);
}

template<std::meta::info Function>
using function_method = typename [: method_type(Function) :];

consteval auto check_method(std::meta::info function) -> std::meta::info {
    if (!is_function(function) ||
        !openmethod::detail::is_annotated_method(function)) {
        throw std::meta::exception(
            "method_of: not in a function annotated with `open_method`",
            function);
    }

    return function;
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

consteval void append_methods(
    std::vector<std::meta::info>& methods, std::meta::info scope,
    std::string_view name) {
    for (auto member :
         members_of(scope, std::meta::access_context::unchecked())) {
        if (is_function(member) && has_identifier(member) &&
            identifier_of(member) == name &&
            openmethod::detail::is_annotated_method(member)) {
            methods.push_back(member);
        }
    }
}

consteval auto is_in_std(std::meta::info scope) -> bool {
    for (; scope != ^^::; scope = parent_of(scope)) {
        if (scope == ^^std) {
            return true;
        }
    }

    return false;
}

consteval void append_namespace_of(
    std::vector<std::meta::info>& namespaces, std::meta::info entity) {
    do {
        if (!has_parent(entity)) {
            return; // a local class
        }

        entity = parent_of(entity);
    } while (!is_namespace(entity));

    // Declaring a method in `std` is not allowed, and `std` is large.
    if (!is_in_std(entity)) {
        openmethod::detail::push_unique(namespaces, entity);
    }
}

// The ranges are held in named locals to work around GCC PR124645, like in
// detail/reflection.hpp.
consteval void append_bases_namespaces(
    std::vector<std::meta::info>& namespaces, std::meta::info type) {
    auto bases = bases_of(type, std::meta::access_context::unchecked());

    for (auto base : bases) {
        append_namespace_of(namespaces, dealias(type_of(base)));
        append_bases_namespaces(namespaces, dealias(type_of(base)));
    }
}

// The namespaces associated with a type, as in [basic.lookup.argdep].
consteval void append_associated_namespaces(
    std::vector<std::meta::info>& namespaces, std::meta::info type) {
    type = dealias(remove_cvref(type));

    if (is_pointer_type(type)) {
        append_associated_namespaces(namespaces, remove_pointer(type));
    } else if (is_array_type(type)) {
        append_associated_namespaces(namespaces, remove_all_extents(type));
    } else if (is_function_type(type)) {
        append_associated_namespaces(namespaces, return_type_of(type));

        auto parameters = parameters_of(type);

        for (auto parameter : parameters) {
            append_associated_namespaces(namespaces, parameter);
        }
    } else if (is_enum_type(type)) {
        append_namespace_of(namespaces, type);
    } else if (is_class_type(type) || is_union_type(type)) {
        append_namespace_of(namespaces, type);

        if (is_complete_type(type)) {
            append_bases_namespaces(namespaces, type);
        }

        if (has_template_arguments(type)) {
            auto arguments = template_arguments_of(type);

            for (auto argument : arguments) {
                if (is_type(argument)) {
                    append_associated_namespaces(namespaces, argument);
                } else if (is_template(argument)) {
                    append_namespace_of(namespaces, argument);
                }
            }
        }
    }
}

consteval auto find_methods(std::meta::info overrider, overrides target)
    -> std::vector<std::meta::info> {
    std::vector<std::meta::info> methods;

    if (target.scope != std::meta::info{}) {
        append_methods(methods, target.scope, target.name);

        return methods;
    }

    auto scope = overrider;

    do {
        scope = parent_of(scope);

        if (is_namespace(scope)) {
            append_methods(methods, scope, target.name);
        }
    } while (methods.empty() && scope != ^^::);

    std::vector<std::meta::info> namespaces;

    for (auto type : parameter_types(overrider)) {
        append_associated_namespaces(namespaces, type);
    }

    for (auto associated : namespaces) {
        if (associated != scope) { // else already searched
            append_methods(methods, associated, target.name);
        }
    }

    return methods;
}

consteval auto locate_method(std::meta::info overrider) -> std::meta::info {
    auto found = annotations_of_with_type(overrider, ^^overrides);

    if (found.empty()) {
        throw std::meta::exception(
            "next: not in a function annotated with `overrides`", overrider);
    }

    auto arguments = parameter_types(overrider);
    std::vector<std::meta::info> candidates;
    bool viable = false;

    for (auto method : find_methods(overrider, extract<overrides>(found[0]))) {
        std::vector<std::meta::info> args{std::meta::reflect_constant(method)};
        args.append_range(parameter_types(method));
        candidates.push_back(substitute(^^candidate, args));
        viable = viable || is_invocable_type(candidates.back(), arguments);
    }

    if (candidates.empty()) {
        throw std::meta::exception(
            "overrides: cannot find a method with this name", overrider);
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

// `Function` is the function that declares the method: by default, the calling
// function.
template<
    std::meta::info Function = std::meta::access_context::current().scope()>
using method_of = detail::function_method<detail::check_method(Function)>;

// Like every registrar, an object of this class must be static.
template<std::meta::info Namespace>
struct register_overriders {
    typename [: detail::annotated_overrides(Namespace) :] registrars;
};

// `Overrider` is, by default, the calling function.
template<
    std::meta::info Overrider = std::meta::access_context::current().scope(),
    typename... Args>
auto next(Args&&... args) -> decltype(auto) {
    return detail::function_method<detail::overridden_method<Overrider>>::
        template next<&[: Overrider :]>(std::forward<Args>(args)...);
}

} // namespace experimental

template<std::meta::info Function>
struct detail::annotated_method {
    using type = experimental::detail::function_method<Function>;
};

} // namespace boost::openmethod

#endif

#endif
