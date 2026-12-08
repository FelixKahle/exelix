# Threads and pools

A pool is a fixed number of threads that your program owns. The library makes no pool of its own, keeps no global one,
and never picks a number of threads: whoever owns the threads decides how many. Code that has work to split is handed
an `Execution` instead, and runs on whatever it was handed.

## Making a pool

```cpp
exelix::ThreadPool pool(exelix::ThreadCount::of(4));
const exelix::Execution execution = exelix::Execution::on(pool);
```

`ThreadCount::of(4)` counts the calling thread: a pool of four starts three threads, and the thread that calls a loop
is the fourth. A count is never zero; `ThreadCount::of(0)` is a broken precondition. The makers say what they mean:

| maker | count |
|---|---|
| `ThreadCount::of(n)` | exactly `n`, at least 1 |
| `ThreadCount::one()` | the calling thread alone: a pool of it starts no thread |
| `ThreadCount::hardware()` | what the standard library says the hardware runs at a time, or 1 where it cannot tell |

## How many threads

The library never picks the number: whoever makes the pool does. `ThreadCount::of(n)` is a number the program chose,
from its own settings, from a flag, from what else runs on the machine. `ThreadCount::hardware()` asks the standard
library how many threads the hardware runs at a time: a number that differs from machine to machine, and that counts
the hardware's threads whether or not other programs keep them busy. From [`examples/failures.cc`](../../examples/failures.cc):

```cpp
// As many threads as the hardware runs at a time, the calling thread included: a number that differs from machine
// to machine, which is why nothing printed depends on it.
exelix::ThreadPool pool(exelix::ThreadCount::hardware());
```

A result that is reduced by parts does not depend on the count, so a pool of any size gives it. A part size worked
out from the count would make it depend on the machine: [the same result on every execution](determinism.md).

## A pool's life

A pool starts its threads when it is made and joins them when it is destroyed. It is neither copyable nor movable,
since its threads hold its address. Make it where it outlives the work: in `main`, or in the object that owns the part
of the program that uses it.

## Handing it on

An `Execution` is a small value that is trivially copyable and handed on by value. One on a pool points at the pool,
so the pool outlives every copy of it and every call made on one. The serial execution, `Execution::serial()`, is a
place of its own: no lock, no atomic and no call through a pointer stand between its loop and the work, and the
compiler sees through it. A pool of one thread runs its loops on the caller too, but through the pool's code.

```cpp
const exelix::Execution serial = exelix::Execution::serial();
const exelix::Execution on_pool = exelix::Execution::on(pool);
```

Code written against an execution does not know which one it runs on. `is_serial()` and `thread_count()` say, and an
execution prints as `serial` or as `pool of 4 threads`.

## Nesting, and several callers

The thread that opens a loop takes pieces of it itself, from the first, and the pool's threads that are free take the
rest. So a loop never waits for a thread to come, and a loop inside a piece of another never waits for the pool: whoever
opens a loop can finish it alone. Work may nest to any depth. A join inside a join, as
[`examples/join.cc`](../../examples/join.cc) counts primes by halving, runs on the same execution:

```cpp
const std::uint64_t middle = first + (end - first) / 2;
const auto [low, high] = execution.join(
    [execution, first, middle]
{
    return count_primes(execution, first, middle);
}, [execution, middle, end]
{
    return count_primes(execution, middle, end);
});
return low + high;
```

Any number of threads may call one pool at a time. Each caller takes part in its own loop, so a pool of `n` runs one
loop on at most `n` threads, and several loops at a time on more. The pool keeps its open loops in a line, and a free
thread goes to the oldest that still wants a thread, so a loop opened inside a piece of another is helped once the
outer loop wants no further thread.

## Two pools

A piece that runs on a thread of pool A may open a loop on pool B. Its thread takes part in that loop as any caller
does, from the first piece, and the free threads of B take the rest; no thread of B comes to A's loops, and no thread
of A but the caller comes to B's. While the piece is inside B's loop its thread is busy there, so A's loop has one
thread fewer for that time. Neither pool waits for the other: the loop on B can be finished by its caller alone, and
so can every loop on A. A piece that opens a loop on its own pool A is the nesting above: free threads of A take
pieces of it once A's older loops want none. In both cases what one pool's lock guards is its own: a loop on B takes
B's lock, never A's.

## Forking a process that holds a pool

A child made by `fork` has one thread, the one that called `fork`, and none of the pool's. It neither uses nor
destroys a pool it inherited, and ends by calling `exec` or `_exit`. Two things go wrong otherwise:

- Where another thread of the parent held the pool's lock at the moment of the fork, the child's copy of the lock is
  held for good, by a thread the child does not have. The first call in the child that takes the lock, a loop of two
  pieces or more on a pool that started a thread, or the pool's destructor, waits for it for ever.
- The child has none of the pool's threads. A loop that the forking thread was inside of waits for helpers that are
  not in the child, and the pool's destructor joins threads that the child does not have.

## What a pool must not see

- A pool is not destroyed while a loop of it is under way. A build with assertions ends the program there.
- A pool outlives every execution on it, and every call made on one.
- A forked child of a process that holds a pool neither uses nor destroys the pool, and calls `exec` or `_exit`.

## What it costs

A loop allocates nothing, takes the pool's lock a fixed number of times, and takes each piece by a read and an
addition of one atomic counter: [what a loop costs](../reference/api.md#what-a-loop-costs) has the counts. That
counter is one line of the cache that every thread of the loop writes, so work that is small per index goes by parts:
[What the operations cost](../explanation/performance.md) measures the difference. The threads of a pool wait asleep
while no loop has a piece for them, and cost nothing then.

## Calls

| call | what |
|---|---|
| `ThreadCount::of(n)`, `one()`, `hardware()` | how many threads, the caller included |
| `ThreadPool(count)` | starts `count - 1` threads; joins them when destroyed |
| `pool.thread_count()` | the count it was made with |
| `pool.run_pieces(count, piece)` | the pool's one operation: `piece(index)` for every index below `count` |
| `Execution::on(pool)` | the execution on the pool and the calling thread |
| `Execution::serial()` | the execution on the calling thread alone |
| `execution.is_serial()`, `execution.thread_count()` | where it runs |
