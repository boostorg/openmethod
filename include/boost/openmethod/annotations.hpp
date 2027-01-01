// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// Methods and overriders as annotated functions. It needs C++26 reflection;
// without it, this header declares nothing. Everything is in namespace
// `boost::openmethod::annotations`, except `footer`, which is in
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
// As for a call, the method must be declared before the overrider. It is an
// error if it is declared after it in the same file. The order of declarations
// in different files cannot be told: an overrider in a header included before
// the one that declares the method is accepted, unless it calls
// `next_overrider`.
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
// Macros. Both ways of declaring methods and overriders can be used together.
// `override("poke")` also finds a method declared with `BOOST_OPENMETHOD`, as
// long as the scan of `register_classes` can see it: in a namespace, not in
// `std` or `boost`. `BOOST_OPENMETHOD_OVERRIDE` and the other macros that
// declare overriders also find a method declared as an annotated function, by
// the lookup described above, if they find none declared with a macro.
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

#ifndef BOOST_OPENMETHOD_ANNOTATIONS_HPP
#define BOOST_OPENMETHOD_ANNOTATIONS_HPP

#include <boost/openmethod/core.hpp>
#include <boost/openmethod/macros.hpp>

#include <boost/preprocessor/stringize.hpp>

#if BOOST_OPENMETHOD_HAS_REFLECTION

#include <cstdint>
#include <meta>
#include <source_location>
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

namespace annotations {

inline constexpr openmethod::detail::method_annotation method{};

struct override {
    std::meta::info scope; // null: look the name up
    const char* name;
    // Where the annotation is.
    const char* file;
    std::uint_least32_t line;
    std::uint_least32_t column;

    consteval explicit override(
        std::string_view name,
        std::source_location where = std::source_location::current()) :
        override(std::meta::info{}, name, where) {
    }

