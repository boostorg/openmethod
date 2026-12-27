# Cone numbering

Run against openmethod `f03dbcf` (*refactor: name the compiler's class closures
for what they hold (#160)*).

The *cone* of a class is the class and every class deriving from it. Slot
allocation and dispatch-table construction walk cones, and `is_base_of` asks
whether a class is in one. Since issue #160 (PR #161), `initialize()` in
`include/boost/openmethod/initialize.hpp` no longer stores every cone as a
sorted vector:

- `number_class` numbers the classes in depth-first preorder, each under one
  of its direct bases only, the first of `direct_bases`. The classes numbered
  under a class form a range of `preorder` that starts with the class itself.
- `number_classes` then walks the classes in reverse preorder and computes,
  for each, the lowest and highest numbers (`lo`, `hi`) reached by an edge of
  `direct_derived` leaving the class or any class numbered under it. If both
  fall inside the range, the range is the cone: `cone()` returns it and
  `is_base_of` is one unsigned comparison. Otherwise multiple inheritance has
  made the cone reach a class numbered under another base, and the cone is
  collected the long way into `split_cone`, sorted by number.

## Quint

`cones.qnt`: `init` draws a random class lattice of up to 8 classes (any
lattice, at most two bases per class, or a forest) and, independently, which
direct base each class is numbered under and in what order roots and derived
classes are visited. In the C++ those follow from the registration order and
the sort of `direct_bases`; the model ranges over all of them.

| Invariant | Checks |
|---|---|
| `preorderOk` | the numbering is a preorder: each class once, and the range of a class holds exactly the classes numbered under it |
| `intervalInConeOk` | the range is always inside the cone |
| `coneOk` | `cone()`, the range or `split_cone`, is the cone |
| `isBaseOfOk` | `is_base_of`, with `std::size_t` wrap-around, is derivation, the class itself included |
| `exactOk` | a cone is split exactly when it is not its range |
| `treeOk` | without multiple inheritance, no cone is split |

```bash
quint run cones.qnt --max-steps=1 --max-samples=100000 \
    --invariant=allInvariants --backend=rust
```

100,000 samples take a few seconds. Two coverage checks are expected to fail,
and do within the first samples: `noSplit` (split cones are drawn) and
`noTree` (forests are drawn).

Mutants, each run on 5,000 samples:

| Mutant | Caught by |
|---|---|
| `lo`/`hi` ignore the edges to classes numbered under another base | `coneOk`, `isBaseOfOk`, `exactOk` |
| a class does not take its children's `lo`/`hi` | `coneOk`, `isBaseOfOk`, `exactOk` |
| the test drops `lo == i` | `coneOk`, `isBaseOfOk`, `exactOk` |
| `is_base_of` compares signed, without wrap-around | `isBaseOfOk` |
| the test is `hi <= i + size` | not caught: equivalent |

The last mutant is equivalent, not missed. For `hi` to be `i + size`, an edge
from the range would have to reach the class numbered right after it. That
class is numbered under a tree ancestor of the class, so that ancestor would
be one of its direct bases while also being an ancestor of another of them,
the class at the edge's origin. `direct_bases` is the transitive reduction,
so that cannot happen.

## Lean

`lean/` proves, for all programs (`lake build` there; Lean core only):

| File | Theorem | Proves |
|---|---|---|
| `Closure.lean` | `cone_eq_of_closed` | a set that contains the class, lies inside its cone and that no edge leaves is the cone |
| | `closed_of_cone_eq` | no edge leaves the cone: a cone is split only when it must be |
| | `test_iff_closed` | the test on `lo` and `hi` says exactly that no edge leaves the range |
| `Wrap.lean` | `isBaseOf_wrap` | for any modulus, the unsigned `other->pre - pre < size` is the range test |
| | `isBaseOf_wrap_uint64` | the same on `UInt64` |

What is left to the Quint model: that the recursion numbers the classes in
preorder, and that `lo` and `hi`, computed in reverse preorder from a class's
own edges and its children's bounds, are the bounds of the edges leaving the
range.
