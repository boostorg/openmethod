-- Copyright (c) 2017-2026 Jean-Louis Leroy
-- Distributed under the Boost Software License, Version 1.0.
-- See accompanying file LICENSE_1_0.txt
-- or copy at http://www.boost.org/LICENSE_1_0.txt)
--
-- Run against openmethod ad871ec
-- (fix: next could call an overrider that does not accept the arguments).

/-!
# The tree pass

In a tree (a root whose cone has no class with several direct bases), the
classes a class needs slots for are the chain from the root down to it. Each
class's parameters get the slots that follow its parent's: with `ks` the
number of parameters of each class of the chain, the `j`-th parameter of the
`i`-th class gets slot `pre ks i + j`, `pre` being the prefix sum, and the
v-table of the last class ends at `sum ks`.

`tree_distinct`: the slots of two different parameters of the chain differ.
`tree_dense`: they all lie in `0 .. sum ks - 1`: the v-table is exactly as
long as the number of parameters the class needs.
-/

namespace Tree

/-- The sum of the first `i` counts: where the slots of the `i`-th class of
the chain start. -/
def pre : List Nat → Nat → Nat
  | k :: ks, i + 1 => k + pre ks i
  | _, _ => 0

def sum : List Nat → Nat
  | [] => 0
  | k :: ks => k + sum ks

theorem pre_succ : ∀ (ks : List Nat) (i : Nat) (h : i < ks.length),
    pre ks (i + 1) = pre ks i + ks[i]
  | k :: ks, 0, _ => by simp [pre]
  | k :: ks, i + 1, h => by
    simp only [List.length_cons] at h
    simp only [pre]
    rw [pre_succ ks i (by omega)]
    simp [Nat.add_assoc]

theorem pre_mono : ∀ (ks : List Nat) (i i' : Nat), i ≤ i' → pre ks i ≤ pre ks i'
  | [], _, _, _ => by simp [pre]
  | k :: ks, 0, _, _ => by simp [pre]
  | k :: ks, i + 1, 0, h => by omega
  | k :: ks, i + 1, i' + 1, h => by
    simp only [pre]
    have := pre_mono ks i i' (by omega)
    omega

theorem pre_le_sum : ∀ (ks : List Nat) (i : Nat), pre ks i ≤ sum ks
  | [], _ => by simp [pre, sum]
  | k :: ks, 0 => by simp [pre]
  | k :: ks, i + 1 => by
    simp only [pre, sum]
    have := pre_le_sum ks i
    omega

/-- The slot of the `j`-th parameter of the `i`-th class of the chain. -/
def slot (ks : List Nat) (i j : Nat) : Nat := pre ks i + j

theorem slot_lt_pre_succ (ks : List Nat) (i j : Nat) (hi : i < ks.length) (hj : j < ks[i]) :
    slot ks i j < pre ks (i + 1) := by
  rw [pre_succ ks i hi]; simp [slot]; omega

theorem tree_dense (ks : List Nat) (i j : Nat) (hi : i < ks.length) (hj : j < ks[i]) :
    slot ks i j < sum ks :=
  Nat.lt_of_lt_of_le (slot_lt_pre_succ ks i j hi hj) (pre_le_sum ks (i + 1))

theorem lt_case (ks : List Nat) (i j i' j' : Nat) (hi : i < ks.length) (hj : j < ks[i])
    (hlt : i < i') : slot ks i j < slot ks i' j' := by
  have h1 := slot_lt_pre_succ ks i j hi hj
  have h2 := pre_mono ks (i + 1) i' hlt
  simp [slot] at *
  omega

theorem tree_distinct (ks : List Nat) (i j i' j' : Nat)
    (hi : i < ks.length) (hj : j < ks[i]) (hi' : i' < ks.length) (hj' : j' < ks[i'])
    (h : slot ks i j = slot ks i' j') : i = i' ∧ j = j' := by
  rcases Nat.lt_trichotomy i i' with hlt | heq | hgt
  · exact absurd h (Nat.ne_of_lt (lt_case ks i j i' j' hi hj hlt))
  · subst heq
    simp [slot] at h
    exact ⟨rfl, h⟩
  · exact absurd h.symm (Nat.ne_of_lt (lt_case ks i' j' i j hi' hj' hgt))

end Tree
