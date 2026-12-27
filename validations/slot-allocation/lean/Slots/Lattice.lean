-- Copyright (c) 2017-2026 Jean-Louis Leroy
-- Distributed under the Boost Software License, Version 1.0.
-- See accompanying file LICENSE_1_0.txt
-- or copy at http://www.boost.org/LICENSE_1_0.txt)
--
-- Run against openmethod ad871ec
-- (fix: next could call an overrider that does not accept the arguments).

/-!
# The lattice pass

For each parameter of class `c`, in some order, `assign_slots` computes the
slots used by any class in the cone of `c` (the `unavailable` bitset), lets
`pick_slot` choose a slot outside it, and marks that slot used in every
class of the cone.

`lattice_distinct`: whatever the order of the parameters, and whatever slot
`pick_slot` chooses as long as it is not unavailable, no two parameters a
class needs share a slot. A class needs a slot for each parameter whose class
is the class itself or one of its bases: whose cone it is in.

So the cost function only affects the size of the v-tables, never their
correctness.
-/

namespace Lattice

variable {K P : Type} [DecidableEq P]

/-- The allocation so far: the slots each class uses, and each parameter's. -/
structure State (K P : Type) where
  used : K → List Nat
  slot : P → Option Nat

/-- `inCone c d`: `d` is `c` or derives from it. -/
def assign (inCone : K → K → Bool) (classOf : P → K) (st : State K P) (p : P) (s : Nat) :
    State K P where
  used d := if inCone (classOf p) d then s :: st.used d else st.used d
  slot q := if q = p then some s else st.slot q

/-- A slot `pick_slot` may choose for parameter `p`: none of the classes of the
cone of `p`'s class uses it. -/
def Free (inCone : K → K → Bool) (classOf : P → K) (st : State K P) (p : P) (s : Nat) : Prop :=
  ∀ d, inCone (classOf p) d = true → s ∉ st.used d

/-- Allocate the parameters in order, `pick` choosing each slot. -/
def run (inCone : K → K → Bool) (classOf : P → K) (pick : State K P → P → Nat) :
    List P → State K P → State K P
  | [], st => st
  | p :: ps, st => run inCone classOf pick ps (assign inCone classOf st p (pick st p))

variable (inCone : K → K → Bool) (classOf : P → K)

/-- `used` is what the parameters' slots say it is. -/
def Consistent (st : State K P) : Prop :=
  ∀ d s, s ∈ st.used d ↔ ∃ q, st.slot q = some s ∧ inCone (classOf q) d = true

/-- No two parameters needed by a class share a slot. -/
def Distinct (st : State K P) : Prop :=
  ∀ x p q s, p ≠ q → st.slot p = some s → st.slot q = some s →
    inCone (classOf p) x = true → inCone (classOf q) x = true → False

theorem assign_consistent (st : State K P) (p : P) (s : Nat)
    (hp : st.slot p = none) (hc : Consistent inCone classOf st) :
    Consistent inCone classOf (assign inCone classOf st p s) := by
  intro d t
  simp only [assign]
  constructor
  · intro h
    by_cases hd : inCone (classOf p) d = true
    · simp only [hd, ↓reduceIte] at h
      rcases List.mem_cons.mp h with h | h
      · exact ⟨p, by simp [h], hd⟩
      · obtain ⟨q, hq, hqd⟩ := (hc d t).mp h
        have hqp : q ≠ p := by intro e; subst e; rw [hp] at hq; cases hq
        exact ⟨q, by simp [hqp, hq], hqd⟩
    · simp only [hd, Bool.false_eq_true, ↓reduceIte] at h
      obtain ⟨q, hq, hqd⟩ := (hc d t).mp h
      have hqp : q ≠ p := by intro e; subst e; exact hd hqd
      exact ⟨q, by simp [hqp, hq], hqd⟩
  · rintro ⟨q, hq, hqd⟩
    by_cases hqp : q = p
    · subst hqp
      simp at hq
      subst hq
      simp [hqd]
    · simp only [hqp, ↓reduceIte] at hq
      have := (hc d t).mpr ⟨q, hq, hqd⟩
      split <;> simp [this]

