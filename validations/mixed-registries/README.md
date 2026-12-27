# Mixed registries

A method of one registry, `R`, may have a virtual parameter that dispatches
in another, `S`. `mixed.qnt` models how the two cooperate, in
`include/boost/openmethod/initialize.hpp` and `core.hpp`.

Run against openmethod `8d89571` (*allow virtual parameters with foreign
registries*), which is PR #126, squashed. Two commits of the PR are named below:
`7ef422f` (*fix: a method's registry read class records its parameter's registry
never saw*) fixes what the model found in its parent, `5f24896`; see *Findings*.
They are not in the history of `develop`: get them with
`git fetch https://github.com/boostorg/openmethod refs/pull/126/head`.
The previous version of this directory models the code before
the fix. `--main=asis` and its variants still do.

- `S`'s `initialize()` maps the parameter's class, allocates its slot in the
  cone of that class, leaves the entries empty, and publishes the slot and
  its generation in every copy of the parameter's record
  (`augment_foreign_parameters`, `commit_global_data`).
- `R`'s `initialize()` checks the generation, reads `S`'s class records to
  rebuild `S`'s lattice (`foreign_classes`), and writes its groups in `S`'s
  v-tables, at `*static_vptr + slot`.
- A call, under `runtime_checks`, checks that `R` is initialized and that
  `S`'s generation is the one `R` built from (`check_foreign_parameters`).

Unlike the other models, this one has a history. `init` draws a hierarchy of
4 classes in `S`, up to 2 parameters of `S`'s own methods, 2 foreign
parameters and two class registrations; then up to 12 steps, in any order:
either registry is initialized or finalized, a module registers classes
(`use_classes`) or a copy of a method, a module's classes are unregistered,
an overrider is added to `R`.

Two things are abstracted, because the other models check them:

- What `R` writes for a class is the set of overriders applicable to it, not
  a group number: see [../dispatch-table-construction](../dispatch-table-construction).
- The allocator is any allocator that gives the parameters a class needs
  distinct slots (a free slot of the cone, drawn at random): see
  [../slot-allocation](../slot-allocation).

## Invariants

| Invariant | Checks |
|---|---|
| `noMissingBase` | every base a record `R` reads declares is a class `R` knows (the `BOOST_ASSERT` in `foreign_classes`) |
| `noStrayWrite` | `R` writes only in the entries `S` reserved for the parameter, in a live v-table |
| `callOk` | a call that passes the checks reads, for an object of any class that still has a v-table pointer, the overriders `R` had when it was initialized that apply to the class |
| `copiesOk` | the copies of a parameter's record agree on the slot, the one `S` allocated |
| `nativeOk` | the entries of `S`'s own methods are still there |
| `slotsOk` | no two parameters a class needs share a slot (the abstract allocator) |

`allInvariants` is all of them.

## Running

Two parameters select what is modelled, and `--main` selects a combination.

`MODE` is how `R` reads `S`'s class records:

- 0, as the C++ did before `7ef422f`: the records whose `static_vptr` is set;
- 1, the records `S` stamped with its generation when it was initialized;
- 2, the same, and `R` refuses to go on unless it finds as many as `S` stamped;
- 3, as the C++ does since the fix (`7ef422f`): all the records, and `R`
  refuses to go on (`parameter_registry_not_initialized`) if one lacks `S`'s
  stamp or if there are not as many as `S` stamped.

`CONTRACT` is the rule of `use_classes`, "a class and its direct bases must be
listed together", required of the registrations present whenever a registry
is initialized:

- 0, not required;
- 1, required among the registered classes: a direct base may be left
  unregistered altogether;
