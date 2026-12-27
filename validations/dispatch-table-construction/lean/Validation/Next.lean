-- Copyright (c) 2017-2026 Jean-Louis Leroy
-- Distributed under the Boost Software License, Version 1.0.
-- See accompanying file LICENSE_1_0.txt
-- or copy at http://www.boost.org/LICENSE_1_0.txt)
--
-- Run against openmethod ad871ec
-- (fix: next could call an overrider that does not accept the arguments).

import Validation.Selection

/-!
# `next`

What `next` calls from an overrider `x`: the best of the applicable
overriders `x` is more specific than.

* `uni_next_constant`: with a single virtual parameter, the candidates for
  `next` are the same in every cell where `x` applies, so a single function
  pointer per overrider is enough. `initialize()` asserts this.
* The counterexample: with two virtual parameters and multiple inheritance,
  they differ, so `next` must be selected per cell.
* `lookup_build`: the per-overrider table that `build_dispatch_table` builds,
  starting from a single value and switching to a table on the first cell
  that computes another one, returns the right value in every cell where the
  overrider applies.
-/

namespace Next

open Selection

/-! ## One virtual parameter -/

section Uni

variable {C : Type} [DecidableEq C] (le : C → C → Bool)

/-- With one parameter, `is_more_specific` is strict derivation. -/
theorem moreSpecific_single (x y : C) :
    moreSpecific le [x] [y] = (decide (x ≠ y) && le x y) := by
  by_cases h : x = y
  · subst h; simp [moreSpecific, moreSpecificAux]
  · by_cases hl : le x y = true
    · simp [moreSpecific, moreSpecificAux, h, hl]
    · by_cases hl' : le y x = true <;> simp [moreSpecific, moreSpecificAux, h, hl, hl']

/-- The candidates for `next` from overrider `x` (a class) for the argument
`a`: the overriders that apply to `a` and that `x` is more specific than. -/
def nextCands (ovs : List C) (a x : C) : List C :=
  ovs.filter fun y => le a y && moreSpecific le [x] [y]

