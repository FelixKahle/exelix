# Contributing

How exelix is built, tested and changed, for someone who has not worked on it before: what a change needs to be
accepted, and why. Open an issue first for anything larger than a fix, so that the design is agreed before the code
is written.

## What you need

- CMake 3.30 or later, and Ninja.
- Clang and GCC 16, both: every change builds with both. The presets call them `clang++`/`clang` and
  `g++-16`/`gcc-16`.
- For the preset `lint`: `clang-tidy`, `clang-format` and Doxygen. `clang-tidy` is found on the path or in
  Homebrew's `llvm`; elsewhere the cache variable `EXELIX_CLANG_TIDY` names it.

A machine whose compilers have other names names them at the configure step, which the build and test steps of the
preset then use, as CI does:

```sh
cmake --preset gcc-debug -DCMAKE_CXX_COMPILER=g++ -DCMAKE_C_COMPILER=gcc
```

A workflow configures again with the preset's own names, so on such a machine the steps are run one by one, or a
`CMakeUserPresets.json` of your own beside `CMakePresets.json`, which git ignores, names the compilers in presets that
inherit the project's.

## Building and testing

| preset | is |
|---|---|
| `clang-debug`, `gcc-debug` | assertions, the standard library's own checks, AddressSanitizer for the whole build and UndefinedBehaviorSanitizer for exelix's own code |
| `clang-release`, `gcc-release` | as a user's release build runs |
| `msvc-debug`, `msvc-release` | Microsoft's compiler, `cl`, in the environment of Visual Studio's tools: with assertions and no sanitizer, and as a release build runs |
| `clang-thread` | Clang with assertions under ThreadSanitizer, Abseil included: where a data race is found |
| `lint` | Clang with assertions, `clang-tidy` reading every source as it is compiled, and the checks no compiler makes as its tests |

The first configure of a preset fetches Abseil and GoogleTest at their pinned versions, and its first build compiles
them, which takes a few minutes. The build trees are under `build/<preset>`. While you work, build and test
`clang-debug`, and of it what your change touches; `clang-thread` where it touches a lock, an atomic or what two
threads share; and the `lint` tree, which reads only the sources that changed and those that include a header that
changed. A test is named for its suite and its case, `PartitionTest.EveryIndexLiesInExactlyOnePart`, and `-R` picks
tests by that name; an example's test is `exelix_example_<name>`:

```sh
cmake --preset clang-debug
cmake --build --preset clang-debug --parallel 4
ctest --preset clang-debug --parallel 4 -R Partition
cmake --build --preset lint --parallel 4
ctest --preset lint
```

`lint` checks, as its tests: `clang-format --dry-run -Werror` over every C++ source, and Doxygen, where a warning
fails. One alone is `ctest --preset lint -R exelix_check_format`.

A change is done when the six workflows pass, run once at its end. CI runs the same presets on Linux, macOS and
Windows for every pull request:

```sh
export CMAKE_BUILD_PARALLEL_LEVEL=4 CTEST_PARALLEL_LEVEL=4
cmake --workflow --preset clang-debug
cmake --workflow --preset clang-release
cmake --workflow --preset gcc-debug
cmake --workflow --preset gcc-release
cmake --workflow --preset clang-thread
cmake --workflow --preset lint
```

`clang-thread` links on macOS and not on Linux, where Clang's ThreadSanitizer runtime defines the global
`operator new` in a form the tests that count allocations cannot replace; CI runs it on macOS. The two presets of
Microsoft's compiler are run on Windows, by CI or from a prompt of Visual Studio's tools.

Runs that end: a test that runs workers carries a bound on busy turns, and a test that waits for another thread
waits with a bound (`exelix/testing/bounded_wait.h`), both far above what the test needs, so that a bug ends as a
failed test and not as a hang. A loop that allocates on each pass, or whose end rests on a property of the data,
carries a bound derived from the structure and an assertion that fails past it: a loop that runs away while it
allocates grows until the machine swaps, which costs more than a failed test.

## Where things go

The library is headers alone, in one namespace, `exelix`, in folders that are layers. A header includes only headers
of its own layer or below: `exelix/base` (attributes, printing, padding, the lock), `exelix/container`,
`exelix/pool`, `exelix/parallel`, `exelix/turns`. `exelix/testing` stands above them all, in `exelix::testing`, for
tests and benchmarks alone. No folder is named `internal`, `detail`, `utils`, `helpers`, `common` or `types`.

