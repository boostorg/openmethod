// -*- mode: Bluespec; -*-
//
// Copyright (c) 2017-2026 Jean-Louis Leroy
// Distributed under the Boost Software License, Version 1.0.
// See accompanying file LICENSE_1_0.txt
// or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Run against openmethod 8d89571
// (allow virtual parameters with foreign registries).
//
// The commit is PR #126, squashed. The fix is 7ef422f in the PR
// (refs/pull/126/head), which is not in the history of develop.
//
// A model of mixed registries: a method of one registry, R, with a virtual
// parameter that dispatches in another, S (include/boost/openmethod/
// initialize.hpp and core.hpp).
//
// Unlike the other models, this one has a history: registrations, and the
// initialize() and finalize() of the two registries, happen in any order.
//
//   S  maps the parameter's class, allocates its slot in the cone of that
//      class, leaves the entries empty, and publishes the slot and its
//      generation in every copy of the parameter's record
//   R  checks the generation, reads S's class records to rebuild S's
//      lattice, and writes its groups in S's v-tables, at
//      `*static_vptr + slot`
//   a call through a copy of the method checks, under runtime_checks, that R
//      is initialized and that S's generation is the one R built from
//
// What R writes for a class is abstracted to the set of overriders
// applicable to it: that groups, strides and selection are right is checked
// by ../dispatch-table-construction. The slot allocator is abstracted to any
// allocator that gives the parameters a class needs distinct slots (a free
// slot of the cone, drawn): the real one is checked by ../slot-allocation.
//
// MODE selects how R reads S's class records:
//
//   0  as the C++ did before 7ef422f: the records whose static_vptr is set
//   1  the records S stamped with its generation when it was initialized
//   2  as 1, and R refuses to go on unless it finds as many as S stamped
//   3  as the C++ does since 7ef422f: all the records, and R refuses to go on
//      if one lacks S's stamp or if there are not as many as S stamped
//
// CONTRACT selects what is required of the class registrations (see
// contractOk). --main selects a combination: asis (0, no contract),
// asis_induced (0, contract 1), asis_strict (0, contract 2), asis_cone
// (0, contract 3), stamped (1, contract 1), counted (2, contract 1),
// counted_cone (2, contract 3), fixed (3, no contract), fixed_cone
// (3, contract 3).
//
//   quint run mixed.qnt --main=fixed --max-steps=12 --max-samples=100000 \
//       --invariant=allInvariants --backend=rust
//
// Bounds: N classes in S (base ids lower than derived ones), <= 2 parameters
// of S's own methods, 2 foreign parameters with <= 3 records between them,
// <= 4 class registrations.

module mixed {

  const MODE: int
  const CONTRACT: int

  // ---------------------------------------------------------------------------
  // Parameters

  pure val N = 4
  pure val CLASSES = 0.to(N - 1)
  pure val KEYS = Set(0, 1) // the foreign parameters: (method, position)
  pure val NATIVE = 10 // the id of S's first own parameter
  pure val MAX_REGISTRARS = 4
  pure val MAX_INFOS = 3

  // A class_info of S. `mod` tells the static_vptrs apart: records of one
  // class share one (`mod` equal: one symbol across modules) or not (hidden
  // visibility, Windows). `stamp` is not used by mode 0.
  type ClassRec = { cls: int, bases: Set[int], mod: int, stamp: int }

  // A use_classes<...>: one record per class listed, whose bases are those
  // of the other classes listed that it derives from.
  type Registrar = { classes: Set[int], mod: int, stamp: int }

  // A foreign_parameter_info: one per copy of the method.
  type Info = { key: int, gen: int, slot: int, installed: int }

  // A v-table entry of S: empty, written by S for one of its own parameters,
  // or written by R: the parameter, and the overriders applicable to the class.
  type Cell = Empty | Native(int) | Group((int, Set[int]))

  type Program = {
    edges: Set[(int, int)], // (derived, base): the real hierarchy of S
    natives: List[int], // the class of each parameter of S's own methods
    fVp: List[int], // the class of each foreign parameter
  }

