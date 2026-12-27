-- Copyright (c) 2017-2026 Jean-Louis Leroy
-- Distributed under the Boost Software License, Version 1.0.
-- See accompanying file LICENSE_1_0.txt
-- or copy at http://www.boost.org/LICENSE_1_0.txt)
--
-- Run against openmethod ad871ec
-- (fix: next could call an overrider that does not accept the arguments).

/-!
# Cell indices

`build_dispatch_table` recurses from the last dimension down to dimension 0,
looping over the groups of each, and appends a cell when it reaches
dimension 0: dimension 0 varies fastest. At run time, the cell is found at
`g₀ + g₁·s₁ + … + gₙ·sₙ`, where the stride `s_d` is the product of the
group counts of the dimensions before `d`.

* `index_cells`: the index of the k-th cell appended is k, for all cells.
  So the run-time formula finds the cell that was built for those groups,
  and every slot of the table holds exactly one cell.
* `strided_eq_index`: the strided sum, as the run time accumulates it, is
  the Horner form used in the proof.
-/

namespace Cells

/-- Product of the group counts. -/
def prod : List Nat → Nat
  | [] => 1
  | n :: ns => n * prod ns

/-- The group tuples, in the order `build_dispatch_table` appends the cells:
dimension 0 innermost. -/
def cells : List Nat → List (List Nat)
  | [] => [[]]
  | n :: ns => (cells ns).flatMap fun rest => (List.range n).map fun g => g :: rest

/-- The cell index, in Horner form. -/
def index : List Nat → List Nat → Nat
  | g :: gs, n :: ns => g + n * index gs ns
  | _, _ => 0

/-- The cell index as the run time computes it: the sum of `g_d · s_d`, the
stride accumulating the product of the group counts so far. -/
def strided : List Nat → List Nat → Nat → Nat
  | g :: gs, n :: ns, s => g * s + strided gs ns (s * n)
  | _, _, _ => 0

theorem strided_mul (gs ns : List Nat) (s : Nat) :
    strided gs ns s = s * index gs ns := by
  induction gs generalizing ns s with
  | nil => cases ns <;> simp [strided, index]
  | cons g gs ih =>
    cases ns with
    | nil => simp [strided, index]
    | cons n ns =>
      simp only [strided, index, ih, Nat.mul_add, Nat.mul_assoc]
      rw [Nat.mul_comm g s]

theorem strided_eq_index (gs ns : List Nat) : strided gs ns 1 = index gs ns := by
  rw [strided_mul, Nat.one_mul]

theorem range_mul (n : Nat) : ∀ m : Nat,
    (List.range m).flatMap (fun r => (List.range n).map fun g => g + n * r) =
      List.range (n * m)
  | 0 => by simp
  | m + 1 => by
    rw [List.range_succ, List.flatMap_append, range_mul n m, Nat.mul_succ, List.range_add]
    simp [Nat.add_comm]

/-- The k-th cell built has index k. -/
theorem index_cells : ∀ ns : List Nat,
    (cells ns).map (fun gs => index gs ns) = List.range (prod ns)
  | [] => by simp [cells, index, prod]
  | n :: ns => by
    have ih := index_cells ns
    simp only [cells, prod, List.map_flatMap, List.map_map]
    have : (cells ns).flatMap (fun rest =>
          (List.range n).map ((fun gs => index gs (n :: ns)) ∘ fun g => g :: rest)) =
        ((cells ns).map fun gs => index gs ns).flatMap
          (fun r => (List.range n).map fun g => g + n * r) := by
      rw [List.flatMap_map]
      rfl
    rw [this, ih, range_mul]

/-- Hence the cells have pairwise distinct indices, and fill the table. -/
theorem index_cells_nodup (ns : List Nat) :
    ((cells ns).map fun gs => index gs ns).Nodup := by
  rw [index_cells]
  exact List.nodup_range

theorem cells_length (ns : List Nat) : (cells ns).length = prod ns := by
  have := congrArg List.length (index_cells ns)
  simpa using this

end Cells
