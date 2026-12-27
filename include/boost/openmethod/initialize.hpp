// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)

#ifndef BOOST_OPENMETHOD_COMPILER_HPP
#define BOOST_OPENMETHOD_COMPILER_HPP

#include <boost/openmethod/core.hpp>
#include <boost/openmethod/detail/ostdstream.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numeric>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <boost/assert.hpp>
#include <boost/dynamic_bitset.hpp>
#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/integral.hpp>
#include <boost/mp11/list.hpp>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4456)
#pragma warning(disable : 4458)
#pragma warning(disable : 4702) // unreachable code
#endif

namespace boost::openmethod {

namespace detail {

template<class Reports, class Facets, typename = void>
struct aggregate_reports;

template<class... Reports, class Facet, class... MoreFacets>
struct aggregate_reports<
    mp11::mp_list<Reports...>, mp11::mp_list<Facet, MoreFacets...>,
    std::void_t<typename Facet::report>> {
    using type = typename aggregate_reports<
        mp11::mp_list<Reports..., typename Facet::report>,
        mp11::mp_list<MoreFacets...>>::type;
};

template<class... Reports, class Facet, class... MoreFacets, typename Void>
struct aggregate_reports<
    mp11::mp_list<Reports...>, mp11::mp_list<Facet, MoreFacets...>, Void> {
    using type = typename aggregate_reports<
        mp11::mp_list<Reports...>, mp11::mp_list<MoreFacets...>>::type;
};

template<class... Reports, typename Void>
struct aggregate_reports<mp11::mp_list<Reports...>, mp11::mp_list<>, Void> {
    struct type : Reports... {};
};

// Policy initialization helpers

#ifdef BOOST_MSVC
#if BOOST_MSVC > 1951
#pragma message(                                                               \
    "boost/openmethod: this MSVC version is newer than 19.51, the last "       \
    "one confirmed to need the has_initialize/has_finalize SFINAE "            \
    "workaround below (wrong instantiation of the enclosing "                  \
    "boost::openmethod::initialize/finalize function templates during "        \
    "member-call SFINAE). Check whether this compiler still has the bug; "     \
    "if not, both workarounds (and this macro) can be removed.")
#endif
// `initialize` and `finalize` are also enclosing-namespace
// boost::openmethod::initialize/finalize function templates, so probing them
// with a call expression (the generic BOOST_OPENMETHOD_DETAIL_HAS_STATIC_FN
// form) is unsafe here: while evaluating decltype(T::FN(...)) for a T that
// has no such member, MSVC (19.44 and later, still present in 19.51) wrongly
// instantiates the body of the enclosing function template (for its auto
// return type), which re-enters this probe with new types - unbounded
// recursion. 19.44 stops with C1202/C7752; 19.51 exhausts all memory
// (C1060) instead. Take the address of a specialization instead: it only
// involves T's members.
#define BOOST_OPENMETHOD_DETAIL_HAS_STATIC_FN_MSVC_SAFE(FN)                    \
    template<typename, class, class...>                                        \
    struct BOOST_PP_CAT(has_, BOOST_PP_CAT(FN, _aux)) : std::false_type {};    \
    template<class T, class... Args>                                           \
    struct BOOST_PP_CAT(has_, BOOST_PP_CAT(FN, _aux))<                         \
        std::void_t<decltype(&T::template FN<std::decay_t<Args>...>)>, T,      \
        Args...> : std::true_type {};                                          \
    template<class T, class... Args>                                           \
    constexpr bool BOOST_PP_CAT(has_, FN) =                                    \
        BOOST_PP_CAT(has_, BOOST_PP_CAT(FN, _aux))<void, T, Args...>::value
#else
#define BOOST_OPENMETHOD_DETAIL_HAS_STATIC_FN_MSVC_SAFE(FN)                    \
    BOOST_OPENMETHOD_DETAIL_HAS_STATIC_FN(FN)
#endif

BOOST_OPENMETHOD_DETAIL_HAS_STATIC_FN_MSVC_SAFE(initialize);

// Call initialize on a single policy if it has the function
template<typename Policy, typename Registry, typename Context, typename Options>
void initialize_policy(const Context& ctx, const Options& options) {
    using PolicyFn = typename Policy::template fn<Registry>;
    if constexpr (has_initialize<PolicyFn, const Context&, const Options&>) {
        PolicyFn::initialize(ctx, options);
    }
}

template<typename Registry, typename Policies = typename Registry::policy_list>
struct initialize_policies;

template<typename Registry, typename... Policies>
struct initialize_policies<Registry, mp11::mp_list<Policies...>> {
    template<typename Context, typename Options>
    static void fn(const Context& ctx, const Options& options) {
        // Policies are initialized in `policy_list` order (left to right). A
        // policy that depends on another policy having been initialized (e.g.
        // vptr_vector reading a type_hash policy's state) must therefore appear
        // *after* its dependency in the list. finalize() runs in reverse order.
        (initialize_policy<Policies, Registry>(ctx, options), ...);
    }
};

// Selects the policies whose state the transaction has to save: those that
// have a `state`, *and* whose `initialize` will actually be called for this
// Context and Options - the same test initialize_policy makes, so the two
// cannot disagree about which policies run.
template<class Context, class Options>
struct policy_state_is_volatile_q {
    template<class PolicyFn>
    using fn = mp11::mp_bool<
        has_policy_state<PolicyFn>::value &&
        has_initialize<PolicyFn, const Context&, const Options&>>;
};

// Saves the policies' states on construction, and puts them back on
// destruction unless commit() was called - so a policy's `initialize` that
// throws, after itself or another policy has already written to shared
// state, leaves the registry as it was. The registry's mutable state is one
// variable, registry_state<Registry>::st. Its other members need no saving:
// initialize() only reads the class and method lists, and write_global_data()
// replaces dispatch_data at commit time only, after which nothing can throw -
// on rollback it still holds the previous tables, which the classes'
// static_vptrs point into. (That is also why a copy could not stand in for
// it: it would be another buffer.)
//
// Only the states of the policies that are about to be initialized are saved.
// Copying the `policies` tuple whole is simpler, but it is not harmless: a
// state that no `initialize` touches is not derived data this call is about to
// replace, it is configuration the caller owns. The error handler is the case
// that bites - it is *called* from inside the window, by design
// (fast_perfect_hash reports a search failure through it), so a handler that
// disarms itself with set() before throwing would have that undone on the way
// out. Saving wide also forces every policy state in the registry to be
// copyable, including those of policies that have no `initialize` at all -
// which rules out the std::ostringstream an `output` policy written to the
// documented state pattern naturally holds - and copies each of them, vectors
// and all, on every successful initialize().
template<class Registry, class Context, class Options>
class registry_state_transaction {
    using policy_fns = mp11::mp_transform_q<
        policy_fn_q<Registry>, typename Registry::policy_list>;
    using saved_states = mp11::mp_transform<
        policy_state_t,
        mp11::mp_filter_q<
            policy_state_is_volatile_q<Context, Options>, policy_fns>>;
    using saved_type = mp11::mp_apply<detail::tuple, saved_states>;

    static_assert(
        mp11::mp_all_of<saved_states, std::is_copy_assignable>::value,
        "the `state` of a policy that defines `initialize` must be copyable: "
        "initialize() saves it, and puts it back if a policy throws");

    // The restore runs from the destructor, while an exception is in flight,
    // and a destructor is noexcept by default: a move-assignment that threw
    // there would call std::terminate, destroying the very error the
    // transaction exists to let through. It is not a theoretical shape - a
    // state holding a std::map with a stateful, non-always-equal allocator
    // degrades to an element-wise move that allocates, and `vptr_map<MapFn>`
    // lets a caller supply exactly that. Refuse it here, where the message can
    // say why, rather than terminate at run time in the one configuration no
    // test covers.
    static_assert(
        mp11::mp_all_of<saved_states, std::is_nothrow_move_assignable>::value,
        "the `state` of a policy that defines `initialize` must be nothrow "
        "move-assignable: initialize() puts it back from a destructor, while "
        "an exception is in flight, where throwing would terminate");

    // Element-wise: `saved` holds a subset of the registry's tuple.
    template<class Tuple>
    struct each;

    template<class... States>
    struct each<detail::tuple<States...>> {
        static void save(detail::tuple<States...>& to) {
            using namespace detail;

            (..., (get<States>(to) = get<States>(Registry::state().policies)));
        }

        static void restore(detail::tuple<States...>& from) {
            using namespace detail;

            (...,
                (get<States>(Registry::state().policies) =
                        std::move(get<States>(from))));
        }
    };

  public:
    registry_state_transaction() {
        each<saved_type>::save(saved);
    }

    ~registry_state_transaction() {
        if (!committed) {
            each<saved_type>::restore(saved);
        }
    }

    registry_state_transaction(const registry_state_transaction&) = delete;
    auto operator=(const registry_state_transaction&)
        -> registry_state_transaction& = delete;

    void commit() {
        committed = true;
    }

  private:
    saved_type saved;
    bool committed = false;
};

inline void merge_into(boost::dynamic_bitset<>& a, boost::dynamic_bitset<>& b) {
    if (b.size() < a.size()) {
        b.resize(a.size());
    }

    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i]) {
            b[i] = true;
        }
    }
}

inline void set_bit(boost::dynamic_bitset<>& mask, std::size_t bit) {
    if (bit >= mask.size()) {
        mask.resize(bit + 1);
    }

    mask[bit] = true;
}

inline auto is_free(
    const boost::dynamic_bitset<>& unavailable, std::size_t slot) -> bool {
    return slot >= unavailable.size() || !unavailable[slot];
}

struct generic_compiler {

    struct method;
    struct class_;

    // A class and every class deriving from it: its cone.
    struct cone_range {
        class_* const* first = nullptr;
        class_* const* last = nullptr;

        auto begin() const -> class_* const* {
            return first;
        }

        auto end() const -> class_* const* {
            return last;
        }

        auto size() const -> std::size_t {
            return static_cast<std::size_t>(last - first);
        }
    };

    // A virtual parameter that takes a slot in the v-tables of this registry.
    struct parameter {
        // Where the slot goes.
        std::size_t* slot;
        // The method, or null if it is in another registry...
        struct method* method;
        std::size_t param;
        // ...which this describes.
        const detail::foreign_parameter_info* foreign;
    };

    static constexpr auto no_method =
        (std::numeric_limits<std::uint32_t>::max)();

    // There is one per slot of every v-table, so keep it small: 32 bits are
    // plenty for the number of methods, of virtual parameters, and of groups.
    struct vtbl_entry {
        // `no_method` for an entry that this registry does not write: a hole,
        // or the slot of a parameter of another registry's method, which that
        // registry writes.
        std::uint32_t method_index = no_method, vp_index = 0, group_index = 0;
    };

    struct class_ {
        std::vector<detail::class_info*> ci;
        // What the records declared, before the closure is computed; emptied by
        // calculate_ancestors.
        std::vector<class_*> declared_bases;
        // Every ancestor of the class. Needed only to work out `direct_bases`,
        // and emptied right after, to keep only its size in
        // `ancestor_count`.
        std::vector<class_*> ancestors;
        std::size_t ancestor_count = 0;
        std::vector<class_*> direct_bases;
        std::vector<class_*> direct_derived;
        // The cone of the class (see cone()) is usually a range of `preorder`
        // (see number_classes). When multiple inheritance brings in a class
        // numbered outside that range, the cone is held here instead, sorted
        // on `pre`. Empty otherwise.
        std::vector<class_*> split_cone;
        class_* const* cone_first = nullptr;
        class_* const* cone_last = nullptr;
        std::size_t pre = 0; // index in `preorder`
        std::vector<parameter> used_by_vp;
        // The slots occupied in this class's v-table: those of every parameter
        // allocated so far on the class or on any of its ancestors. Grows only
        // through `set_bit` and `merge_into`, so `size()` is one past the
        // highest slot.
        boost::dynamic_bitset<> used_slots;
        std::size_t first_slot = 0;
        std::size_t mark = 0; // temporary mark to detect cycles
        bool ancestors_done = false;
        std::vector<vtbl_entry> vtbl;
        // The v-table pointer initialize() is about to install for the class.
        // Staged here by write_global_data(), where the policies read it (see
        // class_view); written to the class_infos' static_vptr only once
        // everything that can fail has succeeded.
        vptr_type vptr = nullptr;

