# exelix

[![CI](https://github.com/FelixKahle/exelix/actions/workflows/ci.yml/badge.svg)](https://github.com/FelixKahle/exelix/actions/workflows/ci.yml)
[![Licence: MIT OR Apache-2.0](https://img.shields.io/badge/licence-MIT%20OR%20Apache--2.0-blue.svg)](#licence)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue.svg)](docs/reference/compatibility.md)

exelix is a C++23 library for where work runs and how workers take turns. Loops, reductions and joins run on the
calling thread or on a pool of threads your program owns, with the same code, and a reduction gives the same answer on
both, to the last bit. Workers step side by side and exchange with a state they share one at a time, in an order that
is the same on every run where the program asks for that. It is for a program that has work to split and wants to
decide itself how many threads it gets: the library makes no pool of its own and never picks a number of threads.

## A first look

The same function sums the squares of 1 to 1000 on the calling thread and on a pool of four threads, from
[`examples/first_loop.cc`](examples/first_loop.cc). A loop over the items of a column fills it; a reduction over its
parts sums each part on its own and adds the sums in the order of the parts:

```cpp
std::uint64_t sum_of_squares(const exelix::Execution execution, const std::size_t count)
{
    std::vector<std::uint64_t> squares(count);
    execution.for_each(squares, [](const std::size_t index, std::uint64_t& square)
    {
        square = (index + 1) * (index + 1);
    });

    constexpr std::size_t kPartSize = 100;
    return execution.reduce_parts(kPartSize, squares, std::uint64_t{0},
                                  [](const std::size_t /*part*/, const std::span<const std::uint64_t> items)
    {
        return std::accumulate(items.begin(), items.end(), std::uint64_t{0});
    }, std::plus<>{});
}
```

The caller picks where it runs:

```cpp
exelix::ThreadPool pool(exelix::ThreadCount::of(4));
const exelix::Execution serial = exelix::Execution::serial();
const exelix::Execution on_pool = exelix::Execution::on(pool);

const std::uint64_t on_one_thread = sum_of_squares(serial, 1000);
const std::uint64_t on_four_threads = sum_of_squares(on_pool, 1000);
```

It prints:

```output
serial: 333833500
pool of 4 threads: 333833500
```

The parts depend on the column's length and the part size alone, never on the number of threads, so a sum of
floating-point numbers is the same on every execution too: [`examples/every_execution.cc`](examples/every_execution.cc)
holds that to the bit on pools of one, two and eight threads.

## What it holds

- **`Execution`**, where work runs: `Execution::serial()`, a plain loop on the calling thread, or
  `Execution::on(pool)`. Its operations are the loop over indices, `for_each_index`; the loop over the items of one or
  more columns, `for_each`; the loop over their parts, `for_each_part`; the reduction over their parts,
  `reduce_parts`; and the join of two or more sides, `join`, which returns what each side returned. Work may nest: a
  piece may run a loop of its own.
- **`ThreadPool`** and **`ThreadCount`**: the threads the program owns.
- **`Partition`**, the split of a run of indices into parts of a fixed size.
- **`CachePadded`**, a value on lines of the cache of its own, for the places that different threads write side by
  side.
- **`Workers`**, for any number of workers that each take a step on a state of their own, beside the others, and
  then make an exchange with the state they share, alone. Under `Schedule::kDeterministic` a run gives the same states
  and the same end on every execution; under `Schedule::kOpportunistic` a worker exchanges as soon as its step ends.

The compiler refuses what it can: work that changes itself is not handed to a loop that several threads run, a
temporary `std::vector` is not handed as a column, a step does not return an answer, and a bare number does not stand
where a bound on busy turns goes.

## When not to use it

exelix runs loops, reductions and joins that return when their work is done, and workers that take turns. It is not:

- **a library of futures or tasks.** There is no `submit`, no `async` and no `future`: nothing outlives the call that
  started it, and the caller takes part in the work while it waits.
- **a task graph.** Work that depends on other work is written as nested loops and joins, or as a run of workers; the
  library keeps no graph of dependencies and schedules none.
- **a work-stealing scheduler.** A loop's pieces are handed out from one counter, the oldest open loop first; no
  thread keeps a queue of its own for others to steal from.
- **a library for I/O.** There is no event loop and no asynchronous I/O: a piece that blocks on a read blocks a
  thread of the pool.

[Words from other libraries](docs/explanation/other-libraries.md) maps what other libraries call these onto exelix,
and says why some have no place.

## What it needs

- A compiler with C++23 that CI builds and tests with: GCC 16, Clang 22, the Apple Clang of Xcode on macOS 26, or,
  with Microsoft's standard library, the clang-cl or Microsoft's own compiler of Visual Studio.
- CMake 3.30 or later. CMake fetches the one dependency, [Abseil](https://abseil.io), at a pinned version.
- Linux, macOS or Windows. Every change is built and tested on all three:
  [Compatibility](docs/reference/compatibility.md) says with what.

## Adding it to a project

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

where `<commit>` is the full hash of the commit to build with (no version is tagged yet), and
`#include "exelix/exelix.h"`. The library is headers alone; the target brings C++23, the system's threads and the
parts of Abseil the headers use, which the first build compiles. [Getting started](docs/getting-started.md) builds a
first program step by step, and [Getting exelix into a project](docs/guides/installing.md) has `add_subdirectory` and
an install too.

## Documentation

[The documentation](docs/README.md) holds [a tutorial](docs/getting-started.md), guides by task, a reference that
reads on GitHub, and the explanation of the design. Every piece of C++ on it is a run of lines of one of the
[example programs](examples/README.md), which are built and run as tests. [What changed](CHANGELOG.md) is kept by
version, and [Contributing](CONTRIBUTING.md) says how to build, test and change the library.

## State

Version 0.1.0; no release is tagged yet. While the version is 0.x a new minor version may change the interface.
[Security](SECURITY.md) says how to report a vulnerability.

## Licence

MIT or Apache-2.0, at your choice: [LICENSE-MIT](LICENSE-MIT), [LICENSE-APACHE](LICENSE-APACHE).
