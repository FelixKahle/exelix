# Preconditions

A condition the library relies on is held in one of three ways, the first that fits:

1. **By design.** The wrong call cannot be written, or it means something. A thread count is a type that is never
   zero, a worker's id, a bound on busy turns and an opening are no numbers, and a run that passes its bound ends as
   `End::kBoundPassed`, which is an outcome and no broken precondition. Work that changes itself is refused when it is
   compiled, and so are a temporary `std::vector` handed as a column, a step that returns a value, a join of sides
   that return nothing with sides that return a value, and a reduction whose work or fold returns what does not
   convert to its value, or converts only by narrowing.
   [Troubleshooting](../guides/troubleshooting.md#the-compiler-refuses-a-call) shows what the compiler says.
2. **By a check in a build with assertions.** Every other precondition is written `@pre` in the reference and checked
   with `DCHECK` where assertions are on. A broken one ends the program with a message that names the call and the
   values. A release build, with `NDEBUG`, takes it as given and pays for nothing.
3. **Undefined where the library cannot see it.** A few conditions, listed below, are about what the program does
   beside the library, and no build checks them.

Develop against a build with assertions; the presets `clang-debug` and `gcc-debug` add the sanitizers too.

## Checked with assertions

| call | precondition | message begins |
|---|---|---|
| `ThreadCount::of(count)` | `count >= 1` | ``called `ThreadCount::of` with 0 threads`` |
| `ThreadPool::~ThreadPool()` | no loop of the pool is under way | ``called `ThreadPool::~ThreadPool` while a loop of the pool is under way`` |
| `pool.run_pieces(count, piece)` | `count` is at most the largest `std::size_t` less the pool's thread count | ``called `ThreadPool::run_pieces` with 18446744073709551614 pieces, on a pool of 2 threads`` |
| `execution.for_each_index(count, work)` | on a pool, `count` is at most the largest `std::size_t` less the pool's thread count | ``called `Execution::for_each_index` with 18446744073709551615 pieces, on a pool of 2 threads`` |
| `Partition(index_count, part_size)` | `part_size != 0` | ``called `Partition::Partition` with a part size of zero`` |
| `partition.slice(items, part)` | `items` holds `index_count()` elements | ``called `Partition::slice` with 3 items, on a partition of 4 indices`` |
| `execution.for_each(columns..., work)` | every column holds as many items as the first | ``called `Execution::for_each` with columns of 4, 3 items`` |
| `execution.for_each_part(part_size, columns..., work)` | `part_size != 0` | ``called `Execution::for_each_part` with a part size of zero`` |
| `execution.for_each_part(part_size, columns..., work)` | every column holds as many items as the first | ``called `Execution::for_each_part` with columns of 4, 5 items`` |
| `execution.reduce_parts(part_size, columns..., initial, part_work, fold)` | `part_size != 0` | ``called `Execution::reduce_parts` with a part size of zero`` |
| `execution.reduce_parts(part_size, columns..., initial, part_work, fold)` | every column holds as many items as the first | ``called `Execution::reduce_parts` with columns of 4, 6 items`` |

A failed check prints the condition and the message, as
[Troubleshooting](../guides/troubleshooting.md#a-failed-check) shows. A check of the pool's destructor sees every loop
that took the pool's lock. A loop of fewer than two pieces, or on a pool of one thread, runs on its caller alone and
holds nothing of the pool past its call. The bound on the count of a loop keeps the pool's counter of pieces, which
each thread of the loop may add to once past the count, from passing the largest `std::size_t`.

## Undefined in every build

| condition | broken |
|---|---|
| a `ThreadPool` outlives every `Execution` on it, every copy of one, and every call made on one | a call through a dangling pointer |
| the work of a loop writes only what its piece is handed; a step writes only its own worker's state | a data race |
| the states and the shared state of a run are read and written by the run alone while it is under way | a data race |
| nothing the library is handed throws: the work of a loop, a side of a join, the fold of a reduction, a step, an exchange | a pool or a run in a state nothing describes, or the end of the program |
| an object that was moved from is only destroyed or assigned to | a null pointer read |
| a forked child of a process that holds a pool neither uses nor destroys the pool, and calls `exec` or `_exit` | a lock held for good by a thread the child does not have, a loop that waits for helpers the child does not have, a destructor that joins threads the child does not have: [Threads and pools](../guides/pools.md#forking-a-process-that-holds-a-pool) |

The data races are found by ThreadSanitizer, in the preset `clang-thread`, where a test runs them.

## What ends the program in every build

A failed allocation, and a thread the system refuses to start. The library is built without exceptions and has no
other way to report either.
