// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

// EXPERIMENTAL: this may change, or go away, in any release.
//
// BOOST_OPENMETHOD and BOOST_OPENMETHOD_OVERRIDE as token sequence macros, as
// proposed for C++29 in P4380R1. Only the clang fork that Compiler Explorer
// calls "barry prototypes" implements them; with any other compiler, this header
// declares nothing. `__macro` is the paper's placeholder keyword.
//
//     declare_method!(auto poke(virtual_ptr<Animal>) -> void);
//     declare_method!(auto poke(virtual_ptr<Animal, R>) -> void; R);
//
//     override_method!{
//         auto poke(virtual_ptr<Dog> dog) -> void { ... next(dog); }
//     };
//
// `inline` in front of the overrider does what BOOST_OPENMETHOD_INLINE_OVERRIDE
// does. The names injected are those the preprocessor macros generate, so
// methods and overriders written either way work together.

#ifndef BOOST_OPENMETHOD_EXPERIMENTAL_P4380R1_MACROS_HPP
#define BOOST_OPENMETHOD_EXPERIMENTAL_P4380R1_MACROS_HPP

#include <boost/openmethod/core.hpp>
#include <boost/openmethod/macros.hpp>

#if BOOST_OPENMETHOD_HAS_REFLECTION && defined(__cpp_token_macros)

#include <meta>
#include <vector>

namespace boost::openmethod::experimental {

namespace detail::tokens {

using namespace std::meta;

consteval auto is(token t, punctuator p) -> bool {
    return token_kind_of(t) == token_kind::punctuator && punctuator_of(t) == p;
}

consteval auto is(token t, token_sequence other) -> bool {
    return other == t;
}

// Reported at `at`, in the user's source.
consteval auto fail(token at, std::string_view message) -> void {
    consteval_error_at(at, message);
}

struct signature {
    bool is_inline = false;
    token_sequence scope; // `animals::`, or empty
    std::string_view name;
    token_sequence parameters; // with the parentheses
    token_sequence return_type;
    token_sequence rest; // the body, or `; registry`, or empty

