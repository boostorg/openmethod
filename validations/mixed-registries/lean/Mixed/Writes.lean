-- Copyright (c) 2017-2026 Jean-Louis Leroy
-- Distributed under the Boost Software License, Version 1.0.
-- See accompanying file LICENSE_1_0.txt
-- or copy at http://www.boost.org/LICENSE_1_0.txt)
--
-- Run against openmethod 5f24896
-- (fix: unreferenced trace parameter under MSVC 14.2), in PR #126.

/-!
# The entries one registry writes in the v-tables of another

A method of a registry `R` has a virtual parameter that dispatches in another
registry, `S`. `S` allocates the parameter's slot, in the cone of its class,
and leaves the entries empty; `R` fills them: for each class of the cone, at
the class's v-table plus the slot.

`S` works out the cone from its class records when it is initialized. `R`
works it out again, from the records it finds when *it* is initialized.

`write_reserved`: if every class `R` puts in the cone is one `S` put there,
`R` writes only in the entries `S` reserved for the parameter.
`write_disjoint`: such an entry belongs to no other parameter, whether of
`S`'s own methods or of another registry's.
`reserved_written`: if `R` misses no class, it fills every entry.

`late_record`: without the hypothesis, the conclusion fails. A record
registered after `S` was initialized, which makes one more class derive from
the parameter's, makes `R` write in an entry that `S` gave to another
parameter.
-/

namespace Writes

/-- What `S` built: the cones, and for each parameter that takes a slot in
its v-tables - of its own methods or not - its class and its slot. -/
structure Host (Class Param : Type) where
  /-- `cone v c`: `c` is `v` or derives from it. -/
  cone : Class → Class → Prop
  vp : Param → Class
  slot : Param → Nat
  /-- The contract of the allocator: two parameters that a class needs - it
  is in the cone of both - have different slots. -/
  distinct : ∀ p q c, cone (vp p) c → cone (vp q) c → slot p = slot q → p = q

variable {Class Param : Type}

/-- Slot `s` of the v-table of `c` is the entry `S` reserved for `p`. -/
def Reserved (h : Host Class Param) (p : Param) (c : Class) (s : Nat) : Prop :=
  h.cone (h.vp p) c ∧ s = h.slot p

/-- `R`, with the cones it rebuilt, writes slot `s` of the v-table of `c`
for `p`. -/
def Written (h : Host Class Param) (coneR : Class → Class → Prop)
    (p : Param) (c : Class) (s : Nat) : Prop :=
  coneR (h.vp p) c ∧ s = h.slot p

theorem write_reserved (h : Host Class Param) (coneR : Class → Class → Prop)
    (sub : ∀ v c, coneR v c → h.cone v c) (p : Param) (c : Class) (s : Nat) :
    Written h coneR p c s → Reserved h p c s :=
  fun ⟨hc, hs⟩ => ⟨sub _ _ hc, hs⟩

theorem write_disjoint (h : Host Class Param) (coneR : Class → Class → Prop)
    (sub : ∀ v c, coneR v c → h.cone v c) (p q : Param) (c : Class) (s : Nat) :
    Written h coneR p c s → Reserved h q c s → p = q :=
  fun ⟨hc, hs⟩ ⟨hq, hs'⟩ => h.distinct p q c (sub _ _ hc) hq (hs ▸ hs')

theorem reserved_written (h : Host Class Param) (coneR : Class → Class → Prop)
    (sup : ∀ v c, h.cone v c → coneR v c) (p : Param) (c : Class) (s : Nat) :
    Reserved h p c s → Written h coneR p c s :=
  fun ⟨hc, hs⟩ => ⟨sup _ _ hc, hs⟩

/-! ## The late record

Classes `Animal` (0) and `Dog` (1). `S` was initialized without knowing that
`Dog` derives from `Animal`, so the two cones are disjoint and each of the
two parameters gets slot 0: `bark`, a method of `S` on `Dog` (0), and `poke`,
a method of `R` on `Animal` (1). -/

def late : Host (Fin 2) (Fin 2) where
  cone v c := v = c
  vp p := if p = 0 then 1 else 0
  slot _ := 0
  distinct := by decide

/-- The cones `R` rebuilds once a record says that `Dog` derives from
`Animal`. -/
def lateCone (v c : Fin 2) : Prop := v = c ∨ (v = 0 ∧ c = 1)

/-- `R` writes `poke`'s entry for `Dog` in slot 0 of its v-table: the entry
of `bark`. -/
theorem late_record :
    Written late lateCone 1 1 0 ∧ Reserved late 0 1 0 ∧ ¬ Reserved late 1 1 0 := by
  refine ⟨?_, ?_, ?_⟩
  · exact ⟨Or.inr ⟨rfl, rfl⟩, rfl⟩
  · exact ⟨rfl, rfl⟩
  · intro ⟨hc, _⟩
    have : (0 : Fin 2) = 1 := hc
    exact absurd this (by decide)

end Writes
