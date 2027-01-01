# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

Boost.OpenMethod is a C++17 header-only library implementing open multi-methods (multiple dispatch). Unlike traditional virtual functions where dispatch occurs only on the first (`this`) parameter, open methods dispatch based on the runtime types of multiple arguments.

**Key Characteristics:**
- C++17 required
- Header-only library
- Part of the Boost ecosystem
- Supports both CMake and Boost.Build (b2)

## Build System

### CMake Build

**Basic build:**
```bash
mkdir build && cd build
cmake .. -DBOOST_SRC_DIR=/path/to/boost
cmake --build .
```

**Build with tests:**
```bash
cmake .. -DBOOST_OPENMETHOD_BUILD_TESTS=ON
cmake --build . --target tests
ctest
```

**Build with examples:**
```bash
cmake .. -DBOOST_OPENMETHOD_BUILD_TESTS=ON -DBOOST_OPENMETHOD_BUILD_EXAMPLES=ON
cmake --build .
```

**Important CMake options:**
- `BOOST_OPENMETHOD_BUILD_TESTS` - Enable tests (default: ON if root project)
- `BOOST_OPENMETHOD_BUILD_EXAMPLES` - Enable examples (requires tests enabled)
- `BOOST_OPENMETHOD_WARNINGS_AS_ERRORS` - Treat warnings as errors
- `BOOST_OPENMETHOD_ENABLE_REFLECTION` - Build the tests and examples with C++26 reflection; probes the compiler for the flags it needs (`-std=c++26 -freflection` on GCC 16) and fails the configure if it has none
- `BOOST_SRC_DIR` - Path to Boost source directory (default: `../..` or `$BOOST_SRC_DIR` env var)

### Boost.Build (b2)

**Build and test:**
```bash
b2 test
```

**Quick test (for CI):**
```bash
b2 test//quick
```

## Testing

### Running All Tests (CMake)
```bash
cd build
ctest
```

### Running a Single Test (CMake)
```bash
cd build
ctest -R test_dispatch  # Run specific test by name
# or directly
./boost_openmethod-test_dispatch
```

### Test Structure
- Test files: `test/test_*.cpp` - Standard unit tests using Boost.Test
- Compile-fail tests: `test/compile_fail_*.cpp` - Tests that should fail to compile
- Mixed build test: `test/mix_release_debug/` - Tests mixing debug/release builds
- Dynamic loading test: `test/dynamic_loading/` - Tests shared library support (requires Boost.DLL)
- 21+ test files covering dispatch, policies, virtual_ptr, RTTI, errors, etc.

### Compile-Fail Tests

Each `test/compile_fail_*.cpp` carries the diagnostic it expects in a marker comment right after
the license header:

```cpp
// Expected diagnostic, as a CMake regex (see CMakeLists.txt).
// expected-error: repeated inheritance
```

`test/CMakeLists.txt` globs `compile_fail_*.cpp`, extracts the regex with
`MATCHES "//[ \t]*expected-error:[ \t]*([^\r\n]+)"`, and hands it to
`openmethod_compile_fail_test` as the test's `PASS_REGULAR_EXPRESSION`. Adding a test is dropping
in a file - no build-file edit. A file with no marker is a configure-time `FATAL_ERROR`, so a
silently unchecked test cannot slip through. So is a marker containing a `;`:
`PASS_REGULAR_EXPRESSION` is a CMake list, so the `;` would split the regex into two alternatives
and the test would pass on either half. Write `.*` in its place. The glob has no `CONFIGURE_DEPENDS` (matching the
`test_*.cpp` glob above it), so a new file needs a manual re-run of `cmake`.

The same glob, in both `test/CMakeLists.txt` and `test/Jamfile`, also picks up
`doc/modules/ROOT/examples/troubleshooting/compile_fail_*.cpp`: the compile errors shown on the
troubleshooting page are tests, so the messages it quotes cannot drift from the library's. They
sit in a subdirectory because `doc/modules/ROOT/examples/CMakeLists.txt` builds every top-level
`*.cpp` as an ordinary example. Match a gcc curly quote (`‘postfix’`) with `.*`, not `.`: it is
three bytes, and the regex works on bytes.

**Every diagnostic the library emits has an entry on the troubleshooting page, so update the page
whenever an error is added, removed or reworded.** That covers a `static_assert` message, a runtime
error and its default-handler message alike. Do it in the same change: add, delete or retitle the
`####` entry in `doc/modules/ROOT/pages/troubleshooting.adoc` whose heading quotes the message. A
new entry takes the shape of its neighbours: an `*Example*` that reproduces the error, the cause,
then a `*Fix*` that corrects it. For a compile-time error the two listings are
`troubleshooting/compile_fail_<stem>.cpp`, with its `expected-error` marker, and
`troubleshooting/fix_<stem>.cpp`, which `test/CMakeLists.txt` and `test/Jamfile` compile as a test.
For a runtime error they are Boost.Test programs, `snippets/errors_<stem>.cpp` and
`snippets/fix_<stem>.cpp`. Where the error admits a second fix - typically changing the method
instead of the overrider - show it too, as `fix_<stem>_2.cpp` under an `*Alternative fix*` label
introduced by a sentence saying when to prefer it. After changing an example, run
`dev/ce_troubleshooting.py` to regenerate the Compiler Explorer link next to its `*Example*`
label, and `dev/ce_troubleshooting.py --check` to compile them all on Compiler Explorer. Nothing checks that the page lists every message: a removed error leaves
a stale entry, and an added one is simply missing.

The headers in `experimental/` are exempt for as long as the feature is not in the documentation:
their errors need compile-fail tests, in `test/experimental/`, but no entry on the page. Write the
entries when the feature gets its documentation.

`annotations.hpp` is no longer in `experimental/`, but it has no documentation yet, so the same
holds: its errors have compile-fail tests, `test/compile_fail_annotations_*.cpp`, and no entry on
the page. The entries are owed with its documentation.

The tested sources behind the reference's `include:` markers live in
`doc/modules/ROOT/examples/snippets/`, inside Antora's `examples` family, so that pages can include
them too (`include::example$snippets/...`). Antora ignores any directory of a module that is not
a family, so a page cannot reach files outside one.

Where the expected wording differs across compilers, match the common substring and say why in a
comment above the marker - `no matching` (clang/gcc "no matching function for call to" vs MSVC "no
matching overloaded function found"), `deleted function` (gcc "use of a", clang "call to", MSVC
"attempting to reference a").

**Do not let the compile-fail tests regenerate the build tree concurrently.** Each one runs
`cmake --build` on the shared tree as its test command, so when the tree is stale they all re-run
CMake at once and corrupt each other - on Ninja the losers die with `failed recompaction` /
`FAILED: build.ninja` before compiling anything, the expected diagnostic never appears, and the
test fails. It reproduces about two runs in three with `touch test/CMakeLists.txt; ctest -R
compile_fail -j32`, and not at all on an up-to-date tree, which is why it reads as random. The
empty `boost_openmethod-compile_fail_fixture` target plus `FIXTURES_SETUP`/`FIXTURES_REQUIRED`
does the regeneration once, before any of them.

**The Visual Studio `RESOURCE_LOCK` is still needed on top - do not remove it.** MSBuild is not
fixable by the fixture: every one of the 24 concurrent invocations walks the same project
dependency graph and stomps the same `.tlog`/`.lastbuildstate` files, not just `ZERO_CHECK`'s.
Measured with VS 18 2026 + `ctest -R compile_fail -j32`: without the lock, 7-13 of 24 fail on
*every* run; with it, 3/3 clean at 24s (serialized). The lock is scoped to the generator, so
**Windows already runs these fully parallel under `-G Ninja`** - 4/4 clean, 1.65s, same
`cl.exe`. That is the fast path on Windows; the generator cannot be defaulted from CMakeLists.txt
anyway (it is fixed before the file is read - only a preset or `CMAKE_GENERATOR` in the
environment can set it), and CI picks its own.

b2 is not affected - it compiles these sources as ordinary targets in its own dependency graph
instead of shelling out to a nested build (~40 runs at `-j32`/`-j64`/`-j128` are clean).

