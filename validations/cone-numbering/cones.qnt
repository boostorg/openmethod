// -*- mode: Bluespec; -*-
//
// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Run against openmethod f03dbcf
// (refactor: name the compiler's class closures for what they hold (#160)).
//
// A model of how initialize() stores the cones of the classes
// (include/boost/openmethod/initialize.hpp, number_classes and number_class),
// checked against declarative specs.
//
// The cone of a class is the class and every class deriving from it. The
// compiler numbers the classes in depth-first preorder, each under one of its
// direct bases only: the first of `direct_bases`. The classes numbered under a
// class form a range of the numbering, starting with the class itself. That
// range is the cone unless multiple inheritance makes the cone reach a class
// numbered under another base. A pass in reverse preorder finds the lowest and
// highest number reached by an edge of `direct_derived` leaving any class of
// the range; if both fall inside it, the cone is the range, otherwise the
// cone is collected the long way into `split_cone`. `is_base_of` is then one
// unsigned comparison, or a binary search of `split_cone`.
//
// `init` draws a random class lattice and, independently, which direct base
// numbers each class and in what order the roots and the derived classes of a
// class are visited. In the C++ these follow from the registration order and
// the sort of `direct_bases`; here they range over every possibility, so the
// invariants hold whichever base is first and whatever the order.
//
//   quint run cones.qnt --max-steps=1 --max-samples=100000 \
//       --invariant=allInvariants --backend=rust
//
// Bounds: N classes, base ids lower than derived ones.

module cones {

  // ---------------------------------------------------------------------------
  // Parameters

  pure val N = 8
  pure val CLASSES = 0.to(N - 1)
  // std::size_t on a 64-bit target: is_base_of relies on its wrap-around.
  pure val W = 18446744073709551616

  // ---------------------------------------------------------------------------
  // State: the program. Drawn by init, never changed.

  var directEdges: Set[(int, int)] // (derived, base): the real hierarchy
  var pick: List[int] // which direct base numbers each class
  var key: List[int] // visiting order of the roots and of siblings

  // ---------------------------------------------------------------------------
  // Generic helpers

  pure def toList(s: Set[int]): List[int] =
    range(0, N).select(i => s.contains(i))

  pure def sum(l: List[int]): int = l.foldl(0, (a, x) => a + x)

  // Transitive bases from (derived, base) edges, bases having lower ids.
  pure def ancestorsOf(edges: Set[(int, int)]): int -> Set[int] =
    range(0, N).foldl(Map(), (anc, i) =>
      anc.put(i, edges.filter(e => e._1 == i).map(e => e._2)
        .fold(Set(), (s, b) => s.union(Set(b)).union(anc.get(b)))))

  // ---------------------------------------------------------------------------
  // The specification of the hierarchy

  val trueAnc: int -> Set[int] = ancestorsOf(directEdges)

  // Classes deriving from c, c included.
  val trueCone: int -> Set[int] =
    CLASSES.mapBy(c => CLASSES.filter(d => d == c or trueAnc.get(d).contains(c)))

  // ---------------------------------------------------------------------------
  // What augment_classes hands to number_classes (the dispatch-table model
  // checks that it computes them correctly)

  // direct_bases: the transitive reduction.
  val direct: int -> Set[int] =
    CLASSES.mapBy(c => trueAnc.get(c).filter(b =>
      not(trueAnc.get(c).exists(x => trueAnc.get(x).contains(b)))))

  // direct_derived
  val derived: int -> Set[int] =
    CLASSES.mapBy(c => CLASSES.filter(d => direct.get(d).contains(c)))

  // direct_bases[0]: the base a class is numbered under, -1 for a root.
  val parent: int -> int =
    CLASSES.mapBy(c => {
      val bases = toList(direct.get(c))
      if (bases.length() == 0) -1 else bases[pick[c] % bases.length()]
    })