        auto cone() const -> cone_range {
            return {cone_first, cone_last};
        }

        auto is_base_of(const class_* other) const -> bool {
            if (split_cone.empty()) {
                // Wraps around if `other` is numbered before the class.
                return other->pre - pre < cone().size();
            }

            return std::binary_search(
                split_cone.begin(), split_cone.end(), other,
                [](const class_* a, const class_* b) {
                    return a->pre < b->pre;
                });
        }

        // Set for a class of another registry, in which a parameter of one
        // of this registry's methods dispatches. Its class_infos, and its
        // v-table, are that registry's, and so is the function that names it.
        void (*foreign_name)(type_id, detail::erased_ostream&) = nullptr;

        auto is_foreign() const -> bool {
            return foreign_name != nullptr;
        }

        auto is_abstract() const -> bool {
            return ci[0]->is_abstract;
        }
    };

    // A parameter of a method of another registry, dispatched through the
    // v-tables of this one. Each module may register a copy of the method,
    // and with it a record of the parameter; the copies share the slot.
    struct foreign_parameter {
        class_* vp;
        std::vector<detail::foreign_parameter_info*> copies;
        std::size_t slot = 0;
    };

    // A class of another registry is known by its type_id *in that registry*:
    // the functions that hash and compare it are built from the registry's
    // rtti policy.
    struct foreign_hash {
        std::size_t (*fn)(type_id);

        auto operator()(type_id type) const -> std::size_t {
            return fn(type);
        }
    };

    struct foreign_equal {
        bool (*fn)(type_id, type_id);

        auto operator()(type_id a, type_id b) const -> bool {
            return fn(a, b);
        }
    };

    using foreign_class_map =
        std::unordered_map<type_id, class_*, foreign_hash, foreign_equal>;

    // The classes of another registry, in which parameters of this registry's
    // methods dispatch, read from its class_infos.
    struct foreign_registry {
        detail::static_list<detail::class_info>* host;
        std::unique_ptr<generic_compiler> lattice;
        foreign_class_map classes;
    };

    // An entry in the v-table of another registry, filled for one of this
    // registry's methods.
    struct foreign_write {
        detail::word* entry;
        // The class, in the trace.
        const class_* cls;
        struct method* method;
        std::size_t dim, group;
        detail::word value;
    };

    struct slot_choice {
        std::size_t slot, cost;
    };

    template<class Classes>
    static auto pick_slot(
        const Classes& cone, const boost::dynamic_bitset<>& unavailable)
        -> slot_choice;

    struct overrider {
        detail::overrider_info* info = nullptr;
        const overrider* next = nullptr;
        // The `next` of each cell, when it is not the same in all of them.
        std::vector<const overrider*> next_table;
        // The distance from the dispatch table to `next_table` in the
        // dispatch data.
        std::ptrdiff_t next_offset = 0;
        std::vector<class_*> vp;
        class_* covariant_return_type = nullptr;
        void (*pf)();
        std::size_t method_index, spec_index;
    };

    using bitvec = boost::dynamic_bitset<>;

    struct group {
        std::vector<class_*> classes;
        bool has_concrete_classes{false};
    };

    using group_map = std::map<bitvec, group>;

    struct method_report {
        std::size_t cells = 0;
        std::size_t not_implemented = 0;
        std::size_t ambiguous = 0;
    };

    struct report : method_report {};

    static void accumulate(const method_report& partial, report& total);

    struct method {
        std::size_t index;
        // All method_info instances for this logical method, one per module
        // that instantiated the method's `fn`. `info` is one of these. Used to
        // propagate slots_strides to every copy after the dispatch table is
        // built.
        std::vector<detail::method_info*> infos;
        std::vector<class_*> vp;
        class_* covariant_return_type = nullptr;
        std::vector<overrider> overriders;
        std::vector<std::size_t> slots;
        std::vector<std::size_t> strides;
        std::vector<const overrider*> dispatch_table;
        // dominates[i][j]: overrider i is more specific than overrider j.
        std::vector<bitvec> dominates;
        // following two are dummies, when converting to a function pointer, we will
        // get the corresponding pointer from method_info
        overrider not_implemented;
        overrider ambiguous;
        vptr_type gv_dispatch_table = nullptr;
        auto arity() const {
            return vp.size();
        }
        method_report report;
    };

    const method* operator[](const detail::method_info& info) const {
        auto iter = std::find_if(
            methods.begin(), methods.end(), [&info](const method& m) {
                return std::find(m.infos.begin(), m.infos.end(), &info) !=
                    m.infos.end();
            });

        if (iter != methods.end()) {
            return &*iter;
        }

        return nullptr;
    }

    // A class_ is referred to by address - from class_map, from the other
    // class_ objects, from methods and overriders - so `classes` never
    // reallocates: augment_classes() counts the classes, and reserves room for
    // exactly that many, before the first emplace_back.
    std::vector<class_> classes;

    // The classes, numbered so that the cone of a class is mostly a range
    // of them (see number_classes). Never reallocates either: the cones
    // point into it.
    std::vector<class_*> preorder;

    // What a policy's `initialize` sees for each class (the InitializeClass
    // blueprint): the type ids of one class_info, and the v-table pointer
    // that initialize() is about to install for the class. `vptr()` is the
    // value staged in the class_, not what the class_info's static_vptr
    // holds - that is still the previous v-table, and stays so until every
    // policy has succeeded. `static_vptr()` is the address that will receive
    // it, for the policies that store pointers to v-table pointers
    // (indirect_vptr): the one thing here that is stable across
    // re-initializations.
    struct class_view {
        const detail::class_info* ci;
        const class_* cls;

        auto type_id_begin() const {
            return ci->type_id_begin();
        }

        auto type_id_end() const {
            return ci->type_id_end();
        }

        auto vptr() const -> vptr_type {
            return cls->vptr;
        }

        auto static_vptr() const -> const vptr_type* {
            return ci->static_vptr;
        }
    };

    class const_class_iterator {
      public:
        // The view is made on the fly, so `operator->` has nothing to point
        // at; it returns one of these, which points at the view it carries.
        // The proxy lives until the end of the full expression, which is as
        // long as a policy needs it: `vptr()` and `static_vptr()` return
        // values.
        struct arrow_proxy {
            class_view view;

            auto operator->() const -> const class_view* {
                return &view;
            }
        };

        // Input, not forward: `reference` is `class_view`, a prvalue made on
        // the fly, so two iterators at the same position hand out views at
        // different addresses. That fails the forward-iterator requirement
        // that `reference` be a real reference - libstdc++ says so outright
        // under _GLIBCXX_CONCEPT_CHECKS - and the multipass guarantee with it.
        // Everything a policy needs (`++`, `!=`, `*`, `std::distance`) is an
        // input-iterator operation.
        using iterator_category = std::input_iterator_tag;
        using value_type = class_view;
        using difference_type = std::ptrdiff_t;
        using pointer = arrow_proxy;
        using reference = class_view;

        const_class_iterator() = default;

        const_class_iterator(
            std::vector<class_>::const_iterator class_iter,
            std::vector<class_>::const_iterator class_end) :
            class_iter_(class_iter), class_end_(class_end) {
            if (class_iter_ != class_end_) {
                ci_iter_ = class_iter_->ci.begin();
                advance_to_valid();
            }
        }
        auto operator*() const -> class_view {
            return {*ci_iter_, &*class_iter_};
        }

        auto operator->() const -> arrow_proxy {
            return {**this};
        }

        auto operator++() -> const_class_iterator& {
            ++ci_iter_;
            advance_to_valid();

            return *this;
        }

        auto operator++(int) -> const_class_iterator {
            const_class_iterator tmp = *this;
            ++(*this);

            return tmp;
        }

        auto operator==(const const_class_iterator& other) const -> bool {
            if (class_iter_ != other.class_iter_) {
                return false;
            }
            if (class_iter_ == class_end_) {
                return true;
            }

            return ci_iter_ == other.ci_iter_;
        }

        auto operator!=(const const_class_iterator& other) const -> bool {
            return !(*this == other);
        }

      private:
        void advance_to_valid() {
            while (
                class_iter_ != class_end_ &&
                ci_iter_ == class_iter_->ci.end()) {
                ++class_iter_;
                if (class_iter_ != class_end_) {
                    ci_iter_ = class_iter_->ci.begin();
                }
            }
        }

        std::vector<class_>::const_iterator class_iter_;
        std::vector<class_>::const_iterator class_end_;
        std::vector<detail::class_info*>::const_iterator ci_iter_;
    };

    auto classes_begin() const {
        return const_class_iterator(classes.begin(), classes.end());
    }

    auto classes_end() const {
        return const_class_iterator(classes.end(), classes.end());
    }

    // The record of a method's virtual parameter, if it dispatches in another
    // registry.
    static auto foreign_parameter_of(
        const detail::method_info& info, std::size_t param)
        -> const detail::foreign_parameter_info* {
        for (auto iter = info.foreign_begin; iter != info.foreign_end; ++iter) {
            if (iter->param == param) {
                return iter;
            }
        }

        return nullptr;
    }

    // The class records of the registry a foreign parameter dispatches in:
    // those it read when it was last initialized, each stamped with its
    // generation. A record registered since is not stamped, and one
    // unregistered since is missing from the count. Either way, the lattice
    // this registry would build is not the one the v-tables were built from.
    static auto foreign_classes_changed(
        const detail::foreign_parameter_info& param) -> bool {
        std::size_t count = 0;

        for (auto& ci : *param.host_classes) {
            if (ci.generation != param.generation) {
                return true;
            }

            ++count;
        }

        return count != param.class_record_count;
    }

    // The classes of the registry a foreign parameter dispatches in, read
    // once. That registry has been initialized: it checked its records, and
    // resolved their type ids. They have not changed since: see
    // foreign_classes_changed().
    auto foreign_classes(const detail::foreign_parameter_info& param)
        -> foreign_class_map& {
        for (auto& registry : foreign_registries) {
            if (registry.host == param.host_classes) {
                return registry.classes;
            }
        }

        foreign_registries.push_back(
            {param.host_classes, std::make_unique<generic_compiler>(),
                foreign_class_map(
                    0, foreign_hash{param.type_index_hash},
                    foreign_equal{param.type_index_equal})});
        auto& map = foreign_registries.back().classes;
        auto& lattice = *foreign_registries.back().lattice;

        // As in augment_classes(): count the classes first, because `classes`
        // must not reallocate.
        for (auto& ci : *param.host_classes) {
            map.try_emplace(ci.type, nullptr);
        }

        lattice.classes.reserve(map.size());

        for (auto& ci : *param.host_classes) {
            auto& cls = map[ci.type];

            if (!cls) {
                cls = &lattice.classes.emplace_back();
                cls->foreign_name = param.type_name;
            }

            cls->ci.push_back(&ci);
        }

        for (auto& ci : *param.host_classes) {
            auto cls = map[ci.type];

            for (auto base = ci.first_base; base != ci.last_base; ++base) {
                auto iter = map.find(*base);
                BOOST_ASSERT(iter != map.end());

                if (iter->second != cls) {
                    cls->declared_bases.push_back(iter->second);
                }
            }
        }

        lattice.link_classes();

        return map;
    }

    // The class of a foreign parameter, in a method or an overrider.
    auto foreign_class(
        const detail::foreign_parameter_info& param, type_id type) -> class_* {
        auto& map = foreign_classes(param);
        auto iter = map.find(type);

        if (iter == map.end()) {
            param.missing_class(type);
        }

        return iter->second;
    }