**b2 cannot check the message - do not try to make it.** `test/Jamfile` already loops
(`compile-fail $(src)`), but Boost.Build's `compile-fail` only inverts the exit status: the
`expect-failure-generator` sets `T_FLAG_FAIL_EXPECTED` and the engine flips OK/FAIL
(`tools/build/src/engine/make1.cpp:633`). The compiler's stderr is never captured - b2 writes a
stub `.o` containing the literal text `failed as expected` and a `.test` containing `passed`.
`capture-output` redirects output only for `run` tests, and `testing.jam` has no output-matching
rule at all. The workarounds - a compiler wrapper behind a custom toolset instance, or a
hand-rolled `make` action reimplementing the compile command per toolset - are not usable in Boost
CI. Message checking lives in CMake; the markers still document the intent under b2.

### Debug Mode Features
When building in Debug mode (`CMAKE_BUILD_TYPE=Debug`), runtime checks are automatically enabled via `BOOST_OPENMETHOD_ENABLE_RUNTIME_CHECKS`.

## Architecture

### Layered Design

The library is structured in three conceptual layers:

1. **Preamble Layer** ([preamble.hpp](include/boost/openmethod/preamble.hpp))
   - Foundational types: `type_id`, `vptr_type`, `virtual_<T>`
   - Registry and policy framework
   - Error types: `not_initialized`, `bad_call`, `no_overrider`, `ambiguous_call`, etc.
   - No executable dispatch code
   - An internal foundation, *not* an entry point: every other header pulls it in, and
     nothing outside `include/` includes it directly. See *Overriding the default registry*
     below.

2. **Core API** ([core.hpp](include/boost/openmethod/core.hpp))
   - `method<Id, ReturnType(Parameters...), Registry>` - Method implementation
   - `virtual_ptr<Class, Registry>` - "Wide pointer" combining object pointer + v-table pointer
   - Dispatch algorithms: `resolve_uni()` (single dispatch), `resolve_multi_*()` (multiple dispatch)
   - Override registration via `override_impl<>`
   - Class registration via `use_classes<>`

3. **Macro Layer** ([macros.hpp](include/boost/openmethod/macros.hpp))
   - `BOOST_OPENMETHOD(name, params, return_type)` - Declare method
   - `BOOST_OPENMETHOD_OVERRIDE(name, params, return_type)` - Declare overrider
   - `BOOST_OPENMETHOD_CLASSES(classes...)` - Register class hierarchy
   - Generates static registrar objects for automatic registration

### Key Concepts

**Open Methods**: Functions where dispatch depends on runtime types of multiple parameters, not just the first.

**Virtual Parameters**: Parameters marked with `virtual_<T>` or `virtual_ptr<T>` that participate in dispatch.

**Registries**: Template-parameterized contexts holding classes, methods, and policies. Default: `boost::openmethod::default_registry`.

**Policies**: Pluggable components controlling behavior:
- `rtti` - Type identification (std_rtti, static_rtti, custom)
- `vptr` - V-table storage (vptr_vector, vptr_map)
- `type_hash` - Type ID hashing (fast_perfect_hash with hash_fn function object)
- `error_handler` - Error handling strategy (default_error_handler, throw_error_handler)
- `output` - Diagnostic output destination (stderr_output)
- `attributes` - Visibility/DLL decoration (dllexport, dllimport, local)

**Dispatch Mechanisms**:
- Single dispatch: Direct v-table lookup `vtbl[slot]`
- Multi-dispatch: Stride-based indexing through multi-dimensional dispatch tables

**virtual_ptr**: A "wide pointer" combining object pointer with v-table pointer
for efficient dispatch. Key for enabling dispatch on non-polymorphic or smart
pointer types.

### Component Interaction

```
User Code → Macros → Core API → Preamble → Policies
                                    ↓
                            Static Registration
```

Static initializers generated by macros call core API functions to register
classes, methods, and overriders. The `initialize()` function builds dispatch
tables before first use.

## Code Conventions

### Formatting

The project uses clang-format with an LLVM-based style, **pinned to clang-format 22**:
`dev/reformat` calls `clang-format-22` explicitly, because 18 and 19 reject
`BreakAfterOpenBracketFunction` with `unknown key` and refuse to run at all.

- `AlignAfterOpenBracket: false`, plus `BreakAfterOpenBracket{Function,If,Loop,Switch}` and the
  braced-list pair `BreakAfterOpenBracketBracedList` / `BreakBeforeCloseBracketBracedList`.
  Continuations indent by 4; they are *not* aligned under the open paren. The pre-22 spelling was
  `AlignAfterOpenBracket: AlwaysBreak`, a misnomer - v22 maps that to `true`, which aligns. No
  `PenaltyBreak*` value and no `BlockIndent` achieves the 4-space indent; both were probed and
  ruled out.
- `AllowShortFunctionsOnASingleLine: false`
- No short blocks, if statements, or loops on single lines
- `Macros:` teaches clang-format to expand `BOOST_OPENMETHOD`, `BOOST_OPENMETHOD_OVERRIDE` and
  their kin to `ID PARAMETERS`. Without it the parameter list is parsed as an *expression*, where
  `&` is a binary operator, and the first parameter comes out as `Cat & a1`. The expansion
  deliberately omits the return type: with one in it, clang-format breaks after the return type
  and indents the method name by 8. `BOOST_OPENMETHOD_OVERRIDER` is deliberately **absent** - it
  appears in expression position (`...)::fn(args)`), where the expansion never applies and only
  wrecks the wrapping of the sites that do match.

**A blank line precedes a `return`**, unless the `return` opens its block - the whole body of a
function or lambda, the body of an `if`, a `case`. Where a comment is attached to the `return`,
the blank line goes above the comment, not between them. clang-format has no option for this, so
it is maintained by hand; `dev/reformat` will neither add nor remove these lines.

**Indentation lands on a multiple of 4.** clang-format measures a continuation from the column of
the enclosing bracket's *content*, not from the line's own indent, so a doubly-nested `((` yields
13/14/17 and no setting moves it - `AlignAfterOpenBracket` and `AlignOperands` were probed in
every combination. The fix is to remove a nesting level from the source (hoist the predicate into
its own trait), never to hunt for an option.

Three shapes clang-format cannot be configured into, so do not go looking:

- **A ternary breaks before `?` only when aligning `:` under the `?` would overflow.** It is
  fit-driven, so "break both operands unless the whole thing fits on one line" is not expressible.
- **Macro arguments in expression position keep the binary-operator spacing.** A hand fix to
  `BOOST_OPENMETHOD_OVERRIDER(poke, (std::ostream & os, ...), void)::fn(...)` is undone by the
  next run; only `// clang-format off` holds.
- **Files carrying `// clang-format off`** (most of `doc/modules/ROOT/examples/`) are hand-formatted
  for the rendered docs. Edit those by hand; a reformat will not touch them.

### `using namespace detail` vs `detail::`

A function body that names `detail::` more than once opens with `using namespace detail;` and
drops the qualification. A blank line follows the opening run of `using` declarations. The
directive covers the body only - the signature stays qualified:

```cpp
static void save(detail::tuple<States...>& to) {
    using namespace detail;

    (..., (get<States>(to) = get<States>(Registry::state().policies)));
}
```

A single use does not earn a directive: the `using` line costs a line, so it pays only where it
unwraps two or more. Measured across the tree, no single-use body qualified.

Two things a mechanical strip gets wrong - both were hit while doing this:

- **A using-*declaration* is not a use.** In `using detail::generic_compiler;` the qualification
  *is* the declaration; strip it and `using generic_compiler;` does not compile. Under a directive
  the declaration is redundant anyway, so delete the line instead of requalifying it.
- **`BOOST_OPENMETHOD_UNLESS_MRDOCS(detail::)` is not a qualification.** It hides one from MrDocs
  (see *Reference (MrDocs) constraints*) and must be left alone.

### Disassembly
Always show disassembly in **Intel syntax**, never AT&T (the toolchain's default
here). Add the flag to the invocation before pasting any output:
- `objdump -dC -M intel --no-show-raw-insn`
- `gcc -S -masm=intel` / `clang -S -masm=intel`

