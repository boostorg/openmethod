// -*- mode: Bluespec; -*-
//
// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Run against openmethod ad871ec
// (fix: next could call an overrider that does not accept the arguments).
//
// A model of slot allocation, assign_slots() in initialize()
// (include/boost/openmethod/initialize.hpp; the algorithm is unchanged since
// 236495d), checked against declarative specs.
//
// `init` draws a random program - a class lattice and up to four methods of up
// to three virtual parameters - and the state never changes afterwards. The
// allocation is a pure function of it, modelled step by step on the C++:
//
//   tree pass     a root whose cone has no class with several direct bases
//                 heads a tree; each class's slots follow its parent's
//   lattice pass  the other classes, widest cone first, then most bases; for
//                 each parameter, pick_slot's cost sweep over the slots that
//                 no class of the cone uses yet
//
// The class hierarchy is taken as given: that augment_classes recovers it
// from the class records is checked by the dispatch table model
// (../dispatch-table-construction).
//
//   quint run slots.qnt --max-steps=1 --max-samples=100000 \
//       --invariant=allInvariants --backend=rust
//
// Bounds: N classes (base ids lower than derived ones, so a class is
// registered after its bases), <= 4 methods, arity <= 3.

module slots {

  // ---------------------------------------------------------------------------
  // Parameters

  pure val N = 7
  pure val CLASSES = 0.to(N - 1)
  pure val MAX_ARITY = 3
  pure val MAX_METHODS = 4

  // ---------------------------------------------------------------------------
  // State: the program. Drawn by init, never changed.

  var directEdges: Set[(int, int)] // (derived, base)
  var vps: List[List[int]] // the class of each virtual parameter of each method
  var walkKey: List[int] // the order in which cones are walked

  // ---------------------------------------------------------------------------
  // Generic helpers

  pure def toList(s: Set[int]): List[int] =
    range(0, N).select(i => s.contains(i))

  // The order in which a cone is walked: by `walkKey`, then by id. In the C++
  // it is preorder, or address order before openmethod 20c2267; any global
  // order is drawn, so the results must not depend on it.
  def walk(s: Set[int]): List[int] =
    toList(s).foldl([], (acc, x) => {
      val pos = range(0, acc.length()).foldl(acc.length(), (p, i) =>
        if (p == acc.length() and walkKey[acc[i]] * N + acc[i] > walkKey[x] * N + x) i
        else p)
      acc.slice(0, pos).append(x).concat(acc.slice(pos, acc.length()))
    })

  pure def setMax(s: Set[int]): int =
    s.fold(-1, (a, x) => if (x > a) x else a)

  pure def setMin(s: Set[int]): int =
    s.fold(1000000, (a, x) => if (x < a) x else a)

  pure def sum(l: List[int]): int = l.foldl(0, (a, x) => a + x)

  // Insert x after every element whose key is >= its own: an insertion step of
  // a stable sort, descending on `key`.
  pure def insertDesc(l: List[int], x: int, key: int -> int): List[int] = {
    val pos = range(0, l.length()).foldl(l.length(), (p, i) =>
      if (p == l.length() and key.get(l[i]) < key.get(x)) i else p)
    l.slice(0, pos).append(x).concat(l.slice(pos, l.length()))
  }

  pure def sortDesc(l: List[int], key: int -> int): List[int] =
    l.foldl([], (acc, x) => insertDesc(acc, x, key))

  // Transitive bases from (derived, base) edges, bases having lower ids.
  pure def ancestorsOf(edges: Set[(int, int)]): int -> Set[int] =
    range(0, N).foldl(Map(), (anc, i) =>
      anc.put(i, edges.filter(e => e._1 == i).map(e => e._2)
        .fold(Set(), (s, b) => s.union(Set(b)).union(anc.get(b)))))

  // Cartesian product of class sets, as lists.
  pure def product(sets: List[Set[int]]): Set[List[int]] =
    sets.foldl(Set(List()), (acc, s) => acc.map(t => s.map(c => t.append(c))).flatten())

  // ---------------------------------------------------------------------------
  // The hierarchy

  val trueAnc: int -> Set[int] = ancestorsOf(directEdges)

  // Classes deriving from c, c included: transitive_derived.
  val trueCone: int -> Set[int] =
    CLASSES.mapBy(c => CLASSES.filter(d => d == c or trueAnc.get(d).contains(c)))

