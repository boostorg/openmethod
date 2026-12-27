# Boost.OpenMethod validations

Formal models of parts of [Boost.OpenMethod](https://github.com/boostorg/openmethod),
checked with [Quint](https://quint-lang.org) and [Lean](https://lean-lang.org).
Each subdirectory covers one part of the library. Its README and its sources name
the openmethod commit that it was run against: the commit whose code the model
describes. Quint and Lean check the models, they do not execute the C++.

A validation that found a bug has two commits in the history, one that models the
code before the fix, and fails, and one that models it after the fix.

| Directory | What | Tool |
|---|---|---|
| [dispatch-table-construction](dispatch-table-construction) | `initialize()`: class hierarchy, dispatch tables, overrider selection, `next` | Quint, Lean |
| [slot-allocation](slot-allocation) | `initialize()`: `assign_slots`, the v-table slot of each virtual parameter | Quint, Lean |
| [cone-numbering](cone-numbering) | `initialize()`: how cones are stored, as ranges of a preorder or sorted lists, and `is_base_of` | Quint, Lean |
| [mixed-registries](mixed-registries) | `initialize()` of two registries, one with a method whose parameter dispatches in the other: the slot, the entries, re-initialization | Quint, Lean |

## Tools

- Quint: `npm install -g @informalsystems/quint`. `quint verify` also needs
  Java 17+ (for Apalache); `quint run` does not.
- Lean: install [elan](https://github.com/leanprover/elan), which fetches the
  toolchain each project pins in its `lean-toolchain`. The proofs use Lean
  core only, no Mathlib: `lake build` in a project's `lean` directory checks
  them in seconds.

Quint samples random programs and compares the model with declarative
specifications; Lean proves the properties that can be stated independently
of the size of the program, for all programs.