  // The order in which a set of classes is visited: by key, then id.
  def visit(s: Set[int]): List[int] = {
    val l = toList(s)
    l.foldl([], (acc, x) => {
      val pos = range(0, acc.length()).foldl(acc.length(), (p, i) =>
        if (p == acc.length() and key[acc[i]] * N + acc[i] > key[x] * N + x) i
        else p)
      acc.slice(0, pos).append(x).concat(acc.slice(pos, acc.length()))
    })
  }

  // The classes number_class(c) recurses into.
  val children: int -> List[int] =
    CLASSES.mapBy(c => visit(CLASSES.filter(d => parent.get(d) == c)))

  val roots: List[int] = visit(CLASSES.filter(c => parent.get(c) == -1))

  // ---------------------------------------------------------------------------
  // number_classes, part 1: the preorder
  //
  // number_class is recursive; Quint is not. The recursion gives the class the
  // next number, then numbers each child in turn, so a child's number is its
  // parent's plus one plus the sizes of the siblings visited before it. A
  // parent has a lower id than its children: sizes are computed in decreasing
  // id order, numbers in increasing id order. `preorderOk` checks that the
  // result is the preorder.

  // The number of classes number_class(c) numbers: `cone().size()` right after.
  val rangeSize: int -> int =
    range(0, N).foldl(Map(), (sz, k) => {
      val c = N - 1 - k
      sz.put(c, 1 + sum(children.get(c).foldl([], (l, d) => l.append(sz.get(d)))))
    })

  // `pre`: the class's index in `preorder`.
  val pre: int -> int = {
    val starts = range(0, roots.length()).foldl(Map(), (m, i) =>
      m.put(roots[i], sum(roots.slice(0, i).foldl([], (l, r) => l.append(rangeSize.get(r))))))
    range(0, N).foldl(starts, (m, c) => {
      val ch = children.get(c)
      range(0, ch.length()).foldl(m, (m2, j) =>
        m2.put(ch[j], m.get(c) + 1 +
          sum(ch.slice(0, j).foldl([], (l, s) => l.append(rangeSize.get(s))))))
    })
  }

  // The range of `preorder` number_class(c) leaves in `cone_first, cone_last`.
  val interval: int -> Set[int] =
    CLASSES.mapBy(c => CLASSES.filter(d =>
      pre.get(c) <= pre.get(d) and pre.get(d) < pre.get(c) + rangeSize.get(c)))

  // ---------------------------------------------------------------------------
  // number_classes, part 2: which cones are their range
  //
  // In reverse preorder, so that a child is done before its parent. Children
  // have higher ids, so decreasing ids work as well.

  // `reach[i]`: lowest and highest number of a class derived directly from
  // the class, or from a class numbered under it; the class's own number
  // included.
  val reach: int -> (int, int) =
    range(0, N).foldl(Map(), (r, k) => {
      val c = N - 1 - k
      val lh = derived.get(c).fold((pre.get(c), pre.get(c)), (acc, d) => {
        val acc2 = (imin(acc._1, pre.get(d)), imax(acc._2, pre.get(d)))
        if (parent.get(d) == c)
          (imin(acc2._1, r.get(d)._1), imax(acc2._2, r.get(d)._2))
        else acc2
      })
      r.put(c, lh)
    })

  pure def imin(a: int, b: int): int = if (a < b) a else b
  pure def imax(a: int, b: int): int = if (a > b) a else b

  // `lo == i && hi < i + cls.cone().size()`
  val contiguous: int -> bool =
    CLASSES.mapBy(c =>
      reach.get(c)._1 == pre.get(c) and reach.get(c)._2 < pre.get(c) + rangeSize.get(c))

  // `split_cone`: the mark-based walk over `direct_derived`, as a set.
  // Derived classes have higher ids, so walking the ids downwards meets them
  // first.
  val walked: int -> Set[int] =
    range(0, N).foldl(Map(), (cones, k) => {
      val c = N - 1 - k
      cones.put(c, derived.get(c).fold(Set(c), (s, d) => s.union(cones.get(d))))
    })

  // cone(): the range, or `split_cone`.
  val cone: int -> Set[int] =
    CLASSES.mapBy(c => if (contiguous.get(c)) interval.get(c) else walked.get(c))

