# Getting exelix into a project

exelix is headers alone, with one CMake target, `exelix::exelix`. Linking it gives a target the include path, C++23,
the system's threads, and the parts of Abseil the headers use. There is nothing of exelix's own to compile.

## What a compiler must have

- C++23, as `-std=c++23`, without a compiler's own dialect. CI builds and tests the library with GCC 16 and Clang 22
  on Linux, with the Apple Clang of Xcode and GCC 16 on macOS 26, and with the clang-cl and Microsoft's own compiler
  of Visual Studio, both with Microsoft's standard library, on Windows;
  [Compatibility](../reference/compatibility.md) has the table.
- Only what libstdc++, libc++ and Microsoft's standard library all have.
- Builds with and without exceptions both work. The library throws nothing, and nothing it is handed may throw.
- Code built with assertions links with code built without: no layout and no signature depends on `NDEBUG`.

## By `FetchContent`

```cmake
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(exelix
    GIT_REPOSITORY https://github.com/FelixKahle/exelix.git
    GIT_TAG <commit>)
FetchContent_MakeAvailable(exelix)

target_link_libraries(my_program PRIVATE exelix::exelix)
```

`<commit>` is the full hash of the commit the project builds with, so that the build does not move when exelix does;
`git ls-remote https://github.com/FelixKahle/exelix.git main` prints the newest. No version is tagged yet; once one
is, its tag stands there instead. The standard is set before exelix is added, so that exelix, the Abseil it fetches
and the program are compiled with one standard, which Abseil's types depend on.

exelix fetches Abseil at a pinned version, checked by its hash, and builds only the parts it uses. The first build of
a project compiles them, which takes a few minutes.

## By `add_subdirectory`

With a copy of the repository in `third_party/exelix`:

```cmake
add_subdirectory(third_party/exelix)
target_link_libraries(my_program PRIVATE exelix::exelix)
```

The project sets C++23 before it adds the subdirectory, as above. As a subdirectory, exelix builds no test, no
example and no benchmark, and adds no install rule. Each of those options is on only where exelix is the top-level
project.

## A project that already has Abseil

Where a project defines Abseil's targets itself, by its own `FetchContent` or `add_subdirectory`, before it adds
exelix, exelix uses those and fetches nothing. Abseil's types depend on the language standard, so the project and
Abseil must build with the same one. exelix sets `ABSL_PROPAGATE_CXX_STD` for the copy it fetches. A project that
brings its own Abseil sets it too.

exelix never takes an Abseil that a package manager installed on the machine: a library built elsewhere may have been
built with another standard library or another standard.

## From an install

```sh
cmake --preset clang-release
cmake --build --preset clang-release
cmake --install build/clang-release --prefix /opt/exelix
```

installs the headers, the package files, and Abseil beside them. A project then finds it:

```cmake
find_package(exelix 0.1 CONFIG REQUIRED)
target_link_libraries(my_program PRIVATE exelix::exelix)
```

with `-DCMAKE_PREFIX_PATH=/opt/exelix`. While the version is 0.x, a project asks for a minor version, and a new minor
version may change the interface. One install serves every architecture.

## The options of the build

| option | default | does |
|---|---|---|
| `EXELIX_BUILD_TESTS` | on where top level | build the tests and register them with CTest |
| `EXELIX_BUILD_EXAMPLES` | on where top level | build the examples and run each as a test |
| `EXELIX_BUILD_BENCHMARKS` | on where top level | build the benchmarks and run each, small, as a test |
| `EXELIX_INSTALL` | on where top level | add the install rules |
| `EXELIX_SANITIZE` | off | AddressSanitizer for the whole build, UndefinedBehaviorSanitizer for exelix's own code |
| `EXELIX_SANITIZE_THREADS` | off | ThreadSanitizer for the whole build |
| `EXELIX_BUILD_CHECKS` | off | register the checks of the sources and of the documentation as tests |

## Calls

| call | what |
|---|---|
| `#include "exelix/exelix.h"` | the one header a program includes |
| `exelix::exelix` | the one CMake target |
| `find_package(exelix 0.1 CONFIG)` | finds an installed exelix |
