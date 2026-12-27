# Dispatch table construction

`dispatch.qnt` models `initialize()` in
`include/boost/openmethod/initialize.hpp`, step by step.

Run against openmethod `ad871ec` (*fix: next could call an overrider that does
not accept the arguments*). `1b9e5e0` and `ad871ec` (PR #151) fix the two bugs
that the model found in `236495d`; see *Findings* below. The previous version of
this directory models the code before the fix.

- `augment_classes`: the transitive closure of the bases the class records
  declare, direct bases by sort-and-mark, and the cones (`transitive_derived`).
- `build_dispatch_tables`: groups keyed by applicability masks, strides, the
  cell table, `select_overrider`, and `next`: computed per cell for every
  candidate, with a table for an overrider whose `next` differs between cells.

`init` draws a random program - up to 6 classes (bases have lower ids than
derived classes), up to 3 methods of arity up to 3, up to 4 overriders each -
and everything else is a pure function of it.

Slot allocation is modelled separately, in [../slot-allocation](../slot-allocation):
here a v-table entry is looked up by (method, parameter) instead of by slot.

The cones are walked in a random order, drawn by `init` (`walkKey`):
openmethod walks them in preorder since `20c2267` on `develop`, in address
order before, and the results must not depend on it. How `develop` stores the
cones is modelled in [../cone-numbering](../cone-numbering); here a cone is a
set.

## Invariants

| Invariant | Checks |
|---|---|
| `hierarchyOk` | the closure, direct bases and cones match the real hierarchy |
| `cellIndicesOk` | the cell indices are 0 .. cells-1, each once |
| `dispatchOk` | v-tables + groups + strides give the cell the arguments' own candidate set gives |
| `selectionOk` | `select_overrider` finds the best viable overrider (one more specific than all others) |
| `nextOk` | `next`, called from any applicable overrider, calls the best of the applicable overriders it is more specific than - through its table if it has one |
| `nextTablesOk` | only a method with several virtual parameters gets `next` tables |

`allInvariants` is all of them.

## Running

```bash
quint run dispatch.qnt --max-steps=1 --max-samples=100000 \
    --invariant=allInvariants --backend=rust
```

100,000 samples take about a minute and a half on 16 threads.
`quint verify` (Apalache) is not practical on this model: it folds over
powersets and nested lists.

To check that the invariants can fail, they were broken in mutants of the
model, and each mutant was caught within 5,000 samples:

| Mutant | Caught by |
|---|---|
| a wrong stride | `dispatchOk` |
| `is_more_specific` ignores a position where the first is less specific | `selectionOk` |
| `next` ignores its table | `nextOk` |
| the table is back-filled with `not_implemented` | `nextOk` |

## Lean proofs

`lean/` proves, for all programs, what the Quint model can only sample.
`lake build` there checks them in a few seconds; they use Lean core only.

| File | Theorem | Proves |
|---|---|---|
| `Selection.lean` | `moreSpecific_asymm` | at most one of two overriders is more specific than the other, given that derivation is antisymmetric |
| | `select_eq_ov_iff` | `select_overrider` returns an overrider exactly when it is more specific than every other candidate |
| | `select_perm` | its result does not depend on the order of the candidates, i.e. of registration |
| | examples | finding 2 below: pairwise elimination picks `s` in one order and finds an ambiguity in the other, where `select_overrider` finds it ambiguous in both; and `is_more_specific` is not transitive |
| `Next.lean` | `uni_next_constant` | with one virtual parameter, the candidates for `next` from an overrider are the same in every cell where it applies, so a plain pointer is enough |
| | examples | finding 1 below: `f(B, Y)` wins `(B, Y)` and `(D, Y)`, with different `next`s |
| | `lookup_build` | the table `build_dispatch_table` builds for an overrider - a single value until the first cell that computes another, then back-filled - returns, in every cell where the overrider applies, the `next` computed for that cell |
| `Cells.lean` | `index_cells` | the k-th cell appended by `build_dispatch_table` has index k under the run-time formula: the cells fill the table, each once, where the arguments' groups find them |
| | `strided_eq_index` | the run-time sum of `g_d · s_d`, the stride accumulating the group counts, equals that formula |

The proofs model the algorithms on abstract inputs: `is_more_specific` on
any derivation relation (only antisymmetry is assumed), selection on any
asymmetric relation, the `next` table on any per-cell values. That these
abstractions match the C++ is what the Quint model and the C++ tests check.

## Findings on 236495d

Both were confirmed in C++ against the library.

1. **`next` depends on the cell** (found on the first sample by
   `nextConsistent`, an invariant of the previous version: every cell an
   overrider wins computes the same `next` for it). With `B` and `C` deriving
   virtually from `A`, `D` from `B` and `C`, `Y` from `X`, and the overriders
   `f(A, X)`, `f(B, Y)` and `f(C, X)`, `f(B, Y)` wins `(B, Y)` and `(D, Y)`,
   whose `next` are `f(A, X)` and `f(C, X)`. It is stored per overrider, so one
   of the two is wrong: `f(b, y)` called `f(C, X)` with a `B` and threw
   `std::bad_cast`.
2. **Selection depends on registration order** (`selectionOk`; rare, it takes
   some 100,000 samples). `is_more_specific` ignores the positions where the
   classes are unrelated, as C++ overload resolution does, so it is not
   transitive. With `E` deriving from `B` and `D`, `D` from `C`, and `p (B, E,
   B)`, `q (D, B, B)`, `r (B, E, A)`, `s (C, E, E)` called with `(E, E, E)`: in
   the order p, q, r, s the library picked `s`; with `s` first it reported an
   ambiguity. Clang rejects the same overload set as ambiguous (GCC picks `s`).

Both are fixed, the first by `ad871ec`, the second by `1b9e5e0`. The fix keeps
the C++ rule: an overrider is selected only if it is more specific than every
other candidate, and `next` is computed per cell. The model now describes the
fixed code: every invariant holds, and in particular on the seeds that made the
previous version fail, `0x97081f0bcd50612d` (`nextConsistent`) and
`0x9921217d53c52b8d` (`selectionOk`).