    consteval auto generated(std::string_view suffix) const -> token {
        return id(name, "_boost_openmethod", suffix);
    }
};

// The index of the parenthesis that closes the one at `open`.
consteval auto closing(token_sequence s, std::size_t open) -> std::size_t {
    int depth = 0;

    for (std::size_t i = open; i < s.size(); ++i) {
        if (is(s[i], punctuator::left_paren)) {
            ++depth;
        } else if (is(s[i], punctuator::right_paren) && --depth == 0) {
            return i;
        }
    }

    fail(s[open], "unbalanced parentheses");

    return s.size();
}

// Accepts `auto name(params) -> type` and `type name(params)`.
consteval auto parse(token_sequence s) -> signature {
    signature result;

    if (s.empty()) {
        throw "expected a function declaration";
    }

    if ( is(s[0], ^^{ inline })) {
        result.is_inline = true;
        s = s.subseq(1);
    }

    // The parameter list opens after an identifier, outside any `<...>`.
    std::size_t open = 0;
    int angles = 0;

    for (;; ++open) {
        if (open >= s.size()) {
            fail(s.back(), "expected a function declaration");
        }

        if (is(s[open], ^^{ < })) {
            ++angles;
        } else if (is(s[open], ^^{ > })) {
            --angles;
        } else if (is(s[open], ^^{ >> })) {
            angles -= 2;
        } else if (is(s[open], punctuator::left_paren)) {
            if (angles == 0 && open > 0 &&
                token_kind_of(s[open - 1]) == token_kind::identifier) {
                break;
            }

            open = closing(s, open);
        }
    }

    std::size_t name = open - 1, first = name;
    result.name = identifier_of(s[name]);

    while (first > 0 && is(s[first - 1], punctuator::colon_colon)) {
        --first;

        if (first > 0 &&
            token_kind_of(s[first - 1]) == token_kind::identifier) {
            --first;
        }
    }

    result.scope = s.subseq(first, name - first);

    std::size_t close = closing(s, open);
    result.parameters = s.subseq(open, close + 1 - open);

    std::size_t end = close + 1;
    int depth = 0;

    for (; end < s.size(); ++end) {
        if (is(s[end], punctuator::left_paren)) {
            ++depth;
        } else if (is(s[end], punctuator::right_paren)) {
            --depth;
        } else if (
            depth == 0 &&
            (is(s[end], punctuator::left_brace) || is(s[end], ^^{ ; }))) {
            break;
        }
    }

    auto leading = s.subseq(0, first);
    auto trailing = s.subseq(close + 1, end - close - 1);
    result.rest = s.subseq(end);

    if (leading == ^^{ auto }) {
        if (trailing.empty() || !is(trailing[0], ^^{ -> })) {
            fail(s[close], "a function declared `auto` needs a trailing return type");
        }

        result.return_type = trailing.subseq(1);
    } else {
        if (!trailing.empty()) {
            fail(trailing[0], "unexpected tokens after the parameter list");
        }

        result.return_type = leading;
    }

    if (result.return_type.empty()) {
        fail(s[name], "missing return type");
    }

    return result;
}

// The parameters of `list`, a parenthesized parameter list, split at its
// top-level commas.
consteval auto split_parameters(token_sequence list)
    -> std::vector<token_sequence> {
    std::vector<token_sequence> result(1);
    int depth = 0;

    for (std::size_t i = 1; i + 1 < list.size(); ++i) {
        auto t = list[i];

        if (is(t, punctuator::left_paren) || is(t, punctuator::left_square) ||
            is(t, punctuator::left_brace) || is(t, ^^{ < })) {
            ++depth;
        } else if (
            is(t, punctuator::right_paren) || is(t, punctuator::right_square) ||
            is(t, punctuator::right_brace) || is(t, ^^{ > })) {
            --depth;
        } else if (is(t, ^^{ >> })) {
            depth -= 2;
        } else if (depth == 0 && is(t, punctuator::comma)) {
            result.emplace_back();

            continue;
        }

        result.back() += t;
    }

    if (result.size() == 1 && result[0].empty()) {
        result.clear();
    }

    return result;
}

// A parameter without its name, if it has one: a last identifier that follows
// a type.
consteval auto parameter_type(token_sequence p) -> token_sequence {
    if (p.size() < 2 || token_kind_of(p.back()) != token_kind::identifier) {
        return p;
    }

    auto before = p[p.size() - 2];

    for (auto keyword :
         {^^{ const }, ^^{ volatile }, ^^{ struct }, ^^{ class }, ^^{ union },
          ^^{ enum }, ^^{ typename }}) {
        if (is(before, keyword)) {
            return p;
        }
    }

    if (is(before, punctuator::colon_colon) || is(before, ^^{ < }) ||
        is(before, punctuator::comma)) {
        return p;
    }

    return p.subseq(0, p.size() - 1);
}

} // namespace detail::tokens

namespace detail {

template<class Method, class... A>
concept callable_ignoring_registry = requires {
    Method::fn(std::declval<typename openmethod::detail::rebind_parameter_registry<
                   typename openmethod::detail::method_parts<Method>::registry,
                   A>::type>()...);
};

} // namespace detail

__macro declare_method(std::meta::token_sequence declaration) {
    using namespace detail::tokens;

    auto sig = parse(declaration);

    if (!sig.scope.empty()) {
        fail(sig.scope[0], "a method is declared in its own namespace");
    }

    auto registry = ^^{ };

    if (sig.rest.size() > 1) {
        registry = ^^{ , } + sig.rest.subseq(1);
    }

    // The forwarder takes what `fn` takes: the declared parameters, without
    // `virtual_`.
    auto forwarder_parameters = list_builder(^^{ , });
    auto forwarder_arguments = list_builder(^^{ , });
    int position = 0;

    for (auto parameter : split_parameters(sig.parameters)) {
        auto type = ^^{
            ::boost::openmethod::detail::remove_virtual_<
                \(parameter_type(parameter))>
        };
        auto name = id("p", position++);
        forwarder_parameters += ^^{ \(type) \(name) };
        forwarder_arguments += ^^{ ::std::forward<\(type)>(\(name)) };
    }

    auto tag = sig.generated("");
    auto type = ^^{
        ::boost::openmethod::method<
            \(tag), \(sig.return_type) \(sig.parameters) \(registry)>
    };

    return ^^{
        struct \(tag);

        // Overload resolution on the overrider's parameter types finds the
        // method: declared with the types `fn` takes, it answers with itself.
        auto \(sig.generated("_guide"))(
            \(token_sequence(forwarder_parameters))) -> \(type);

        // The same question with the registries taken out of it: every
        // `virtual_ptr` argument is rewritten into the method's own registry
        // before the call is tried. An overrider that matches this way, and
        // not the guide above, differs from the method in nothing but a
        // registry, which `explain_overrider_mismatch` then reports.
        template<typename... A>
            requires ::boost::openmethod::experimental::detail::
                callable_ignoring_registry<
                \(type), A...>
        auto \(sig.generated("_guide_any_registry"))(A&&...) -> \(type);

        inline auto \(id(sig.name))(\(token_sequence(forwarder_parameters)))
            -> \(sig.return_type) {
            return \(type)::fn(\(token_sequence(forwarder_arguments)));
        }

        template<typename...>
        struct \(sig.generated("_overriders"));
    };
}

__macro override_method(std::meta::token_sequence definition) {
    using namespace detail::tokens;

    auto sig = parse(definition);

    if (sig.rest.empty() || !is(sig.rest[0], punctuator::left_brace)) {
        fail(definition.back(), "an overrider needs a body");
    }

    auto primary = sig.generated("_overriders");
    auto self = ^^{
        \(primary)<\(sig.return_type) \(sig.parameters)>
    };
    auto guide = sig.scope + sig.generated("_guide");
    auto any_guide = sig.scope + sig.generated("_guide_any_registry");
    auto method_type = ^^{
        \(self)::boost_openmethod_detail_locate_method_aux<
            void \(sig.parameters)>::type
    };
    auto message = str_lit(
        "override_method: cannot find '", sig.name,
        "' method that accepts the same arguments as the overrider");
    auto linkage = sig.is_inline ? ^^{ inline } : ^^{ };
    auto registrar =
        sig.is_inline ? ^^{ inline_override } : ^^{ override };

    return ^^{
        template<typename...>
        struct \(primary);

        template<>
        struct \(self) {
            template<typename T, typename = void>
            struct boost_openmethod_detail_explain_method_aux {
                static_assert(
                    ::boost::openmethod::detail::method_not_found<T>,
                    \(message));
            };

            template<typename... A>
            struct boost_openmethod_detail_explain_method_aux<
                void(A...),
                ::std::void_t<decltype(\(any_guide)(
                    ::std::declval<A>()...))>> :
                ::boost::openmethod::detail::explain_overrider_mismatch<
                    decltype(\(any_guide)(::std::declval<A>()...)), A...> {};

            template<typename T, typename = void>
            struct boost_openmethod_detail_locate_method_aux :
                boost_openmethod_detail_explain_method_aux<T> {};

            template<typename... A>
            struct boost_openmethod_detail_locate_method_aux<
                void(A...),
                ::std::void_t<decltype(\(guide)(::std::declval<A>()...))>> {
                using type = decltype(\(guide)(::std::declval<A>()...));
            };

            static auto fn \(sig.parameters) -> \(sig.return_type);
            static auto has_next() -> bool;
            template<typename... Args>
            static auto next(Args&&... args) -> decltype(auto);

            // A member needs no made-up name, so no __COUNTER__.
            static typename boost_openmethod_detail_locate_method_aux<
                void \(sig.parameters)>::type::template \(registrar)<fn>
                registrar;
        };

        inline auto \(self)::has_next() -> bool {
            return \(method_type)::template has_next<fn>();
        }

        template<typename... Args>
        inline auto \(self)::next(Args&&... args) -> decltype(auto) {
            return \(method_type)::template next<fn>(
                ::std::forward<Args>(args)...);
        }

        \(linkage) \(method_type)::template \(registrar)<\(self)::fn>
            \(self)::registrar;

        \(linkage) auto \(self)::fn \(sig.parameters) -> \(sig.return_type)
            \(sig.rest)
    };
}

} // namespace boost::openmethod::experimental

#endif

#endif
