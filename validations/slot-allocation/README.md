# Slot allocation

`assign_slots` in `include/boost/openmethod/initialize.hpp` gives each
virtual parameter of each method a slot in the v-tables of the classes that
need it: its own class and the classes deriving from it.

Run against openmethod `ad871ec` (*fix: next could call an overrider that does
not accept the arguments*). The algorithm is unchanged since `236495d`.

- The tree pass: a root whose cone has no class with several direct bases
  heads a tree, and each class's slots follow its parent's.
- The lattice pass: the other classes, widest cone first, then most bases.
  For each parameter, `pick_slot` sweeps the slots no class of the cone uses
  yet and takes the cheapest: the one that adds the fewest entries to the
  cone's v-tables.

The class hierarchy is taken as given; that `augment_classes` recovers it
from the class records is checked in
[../dispatch-table-construction](../dispatch-table-construction).

The cones are walked in a random order, drawn by `init` (`walkKey`):
openmethod walks them in preorder since `20c2267` on `develop`, in address
order before, and the results must not depend on it. How `develop` stores the
cones is modelled in [../cone-numbering](../cone-numbering); here a cone is a
set.

## Quint

`slots.qnt`: `init` draws a random program - up to 7 classes (bases have
lower ids than derived classes) and up to 4 methods of up to 3 virtual
parameters - and the allocation is a pure function of it.

| Invariant | Checks |
|---|---|
| `slotsOk` | every slot a class needs is in its v-table, and no two collide |
| `pickSlotOk` | `pick_slot`'s sweep finds the cheapest free slot, the lowest on ties |
| `treeDenseOk` | a tree class's v-table starts at 0 and is as long as the number of slots it needs |

```bash
quint run slots.qnt --max-steps=1 --max-samples=100000 \
    --invariant=allInvariants --backend=rust
```

Each of these mutants is caught within 5,000 samples:

| Mutant | Caught by |
|---|---|
| `pick_slot` ignores occupied slots | `slotsOk` |
| the sweep's running cost is off by one at slot 1 | `pickSlotOk` |
| a tree class's slots start one past its parent's | `treeDenseOk` |
| a slot is marked used in the class only, not in its cone | `slotsOk` |

## Lean

`lean/` proves, for all programs (`lake build` there; Lean core only):

| File | Theorem | Proves |
|---|---|---|
| `Lattice.lean` | `lattice_distinct_from_empty` | whatever the order of the parameters, and whatever slot `pick_slot` takes as long as no class of the cone uses it, no two parameters a class needs share a slot |
| | `run_assigns` | every parameter gets a slot |
| `Tree.lean` | `tree_distinct` | along the chain from a root to a class, the slots of two different parameters differ |
| | `tree_dense` | they all lie below the number of parameters of the chain: the v-table has no hole |

So `pick_slot`'s cost function affects only the size of the v-tables, never
their correctness. What is left to the Quint model: that the cost sweep finds
the cheapest slot, and that a lattice class's cone contains no tree class, so
the two passes never share a v-table.
