-- Copyright (c) 2017-2026 Jean-Louis Leroy
-- Distributed under the Boost Software License, Version 1.0.
-- See accompanying file LICENSE_1_0.txt
-- or copy at http://www.boost.org/LICENSE_1_0.txt)
--
-- Run against openmethod ad871ec
-- (fix: next could call an overrider that does not accept the arguments).

/-!
# Overrider selection

`is_more_specific` and `select_overrider` from `initialize.hpp`, and the
pairwise elimination that `select_dominant_overriders` did before the fix.

* `moreSpecific_asymm`: `is_more_specific` is asymmetric, given that
  derivation is antisymmetric.
* `select_eq_ov_iff`: `select_overrider` returns an overrider exactly when it
  is more specific than every other candidate.
* `select_perm`: the result does not depend on the order of the candidates,
  i.e. on the order of registration.
* The counterexample at the end: pairwise elimination gives two different
  results for two orders of the same candidates, where `select` finds the
  call ambiguous in both.
-/

namespace Selection

/-- A dispatch table cell, or what `next` calls. -/
inductive Res (α : Type) where
  | notImplemented
  | ambiguous
  | ov (a : α)
  deriving DecidableEq, Repr

section MoreSpecific

variable {C : Type} [DecidableEq C]

/-- `is_more_specific(a, b)`, with `le x y` meaning that `x` derives from `y`
(or is `y`): in a position where the classes differ, `a`'s deriving from `b`'s
makes the result true, unless a later position has `b`'s deriving from `a`'s,
which makes it false. Positions where the classes are unrelated do not count. -/
def moreSpecificAux (le : C → C → Bool) : Bool → List C → List C → Bool
  | r, a :: as, b :: bs =>
    if a = b then moreSpecificAux le r as bs
    else if le a b then moreSpecificAux le true as bs
    else if le b a then false
    else moreSpecificAux le r as bs
  | r, _, _ => r

def moreSpecific (le : C → C → Bool) (a b : List C) : Bool :=
  moreSpecificAux le false a b