  type S = {
    gen: int, // registry_state::generation
    init: bool,
    vptr: (int, int) -> int, // static_vptr, by (class, mod): the generation of the v-table it points to
    cone: int -> Set[int], // the lattice S built
    count: int, // the number of records it read
    slots: int -> int, // the slot of each parameter
    mem: (int, int) -> Cell, // the v-tables: (class, slot)
  }

  type R = {
    init: bool,
    ovs: int -> Set[int], // the overriders it built its tables from
  }

  // ---------------------------------------------------------------------------
  // State

  var prog: Program // drawn by init, never changed
  var regs: List[Registrar] // the use_classes registered in S
  var infos: List[Info] // S's foreign_parameters list; also R's methods' records
  var ovs: int -> Set[int] // R's overriders: the class of each, per foreign parameter
  var s: S
  var r: R
  var bad: Set[str] // what should never happen

  // ---------------------------------------------------------------------------
  // Generic helpers

  pure def setMax(x: Set[int]): int =
    x.fold(-1, (a, e) => if (e > a) e else a)

  pure def setMin(x: Set[int]): int =
    x.fold(1000000, (a, e) => if (e < a) e else a)

  // Transitive bases from (derived, base) edges, bases having lower ids.
  pure def ancestorsOf(edges: Set[(int, int)]): int -> Set[int] =
    range(0, N).foldl(Map(), (anc, i) =>
      anc.put(i, edges.filter(e => e._1 == i).map(e => e._2)
        .fold(Set(), (acc, b) => acc.union(Set(b)).union(anc.get(b)))))

  pure def classesOf(recs: List[ClassRec]): Set[int] =
    recs.foldl(Set(), (acc, rec) => acc.union(Set(rec.cls)))

  // link_classes: the cones, from the bases the records declare. A base that
  // has no record is dropped here; the callers deal with it.
  pure def conesOf(recs: List[ClassRec]): int -> Set[int] = {
    val classes = classesOf(recs)
    val anc = ancestorsOf(recs.foldl(Set(), (acc, rec) =>
      acc.union(rec.bases.intersect(classes).map(b => (rec.cls, b)))))
    classes.mapBy(c => classes.filter(d => d == c or anc.get(d).contains(c)))
  }

  pure def basesKnown(recs: List[ClassRec]): bool =
    recs.foldl(true, (ok, rec) => ok and rec.bases.subseteq(classesOf(recs)))

  val trueAnc: int -> Set[int] = ancestorsOf(prog.edges)

  val trueCone: int -> Set[int] =
    CLASSES.mapBy(c => CLASSES.filter(d => d == c or trueAnc.get(d).contains(c)))

  // S's class list.
  val records: List[ClassRec] =
    regs.foldl([], (l, reg) => range(0, N).foldl(l, (l2, c) =>
      if (reg.classes.contains(c))
        l2.append({ cls: c, bases: reg.classes.intersect(trueAnc.get(c)), mod: reg.mod, stamp: reg.stamp })
      else l2))

  // The foreign parameters that have a record, in order.
  val fKeys: List[int] =
    [0, 1].select(k => infos.foldl(false, (found, i) => found or i.key == k))

  // The contract of use_classes: a class and its direct bases are listed
  // together in at least one registration. Checked whenever a registry is
  // initialized; a program that breaks it is not considered.
  //
  //   0  no contract
  //   1  among the registered classes: a class is listed with each registered
  //      ancestor that no registered class lies in between
  //   2  to the letter: every direct base of a registered class is listed with it
  //   3  the documented rule (openmethod 972cf37): cones of parameter classes
  def together(c: int, b: int): bool =
    regs.foldl(false, (f, reg) => f or (reg.classes.contains(c) and reg.classes.contains(b)))

