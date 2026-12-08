# Getting started

This page goes from an empty folder to a program that sums the squares of 1 to 1000, once on the calling thread and
once on a pool of four threads, and gets the same answer from both. The program is
[`examples/first_loop.cc`](../examples/first_loop.cc), which is built and run with exelix's own tests.

## What you need

- CMake 3.30 or later, and Ninja; another generator of CMake does as well.
- A compiler with C++23 that exelix is built and tested with: GCC 16, Clang 22, the Apple Clang of Xcode on macOS 26,
  or, with Microsoft's standard library, the clang-cl or Microsoft's own compiler of Visual Studio.
  [Compatibility](reference/compatibility.md) lists what CI builds.
- A connection to GitHub for the first configure, which fetches exelix, and exelix fetches Abseil. The first build
  compiles the parts of Abseil that exelix uses, which takes a few minutes; later builds reuse them.

## 1. Two files

Make a folder with two files. The first is `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.30)
project(first_loop LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(exelix
    GIT_REPOSITORY https://github.com/FelixKahle/exelix.git
    GIT_TAG <commit>)
FetchContent_MakeAvailable(exelix)

add_executable(first_loop main.cc)
target_link_libraries(first_loop PRIVATE exelix::exelix)
```

`<commit>` is the full hash of the commit of exelix your project builds with, which keeps the build from moving when
exelix does. No version is tagged yet; the hash of the newest commit on `main` is the first word that this prints:

```sh
git ls-remote https://github.com/FelixKahle/exelix.git main
```

The standard is set before exelix is added, so that exelix, Abseil and your program are all compiled as C++23 without
a compiler's own dialect: Abseil's types depend on the standard, and every part of the program must agree on it.

The second file is `main.cc`, the whole of the example:

```cpp
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <numeric>
#include <span>
#include <string_view>
#include <vector>

#include "exelix/exelix.h"

namespace
{
    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // The sum of the squares of the numbers 1 to `count`, worked out on `execution`.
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
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution serial = exelix::Execution::serial();
    const exelix::Execution on_pool = exelix::Execution::on(pool);

    const std::uint64_t on_one_thread = sum_of_squares(serial, 1000);
    const std::uint64_t on_four_threads = sum_of_squares(on_pool, 1000);

    std::cout << serial << ": " << on_one_thread << '\n';
    std::cout << on_pool << ": " << on_four_threads << '\n';
    const bool correct = expect(on_one_thread == 333'833'500, "the sum of the squares up to 1000 is 333833500") &&
        expect(on_four_threads == on_one_thread, "the sum is the same on the pool");
    return correct ? 0 : 1;
}
```

The rest of this page goes through it.

## 2. A pool, and two places to run

A pool is threads your program owns. `ThreadCount::of(4)` is four threads with the calling thread counted, so the pool
starts three, and the thread that calls a loop is the fourth. An `Execution` says where work runs: on the calling
thread alone, or on a pool.

```cpp
exelix::ThreadPool pool(exelix::ThreadCount::of(4));
const exelix::Execution serial = exelix::Execution::serial();
const exelix::Execution on_pool = exelix::Execution::on(pool);
```

An execution is a small value, copied freely. One on a pool points at the pool, so the pool must outlive it. This one
lives in `main` and outlives everything.

## 3. A loop over the items of a column

The work takes an execution and does not know where it runs. The first loop fills a column with the squares. `for_each`
calls the work once per item, with the item's index and the item, to read or to write:

```cpp
std::vector<std::uint64_t> squares(count);
execution.for_each(squares, [](const std::size_t index, std::uint64_t& square)
{
    square = (index + 1) * (index + 1);
});
```

On a pool the calls run on several threads at once, in no fixed order, so each call writes only the item it is
handed. The work is a lambda that captures nothing it changes; a loop refuses, when it is compiled, work that changes
itself.

## 4. A reduction over parts, and a sum that is the same everywhere

A sum is not written into one variable from many threads. `reduce_parts` does it by parts:

```cpp
constexpr std::size_t kPartSize = 100;
return execution.reduce_parts(kPartSize, squares, std::uint64_t{0},
                              [](const std::size_t /*part*/, const std::span<const std::uint64_t> items)
{
    return std::accumulate(items.begin(), items.end(), std::uint64_t{0});
}, std::plus<>{});
```

It takes four things after the part size and the column:

- **The part size**, 100: the column of 1000 squares is cut into 10 parts of 100 items, the last of which could be
  shorter.
- **The initial value**, `std::uint64_t{0}`: where the fold starts, and what fixes the type of the result. A sum
  starts from 0.
- **The work of a part**, the lambda: it is called once per part, with the number of the part and a `std::span` of
  the part's items, and returns the part's value, here the sum of its items. On a pool the parts run on several
  threads at once, so the work keeps no state of its own and reads only what it is handed.
- **The fold**, `std::plus<>`: once every part has returned, the calling thread folds the parts' values into the
  initial value, one after another in the order of the parts: `((0 + s0) + s1) + ... + s9`.

The parts depend on the column's length and the part size alone, never on the number of threads, and the fold adds
their values in their order on one thread. So every execution makes the same additions in the same order, and the
result is the same on every execution. That holds for floating-point numbers too, whose sum depends on the order of
its additions: [`examples/every_execution.cc`](../examples/every_execution.cc) sums 100000 doubles on pools of one, two
and eight threads and gets the same number to the last bit on each. [Reductions](guides/reductions.md) has more.

## 5. Run it both ways

```cpp
const std::uint64_t on_one_thread = sum_of_squares(serial, 1000);
const std::uint64_t on_four_threads = sum_of_squares(on_pool, 1000);

std::cout << serial << ": " << on_one_thread << '\n';
std::cout << on_pool << ": " << on_four_threads << '\n';
```

An execution prints where it runs. The program checks its own answer and exits with 1 where it is wrong.

## 6. Build and run it, with the checks on

Build with assertions while you develop. Every precondition of the library is checked there, and a broken one ends
the program with a message that names the call and the values. From the folder of the two files:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/first_loop
```

CMake takes the compiler it finds first. To choose one, name it at the first configure of the folder `build`, as
`-DCMAKE_CXX_COMPILER=g++-16` or `-DCMAKE_CXX_COMPILER=clang++`; a configure that has run keeps its compiler, so delete
`build` to change it. The first configure fetches, and the first build compiles Abseil, which takes minutes. The
program prints:

```output
serial: 333833500
pool of 4 threads: 333833500
```

A release build, `-DCMAKE_BUILD_TYPE=Release`, defines `NDEBUG`, takes the preconditions as given and pays for none
of them. [Preconditions](reference/preconditions.md) lists them.

## Where next

- [Loops](guides/loops.md): the loop over indices, the loop over several columns at once, and the loop over parts.
- [Reductions](guides/reductions.md): values that are no number, and a reduction written by hand.
- [Joins](guides/joins.md): two or more pieces of work side by side, each returning a value.
- [Workers](guides/workers.md): workers that take turns and exchange with a state they share.
- [Threads and pools](guides/pools.md): how many threads, and what may call a pool.
- [Getting exelix into a project](guides/installing.md): `add_subdirectory`, an install, and a project that already
  has Abseil.
- [Troubleshooting](guides/troubleshooting.md): what the compiler refuses, and what a failed check says.