The doc comment of each hash policy (`fast_perfect_hash`, `minimal_perfect_hash`,
`two_level_hash`, `minimal_cover_hash`) carries the assembly of a call to its `hash`, as built by
`doc/modules/ROOT/examples/hash_call_<policy>.cpp` with clang 22, `-std=c++17 -O2`
(`-mbmi2` for `minimal_cover_hash`). It is a pasted snapshot: nothing checks it, so regenerate it
when a hash changes. The mangled `registry_state<...>::st` operand is written `st`.

### Compiler Requirements
Tests require these C++17 features (checked by Boost.Build):
- auto nontype template params
- deduction guides
- fold expressions
- if constexpr
- inline variables
- structured bindings
- `<charconv>`, `<string_view>`, `<variant>` headers

### Coverage exclusions

An `abort()` that follows a call to the error handler runs only if the handler returns, and then
ends the program, so no unit test covers it. Mark it `abort(); // LCOV_EXCL_LINE`, with nothing
after the marker: lcov (the Linux coverage job) and Boost.CI's `opencppcoverage.ps1` (the Windows
one) both leave such lines out. `.codecov.yml` can only ignore whole paths.

### Documentation (AsciiDoc)

Prose lives in `doc/modules/ROOT/pages/*.adoc`; explanations belong there, not in comments inside
the example sources under `doc/modules/ROOT/examples/`, which are pulled into the rendered page
verbatim through `include::example$file.cpp[tag=content]`. Pages hard-wrap at ~79 columns and use
`cpp:name[]` for API names that have a reference page.

**Render the docs; do not just eyeball the `.adoc`.** `doc/build_antora.sh` (~2 min, writes the
gitignored `doc/html/`) is the only way to catch markup that is silently mis-parsed — asciidoctor
emits no warning for it.

**Side-by-side comparisons use a table with AsciiDoc cells.** The house shape is
`[cols="1,1"]` + `|===` with a header row (`interop_any.adoc`, `registries_and_policies.adoc`,
`shared_libraries.adoc`). A cell holding a *block* - a code listing, a nested list - must be
introduced with `a|`, not `|`. The `a` makes the cell content parsed as AsciiDoc; without it the
`[source,...]` / `----` markup renders literally, and asciidoctor says nothing.
`interop_type_erasure.adoc` compares two dispatch sequences that way:

```
[cols="1,1"]
|===
| `openmethod_vptr` | `virtual_any`

a|
[source,asm]
----
mov	rax, qword ptr [rdi + 32]
----

a|
[source,asm]
----
jmp	qword ptr [rax + 8*rcx]
----

|===
```

`|` starts a new cell, so cell content containing one must escape it as `\|`. Quick structural
check before rendering - both counts must be even, and every `[source,X]` must be followed by
`----`:

```bash
grep -c '^----$' doc/modules/ROOT/pages/<page>.adoc
grep -c '^|===$' doc/modules/ROOT/pages/<page>.adoc
```

