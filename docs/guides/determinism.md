# The same result on every execution

Code written against an `Execution` can give the same result wherever it runs: on the calling thread, on a pool of
two threads or of sixty-four, today and tomorrow. The library makes that easy to arrange and never breaks it itself:
it reads no clock and no randomness, walks no hash table, and never picks a part size or a number of threads. What
keeps a result fixed is the structure of the work. This page says which structures do, and what breaks them.

## Reduce by parts, in their order

A result reduced from the parts of a column in the order of their numbers is the same on every execution, because the
parts depend on the column's length and the part size alone. `reduce_parts` does exactly that, and so does a loop over
parts that writes one place per part and reduces the places after the loop. It holds for floating-point numbers too,
to the last bit. From [`examples/every_execution.cc`](../../examples/every_execution.cc):

```output
serial: 1.6449240668982281
pool of 1 thread: 1.6449240668982281
pool of 2 threads: 1.6449240668982281
pool of 8 threads: 1.6449240668982281
a plain loop: 1.6449240668982423
```

The plain loop is no execution of the reduction: it adds in another order, so it is another number. Compare a
reduction with itself on other executions, not with a loop written another way. [Reductions](reductions.md) has the
calls.

## Take a join's values in the order of its sides

A join returns what its sides returned in the order the sides are written, wherever they ran. Work split by halving,
whose halves depend on the range alone, adds its halves up the same way on every execution. From
[`examples/join.cc`](../../examples/join.cc):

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

## Run workers in rounds

Under `Schedule::kDeterministic` a run of workers goes in rounds: every worker that has a turn takes its step, the
steps side by side, and then the exchanges of the round are made in the order of the workers' ids. Where the steps and
the exchanges are deterministic themselves, the run gives the same states, the same shared state and the same end on
every execution, even where what a worker does depends on what it learned from the others.
[`examples/shared_best.cc`](../../examples/shared_best.cc) runs four walkers that share the best answer so far:

```cpp
const exelix::End end =
    exelix::Workers(execution, exelix::Schedule::kDeterministic)
        .run(walkers, best, exelix::BusyTurnBound::of(1000), exelix::Opening::kStep, walk_block, share_best);
```

What each walker keeps depends on the order of the exchanges, and that order is the same on every execution:

```output
serial: 7560 has 64 divisors, written down by worker 3
pool of 2 threads: 7560 has 64 divisors, written down by worker 3
pool of 4 threads: 7560 has 64 divisors, written down by worker 3
the walkers kept 2880, 2520, 5040 and 7560
```

The round in which a worker stops the run is made to its end, so no step of a deterministic run finds itself halted
early. Under `Schedule::kOpportunistic` a worker exchanges as soon as its step has ended, so on more than one thread the
order of the exchanges, and with it the result, may differ from run to run; on one thread the workers take their turns
in a line, and a run is the same every time.

## What breaks it

- **A part size worked out from the number of threads.** `thread_count()` differs between executions, and the parts
  with it. Fix the part size in the code, or work it out from the size of the work alone.
- **A result written from the pieces in the order they finish:** a shared sum of `double` added to under a lock or by
  an atomic, a list appended to as the pieces end. Write one place per piece or per part, and reduce the places in
  their order.
- **Work that is not deterministic itself:** a piece that reads a clock, a random device, or what another piece is
  writing at the same time; an exchange that walks a hash table whose order depends on the run of the program, as
  `absl::Hash` is seeded anew on each.
- **The opportunistic schedule on more than one thread,** and a step that acts on `turn.is_halted()` there: whether it
  sees the halt depends on timing.
- **A part size that changes.** The result of a floating-point reduction is fixed for a part size; another part size
  adds in another order.

## Testing that it holds

Run the work on the serial execution and on pools of several sizes, and compare every result with the serial one, to
the bit. [Testing code that takes an execution](testing.md) shows how.

## Calls

| call | keeps the result fixed by |
|---|---|
| `execution.reduce_parts(part_size, columns..., initial, part_work, fold)` | folding the parts' values in the order of the parts, on the calling thread |
| `execution.for_each_part(part_size, columns..., work)` | handing each part the same items on every execution |
| `execution.join(sides...)` | returning the sides' values in the order of the sides |
| `Workers(execution, Schedule::kDeterministic)` | making the exchanges of each round in the order of the workers' ids |