theorem moreSpecificAux_asymm (le : C → C → Bool)
    (antisymm : ∀ x y, le x y = true → le y x = true → x = y) :
    ∀ (as bs : List C) (r s : Bool), ¬ (r = true ∧ s = true) →
      moreSpecificAux le r as bs = true → moreSpecificAux le s bs as = true → False
  | a :: as, b :: bs, r, s, hrs, h1, h2 => by
    by_cases hab : a = b
    · subst hab
      simp [moreSpecificAux] at h1 h2
      exact moreSpecificAux_asymm le antisymm as bs r s hrs h1 h2
    · have hba : b ≠ a := fun h => hab h.symm
      by_cases hle : le a b = true
      · have hnle : le b a = false := by
          cases h : le b a
          · rfl
          · exact absurd (antisymm a b hle h) hab
        simp [moreSpecificAux, hba, hnle, hle] at h2
      · by_cases hle' : le b a = true
        · simp [moreSpecificAux, hab, hle, hle'] at h1
        · simp [moreSpecificAux, hab, hba, hle, hle'] at h1 h2
          exact moreSpecificAux_asymm le antisymm as bs r s hrs h1 h2
  | [], [], r, s, hrs, h1, h2 => by
    simp [moreSpecificAux] at h1 h2
    exact hrs ⟨h1, h2⟩
  | [], _ :: _, r, s, hrs, h1, h2 => by
    simp [moreSpecificAux] at h1 h2
    exact hrs ⟨h1, h2⟩
  | _ :: _, [], r, s, hrs, h1, h2 => by
    simp [moreSpecificAux] at h1 h2
    exact hrs ⟨h1, h2⟩

/-- At most one of two overriders is more specific than the other. -/
theorem moreSpecific_asymm (le : C → C → Bool)
    (antisymm : ∀ x y, le x y = true → le y x = true → x = y) (a b : List C) :
    moreSpecific le a b = true → moreSpecific le b a = false := by
  intro h1
  cases h2 : moreSpecific le b a
  · rfl
  · exact (moreSpecificAux_asymm le antisymm a b false false (by simp) h1 h2).elim

end MoreSpecific

section Select

variable {α : Type} [DecidableEq α]

/-- `i` beats every other candidate. -/
def winner (beats : α → α → Bool) (cands : List α) (i : α) : Bool :=
  cands.all fun j => j == i || beats i j

/-- `select_overrider`, without n2216: the first candidate more specific than
all the others, `notImplemented` if there are no candidates, `ambiguous` if
none beats all the others. -/
def select (beats : α → α → Bool) (cands : List α) : Res α :=
  if cands = [] then .notImplemented
  else match cands.find? (winner beats cands) with
    | some i => .ov i
    | none => .ambiguous

/-- The specification of a winner. -/
def Beats (beats : α → α → Bool) (cands : List α) (i : α) : Prop :=
  i ∈ cands ∧ ∀ j ∈ cands, j ≠ i → beats i j = true

theorem winner_iff (beats : α → α → Bool) (cands : List α) (i : α) :
    winner beats cands i = true ↔ ∀ j ∈ cands, j ≠ i → beats i j = true := by
  simp only [winner, List.all_eq_true, Bool.or_eq_true, beq_iff_eq]
  constructor
  · intro h j hj hne
    rcases h j hj with h | h
    · exact absurd h hne
    · exact h
  · intro h j hj
    by_cases hji : j = i
    · exact Or.inl hji
    · exact Or.inr (h j hj hji)

/-- Two winners are the same overrider. -/
theorem winner_unique (beats : α → α → Bool)
    (asymm : ∀ a b, beats a b = true → beats b a = false) (cands : List α) (i i' : α) :
    Beats beats cands i → Beats beats cands i' → i = i' := by
  intro ⟨hi, hwi⟩ ⟨hi', hwi'⟩
  by_cases h : i = i'
  · exact h
  · have h1 := hwi i' hi' (fun e => h e.symm)
    have h2 := hwi' i hi h
    rw [asymm i i' h1] at h2
    exact absurd h2 (by simp)

/-- `select_overrider` returns an overrider exactly when it beats all the
other candidates. -/
theorem select_eq_ov_iff (beats : α → α → Bool)
    (asymm : ∀ a b, beats a b = true → beats b a = false) (cands : List α) (i : α) :
    select beats cands = .ov i ↔ Beats beats cands i := by
  constructor
  · intro h
    unfold select at h
    split at h
    · cases h
    · split at h
      · next j hj =>
        cases h
        have hmem := List.mem_of_find?_eq_some hj
        have hw := List.find?_some hj
        exact ⟨hmem, (winner_iff beats cands i).mp hw⟩
      · cases h
  · intro hb
    have hne : cands ≠ [] := by
      intro e
      rw [e] at hb
      exact absurd hb.1 (by simp)
    unfold select
    simp only [hne, ↓reduceIte]
    cases hf : cands.find? (winner beats cands) with
    | none =>
      have := List.find?_eq_none.mp hf i hb.1
      rw [(winner_iff beats cands i).mpr hb.2] at this
      exact absurd this (by simp)
    | some j =>
      have hj : Beats beats cands j :=
        ⟨List.mem_of_find?_eq_some hf, (winner_iff beats cands j).mp (List.find?_some hf)⟩
      rw [winner_unique beats asymm cands j i hj hb]

omit [DecidableEq α] in
theorem Beats_perm (beats : α → α → Bool) {l l' : List α} (hp : l.Perm l') (i : α) :
    Beats beats l i ↔ Beats beats l' i := by
  simp only [Beats, hp.mem_iff]

/-- The result does not depend on the order of the candidates. -/
theorem select_perm (beats : α → α → Bool)
    (asymm : ∀ a b, beats a b = true → beats b a = false) {l l' : List α}
    (hp : l.Perm l') : select beats l = select beats l' := by
  have hnil : l = [] ↔ l' = [] := by
    constructor
    · intro h; subst h; exact List.Perm.nil_eq hp |>.symm
    · intro h; subst h; exact List.Perm.eq_nil hp
  cases h : select beats l with
  | ov i =>
    exact ((select_eq_ov_iff beats asymm l' i).mpr
      ((Beats_perm beats hp i).mp ((select_eq_ov_iff beats asymm l i).mp h))).symm
  | notImplemented =>
    have : l = [] := by
      unfold select at h
      split at h
      · assumption
      · split at h <;> cases h
    have : l' = [] := hnil.mp this
    simp [select, this]
  | ambiguous =>
    have hl : l ≠ [] := by
      intro e
      simp [select, e] at h
    have hl' : l' ≠ [] := fun e => hl (hnil.mpr e)
    cases h' : select beats l' with
    | ov i =>
      have := (select_eq_ov_iff beats asymm l i).mpr
        ((Beats_perm beats hp i).mpr ((select_eq_ov_iff beats asymm l' i).mp h'))
      rw [h] at this
      cases this
    | notImplemented =>
      simp [select, hl'] at h'
      split at h' <;> cases h'
    | ambiguous => rfl

end Select

/-! ## The order-dependence of pairwise elimination

The program the Quint model found: `B`, `C` derive from `A`; `D` from `C`;
`E` from `B` and `D`. The method takes `(A, B, A)`; its overriders are
p `(B, E, B)`, q `(D, B, B)`, r `(B, E, A)`, s `(C, E, E)`. Called with
`(E, E, E)`, all four apply. -/

namespace Example

/-- A, B, C, D, E -/
abbrev Cls := Fin 5

def A : Cls := 0
def B : Cls := 1
def C : Cls := 2
def D : Cls := 3
def E : Cls := 4

/-- `le x y`: `x` derives from `y`, or is `y`. -/
def le (x y : Cls) : Bool :=
  x == y || y == A ||
  (x == D && y == C) ||
  (x == E && (y == B || y == C || y == D))

/-- p, q, r, s -/
def overrider : Fin 4 → List Cls
  | 0 => [B, E, B]
  | 1 => [D, B, B]
  | 2 => [B, E, A]
  | 3 => [C, E, E]

def beats (i j : Fin 4) : Bool := moreSpecific le (overrider i) (overrider j)

/-- `select_dominant_overriders` before the fix: candidate `i` eliminates every
later candidate it beats, or is eliminated by the first later candidate that
beats it. -/
def eliminate (cands : List (Fin 4)) : Res (Fin 4) :=
  let n := cands.length
  let alive := (List.range n).foldl (fun (alive : List Bool) i =>
    (List.range n).foldl (fun alive j =>
      if i < j && alive.getD i false && alive.getD j false then
        if beats (cands.getD i 0) (cands.getD j 0) then alive.set j false
        else if beats (cands.getD j 0) (cands.getD i 0) then alive.set i false
        else alive
      else alive) alive) (List.replicate n true)
  match (List.range n).filter (fun i => alive.getD i false) with
  | [] => .notImplemented
  | [i] => .ov (cands.getD i 0)
  | _ => .ambiguous

-- s beats p, p beats q, but s and q are incomparable.
example : beats 3 0 = true := by decide
example : beats 0 1 = true := by decide
example : beats 3 1 = false ∧ beats 1 3 = false := by decide

/-- Registered as p, q, r, s, pairwise elimination picks s... -/
example : eliminate [0, 1, 2, 3] = .ov 3 := by decide
/-- ...and registered as s, p, q, r, it finds an ambiguity. -/
example : eliminate [3, 0, 1, 2] = .ambiguous := by decide

/-- `select_overrider` finds an ambiguity whatever the order. -/
example : select beats [0, 1, 2, 3] = .ambiguous := by decide
example : select beats [3, 0, 1, 2] = .ambiguous := by decide

end Example

end Selection
