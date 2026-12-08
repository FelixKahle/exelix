# The API at a glance

Every name the library lends, grouped by the header that declares it, with one line each. A program includes one
header, `exelix/exelix.h`, which includes all of these; every name is in the namespace `exelix`. The full contract of
each, with its parameters, its preconditions and its costs, is in the headers and in the reference Doxygen builds from
them, [below](#the-full-reference).

## `exelix/pool/thread_count.h`

**`ThreadCount`**: how many threads work runs on, the calling thread included; never zero. Trivially copyable.

| member | what |
|---|---|
| `ThreadCount::of(n)` | exactly `n` threads. `@pre n >= 1` |
| `ThreadCount::one()` | the calling thread alone |
| `ThreadCount::hardware()` | what the standard library says the hardware runs at a time, or 1 where it cannot tell; asks the system each call |
| `count.count()` | the number, at least 1 |
| `==` | the same number |
| printing | `8 threads`, `1 thread` |

## `exelix/pool/thread_pool.h`

**`ThreadPool`**: a fixed number of threads the program owns. Neither copyable nor movable.

| member | what |
|---|---|
| `ThreadPool(count)` | starts `count - 1` threads; the caller of each loop is the last. A thread the system refuses to start ends the program |
| `~ThreadPool()` | wakes the threads and joins each. `@pre` no loop of the pool is under way |
| `pool.thread_count()` | the count it was made with |
| `pool.run_pieces(count, piece)` | the pool's one operation: `piece(index)` for every index below `count`, the caller taking part; [what it costs](#what-a-loop-costs). `@pre count` is at most the largest `std::size_t` less the pool's thread count |

### What a loop costs

A loop allocates nothing. A loop of fewer than two pieces, and every loop of a pool of one thread, runs on the caller
without a lock. Any other takes the pool's lock twice on the calling thread, and twice on each of the pool's threads
that comes to help. Each piece is taken by one read and one addition of an atomic counter, and each thread that takes
part reads the counter once more, and adds to it at most once more, to find that no piece is left. Opening the loop
wakes as many of the pool's waiting threads as the loop has pieces beyond the first, and every one where that is as
many as the threads the pool started or more; a thread that wakes and finds no loop that wants it takes the lock once
and sleeps again. The work is called through a pointer, once per piece. The loops of an `Execution` on a pool are
this loop, so this is what each of their pieces costs.

## `exelix/parallel/column.h`

What a loop is handed. Concepts and aliases only.

| name | what |
|---|---|
| `Column<Items>` | a contiguous, sized, borrowed range: `std::vector&`, `std::array&`, `std::span` |
| `ColumnElement<Items>` | the element a loop hands its work: `double` of `std::vector<double>&`, `const double` of `const std::vector<double>&` |
| `ColumnSpan<Items>` | `std::span<ColumnElement<Items>>`, the view a loop takes of a column |
| `ItemWork<Work, Items...>` | work callable through `const Work&` as `work(index, item...)` |
| `PartWork<Work, Items...>` | work callable through `const Work&` as `work(part, span...)` |
| `PartReduction<Work, Fold, Value, Items...>` | a `PartWork` that returns what converts to `Value`, and a fold called as `fold(Value, Value)` that returns what converts to `Value` |
| `ColumnsThenItemWork<Arguments...>` | one or more columns, then an `ItemWork`: the arguments of `for_each` |
| `ColumnsThenPartWork<Arguments...>` | one or more columns, then a `PartWork`: the arguments of `for_each_part` after the part size |
| `ColumnsThenPartReduction<Arguments...>` | one or more columns, an initial value, a part work and a fold: the arguments of `reduce_parts` after the part size |
| `ReducedValue<Arguments...>` | the value of a reduction: the type of its initial value, without reference and `const` |
| `ConvertsWithoutNarrowing<From, To>` | `From` converts to `To` implicitly and without narrowing, as a braced initialisation would: what a reduction asks of the values of its part work and its fold |
| `LastOf<Arguments...>`, `ColumnsThenWork`, `ColumnsThenReduction` | the type traits the concepts above are written with: implementation, left out of the generated reference |

## `exelix/parallel/partition.h`

**`Partition`**: the split of the indices below a count into consecutive parts of a fixed size, the last of which may
be shorter. Depends on the two sizes alone. Trivially copyable.

| member | what |
|---|---|
| `Partition(index_count, part_size)` | the split. `@pre part_size != 0` |
| `partition.index_count()`, `part_size()` | the two sizes it was made with |
| `partition.is_empty()` | whether it holds no index |
| `partition.part_count()` | the count divided by the part size, rounded up |
| `partition.indices(part)` | the indices of one part, a `Partition::Indices`, an `iota_view`; none past the last part |
| `partition.parts()` | every part as its indices, a random-access view that holds a copy of the partition |
| `partition.slice(column, part)` | the items of one part of a column, a `std::span`. `@pre` the column holds `index_count()` items |
| `==` | the same two sizes |
| printing | `10 indices in parts of 3` |

## `exelix/parallel/execution.h`

**`Execution`**: where work runs, on the calling thread or on a pool and the calling thread. Trivially copyable,
handed on by value. An execution on a pool points at the pool, which outlives it.

| member | what |
|---|---|
| `Execution::serial()` | the calling thread alone: a plain loop, no lock, no atomic, no call through a pointer |
| `Execution::on(pool)` | the pool's threads and the calling thread |
| `execution.is_serial()` | whether it is `serial()`; an execution on a pool of one thread is not |
| `execution.thread_count()` | one for the serial execution, the pool's count otherwise |
| `execution.for_each_index(count, work)` | `work(index)` for every index below `count`; on a pool, each piece costs [what a piece of a loop costs](#what-a-loop-costs). `@pre` on a pool, `count` is at most the largest `std::size_t` less the pool's thread count |
| `execution.for_each(columns..., work)` | `work(index, item...)`, one item of each column. `@pre` every column holds as many items as the first |
| `execution.for_each_part(part_size, columns..., work)` | `work(part, span...)`, one span of each column. `@pre part_size != 0`; `@pre` equal sizes |
| `execution.reduce_parts(part_size, columns..., initial, part_work, fold)` | `part_work(part, span...)` per part, then the left fold of the parts' values from `initial` in their order, on the caller; returns the value; [what it takes](#what-a-reduction-takes). `@pre part_size != 0`; `@pre` equal sizes |
| `execution.join(sides...)` | two or more sides that return nothing, called possibly at once |
| `execution.join(sides...)` | two or more sides that each return a value: a `std::tuple` of the values in the order of the sides |
| `execution.join(sides...)`, mixed | deleted: sides that return nothing are not joined with sides that return a value |
| `==` | both serial, or both on one pool |
| printing | `serial`, `pool of 8 threads` |

### What a reduction takes

Where the columns have a part, `reduce_parts` takes one block of one slot per part before its loop, each slot a
`std::optional` of the value; where they have none, it takes nothing, calls neither the work nor the fold, and returns
the initial value. It takes nothing in the loop. The value is of the type of `initial`, without reference and `const`.
It is made from `initial` once, a copy where `initial` is handed as an lvalue and a move where it is an rvalue, and
after that it is only moved: it needs no default. The values the part work and the fold return convert to it without
narrowing, or the call does not compile.

## `exelix/base/cache_padded.h`

**`CachePadded<Value>`**: one value on lines of the cache of its own, for values that different threads write side by
side. Copyable, movable and trivially copyable exactly as `Value` is.

| member | what |
|---|---|
| `CachePadded<Value>()` | the value-initialised value |
| `CachePadded<Value>(arguments...)` | the value made as `Value(arguments...)` makes it; `explicit` |
| `CachePadded(value)` | deduces `CachePadded<Value>` from one value; a `CachePadded` handed alone is copied, not padded again |
| `*padded`, `padded->member` | the value, lent for as long as the wrapper lives |
| `CachePadded<Value>::kAlignment` | its alignment in bytes: the larger of [the distance](#the-distance-of-a-padded-value) and `alignof(Value)` |
| size | `sizeof(Value)` rounded up to a multiple of `kAlignment` |
| `Paddable<Value>` | the concept of what it holds: an object type that can be destroyed |
| `CopiesOrMoves<Padded, Arguments...>` | the concept that keeps a copy or a move from being padded again: implementation, left out of the generated reference |

### The distance of a padded value

The distance is chosen by the architecture the build targets, and by nothing else: not by the compiler, its version
or its flags, so that every build for one architecture lays a padded value out alike. Reading the value through the
wrapper costs nothing; the padding costs room alone.

| architecture | distance |
|---|---|
| x86-64, 64-bit Arm, 64-bit POWER | 128 bytes |
| s390x | 256 bytes |
| 32-bit Arm, MIPS, Hexagon | 32 bytes |
| m68k | 16 bytes |
| every other | 64 bytes |

So a `CachePadded<std::uint64_t>` takes 128 bytes on x86-64 and on 64-bit Arm, and a value of 200 bytes padded there
takes 256. [The design](../explanation/design.md#cachepadded-and-the-distance-between-values) says why the distance is a
table and not the standard's `std::hardware_destructive_interference_size`.

## `exelix/turns/worker_id.h`

**`WorkerId`**: which worker of a run, the place of its state among the states. Explicit both ways. Trivially
copyable.

| member | what |
|---|---|
| `WorkerId{i}` | the id of the worker at place `i` |
| `worker.value()` | the place |
| `==`, `<=>` | as their values; the order is the order of a deterministic round |
| printing, hashing | `worker 3`; `absl::Hash` and `std::hash` |

## `exelix/turns/status.h`

| name | what |
|---|---|
| `Status` | what an exchange answers: `kBusy`, another turn; `kRouse`, another turn and one to every resting worker; `kIdle`, rest until a rouse; `kStop`, end the run. Prints as `busy`, `rouse`, `idle`, `stop` |
| `End` | how a run ended: `kStopped`, `kExhausted` (every worker rests), `kBoundPassed`. Prints as `stopped`, `exhausted`, `bound passed` |
| `WorkerExchange<Exchange, State, Shared>` | callable through `const Exchange&` as `exchange(state, worker, shared)`, returning a `Status` |

## `exelix/turns/schedule.h`

| name | what |
|---|---|
| `Schedule` | `kDeterministic`: rounds, the exchanges of a round in the order of the ids, the same on every execution. `kOpportunistic`: first come, first served. Prints as `deterministic`, `opportunistic` |

## `exelix/turns/busy_turn_bound.h`

**`BusyTurnBound`**: the number of busy and rouse answers a run allows. Explicit both ways; zero included.

| member | what |
|---|---|
| `BusyTurnBound::of(n)` | the bound of `n` answers |
| `bound.count()` | the number |
| `==`, `<=>` | as their counts |
| printing, hashing | `20 busy turns`, `1 busy turn`; `absl::Hash` and `std::hash` |

## `exelix/turns/opening.h`

| name | what |
|---|---|
| `Opening` | what every worker does first: `kStep`, a step and its exchange; `kExchange`, an exchange with no step before it, all in the order of the ids before the first step. Prints as `step`, `exchange` |

## `exelix/turns/turn.h`

**`Turn`**: a turn of a worker, as its step sees it. Copyable; a run makes the turns of its steps, and a step reads
its turn.

| member | what |
|---|---|
| `Turn::outside_run(worker, execution)` | a turn of `worker` outside any run, whose step runs work of its own on `execution`, and which is never halted: to call or test a step on its own |
| `turn.worker()` | the worker whose turn it is |
| `turn.execution()` | the execution of the run, for work of the step's own |
| `turn.is_halted()` | whether the run is halted and the step should end early; one relaxed load, and may come late |
| `WorkerStep<Step, State>` | callable through `const Step&` as `step(state, turn)`, returning nothing |

## `exelix/turns/workers.h`

**`Workers`**: an execution and a schedule. Trivially copyable.

| member | what |
|---|---|
| `Workers(execution, schedule)` | the workers whose steps run on `execution` and whose exchanges `schedule` orders |
| `workers.execution()`, `workers.schedule()` | what it was made with |
| `workers.run(states, shared, busy_turn_bound, opening, step, exchange)` | one worker per state, until every worker rests, one stops the run, or the bound is passed; returns the `End`. Allocates a few blocks of one seat per worker before the first turn, nothing after |
| `==` | the same execution and schedule |

## The full reference

The headers' own comments are the contract: one sentence of what each item guarantees, its parameters, what it
returns, its preconditions, and what it costs where a caller cares. Doxygen builds them into pages. From the root of the
repository, with Doxygen on the path:

```sh
doxygen docs/Doxyfile
```

writes the pages to `build/docs/html`; open `index.html`. The preset `lint` builds the reference as a test, where any
warning fails, so a public item without its contract does not get in. The workflow `.github/workflows/docs.yml`, run by
hand from the default branch, builds the same pages and publishes them on the repository's GitHub Pages.

The reference holds what `exelix/exelix.h` lends, and nothing else. The other headers, the rest of `exelix/base`,
`exelix/container` and the drivers under `exelix/turns`, are the implementation. They are installed, since a
template's body must reach the compiler, and their names stand in the namespace `exelix`, but they are no interface:
a header is interface exactly where `exelix/exelix.h` includes it, and `docs/Doxyfile` leaves the others out, with the
few names of the implementation that stand in a lent header.
