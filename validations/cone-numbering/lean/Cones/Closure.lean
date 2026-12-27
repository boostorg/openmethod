-- Copyright (c) 2017-2026 Jean-Louis Leroy
-- Distributed under the Boost Software License, Version 1.0.
-- See accompanying file LICENSE_1_0.txt
-- or copy at http://www.boost.org/LICENSE_1_0.txt)
--
-- Run against openmethod f03dbcf
-- (refactor: name the compiler's class closures for what they hold (#160)).

/-!
# When a range of the numbering is the cone

`number_classes` numbers the classes in depth-first preorder, each under one
of its direct bases. The classes numbered under a class `c` form a range
`S` of the numbering that contains `c` and lies inside the cone of `c`. The
compiler keeps `S` as the cone when no edge of `direct_derived` leaves it:
the lowest and highest numbers such an edge reaches, `lo` and `hi`, both fall
inside the range.

`cone_eq_of_closed`: a set that contains `c`, lies inside its cone and that
no edge leaves is the cone.
`closed_of_cone_eq`: conversely, no edge leaves the cone. So the compiler
collects a `split_cone` only for a cone that is not its range.
`test_iff_closed`: the test on `lo` and `hi` says exactly that no edge leaves
the range.

That `lo` and `hi` are the bounds of the edges leaving the range - computed
in reverse preorder, from a class's own edges and its children's bounds - is
checked by the Quint model, `cones.qnt`.
-/

namespace Closure

/-- `Reach E c y`: `y` is `c`, or derives from it through edges `E x y`
(`y` is in the `direct_derived` of `x`). The cone of `c`. -/
inductive Reach {α : Type} (E : α → α → Prop) (c : α) : α → Prop
  | refl : Reach E c c
  | step {x y : α} : Reach E c x → E x y → Reach E c y

theorem cone_eq_of_closed {α : Type} (E : α → α → Prop) (c : α) (S : α → Prop)
    (hc : S c) (hin : ∀ y, S y → Reach E c y)
    (hclosed : ∀ x y, S x → E x y → S y) :
    ∀ y, Reach E c y ↔ S y := by
  intro y
  constructor
  · intro h
    induction h with
    | refl => exact hc
    | step _ he ih => exact hclosed _ _ ih he
  · exact hin y

theorem closed_of_cone_eq {α : Type} (E : α → α → Prop) (c : α) (S : α → Prop)
    (heq : ∀ y, Reach E c y ↔ S y) :
    ∀ x y, S x → E x y → S y := by
  intro x y hx he
  exact (heq y).mp (Reach.step ((heq x).mpr hx) he)

/-- The test of `number_classes`, `lo == i && hi < i + size`. `pre` numbers
the classes; the range is `[i, i + n)` with `i = pre c`; `lo` and `hi` bound
`i` and the number of every class `y` an edge reaches from the range (`T y`),
and each is attained by one of them. -/
theorem test_iff_closed {α : Type} (pre : α → Nat) (T : α → Prop)
    (i n lo hi : Nat) (hn : 0 < n)
    (hlo : lo ≤ i)
    (hbound : ∀ y, T y → lo ≤ pre y ∧ pre y ≤ hi)
    (hlo_at : lo = i ∨ ∃ y, T y ∧ pre y = lo)
    (hhi_at : hi = i ∨ ∃ y, T y ∧ pre y = hi) :
    (lo = i ∧ hi < i + n) ↔ ∀ y, T y → i ≤ pre y ∧ pre y < i + n := by
  constructor
  · intro ⟨h1, h2⟩ y hy
    have := hbound y hy
    omega
  · intro h
    constructor
    · rcases hlo_at with h' | ⟨y, hy, h'⟩
      · exact h'
      · have := h y hy
        omega
    · rcases hhi_at with h' | ⟨y, hy, h'⟩
      · omega
      · have := h y hy
        omega

end Closure
