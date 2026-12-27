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
// A model of initialize()'s dispatch table construction
// (include/boost/openmethod/initialize.hpp), checked against declarative specs.
//
// `init` draws a random program - a class lattice, the bases each class
// record declares, and up to three methods with up to four overriders each -
// and the state never changes afterwards. Everything else is a pure function
// of that program, modelled step by step on the C++:
//
//   augment_classes      direct bases by sort-and-mark, cones (transitive_derived)
//   build_dispatch_tables groups keyed by applicability masks, strides, the
//                        cell table, select_overrider, and `next` per cell
//                        with its tables
//
// The invariants compare the result with what it is supposed to compute.
// Slot allocation is modelled separately (../slot-allocation); here a v-table
// entry is looked up by (method, parameter) instead of by slot.
//
//   quint run dispatch.qnt --max-steps=1 --max-samples=20000 \
//       --invariant=allInvariants --backend=rust
//
// Bounds: N classes (base ids lower than derived ones, so a class is
// registered after its bases), arity <= 3, <= 4 overriders, n2216 off.

module dispatch {

  // ---------------------------------------------------------------------------
  // Parameters

  pure val N = 6
  pure val CLASSES = 0.to(N - 1)
  pure val MAX_ARITY = 3
  pure val MAX_OVERRIDERS = 4

  type Method = { vp: List[int], ovs: List[List[int]] }

  // A dispatch table cell, or a `next` pointer.
  type Res = NI | Amb | Ov(int)

  // ---------------------------------------------------------------------------
  // State: the program. Drawn by init, never changed.

  var directEdges: Set[(int, int)] // (derived, base): the real hierarchy
  var declared: int -> Set[int] // what each class record lists as bases
  var methods: List[Method]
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
  // The specification of the hierarchy

  val trueAnc: int -> Set[int] = ancestorsOf(directEdges)

  // Classes deriving from c, c included.
  val trueCone: int -> Set[int] =
    CLASSES.mapBy(c => CLASSES.filter(d => d == c or trueAnc.get(d).contains(c)))

  // The transitive reduction: a base reached through no other base.
  val trueDirect: int -> Set[int] =
    CLASSES.mapBy(c => trueAnc.get(c).filter(b =>
      not(trueAnc.get(c).exists(x => trueAnc.get(x).contains(b)))))

  // ---------------------------------------------------------------------------
  // augment_classes

  val declaredEdges: Set[(int, int)] =
    CLASSES.map(c => declared.get(c).map(b => (c, b))).flatten()

  // calculate_transitive_bases: the closure of what the records declared.
  val anc: int -> Set[int] = ancestorsOf(declaredEdges)

  // Sort the transitive bases by number of transitive bases, descending, then
  // keep each base not marked as a base of one kept before it.
  val direct: int -> Set[int] = {
    val sizes = CLASSES.mapBy(b => anc.get(b).size())
    CLASSES.mapBy(c =>
      sortDesc(toList(anc.get(c)), sizes).foldl((Set(), Set()), (acc, b) =>
        if (acc._2.contains(b)) acc
        else (acc._1.union(Set(b)), acc._2.union(anc.get(b))))._1)
  }

  // calculate_transitive_derived, through direct_derived. Derived classes have
  // higher ids, so walking the ids downwards meets them first.
  val cone: int -> Set[int] =
    range(0, N).foldl(Map(), (cones, k) => {
      val c = N - 1 - k
      cones.put(c, CLASSES.filter(d => direct.get(d).contains(c))
        .fold(Set(c), (s, d) => s.union(cones.get(d))))
    })

  // ---------------------------------------------------------------------------
  // augment_methods: every (method, parameter)

  val params: List[(int, int)] =
    range(0, methods.length()).foldl([], (l, m) =>
      range(0, methods[m].vp.length()).foldl(l, (l2, p) => l2.append((m, p))))

  def vpClass(mp: (int, int)): int = methods[mp._1].vp[mp._2]

  // ---------------------------------------------------------------------------
  // build_dispatch_tables

  def arity(m: int): int = methods[m].vp.length()

  def ovs(m: int): List[List[int]] = methods[m].ovs

