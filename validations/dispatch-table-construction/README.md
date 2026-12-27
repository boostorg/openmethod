# Dispatch table construction

`dispatch.qnt` models `initialize()` in
`include/boost/openmethod/initialize.hpp`, step by step.

Run against openmethod `236495d` (*doc: small fixes (#148)*). The model finds two
bugs in it; see *Findings* below.

- `augment_classes`: the transitive closure of the bases the class records
  declare, direct bases by sort-and-mark, and the cones (`transitive_derived`).
- `build_dispatch_tables`: groups keyed by applicability masks, strides, the
  cell table, `select_dominant_overriders` and `next`.

`init` draws a random program - up to 6 classes (bases have lower ids than
derived classes), up to 3 methods of arity up to 3, up to 4 overriders each -
and everything else is a pure function of it.

Slot allocation is modelled separately, in [../slot-allocation](../slot-allocation):
here a v-table entry is looked up by (method, parameter) instead of by slot.

The cones are walked in a random order, drawn by `init` (`walkKey`):
`236495d` walks them in the order of a hash set of addresses, later versions in
preorder, and the results must not depend on it. How later versions store the
cones is modelled in [../cone-numbering](../cone-numbering); here a cone is a
set.

## Invariants

| Invariant | Checks |
|---|---|
| `hierarchyOk` | the closure, direct bases and cones match the real hierarchy |
| `cellIndicesOk` | the cell indices are 0 .. cells-1, each once |
| `dispatchOk` | v-tables + groups + strides give the cell the arguments' own candidate set gives |
| `selectionOk` | pairwise elimination finds the best viable overrider (one more specific than all others); **fails** |
| `nextConsistent` | every cell an overrider wins computes the same `next` for it; **fails** |

`coreInvariants` is all but `nextConsistent`; `allInvariants` is all of them.

## Running

`nextConsistent` fails at once, `selectionOk` only after some 100,000 samples, so
they are run separately:

```bash
quint run dispatch.qnt --max-steps=1 --max-samples=10000 \
    --invariant=nextConsistent --backend=rust
quint run dispatch.qnt --max-steps=1 --max-samples=400000 \
    --invariant=selectionOk --backend=rust
```

Two seeds that reproduce the failures, with the default of one sample:

```bash
quint run dispatch.qnt --max-steps=1 --invariant=nextConsistent \
    --backend=rust --seed=0x97081f0bcd50612d
quint run dispatch.qnt --max-steps=1 --invariant=selectionOk \
    --backend=rust --seed=0x9921217d53c52b8d
```

`quint verify` (Apalache) is not practical on this model: it folds over
powersets and nested lists.

## Findings on 236495d

Both were confirmed in C++ against the library.

1. **`next` depends on the cell** (`nextConsistent`, within a few thousand
   samples at most). With `B` and `C` deriving virtually from `A`, `D` from `B`
   and `C`, `Y` from `X`, and the overriders `f(A, X)`, `f(B, Y)` and `f(C,
   X)`, `f(B, Y)` wins `(B, Y)` and `(D, Y)`, whose `next` are `f(A, X)` and
   `f(C, X)`. It is stored per overrider, so one of the two is wrong: `f(b, y)`
   called `f(C, X)` with a `B` and threw `std::bad_cast`.
2. **Selection depends on registration order** (`selectionOk`; rare, it takes
   some 100,000 samples). `is_more_specific` ignores the positions where the
   classes are unrelated, as C++ overload resolution does, so it is not
   transitive. With `E` deriving from `B` and `D`, `D` from `C`, and `p (B, E,
   B)`, `q (D, B, B)`, `r (B, E, A)`, `s (C, E, E)` called with `(E, E, E)`: in
   the order p, q, r, s the library picked `s`; with `s` first it reported an
   ambiguity. Clang rejects the same overload set as ambiguous (GCC picks `s`).

Neither is fixed in `236495d`.