    void link_classes();
    void calculate_ancestors(class_& cls);
    void number_classes();
    void number_class(class_& cls);

    // Referred to by address, like `classes`; augment_methods() reserves room
    // for every method_info.
    std::vector<method> methods;
    // Referred to by address too; augment_foreign_parameters() reserves room
    // for every foreign_parameter_info.
    std::vector<foreign_parameter> foreign_parameters;
    std::vector<foreign_write> foreign_writes;
    std::vector<foreign_registry> foreign_registries;
    std::size_t class_mark = 0;
    bool compilation_done = false;
};

// Choose the slot for a new parameter of a class. `cone` holds the class and
// every class deriving from it; `unavailable` is the union of their
// `used_slots`. The cost of a slot is the number of entries it adds to the
// cone's v-tables: none inside a v-table's range (a hole gets filled), one per
// slot of growth beyond either end, one for a class that has no v-table yet.
// The cheapest free slot wins, the lowest on ties.
//
// Each v-table contributes a cost that is flat inside its range and grows by
// one per slot away from it, so the sum is swept from slot 0 upwards: moving
// to the next slot adds one per range already ended and removes one per range
// not yet started.
template<class Classes>
auto generic_compiler::pick_slot(
    const Classes& cone, const boost::dynamic_bitset<>& unavailable)
    -> slot_choice {
    // Slot `slots` is beyond every v-table, hence always free.
    const auto slots = unavailable.size();
    std::vector<std::size_t> starting_at(slots), ending_at(slots);
    std::size_t ranges = 0, cost = 0;

    for (auto cls : cone) {
        const auto& used = cls->used_slots;

        if (used.empty()) {
            // A one-entry v-table, wherever the slot lands.
            ++cost;
            continue;
        }

        auto first = used.find_first();
        BOOST_ASSERT(first != boost::dynamic_bitset<>::npos);
        BOOST_ASSERT(used.size() <= slots);
        ++starting_at[first];
        ++ending_at[used.size() - 1];
        ++ranges;
        cost += first; // the distance from slot 0
    }

    slot_choice best{0, std::numeric_limits<std::size_t>::max()};
    std::size_t started = 0, ended = 0;

    for (std::size_t slot = 0;; ++slot) {
        if (is_free(unavailable, slot) && cost < best.cost) {
            best = {slot, cost};
        }

        if (slot == slots) {
            return best;
        }

        started += starting_at[slot];
        ended += ending_at[slot];
        cost = cost + ended - (ranges - started);
    }
}

template<class Compiler>
struct trace_stream {
    bool on = false;
    std::size_t indentation_level{0};

    auto operator++() -> trace_stream& {
        if constexpr (Compiler::has_trace) {
            if (on) {
                for (std::size_t i = 0; i < indentation_level; ++i) {
                    Compiler::Registry::output::stream() << "  ";
                }
            }
        }

        return *this;
    }

    struct indent {
        trace_stream& trace;
        int by;

        explicit indent(trace_stream& trace, int by = 2) :
            trace(trace), by(by) {
            trace.indentation_level += by;
        }

        ~indent() {
            trace.indentation_level -= by;
        }
    };
};

struct rflush {
    std::size_t width;
    std::size_t value;
    explicit rflush(std::size_t width, std::size_t value) :
        width(width), value(value) {
    }
};

struct type_name {
    type_name(type_id type) : type(type) {
    }
    type_id type;
};

// Write to the trace through a function of another registry.
template<class Compiler, typename Fn>
void write_erased(trace_stream<Compiler>& tr, Fn fn) {
    if constexpr (Compiler::has_trace) {
        if (!tr.on) {
            return;
        }

        erased_ostream os{
            [](void* context, std::string_view text) {
                *static_cast<trace_stream<Compiler>*>(context) << text;
            },
            &tr
        };
        fn(os);
    }
}

template<class Compiler>
auto operator<<(trace_stream<Compiler>& tr, const generic_compiler::class_& cls)
    -> trace_stream<Compiler>& {
    if constexpr (Compiler::has_trace) {
        if (cls.is_foreign()) {
            write_erased(tr, [&cls](erased_ostream& os) {
                cls.foreign_name(cls.ci[0]->type, os);
            });
        } else {
            tr << type_name(cls.ci[0]->type);
        }
    }

    return tr;
}

template<class Compiler, template<typename...> class Container, typename... T>
auto operator<<(
    trace_stream<Compiler>& tr,
    [[maybe_unused]] Container<generic_compiler::class_*, T...>& classes)
    -> trace_stream<Compiler>& {
    if constexpr (Compiler::has_trace) {
        tr << "(";
        const char* sep = "";
        for (auto cls : classes) {
            tr << sep << *cls;
            sep = ", ";
        }

        tr << ")";
    }

    return tr;
}

struct spec_name {
    spec_name(
        const detail::generic_compiler::method& method,
        const detail::generic_compiler::overrider* def) :
        method(method), def(def) {
    }
    const detail::generic_compiler::method& method;
    const detail::generic_compiler::overrider* def;
};

template<class Compiler>
auto operator<<(trace_stream<Compiler>& tr, const spec_name& sn)
    -> trace_stream<Compiler>& {
    if (sn.def == &sn.method.not_implemented) {
        tr << "not implemented";
    } else if (sn.def == &sn.method.ambiguous) {
        tr << "ambiguous";
    } else {
        tr << type_name(sn.def->info->type);
    }

    return tr;
}

template<typename Iterator>
struct range {
    range(Iterator first, Iterator last) : first(first), last(last) {
    }

    Iterator first, last;

    auto begin() const -> Iterator {
        return first;
    }

    auto end() const -> Iterator {
        return last;
    }
};

template<class Compiler, typename T, typename F>
auto write_range(trace_stream<Compiler>& tr, range<T> range, F fn) -> auto& {
    if constexpr (Compiler::has_trace) {
        if (tr.on) {
            tr << "(";
            const char* sep = "";
            for (auto value : range) {
                tr << sep << fn(value);
                sep = ", ";
            }

            tr << ")";
        }
    }

    return tr;
}

template<class Compiler, typename T>
auto operator<<(trace_stream<Compiler>& tr, const T& value) -> auto& {
    if constexpr (Compiler::has_trace) {
        if (tr.on) {
            Compiler::Registry::output::stream() << value;
        }
    }

    return tr;
}

template<class Compiler>
auto operator<<(trace_stream<Compiler>& tr, const rflush& rf) -> auto& {
    if constexpr (Compiler::has_trace) {
        if (tr.on) {
            std::size_t digits = 1;
            auto tmp = rf.value / 10;

            while (tmp) {
                ++digits;
                tmp /= 10;
            }

            while (digits < rf.width) {
                tr << " ";
                ++digits;
            }

            tr << rf.value;
        }
    }

    return tr;
}

template<class Compiler>
auto operator<<(trace_stream<Compiler>& tr, const boost::dynamic_bitset<>& bits)
    -> auto& {
    if constexpr (Compiler::has_trace) {
        if (tr.on) {
            auto i = bits.size();
            while (i != 0) {
                --i;
                Compiler::Registry::output::stream() << bits[i];
            }
        }
    }

    return tr;
}

template<class Compiler>
auto operator<<(trace_stream<Compiler>& tr, const range<type_id*>& tips)
    -> auto& {
    return write_range(tr, tips, [](auto tip) { return type_name(tip); });
}

template<class Compiler, typename T>
auto operator<<(trace_stream<Compiler>& tr, const range<T>& range) -> auto& {
    return write_range(tr, range, [](auto value) { return value; });
}

struct parameter_name {
    const generic_compiler::parameter& param;
};

template<class Compiler>
auto operator<<(trace_stream<Compiler>& tr, generic_compiler::cone_range cone)
    -> auto& {
    return write_range(
        tr, range{cone.begin(), cone.end()},
        [](const generic_compiler::class_* cls)
            -> const generic_compiler::class_& { return *cls; });
}

template<class Compiler>
auto operator<<(trace_stream<Compiler>& tr, const type_name& manip) -> auto& {
    if constexpr (Compiler::has_trace) {
        Compiler::Registry::rtti::type_name(manip.type, tr);
    }

    return tr;
}

// The method of a parameter of another registry's method is named by that
// registry: its type_id is meaningful only to its rtti policy.
template<class Compiler>
auto operator<<(trace_stream<Compiler>& tr, const parameter_name& manip)
    -> auto& {
    if constexpr (Compiler::has_trace) {
        if (manip.param.method) {
            tr << type_name(manip.param.method->infos[0]->method_type_id);
        } else {
            write_erased(tr, manip.param.foreign->method_name);
        }

        tr << " parameter " << manip.param.param;
    }

    return tr;
}
} // namespace detail

// Definition of the nested template struct outside the registry class
template<class... Policies>
template<class... Options>
struct registry<Policies...>::compiler : detail::generic_compiler {
    using type_index_type = decltype(rtti::type_index(0));

    typename detail::aggregate_reports<mp11::mp_list<report>, policy_list>::type
        report;

    std::unordered_map<type_index_type, class_*> class_map;

    using Registry = registry;

    compiler(Options... opts);

    auto compile();
    void initialize();
    void install_global_tables();

    void augment_classes();
    void augment_methods();
    void augment_foreign_parameters();
    void trace_unfilled_entry(
        class_& cls, std::size_t slot, const detail::word* address);
    void assign_slots();
    void assign_tree_slots(class_& cls, std::size_t base_slot) const;
    void assign_slots(class_& cls) const;
    void build_dispatch_tables();
    void build_dispatch_table(
        method& m, std::size_t dim,
        std::vector<group_map>::const_iterator group, const bitvec& candidates,
        bool concrete) const;
    void write_global_data();
    void commit_global_data(
        std::vector<detail::word>& new_dispatch_data) noexcept;
    void print(const method_report& report) const;
    void print_slots();
    static auto select_overrider(
        const method& m, const bitvec& candidates, bool& ambiguous)
        -> const overrider*;
    static auto is_more_specific(const overrider* a, const overrider* b)
        -> bool;
    static auto is_base(const overrider* a, const overrider* b) -> bool;

    std::tuple<Options...> options;

    template<class Option>
    static constexpr bool has_option =
        mp11::mp_contains<mp11::mp_list<Options...>, Option>::value;

    static constexpr bool has_trace = has_option<trace>;
    static constexpr bool has_n2216 = has_option<n2216>;

    mutable detail::trace_stream<compiler> tr;
    using indent = typename detail::trace_stream<compiler>::indent;
};

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::install_global_tables() {
    if (!compilation_done) {
        abort(); // LCOV_EXCL_LINE
    }

    // Report before installing, not after. Everything printed here is
    // compiler-local - the report gathered during compile(), the slot
    // assignment, the class lattices - so none of it needs the new tables to
    // be in place; and all of it can throw, through the user-supplied `output`
    // policy, or out of the containers print_slots() builds. Run after
    // write_global_data() it would throw past the commit, leaving the new
    // tables installed while initialize() never reaches
    // `st.initialized = true` - a state the exception-safety contract does not
    // describe, and one that makes the next call abort with `not_initialized`
    // under runtime_checks. Before it, a throw is just another failure the
    // transaction rolls back.
    print(report);
    print_slots();
    ++tr << "Finished\n";

    write_global_data();
}