- 2, to the letter: every direct base is registered, with the class;
- 3, the rule as documented since openmethod `972cf37` (#162): the cone of
  every class that a method takes as a virtual parameter, now or later, is
  registered in full, each class with its direct bases in the cone. A base
  that is in no such cone need not be registered.

| `--main` | `MODE` | `CONTRACT` |
|---|---|---|
| `asis` | 0 | 0 |
| `asis_induced` | 0 | 1 |
| `asis_strict` | 0 | 2 |
| `asis_cone` | 0 | 3 |
| `counted_cone` | 2 | 3 |
| `fixed` | 3 | 0 |
| `fixed_cone` | 3 | 3 |
| `stamped` | 1 | 1 |
| `counted` | 2 | 1 |

```bash
quint run mixed.qnt --main=fixed --max-steps=12 --max-samples=100000 \
    --invariant=allInvariants --backend=rust
```

100,000 samples take a few seconds to half a minute.

| | `asis` | `asis_induced` | `asis_strict` | `stamped` | `counted` |
|---|---|---|---|---|---|
| `noStrayWrite`, `nativeOk` | fail | hold | hold | hold | hold |
| `noMissingBase` | fails | fails | fails, only after an unload | holds | holds |
| `callOk` | fails | fails, only after an unload | fails, only after an unload | fails | holds |
| `copiesOk`, `slotsOk` | hold | hold | hold | hold | hold |

`asis_cone` behaves as `asis_induced`: `noStrayWrite` and `nativeOk` hold,
`noMissingBase` fails, and `callOk` fails only after an unload.
`counted_cone` holds every invariant (300,000 samples), `counted` too (3 million).

`callOk` fails rarely in `asis_induced` and `asis_strict`: about once in a million
samples, so 100,000 samples usually miss it.

"Only after an unload": with `unregisterClasses` removed from `step`, the
invariant holds on 3 million samples.

Seeds that reproduce the failures, with the default of one sample
(`quint run mixed.qnt --main=MAIN --max-steps=12 --invariant=INVARIANT
--backend=rust --seed=SEED`):

| `--main` | Invariant | Seed |
|---|---|---|
| `asis` | `noMissingBase` | `0x3ae99d4b91d64263` |
| `asis` | `noStrayWrite` | `0xbd3e2b5984ee98ff` |
| `asis` | `callOk` | `0x8f8375d1bf3bd283` |
| `asis` | `nativeOk` | `0x84374dd5a9412b2` |
| `asis_induced` | `callOk` | `0x1d3c9b594db04e7e` |
| `asis_strict` | `noMissingBase` | `0xd2938def4e284cc` |
| `asis_strict` | `callOk` | `0x47accdc75323bafd` |

Three coverage checks are expected to fail, and do in every mode: `noCall`
(calls pass the checks), `noCallAfterLateClasses` (they still do after a
module registered classes) and `noGroupOfTwo` (with several overriders).

Mutants of the `counted` mode, each caught within 5,000 samples:

| Mutant | Caught by |
|---|---|
| `finalize()` does not change the generation | `callOk` |
| `R` does not check the generation | `noStrayWrite`, `callOk`, `nativeOk` |
| the call does not check the generation | `callOk`, as a runtime error: it reads a cone `S` has not built |
| every copy gets the slot of the first record | `noStrayWrite`, `callOk`, `copiesOk`, `nativeOk` |
| a slot is marked used in the class only, not in its cone | `callOk`, `nativeOk`, `slotsOk` |
| `R` takes the slot from the first record, whatever the parameter | `noStrayWrite`, `callOk`, `nativeOk` |
| `R` does not overwrite an entry it wrote before | `callOk` |

## Lean

`lean/` proves, for all programs (`lake build` there; Lean core only):

| File | Theorem | Proves |
|---|---|---|
| `Writes.lean` | `write_reserved` | if every class `R` puts in the parameter's cone is one `S` put there, `R` writes only in the entries `S` reserved for the parameter |
| | `write_disjoint` | such an entry belongs to no other parameter, given that the allocator gives the parameters a class needs distinct slots |
| | `reserved_written` | if `R` misses no class of the cone, it fills every entry |
| | `late_record` | finding 3 below: without the hypothesis, `R` writes in the entry of another parameter |

So the whole question is whether `R` rebuilds the lattice `S` built. That is
what the Quint model samples, over the histories.

## Findings on 5f24896, fixed in 7ef422f

`R` reads `S`'s class list as it is when `R` is initialized, not as it was
when `S` was. The generation tells `R` that `S` has not been initialized
again; nothing tells it that `S`'s class list has changed since. Every
failure below needs registrations of `S` to come or go after `S` was
initialized, and `R` to be initialized again without `S`.

A program that keeps to the contract of `use_classes` to the letter, and
never unloads a module, is safe: `asis_strict` without `unregisterClasses`
holds every invariant.

1. **A record names a base `R` does not have** (`noMissingBase`). Confirmed
   in C++, in a program that leaves a direct base unregistered at first
   (`CONTRACT` 1): `S` has `use_classes<Animal, Dog, S>`, and `Dog` also
   derives from `Pet`, which no method uses. A module then registers
   `use_classes<Pet, Dog, S>`. The new record of `Dog` shares the
   `static_vptr` of the old one, so `R` reads it, but not that of `Pet`,
   whose `static_vptr` is null. The assertion in `foreign_classes` fails;
   with `NDEBUG`, the program dereferences the end iterator and crashes.
   To the letter of the contract, the same takes an unload: the module that
   registered the bases is unloaded and loaded again, while a record of the
   derived class stays.
2. **An entry is left as it was** (`callOk`). Only after an unload: the
   registration that told `S` that a class derives from the parameter's is
   unregistered, another one for the same class stays or comes back. `R` no
   longer puts the class in the cone and does not write its entry, which
   keeps what it held: nothing, or the function `R` wrote the last time.
3. **Outside the contract, `R` writes in an entry that is not the
   parameter's** (`noStrayWrite`, `nativeOk`, in `asis` only). `S` has
   `Animal` and `Dog` registered separately, which the contract forbids, so
   it does not know that `Dog` derives from `Animal`; `bark`, a method of
   `S` on `Dog`, and `poke`, a method of `R` on `Animal`, both get slot 0.
   A module then registers `use_classes<Animal, Dog, S>`, and `R` writes
   `poke`'s entry in slot 0 of `Dog`'s v-table: `bark(dog)` calls `poke`'s
   overrider. Confirmed in C++; `Writes.lean` has it as `late_record`.

Where the `static_vptr` of a class is not shared between modules (hidden
visibility, Windows), a late record has a null one and `R` ignores it.

Under the documented rule (`asis_cone`), finding 1 remains without any
unload, because the rule lets a base outside every cone stay unregistered but
does not forbid registering it later. With `3 : 2 : 1 : 0` and parameters on
`2` and `3`, the registrations `(0, 2)` and `(2, 3)` satisfy the rule. A
module that later registers `(0, 1, 2, 3)` makes `R` read a record of `2`
whose base `1` it does not have.

These are fixed in `7ef422f` (`foreign_classes_changed`), which is mode 3:
`fixed`, with no contract assumed, holds every invariant on 3 million samples,
`fixed_cone` on 300,000, and `fixed` holds on every seed in the table above.

The `counted` mode is another possible way to report these: `S` stamps the
records it read with its generation and remembers how many there were; `R`
reads the stamped records only, and reports that `S` must be initialized
again if their number has changed. The model finds nothing against it.