  // is_more_specific: better in one position, not worse in any. Positions
  // where the classes are unrelated are ignored.
  def moreSpecific(a: List[int], b: List[int]): bool = {
    val r = range(0, a.length()).foldl((false, false), (st, k) =>
      if (st._2 or a[k] == b[k]) st
      else if (cone.get(b[k]).contains(a[k])) (true, false)
      else if (cone.get(a[k]).contains(b[k])) (false, true)
      else st)
    r._1 and not(r._2)
  }

  def ordered(m: int, s: Set[int]): List[int] =
    range(0, ovs(m).length()).select(i => s.contains(i))

  // The overriders that overrider i is more specific than: a row of the
  // `dominates` matrix.
  def dominates(m: int, i: int): Set[int] =
    ovs(m).indices().filter(j => j != i and moreSpecific(ovs(m)[i], ovs(m)[j]))

  // select_overrider: the first candidate, in overrider order, more specific
  // than all the others.
  def selectOverrider(m: int, cands: Set[int]): Res =
    if (cands == Set()) NI
    else ordered(m, cands).foldl(Amb, (r, i) =>
      if (r != Amb) r
      else if (cands.exclude(Set(i)).subseteq(dominates(m, i))) Ov(i)
      else Amb)

  // The overriders applicable to class c in dimension d.
  def applicable(m: int, d: int, c: int): Set[int] =
    ovs(m).indices().filter(i => cone.get(ovs(m)[i][d]).contains(c))

  // A group per distinct mask, ordered by the mask's value.
  pure def maskKey(mask: Set[int]): int = mask.fold(0, (a, i) => a + 2^i)

  // `for (auto covariant_class : vp->cone())`, filling a std::map keyed on
  // the mask.
  def masks(m: int, d: int): Set[Set[int]] =
    walk(cone.get(methods[m].vp[d])).foldl(Set(), (ms, c) =>
      ms.union(Set(applicable(m, d, c))))

  def groupIndex(m: int, d: int, mask: Set[int]): int =
    masks(m, d).filter(k => maskKey(k) < maskKey(mask)).size()

  def numGroups(m: int, d: int): int = masks(m, d).size()

  def stride(m: int, d: int): int =
    range(0, d).foldl(1, (p, e) => p * numGroups(m, e))

  // Every cell: its index, the group of each dimension, its candidates.
  def cells(m: int): List[(int, Set[int])] =
    range(0, arity(m)).foldl([(0, ovs(m).indices())], (acc, d) =>
      acc.foldl([], (l, cell) =>
        masks(m, d).fold(l, (l2, mask) =>
          l2.append((cell._1 + groupIndex(m, d, mask) * stride(m, d),
                     cell._2.intersect(mask))))))

  // Each cell's candidates, by cell index.
  def cellCands(m: int): int -> Set[int] =
    cells(m).foldl(Map(), (t, cell) => t.put(cell._1, cell._2))

  val allCellCands: int -> (int -> Set[int]) =
    methods.indices().mapBy(m => cellCands(m))

  // The dispatch table.
  val tables: int -> (int -> Res) =
    methods.indices().mapBy(m =>
      allCellCands.get(m).keys().mapBy(k => selectOverrider(m, allCellCands.get(m).get(k))))

  // The `next` of an overrider: the value seen in the first cell that had it
  // as a candidate, and, from the first cell that computed another one, a
  // table with an entry per cell.
  type NextState = { has: bool, first: Res, table: List[Res] }

  pure def pad(l: List[Res], n: int, v: Res): List[Res] =
    range(l.length(), n).foldl(l, (a, i) => a.append(v))

  // build_dispatch_table walks the cells in index order and, for every
  // candidate x of a cell, selects among the candidates x is more specific
  // than. On the first difference, the table is filled with the value seen so
  // far for the cells already walked.
  def nextStates(m: int): int -> NextState = {
    val cc = allCellCands.get(m)
    val n = cc.keys().size()
    val built = range(0, n).foldl(
      ovs(m).indices().mapBy(x => { has: false, first: NI, table: [] }),
      (st, k) => cc.get(k).fold(st, (st2, x) => {
        val nx = selectOverrider(m, cc.get(k).intersect(dominates(m, x)))
        val s0 = st2.get(x)
        val s1 =
          if (not(s0.has)) { has: true, first: nx, table: [] }
          else if (s0.table == [] and nx != s0.first) { ...s0, table: pad([], k, s0.first) }
          else s0
        val s2 =
          if (s1.table == []) s1
          else { ...s1, table: pad(s1.table, k + 1, s1.first).replaceAt(k, nx) }
        st2.set(x, s2)
      }))
    built.keys().mapBy(x => {
      val s0 = built.get(x)
      if (s0.table == []) s0 else { ...s0, table: pad(s0.table, n, s0.first) }
    })
  }