`CMakeLists.txt` lists every header in one of two file sets, in the order of its layer. `HEADERS` is the lent set,
the map `exelix/exelix.h` and the headers of what it lends: the interface. `implementation` is every other header a
lent header includes. A header is interface exactly where `exelix/exelix.h` includes it. A new test is
`exelix_add_test(exelix/<path>_test.cc)`; a new example `exelix_add_example(<name>)` in `examples/CMakeLists.txt`,
with its `examples/<name>.output` and its row in `examples/README.md`; a benchmark `exelix_add_benchmark(<name> ...)`
in `benchmarks/CMakeLists.txt`. No `.cc` file belongs to the library itself.

## Names

| thing | form | example |
|---|---|---|
| type, concept, template parameter | `UpperCamelCase` | `ThreadPool`, `WorkerStep`, `State` |
| function, member or free; variable, parameter | `snake_case` | `for_each_part()`, `busy_turn_bound` |
| data member of a class | `snake_case_` | `resting_` |
| member of a plain struct | `snake_case` | `busy_turn_bound` |
| constant, enumerator, value template parameter | `kUpperCamelCase` | `kPartSize`, `Status::kBusy` |
| macro | `EXELIX_UPPER_CASE` | `EXELIX_RESTRICT` |
| file | `snake_case.h`, `snake_case_test.cc` | `thread_pool.h` |

A question starts with `is_` or `has_`; a property that costs what reading a field costs is a noun. Names are words in
full: no `idx` or `tmp`, no `Manager`, `Helper` or `Impl`. A braced list that stands over several lines ends its last
element with a comma. What is not changed is `const`, a parameter in a definition included. Indices and counts are
`std::size_t`, and a cast is a `static_cast` with the bound that makes it exact stated beside it.

## Templates

- Every template has a `requires` clause, private ones included, and no parameter is a bare `auto`: a lambda that takes
  several types names its parameter, `[]<typename Place> requires(std::copyable<Place>) (const Place& place)`.
- A concept states what the body uses and no more.
- A call that takes any number of things takes a parameter pack and expands it, with a fold or an index sequence; no
  recursion over a pack, and no overload per count.
- What must not compile is constrained away and tested through a concept. The work of a loop is called through a
  reference to `const`, and its concept says so, so a callable that changes itself does not compile.

## Preconditions and checks

A condition is held by the first of these that fits: a design in which the wrong call cannot be written (a type of its
own, an `enum class`, a constructor that makes the invariant); a `DCHECK`, documented as `@pre`; or, for a table of
data the caller received from outside, a refusal by `std::expected`. Each `@pre` line is one condition, and has its
`DCHECK` in the body, in the same order. An access by an index has a check in front of it that the index is in range.

The check is written `DCHECK(condition) << message`, with the offending values in the message, never `DCHECK_EQ` and
never an `ABSL_` form. A message of a precondition begins ``called `Type::function` `` and gives the values; one of an
invariant says what should hold. Messages are lower case, with no full stop. `CHECK`, which a release build pays for,
stands only with a comment that says why. Whether assertions are on is asked as `#if EXELIX_ASSERTIONS_ON`, and no
layout or signature depends on it. Each precondition has a death test inside `#if EXELIX_ASSERTIONS_ON` that breaks it
and reads the message. Nothing throws: the library is built with `-fno-exceptions`.

## Threads and locks

Here a mistake is neither seen by a compiler nor found by a test that passes, so every rule has its argument written
beside the code it governs:

- A member that several threads read and write is marked `EXELIX_GUARDED_BY(lock)`, and a function that needs the lock
  held `EXELIX_REQUIRES(lock)`; Clang's analysis refuses an access without it. What is shared without a lock is an
  atomic, and each use carries a `//` line saying why its memory order suffices.
- The lock is a `Mutex`, taken only by a scoped `MutexLock` and let go for a scope only by a `MutexRelease`. A thread
  waits on a `std::condition_variable` with its condition, through `MutexLock::wait`, never without one.
- Every write that can make a waited-for condition true is followed by the notify of that condition's variable, made
  with the lock held, with the argument that no wakeup is lost.
- No lock is held while the caller's code runs. A thread waits only for threads that are at work, and each wait says
  whom it waits for and why those cannot wait for it. No sleep and no spin is a way to wait.