    consteval override(
        std::meta::info scope, std::string_view name,
        std::source_location where = std::source_location::current()) :
        scope(scope), name(std::define_static_string(name)),
        file(std::define_static_string(std::string_view(where.file_name()))),
        line(where.line()), column(where.column()) {
    }
};

namespace detail {

template<std::meta::info Function>
struct method_id;

consteval auto has_annotation(std::meta::info function, std::meta::info type)
    -> bool {
    return !annotations_of_with_type(function, type).empty();
}

// The lookup knows a method as the function that declares it or, for a method
// declared with `BOOST_OPENMETHOD`, as its type: the macro declares no function
// that can be reflected. `method` is one or the other; the result is the type.
consteval auto method_type(std::meta::info method) -> std::meta::info {
    if (is_type(method)) {
        return method;
    }

    auto function = method;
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

// What `BOOST_OPENMETHOD_ID` appends to the name of a method.
inline constexpr std::string_view macro_id_suffix =
    BOOST_PP_STRINGIZE(BOOST_OPENMETHOD_ID());

// `BOOST_OPENMETHOD` declares an alias for the type of the method, and a class
// that identifies it, named after it. Returns the type of the method if
// `member` is such an alias, and `scope` declares the class, as it does when
// the macro is called there. Returns a null reflection otherwise.
consteval auto macro_method(std::meta::info member, std::meta::info scope)
    -> std::meta::info {
    if (!is_type(member) || !is_type_alias(member)) {
        return {};
    }

    auto type = dealias(member);

    if (!has_template_arguments(type) ||
        template_of(type) != ^^openmethod::method) {
        return {};
    }

    auto id = template_arguments_of(type)[0];

    if (!has_identifier(id) || !has_parent(id) || parent_of(id) != scope ||
        !identifier_of(id).ends_with(macro_id_suffix)) {
        return {};
    }

    return type;
}

consteval auto method_name(std::meta::info method) -> std::string_view {
    if (is_type(method)) {
        auto name = identifier_of(template_arguments_of(method)[0]);
        name.remove_suffix(macro_id_suffix.size());

        return name;
    }

    return has_identifier(method) ? identifier_of(method) : std::string_view();
}

// The types of the arguments that a method takes: those of its parameters,
// without the `virtual_` decorators.
consteval auto accepted_types(std::meta::info method)
    -> std::vector<std::meta::info> {
    if (!is_type(method)) {
        return parameter_types(method);
    }

    std::vector<std::meta::info> types;
    auto parameters = parameters_of(template_arguments_of(method)[1]);

    for (auto parameter : parameters) {
        types.push_back(
            dealias(
                substitute(
                    ^^openmethod::detail::remove_virtual_, {parameter})));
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
    // For each method, the member that declares it: the function, or the
    // first alias that the macro declares.
    std::vector<std::meta::info> declarations;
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
    std::vector<std::meta::info> declarations;
    auto members = members_of(scope, std::meta::access_context::unchecked());

    // A loop on a pointer: this is evaluated at compile time, where the
    // iterators of a vector cost more than what the loop does.
    for (auto member = members.data(), end = member + members.size();
         member != end; ++member) {
        if (openmethod::detail::can_be_annotated(*member)) {
            if (openmethod::detail::is_annotated_method(*member)) {
                methods.push_back(*member);
                declarations.push_back(*member);
            }
        } else if (auto method = macro_method(*member, scope);
                   method != std::meta::info{} &&
                   !openmethod::detail::contains(methods, method)) {
            methods.push_back(method);
            declarations.push_back(*member);
        }
    }

    cache.push_back({scope, methods, declarations});

    return methods;
}

// True if `method` is declared after the annotation of `overrider`, which is
// `target`. False if it is declared before it, and also if that cannot be
// told: the two are compared only if they are in the same file.
consteval auto is_declared_after(
    std::meta::info method, std::meta::info overrider, const override& target,
    method_cache& cache) -> bool {
    auto declaration = method;

    if (is_type(method)) {
        auto scope = parent_of(template_arguments_of(method)[0]);
        methods_of(cache, scope);

        for (const auto& seen : cache) {
            for (std::size_t i = 0; i != seen.methods.size(); ++i) {
                if (seen.scope == scope && seen.methods[i] == method) {
                    declaration = seen.declarations[i];
                }
            }
        }
    }

    auto where = source_location_of(declaration);

    if (std::string_view(where.file_name()) != target.file) {
        return false;
    }

    if (where.line() != target.line ? where.line() < target.line
                                    : where.column() <= target.column) {
        return false;
    }

    // The location is that of the last declaration of the method. It may be
    // declared before the overrider as well. The members of a namespace come
    // in the order of their first declaration.
    if (parent_of(declaration) != parent_of(overrider)) {
        return true;
    }

    for (auto member : members_of(
             parent_of(overrider), std::meta::access_context::unchecked())) {
        if (member == declaration) {
            return false;
        }

        if (member == overrider) {
            return true;
        }
    }

    return true;
}

consteval void append_methods(
    std::vector<std::meta::info>& methods, std::meta::info scope,
    std::string_view name, method_cache& cache) {
    for (auto method : methods_of(cache, scope)) {
        if (method_name(method) == name) {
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

// The methods called `name` that a call with `arguments`, made where `from` is
// declared, can see; or those that `scope` declares, if it is not null.
consteval auto find_methods(
    std::meta::info from, std::meta::info scope, std::string_view name,
    const std::vector<std::meta::info>& arguments, method_cache& cache)
    -> std::vector<std::meta::info> {
    std::vector<std::meta::info> methods;

    if (scope != std::meta::info{}) {
        append_methods(methods, scope, name, cache);

        return methods;
    }

    scope = from;

    do {
        scope = parent_of(scope);

        // Not a class, for an overrider that is a static member function. Nor
        // `std` or `boost` themselves.
        if (is_namespace(scope) &&
            !openmethod::detail::is_excluded_namespace(scope)) {
            append_methods(methods, scope, name, cache);
        }
    } while (methods.empty() && scope != ^^::);

    std::vector<std::meta::info> namespaces;

    for (auto type : arguments) {
        append_associated_namespaces(namespaces, type);
    }

    for (auto associated : namespaces) {
        if (associated != scope) { // else already searched
            append_methods(methods, associated, name, cache);
        }
    }

    return methods;
}

enum class lookup_status { found, no_method, no_match, ambiguous };

struct lookup_result {
    lookup_status status;
    std::meta::info method;
};

// Among the methods that `find_methods` returns, the one that overload
// resolution selects for `arguments`.
consteval auto lookup_method(
    std::meta::info from, std::meta::info scope, std::string_view name,
    const std::vector<std::meta::info>& arguments, method_cache& cache)
    -> lookup_result {
    std::vector<std::meta::info> candidates;
    bool viable = false;

    for (auto method : find_methods(from, scope, name, arguments, cache)) {
        std::vector<std::meta::info> args{std::meta::reflect_constant(method)};
        args.append_range(accepted_types(method));
        candidates.push_back(substitute(^^candidate, args));
        viable = viable || is_invocable_type(candidates.back(), arguments);
    }

    if (candidates.empty()) {
        return {lookup_status::no_method, {}};
    }

    if (!viable) {
        return {lookup_status::no_match, {}};
    }

    auto guide_type = substitute(^^guide, candidates);

    if (!is_invocable_type(guide_type, arguments)) {
        return {lookup_status::ambiguous, {}};
    }

    return {
        lookup_status::found,
        extract<std::meta::info>(
            template_arguments_of(invoke_result(guide_type, arguments))[0])};
}

consteval auto locate_method(std::meta::info function, method_cache& cache)
    -> std::meta::info {
    auto annotations = annotations_of_with_type(function, ^^override);

    if (annotations.empty()) {
        throw std::meta::exception(
            "next_overrider: not in a function annotated with `override`",
            function);
    }

    if (is_class_member(function) && !is_static_member(function)) {
        throw std::meta::exception(
            "override: a member function must be static", function);
    }

    auto target = extract<override>(annotations[0]);

    if (has_identifier(function) && identifier_of(function) == target.name) {
        throw std::meta::exception(
            "override: the overrider has the same name as the method, and may "
            "be called instead of it",
            function);
    }

    auto found = lookup_method(
        function, target.scope, target.name, parameter_types(function), cache);

    switch (found.status) {
    case lookup_status::no_method:
        throw std::meta::exception(
            "override: cannot find a method with this name", function);
    case lookup_status::no_match:
        throw std::meta::exception(
            "override: no method accepts the same arguments as the overrider",
            function);
    case lookup_status::ambiguous:
        throw std::meta::exception(
            "override: several methods accept the arguments of the overrider "
            "equally well",
            function);
    case lookup_status::found:
        break;
    }

    if (is_declared_after(found.method, function, target, cache)) {
        throw std::meta::exception(
            "override: the method is declared after the overrider", function);
    }

    return found.method;
}

// The method that an overrider declared with a macro overrides, when the macro
// cannot find one declared with `BOOST_OPENMETHOD`. `from` is a declaration in
// the scope of the overrider, and `signature` a function type that has its
// parameters. Returns a null reflection if the lookup selects no method.
consteval auto unguided_method_for(
    std::meta::info from, std::string_view name, std::meta::info signature)
    -> std::meta::info {
    method_cache cache;
    auto found = lookup_method(
        from, std::meta::info{}, name, parameters_of(signature), cache);

    return found.status == lookup_status::found ? found.method
                                                : std::meta::info{};
}

// `type` is the method, if there is one. `Explain` reports the error otherwise.
template<std::meta::info Method, class Explain>
struct unguided_method {
    using type = function_method<Method>;
};

template<class Explain>
struct unguided_method<std::meta::info{}, Explain> : Explain {};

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

} // namespace annotations

// Like every registrar, an object of this class must be static.
template<detail::reflection_group... Groups>
struct footer {
    typename annotations::detail::footer_classes<
        typename [: annotations::detail::method_registries<
                        Groups...>() :],
        Groups...>::type classes;
    typename [: annotations::detail::all_annotated_overrides<
                    Groups...>() :] overriders;
};

template<std::meta::info Function>
struct detail::annotated_method {
    using type = annotations::detail::function_method<Function>;
};

} // namespace boost::openmethod

#define BOOST_OPENMETHOD_FOOTER(...)                                           \
    BOOST_OPENMETHOD_REGISTER(::boost::openmethod::footer<__VA_ARGS__>)

// From here on, the macros that declare overriders also look for a method
// declared as an annotated function, when no method declared with
// `BOOST_OPENMETHOD` accepts the arguments of the overrider.
#undef BOOST_OPENMETHOD_DETAIL_UNGUIDED_METHOD
#define BOOST_OPENMETHOD_DETAIL_UNGUIDED_METHOD(ID)                            \
    ::boost::openmethod::annotations::detail::unguided_method<                 \
        ::boost::openmethod::annotations::detail::unguided_method_for(         \
            ^^boost_openmethod_detail_explain_method_aux, #ID, ^^T),           \
        boost_openmethod_detail_explain_method_aux<T>>

#endif

#endif