  // The direct bases: the transitive reduction.
  val trueDirect: int -> Set[int] =
    CLASSES.mapBy(c => trueAnc.get(c).filter(b =>
      not(trueAnc.get(c).exists(x => trueAnc.get(x).contains(b)))))

  // ---------------------------------------------------------------------------
  // augment_methods: every (method, parameter), and each class's used_by_vp

  val params: List[(int, int)] =
    range(0, vps.length()).foldl([], (l, m) =>
      range(0, vps[m].length()).foldl(l, (l2, p) => l2.append((m, p))))

  def vpClass(mp: (int, int)): int = vps[mp._1][mp._2]

  val usedBy: int -> List[(int, int)] =
    CLASSES.mapBy(c => params.select(mp => vpClass(mp) == c))

  // ---------------------------------------------------------------------------
  // assign_slots, tree pass

  val treeRoots: Set[int] = CLASSES.filter(c =>
    trueDirect.get(c) == Set() and trueCone.get(c).forall(d => trueDirect.get(d).size() <= 1))

  val treeClasses: Set[int] = treeRoots.map(r => trueCone.get(r)).flatten()

  // One past the last slot of each tree class: its v-table size.
  val treeEnd: int -> int =
    range(0, N).foldl(Map(), (ends, c) =>
      if (not(treeClasses.contains(c))) ends
      else {
        val start = if (trueDirect.get(c) == Set()) 0
                    else ends.get(trueDirect.get(c).fold(-1, (a, b) => b))
        ends.put(c, start + usedBy.get(c).length())
      })

  val treeSlots: (int, int) -> int =
    toList(treeClasses).foldl(Map(), (slots, c) => {
      val start = treeEnd.get(c) - usedBy.get(c).length()
      range(0, usedBy.get(c).length()).foldl(slots, (s, k) =>
        s.put(usedBy.get(c)[k], start + k))
    })

  // ---------------------------------------------------------------------------
  // assign_slots, lattice pass

  // The cost of a slot is the number of entries it adds to the cone's v-tables.
  pure def slotCost(used: List[Set[int]], s: int): int =
    sum(used.foldl([], (l, u) =>
      l.append(
        if (u == Set()) 1
        else if (s < setMin(u)) setMin(u) - s
        else if (s > setMax(u)) s - setMax(u)
        else 0)))

  // Specification: the cheapest free slot, the lowest on ties. Slot `bound`,
  // one past every v-table, is always free.
  pure def pickSlotSpec(used: List[Set[int]], unavailable: Set[int]): (int, int) = {
    val bound = setMax(unavailable) + 1
    range(0, bound + 1).foldl((0, 1000000), (best, s) =>
      if (not(unavailable.contains(s)) and slotCost(used, s) < best._2)
        (s, slotCost(used, s))
      else best)
  }

  // generic_compiler::pick_slot: the same thing as one sweep.
  pure def pickSlot(used: List[Set[int]], unavailable: Set[int]): (int, int) = {
    val slots = setMax(unavailable) + 1
    val nonEmpty = used.select(u => u != Set())
    val ranges = nonEmpty.length()
    val cost0 = sum(used.foldl([], (l, u) => l.append(if (u == Set()) 1 else setMin(u))))
    val r = range(0, slots + 1).foldl(
      { best: 0, bestCost: 1000000, cost: cost0, started: 0, ended: 0 },
      (st, slot) => {
        val better = not(unavailable.contains(slot)) and st.cost < st.bestCost
        val started = st.started + nonEmpty.select(u => setMin(u) == slot).length()
        val ended = st.ended + nonEmpty.select(u => setMax(u) == slot).length()
        {
          best: if (better) slot else st.best,
          bestCost: if (better) st.cost else st.bestCost,
          cost: st.cost + ended - (ranges - started),
          started: started,
          ended: ended,
        }
      })
    (r.best, r.bestCost)
  }

  // Allocation order: widest cone first, then most bases, then registration.
  val latticeOrder: List[int] =
    sortDesc(
      toList(CLASSES.exclude(treeClasses)),
      CLASSES.mapBy(c => trueCone.get(c).size() * (N + 1) + trueAnc.get(c).size()))

  type Alloc = {
    used: int -> Set[int],
    slots: (int, int) -> int,
    pickOk: bool // every pick_slot agreed with its specification
  }

