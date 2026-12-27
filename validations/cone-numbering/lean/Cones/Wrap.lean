-- Copyright (c) 2017-2026 Jean-Louis Leroy
-- Distributed under the Boost Software License, Version 1.0.
-- See accompanying file LICENSE_1_0.txt
-- or copy at http://www.boost.org/LICENSE_1_0.txt)
--
-- Run against openmethod f03dbcf
-- (refactor: name the compiler's class closures for what they hold (#160)).

/-!
# `is_base_of` on a range

When the cone of a class is the range `[p, p + n)` of the numbering,
`is_base_of(other)` is one comparison: `other->pre - pre < cone().size()`,
in `std::size_t`. When `other` is numbered before the class, the subtraction
wraps around to a number at least `W - p`, where `W` is the modulus of
`std::size_t`, and the range ends at most at `W`, so `n ≤ W - p`.

`isBaseOf_wrap`: for any modulus, the unsigned comparison is the range test.
`isBaseOf_wrap_uint64`: the same on `UInt64`, `std::size_t` on a 64-bit
target.
-/

namespace Wrap

theorem isBaseOf_wrap (W p q n : Nat) (hp : p < W) (hq : q < W) (hn : p + n ≤ W) :
    (q + W - p) % W < n ↔ p ≤ q ∧ q < p + n := by
  by_cases h : p ≤ q
  · have e : q + W - p = (q - p) + W := by omega
    rw [e, Nat.add_mod_right, Nat.mod_eq_of_lt (by omega)]
    omega
  · rw [Nat.mod_eq_of_lt (by omega)]
    omega

theorem isBaseOf_wrap_uint64 (p q n : UInt64) (hn : p.toNat + n.toNat ≤ 2 ^ 64) :
    q - p < n ↔ p.toNat ≤ q.toNat ∧ q.toNat < p.toNat + n.toNat := by
  rw [UInt64.lt_iff_toNat_lt, UInt64.toNat_sub]
  have e : 2 ^ 64 - p.toNat + q.toNat = q.toNat + 2 ^ 64 - p.toNat := by
    have := p.toNat_lt
    omega
  rw [e]
  exact isBaseOf_wrap (2 ^ 64) p.toNat q.toNat n.toNat p.toNat_lt q.toNat_lt hn

end Wrap