  // class_::is_base_of: `other->pre - pre < cone().size()` in std::size_t, or
  // a binary search of `split_cone`.
  def isBaseOf(c: int, d: int): bool =
    if (contiguous.get(c)) {
      val diff = pre.get(d) - pre.get(c)
      (if (diff < 0) diff + W else diff) < rangeSize.get(c)
    } else walked.get(c).contains(d)

  // ---------------------------------------------------------------------------
  // Invariants

  // The emulated recursion numbers the classes 0 .. N-1, each once, and the
  // classes numbered under a class are its descendants in the numbering tree.
  val preorderOk: bool = {
    val treeDesc = range(0, N).foldl(Map(), (t, k) => {
      val c = N - 1 - k
      t.put(c, children.get(c).foldl(Set(c), (s, d) => s.union(t.get(d))))
    })
    CLASSES.map(c => pre.get(c)) == CLASSES and
    CLASSES.forall(c => interval.get(c) == treeDesc.get(c))
  }

  // The range is always part of the cone: a class is numbered under one of
  // its bases.
  val intervalInConeOk: bool =
    CLASSES.forall(c => interval.get(c).subseteq(trueCone.get(c)))

  // cone() is the cone.
  val coneOk: bool = CLASSES.forall(c => cone.get(c) == trueCone.get(c))

  // is_base_of is derivation, the class itself included.
  val isBaseOfOk: bool =
    CLASSES.forall(c => CLASSES.forall(d =>
      isBaseOf(c, d) == trueCone.get(c).contains(d)))

  // The test keeps a `split_cone` only for a cone that is not its range.
  val exactOk: bool =
    CLASSES.forall(c => contiguous.get(c) == (interval.get(c) == trueCone.get(c)))

  // Without multiple inheritance, no cone is split.
  val treeOk: bool =
    CLASSES.exists(c => direct.get(c).size() > 1) or
    CLASSES.forall(c => contiguous.get(c))

  val allInvariants: bool =
    preorderOk and intervalInConeOk and coneOk and isBaseOfOk and exactOk and treeOk

  // Coverage: expected to be violated, i.e. split cones are drawn.
  val noSplit: bool = CLASSES.forall(c => contiguous.get(c))

  // Coverage: expected to be violated, i.e. forests are drawn too.
  val noTree: bool = CLASSES.exists(c => direct.get(c).size() > 1)

  // ---------------------------------------------------------------------------
  // Actions

  action init = all {
    nondet all_edges = CLASSES.map(i => 0.to(i - 1).map(j => (i, j))).flatten().powerset().oneOf()
    // 0: any lattice; 1: at most two listed bases per class, keeping the
    // highest ids; 2: a forest, one base per class at most.
    nondet shape = 0.to(2).oneOf()
    val edges = all_edges.filter(e =>
      shape == 0 or
      all_edges.filter(f => f._1 == e._1 and f._2 > e._2).size() < 3 - shape)
    nondet p0 = CLASSES.oneOf()
    nondet p1 = CLASSES.oneOf()
    nondet p2 = CLASSES.oneOf()
    nondet p3 = CLASSES.oneOf()
    nondet p4 = CLASSES.oneOf()
    nondet p5 = CLASSES.oneOf()
    nondet p6 = CLASSES.oneOf()
    nondet p7 = CLASSES.oneOf()
    nondet k0 = CLASSES.oneOf()
    nondet k1 = CLASSES.oneOf()
    nondet k2 = CLASSES.oneOf()
    nondet k3 = CLASSES.oneOf()
    nondet k4 = CLASSES.oneOf()
    nondet k5 = CLASSES.oneOf()
    nondet k6 = CLASSES.oneOf()
    nondet k7 = CLASSES.oneOf()
    all {
      directEdges' = edges,
      pick' = [p0, p1, p2, p3, p4, p5, p6, p7],
      key' = [k0, k1, k2, k3, k4, k5, k6, k7],
    }
  }

  action step = all {
    directEdges' = directEdges,
    pick' = pick,
    key' = key,
  }
}