  val contractOk: bool = {
    val registered = classesOf(records)
    if (CONTRACT == 0) true
    else if (CONTRACT == 1)
      registered.forall(c => trueAnc.get(c).intersect(registered).forall(b =>
        registered.exists(x => trueAnc.get(c).contains(x) and trueAnc.get(x).contains(b)) or
        together(c, b)))
    else if (CONTRACT == 2)
      registered.forall(c => trueAnc.get(c).forall(b =>
        trueAnc.get(c).exists(x => trueAnc.get(x).contains(b)) or together(c, b)))
    else
      // The cone of every class that a method takes as a virtual parameter -
      // now or later - is registered in full, each class with its direct
      // bases in the cone.
      prog.natives.foldl(Set(), (acc, v) => acc.union(Set(v))).union(Set(prog.fVp[0], prog.fVp[1]))
        .forall(v => trueCone.get(v).forall(c =>
          registered.contains(c) and
          trueAnc.get(c).intersect(trueCone.get(v)).forall(b =>
            trueAnc.get(c).exists(x => trueAnc.get(x).contains(b)) or together(c, b))))
  }

  // ---------------------------------------------------------------------------
  // S: initialize()

  // Every parameter that takes a slot in S: its own, then the foreign ones
  // (augment_methods, augment_foreign_parameters), as (id, class).
  val sParams: List[(int, int)] =
    range(0, prog.natives.length()).foldl([], (l, i) => l.append((NATIVE + i, prog.natives[i])))
      .concat(fKeys.foldl([], (l, k) => l.append((k, prog.fVp[k]))))

  type Alloc = { used: int -> Set[int], slots: int -> int }

  // An allocator: for each parameter, a slot that no class of the cone uses
  // yet - the `prefs[i]`-th free one - then marked in the whole cone.
  pure def allocate(cone: int -> Set[int], ps: List[(int, int)], prefs: List[int]): Alloc =
    range(0, ps.length()).foldl(
      { used: cone.keys().mapBy(c => Set()), slots: Map() },
      (st, i) => {
        val cn = cone.get(ps[i]._2)
        val unavailable = cn.fold(Set(), (u, d) => u.union(st.used.get(d)))
        val slot = range(0, unavailable.size() + prefs[i] + 1)
          .select(x => not(unavailable.contains(x)))[prefs[i]]
        {
          used: st.used.keys().mapBy(d =>
            if (cn.contains(d)) st.used.get(d).union(Set(slot)) else st.used.get(d)),
          slots: st.slots.put(ps[i]._1, slot),
        }
      })

  // The v-tables: from the lowest to the highest slot of each class. S writes
  // the entries of its own parameters, and leaves the others empty.
  def vtables(cone: int -> Set[int], a: Alloc): (int, int) -> Cell =
    cone.keys().fold(Map(), (m, c) =>
      if (a.used.get(c) == Set()) m
      else range(setMin(a.used.get(c)), setMax(a.used.get(c)) + 1).foldl(m, (m2, sl) =>
        m2.put((c, sl), range(0, prog.natives.length()).foldl(Empty, (cell, i) =>
          if (cone.get(prog.natives[i]).contains(c) and a.slots.get(NATIVE + i) == sl)
            Native(NATIVE + i)
          else cell))))

  // missing_class: a base, or the class of a parameter, has no record.
  val sInitFails: bool =
    not(basesKnown(records)) or
    sParams.foldl(false, (f, p) => f or not(classesOf(records).contains(p._2)))