- Nothing is allocated in a loop or in a turn.
- What is promised about threads is tested under `clang-thread`, and a test that needs two threads at once proves they
  were: each waits, with a bound, until the other has arrived.

## Printing and hashing

A type prints through three hooks, the second and third delegating to the first: a `friend` `AbslStringify`, a
`std::formatter` that formats `absl::StrCat(value)`, and an `operator<<` that streams it. A type that hashes has a
`friend` `AbslHashValue` over the members `operator==` compares, and a `std::hash` that returns `absl::Hash`. Each is
written out per type, and every function that turns a value into text is marked `EXELIX_NOINLINE`, so that no caller
carries it inlined.

## Files

Every file starts with the licence header, in the comments of its language. In C++:

```text
// Copyright 2026 Felix Kahle
//
// Licensed under either of
//
// - Apache License, Version 2.0 (LICENSE-APACHE or http://www.apache.org/licenses/LICENSE-2.0)
// - MIT license (LICENSE-MIT or https://opensource.org/licenses/MIT)
//
// at your option. You may not use this file except in compliance with one of these licenses.
//
// Unless required by applicable law or agreed to in writing, software distributed under these licenses is
// distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the licenses for the specific language governing permissions and limitations under the licenses.
//
// SPDX-License-Identifier: MIT OR Apache-2.0
```

An include is a path from the root, `"exelix/pool/thread_pool.h"`, never one beside the file, and includes stand in
three blocks: the standard's, a dependency's, the library's own. A header's guard is `EXELIX_<PATH>_H_<HASH>`, with a
hash drawn once when the header is made and kept for good: a UUID in upper case, its hyphens written as underscores,
as `uuidgen` prints one. No `#pragma once`. `.clang-format` decides the layout; run `clang-format -i` on every file
you touch.

## Documentation

- Every public item has a `///` comment: one sentence of what it guarantees, its contract, its cost where a caller
  cares, and `@tparam`, `@param`, `@return`, `@pre`, `@invariant` as they apply. A doc says what there is; a proof
  sits in a `//` comment beside the code, and a `//` comment says why, not what.
- A blank line stands before every `///`, unless the comment opens its block. No comment draws a rule or heads a
  section.
- A page under `docs/` is of one kind: the tutorial, a guide to one task, reference, or explanation.
- A page shows only code that is built and run: every fence of C++ is a run of lines of a program under `examples/`,
  and every fence of `output` a run of lines of its `examples/<name>.output`. Write the example first, then quote it.
- A change of what a user sees changes its page, its example and `CHANGELOG.md` in the same commit.

## Tests

- GoogleTest with GoogleMock's matchers, one binary per tested file, beside it: `exelix/<path>_test.cc`.
- A test is written before the step it tests, and seen to fail because the step does not exist yet. A bug is fixed
  red first, in a commit of its own with its test.
- A test must be able to fail: one that would pass with the code under test deleted says nothing. Whether it can fail
  is judged by reading the test and the code it covers. The project runs no mutation-testing tool, and no change is
  tested by breaking working code to see a test fail.
- What must not compile is tested through a concept and a `static_assert`; what a type is, its range concept or its
  trivial copyability, by `static_assert`.
- What is promised on every execution is tested on every execution: `exelix/testing/executions.h` lends the serial one
  and pools of one, two and eight threads, and a result is compared with the serial one.

## Commits and pull requests

A move is only a move, and a split of a file is a split, each in a commit of its own. A commit message is plain prose
that says what is now true. Open the pull request against `main`; its template lists what a change is checked for.

## Your editor

clangd reads the compile commands from a build tree: `.clangd` at the root points it at `build/clang-debug`, which
`cmake --preset clang-debug` writes, with every flag and the headers of Abseil and GoogleTest. An editor that starts
clangd with `--compile-commands-dir` at the root needs a link there, which git ignores:

```sh
ln -s build/clang-debug/compile_commands.json compile_commands.json
```

`exelix/base/mutex_refused_read.cc` shows errors in an editor, and is meant to. The test
`exelix_base_mutex_refused_read` compiles it alone, with the build's compiler and flags, and holds that Clang refuses
five things in it: a guarded member read without the lock, one read inside a release of it, a lock taken twice, a lock
released that is not held, and a function that takes the lock called while it is held; and that it accepts the reads
made under the lock. The build of everything leaves the file out.