  val allNextStates: int -> (int -> NextState) =
    methods.indices().mapBy(m => nextStates(m))

  // The v-table entries, as written for every method, dimension and class: a
  // map from (class, (method, dimension)) to the group. The slot of each
  // (method, dimension) is abstracted away: that no two parameters a class
  // needs share one is checked by the slot allocation model
  // (../slot-allocation).
  val vtbl: (int, (int, int)) -> int =
    params.foldl(Map(), (v, mp) =>
      walk(cone.get(vpClass(mp))).foldl(v, (v2, c) =>
        v2.put((c, mp), groupIndex(mp._1, mp._2, applicable(mp._1, mp._2, c)))))

  // ---------------------------------------------------------------------------
  // The dispatch specification

  // The overriders whose every parameter is a base of (or is) the argument's.
  def specCandidates(m: int, args: List[int]): Set[int] =
    ovs(m).indices().filter(i =>
      range(0, arity(m)).foldl(true, (ok, d) => ok and trueCone.get(ovs(m)[i][d]).contains(args[d])))

  // The best viable overrider: the one more specific than every other.
  def bestViable(m: int, cands: Set[int]): Res =
    if (cands == Set()) NI
    else {
      val best = cands.filter(w =>
        cands.forall(x => x == w or moreSpecific(ovs(m)[w], ovs(m)[x])))
      if (best.size() == 1) Ov(best.fold(-1, (a, w) => w)) else Amb
    }

  def argTuples(m: int): Set[List[int]] =
    product(range(0, arity(m)).foldl([], (l, d) => l.append(trueCone.get(methods[m].vp[d]))))

  // The runtime: look up each argument's v-table, combine the groups with the
  // strides, read the cell.
  def cellIndex(m: int, args: List[int]): int =
    range(0, arity(m)).foldl(0, (i, d) =>
      i + vtbl.get((args[d], (m, d))) * stride(m, d))

  def dispatch(m: int, args: List[int]): Res =
    tables.get(m).get(cellIndex(m, args))

  // `next` called from overrider x: next<x> is a plain pointer, or fn_next<x>,
  // which finds the cell as a call does and reads x's table.
  def nextCall(m: int, x: int, args: List[int]): Res = {
    val s = allNextStates.get(m).get(x)
    if (s.table == []) s.first else s.table[cellIndex(m, args)]
  }

  // What `next` should call from x: the best of the applicable overriders x
  // is more specific than.
  def nextSpec(m: int, x: int, args: List[int]): Res =
    bestViable(m, specCandidates(m, args).filter(y => moreSpecific(ovs(m)[x], ovs(m)[y])))

  // ---------------------------------------------------------------------------
  // Invariants

  // augment_classes recovers the hierarchy from the records.
  val hierarchyOk: bool =
    anc == trueAnc and direct == trueDirect and cone == trueCone

  // The cell indices are exactly 0 .. cells-1, each once.
  val cellIndicesOk: bool =
    methods.indices().forall(m => {
      val idx = cells(m).foldl(Set(), (s, c) => s.union(Set(c._1)))
      idx.size() == cells(m).length() and idx == range(0, cells(m).length()).foldl(Set(), (s, i) => s.union(Set(i)))
    })

  // Dispatching through v-tables, groups and strides gives the cell that the
  // arguments' own candidate set gives: the compression loses nothing.
  val dispatchOk: bool =
    methods.indices().forall(m =>
      argTuples(m).forall(args =>
        dispatch(m, args) == selectOverrider(m, specCandidates(m, args))))

  // select_overrider finds the best viable overrider.
  val selectionOk: bool =
    methods.indices().forall(m =>
      argTuples(m).forall(args =>
        selectOverrider(m, specCandidates(m, args)) == bestViable(m, specCandidates(m, args))))