/-- If `x` applies to both `a` and `a'`, its `next` candidates are the same
for both: `x` beats only overriders it derives from, and they apply wherever
it does. -/
theorem uni_next_constant (trans : ∀ x y z, le x y = true → le y z = true → le x z = true)
    (ovs : List C) (a a' x : C) (ha : le a x = true) (ha' : le a' x = true) :
    nextCands le ovs a x = nextCands le ovs a' x := by
  unfold nextCands
  apply List.filter_congr
  intro y _
  rw [moreSpecific_single]
  by_cases h : le x y = true
  · simp [trans a x y ha h, trans a' x y ha' h]
  · simp [h]

end Uni

/-! ## Two virtual parameters: the counterexample

`B` and `C` derive from `A`, `D` from `B` and `C`, `Y` from `X`. The
overriders are `f(A, X)`, `f(B, Y)` and `f(C, X)`. -/

namespace Example

/-- A, B, C, D, X, Y -/
abbrev Cls := Fin 6

def A : Cls := 0
def B : Cls := 1
def C : Cls := 2
def D : Cls := 3
def X : Cls := 4
def Y : Cls := 5

def le (x y : Cls) : Bool :=
  x == y ||
  (y == A && (x == B || x == C || x == D)) ||
  (x == D && (y == B || y == C)) ||
  (x == Y && y == X)

/-- f(A, X), f(B, Y), f(C, X) -/
def overrider : Fin 3 → List Cls
  | 0 => [A, X]
  | 1 => [B, Y]
  | 2 => [C, X]

def beats (i j : Fin 3) : Bool := moreSpecific le (overrider i) (overrider j)

def applies (args : List Cls) (i : Fin 3) : Bool :=
  (List.zip args (overrider i)).all fun (a, o) => le a o

def candidates (args : List Cls) : List (Fin 3) :=
  [0, 1, 2].filter (applies args)

/-- What `next` calls from `x`, per cell. -/
def nextOf (x : Fin 3) (args : List Cls) : Res (Fin 3) :=
  select beats ((candidates args).filter (beats x))

/-- f(B, Y) is the best overrider for both (B, Y) and (D, Y)... -/
example : select beats (candidates [B, Y]) = .ov 1 := by decide
example : select beats (candidates [D, Y]) = .ov 1 := by decide

/-- ...but its `next` is f(A, X) for the first and f(C, X) for the second:
f(B, Y) beats f(C, X), as B and C are unrelated and Y derives from X. -/
example : nextOf 1 [B, Y] = .ov 0 := by decide
example : nextOf 1 [D, Y] = .ov 2 := by decide

end Example

/-! ## The table of `next`s

`build_dispatch_table` walks the cells in index order. For each candidate `x`
of cell `k`, it computes the `next` of `x` for that cell, `v k`, and: records
it if it is the first; on the first value that differs, switches to a table
filled with the first value for the cells walked so far; then, if there is a
table, pads it to `k + 1` entries and stores `v k` at `k`. After the last
cell, a table is padded to the number of cells. `v k = none` when `x` is not
a candidate of cell `k`. -/

section Table

variable {R : Type} [DecidableEq R]

structure State (R : Type) where
  first : Option R
  table : List R

def pad (l : List R) (n : Nat) (v : R) : List R :=
  l ++ List.replicate (n - l.length) v

def step (st : State R) (k : Nat) : Option R → State R
  | none => st
  | some nx =>
    match st.first with
    | none => ⟨some nx, []⟩
    | some f =>
      let t := if st.table = [] ∧ nx ≠ f then List.replicate k f else st.table
      if t = [] then ⟨some f, t⟩ else ⟨some f, (pad t (k + 1) f).set k nx⟩

def walk (v : Nat → Option R) (m : Nat) : State R :=
  (List.range m).foldl (fun st k => step st k (v k)) ⟨none, []⟩

def build (v : Nat → Option R) (n : Nat) : State R :=
  let st := walk v n
  match st.first with
  | some f => if st.table = [] then st else ⟨some f, pad st.table n f⟩
  | none => st

/-- What `next<x>` calls in cell `k`: the pointer, or the table entry. -/
def lookup (st : State R) (k : Nat) : Option R :=
  if st.table = [] then st.first else st.table[k]?

omit [DecidableEq R] in
theorem pad_length (l : List R) (n : Nat) (v : R) :
    (pad l n v).length = max l.length n := by
  simp [pad]; omega

omit [DecidableEq R] in
theorem pad_getElem? (l : List R) (n : Nat) (v : R) (k : Nat) (h : k < l.length) :
    (pad l n v)[k]? = l[k]? := by
  simp [pad, List.getElem?_append_left h]

/-- The invariant after walking cells `0 .. m-1`. -/
structure Inv (v : Nat → Option R) (m : Nat) (st : State R) : Prop where
  none_first : st.first = none → ∀ k < m, v k = none
  none_table : st.first = none → st.table = []
  some_pos : ∀ f, st.first = some f → 0 < m
  single : ∀ k < m, ∀ nx, v k = some nx → st.table = [] → st.first = some nx
  table : ∀ k < m, ∀ nx, v k = some nx → st.table ≠ [] → st.table[k]? = some nx
  length : st.table.length ≤ m

theorem walk_succ (v : Nat → Option R) (m : Nat) :
    walk v (m + 1) = step (walk v m) m (v m) := by
  simp [walk, List.range_succ, List.foldl_append]

theorem inv_walk (v : Nat → Option R) : ∀ m, Inv v m (walk v m)
  | 0 => by
    constructor <;> simp [walk]
  | m + 1 => by
    have ih := inv_walk v m
    rw [walk_succ]
    generalize hst : walk v m = st at ih
    cases hv : v m with
    | none =>
      simp only [step]
      constructor
      · intro h k hk
        by_cases hkm : k < m
        · exact ih.none_first h k hkm
        · have : k = m := by omega
          subst this; exact hv
      · exact ih.none_table
      · intro f h; have := ih.some_pos f h; omega
      · intro k hk nx hvk ht
        by_cases hkm : k < m
        · exact ih.single k hkm nx hvk ht
        · have : k = m := by omega
          subst this; rw [hv] at hvk; cases hvk
      · intro k hk nx hvk ht
        by_cases hkm : k < m
        · exact ih.table k hkm nx hvk ht
        · have : k = m := by omega
          subst this; rw [hv] at hvk; cases hvk
      · have := ih.length; omega
    | some nx =>
      cases hf : st.first with
      | none =>
        simp only [step, hf]
        constructor
        · intro h; cases h
        · intro h; cases h
        · intro _ _; omega
        · intro k hk nx' hvk _
          by_cases hkm : k < m
          · rw [ih.none_first hf k hkm] at hvk; cases hvk
          · have : k = m := by omega
            subst this; rw [hv] at hvk; cases hvk; rfl
        · intro _ _ _ _ ht; exact absurd rfl ht
        · simp
      | some f =>
        have hpos := ih.some_pos f hf
        simp only [step, hf]
        by_cases ht : st.table = []
        · by_cases hne : nx ≠ f
          · -- the first difference: a table of `f`s, then `nx`
            have hrep : List.replicate m f ≠ [] := by
              simp; omega
            simp only [ht, hne, ne_eq, not_false_eq_true, and_self, ↓reduceIte, hrep]
            have hlen : (pad (List.replicate m f) (m + 1) f).length = m + 1 := by
              rw [pad_length]; simp
            constructor
            · intro h; cases h
            · intro h; cases h
            · intro _ _; omega
            · intro k hk nx' hvk h
              simp only at h
              have := congrArg List.length h
              simp [hlen] at this
            · intro k hk nx' hvk _
              rw [List.getElem?_set]
              by_cases hkm : k = m
              · subst hkm; simp [hlen]; rw [hv] at hvk; cases hvk; rfl
              · simp only [Ne.symm hkm, ↓reduceIte]
                have hk' : k < m := by omega
                rw [pad_getElem? _ _ _ _ (by simp; omega)]
                have := ih.single k hk' nx' hvk ht
                rw [hf] at this; cases this
                simp [hk']
            · simp [hlen]
          · -- the same value again: still no table
            have hnf : nx = f := by
              by_cases h : nx = f
              · exact h
              · exact absurd h hne
            subst hnf
            simp only [ht, ne_eq, not_true_eq_false, and_false, ↓reduceIte]
            constructor
            · intro h; cases h
            · intro h; cases h
            · intro _ _; omega
            · intro k hk nx' hvk _
              by_cases hkm : k < m
              · have := ih.single k hkm nx' hvk ht
                rw [hf] at this; exact this
              · have : k = m := by omega
                subst this; rw [hv] at hvk; cases hvk; rfl
            · intro _ _ _ _ h; exact absurd rfl h
            · simp
        · -- a table already: pad it and store `nx`
          simp only [ht, false_and, ↓reduceIte]
          have hl := ih.length
          have hlen : (pad st.table (m + 1) f).length = m + 1 := by
            rw [pad_length]; omega
          constructor
          · intro h; cases h
          · intro h; cases h
          · intro _ _; omega
          · intro k hk nx' hvk h
            simp only at h
            have := congrArg List.length h
            simp [hlen] at this
          · intro k hk nx' hvk _
            rw [List.getElem?_set]
            by_cases hkm : k = m
            · subst hkm; simp [hlen]; rw [hv] at hvk; cases hvk; rfl
            · simp only [Ne.symm hkm, ↓reduceIte]
              have hk' : k < m := by omega
              have hold := ih.table k hk' nx' hvk ht
              have hklt : k < st.table.length := by
                rcases (List.getElem?_eq_some_iff.mp hold) with ⟨h, _⟩
                exact h
              rw [pad_getElem? _ _ _ _ hklt, hold]
          · simp [hlen]

/-- In every cell where the overrider applies, `next<x>` calls what the
cell computed for it. -/
theorem lookup_build (v : Nat → Option R) (n k : Nat) (hk : k < n) (nx : R)
    (hv : v k = some nx) : lookup (build v n) k = some nx := by
  have inv := inv_walk v n
  unfold build
  generalize hst : walk v n = st at inv
  cases hf : st.first with
  | none =>
    rw [inv.none_first hf k hk] at hv; cases hv
  | some f =>
    simp only [hf]
    by_cases ht : st.table = []
    · simp only [ht, ↓reduceIte, lookup]
      exact inv.single k hk nx hv ht
    · simp only [ht, ↓reduceIte, lookup]
      have hold := inv.table k hk nx hv ht
      have hklt : k < st.table.length := by
        rcases (List.getElem?_eq_some_iff.mp hold) with ⟨h, _⟩
        exact h
      have hne : pad st.table n f ≠ [] := by
        intro h
        have := congrArg List.length h
        rw [pad_length] at this; simp at this; omega
      simp only [hne, ↓reduceIte]
      rw [pad_getElem? _ _ _ _ hklt, hold]

end Table

end Next
