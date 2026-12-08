# Compatibility

What exelix is built and tested with, what it needs of a build that uses it, and what a version promises.

## Compilers and standard libraries

Every change is built and tested by [the CI workflow](../../.github/workflows/ci.yml), with assertions and sanitizers
and as a release build:

| system | compiler | standard library |
|---|---|---|
| Linux, Ubuntu 26.04, x86-64 | GCC 16 | libstdc++ of GCC 16 |
| Linux, Ubuntu 26.04, x86-64 | Clang 22 | libstdc++ of GCC 16 |
| macOS 26, arm64 | Apple Clang of the runner's Xcode | libc++ |
| macOS 26, arm64 | GCC 16 of Homebrew | libstdc++ of GCC 16 |
| Windows Server 2025, x64 | clang-cl of Visual Studio | Microsoft's |
| Windows Server 2025, x64 | Microsoft's compiler, `cl`, of Visual Studio | Microsoft's |

On Windows the debug build keeps its assertions but no sanitizer. The preset `clang-thread`, Clang with assertions
under ThreadSanitizer, runs on macOS, and so does the preset `lint`, clang-tidy and the checks no compiler makes, with
Homebrew's LLVM. `clang-thread` does not link on Linux: Clang's ThreadSanitizer runtime there defines the global
`operator new` in a form a program cannot replace, and exelix's tests that count allocations replace it. That is a
limit of exelix's own tests, not of the library: a program that uses exelix builds under ThreadSanitizer on Linux
as any other does.

The library uses only what all three standard libraries have: C++23 as each of them ships it, nothing of a later
standard and no extension. These are the compilers it is built and tested with.

## The build

- **C++23,** without a compiler's own dialect. The CMake target `exelix::exelix` asks for C++23; a project turns the
  dialect off and sets the standard for Abseil too with `CMAKE_CXX_STANDARD 23`, `CMAKE_CXX_STANDARD_REQUIRED ON` and
  `CMAKE_CXX_EXTENSIONS OFF`, as [Getting exelix into a project](../guides/installing.md) shows.
- **CMake 3.30 or later.** The presets use Ninja; a project that adds exelix by `add_subdirectory`, `FetchContent` or
  `find_package` may use any generator.
- **Abseil,** fetched by CMake at version 20260817.0 and checked by its hash, or a project's own where it defines
  Abseil's targets first. GoogleTest 1.18.0 is fetched only for exelix's own tests.
- **The system's threads,** which `exelix::exelix` links.

## Platforms

Linux, macOS and Windows, on x86-64 and 64-bit Arm. The library asks the system for nothing beyond the standard
library's threads, mutexes and condition variables, so any platform those run on should do. The one thing chosen by
architecture is the distance a `CachePadded` value keeps from its neighbours, 128 bytes on x86-64 and on 64-bit Arm;
[the table in the reference](api.md#the-distance-of-a-padded-value) has the others.

## What a version promises

- **While the version is 0.x,** a new minor version, 0.2 after 0.1, may change the interface, and says so in
  [the changelog](../../CHANGELOG.md). A new patch version, 0.1.1 after 0.1.0, does not. `find_package(exelix 0.1)`
  finds an install of 0.1.x alone.
- **What is interface:** the names that `exelix/exelix.h` lends, through the headers it includes. A header is interface
  exactly where the map includes it. The other headers are installed, since a template's body must reach the compiler,
  and their names stand in the namespace `exelix` beside the lent ones, but they are the implementation: they may
  change in any version.

## Exceptions

exelix throws nothing, and its own tests, examples and benchmarks are built with `-fno-exceptions`. A program that
uses it may be built with exceptions or without. Nothing the library is handed may throw: not the work of a loop, a
side of a join, the fold of a reduction, a step or an exchange. An exception that passed through the library's code
would leave a pool or a run in a state nothing describes. A failed allocation and a thread the system refuses to start
end the program.

## Assertions

A build with assertions, without `NDEBUG`, checks every precondition of the library and ends the program where one is
broken; a build with `NDEBUG` checks nothing and pays for nothing. No layout and no signature depends on which, so a
file built with assertions and one built without link into one program.

## No RTTI needed

The library uses no `typeid` and no `dynamic_cast`, and its own code is built with `-fno-rtti`.