theorem assign_distinct (st : State K P) (p : P) (s : Nat)
    (hc : Consistent inCone classOf st) (hd : Distinct inCone classOf st)
    (hfree : Free inCone classOf st p s) :
    Distinct inCone classOf (assign inCone classOf st p s) := by
  intro x a b t hab ha hb hax hbx
  simp only [assign] at ha hb
  by_cases hap : a = p
  · subst hap
    have hbp : b ≠ a := fun e => hab e.symm
    simp only [hbp, ↓reduceIte] at hb
    simp at ha
    subst ha
    exact hfree x hax ((hc x s).mpr ⟨b, hb, hbx⟩)
  · simp only [hap, ↓reduceIte] at ha
    by_cases hbp : b = p
    · subst hbp
      simp at hb
      subst hb
      exact hfree x hbx ((hc x s).mpr ⟨a, ha, hax⟩)
    · simp only [hbp, ↓reduceIte] at hb
      exact hd x a b t hab ha hb hax hbx

/-- Whatever the order, and whatever free slots `pick` chooses, the
parameters' slots are distinct wherever they are needed together. -/
theorem lattice_distinct (pick : State K P → P → Nat)
    (hpick : ∀ st p, Free inCone classOf st p (pick st p)) :
    ∀ (ps : List P) (st : State K P), ps.Nodup → (∀ p ∈ ps, st.slot p = none) →
      Consistent inCone classOf st → Distinct inCone classOf st →
      Distinct inCone classOf (run inCone classOf pick ps st)
  | [], st, _, _, _, hd => hd
  | p :: ps, st, hnd, hnone, hc, hd => by
    simp only [run]
    have hnd' := List.nodup_cons.mp hnd
    apply lattice_distinct pick hpick ps _ hnd'.2
    · intro q hq
      have hqp : q ≠ p := fun e => hnd'.1 (e ▸ hq)
      simp [assign, hqp, hnone q (List.mem_cons_of_mem p hq)]
    · exact assign_consistent inCone classOf st p _ (hnone p List.mem_cons_self) hc
    · exact assign_distinct inCone classOf st p _ hc hd (hpick st p)

/-- Every parameter gets a slot. -/
theorem run_assigns (pick : State K P → P → Nat) :
    ∀ (ps : List P) (st : State K P) (p : P), p ∈ ps →
      ∃ s, (run inCone classOf pick ps st).slot p = some s := by
  intro ps
  induction ps with
  | nil => intro _ _ h; cases h
  | cons q ps ih =>
    intro st p hp
    simp only [run]
    by_cases hin : p ∈ ps
    · exact ih _ p hin
    · have hpq : p = q := by
        rcases List.mem_cons.mp hp with h | h
        · exact h
        · exact absurd h hin
      subst hpq
      -- p is not allocated again after this step
      have keep : ∀ (l : List P) (st' : State K P), p ∉ l →
          (run inCone classOf pick l st').slot p = st'.slot p := by
        intro l
        induction l with
        | nil => intro _ _; rfl
        | cons r l ihl =>
          intro st' hl
          simp only [run]
          rw [ihl _ (fun h => hl (List.mem_cons_of_mem r h))]
          have hpr : p ≠ r := fun e => hl (e ▸ List.mem_cons_self)
          simp [assign, hpr]
      rw [keep ps _ hin]
      exact ⟨pick st p, by simp [assign]⟩

/-- From an empty allocation. -/
theorem lattice_distinct_from_empty (pick : State K P → P → Nat)
    (hpick : ∀ st p, Free inCone classOf st p (pick st p)) (ps : List P) (hnd : ps.Nodup) :
    Distinct inCone classOf (run inCone classOf pick ps ⟨fun _ => [], fun _ => none⟩) := by
  apply lattice_distinct inCone classOf pick hpick ps _ hnd
  · intro _ _; rfl
  · intro d s; simp
  · intro x p q s _ hp; simp at hp

end Lattice