  // `next`, called from any applicable overrider, calls the best of the
  // applicable overriders it is more specific than.
  val nextOk: bool =
    methods.indices().forall(m =>
      argTuples(m).forall(args =>
        specCandidates(m, args).forall(x => nextCall(m, x, args) == nextSpec(m, x, args))))

  // Only a multi-method needs a table of `next`s: with one virtual parameter,
  // an overrider beats only those whose class is a base of its own.
  val nextTablesOk: bool =
    methods.indices().forall(m =>
      arity(m) > 1 or ovs(m).indices().forall(x => allNextStates.get(m).get(x).table == []))

  val allInvariants: bool =
    hierarchyOk and cellIndicesOk and dispatchOk and selectionOk and nextOk and
    nextTablesOk

  // ---------------------------------------------------------------------------
  // Drawing a program

  // A method of arity `ar` with its first `k` overriders, each parameter of
  // which is in the cone of the method's.
  pure def mk(ar: int, vp: List[int], k: int, os: List[List[int]]): Method =
    { vp: vp.slice(0, ar), ovs: os.slice(0, k).foldl([], (l, o) => l.append(o.slice(0, ar))) }

  action init = {
    nondet edges = CLASSES.map(i => 0.to(i - 1).map(j => (i, j))).flatten().powerset().oneOf()
    val a = ancestorsOf(edges)
    nondet extra = CLASSES.map(c => a.get(c).map(b => (c, b))).flatten().powerset().oneOf()
    val decl = CLASSES.mapBy(c =>
      edges.union(extra).filter(e => e._1 == c).map(e => e._2))
    val cones = CLASSES.mapBy(c => CLASSES.filter(d => d == c or a.get(d).contains(c)))
    val triples = product([CLASSES, CLASSES, CLASSES])

    nondet ar0 = 1.to(MAX_ARITY).oneOf()
    nondet ar1 = 1.to(MAX_ARITY).oneOf()
    nondet ar2 = 1.to(MAX_ARITY).oneOf()
    nondet vp0 = triples.oneOf()
    nondet vp1 = triples.oneOf()
    nondet vp2 = triples.oneOf()
    val c0 = product([cones.get(vp0[0]), cones.get(vp0[1]), cones.get(vp0[2])])
    val c1 = product([cones.get(vp1[0]), cones.get(vp1[1]), cones.get(vp1[2])])
    val c2 = product([cones.get(vp2[0]), cones.get(vp2[1]), cones.get(vp2[2])])
    nondet k0 = 0.to(MAX_OVERRIDERS).oneOf()
    nondet k1 = 0.to(MAX_OVERRIDERS).oneOf()
    nondet k2 = 0.to(MAX_OVERRIDERS).oneOf()
    nondet o00 = c0.oneOf()
    nondet o01 = c0.oneOf()
    nondet o02 = c0.oneOf()
    nondet o03 = c0.oneOf()
    nondet o10 = c1.oneOf()
    nondet o11 = c1.oneOf()
    nondet o12 = c1.oneOf()
    nondet o13 = c1.oneOf()
    nondet o20 = c2.oneOf()
    nondet o21 = c2.oneOf()
    nondet o22 = c2.oneOf()
    nondet o23 = c2.oneOf()
    nondet nm = 1.to(3).oneOf()
    nondet w0 = CLASSES.oneOf()
    nondet w1 = CLASSES.oneOf()
    nondet w2 = CLASSES.oneOf()
    nondet w3 = CLASSES.oneOf()
    nondet w4 = CLASSES.oneOf()
    nondet w5 = CLASSES.oneOf()
    all {
      directEdges' = edges,
      declared' = decl,
      walkKey' = [w0, w1, w2, w3, w4, w5],
      methods' = [
        mk(ar0, vp0, k0, [o00, o01, o02, o03]),
        mk(ar1, vp1, k1, [o10, o11, o12, o13]),
        mk(ar2, vp2, k2, [o20, o21, o22, o23]),
      ].slice(0, nm),
    }
  }

  action step = all {
    directEdges' = directEdges,
    declared' = declared,
    methods' = methods,
    walkKey' = walkKey,
  }
}