template<class... Policies>
template<class... Options>
auto registry<Policies...>::compiler<Options...>::compile() {
    augment_classes();
    augment_methods();
    assign_slots();
    build_dispatch_tables();

    compilation_done = true;

    return report;
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::initialize() {
    // Clear the flag up front, and set it only once everything has succeeded.
    // A run that throws leaves the dispatch state exactly as the call found it
    // (see write_global_data()) - which is not the same as a working one: if a
    // finalize() came in between, what the call found was already torn down,
    // the classes' static_vptrs still set and the dispatch data cleared.
    // Either way it is not marked initialized:
    // those tables do not reflect the registrations that prompted the call,
    // and after a dlclose (the documented re-initialize flow) they may point
    // into unloaded code, so require_initialized() must keep refusing to
    // dispatch until an initialize() succeeds.
    registry<Policies...>::static_::st.initialized = false;
    compile();
    install_global_tables();
    registry<Policies...>::static_::st.initialized = true;
}

#ifdef _MSC_VER
namespace detail {

template<bool HasTrace, typename T>
struct msvc_tuple_get;

template<typename T>
struct msvc_tuple_get<true, T> {
    template<class Tuple>
    static decltype(auto) fn(const Tuple& t) {
        return std::get<T>(t);
    }
};

template<typename T>
struct msvc_tuple_get<false, T> {
    template<class Tuple>
    static decltype(auto) fn(const Tuple&) {
        return T();
    }
};
} // namespace detail
#endif

template<class... Policies>
template<class... Options>
registry<Policies...>::compiler<Options...>::compiler(Options... opts) :
    options(std::forward<Options>(opts)...) {
    if constexpr (has_trace) {
#ifdef _MSC_VER
        tr.on = detail::msvc_tuple_get<has_trace, trace>::fn(options).on;
#else
        // Even with the constexpr has_trace guard, msvc errors on this.
        tr.on = std::get<trace>(options).on;
#endif
    }
}

inline void detail::generic_compiler::calculate_ancestors(class_& cls) {
    if (cls.ancestors_done) {
        return;
    }

    // Set before recursing. Inheritance cannot cycle, so this only guards
    // against a malformed set of records.
    cls.ancestors_done = true;

    // Complete every declared base first, so that merging them below sees
    // their full closure. Recursing bumps `class_mark`, hence the fresh mark
    // afterwards.
    for (auto base : cls.declared_bases) {
        calculate_ancestors(*base);
    }

    auto mark = ++class_mark;

    for (auto base : cls.declared_bases) {
        if (base->mark != mark) {
            base->mark = mark;
            cls.ancestors.push_back(base);
        }

        for (auto base_base : base->ancestors) {
            if (base_base->mark != mark) {
                base_base->mark = mark;
                cls.ancestors.push_back(base_base);
            }
        }
    }

    cls.declared_bases.clear();
    cls.declared_bases.shrink_to_fit();
}

// The part of augment_classes() that needs no rtti policy: from the bases the
// records declare to the closures, the direct bases and the numbering.
inline void detail::generic_compiler::link_classes() {
    // `declared_bases` now holds whatever the records said - direct bases,
    // ancestors, or a mixture, with duplicates. Turn that into the transitive
    // closure. This is done here rather than while reading the records because
    // a record's bases are only as informative as the records already seen: a
    // class registered before its own bases would otherwise be left with a
    // short list. That matters beyond `ancestors` itself, because the
    // direct-base derivation below sorts on its size.

    for (auto& rtc : classes) {
        calculate_ancestors(rtc);
    }

    for (auto& rtc : classes) {
        // Sort base classes by number of transitive bases. This ensures that a
        // base class is never preceded by one if its own base classes.
        std::sort(
            rtc.ancestors.begin(), rtc.ancestors.end(), [](auto a, auto b) {
                return a->ancestors.size() > b->ancestors.size();
            });
        auto mark = ++class_mark;

        // Collect the direct base classes. The first base is certainly a
        // direct one. Remove *its* bases from the candidates, by marking
        // them. Continue with the next base that is not marked. It is the
        // next direct base. And so on...

        for (auto rtb : rtc.ancestors) {
            if (rtb->mark == mark) {
                continue;
            }

            rtc.direct_bases.push_back(rtb);

            for (auto rtbb : rtb->ancestors) {
                rtbb->mark = mark;
            }
        }
    }

    // From here on only the number of bases matters (assign_slots orders the
    // classes by it). Release the lists before building the other closure, so
    // that the two are never held at once.
    for (auto& rtc : classes) {
        rtc.ancestor_count = rtc.ancestors.size();
        std::vector<class_*>().swap(rtc.ancestors);

        for (auto rtb : rtc.direct_bases) {
            rtb->direct_derived.push_back(&rtc);
        }
    }

    number_classes();
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::augment_classes() {
    using namespace detail;

    // scope
    {
        ++tr << "Static class info:\n";

        // The standard does not guarantee that there is exactly one
        // type_info object per class. However, it guarantees that the
        // type_index for a class has a unique value.
        //
        // `classes` must not reallocate, so count the classes before creating
        // any. The class_infos are no bound worth reserving for: there is one
        // per class listed in a registration, and `use_classes<D, B>` lists
        // `B` as well as `D`.
        for (auto& cr : registry::static_::st.classes) {
            if constexpr (has_deferred_static_rtti) {
                static_cast<deferred_class_info&>(cr).resolve_type_ids();
            }

            class_map.try_emplace(rtti::type_index(cr.type), nullptr);
        }

        classes.reserve(class_map.size());

        for (auto& cr : registry::static_::st.classes) {
            {
                indent _(tr);
                ++tr << type_name(cr.type) << ": "
                     << range{cr.first_base, cr.last_base}
                     << ", type = " << cr.type << ", &vptr = " << cr.static_vptr
                     << "\n";
            }

            auto& rtc = class_map[rtti::type_index(cr.type)];

            if (rtc == nullptr) {
                BOOST_ASSERT(classes.size() < classes.capacity());
                rtc = &classes.emplace_back();
            }

            // Retain one class_info per (type, static_vptr) pair, not per
            // type. Under hidden visibility a class' type_id can unify
            // across modules while Registry::static_vptr<Class> does not
            // (each module has its own COMDAT copy), so the shared class
            // list legitimately holds several class_info entries for the
            // same class. write_global_data() patches every retained
            // entry's static_vptr; dropping the extras on type alone would
            // leave other modules' static_vptr null. Two entries are true
            // duplicates only when writing through either has the same
            // effect.
            bool duplicate = false;

            for (auto ci : rtc->ci) {
                if (rtti::type_index(ci->type) == rtti::type_index(cr.type) &&
                    ci->static_vptr == cr.static_vptr) {
                    duplicate = true;
                    break;
                }
            }

            if (!duplicate) {
                rtc->ci.push_back(&cr);
            }
        }
    }

    // All known classes now have exactly one associated class_* in the
    // map. Collect the bases.

    for (auto& cr : registry::static_::st.classes) {
        auto rtc = class_map[rtti::type_index(cr.type)];

        for (auto& base : range{cr.first_base, cr.last_base}) {
            auto rtb = class_map[rtti::type_index(base)];

            if (!rtb) {
                missing_class error;
                error.type = base;

                if constexpr (has_error_handler) {
                    error_handler::error(error);
                }

                abort(); // LCOV_EXCL_LINE
            }

            if (rtc != rtb) {
                // At compile time we collected the class as its own
                // improper base, as per std::is_base_of. Eliminate that.
                rtc->declared_bases.push_back(rtb);
            }
        }
    }

    link_classes();

    if constexpr (has_trace) {
        ++tr << "Inheritance lattice:\n";

        for (auto& rtc : classes) {
            indent _2(tr);
            ++tr << rtc << "\n";

            {
                indent _3(tr);
                ++tr << "bases:      " << rtc.direct_bases << "\n";
                ++tr << "derived:    " << rtc.direct_derived << "\n";
                ++tr << "cone:       " << rtc.cone() << "\n";
            }
        }
    }
}

// Number the classes in depth-first preorder, each under its first direct
// base only - the deepest one (see augment_classes). The classes numbered
// under a class then form a range of `preorder`, starting with the class
// itself, and that range is its cone, unless multiple inheritance makes the
// cone reach a class numbered under another of its bases. In a tree that never
// happens: a cone is two pointers, and `is_base_of` two comparisons.
inline void detail::generic_compiler::number_classes() {
    preorder.reserve(classes.size());

    for (auto& cls : classes) {
        if (cls.direct_bases.empty()) {
            number_class(cls);
        }
    }

    BOOST_ASSERT(preorder.size() == classes.size());

    // A cone is its range if no class in the range derives a class outside of
    // it: then nothing outside can be reached, and everything in the range
    // derives from the class. So, for every class, find the lowest and highest
    // number of a class derived directly from it, or from a class numbered
    // under it. In reverse preorder, those are done before the class.
    std::vector<std::pair<std::size_t, std::size_t>> reach(preorder.size());
    std::vector<class_*> todo;

    for (auto i = preorder.size(); i-- > 0;) {
        auto& cls = *preorder[i];
        auto lo = i, hi = i;

        for (auto derived : cls.direct_derived) {
            lo = (std::min)(lo, derived->pre);
            hi = (std::max)(hi, derived->pre);

            if (derived->direct_bases[0] == &cls) {
                lo = (std::min)(lo, reach[derived->pre].first);
                hi = (std::max)(hi, reach[derived->pre].second);
            }
        }

        reach[i] = {lo, hi};

        if (lo == i && hi < i + cls.cone().size()) {
            continue;
        }

        // Collect the cone the long way, and sort it for `is_base_of`.
        auto mark = ++class_mark;
        cls.mark = mark;
        todo.push_back(&cls);

        while (!todo.empty()) {
            auto descendant = todo.back();
            todo.pop_back();
            cls.split_cone.push_back(descendant);

            for (auto derived : descendant->direct_derived) {
                if (derived->mark != mark) {
                    derived->mark = mark;
                    todo.push_back(derived);
                }
            }
        }

        std::sort(
            cls.split_cone.begin(), cls.split_cone.end(),
            [](const class_* a, const class_* b) { return a->pre < b->pre; });
        cls.split_cone.shrink_to_fit();
        cls.cone_first = cls.split_cone.data();
        cls.cone_last = cls.cone_first + cls.split_cone.size();
    }
}

inline void detail::generic_compiler::number_class(class_& cls) {
    cls.pre = preorder.size();
    preorder.push_back(&cls);

    for (auto derived : cls.direct_derived) {
        if (derived->direct_bases[0] == &cls) {
            number_class(*derived);
        }
    }

    cls.cone_first = preorder.data() + cls.pre;
    cls.cone_last = preorder.data() + preorder.size();
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::augment_methods() {
    using namespace policies;
    using namespace detail;

    // Resolve deferred type ids first so consolidation keys are correct.
    // Overriders must be resolved here too (not only in the per-overrider
    // loop below) because the cross-module overrider dedup key uses their
    // type ids.
    if constexpr (has_deferred_static_rtti) {
        for (auto& meth_info : registry::static_::st.methods) {
            static_cast<deferred_method_info&>(meth_info).resolve_type_ids();
            for (auto& spec : meth_info.overriders) {
                static_cast<deferred_overrider_info&>(spec).resolve_type_ids();
            }
        }
    }

    // Group method copies across modules (DLL boundaries) by type_index.
    // The "local" entry is the first one we encounter — the method_info that
    // lives in the module performing initialize(). It owns the compiler's
    // working state for that method; the others get their slots_strides
    // copied from it later.
    std::map<type_index_type, method*> method_map;
    methods.reserve(registry::static_::st.methods.size());

    for (auto& info : registry::static_::st.methods) {
        auto key = rtti::type_index(info.method_type_id);
        auto [iter, inserted] = method_map.try_emplace(key, nullptr);

        if (inserted) {
            BOOST_ASSERT(methods.size() < methods.capacity());
            methods.emplace_back();
            iter->second = &methods.back();
        }

        iter->second->infos.push_back(&info);
    }

    std::size_t method_index = 0;

    ++tr << "Methods:\n";
    indent _(tr);

    for (auto& method : methods) {
        method.index = method_index++;
        auto first_info = method.infos[0];
        BOOST_ASSERT(first_info);
        // Every info in method.infos was grouped here because it shares the
        // same method_type_id (see method_map above). Under a well-behaved
        // RTTI policy that key is injective per method, so all of them
        // describe the very same method and must agree on arity. A custom
        // RTTI policy that returns a shared sentinel id for unregistered
        // types (e.g. a fixed value for every non-polymorphic type) can
        // break that assumption and silently merge distinct methods; catch
        // it here instead of corrupting slots_strides downstream.
        for (auto info : method.infos) {
            (void)info; // unused when BOOST_ASSERT compiles out (NDEBUG)
            BOOST_ASSERT(info->arity() == first_info->arity());
        }
        auto arity = first_info->arity();
        method.vp.reserve(arity);
        method.slots.resize(arity);

        // A parameter that dispatches in another registry was prepared by that
        // registry's initialize(), which must have run since every module's
        // copy of the method registered it.
        for (auto info : method.infos) {
            for (auto& param : range{info->foreign_begin, info->foreign_end}) {
                if (param.generation == 0 ||
                    param.generation != *param.host_generation ||
                    foreign_classes_changed(param)) {
                    ++tr << "registry of parameter #" << param.param
                         << " not initialized, or not since its classes "
                            "changed\n";

                    if constexpr (has_error_handler) {
                        parameter_registry_not_initialized error;
                        error.method = info->method_type_id;
                        error.param = param.param;
                        error_handler::error(error);
                    }

                    abort(); // LCOV_EXCL_LINE
                }
            }
        }

        // Build the virtual-parameter classes once, from the local
        // method_info. All copies describe the same method, so any one of them
        // yields the same vp list.
        {
            std::size_t param_index = 0;

            for (auto ti : range{first_info->vp_begin, first_info->vp_end}) {
                if (auto param =
                        foreign_parameter_of(*first_info, param_index)) {
                    // A class of the parameter's registry, which allocated
                    // the slot.
                    method.slots[param_index] = param->slot;
                    method.vp.push_back(
                        foreign_class(*param, param->vp_type()));
                    ++param_index;

                    continue;
                }

                auto class_ = class_map[rtti::type_index(ti)];
                if (!class_) {
                    ++tr << "unknown class " << ti << "(" << type_name(ti)
                         << ") for parameter #" << (param_index + 1) << "\n";
                    missing_class error;
                    error.type = ti;

                    if constexpr (has_error_handler) {
                        error_handler::error(error);
                    }

                    abort(); // LCOV_EXCL_LINE
                }

                method.vp.push_back(class_);
                ++param_index;
            }
        }

        ++tr << type_name(first_info->method_type_id) << " " << method.vp
             << "\n";
        indent _(tr);

        for (
            auto& param :
            range{first_info->foreign_begin, first_info->foreign_end}) {
            ++tr << "parameter " << param.param
                 << " dispatches in another registry: slot " << param.slot
                 << ", allocated at generation " << param.generation << "\n";
        }

        if (rtti::type_index(first_info->return_type_id) !=
            rtti::type_index(rtti::template static_type<void>())) {
            auto covariant_return_iter =
                class_map.find(rtti::type_index(first_info->return_type_id));

            if (covariant_return_iter != class_map.end()) {
                method.covariant_return_type = covariant_return_iter->second;
            }
        }

        // Collect overriders from every module copy of this method, deduping
        // by *logical* identity rather than pointer identity - but only for
        // overriders declared inline_. The same overrider, defined in a
        // header and registered by two or more state-sharing modules (e.g.
        // an exe and a DLL), appears once per module as a distinct
        // overrider_info object - different address, and a different `pf`
        // (each module compiles its own copy of the function) - but they
        // share the same function type id and the same virtual-parameter
        // type ids. Keeping every copy would make each dispatch cell they
        // fill ambiguous, because is_more_specific() reports "not more
        // specific" both ways for identical vp lists.
        //
        // A NON-inline overrider with the same signature must never be
        // merged, even if it happens to match: BOOST_OPENMETHOD_OVERRIDE
        // (non-inline) keys one explicit specialization per signature, so
        // writing it twice in one translation unit is a redefinition error,
        // and defining it identically in more than one TU (as required for
        // it to appear "duplicated" in the first place) is an ODR violation
        // for a non-inline function - i.e. the situation this dedup exists
        // to handle can only arise legitimately for `inline` overriders (see
        // BOOST_OPENMETHOD_INLINE_OVERRIDE, which is the only thing that
        // sets overrider_info::inline_ = true). Two DIFFERENT overriders
        // sharing a signature (e.g. registered directly via
        // method<...>::override<Fn1> and method<...>::override<Fn2>, both
        // non-inline by default) are always genuinely distinct and must
        // remain ambiguous.
        //
        // Overriders are compared by the classes of their virtual parameters,
        // not by type_id: the type_id of a parameter that dispatches in
        // another registry means nothing to this one.
        struct candidate {
            detail::overrider_info* info;
            std::vector<class_*> vp;
        };

        std::vector<candidate> all_specs;
        std::size_t module_index = 0;

        for (auto info : method.infos) {
            indent _(tr);
            ++tr << "module " << module_index++ << "\n";

            for (auto& spec : info->overriders) {
                std::vector<class_*> vp;
                vp.reserve(arity);
                std::size_t param_index = 0;

                for (auto type : range{spec.vp_begin, spec.vp_end}) {
                    if (auto param = foreign_parameter_of(*info, param_index)) {
                        vp.push_back(foreign_class(
                            *param, spec.foreign_type(param_index)));
                        ++param_index;

                        continue;
                    }

                    auto class_ = class_map[rtti::type_index(type)];

                    if (!class_) {
                        indent _(tr);
                        ++tr << "unknown class error for *virtual* parameter #"
                             << (param_index + 1) << "\n";
                        missing_class error;
                        error.type = type;

                        if constexpr (has_error_handler) {
                            error_handler::error(error);
                        }

                        abort(); // LCOV_EXCL_LINE
                    }

                    vp.push_back(class_);
                    ++param_index;
                }

                auto same = [&](const candidate& kept) {
                    return kept.info->inline_ && spec.inline_ &&
                        rtti::type_index(kept.info->type) ==
                        rtti::type_index(spec.type) &&
                        kept.vp == vp;
                };

                if (std::none_of(all_specs.begin(), all_specs.end(), same)) {
                    all_specs.push_back({&spec, std::move(vp)});
                }
            }
        }

        // initialize the function pointer in the synthetic not_implemented
        // overrider
        auto spec_size = all_specs.size();
        method.not_implemented.pf = first_info->not_implemented;
        method.not_implemented.method_index = method.index;
        method.not_implemented.spec_index = spec_size;
        method.ambiguous.pf = first_info->ambiguous;
        method.ambiguous.method_index = method.index;
        method.ambiguous.spec_index = spec_size + 1;

        method.overriders.resize(spec_size);
        auto spec_iter = method.overriders.begin();

        for (auto& spec : all_specs) {
            auto overrider_info = spec.info;
            spec_iter->method_index = method.index;
            spec_iter->spec_index = spec_iter - method.overriders.begin();

            ++tr << type_name(overrider_info->type) << " ("
                 << overrider_info->pf << ")\n";
            spec_iter->info = overrider_info;
            spec_iter->pf = overrider_info->pf;
            spec_iter->vp = std::move(spec.vp);

            if (method.covariant_return_type) {
                auto covariant_return_iter = class_map.find(
                    rtti::type_index(overrider_info->return_type));

                if (covariant_return_iter != class_map.end()) {
                    spec_iter->covariant_return_type =
                        covariant_return_iter->second;
                } else {
                    missing_class error;
                    error.type = overrider_info->return_type;

                    if constexpr (has_error_handler) {
                        error_handler::error(error);
                    }

                    abort(); // LCOV_EXCL_LINE
                }
            }

            ++spec_iter;
        }
    }

    for (auto& method : methods) {
        std::size_t param_index = 0;

        for (auto vp : method.vp) {
            for (auto& overrider : method.overriders) {
                if (overrider.vp[param_index] == vp) {
                    continue;
                }

                if (!vp->is_base_of(overrider.vp[param_index])) {
                    if (vp->is_foreign()) {
                        // Only the parameter's registry can name the classes.
                        foreign_parameter_of(*method.infos[0], param_index)
                            ->missing_base(
                                vp->ci[0]->type,
                                overrider.vp[param_index]->ci[0]->type);
                    }

                    missing_base error;
                    error.base = vp->ci[0]->type;
                    error.derived = overrider.vp[param_index]->ci[0]->type;

                    if constexpr (has_error_handler) {
                        error_handler::error(error);
                    }

                    abort(); // LCOV_EXCL_LINE
                }
            }

            // The registry of a foreign parameter allocated its slot.
            if (!vp->is_foreign()) {
                vp->used_by_vp.push_back(
                    {&method.slots[param_index], &method, param_index,
                        nullptr});
            }

            ++param_index;
        }
    }

    augment_foreign_parameters();
}

// The parameters of other registries' methods that dispatch through this
// registry's v-tables. Each gets a slot in the cone of its class, like a
// parameter of this registry's own methods, but the entries are left empty:
// the method's registry fills them.
template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::augment_foreign_parameters() {
    using namespace detail;

    if (registry::static_::st.foreign_parameters.empty()) {
        return;
    }

    ++tr << "Foreign parameters:\n";
    indent _(tr);

    auto find_class = [this](type_id type) {
        auto iter = class_map.find(rtti::type_index(type));

        if (iter == class_map.end()) {
            ++tr << "unknown class " << type_name(type) << "\n";
            missing_class error;
            error.type = type;

            if constexpr (has_error_handler) {
                error_handler::error(error);
            }

            abort(); // LCOV_EXCL_LINE
        }

        return iter->second;
    };

    foreign_parameters.reserve(registry::static_::st.foreign_parameters.size());

    for (auto& info : registry::static_::st.foreign_parameters) {
        // The same parameter of another copy of the same method.
        auto same = std::find_if(
            foreign_parameters.begin(), foreign_parameters.end(),
            [&info](const foreign_parameter& param) {
                auto other = param.copies.front();

                return other->method_state == info.method_state &&
                    other->param == info.param &&
                    info.same_method(other->method_type(), info.method_type());
            });

        auto& param = same != foreign_parameters.end()
            ? *same
            : foreign_parameters.emplace_back();
        auto is_new = param.copies.empty();
        param.copies.push_back(&info);

        if (is_new) {
            param.vp = find_class(info.vp_type());
            param.vp->used_by_vp.push_back(
                {&param.slot, nullptr, info.param, &info});
        }

        ++tr;
        write_erased(tr, info.method_name);
        tr << " parameter " << info.param << ": " << *param.vp
           << (is_new ? "\n" : " (another copy)\n");
    }
}

// An entry of this registry's v-tables that it leaves empty: a hole, or the
// slot of a parameter of another registry's method, which that registry fills.
template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::trace_unfilled_entry(
    class_& cls, std::size_t slot, const detail::word* address) {
    for (auto& param : foreign_parameters) {
        if (param.slot == slot &&
            (param.vp == &cls || param.vp->is_base_of(&cls))) {
            ++tr << address << " for ";
            write_erased(tr, param.copies.front()->method_name);
            tr << " parameter " << param.copies.front()->param
               << ", filled by its registry\n";

            return;
        }
    }

    ++tr << "empty\n";
}

// Slot allocation. The scheme follows the remarks Steven Watanabe made on the
// previous allocator, recorded in issue #19: pull the slots a class may not
// take from the classes deriving from it, instead of pushing reservations up
// to the bases of its derived classes; propagate a single bit after an
// assignment, not whole bit sets; allocate bases before derived classes; and
// place a slot next to, or inside a hole of, the ranges already allocated,
// rather than at the lowest free number. SLOT_ALLOCATION.md gives the full
// account, and the measurements against the previous allocator.
template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::assign_slots() {
    ++tr << "Allocating slots...\n";

    {
        indent _(tr);

        // A root whose cone holds no class with more than one direct base
        // heads a tree, disjoint from every other cone: a class in two cones
        // would have two direct bases somewhere above it. Trees are the common
        // case, and the cheap one: a class's slots follow its parent's, and
        // every v-table is dense from slot 0, in one walk down the tree. The
        // general algorithm below would produce the same layout at a higher
        // cost; the classes of a tree are marked so that it skips them.
        ++class_mark;

        for (auto& cls : classes) {
            if (cls.direct_bases.empty() &&
                std::none_of(
                    cls.cone().begin(), cls.cone().end(),
                    [](const class_* derived) {
                        return derived->direct_bases.size() > 1;
                    })) {
                assign_tree_slots(cls, 0);
            }
        }

        // The other classes form lattices. Allocate first the classes whose
        // slot must fit into the most v-tables, while those are still alike:
        // the wider a class's cone, the more it costs to find a slot free in
        // all of it once they have grown apart. A base's cone strictly
        // includes its derived classes' cones, so this also puts bases before
        // derived classes. Between unrelated classes with cones of the same
        // size, the deeper one goes first: it has an inherited range to extend
        // and fewer options. The order of registration decides only what is
        // left.
        std::vector<class_*> order;

        for (auto& cls : classes) {
            if (cls.mark != class_mark) {
                order.push_back(&cls);
            }
        }

        std::stable_sort(
            order.begin(), order.end(), [](const class_* a, const class_* b) {
                if (a->cone().size() != b->cone().size()) {
                    return a->cone().size() > b->cone().size();
                }

                return a->ancestor_count > b->ancestor_count;
            });

        for (auto cls : order) {
            assign_slots(*cls);
        }
    }

    ++tr << "Allocating v-tables...\n";

    {
        indent _(tr);

        for (auto& cls : classes) {
            if (cls.used_slots.empty()) {
                // Either a class of a tree, whose v-table assign_tree_slots
                // sized, or a class with no slot in it or its ancestors, which
                // has no v-table.
                continue;
            }

            // Leading unused slots are not stored: the v-table starts at the
            // first slot in use, and the class's v-table pointer is offset
            // back by as much.
            cls.first_slot = cls.used_slots.find_first();
            BOOST_ASSERT(cls.first_slot != boost::dynamic_bitset<>::npos);
            cls.vtbl.resize(cls.used_slots.size() - cls.first_slot);
            ++tr << cls << " vtbl: " << cls.first_slot << "-"
                 << (cls.used_slots.size() - 1) << " slots " << cls.used_slots
                 << "\n";
        }
    }
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::assign_tree_slots(
    class_& cls, std::size_t base_slot) const {
    using namespace detail;

    cls.mark = class_mark;
    auto next_slot = base_slot;

    for (const auto& mp : cls.used_by_vp) {
        ++tr << "in " << cls << " for " << parameter_name{mp} << ": slot "
             << next_slot << "\n";
        *mp.slot = next_slot++;
    }

    // `used_slots` stays empty: the v-table is sized here, and nothing in a
    // lattice ever looks at a class of a tree.
    cls.first_slot = 0;
    cls.vtbl.resize(next_slot);

    for (auto derived : cls.direct_derived) {
        assign_tree_slots(*derived, next_slot);
    }
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::assign_slots(
    class_& cls) const {
    using namespace detail;

    if (cls.used_by_vp.empty()) {
        return;
    }

    // A slot is off limits if any class deriving from `cls` - itself included -
    // already has it in its v-table. That is exactly the set of slots that
    // would collide: two parameters conflict when some class inherits both,
    // and that class is in the cone of each. Nothing else needs tracking, and
    // the order in which classes are allocated cannot affect correctness.
    boost::dynamic_bitset<> unavailable;

    for (auto derived : cls.cone()) {
        merge_into(derived->used_slots, unavailable);
    }

    for (const auto& mp : cls.used_by_vp) {
        auto choice = pick_slot(cls.cone(), unavailable);
        ++tr << "in " << cls << " for " << parameter_name{mp} << ": slot "
             << choice.slot << ", cost " << choice.cost << ", unavailable "
             << unavailable << "\n";
        *mp.slot = choice.slot;
        set_bit(unavailable, choice.slot);

        // One bit, to the whole cone: `cls` is in it.
        for (auto derived : cls.cone()) {
            set_bit(derived->used_slots, choice.slot);
        }
    }
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::build_dispatch_tables() {
    using namespace detail;

    for (auto& m : methods) {
        auto first_info = m.infos[0];
        ++tr << "Building dispatch table for "
             << type_name(first_info->method_type_id) << "\n";
        indent _(tr);

        auto dims = m.arity();

        {
            auto n = m.overriders.size();
            // Sized in place: copying a bitvec into the vector, as
            // `assign(n, bitvec(n))` does, trips a -Warray-bounds false
            // positive in GCC 13 at -O3.
            m.dominates.resize(n);

            for (std::size_t i = 0; i < n; ++i) {
                m.dominates[i].resize(n);

                for (std::size_t j = 0; j < n; ++j) {
                    if (i != j &&
                        is_more_specific(&m.overriders[i], &m.overriders[j])) {
                        m.dominates[i][j] = true;
                    }
                }
            }
        }

        std::vector<group_map> groups;
        groups.resize(dims);

        {
            std::size_t dim = 0;

            for (auto vp : m.vp) {
                auto& dim_group = groups[dim];
                ++tr << "make groups for param #" << dim << ", class " << *vp
                     << "\n";
                indent _(tr);

                bitvec mask(m.overriders.size());

                for (auto arg_class : vp->cone()) {
                    ++tr << "overriders applicable to " << *arg_class << "\n";
                    mask.reset();

                    std::size_t group_index = 0;
                    indent _2(tr);

                    for (auto& spec : m.overriders) {
                        if (spec.vp[dim]->is_base_of(arg_class)) {
                            ++tr << type_name(spec.info->type) << "\n";
                            mask[group_index] = 1;
                        }
                        ++group_index;
                    }

                    auto& group = dim_group[mask];
                    group.classes.push_back(arg_class);
                    group.has_concrete_classes =
                        group.has_concrete_classes || !arg_class->is_abstract();

                    ++tr << "-> mask: " << mask << "\n";
                }

                ++dim;
            }
        }

        {
            std::size_t stride = 1;
            m.strides.reserve(dims - 1);

            for (std::size_t dim = 1; dim < m.arity(); ++dim) {
                stride *= groups[dim - 1].size();
                ++tr << "    stride for dim " << dim << " = " << stride << "\n";
                m.strides.push_back(stride);
            }
        }

        for (std::size_t dim = 0; dim < m.arity(); ++dim) {
            indent _(tr);
            std::size_t group_num = 0;

            for (auto& [mask, group] : groups[dim]) {
                ++tr << "groups for dim " << dim << ":\n";
                indent _(tr);
                ++tr << group_num << " mask " << mask << ":\n";

                for (auto cls : group.classes) {
                    indent _(tr);
                    ++tr << *cls << "\n";

                    if (cls->is_foreign()) {
                        // In the v-table of the class, in its registry.
                        // Written at commit, see write_global_data().
                        auto vptr = const_cast<word*>(*cls->ci[0]->static_vptr);
                        foreign_writes.push_back(
                            {vptr + m.slots[dim], cls, &m, dim, group_num, {}});

                        continue;
                    }

                    auto& entry = cls->vtbl[m.slots[dim] - cls->first_slot];
                    entry.method_index = static_cast<std::uint32_t>(m.index);
                    entry.vp_index = static_cast<std::uint32_t>(dim);
                    entry.group_index = static_cast<std::uint32_t>(group_num);
                }

                ++group_num;
            }
        }

        {
            ++tr << "building dispatch table\n";
            bitvec all(m.overriders.size());
            all.set();
            m.dispatch_table.reserve(
                std::accumulate(
                    groups.begin(), groups.end(), std::size_t(1),
                    [](std::size_t n, const group_map& g) {
                        return n * g.size();
                    }));
            build_dispatch_table(m, dims - 1, groups.end() - 1, all, true);

            for (auto& overrider : m.overriders) {
                if (!overrider.next_table.empty()) {
                    // With a single virtual parameter, an overrider is more
                    // specific than another only if its class derives from
                    // the other's, so its `next` is the same everywhere.
                    BOOST_ASSERT(m.arity() > 1);
                    overrider.next_table.resize(
                        m.dispatch_table.size(), overrider.next);
                    ++tr << "next of #" << overrider.spec_index
                         << " depends on the arguments\n";
                }
            }

            if (m.arity() > 1) {
                indent _(tr);
                m.report.cells = 1;
                ++tr << "dispatch table rank: ";
                const char* prefix = "";

                for (const auto& dim_groups : groups) {
                    m.report.cells *= dim_groups.size();
                    tr << prefix << dim_groups.size();
                    prefix = " x ";
                }

                prefix = ", concrete only: ";

                for (const auto& dim_groups : groups) {
                    auto cells = std::count_if(
                        dim_groups.begin(), dim_groups.end(),
                        [](const auto& group) {
                            return group.second.has_concrete_classes;
                        });
                    tr << prefix << cells;
                    prefix = " x ";
                }

                tr << "\n";
            }

            print(m.report);
            accumulate(m.report, report);
        }
    }
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::build_dispatch_table(
    method& m, std::size_t dim,
    std::vector<group_map>::const_iterator group_iter, const bitvec& candidates,
    bool concrete) const {
    using namespace detail;

    indent _(tr);
    std::size_t group_index = 0;

    for (const auto& [group_mask, group] : *group_iter) {
        auto mask = candidates & group_mask;

        if constexpr (has_trace) {
            ++tr << "group " << dim << "/" << group_index << " mask " << mask
                 << "\n";
            indent _(tr);
            for (auto cls : range{group.classes.begin(), group.classes.end()}) {
                ++tr << *cls << "\n";
            }
        }

        if (dim == 0) {
            if constexpr (has_trace) {
                ++tr << "select best of:\n";
                indent _(tr);

                for (
                    auto i = mask.find_first(); i != bitvec::npos;
                    i = mask.find_next(i)) {
                    auto& app = m.overriders[i];
                    ++tr << "#" << app.spec_index << " "
                         << type_name(app.info->type) << "\n";
                }
            }

            bool ambiguous = false;
            auto overrider = select_overrider(m, mask, ambiguous);
            m.dispatch_table.push_back(overrider);

            if (overrider == &m.not_implemented) {
                indent _(tr);
                ++tr << "not implemented\n";
                ++m.report.not_implemented;
            } else if (overrider == &m.ambiguous) {
                ++tr << "ambiguous\n";
                ++m.report.ambiguous;
            } else {
                ++tr;

                tr << "-> #" << overrider->spec_index << " "
                   << type_name(overrider->info->type)
                   << " pf = " << overrider->info->pf;

                // Only under n2216: otherwise an ambiguity yields
                // `&m.ambiguous`, handled above. Here, the overrider is the
                // one n2216 picks among the maximal candidates.
                if (ambiguous) {
                    tr << " (ambiguous)";
                    ++m.report.ambiguous;
                }

                tr << "\n";
            }

            // -----------------------------------------------------------------
            // next, for every candidate, not only the winner: an overrider
            // can be entered through another's `next`. It is the best of the
            // candidates the overrider is more specific than. That can differ
            // from one cell to another: a candidate it beats although they
            // are unrelated in some position is not applicable in every cell
            // it is. Then it gets a table of the same shape as the dispatch
            // table.

            auto cell = m.dispatch_table.size() - 1;
            bitvec beaten;

            for (
                auto i = mask.find_first(); i != bitvec::npos;
                i = mask.find_next(i)) {
                auto& candidate = m.overriders[i];
                bool next_ambiguous = false;
                beaten = mask;
                beaten &= m.dominates[i];
                auto next = select_overrider(m, beaten, next_ambiguous);

                if (&candidate == overrider) {
                    ++tr << "next -> " << spec_name(m, next) << "\n";
                }

                if (!candidate.next) {
                    candidate.next = next;
                } else if (
                    candidate.next_table.empty() && next != candidate.next) {
                    // Every earlier cell that had the candidate had the same
                    // `next`; the others are not reachable through it.
                    candidate.next_table.assign(cell, candidate.next);
                }

                if (!candidate.next_table.empty()) {
                    candidate.next_table.resize(cell + 1, candidate.next);
                    candidate.next_table[cell] = next;
                }
            }
        } else {
            build_dispatch_table(
                m, dim - 1, group_iter - 1, mask,
                concrete && group.has_concrete_classes);
        }

        ++group_index;
    }
}

inline void detail::generic_compiler::accumulate(
    const method_report& partial, report& total) {
    total.cells += partial.cells;
    total.not_implemented += partial.not_implemented != 0;
    total.ambiguous += partial.ambiguous != 0;
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::write_global_data() {
    using namespace policies;
    using namespace detail;

    // Three steps: stage, initialize the policies, commit. Everything that
    // can fail happens in the first two, and neither writes anything shared
    // except the policies' own states, which the transaction restores on
    // failure: the dispatch data is built in a local vector, and each class'
    // v-table pointer is staged in its class_, where the policies read it.
    // Only then are the shared locations patched - the method_infos' slots
    // and strides, the overriders' `next`, the class_infos' static_vptr - and
    // the dispatch data swapped in, by commit_global_data(), which is
    // `noexcept`. If a policy throws, the registry still holds the dispatch
    // state it had on entry - whatever that was - rather than pointers into a
    // vector that unwinding has just freed.

    auto dispatch_data_size = std::accumulate(
        methods.begin(), methods.end(), std::size_t(0),
        [](std::size_t sum, const method& m) {
            // msvc doesn't like (auto sum, auto& m) (C2187), go figure...
            sum += m.dispatch_table.size();

            for (auto& overrider : m.overriders) {
                sum += overrider.next_table.size();
            }

            return sum;
        });
    dispatch_data_size = std::accumulate(
        classes.begin(), classes.end(), dispatch_data_size,
        [](auto sum, const auto& cls) { return sum + cls.vtbl.size(); });

    std::vector<detail::word> new_dispatch_data(dispatch_data_size);
    auto gv_first = new_dispatch_data.data();
    [[maybe_unused]] auto gv_last = gv_first + dispatch_data_size;
    auto gv_iter = gv_first;

    ++tr << "Initializing multi-method dispatch tables at " << gv_iter << "\n";

    for (auto& m : methods) {
        // Uni-methods just need an index in the method table, written at
        // commit time along with the multi-methods' slots and strides.
        if (m.infos[0]->arity() > 1) {
            if constexpr (has_trace) {
                ++tr << rflush(4, dispatch_data_size) << " " << " method #"
                     << m.dispatch_table[0]->method_index << " "
                     << type_name(m.infos[0]->method_type_id) << "\n";
                indent _(tr);

                for (auto& entry : m.dispatch_table) {
                    ++tr << "spec #" << entry->spec_index << " "
                         << spec_name(m, entry) << "\n";
                }
            }

            m.gv_dispatch_table = gv_iter;
            BOOST_ASSERT(gv_iter + m.dispatch_table.size() <= gv_last);
            gv_iter = std::transform(
                m.dispatch_table.begin(), m.dispatch_table.end(), gv_iter,
                [](auto spec) { return spec->pf; });

            for (auto& overrider : m.overriders) {
                if (overrider.next_table.empty()) {
                    continue;
                }

                overrider.next_offset = gv_iter - m.gv_dispatch_table;
                BOOST_ASSERT(gv_iter + overrider.next_table.size() <= gv_last);
                gv_iter = std::transform(
                    overrider.next_table.begin(), overrider.next_table.end(),
                    gv_iter, [](auto spec) { return spec->pf; });
            }
        }
    }

    ++tr << "'next' pointers\n";

    for (auto& m : methods) {
        auto first_info = m.infos[0];
        indent _(tr);
        ++tr << "method #" << " " << type_name(first_info->method_type_id)
             << "\n";

        for (auto& overrider : m.overriders) {
            if (!overrider.next_table.empty()) {
                ++tr << "#" << overrider.spec_index << " "
                     << spec_name(m, &overrider)
                     << " -> depends on the arguments, table at offset "
                     << overrider.next_offset;
            } else if (overrider.next) {
                ++tr << "#" << overrider.spec_index << " "
                     << spec_name(m, &overrider) << " -> ";

                tr << "#" << overrider.next->spec_index << " "
                   << spec_name(m, overrider.next);
            } else {
                tr << "none";
            }

            tr << "\n";
        }
    }

    ++tr << "Initializing v-tables at " << gv_iter << "\n";

    for (auto& cls : classes) {
        cls.vptr = gv_iter - cls.first_slot;

        ++tr << rflush(4, gv_iter - gv_first) << " " << gv_iter << " vtbl for "
             << cls << " slots " << cls.first_slot << "-"
             << (cls.first_slot + cls.vtbl.size() - 1) << "\n";
        indent _(tr);

        for (auto& entry : cls.vtbl) {
            if (entry.method_index == no_method) {
                if constexpr (has_trace) {
                    trace_unfilled_entry(
                        cls, cls.first_slot + (&entry - cls.vtbl.data()),
                        gv_iter);
                }

                BOOST_ASSERT(gv_iter + 1 <= gv_last);
                *gv_iter++ = std::size_t(0);

                continue;
            }

            ++tr << "method #" << entry.method_index << " ";
            auto& method = methods[entry.method_index];

            if (method.arity() == 1) {
                auto spec = method.dispatch_table[entry.group_index];
                tr << "spec #" << spec->spec_index << "\n";
                indent _(tr);
                ++tr << type_name(method.infos[0]->method_type_id) << "\n";
                ++tr << spec_name(method, spec);
                BOOST_ASSERT(gv_iter + 1 <= gv_last);
                *gv_iter++ = spec->pf;
            } else {
                tr << "vp #" << entry.vp_index << " group #"
                   << entry.group_index << "\n";
                indent _2(tr);
                ++tr << type_name(method.infos[0]->method_type_id);
                BOOST_ASSERT(gv_iter + 1 <= gv_last);

                if (entry.vp_index == 0) {
                    *gv_iter++ = std::uintptr_t(
                        method.gv_dispatch_table + entry.group_index);
                } else {
                    *gv_iter++ = entry.group_index;
                }
            }

            tr << "\n";
        }
    }

    ++tr << rflush(4, dispatch_data_size) << " " << gv_iter << " end\n";

    // The entries of this registry's methods in other registries' v-tables.
    // They are written at commit, like everything else.
    if (!foreign_writes.empty()) {
        ++tr << "Entries in the v-tables of other registries, written at "
                "commit:\n";
    }

    for (auto& write : foreign_writes) {
        indent _(tr);
        auto& m = *write.method;
        ++tr << write.entry << " " << *write.cls << " method #" << m.index
             << " ";

        if (m.arity() == 1) {
            auto spec = m.dispatch_table[write.group];
            write.value = spec->pf;
            tr << "spec #" << spec->spec_index << "\n";
            indent _2(tr);
            ++tr << type_name(m.infos[0]->method_type_id) << "\n";
            ++tr << spec_name(m, spec) << "\n";
        } else {
            if (write.dim == 0) {
                write.value = std::uintptr_t(m.gv_dispatch_table + write.group);
            } else {
                write.value = write.group;
            }

            tr << "vp #" << write.dim << " group #" << write.group << "\n";
            indent _2(tr);
            ++tr << type_name(m.infos[0]->method_type_id) << "\n";
        }
    }

    detail::registry_state_transaction<
        registry, compiler, std::tuple<Options...>>
        transaction;
    detail::initialize_policies<registry>::fn(*this, options);

    // Last statement that can throw: the trace goes through the `output`
    // policy, which is user-supplied. After the commit it would be the very
    // bug this arrangement exists to prevent - the policies keeping the
    // v-table pointers they just read from `new_dispatch_data`, which
    // unwinding frees.
    ++tr << "Installing\n";

    transaction.commit();
    commit_global_data(new_dispatch_data);
}

// The commit point. Called once every step that can fail has succeeded, and
// `noexcept` so that a throwing statement added here terminates loudly
// instead of leaving the policies pointing into `new_dispatch_data`, which
// the caller destroys on the way out.
template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::commit_global_data(
    std::vector<detail::word>& new_dispatch_data) noexcept {
    for (auto& m : methods) {
        auto first_info = m.infos[0];

        if (first_info->arity() == 1) {
            first_info->slots_strides_ptr[0] = m.slots[0];
        } else {
            auto strides_iter = std::copy(
                m.slots.begin(), m.slots.end(), first_info->slots_strides_ptr);
            std::copy(m.strides.begin(), m.strides.end(), strides_iter);
        }

        // Propagate slots_strides values from the local method_info to all
        // other module copies of the same method. Each module's `fn` has its
        // own slots_strides[] array; dispatch reads it directly, so every
        // copy must hold the same values.
        auto count = 2 * first_info->arity() - 1;

        for (auto copy : m.infos) {
            if (copy != first_info) {
                std::copy(
                    first_info->slots_strides_ptr,
                    first_info->slots_strides_ptr + count,
                    copy->slots_strides_ptr);
            }
        }

        for (auto& overrider : m.overriders) {
            if (!overrider.next_table.empty()) {
                BOOST_ASSERT(overrider.info->next_dispatch);
                *overrider.info->next = overrider.info->next_dispatch;
                *overrider.info->next_offset = overrider.next_offset;
            } else if (overrider.next) {
                *overrider.info->next =
                    reinterpret_cast<void (*)()>(overrider.next->pf);
            }
        }
    }

    for (auto& cls : classes) {
        for (auto& ci : cls.ci) {
            *ci->static_vptr = cls.vptr;
        }
    }

    new_dispatch_data.swap(static_::st.dispatch_data);

    // After the swap: the entries below are in the new dispatch data. A
    // method of another registry dispatching through the old one learns that
    // its entries are gone from the generation.
    auto generation = ++static_::st.generation;

    // The class records this registry read, for the registries whose methods
    // dispatch in it: see foreign_classes_changed().
    std::size_t class_record_count = 0;

    if (!foreign_parameters.empty()) {
        for (auto& ci : static_::st.classes) {
            ci.generation = generation;
            ++class_record_count;
        }
    }

    for (auto& param : foreign_parameters) {
        for (auto info : param.copies) {
            info->slot = param.slot;
            info->generation = generation;
            info->class_record_count = class_record_count;
        }
    }

    for (auto& write : foreign_writes) {
        *write.entry = write.value;
    }

    for (auto& m : methods) {
        for (auto info : m.infos) {
            for (
                auto& param :
                detail::range{info->foreign_begin, info->foreign_end}) {
                param.installed_generation = param.generation;
            }
        }
    }
}

// The overrider to call for `candidates`: the one more specific than all the
// others. "More specific" ignores the positions where the classes are
// unrelated, as overload resolution does, so it is not transitive: a candidate
// that beats every candidate still standing after a round of pairwise
// elimination may not beat the ones eliminated by others. Hence the test
// against every candidate.
//
// If there is none, `ambiguous` is set, and the result is `ambiguous` - or,
// under n2216, the last of the maximal candidates, after dropping those whose
// return type is a base of another's. If that leaves only one, `ambiguous` is
// cleared.
template<class... Policies>
template<class... Options>
auto registry<Policies...>::compiler<Options...>::select_overrider(
    const method& m, const bitvec& candidates, bool& ambiguous)
    -> const overrider* {
    ambiguous = false;

    if (candidates.none()) {
        return &m.not_implemented;
    }

    auto others = candidates;

    for (
        auto i = candidates.find_first(); i != bitvec::npos;
        i = candidates.find_next(i)) {
        others.reset(i);

        if (others.is_subset_of(m.dominates[i])) {
            return &m.overriders[i];
        }

        others.set(i);
    }

    ambiguous = true;

    if constexpr (!has_option<n2216>) {
        return &m.ambiguous;
    } else {
        // The candidates no other candidate is more specific than. Without
        // transitivity they may form a cycle, and then there are none.
        auto maximal = candidates;

        for (
            auto i = candidates.find_first(); i != bitvec::npos;
            i = candidates.find_next(i)) {
            for (
                auto j = candidates.find_first(); j != bitvec::npos;
                j = candidates.find_next(j)) {
                if (m.dominates[j][i]) {
                    maximal.reset(i);
                    break;
                }
            }
        }

        if (maximal.none()) {
            maximal = candidates;
        }

        if (m.covariant_return_type && maximal.count() > 1) {
            for (
                auto i = maximal.find_first(); i != bitvec::npos;
                i = maximal.find_next(i)) {
                auto ri = m.overriders[i].covariant_return_type;

                for (
                    auto j = maximal.find_next(i); j != bitvec::npos;
                    j = maximal.find_next(j)) {
                    auto rj = m.overriders[j].covariant_return_type;

                    if (ri->is_base_of(rj)) {
                        maximal.reset(i);
                        break;
                    }

                    if (rj->is_base_of(ri)) {
                        maximal.reset(j);
                    }
                }
            }

            // The return types settled it: not an ambiguity.
            ambiguous = maximal.count() > 1;
        }

        std::size_t pick = maximal.find_first();

        for (auto i = pick; i != bitvec::npos; i = maximal.find_next(i)) {
            pick = i;
        }

        return &m.overriders[pick];
    }
}

template<class... Policies>
template<class... Options>
auto registry<Policies...>::compiler<Options...>::is_more_specific(
    const overrider* a, const overrider* b) -> bool {
    bool result = false;

    auto a_iter = a->vp.begin(), a_last = a->vp.end(), b_iter = b->vp.begin();

    for (; a_iter != a_last; ++a_iter, ++b_iter) {
        if (*a_iter != *b_iter) {
            if ((*b_iter)->is_base_of(*a_iter)) {
                result = true;
            } else if ((*a_iter)->is_base_of(*b_iter)) {
                return false;
            }
        }
    }

    return result;
}

template<class... Policies>
template<class... Options>
auto registry<Policies...>::compiler<Options...>::is_base(
    const overrider* a, const overrider* b) -> bool {
    bool result = false;

    auto a_iter = a->vp.begin(), a_last = a->vp.end(), b_iter = b->vp.begin();

    for (; a_iter != a_last; ++a_iter, ++b_iter) {
        if (*a_iter != *b_iter) {
            if (!(*a_iter)->is_base_of(*b_iter)) {
                return false;
            } else {
                result = true;
            }
        }
    }

    return result;
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::print(
    const method_report& r) const {
    ++tr;

    if (r.cells) {
        // only for multi-methods, uni-methods don't have dispatch tables
        ++tr << r.cells << " dispatch table cells, ";
    }

    tr << r.not_implemented << " not implemented, " << r.ambiguous
       << " ambiguous\n";
}

template<class... Policies>
template<class... Options>
void registry<Policies...>::compiler<Options...>::print_slots() {
    if constexpr (has_trace) {
        if (!tr.on) {
            return;
        }

        using namespace detail;

        // Slot numbering is scoped to a connected component of the class
        // graph, so partition the classes into components first. A component
        // is identified by the classes in it that have no direct bases; there
        // is more than one only in presence of multiple inheritance.
        std::unordered_map<const class_*, std::size_t> component;
        std::size_t component_count = 0;

        for (auto& seed : classes) {
            if (component.find(&seed) != component.end()) {
                continue;
            }

            auto id = component_count++;
            component[&seed] = id;
            std::vector<class_*> todo{&seed};

            while (!todo.empty()) {
                auto cls = todo.back();
                todo.pop_back();

                for (
                    auto neighbors :
                    {&cls->direct_bases, &cls->direct_derived}) {
                    for (auto next : *neighbors) {
                        if (component.emplace(next, id).second) {
                            todo.push_back(next);
                        }
                    }
                }
            }
        }

        // Collect the members in 'classes' order, for a deterministic trace.
        std::vector<std::vector<class_*>> lattices(component_count);

        for (auto& cls : classes) {
            lattices[component[&cls]].push_back(&cls);
        }

        ++tr << "Used slots:\n";
        indent _(tr);

        for (auto& lattice : lattices) {
            std::vector<class_*> roots;

            for (auto cls : lattice) {
                if (cls->direct_bases.empty()) {
                    roots.push_back(cls);
                }
            }

            ++tr << roots << "\n";
            indent _2(tr);

            struct entry {
                std::size_t slot;
                class_* cls;
                parameter mp;
            };

            std::vector<entry> slots;

            for (auto cls : lattice) {
                for (const auto& mp : cls->used_by_vp) {
                    slots.push_back({*mp.slot, cls, mp});
                }
            }

            std::stable_sort(
                slots.begin(), slots.end(),
                [](const entry& a, const entry& b) { return a.slot < b.slot; });

            ++tr << "slots:\n";

            {
                indent _3(tr);

                for (const auto& e : slots) {
                    ++tr << e.slot << ": in " << *e.cls << " for "
                         << parameter_name{e.mp} << "\n";
                }
            }

            ++tr << "v-tables:\n";

            {
                indent _3(tr);

                for (auto cls : lattice) {
                    if (cls->vtbl.empty()) {
                        continue;
                    }

                    ++tr << *cls << " slots " << cls->first_slot << "-"
                         << (cls->first_slot + cls->vtbl.size() - 1) << "\n";
                }
            }
        }
    }
}

//! Initialize a registry.
//!
//! Initialize the @ref registry passed as an explicit function template
//! argument, or @ref default_registry if the registry is not specified. The
//! default can be changed by defining @ref BOOST_OPENMETHOD_DEFAULT_REGISTRY.
//! Option objects can be passed to change the behavior of the function.
//! Currently two options exist:
//! @li @ref trace Enable tracing of the initialization process.
//! @li @ref n2216 Enable resolution of ambiguities according to the N2216
//! paper.
//!
//! `initialize` must be called, typically at the beginning of `main`, before
//! using any of the methods in a registry. It sets up the v-tables,
//! multi-method dispatch tables, and any other data required by the policies.
//!
//! The function returns an object of an unspecified type that contains a
//! `report` member, itself an object of an unspecified type, thatcontains the
//! following members:
//! @li @c std::size_t @c cells: The number of cells in all multi-method dispatch
//! tables.
//! @li @c std::size_t @c not_implemented: The number of multi-method dispatch tables that
//! contain at least one not implemented entry.
//! @li @c std::size_t @c ambiguous: The number of multi-method dispatch tables that contain at
//! least one ambiguous entry.
//!
//! @note
//! A translation unit that calls `initialize` must include the
//! `<boost/openmethod/initialize.hpp>` header.
//!
//! @note
//! Each policy's `initialize` is called in the order the policies appear in the
//! registry's `policy_list` (left to right). If a policy depends on another
//! policy having been initialized first, the dependency must appear *earlier*
//! in the list; ensuring this is the user's responsibility. @ref finalize
//! finalizes the policies in the reverse order.
//!
//! @tparam Registry The registry to initialize.
//! @tparam Options... Zero or more option types, deduced from the function
//! arguments.
//! @param options Zero or more option objects.
//! @return An object of an unspecified type.
//!
//! @par Errors
//!
//! @li @ref missing_class. A class used in a virtual parameter was not
//! registered.
//! @li The registry's policies may report additional errors.
//!
//! @par Thread safety
//!
//! `initialize` writes to the registry's state, and performs no
//! synchronization. It must not overlap with a method call, or with the
//! construction of a `virtual_ptr`, in another thread; nor may two threads
//! initialize the same registry at the same time. Any number of threads may
//! dispatch concurrently once it has returned.
//!
//! @par Exception safety
//!
//! If `initialize` throws - because a policy's `initialize` does, or an
//! allocation fails - the registry keeps the dispatch state it had before the
//! call: no static v-table pointer, `next` pointer, dispatch table or policy
//! state is modified. The registry is nonetheless marked as not initialized,
//! since that state does not reflect the current registrations; `initialize`
//! must be called again, successfully, before any method is called.
//!
//! Only the policies that define `initialize` have their `state` saved and
//! restored, so only those states have to be copyable. A state that no
//! `initialize` writes to is configuration, not derived data, and is left
//! alone: an @ref error_handler policy is *called* during `initialize`, and a
//! handler that changes the configuration - installing a different handler
//! with `set`, say - keeps that change whether the call succeeds or throws.
//!
//! @par Example
//!
//! Initialize the default registry with tracing enabled, and exit with an error
//! message if there were any possibility of a @reg bad_call error. User may run
//! the program again after setting environment variable
//! `BOOST_OPENMETHOD_TRACE` to `1` to troubleshoot.
//!
//! include:initialize.cpp#report
//!
//! @see [Methods and Overriders](xref:ROOT:basics.adoc)
//! @see [Shared Libraries](xref:ROOT:shared_libraries.adoc)
template<class Registry = BOOST_OPENMETHOD_DEFAULT_REGISTRY, class... Options>
inline auto initialize(Options&&... options) {
    if (detail::odr_check<Registry>::count > 1) {
        // Multiple definitions of default_registry detected.
        // This indicates an ODR violation.
        // Signal a final_error using the error handler, then abort.
        if constexpr (Registry::has_error_handler) {
            Registry::error_handler::error(odr_violation());
        }

        std::abort(); // LCOV_EXCL_LINE
    }

    typename Registry::template compiler<Options...> comp(
        std::forward<Options>(options)...);
    comp.initialize();

    return comp;
}

namespace detail {

// See the BOOST_OPENMETHOD_DETAIL_HAS_STATIC_FN_MSVC_SAFE definition near
// has_initialize, above, for why this needs the MSVC-safe form too.
BOOST_OPENMETHOD_DETAIL_HAS_STATIC_FN_MSVC_SAFE(finalize);

// Call finalize on a single policy if it has the function. Mirror of
// initialize_policy.
template<typename Policy, typename Registry, typename Options>
void finalize_policy(const Options& options) {
    using PolicyFn = typename Policy::template fn<Registry>;
    if constexpr (has_finalize<PolicyFn, const Options&>) {
        PolicyFn::finalize(options);
    }
}

// Policies are finalized in the reverse of `policy_list` order — the mirror of
// initialize_policies — so a policy is torn down before the ones it depends on.
template<
    typename Registry,
    typename Policies = mp11::mp_reverse<typename Registry::policy_list>>
struct finalize_policies;

template<typename Registry, typename... Policies>
struct finalize_policies<Registry, mp11::mp_list<Policies...>> {
    template<typename Options>
    static void fn(const Options& options) {
        (finalize_policy<Policies, Registry>(options), ...);
    }
};

} // namespace detail

template<class... Policies>
template<class... Options>
auto registry<Policies...>::finalize(Options... opts) -> void {
    std::tuple<Options...> options(opts...);
    detail::finalize_policies<registry>::fn(options);
    static_::st.dispatch_data.clear();
    ++static_::st.generation;
    static_::st.initialized = false;
}

//! Release resources held by registry.
//!
//! `finalize` may be called to release any resources allocated by
//! @ref boost::openmethod::initialize.
//!
//! @note
//! A translation unit that contains a call to `finalize` must include the
//! `<boost/openmethod/initialize.hpp>` header.
//!
//! @note
//! Each policy's `finalize` is called in the reverse of the registry's
//! `policy_list` order, the mirror of @ref initialize, so a policy is finalized
//! before the policies it depends on.
//!
//! @tparam Registry The registry to finalize.
//! @tparam Options... Zero or more option types, deduced from the function
//! arguments.
//! @param options Zero or more option objects.
//!
//! @see [Shared Libraries](xref:ROOT:shared_libraries.adoc)
template<class Registry = BOOST_OPENMETHOD_DEFAULT_REGISTRY, class... Options>
inline auto finalize(Options&&... opts) -> void {
    Registry::finalize(std::forward<Options>(opts)...);
}

} // namespace boost::openmethod

#ifdef _MSC_VER
#pragma warning(pop)
#endif

#endif
