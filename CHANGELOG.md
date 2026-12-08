# Changelog

What each version of exelix holds. While the version is 0.x, a new minor version may change the interface.

## 0.1.0, unreleased

The first version: where work runs, and how workers take turns, for C++23.

### Building and using

- Headers alone: one CMake target, `exelix::exelix`, an interface library, and one header, `exelix/exelix.h`.
- Added to a project by `FetchContent` or `add_subdirectory`, where it defines no target of its own development, or
  found after an install by `find_package(exelix 0.1 CONFIG)`, with Abseil installed beside it.
- Abseil fetched by CMake at a pinned version, checked by its hash; a project that defines Abseil's targets first
  keeps its own.
- Built without exceptions and without RTTI; a program that uses it may be built with or without either. Nothing the
  library is handed may throw.
- Built and tested by CI with GCC 16 and Clang 22 on Linux, with the Apple Clang of Xcode, under ThreadSanitizer
  too, and GCC 16 on macOS, and with the clang-cl and Microsoft's own compiler of Visual Studio, both with
  Microsoft's standard library, on Windows.

### Threads

- `ThreadCount`, never zero: `ThreadCount::of(n)`, `ThreadCount::one()`, `ThreadCount::hardware()`. Prints as
  `8 threads`.
- `ThreadPool`, a fixed number of threads the program owns. Its one operation, `run_pieces`, lets the calling thread
  take part, so whoever opens a loop can finish it alone, and loops nest to any depth. A loop allocates nothing.
- `CachePadded<Value>`, one value on lines of the cache of its own, for the states and the places that different
  threads write: made from the arguments of a constructor of `Value`, read through `*` and `->`, copyable and movable
  as `Value` is; `CachePadded padded(value)` deduces `CachePadded<Value>`. Its alignment,
  `CachePadded<Value>::kAlignment`, is the larger of the alignment of `Value` and a distance chosen by the target
  architecture alone, so every build for one architecture lays it out alike.

### Loops

- `Execution`, where work runs: `Execution::serial()`, a plain loop on the calling thread, or `Execution::on(pool)`.
  Trivially copyable; prints as `serial` or `pool of 8 threads`.
- `for_each_index(count, work)`, the loop every other operation is written with.
- `for_each(columns..., work)`: the loop over the items of one or more columns at once, `work(index, item...)`.
- `for_each_part(part_size, columns..., work)`: the loop over the parts of one or more columns at once,
  `work(part, items...)`, each part of one column beside the same part of every other.
- `reduce_parts(part_size, columns..., initial, part_work, fold)`: the reduction over the parts of one or more
  columns, `part_work(part, items...)` per part, then the left fold of the parts' values from `initial` in the order
  of the parts, on the calling thread. The same on every execution, floating point included. The value needs no
  default, and the fold may keep state of its own; a work or a fold whose value would be narrowed is refused when it
  is compiled.
- `join(sides...)` of two or more sides: of sides that return nothing, or of sides that each return a value, which
  come back as a `std::tuple` in the order of the sides. A join that mixes the two is refused when it is compiled.
- `Partition`, the split of a run of indices into parts of a fixed size, its parts a random-access range, which cuts a
  part out of a column with `slice`. Prints as `10 indices in parts of 3`.
- Concepts for what a loop is handed: `Column`, `ItemWork`, `PartWork`, `PartReduction`, `ColumnsThenItemWork`,
  `ColumnsThenPartWork`, `ColumnsThenPartReduction` and `ConvertsWithoutNarrowing`. Work that changes itself is
  refused, and so is a temporary `std::vector` handed as a column.
- A build with assertions checks every precondition: columns of different sizes in one loop, a part size of zero, a
  loop of more pieces than the pool's counter can count, a pool destroyed while a loop of it is under way.

### Workers that take turns

- `Workers`, an execution and a `Schedule`, whose `run(states, shared, busy_turn_bound, opening, step, exchange)` runs
  one worker per state until every worker rests, a worker stops the run, or the bound on busy turns is passed, and
  returns how it ended as an `End`.
- `Schedule::kDeterministic`: rounds, the exchanges of a round in the order of the workers' ids, the same states,
  shared state and end on every execution. `Schedule::kOpportunistic`: first come, first served.
- `Opening`, what every worker does first, with no default: `Opening::kStep`, or `Opening::kExchange`, an exchange
  with no step before it, so that a worker that takes its work from the shared state starts with work.
- `BusyTurnBound`, the bound every run carries: `BusyTurnBound::of(20)`, explicit both ways. Prints as
  `20 busy turns` and hashes.
- `Status`, what an exchange answers: `kBusy`, `kRouse`, `kIdle`, `kStop`.
- `Turn`, what a step is handed: its worker's id, the execution of the run, and whether the run is halted.
  `Turn::outside_run(worker, execution)` makes a turn that is never halted, to call or test a step on its own.
- `WorkerId`, explicit both ways; prints as `worker 3` and hashes.
- A step returns nothing: a step that returns a value is refused when it is compiled.
- A run allocates its room before the first turn and nothing after.

### Documentation and examples

- A tutorial, guides by task, a reference that reads on GitHub, and the explanation of the design, of the words other
  libraries use, and of what the operations cost.
- Thirteen example programs, each a test that checks its own answer and is held to what it prints. Every piece of C++
  on the pages is a run of their lines, and every output a page shows a run of the lines they print.
- The reference of the interface, built from the headers by Doxygen.
