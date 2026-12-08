# What the operations cost

One measurement of each way of work, on the calling thread and on a pool. It is a record, not a promise: the numbers
are of one machine on one day, and nothing fails on them. What they show is how to write a loop.

## The program

[`benchmarks/execution.cc`](../../benchmarks/execution.cc) fixes the amount of work, never the time: a column of
4000000 numbers, and 16 workers that take 200 turns each. It runs each way on three executions: the serial one; a pool
of one thread, which is the cost of the pool's own code with no second thread to share the work; and a pool of as many
threads as the machine has. Each is run five times, and the program prints the least and the middle time of the five
and what one run asks of the heap on the calling thread.

| way | the work |
|---|---|
| loop over items | every item of the column is scrambled, one piece per item |
| loop over parts | the same work, by parts of 4096 items |
| reduction by parts | the same scrambles, by parts of 4096 items, each part summing its own and the sums folded in the order of the parts |
| join | the sum of the column by halving, down to runs of 4096 items |
| workers in rounds | 16 workers whose step scrambles a number 20000 times and whose exchange adds it to a shared sum, deterministic |
| workers first come | the same workers, opportunistic |

To run it:

```sh
cmake --preset clang-release
cmake --build --preset clang-release --target exelix_benchmark_execution
build/clang-release/benchmarks/exelix_benchmark_execution
```

## The numbers

An arm64 machine, an Apple M3 Max with 14 cores, Apple Clang 21.0.0, the preset `clang-release`, on 2026-12-08. The
program printed these numbers, set here as a table:

| way | execution | least ms | middle ms | blocks | bytes |
|---|---|---:|---:|---:|---:|
| loop over items | serial | 2.414 | 2.523 | 1 | 32000000 |
| loop over items | pool of 1 thread | 4.942 | 5.047 | 1 | 32000000 |
| loop over items | pool of 14 threads | 229.758 | 233.009 | 1 | 32000000 |
| loop over parts | serial | 2.144 | 2.161 | 1 | 32000000 |
| loop over parts | pool of 1 thread | 1.996 | 2.003 | 1 | 32000000 |
| loop over parts | pool of 14 threads | 0.932 | 0.968 | 1 | 32000000 |
| reduction by parts | serial | 2.032 | 2.056 | 2 | 32015632 |
| reduction by parts | pool of 1 thread | 1.944 | 1.948 | 2 | 32015632 |
| reduction by parts | pool of 14 threads | 0.391 | 0.395 | 2 | 32015632 |
| join | serial | 0.724 | 0.727 | 1 | 32000000 |
| join | pool of 1 thread | 0.778 | 0.786 | 1 | 32000000 |
| join | pool of 14 threads | 1.345 | 1.373 | 1 | 32000000 |
| workers in rounds | serial | 206.103 | 206.262 | 5 | 1280 |
| workers in rounds | pool of 1 thread | 208.074 | 209.490 | 5 | 1280 |
| workers in rounds | pool of 14 threads | 37.483 | 37.711 | 5 | 1280 |
| workers first come | serial | 206.877 | 207.253 | 4 | 1152 |
| workers first come | pool of 1 thread | 211.162 | 213.948 | 4 | 1152 |
| workers first come | pool of 14 threads | 19.996 | 20.360 | 5 | 1536 |

The one block of 32000000 bytes of each loop and of the join is the column the program makes. The loops themselves
allocate nothing. The second block of the reduction, 15632 bytes, is its slots: 977 parts of 16 bytes each, a
`std::optional<std::uint64_t>` per part, taken once per call. One block of 256 bytes of each run of workers is the
program's own, the 16 workers' states it makes before the run. The rest is the run's room, taken before its first
turn and kept to its end: four blocks in rounds, three first come, first served on one thread, and four on more.
[The reference](../reference/api.md) states what each operation allocates and which lock it takes.

## What they say

- **Small work per item goes by parts.** The loop over items on 14 threads is about ninety times slower than on one,
  and how much slower varies widely from one run of the program to the next: each piece takes the next index from one
  atomic counter, and that counter's line of the cache moves from core to core on every piece. The same work by parts
  of 4096 items touches the counter once per part, and on 14 threads takes less than half of what the serial loop
  takes. The loop over items is for work that is large per item.
- **A reduction by parts costs what the loop over parts costs.** It writes no column, only one slot per part, and
  folds 977 values on the caller at the end: on 14 threads it is five times faster than on one.
- **The pool's own code costs nothing that shows, by parts.** On a pool of one thread the loop over parts, the
  reduction, the join and both runs of workers take what the serial execution takes. The loop over items on a pool of
  one thread pays a call through a pointer per item, about twice the serial loop.
- **A join whose sides are this cheap is not worth a pool.** Summing 4000000 numbers takes under a millisecond on one
  core, and the joins on 14 threads, each of which takes the pool's lock, take longer than that.
- **Workers scale with their steps.** With 20000 scrambles a step, 16 workers run 5.5 times faster in rounds on 14
  threads than on one, and 10 times faster first come, first served. Rounds wait for the slowest step of each round;
  first come, first served does not.