  val lattice: Alloc =
    latticeOrder.foldl(
      { used: CLASSES.mapBy(c => Set()), slots: Map(), pickOk: true },
      (st0, c) => {
        val unavailable0 = trueCone.get(c).fold(Set(), (u, d) => u.union(st0.used.get(d)))
        usedBy.get(c).foldl({ ...st0, pickOk: st0.pickOk }, (st, mp) => {
          val unavailable = trueCone.get(c).fold(unavailable0, (u, d) => u.union(st.used.get(d)))
          val coneUsed = walk(trueCone.get(c)).foldl([], (l, d) => l.append(st.used.get(d)))
          val choice = pickSlot(coneUsed, unavailable)
          {
            used: CLASSES.mapBy(d =>
              if (trueCone.get(c).contains(d)) st.used.get(d).union(Set(choice._1))
              else st.used.get(d)),
            slots: st.slots.put(mp, choice._1),
            pickOk: st.pickOk and choice == pickSlotSpec(coneUsed, unavailable),
          }
        })
      })

  def slotOf(mp: (int, int)): int =
    if (treeClasses.contains(vpClass(mp))) treeSlots.get(mp) else lattice.slots.get(mp)

  // The v-table of each class: its first slot, and its length.
  val vtblFirst: int -> int = CLASSES.mapBy(c =>
    if (treeClasses.contains(c) or lattice.used.get(c) == Set()) 0
    else setMin(lattice.used.get(c)))

  val vtblLen: int -> int = CLASSES.mapBy(c =>
    if (treeClasses.contains(c)) treeEnd.get(c)
    else if (lattice.used.get(c) == Set()) 0
    else setMax(lattice.used.get(c)) - setMin(lattice.used.get(c)) + 1)

  // ---------------------------------------------------------------------------
  // Invariants

  // The parameters a class needs a slot for: those of its own class and of its
  // bases.
  def needed(c: int): List[(int, int)] =
    params.select(mp => trueCone.get(vpClass(mp)).contains(c))

  // Every slot a class needs lies in its v-table, and no two collide.
  val slotsOk: bool =
    CLASSES.forall(c => {
      val slots = needed(c).foldl(Set(), (s, mp) => s.union(Set(slotOf(mp))))
      slots.size() == needed(c).length() and
      slots.forall(s => vtblFirst.get(c) <= s and s < vtblFirst.get(c) + vtblLen.get(c))
    })

  // pick_slot's sweep finds the cheapest free slot.
  val pickSlotOk: bool = lattice.pickOk

  // A tree's v-tables are dense from slot 0: as long as the number of slots
  // the class needs.
  val treeDenseOk: bool =
    treeClasses.forall(c => vtblFirst.get(c) == 0 and vtblLen.get(c) == needed(c).length())

  val allInvariants: bool = slotsOk and pickSlotOk and treeDenseOk

  // ---------------------------------------------------------------------------
  // Drawing a program

  action init = {
    nondet edges = CLASSES.map(i => 0.to(i - 1).map(j => (i, j))).flatten().powerset().oneOf()
    val triples = product([CLASSES, CLASSES, CLASSES])
    nondet ar0 = 1.to(MAX_ARITY).oneOf()
    nondet ar1 = 1.to(MAX_ARITY).oneOf()
    nondet ar2 = 1.to(MAX_ARITY).oneOf()
    nondet ar3 = 1.to(MAX_ARITY).oneOf()
    nondet vp0 = triples.oneOf()
    nondet vp1 = triples.oneOf()
    nondet vp2 = triples.oneOf()
    nondet vp3 = triples.oneOf()
    nondet nm = 1.to(MAX_METHODS).oneOf()
    nondet w0 = CLASSES.oneOf()
    nondet w1 = CLASSES.oneOf()
    nondet w2 = CLASSES.oneOf()
    nondet w3 = CLASSES.oneOf()
    nondet w4 = CLASSES.oneOf()
    nondet w5 = CLASSES.oneOf()
    nondet w6 = CLASSES.oneOf()
    all {
      directEdges' = edges,
      walkKey' = [w0, w1, w2, w3, w4, w5, w6],
      vps' = [vp0.slice(0, ar0), vp1.slice(0, ar1), vp2.slice(0, ar2), vp3.slice(0, ar3)].slice(0, nm),
    }
  }

  action step = all {
    directEdges' = directEdges,
    vps' = vps,
    walkKey' = walkKey,
  }
}