  action initS = {
    nondet p0 = Set(0, 1).oneOf()
    nondet p1 = Set(0, 1).oneOf()
    nondet p2 = Set(0, 1).oneOf()
    nondet p3 = Set(0, 1).oneOf()
    val cone = conesOf(records)
    val a = allocate(cone, sParams, [p0, p1, p2, p3])
    val gen = s.gen + 1
    if (not(contractOk)) all {
      s' = s, regs' = regs, infos' = infos,
      prog' = prog, ovs' = ovs, r' = r, bad' = bad,
    } else if (sInitFails) all {
      // Not marked initialized; everything else as it was.
      s' = { ...s, init: false },
      regs' = regs,
      infos' = infos,
      prog' = prog, ovs' = ovs, r' = r, bad' = bad,
    } else all {
      s' = {
        gen: gen,
        init: true,
        vptr: records.foldl(s.vptr, (v, rec) => v.put((rec.cls, rec.mod), gen)),
        cone: cone,
        count: records.length(),
        slots: a.slots,
        mem: vtables(cone, a),
      },
      regs' = regs.foldl([], (l, reg) => l.append({ ...reg, stamp: gen })),
      // commit_global_data: publish the slot and the generation in every copy.
      infos' = infos.foldl([], (l, i) => l.append({ ...i, gen: gen, slot: a.slots.get(i.key) })),
      prog' = prog, ovs' = ovs, r' = r, bad' = bad,
    }
  }

  // finalize(): the dispatch data is gone; the static_vptrs stay.
  action finalizeS = all {
    s' = { ...s, gen: s.gen + 1, init: false, mem: Map() },
    regs' = regs, infos' = infos,
    prog' = prog, ovs' = ovs, r' = r, bad' = bad,
  }

  // ---------------------------------------------------------------------------
  // R: initialize()

  // foreign_classes: the records of S that R reads.
  val visible: List[ClassRec] =
    if (MODE == 0) records.select(rec => s.vptr.keys().contains((rec.cls, rec.mod)))
    else if (MODE == 3) records
    else records.select(rec => rec.stamp == s.gen)

  // foreign_classes_changed (MODE 3): a record without S's stamp, or not as
  // many records as S read.
  val classesChanged: bool =
    records.foldl(false, (f, rec) => f or rec.stamp != s.gen) or records.length() != s.count

  val rClasses: Set[int] = classesOf(visible)
  val rCone: int -> Set[int] = conesOf(visible)

  // augment_methods: parameter_registry_not_initialized.
  val staleInfos: bool =
    infos.foldl(false, (f, i) => f or i.gen == 0 or i.gen != s.gen)

  // missing_class, missing_base: R does not find the class of a parameter or
  // of an overrider, or the overrider's class is not in the parameter's cone.
  val rErrors: bool =
    fKeys.foldl(false, (f, k) =>
      f or not(rClasses.contains(prog.fVp[k])) or
      ovs.get(k).exists(o =>
        not(rClasses.contains(o)) or not(rCone.get(prog.fVp[k]).contains(o))))

  // The entries R writes: for each foreign parameter, for each class of the
  // parameter's cone - in the lattice R rebuilt - at the class's v-table
  // pointer, plus the slot S published: (parameter, class, generation of the
  // v-table, slot).
  val rWrites: List[(int, int, int, int)] =
    fKeys.foldl([], (l, k) => {
      val slot = infos.select(i => i.key == k)[0].slot
      rCone.get(prog.fVp[k]).fold(l, (l2, c) => {
        val first = visible.select(rec => rec.cls == c)[0]
        l2.append((k, c, s.vptr.get((first.cls, first.mod)), slot))
      })
    })

  // A write lands where S reserved an entry for that parameter: in a live
  // v-table, of a class that S has in the parameter's cone.
  def reserved(w: (int, int, int, int)): bool =
    w._3 == s.gen and s.cone.keys().contains(prog.fVp[w._1]) and s.slots.keys().contains(w._1) and
    s.cone.get(prog.fVp[w._1]).contains(w._2) and s.slots.get(w._1) == w._4

  action initR =
    if (not(contractOk)) all {
      r' = r, s' = s, infos' = infos, bad' = bad,
      prog' = prog, regs' = regs, ovs' = ovs,
    } else if (staleInfos or (MODE == 2 and visible.length() != s.count) or
               (MODE == 3 and classesChanged)) all {
      r' = { ...r, init: false },
      s' = s, infos' = infos, bad' = bad,
      prog' = prog, regs' = regs, ovs' = ovs,
    } else all {
      // BOOST_ASSERT(iter != map.end()) in foreign_classes.
      bad' = bad
        .union(if (basesKnown(visible)) Set() else Set("a base is not in R's map"))
        .union(if (rErrors or rWrites.foldl(true, (ok, w) => ok and reserved(w))) Set()
               else Set("R writes outside the entries S reserved")),
      r' = if (rErrors) { ...r, init: false } else { init: true, ovs: ovs },
      // The writes that land in a v-table are done, reserved or not.
      s' = if (rErrors) s else {
        ...s,
        mem: rWrites.foldl(s.mem, (m, w) =>
          if (w._3 == s.gen and m.keys().contains((w._2, w._4)))
            m.put((w._2, w._4), Group((w._1, ovs.get(w._1).filter(o => rCone.get(o).contains(w._2)))))
          else m),
      },
      infos' = if (rErrors) infos
               else infos.foldl([], (l, i) => l.append({ ...i, installed: i.gen })),
      prog' = prog, regs' = regs, ovs' = ovs,
    }

  action finalizeR = all {
    r' = { ...r, init: false },
    s' = s, infos' = infos, bad' = bad,
    prog' = prog, regs' = regs, ovs' = ovs,
  }

  // ---------------------------------------------------------------------------
  // Registrations

  // A module registers classes: any of them. The static_vptr of each is null
  // unless it shares one with an earlier record.
  action registerClasses = {
    nondet classes = CLASSES.powerset().exclude(Set(Set())).oneOf()
    nondet mod = Set(0, 1).oneOf()
    all {
      regs.length() < MAX_REGISTRARS,
      regs' = regs.append({ classes: classes, mod: mod, stamp: 0 }),
      s' = s, r' = r, infos' = infos, bad' = bad, prog' = prog, ovs' = ovs,
    }
  }

  // A module is unloaded: its records leave the list, and so do their
  // static_vptrs, unless another record shares them.
  action unregisterClasses = {
    nondet k = 0.to(MAX_REGISTRARS - 1).oneOf()
    val rest = regs.slice(0, k).concat(regs.slice(k + 1, regs.length()))
    val kept = rest.foldl(Set(), (acc, reg) => acc.union(reg.classes.map(c => (c, reg.mod))))
    all {
      k < regs.length(),
      regs' = rest,
      s' = { ...s, vptr: s.vptr.keys().intersect(kept).mapBy(x => s.vptr.get(x)) },
      r' = r, infos' = infos, bad' = bad, prog' = prog, ovs' = ovs,
    }
  }

  // A module registers a copy of a method with a foreign parameter.
  action registerMethod = {
    nondet k = KEYS.oneOf()
    all {
      infos.length() < MAX_INFOS,
      infos' = infos.append({ key: k, gen: 0, slot: 0, installed: 0 }),
      s' = s, r' = r, regs' = regs, bad' = bad, prog' = prog, ovs' = ovs,
    }
  }

  // An overrider is added to R: any class of the parameter's cone.
  action registerOverrider = {
    nondet k = KEYS.oneOf()
    nondet c = trueCone.get(prog.fVp[k]).oneOf()
    all {
      ovs' = ovs.set(k, ovs.get(k).union(Set(c))),
      s' = s, r' = r, regs' = regs, infos' = infos, bad' = bad, prog' = prog,
    }
  }

  // ---------------------------------------------------------------------------
  // Invariants

  // What a call reads: nothing good outside the v-tables.
  def cell(c: int, slot: int): Cell =
    if (s.mem.keys().contains((c, slot))) s.mem.get((c, slot)) else Empty

  // A call through copy `i` of the method passes the checks of
  // runtime_checks: require_initialized, check_foreign_parameters.
  def callable(i: Info): bool = r.init and i.installed == s.gen

  // A class that an object can still have: one of its records is there, with
  // a v-table pointer.
  def alive(c: int): bool =
    records.foldl(false, (f, rec) =>
      f or (rec.cls == c and s.vptr.keys().contains((c, rec.mod))))

  // The call then reads, for an object of any such class that S has in the
  // parameter's cone, the group R computed for it: the overriders - those R
  // had when it was initialized - that apply to the class in S's lattice.
  val callOk: bool =
    infos.foldl(true, (ok, i) => ok and (not(callable(i)) or
      s.cone.get(prog.fVp[i.key]).filter(c => alive(c)).forall(c =>
        cell(c, i.slot) ==
          Group((i.key, r.ovs.get(i.key).filter(o => s.cone.get(o).contains(c)))))))

  // The copies of a parameter's record that S published agree on the slot,
  // the one S allocated.
  val copiesOk: bool =
    infos.foldl(true, (ok, i) => ok and (i.gen == 0 or i.gen != s.gen or i.slot == s.slots.get(i.key)))

  // S's own entries are still there.
  val nativeOk: bool =
    not(s.init) or range(0, prog.natives.length()).foldl(true, (ok, i) => ok and
      s.cone.get(prog.natives[i]).forall(c =>
        cell(c, s.slots.get(NATIVE + i)) == Native(NATIVE + i)))

  // No two parameters a class needs share a slot (the abstract allocator).
  val slotsOk: bool =
    not(s.init) or s.cone.keys().forall(c => {
      val needed = sParams.select(p => s.slots.keys().contains(p._1) and s.cone.get(p._2).contains(c))
      needed.foldl(Set(), (acc, p) => acc.union(Set(s.slots.get(p._1)))).size() == needed.length()
    })

  val noMissingBase: bool = not(bad.contains("a base is not in R's map"))
  val noStrayWrite: bool = not(bad.contains("R writes outside the entries S reserved"))

  val allInvariants: bool =
    noMissingBase and noStrayWrite and callOk and copiesOk and nativeOk and slotsOk

  // Coverage: these are expected to fail.
  val noCall: bool = infos.foldl(true, (ok, i) => ok and not(callable(i)))
  val noCallAfterLateClasses: bool =
    infos.foldl(true, (ok, i) => ok and not(callable(i) and s.count < records.length()))
  val noGroupOfTwo: bool =
    not(infos.foldl(false, (f, i) => f or (callable(i) and r.ovs.get(i.key).size() > 1)))

  // ---------------------------------------------------------------------------
  // Drawing a program

  action init = {
    nondet edges = CLASSES.map(i => 0.to(i - 1).map(j => (i, j))).flatten().powerset().oneOf()
    nondet n0 = CLASSES.oneOf()
    nondet n1 = CLASSES.oneOf()
    nondet nn = 0.to(2).oneOf()
    nondet f0 = CLASSES.oneOf()
    nondet f1 = CLASSES.oneOf()
    nondet ni = 1.to(2).oneOf()
    nondet c0 = CLASSES.powerset().exclude(Set(Set())).oneOf()
    nondet c1 = CLASSES.powerset().exclude(Set(Set())).oneOf()
    all {
      prog' = { edges: edges, natives: [n0, n1].slice(0, nn), fVp: [f0, f1] },
      regs' = [{ classes: c0, mod: 0, stamp: 0 }, { classes: c1, mod: 0, stamp: 0 }],
      infos' = [{ key: 0, gen: 0, slot: 0, installed: 0 },
                { key: 1, gen: 0, slot: 0, installed: 0 }].slice(0, ni),
      ovs' = KEYS.mapBy(k => Set()),
      s' = { gen: 0, init: false, vptr: Map(), cone: Map(), count: 0, slots: Map(), mem: Map() },
      r' = { init: false, ovs: KEYS.mapBy(k => Set()) },
      bad' = Set(),
    }
  }

  action step = any {
    initS,
    initR,
    finalizeS,
    finalizeR,
    registerClasses,
    unregisterClasses,
    registerMethod,
    registerOverrider,
  }
}

module asis {
  import mixed(MODE = 0, CONTRACT = 0).*
}

module asis_induced {
  import mixed(MODE = 0, CONTRACT = 1).*
}

module asis_strict {
  import mixed(MODE = 0, CONTRACT = 2).*
}

module asis_cone {
  import mixed(MODE = 0, CONTRACT = 3).*
}

module counted_cone {
  import mixed(MODE = 2, CONTRACT = 3).*
}

module fixed {
  import mixed(MODE = 3, CONTRACT = 0).*
}

module fixed_cone {
  import mixed(MODE = 3, CONTRACT = 3).*
}

module stamped {
  import mixed(MODE = 1, CONTRACT = 1).*
}

module counted {
  import mixed(MODE = 2, CONTRACT = 1).*
}