**The backtick-apostrophe trap**: never write a possessive right after a code span. Asciidoctor
parses ``` `any`'s ``` as `` ` `` + `any` + the **`` `' `` curly-apostrophe shorthand**, which
consumes the *closing* backtick; the opening one is then left unmatched and pairs with the next
backtick in the same paragraph. Two things break at once — a literal `` ` `` appears in the output,
and the following code span loses its `<code>` formatting:

```
source:   is part of the `any`'s type - whereas the `typeid_of`-based dispatch above
rendered: is part of the any's type - whereas the `typeid_of-based dispatch above
```

Reword instead: "the reference types of the `any`", "separate from that of `default_registry`".
``{apos}`` also works and matches the house style (`shared_libraries.adoc` uses ``{empty}`` for
plurals: ``` `virtual_ptr`{empty}s ```), but rewording is safer and reads better. Before building:

```bash
grep -rn "\`'" doc/modules/ROOT/pages/*.adoc    # must return nothing
```

After building, no stray backticks should survive outside code blocks —
`grep -n '\`' doc/html/openmethod/<page>.html` should only hit backticks inside C++ comments.

### Reference (MrDocs) constraints

MrDocs turns the condition of an `enable_if_t` used as a defaulted template argument into a C++20
requires-clause by copying the **raw source text** spanning the condition expression - it does not
walk the expression tree (cppalliance/mrdocs#1016, which upstream cannot fix until MrDocs can
manipulate expression trees). `BOOST_OPENMETHOD_UNLESS_MRDOCS(detail::)`, which hides the
`detail::` qualification of the exposition-only traits, therefore disappears only when it sits
*before* the first token of the condition: it expands to nothing under `__MRDOCS__`, so it falls
outside the copied range. Anywhere inside the condition - after a `!`, after a `&&`, inside
parentheses - its name is printed verbatim, whatever shape the macro has (function-like as here,
object-like, or a bare `#ifndef __MRDOCS__` around `detail::`). That is why a constraint with two
occurrences renders the first one correctly and leaks the second.

Two rules keep the reference clean; the long-form version lives next to the macro definition in
`core.hpp`:

- **The macro must be the first thing in the condition.** Spell a negation
  `BOOST_OPENMETHOD_UNLESS_MRDOCS(detail::) Trait<T> == false`, never `!... Trait<T>`.
- **One trait per condition.** When a constraint needs several, give each its own defaulted
  template parameter. MrDocs joins them with `&&`, in order, so the rendered clause is unchanged -
  and substitution short-circuits at the first failure, so a dependent type in a later condition
  (`typename Other::element_type`) is only formed once the earlier ones pass.

Between them these cover every constraint in the library, so **do not declare a member twice**, an
unqualified copy under `#ifdef __MRDOCS__` beside the real one. Only MrDocs ever compiles that
copy, so the two drift apart silently and the reference then documents a constraint the library
does not have. Most of the `#ifdef __MRDOCS__` blocks therefore *remove* declarations from the
reference (friends, deleted overloads) or describe something that has no real counterpart at all
(the `VirtualTraits` blueprint).

Only expressions are affected: types are printed from the AST, so the macro may appear anywhere in
one (`method::operator()` takes
`typename BOOST_OPENMETHOD_UNLESS_MRDOCS(detail::) StripVirtualDecorator<Parameters>::type...` and
renders correctly).

**The C++26 reflection API is the one exception, and it is a forced one.** MrDocs' front-end does
not implement P2996, so the reference build runs at `-D CMAKE_CXX_STANDARD=20` and
`BOOST_OPENMETHOD_HAS_REFLECTION` is 0 there: every `#if BOOST_OPENMETHOD_HAS_REFLECTION` block is
invisible to it. `register_classes` is therefore restated as a documentation stub in an
`#elif defined(__MRDOCS__)` branch at the end of `core.hpp`. That stub names no `std::meta` type,
so nothing has to stand in for one; should a future stub need to spell one, forward-declare it
under `#ifdef __MRDOCS__` in `detail/reflection.hpp`, where `include-symbols` in `mrdocs.yml`
(`boost::openmethod::**`) keeps it out of the reference. Two rules contain the drift:

- **Each doc comment exists exactly once, on the stub.** The real declaration carries only
  `//! @see @ref <name> for documentation.`, as `inplace_vptr_derived` already does. Never copy
  a doc comment into both branches.
- **Prefer widening a guard to writing a stub** whenever the code parses as C++20: a declaration
  that is plain C++17 or C++20 can be guarded with
  `#if BOOST_OPENMETHOD_HAS_REFLECTION || defined(__MRDOCS__)`, and MrDocs then reads the real
  definition instead of a copy that can drift.

The `register_classes` stub is spelled `template<auto... Groups>` where the real one is
`template<detail::reflection_group... Groups>`. The stub drops the group type, which is an
implementation detail the reference has no reason to name - its braces are the only thing a
caller writes.

**A macro defined in both branches of an `#if` must carry its doc comment on the `#else` one.**
MrDocs compiles that branch, and a comment separated from its `#define` by preprocessor directives
is not attached to it - `BOOST_OPENMETHOD_REGISTER_CLASSES` silently produced no page at all until
its comment was moved down. Symptom to watch for: a `xref:reference:<NAME>.adoc` that renders as a
literal `href="#reference:<NAME>.adoc"`.

### Doc-comment markup traps

MrDocs parses `//!` comments as Markdown plus Doxygen commands, then emits AsciiDoc. Seven shapes
mis-render silently; all seven were found by rendering, none by reading the source:

- **A line starting with `- ` becomes a list item.** House style uses ` - ` as an em-dash, which is
  fine mid-line but starts a stray bullet at the head of one. Rewrap so the dash never begins a
  line, or reword to a semicolon.
- **`@ref` inside `**bold**` breaks the span**, leaving literal `**` in the output. Bold plain text
  only: `**Options**: at most one @ref ... value`, not `**One @ref ... value**`.
- **An inline `` `^^::` `` loses both carets** and renders as `::`. Escape the first one -
  `` `\^^::` `` - which comes through as `^^::`. Only this spelling is affected; `` `^^app` `` and
  `^^::` inside an `@code` block are fine.
- **`@attention` is dropped silently**, paragraph and all: no admonition, no text, no warning.
  MrDocs knows `@note` and `@warning`, which render as NOTE and WARNING blocks wherever they sit in
  the description - the first paragraph after the brief included. Use one of those.
- **Emphasis cannot span a line break.** `**bold**` or `__bold__` opened on one `//!` line and
  closed on the next stays literal, asterisks and all - the paragraph shows `**Choose it ... a`.
  On one line, or with the break after the closing mark, it renders. Shorten the span so that it
  fits on one line.
- **AsciiDoc attribute references are not expanded.** `` `name`{empty}'s `` shows a literal
  `{empty}`: the braces reach the page as text. That trick is for `.adoc` pages only; in a doc
  comment reword ("that of `name`", "loads modules with `dlopen`").
- **A code span followed by a letter keeps its backticks**: `` `type_id`s `` renders as a literal
  `` `type_id`s ``, and the next code span in the paragraph loses its formatting. MrDocs passes the
  span to AsciiDoc as is, and a constrained span cannot end inside a word. Reword - "type ids",
  "`virtual_ptr` objects". A possessive (`` `obj`'s ``) is safe here, unlike in an `.adoc` page:
  MrDocs writes the apostrophe as `&apos;`. Before building:

  ```bash
  grep -rnE '//!.*`[^` ]+`[A-Za-z]' include/    # must return nothing
  ```

An `xref:reference:<name>.adoc` path works only for macros, which MrDocs puts at the top level.
A namespace-scoped symbol lives under `reference/boost/openmethod/`, so link it with
`cpp:<name>[]`, which resolves wherever the page ends up.

After a doc build, `grep -rl MRDOCS doc/html/` must return nothing.

**An `@ref` whose target MrDocs cannot find is not an error.** It emits the name as plain text,
which looks exactly like a deliberate code span in the rendered page - so a wrong target survives
indefinitely, and one that names a *real but wrong* symbol renders as a confident link to the
wrong page. Nothing in the build catches either. After a doc build, cross-check every `@ref`
target in the headers against the labels MrDocs actually turned into links, in the generated
AsciiDoc under `~/.cache/antora/reference-collector/reference/openmethod/main`:

```bash
grep -rho '@ref [A-Za-z_][A-Za-z0-9_:]*' include/ | sort -u
grep -rho 'xref:[^[]*\[`\?[^]`]*' ~/.cache/antora/reference-collector/reference/openmethod/main
```

A target that is not a library symbol - `abort`, `std::variant`, a named requirement such as
`AssociativeContainer` - is not an `@ref` at all: use a code span, or a Markdown link for a named
requirement.

## Common Development Patterns

### Working with Shared Libraries / DLL Support

A registry's entire mutable state - the class/method/overrider lists plus every stateful policy's
`state` - lives in one variable, `registry_state<Registry>::st`. Sharing a registry across modules
means sharing that one symbol. Three macros do it, each taking the registry as an argument and
emitting fully qualified names, so callers never open `namespace boost::openmethod`:

```cpp
BOOST_OPENMETHOD_IMPORT_REGISTRY(R);       // header, every TU of a client module
BOOST_OPENMETHOD_EXPORT_REGISTRY(R);       // header, every TU of the owning module
BOOST_OPENMETHOD_INSTANTIATE_REGISTRY(R);  // exactly one .cpp of the owning module
```

Methods need no decoration: method objects are *consolidated* across modules at `initialize()`
time, not shared through a symbol.

**Do not hand-write the underlying explicit instantiations.** They are not portable, and each
spelling compiles silently on one platform while failing on the other. With MSVC and the compilers
compatible with it, `__declspec(dllexport)` and `extern` are incompatible on an explicit
instantiation (MSVC warning C4910), so `EXPORT` expands to nothing and `INSTANTIATE` carries the
attribute. Everywhere else the attribute must be on the *declaration*, and repeating it on the
definition is an error on GCC, so `EXPORT` carries it and `INSTANTIATE` carries none. The macros
branch on `_MSC_VER`, not `BOOST_HAS_DECLSPEC`: MinGW and Cygwin use `__declspec` but take the
second spelling, because clang targeting MinGW ignores a `dllexport` on the definition of an
instantiation already declared (`-Wignored-attributes`, an error in Boost CI's MinGW CLANG64 job).

**`EXPORT` is load-bearing on ELF, not documentation.** Under `-fvisibility=hidden` (e.g. the Boost
super-project's `BoostRoot.cmake`) an owner TU with neither `EXPORT` nor `INSTANTIATE` instantiates
the state implicitly as a COMDAT; ELF merges COMDATs at the *most restrictive* visibility, so the
merged symbol goes module-local, the module exports nothing, and clients fail to link.
`test/implicit_shared_libraries/custom_registry/lib2.cpp` exists solely to guard that path.

**Registries are structs deriving from `registry<Policy...>`, never aliases - do not "simplify"
this.** The short struct name keeps mangled names short for everything keyed on the registry
(methods, virtual_ptrs, `static_vptr`, registrars); an alias would expand the full policy list into
all of them. That is also why the state is keyed on `Registry::registry_type` - the `registry<...>`
base - and never on the derived struct. `registry_state` is likewise a deliberately thin,
function-free class: that is the only shape MSVC will export whole and import via `extern template`.

One self-contained example per subdirectory of `doc/modules/ROOT/examples/shared_libs/`; tests in
`test/dynamic_loading/` (whose `registry_state_id()` is compared across modules to prove the state
is a single symbol) and `test/implicit_shared_libraries/`.

### Overriding the default registry

The registry is **forward-declared** before `core.hpp` - or any header that includes it,
`<boost/openmethod.hpp>` among them - and **defined after**. Do not reintroduce the old
"include a pre-core header, define the registry, `#define`, then include" idiom:
`preamble.hpp` and `default_registry.hpp` should appear nowhere outside `include/`. Nothing
enforces that automatically; check it by hand when touching this area:

```bash
git grep -n "openmethod/preamble.hpp\|openmethod/default_registry.hpp" -- doc test
```

```cpp
struct my_registry;
#define BOOST_OPENMETHOD_DEFAULT_REGISTRY my_registry

#include <boost/openmethod.hpp>
#include <boost/openmethod/policies/vptr_map.hpp>   // extra policies, any order
#include <boost/openmethod/initialize.hpp>          // the TU that calls initialize()

struct my_registry
    : boost::openmethod::default_registry::with<
          boost::openmethod::policies::vptr_map<>>::without<
          boost::openmethod::policies::type_hash> {};
```

`vptr_map` never calls the `type_hash` policy, so a registry that uses it drops the hash; keeping
it only costs a search for a hash factor at `initialize()`.

A registry the library provides needs no declaration at all - `default_registry`,
`indirect_registry` and the five stock policies are complete as soon as
`<boost/openmethod.hpp>` has been included, because `core.hpp` includes
`default_registry.hpp` *before* it tests the macro:

```cpp
#define BOOST_OPENMETHOD_DEFAULT_REGISTRY boost::openmethod::indirect_registry
#include <boost/openmethod.hpp>
```

This works because every use of the macro in the headers is a name-only context - a default
template argument, an alias, a deduction guide, or a member typedef inside a template. Three
rules:

- The registry must be **complete** before the first construct that instantiates it: a
  `BOOST_OPENMETHOD*` macro, `use_classes`, `method`, `virtual_ptr`, `inplace_vptr_base`,
  `initialize()`, or `BOOST_OPENMETHOD_{IMPORT,EXPORT,INSTANTIATE}_REGISTRY`. Violating this is
  a hard error (`incomplete type ... used in nested name specifier`, from `use_class_aux` in
  `core.hpp`) - never silent.
- It must name a **class**, declared with the same class-key (`struct`) as the definition. A
  `class`/`struct` mismatch is MSVC C4099, an error under the suite's `/W4 /WX`.
- **Qualify** the name if it could also be found in `namespace boost::openmethod`. The macro
  is expanded inside that namespace, so `#define BOOST_OPENMETHOD_DEFAULT_REGISTRY registry`
  binds to `boost::openmethod::registry` rather than the global one. That one is loud -
  `missing template arguments` - but a name that *does* resolve would bind to the wrong type
  silently. `::registry` works.

### Registry affinity

A class can name its registry instead of the program naming one for every class. Two spellings,
looked up in this order: a member typedef `boost_openmethod_registry`
(`detail::member_affinity` - ordinary member lookup, so inherited, hidden by a derived class's
own, ambiguous between two bases that disagree) and an ADL overload
`auto boost_openmethod_registry(Class*) -> Registry;`, preferably a hidden friend.
`inplace_vptr_base` provides both - the typedef and the hidden friend, the latter being
what answers the two-bases-that-disagree case the typedef alone cannot; neither is a redundant
second spelling of the other. The class then *declares* an affinity for that registry,
inherited by its derived classes, and `registry_affinity<T>` reads it back. `virtual_ptr` and the
smart pointer aliases default to it.

**The sentinel is `void`.** The catch-all `boost_openmethod_registry(...)` returns it, so an
affinity declared for the default registry itself still counts as declared.
`detail::registry_affinity_aux<T>::declared` is the raw answer (registry or `void`), and
`registry_affinity<T>` is the query, which maps `void` to `BOOST_OPENMETHOD_DEFAULT_REGISTRY` and
so always answers a registry. `using boost_openmethod_registry = void;` therefore means "declares
nothing". `void` rather than a dedicated struct because the sentinel appears in every
`virtual_<T, ...>` of every `method<...>`, and mangled names are long enough already.

**Every virtual parameter carries a registry, or adopts.** `virtual_` takes a registry parameter
of its own - declared in `preamble.hpp`, defaulted in `core.hpp` where the affinity machinery
exists, since C++ merges default template arguments across declarations:

| | carries |
|---|---|
| `virtual_<T>` | its class's declared affinity; **adopts** if the class declares none |
| `virtual_<T, S>` | `S` |
| `virtual_ptr<C>` | `C`'s affinity, else the macro default |
| `virtual_ptr<C, S>` | `S` |

`virtual_ptr` never adopts - it is a type in its own right and names a registry whether or not the
class declares an affinity. `virtual_` can, because it appears only in a method signature, and
that is what lets a method mix a class that has an affinity with one that has not.
`detail::param_registry` says what a parameter carries - **what it carries, never its class's
affinity**: a spelled `virtual_ptr<B, a_registry>` decides the method's registry even though `B`
declares nothing. `detail::agreed_registry` folds them, adopters abstaining. A method that names a
registry accepts any carrier - a parameter carrying another registry dispatches in it, see *Mixed
registries* below; one that names none takes what the carriers agree on, or the macro default, and
carriers that disagree are an error there ("carry conflicting registries"), which is what forces
a mixed method to name its registry.

**The answer is memoized, so every question carries a `Question` tag.** A class mentioned before
it is complete - `virtual_ptr<Node>` as a member of `Node`, or through a forward declaration - is
asked before a declaration further down its body can be seen, and an untagged class template
specialization would remember that answer for the whole TU. Refusing to answer is not an option:
`virtual_ptr<Node> next;` in a plain linked structure declares no affinity and must keep working
(`test_virtual_ptr_self_referential.cpp`, on develop since #109). So `declared_affinity_aux<Class,
asked>` is the answer that builds types, and `check_affinity<Class>` puts the same question again
under the `rechecked` tag at the points where the class must be complete anyway - a virtual
parameter in `validate_method_parameter`, a registration in `use_class_aux` - and refuses an
answer that has changed. That is where a wrong registry would do its damage. The ambiguous-bases
diagnosis in `adl_affinity` is guarded on the tag, or the recheck would repeat it.

Anchoring goes through `virtual_traits` (`detail::virtual_type<T, macro_default_registry>`), never
a bare `element_type` probe: a polymorphic class may define `element_type` and must keep its own
affinity.

**`use_classes` follows the affinities too, and is stricter than a method**, because a class list
has no parameter to adopt from and no spelling of its own to disambiguate with. A registry listed
last wins - a class declaring another is an error, one declaring none goes along. Without one, the
classes must be unanimous: all declaring the same registry, or none declaring one (then the macro
default). Mixing a declaring class with a non-declaring one is an error, where the same mixture
among a method's parameters is fine. `detail::class_list_registry` decides; `unanimous_registry`
is the strict fold, deliberately *not* `agreed_registry`.

Two things declare no affinity - but declaring none is not the same as contributing none, and the
interop shapes differ from one another. What each does, with the method on another registry:

| parameter spelling `R` | decides an unannotated method's registry | with a method naming another |
|---|---|---|
| `virtual_<Animal&, R>` (ordinary carrier) | yes | dispatches in `R` (mixed registries) |
| `virtual_<const std::any&, R>` (interop) | yes | dispatches in `R` - `test_mixed_registries_std_any.cpp` |
| `virtual_any<A, R>&` | no, abstains | error - `virtual_any.hpp`, "registry mismatch" |

- `interop/std_any.hpp`, `interop/boost_any.hpp`, `interop/boost_type_erasure.hpp` and
  `interop/virtual_any.hpp` declare no affinity for any class, so a class reached through them
  keeps whatever affinity it declares itself. A parameter may still *spell* a registry - a
  different thing from declaring an affinity, and the reason #116 gave the
  `validate_method_parameter` specializations the registry parameter `virtual_` gained in #113.
  **Those three headers no longer specialize `validate_method_parameter` at all** (#123). They
  used to accept every parameter of their shape unconditionally, without looking at the registry.
  They were there only because the generic rule did not recognize a `virtual_traits::vptr` as a
  way to reach a v-table; `detail::has_vptr_source` now names all three routes (the ADL hook, the
  parameter's `virtual_traits`, and `is_polymorphic`), asked of the registry the parameter
  dispatches in, so the generic rule covers the interop shapes and applies its affinity recheck to
  them. `parameter_traits` routes the parameter through `virtual_traits<const std::any&, R>`, so
  the held types register in `R` and dispatch there; the other interop headers are not tested that
  way. `interop/boost_type_erasure.hpp` keeps one specialization, and it is a *rejection*: an
  owning `any<C, _self>` passed by value. `virtual_any`'s are a different shape
  (`virtual_any<Any, Registry>&`) and still require the method's registry. None of this is covered
  in `doc/`.
- The C++26 `register_classes` still defaults to the macro - its groups may name a namespace,
  whose classes are only known during the scan that the choice of registry feeds.

**A test that selects a registry through an affinity needs no PCH marker.** The scan below exists
because `BOOST_OPENMETHOD_DEFAULT_REGISTRY` must be defined before `core.hpp` is parsed, and a
force-included PCH parses it first. An affinity has no such ordering relation to the library
headers, so those tests can share the PCH - do not add a fourth marker for them.

`test/CMakeLists.txt` withholds the shared PCH from any `test_*.cpp` that overrides the
registry - a force-included PCH would still precede the `#define`. It detects them by scanning
for the token `BOOST_OPENMETHOD_DEFAULT_REGISTRY` **or** for an include of a header that
carries the override on the file's behalf (`test_capture_errors.hpp` and
`test_checked_registry.hpp`). Add another such header and the scan has to learn about it: miss
one and the file still compiles, binds to `default_registry`, and fails at run time.

### Mixed registries

A virtual parameter dispatches in `detail::dispatch_registry<Parameter, R>` - what it carries, or
the method's registry `R` when it carries nothing - and everything per-parameter goes through that
registry: `parameter_traits`, `method::vptr` (the declared parameter is the template argument, not
`remove_virtual_<>` of it), the type ids (obtained from that registry's rtti, see below),
`init_bad_call` (one rtti per virtual argument). "Another registry" means another *state*:
`detail::same_registry` compares `registry_type`, so `struct zoo : default_registry {}` is the
default registry under a second name, and a parameter carrying it is native.

**Type ids never cross registries.** Two registries may give the same id to different classes, or
use rtti policies whose ids are not comparable at all (std_rtti's `type_index` on a `static_rtti`
id is UB). So a class of another registry is known by the pair (registry, type id), and every
operation on such an id - obtain, compare, hash, name, report - is a function pointer that the
method template builds from that registry's rtti and stores in the parameter's record.

- The method owns one `detail::foreign_parameter_info` per foreign parameter
  (`method::foreign_parameters`, a `std::array`), pushed onto
  `registry_state_type::foreign_parameters` of the parameter's registry S by the method's
  constructor. `method_info::foreign_begin/end` point at them. A foreign position has **no type
  id** in `vp_type_ids`, in the method or in an overrider: `vp_type()` on the record and
  `overrider_info::foreign_type(param)` produce it on demand, inside an `initialize()`.
- **S does one thing per parameter: it allocates the slot.** `augment_foreign_parameters` maps the
  parameter's class through its own `class_map` (`missing_class` is raised there, by S), gives the
  parameter a slot like any other (`generic_compiler::parameter::slot` points at it), leaves the
  entries empty (`vtbl_entry::method_index == no_method`, written as 0), and publishes the slot
  and its generation at commit. It never looks at the overriders, so adding an overrider only
  requires initializing the method's registry again.
- **R reads S's classes itself.** `generic_compiler::foreign_classes(param)` walks S's `class_info`
  list once per foreign registry, keyed by `foreign_class_map` (an `unordered_map` on `type_id`
  whose hash and equality are the record's `type_index_hash` and `type_index_equal`), and links
  the result with `link_classes()` - the rtti-free middle of `augment_classes` (closures, direct bases,
  numbering), which is why it lives in the non-template `generic_compiler`. The classes are real
  `class_` objects with `foreign_name` set (`is_foreign()`), so `build_dispatch_tables`,
  `is_more_specific` and the inline-overrider dedup (which compares `class_*` vectors, not ids)
  run unchanged. A `class_info` whose `static_vptr` is null was registered after S was
  initialized, and is skipped. `missing_class` and `missing_base` for a foreign class go through
  the record's function pointers, to S's error handler.
- The entry of a foreign class is `*ci[0]->static_vptr + slot`. The writes are collected in
  `foreign_writes` and done in `commit_global_data`, like everything else.
- `registry_state_type::generation` counts S's commits (and `finalize`s). A record remembers the
  generation its slot was published at (`generation`) and the one R built from
  (`installed_generation`). R's `initialize` refuses a record that is unpublished or stale; under
  `runtime_checks`, `method::check_foreign_parameters` refuses a call once S has been initialized
  again. Both raise `parameter_registry_not_initialized`. Consequence: S before R, R again after
  S, and a cycle (an R method with an S parameter, an S method with an R parameter) cannot be
  initialized.
- **R reads S's class list only if it is the one S's v-tables were built from.** At commit, S
  stamps every `class_info` it read with its generation (`class_info::generation`) and publishes
  their number (`foreign_parameter_info::class_record_count`) - only when it has foreign parameters.
  `generic_compiler::foreign_classes_changed` makes R raise `parameter_registry_not_initialized`
  if it finds a record without the stamp (registered since) or fewer than the count (unregistered
  since). Without it, R rebuilt S's lattice from records S never saw and wrote entries S had not
  reserved, or hit the `BOOST_ASSERT` in `foreign_classes`; the Quint model in
  `validations/mixed-registries` found both.
  `parameter_registry_classes_changed` in `test_mixed_registries.cpp` covers the two cases.
- Each module's copy of a method registers its own record. S groups them into one
  `foreign_parameter` with several `copies`, sharing a slot, by the key (`method_state`, method
  type id, `param`). The method's state address is one symbol per registry; the type ids are
  compared by `same_method`, which the method template builds from *its* registry's
  `rtti::type_index` - S cannot compare them itself, and a raw comparison would fail in exactly
  the multi-module case (one `type_info` per module). The key calls `method_type()` rather than
  reading `method_type_id`, which a deferring R has not resolved yet when S initializes.
  `copies_share_the_slot` in `test_mixed_registries.cpp` fakes a second copy - **a hand-built
  record must set every function pointer**, the two naming ones included.
- **Deferred rtti needs no special case.** `method::resolve_type_ids()` sets the method's own ids
  and the native positions only (`NativeParameters`); foreign ids are only ever asked for inside
  an `initialize()`, which is when the `deferred_static_rtti` contract allows it. No registry
  calls another's rtti during static construction. `test_mixed_registries_deferred.cpp` assigns
  its ids at the start of the test, so an early read yields 0 and fails.
- The C++26 scan (`method_traits_aux`) registers only the classes of the parameters that dispatch
  in the method's registry (`detail::dispatches_in`).
- `rebind_parameter_registry` still rebinds every `virtual_ptr` to the method's registry, so an
  overrider that spells a third registry on a foreign parameter gets "cannot find method" rather
  than "registry mismatch".

**The trace names everything, across both registries.** A registry cannot print another's type
ids on its own, so the record carries `type_name` (a class of S) and `method_name` (the method),
both writing to a `detail::erased_ostream` - a function pointer plus context that
`write_erased()` points back at the trace stream. **`write_erased` must return when `tr.on` is
false**: the functions may be null in a hand-built record, and MSVC crashed on exactly that. S
names the method wherever it mentions the parameter (the list of foreign parameters, slot
allocation, the entry it leaves empty). R prints the foreign classes by name wherever a `class_`
is printed, says under the method which slot and generation each foreign parameter got, and ends
with `Entries in the v-tables of other registries, written at commit`. **A registry with no
`output` policy cannot be traced at all** (`Registry::output::stream()` is `void`) - that is
existing behaviour, but it bites here, because a custom-rtti registry written for an example
often has no `output`.

Tests: `test_mixed_registries.cpp` (two number-based rtti policies that collide on purpose, plus
std_rtti; foreign first, second and only parameter; `next`; errors; re-initialization; copies
sharing a slot), `test_mixed_registries_affinity.cpp` (the affinity and spelling shapes that used
to be "registry mismatch" compile-fail tests), `test_mixed_registries_deferred.cpp` (deferred and
eager registries, both ways round), `test_mixed_registries_std_any.cpp` (an interop parameter) and
`test_mixed_registries_multiple_inheritance.cpp` (cones that are not ranges).

Two registries with the same policies are the same registry, and `default_registry` gains
`runtime_checks` in a Debug build: registries that a test means to keep apart must differ in some
other policy, e.g. `vptr_map`.

### Flattened headers for Compiler Explorer

`dev/flatten.py` rewrites every public header into a self-sufficient file under `flat/`; the
`antora` CI job regenerates them into the Pages artifact, so they are served from the root of the
site and a CE example can include them by URL. CE fetches those includes client-side, which is why
the host has to send CORS headers - GitHub Pages does, `access-control-allow-origin: *`.

**Upstream deploys from `develop` only; the fork deploys from any branch.** Any other branch would
clobber the site, and the fork is where a branch is tried out before it is merged - which is why
the `Deploy to GitHub Pages` step tests the repository *and*, for boostorg, the ref. The two sites
are `https://boostorg.github.io/openmethod` and `https://jll63.github.io/openmethod`, and CI
derives `--base-url` from `github.repository_owner` rather than hardcoding either: that URL is
baked into every generated header's banner and guard-check messages, so it has to name the site
the artifact is about to be deployed to. The script's own default is the canonical site,
boostorg.

The point of the exercise is that a CE example's include list matches a local one line for line:

```cpp
#include <https://jll63.github.io/openmethod/boost/openmethod.hpp>
#include <https://jll63.github.io/openmethod/boost/openmethod/initialize.hpp>
```

`boost/openmethod.hpp` is the root and carries its whole closure. **Every other header carries
only what the root does not provide** - its `detail/` headers, and `interop/virtual_any.hpp`,
which nothing includes directly. A dependency the root *does* provide becomes a guard check:

```cpp
#ifndef BOOST_OPENMETHOD_CORE_HPP
#error "<boost/openmethod/initialize.hpp>: #include <.../boost/openmethod.hpp> first"
#endif
```

so a missing root fails on one line instead of a wall of undeclared identifiers. Guard names are
read from the header being flattened, never hardcoded - several are legacy and do not match their
path (`initialize.hpp` is `BOOST_OPENMETHOD_COMPILER_HPP`, `preamble.hpp` is
`BOOST_OPENMETHOD_REGISTRY_HPP`, `policies/static_rtti.hpp` is
`BOOST_OPENMETHOD_POLICY_MINIMAL_RTTI_HPP`).

The rewriting is line-oriented, which holds only because no `#include <boost/openmethod/...>` in
the tree sits inside an `#if`. A `//!` doc comment containing one is left alone - the regex is
anchored at the start of the line.

`dev/check-flat.sh` (the `flat-headers` CI job, and `BOOST_SRC_DIR=... dev/check-flat.sh` locally)
compiles each generated header after the root, checks that each one *fails* on its own, and builds
and runs the `ce/*.cpp` examples against the generated tree. Those examples are also ordinary
tests in the CMake build (`ce/CMakeLists.txt`), so they cannot rot silently.

### Compiler Explorer links in the documentation

**A link from a doc page uses the normal includes, not the flattened headers.** The example
includes `<boost/openmethod.hpp>` as it would locally, and the link selects Boost from CE's
Libraries list. The flattened headers are for the `ce/` examples only.

`dev/ce_link.py` generates the link from the tagged region the page includes, as a
`godbolt.org/clientstate/<base64>` URL that carries the source itself:

```bash
dev/ce_link.py doc/modules/ROOT/examples/ast.cpp
```

Its constants fix the compiler (x86-64 clang 23.1.0), the options (`-std=c++17 -O2`) and the Boost
release (1.93). The NOTE at the top of `performance.adoc` states all three, so change them together.

- **A link runs the Boost release CE offers, not this tree.** An example that uses something newer
  than that release breaks its link. Compile it against that release's headers before linking it.
- **Nothing regenerates a link.** When an example changes, its link keeps the old code until
  `dev/ce_link.py` is re-run and the new URL pasted into the page. The troubleshooting page is the
  exception: `dev/ce_troubleshooting.py` rewrites its links in place.
- **The troubleshooting links quote a release, not `develop`.** They include
  `<boost/openmethod/...>` like every other link, so the message a reader sees is that of the
  Boost release in `BOOST`. A reworded diagnostic therefore makes `dev/ce_troubleshooting.py
  --check` fail until a release carries it; the CMake tests, which build against the tree, are the
  check that cannot drift.
- **A new Boost release is not on CE at once.** Until it is, the links name a library version CE
  does not list, and the includes do not resolve. Bump `BOOST` and the NOTE together, and run
  `dev/ce_troubleshooting.py --check` once CE offers the release.

### Annotations and macros

`annotations.hpp` (C++26 reflection only, namespace `boost::openmethod::annotations`) declares a
method as a function annotated with `[[=method]]`, and an overrider as one annotated with
`[[=override("name")]]`. Both produce the same core `method` and `override` types as the macros,
so the two styles differ only in how an overrider finds its method, and each can find a method
declared the other way:

- **An annotated overrider finds a macro method through the alias `BOOST_OPENMETHOD` declares
  for the method type** - the one the scan of `register_classes` uses. `macro_method` recognizes
  it by the id class: named `<name>_boost_openmethod`, and declared in the namespace that holds
  the alias. The suffix is read from `BOOST_OPENMETHOD_ID`, not repeated. The lookup therefore
  knows a method as either a function or a method type (`method_type`, `method_name` and
  `accepted_types` take both).
- **A macro overrider finds an annotated method through
  `BOOST_OPENMETHOD_DETAIL_UNGUIDED_METHOD`**, what `BOOST_OPENMETHOD_DETAIL_LOCATE_METHOD`
  derives from when no guide accepts the arguments. `macros.hpp` defines it as the class that
  reports the error; `annotations.hpp` redefines it to run the reflective lookup first. A macro
  is expanded where it is used, so the redefinition reaches every overrider that follows the
  include, and `macros.hpp` needs no reflection of its own. Without `annotations.hpp` the
  expansion is what it always was.

The guide is tried first, so a macro overrider sees the macro methods by real name lookup -
using-declarations included - and the annotated ones by the imitation in `find_methods`, which
cannot see a using-declaration, a using-directive or the members of an inline namespace:
reflection exposes none of them.

**An annotated overrider sees only the methods that come before it, as a call made there would -
in whatever namespaces and files they are.** The lookup runs where the registrar is, when every
declaration is visible, so it has to be told which methods precede the overrider. Each method
takes a number, `override` notes how many methods have one where the annotation is
(`methods_before`), and `find_methods` ignores a method with a greater number - also when it
decides whether an enclosing namespace declares the name, so a method declared later in a nearer
namespace hides nothing. The lookup then gives the same answer wherever it is made: in the body of
the overrider, for `next_overrider`, and in every registrar. When it fails, and a lookup without
the limit succeeds, the error is "the method is not defined before the overrider". A better match
that comes later is not an error: the overrider binds to the earlier method, as the macros do.

- **The count is kept by friend injection** (`tick`, `set_tick`, `is_ticked`). A constant
  evaluation has no state, reflection orders only the members of one namespace, a
  `source_location` stops at the file, and `define_aggregate`, the state that C++26 sanctions,
  runs only in a consteval block, which an annotation is not. GCC 16 warns about the technique
  by default (`-Wsfinae-incomplete`, plus `-Wnon-template-friend`); the header silences both
  around the two class templates. Boost.PFR ships the same trick (`core14_loophole.hpp`).
- **Every question needs a specialization of its own**, or `is_ticked<Key, N>` would answer once
  and for all. The constructors of `override`, and `next_numbered_method`, take a new `Key` from
  the default template argument `decltype([] {})`, a new closure type at each use; a method uses
  `method_id<Function>`. One constructor of `override` cannot delegate to the other: the lambda
  in the delegating call is one type for all.
- **Only methods tick; an overrider reads the count.** A lookup of `ticked` walks the overloads
  declared so far. With one tick per annotation, 4,000 annotations took 8 s, quadratically;
  with one per method, reading the count costs an overrider about 0.2 ms, and 0.4 ms after 200
  methods.
- **A bare `[[=method]]` runs nothing.** `method` is an object, and the value of an annotation
  is `reflect_constant` of the expression: no constructor is called, not even a copy constructor
  (probed on GCC 16). So a method declared as an annotated function takes its number in its
  body, where `method_of` is instantiated (`defined_method`), and a declaration without a body
  does not count (`compile_fail_annotations_method_defined_after_overrider.cpp`). Taking it at
  the declaration would need a call, `[[=method()]]`. A method that has no number when a lookup
  reads it takes one there.
- **`BOOST_OPENMETHOD` takes a number through `BOOST_OPENMETHOD_DETAIL_METHOD_ATTRIBUTES`**:
  empty in `macros.hpp`, redefined by `annotations.hpp` as an annotation on the alias that the
  macro declares. A macro method without it was declared before `annotations.hpp` was included,
  thus before any annotated overrider: its number is 0.
- **The registrars look each overrider up once.** `append_overrides` used to instantiate
  `overridden_method<Overrider>` for every overrider, to compare its answer with the one
  `next_overrider` had used in the body, and each instantiation walked the namespaces on its
  own: about 90 ms per overrider in a global namespace that holds the C library. The answer now
  depends on the overrider alone, so the comparison is gone. `test_annotations_many_overriders.cpp`
  compiles in about 4.5 s instead of 9.3 s; with 256 overriders, 6.5 s instead of 28 s, and 1 GB
  instead of 6.
- **`methods_when<Scope, Count>` shares one scan of a namespace** between the bodies of all the
  overriders that have `Count` methods before them, which is what `next_overrider` costs: it
  adds about 5 ms per overrider, where each used to scan for itself. It is instantiated after
  one of them, so it holds every method they can see; what it holds beyond that has a number
  above `Count`. The registrars scan for themselves: one scan serves every count.
- **Do not snapshot `members_of` in the annotation instead.** It was tried: each call
  materializes the whole namespace, 95 ms per overrider, and it cannot cover the namespaces that
  ADL adds, which the annotation does not know - it is evaluated before the function it is on is
  declared, and is not told which function that is. A `members_of` call whose arguments are
  constants is also evaluated where the consteval function that makes it is *defined*, not where
  that function is called.

`test_annotations_order.cpp` and `compile_fail_annotations_order.cpp` include the same headers in
the two orders. The lookup still differs from a real call in one way: the namespaces that ADL adds
for a class depend on whether the class is complete where the lookup is made. A macro overrider
of an annotated method is not concerned by any of this: `unguided_method_for` looks where the
macro is called, without a limit, so a declaration of the method is enough for it. Nothing here
was tried with modules, or with annotated declarations in a precompiled header.

### Custom RTTI
When `<typeinfo>` is unavailable or insufficient, use static_rtti or implement custom RTTI. See `doc/modules/ROOT/examples/custom_rtti/` and policies in `include/boost/openmethod/policies/`.

### Multiple Registries
Registries are completely independent. Use separate registries to:
- Isolate method sets
- Apply different policies to different method families
- Enable coexistence of incompatible configurations

Registry type must be specified consistently across related methods and classes. A method's
virtual parameters may dispatch in other registries, with other rtti policies - see *Mixed
registries*.

## File Organization

- `include/boost/openmethod/` - Public headers
  - `core.hpp`, `macros.hpp`, `preamble.hpp` - Main headers
  - `initialize.hpp` - Dispatch table construction
  - `annotations.hpp` - C++26 only: methods and overriders as annotated functions; not in the
    documentation yet
  - `default_registry.hpp` - Default policy configuration
  - `detail/` - Internal implementation details
  - `policies/` - Policy implementations
  - `interop/` - Interoperability with other systems
  - `experimental/` - Features that may change or go away in any release, in namespace
    `boost::openmethod::experimental`; not in the documentation
- `test/` - Unit tests and compile-fail tests; those of `experimental/` are in `test/experimental/`
- `doc/modules/ROOT/examples/` - Example programs
- `doc/modules/ROOT/pages/` - AsciiDoc documentation

## Dependencies (Boost Libraries)

Required:
- Boost.Assert
- Boost.Config
- Boost.Core
- Boost.DynamicBitset
- Boost.MP11 (metaprogramming)
- Boost.Preprocessor

For testing:
- Boost.Test
- Boost.SmartPtr

For examples:
- Boost.DLL (shared library examples)

## Development Workflow

1. Make changes to headers in `include/boost/openmethod/`
2. Build tests: `cmake --build build --target tests`
3. Run tests: `cd build && ctest`
4. For changes affecting examples: enable `BOOST_OPENMETHOD_BUILD_EXAMPLES`
5. Submit PRs against the `develop` branch

### Never commit build output, and ask before committing anything large

Stage named paths. `git add <dir>` and `git add -A` are not used here: b2's object trees (`bin/`
at the root and under `config/`, `test/`, `test/dynamic_loading/` and each
`test/implicit_shared_libraries/` variant) and CMake's `build/` sit in the working tree, and one
careless `git add test` commits them. **Ask before committing any build artefact, and before
committing any file over 1MB**, whatever its kind.

`.gitignore` is not a safety net. It has no effect on a path that is already tracked, and a branch
cut before an ignore rule landed does not carry it - which is how #103 merged 415 files of b2
output, 613 MiB expanded and 94 MiB in the pack on a repository of about 3 MB, days after #108
added the `bin/` rule meant to prevent exactly that.

On a Boost library the mistake is permanent, and rewriting `develop` is not a remedy:

- The superproject pins `libs/openmethod` by SHA, and its bot bumps that pin within minutes of
  every merge, so a rewrite orphans the commits `boostorg/boost` already points at -
  `git submodule update` then fails at those commits for good.
- The blobs stay reachable through `refs/pull/<n>/head`, which a maintainer cannot delete, and
  forks share object storage. Removing them for real is a GitHub Support matter.

So the only cheap fix is `git rm -r --cached` (#117), which cleans the tree and leaves the objects
in the pack forever. Not committing them is the whole defence.

### Posting in public on the maintainer's behalf

Anything published under the maintainer's account - a GitHub issue or comment, a PR body, a
mailing-list or forum post - must **identify its author in the text itself**, on the first line:

```
*(Written by Claude Code, on behalf of @jll63.)*
```

The account is a person's, and readers reasonably assume a human wrote what it says; an unlabelled
post misrepresents who is speaking, and a signature in the tool call or the commit trailer is not
visible to them. Ask before posting anyway - the attribution line does not substitute for consent.

## Important Implementation Details

### Static Registration
Classes, methods, and overriders register automatically via static constructors. This happens before `main()`. The `initialize()` function must be called before first method invocation to build dispatch tables.

### Dispatch Table Construction
The `initialize()` function:
1. Collects registered classes and overriders
2. Builds class hierarchy using provided inheritance relationships
3. Constructs dispatch tables using perfect hashing
4. Validates configuration (in debug mode or with runtime_checks policy)

### Virtual Pointer Mechanics
`virtual_ptr<T>` stores both object pointer and v-table pointer. It can be constructed from:
- Raw pointers (requires prior `use_classes` registration)
- Smart pointers (std::unique_ptr, std::shared_ptr, boost::intrusive_ptr)
- References
- Other virtual_ptr instances

The v-table pointer enables O(1) method dispatch.

### Policy State Pattern

Stateful policies keep their data in a nested `struct state` inside `fn<Registry>` and reach it
through the registry's shared state. `registry_state_type` automatically gathers every
policy's `state` into its `policies` tuple, so a policy's state is part of the single shared
`registry_state<Registry>::st` variable — no per-policy DLL decoration, `MAKE_STATICS` macro, or
`id()` function is needed (those were all removed).

To add state to a policy's `fn<Registry>`:

1. **Declare a public `struct state`** with the data members:
   ```cpp
   struct state {
       detail::hash_fn fn;
       std::vector<type_id> control;
   };
   ```
2. **Add a private accessor** returning this policy's slot in the registry's tuple:
   ```cpp
   static auto& st() {
       return Registry::template state<fast_perfect_hash>();
   }
   ```
   `Registry::state<P>()` (a templated overload of `Registry::state()`, alongside the
   non-template overload that returns the whole `registry_state_type<Registry>`) returns
   `P::fn<Registry>::state&` via `detail::get` (get-by-type) on the `policies` tuple.
3. **Use `st()`** wherever the state is read or written: `st().fn`, `st().control`, etc. (name it
   `st()` so it does not shadow the `state` type).

`registry_state_type` (in `preamble.hpp`) builds its `policies` tuple by instantiating each
policy's `fn<Registry>`, keeping those that have a nested `state` (`detail::has_policy_state`), and
storing one of each:
```cpp
mp_apply<detail::tuple,
    mp_transform<policy_state_t,
        mp_filter<has_policy_state,
            mp_transform_q<policy_fn_q<Registry>, Registry::policy_list>>>>
```
`detail::tuple` (defined in `preamble.hpp`) is a minimal tuple used instead of `std::tuple` —
which is very expensive to instantiate with MSVC — for the policy-state tuple, the `use_classes`
registrar tuple, and `method::override::impl`. It holds each element in a `tuple_element<T>` base
class (flat multiple inheritance, O(1) instantiation depth); `detail::get` retrieves an element by
type via a base-class cast. Element types must therefore be unique: lists that may contain
duplicates (`use_classes` with a class listed twice, `override<f, f>`) are deduplicated with
`mp_unique` before instantiating the tuple. The `initialize()`/`finalize()` *options* tuple
deliberately remains `std::tuple`: it is a documented policy-API signature.

Only the registry itself has an `id()` (returning `&state().classes`); the dynamic_loading test
uses it directly to compare the shared state address across modules.
