// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// EXPERIMENTAL: this may change, or go away, in any release.
//
// Methods and overriders as annotated functions. It needs C++26 reflection;
// without it, this header declares nothing. Everything is in namespace
// `boost::openmethod::experimental::annotations`, except `footer`, which is in
// `boost::openmethod`. In namespace `app`:
//
//     [[=method]] inline void poke(virtual_ptr<Animal> animal) {
//         return method_of<>::fn(animal);
//     }
//
//     [[=override("poke")]]
//     void poke_(virtual_ptr<Dog> dog) { next_overrider(dog); }
//
//     static boost::openmethod::footer<> registrar; // at the end of the file
//
// The function that declares a method only forwards to it. Make it `inline`, as
// methods are usually declared in headers.
//
// `method_of<>` is the method declared by the function that contains it, and
// `next_overrider` calls the next overrider after the function that contains
// it. A lambda is a function too. To use them in one, get the function outside
// of it:
//
//     constexpr auto self = std::meta::access_context::current().scope();
//
// then pass it: `method_of<self>`, `next_overrider<self>(dog)`.
//
// The registry of a method is deduced from its parameters, as usual. To choose
// it, as a method must if its parameters use several registries, pass it to the
// annotation: `[[=method(^^my_registry)]]`.
//
// `footer` looks in the global namespace, or in the namespaces passed to it,
// and in the namespaces nested in them. It registers the overriders it finds
// there and, like `register_classes`, only the classes that the methods need:
// those that their virtual parameters name, and the classes derived from them.
// Its arguments are those of `register_classes`: namespaces, classes,
// registries. `footer<^^zoo>`, where `zoo` is a registry, registers only the
// overriders of the methods in `zoo`, and their classes. If no registry is
// specified, those of all the methods found are used.
// `BOOST_OPENMETHOD_FOOTER(...)` declares a static `footer<...>`.
//
// `BOOST_OPENMETHOD_REGISTER_CLASSES` finds annotated methods too, and
// registers only the classes.
//
// `override` takes the name of the method, because an overloaded function
// cannot be reflected. The method is looked up like the function in a call
// `poke(dog)`, made where the overrider is declared: in the namespaces that
// enclose the overrider, innermost first, and in those associated with the
// types of its parameters (ADL). `override(^^ns, "poke")` looks in namespace
// `ns` only. The parameters of the overrider then select the overload.
//
// An overrider cannot have the same name as the method: overload resolution
// could select it in a call `poke(dog)`, and there would be no dispatch.
//
// A method or an overrider cannot have C language linkage (`extern "C"`).
//
// The lookup sees methods only: other functions, and using-declarations and
// using-directives, are ignored. Like the scan of `register_classes`, it does
// not look in `std` and `boost`: ADL ignores them, and the namespaces nested in
// them. A method declared in one of these is found only if the overrider is
// declared in the same namespace, or names it, as in
// `override(^^boost::lib, "poke")`.
//
// Friends. An overrider is a function: a class can declare it a friend. The
// annotation goes on the declaration of the function in its namespace, not on
// the friend declaration, where it is ignored. An overrider that is declared
// only in a friend declaration, even if it is defined there, is not found.
//
// An overrider can also be a static member function, of the class it needs
// access to, or of a class that others declare a friend. `footer` looks in the
// classes that the namespaces declare. It cannot find the specializations of a
// class template: register the overriders in each one with
// `register_overriders`.
//
// `register_overriders<^^app>` registers only the overriders that a namespace,
// or a class, declares; it does not look in nested namespaces and classes. Put
// any of these after the declarations it must find.

#ifndef BOOST_OPENMETHOD_EXPERIMENTAL_ANNOTATIONS_HPP
#define BOOST_OPENMETHOD_EXPERIMENTAL_ANNOTATIONS_HPP

#include <boost/openmethod/core.hpp>
#include <boost/openmethod/macros.hpp>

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
                "method: the argument is not a registry", registry);
        }

        return {dealias(registry)};
    }
};

namespace experimental::annotations {

inline constexpr openmethod::detail::method_annotation method{};

struct override {
    std::meta::info scope; // null: look the name up
    const char* name;

    consteval explicit override(std::string_view name) :
        override(std::meta::info{}, name) {
    }

    consteval override(std::meta::info scope, std::string_view name) :
        scope(scope), name(std::define_static_string(name)) {
    }
};

namespace detail {

template<std::meta::info Function>
struct method_id;

consteval auto has_annotation(std::meta::info function, std::meta::info type)
    -> bool {
    return !annotations_of_with_type(function, type).empty();
}

consteval auto method_type(std::meta::info function) -> std::meta::info {
    std::vector<std::meta::info> arguments{
        substitute(^^method_id, {std::meta::reflect_constant(function)}),
        type_of(function)};
    auto annotations = annotations_of_with_type(
        function, ^^openmethod::detail::method_registry_annotation);

    if (!annotations.empty()) {
        arguments.push_back(
            extract<openmethod::detail::method_registry_annotation>(
                annotations[0])
                .registry);
    }

    return substitute(^^openmethod::method, arguments);
}

template<std::meta::info Function>
using function_method = typename [: method_type(Function) :];

consteval auto check_method(std::meta::info function) -> std::meta::info {
    if (!is_function(function) ||
        !openmethod::detail::is_annotated_method(function)) {
        throw std::meta::exception(
            "method_of: not in a function annotated with `method`",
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

// The methods that the namespaces looked at so far declare. A global namespace
// can hold thousands of functions: without this, each overrider would go
// through all of them, and a constant evaluation is only allowed so many
// operations.
struct namespace_methods {
    std::meta::info scope;
    std::vector<std::meta::info> methods;
};

using method_cache = std::vector<namespace_methods>;

consteval auto methods_of(method_cache& cache, std::meta::info scope)
    -> std::vector<std::meta::info> {
    for (const auto& seen : cache) {
        if (seen.scope == scope) {
            return seen.methods;
        }
    }

    std::vector<std::meta::info> methods;
    auto members = members_of(scope, std::meta::access_context::unchecked());

    // A loop on a pointer: this is evaluated at compile time, where the
    // iterators of a vector cost more than what the loop does.
    for (auto member = members.data(), end = member + members.size();
         member != end; ++member) {
        if (openmethod::detail::can_be_annotated(*member) &&
            openmethod::detail::is_annotated_method(*member)) {
            methods.push_back(*member);
        }
    }

    cache.push_back({scope, methods});

    return methods;
}

consteval void append_methods(
    std::vector<std::meta::info>& methods, std::meta::info scope,
    std::string_view name, method_cache& cache) {
    for (auto method : methods_of(cache, scope)) {
        if (has_identifier(method) && identifier_of(method) == name) {
            methods.push_back(method);
        }
    }
}

// True for `std` and `boost`, and the namespaces nested in them.
consteval auto is_in_excluded_namespace(std::meta::info scope) -> bool {
    for (; scope != ^^::; scope = parent_of(scope)) {
        if (openmethod::detail::is_excluded_namespace(scope)) {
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

    // Like the scan of `register_classes`: these namespaces are large, and
    // methods are seldom declared there.
    if (!is_in_excluded_namespace(entity)) {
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

consteval auto find_methods(
    std::meta::info function, override target, method_cache& cache)
    -> std::vector<std::meta::info> {
    std::vector<std::meta::info> methods;

    if (target.scope != std::meta::info{}) {
        append_methods(methods, target.scope, target.name, cache);

        return methods;
    }

    auto scope = function;

    do {
        scope = parent_of(scope);

        // Not a class, for an overrider that is a static member function. Nor
        // `std` or `boost` themselves.
        if (is_namespace(scope) &&
            !openmethod::detail::is_excluded_namespace(scope)) {
            append_methods(methods, scope, target.name, cache);
        }
    } while (methods.empty() && scope != ^^::);

    std::vector<std::meta::info> namespaces;

    for (auto type : parameter_types(function)) {
        append_associated_namespaces(namespaces, type);
    }

    for (auto associated : namespaces) {
        if (associated != scope) { // else already searched
            append_methods(methods, associated, target.name, cache);
        }
    }

    return methods;
}

consteval auto locate_method(std::meta::info function, method_cache& cache)
    -> std::meta::info {
    auto found = annotations_of_with_type(function, ^^override);

    if (found.empty()) {
        throw std::meta::exception(
            "next_overrider: not in a function annotated with `override`",
            function);
    }

    if (is_class_member(function) && !is_static_member(function)) {
        throw std::meta::exception(
            "override: a member function must be static", function);
    }

    auto target = extract<override>(found[0]);

    if (has_identifier(function) && identifier_of(function) == target.name) {
        throw std::meta::exception(
            "override: the overrider has the same name as the method, and may "
            "be called instead of it",
            function);
    }

    auto arguments = parameter_types(function);
    std::vector<std::meta::info> candidates;
    bool viable = false;

    for (auto method : find_methods(function, target, cache)) {
        std::vector<std::meta::info> args{std::meta::reflect_constant(method)};
        args.append_range(parameter_types(method));
        candidates.push_back(substitute(^^candidate, args));
        viable = viable || is_invocable_type(candidates.back(), arguments);
    }

    if (candidates.empty()) {
        throw std::meta::exception(
            "override: cannot find a method with this name", function);
    }

    if (!viable) {
        throw std::meta::exception(
            "override: no method accepts the same arguments as the overrider",
            function);
    }

    auto guide_type = substitute(^^guide, candidates);

    if (!is_invocable_type(guide_type, arguments)) {
        throw std::meta::exception(
            "override: several methods accept the arguments of the overrider "
            "equally well",
            function);
    }

    return extract<std::meta::info>(
        template_arguments_of(invoke_result(guide_type, arguments))[0]);
}

consteval auto locate_method(std::meta::info function) -> std::meta::info {
    method_cache cache;

    return locate_method(function, cache);
}

// The answer is computed once per overrider, where it is first needed: in its
// body, if it calls `next_overrider`. `append_overrides` asks again, and
// refuses an answer that has changed.
template<std::meta::info Overrider>
inline constexpr std::meta::info overridden_method = locate_method(Overrider);

template<std::meta::info Overrider>
using annotated_override = typename function_method<
    overridden_method<Overrider>>::template override<&[: Overrider :]>;

// If `registries` is not empty, append only the overriders of the methods in
// these registries.
consteval void append_overrides(
    std::vector<std::meta::info>& registrars, std::meta::info scope,
    bool recursive, const std::vector<std::meta::info>& registries,
    method_cache& cache) {
    auto members = members_of(scope, std::meta::access_context::unchecked());

    // A loop on a pointer, as in `methods_of`.
    for (auto next = members.data(), end = next + members.size(); next != end;
         ++next) {
        auto member = *next;

        if (recursive && is_namespace(member) && !is_namespace_alias(member) &&
            !openmethod::detail::is_excluded_namespace(member)) {
            append_overrides(registrars, member, true, registries, cache);
        }

        // The static member functions of the classes that the scope declares.
        if (recursive && is_type(member)) {
            if (!is_type_alias(member) && is_class_type(member) &&
                is_complete_type(member) && has_parent(member) &&
                parent_of(member) == scope) {
                append_overrides(registrars, member, true, registries, cache);
            }

            continue;
        }

        if (!openmethod::detail::can_be_annotated(member) ||
            !has_annotation(member, ^^override)) {
            continue;
        }

        auto argument = std::meta::reflect_constant(member);

        auto method = locate_method(member, cache);

        // A method's third template argument is its registry.
        if (!registries.empty() &&
            !openmethod::detail::contains(
                registries, template_arguments_of(method_type(method))[2])) {
            continue;
        }

        if (extract<std::meta::info>(
                substitute(^^overridden_method, {argument})) != method) {
            throw std::meta::exception(
                "override: a method declared after the overrider matches it "
                "better than the one its call to `next_overrider` uses",
                member);
        }

        registrars.push_back(substitute(^^annotated_override, {argument}));
    }
}

consteval auto annotated_overrides(std::meta::info scope) -> std::meta::info {
    std::vector<std::meta::info> registrars;
    method_cache cache;
    append_overrides(registrars, scope, false, {}, cache);

    return substitute(^^openmethod::detail::tuple, registrars);
}

// The registrars for the overriders in the namespaces that `register_classes`
// scans for the same arguments.
template<auto... Groups>
consteval auto all_annotated_overrides() -> std::meta::info {
    using namespace openmethod::detail;

    auto namespaces =
        register_classes_items<Groups...>(register_classes_kind::namespaces);

    if (namespaces.empty()) {
        namespaces.push_back(^^::);
    }

    auto registries =
        register_classes_items<Groups...>(register_classes_kind::registries);
    std::vector<std::meta::info> registrars;
    method_cache cache;

    for (auto scope : namespaces) {
        if (!scan_reaches(scope, namespaces)) {
            append_overrides(registrars, scope, true, registries, cache);
        }
    }

    return substitute(^^openmethod::detail::tuple, registrars);
}

// The registries of the methods found by the scan, unless `Groups` specifies
// registries: then an empty list, as `register_classes` uses those.
template<auto... Groups>
consteval auto method_registries() -> std::meta::info {
    using namespace openmethod::detail;

    std::vector<std::meta::info> registries;

    if (register_classes_items<Groups...>(register_classes_kind::registries)
            .empty()) {
        for (auto found : reflected_scan_of<Groups...>().methods) {
            push_unique(registries, template_arguments_of(found)[2]);
        }
    }

    return substitute(^^mp11::mp_list, registries);
}

template<class Registries, auto... Groups>
struct footer_classes;

template<class... Registries, auto... Groups>
struct footer_classes<mp11::mp_list<Registries...>, Groups...> {
    using type = register_classes<
        Groups..., openmethod::detail::reflection_group(^^Registries)...>;
};

} // namespace detail

// `Function` is the function that declares the method: by default, the calling
// function.
template<
    std::meta::info Function = std::meta::access_context::current().scope()>
using method_of = detail::function_method<detail::check_method(Function)>;

// Like every registrar, an object of this class must be static.
// `Scope` is a namespace or a class.
template<std::meta::info Scope>
struct register_overriders {
    typename [: detail::annotated_overrides(Scope) :] registrars;
};

// `Overrider` is, by default, the calling function.
template<
    std::meta::info Overrider = std::meta::access_context::current().scope(),
    typename... Args>
auto next_overrider(Args&&... args) -> decltype(auto) {
    return detail::function_method<detail::overridden_method<Overrider>>::
        template next<&[: Overrider :]>(std::forward<Args>(args)...);
}

} // namespace experimental::annotations

// Like every registrar, an object of this class must be static.
template<detail::reflection_group... Groups>
struct footer {
    typename experimental::annotations::detail::footer_classes<
        typename [: experimental::annotations::detail::method_registries<
                        Groups...>() :],
        Groups...>::type classes;
    typename [: experimental::annotations::detail::all_annotated_overrides<
                    Groups...>() :] overriders;
};

template<std::meta::info Function>
struct detail::annotated_method {
    using type = experimental::annotations::detail::function_method<Function>;
};

} // namespace boost::openmethod

#define BOOST_OPENMETHOD_FOOTER(...)                                           \
    BOOST_OPENMETHOD_REGISTER(::boost::openmethod::footer<__VA_ARGS__>)

#endif

#endif
