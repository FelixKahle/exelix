# Troubleshooting

What the compiler refuses and why, what a failed check says, and what to do where a loop is slow or a run of workers
does not end as it should. The messages below are Clang's; GCC says the same in its own words, as
`no matching function for call to 'exelix::Execution::for_each(...)'` and `use of deleted function`.

## The compiler refuses a call

The library refuses at compile time what would be a race, a dangling read or a dropped answer at run time. A refused
call names the operation, and the notes under it end at the condition that failed.

### Work that changes itself

```text
error: no matching member function for call to 'for_each'
note: because 'ColumnsThenItemWork<std::vector<unsigned long long> &, (lambda at main.cc:22:32)>' evaluated to false
```

with a lambda that is `mutable`, or a callable whose call operator is not `const`. Several threads call the work of a
loop at once, so it is called through a reference to `const` and may not change itself. Keep what a piece writes in
what it is handed, its item or its part, or in a place of its own captured by reference; a count or a sum over the
pieces is a [reduction](reductions.md). A side of a join is called once, by one thread, and may keep state of its own.

### A temporary column

```text
error: no matching member function for call to 'for_each'
note: because 'ColumnsThenItemWork<std::vector<unsigned long long>, (lambda at main.cc:24:56)>' evaluated to false
```

The first type has no `&`: the column is a temporary `std::vector`, whose items would be gone when the loop returns,
and a column is borrowed. Name the vector, and hand the name:

```cpp
std::vector<std::uint64_t> squares(count);
execution.for_each(squares, [](const std::size_t index, std::uint64_t& square)
{
    square = (index + 1) * (index + 1);
});
```

A `std::span` handed as a temporary is a column: it borrows what it points at.

### Work whose parameters do not match

The same `evaluated to false` follows work that does not take what the loop hands it: `work(index, item...)` for
`for_each`, one item of each column in the order the columns are written, and `work(part, items...)` for
`for_each_part`, one `std::span` of each column. A column of `const` elements is handed as `const` items or spans of
`const`; one that is not may be taken either way.

### A step that returns a value

```text
error: no matching member function for call to 'run'
note: because 'WorkerStep<(lambda at main.cc:27:9), State>' evaluated to false
note: because 'std::is_void_v<std::invoke_result_t<const (lambda at main.cc:27:9) &, State &, const Turn &>>' evaluated to false
```

A step returns nothing; what a worker does next is its exchange's answer. A step that returned a `Status` would see it
dropped, so it is refused. Leave in the worker's state what the exchange needs to decide, as
[`examples/race.cc`](../../examples/race.cc) leaves what a searcher found, and answer in the exchange:

```cpp
exelix::Status report(const Searcher& searcher, const exelix::WorkerId worker, Result& result)
{
    if (!searcher.found.has_value())
    {
        return exelix::Status::kBusy;
    }
```

An exchange that answers anything but a `Status` is refused the same way, by `WorkerExchange`.

### A join that mixes sides

```text
error: call to deleted member function 'join'
note: candidate function [with Sides = <(lambda at main.cc:29:20), (lambda at main.cc:29:27)>] has been explicitly deleted
```

Some sides return nothing and some return a value. Make every side return a value, or join the sides that return
nothing inside a side of their own. A side that returns a reference is refused too: return a value or a pointer.

### A bare number for the bound or the opening

```text
error: no matching member function for call to 'run'
note: candidate function template not viable: no known conversion from 'int' to 'const BusyTurnBound' for 3rd argument
```

```text
note: candidate function template not viable: no known conversion from 'int' to 'const Opening' for 4th argument
```

The bound on busy turns is a `BusyTurnBound` and what every worker does first is an `Opening`, so that neither can be
swapped with a count of workers or a flag. Write them out:

```cpp
const exelix::End end =
    workers.run(searchers, result, busy_turn_bound, exelix::Opening::kStep, try_candidates, report);
```

with `busy_turn_bound` made as `exelix::BusyTurnBound::of(1000)`.

### A part work whose value does not convert

```text
error: no matching member function for call to 'reduce_parts'
note: because 'ColumnsThenPartReduction<std::vector<unsigned long long> &, unsigned long long, (lambda at main.cc:36:9), std::plus<void>>' evaluated to false
```

The value of a reduction is of the type of its initial value, and the work of a part returns what converts to it, as
the fold does. A work that returns nothing, or a `std::string` where the value is a number, is refused. Mind the type
of the initial value: `0` makes a reduction of `int`, so write `std::uint64_t{0}` or `0.0`, as the sums of
[`examples/first_loop.cc`](../../examples/first_loop.cc) and
[`examples/every_execution.cc`](../../examples/every_execution.cc) do.

### A value that would be narrowed

```text
error: no matching member function for call to 'reduce_parts'
note: because 'ColumnsThenPartReduction<const std::vector<unsigned char> &, unsigned char, (lambda at main.cc:13:35), std::plus<void>>' evaluated to false
note: because 'ColumnsThenReduction<std::make_index_sequence<sizeof...(Arguments) - 3>, const std::vector<unsigned char, std::allocator<unsigned char>> &, unsigned char, (lambda at main.cc:13:35), std::plus<void>>::kIsPartReduction' evaluated to false
```

with an initial value `std::uint8_t{0}` and the fold `std::plus<>`. The work of a part and the fold return what
converts to the value without narrowing, and `std::plus<>` adds two `std::uint8_t` into an `int`, which would be cut
back to a byte unseen. The same note follows a work that returns a `double` for a value of `int`. Reduce into a type
that holds the result, `std::uint64_t{0}` with a work that sums into `std::uint64_t`, or write a fold that says where
it cuts: `[](const std::uint8_t reduced, const std::uint8_t value) { return static_cast<std::uint8_t>(reduced +
value); }`.

## A failed check

A build with assertions checks every precondition of the library and ends the program where one is broken. Abseil
writes the check that failed and the message, which names the call and the values:

```text
F0000 00:00:1796686204.945580 9597451 execution.h:420] Check failed: are_all_equal(sizes) called `Execution::for_each` with columns of 4, 3 items; every column holds as many as the first
```

followed by a stack trace, whose first frames of your own code are the call that broke it. Each message begins
``called `Type::function` `` with the call you made. [Preconditions](../reference/preconditions.md) lists every one.
A message that says what *should* hold, with no ``called``, is a check of the library's own invariant: that is a bug
of the library, and worth [an issue](https://github.com/FelixKahle/exelix/issues).

A release build checks nothing and pays for nothing: what a check would have caught there is undefined.

## My loop is slower on a pool

Each piece of a loop on a pool takes the next index from one atomic counter that every thread of the loop adds to,
whose line of the cache moves from core to core on every piece: [what a loop costs](../reference/api.md#what-a-loop-costs).
Where the work per item is a few instructions, that move is most of the loop, and a loop over items on fourteen
threads can be many times slower than on one. Go by parts: `for_each_part` or `reduce_parts` with parts of thousands
of cheap items take one piece per part. [What the operations cost](../explanation/performance.md)
measures the difference. A loop whose whole work is a few milliseconds may gain nothing on a pool at all: waking the
threads costs too.

Where parts that run on different threads write places side by side, many times each, pad the places:
[Keeping threads off each other's lines](cache-lines.md).

## A loop never ends

A piece that waits for another piece of the same loop, for a flag it sets or a lock it holds, may wait for a piece
that runs only after it on the same thread: [a piece does not wait for another
piece](loops.md#a-piece-does-not-wait-for-another-piece). A loop has no cancel either; a loop that should end early
reads a flag of its own: [ending a loop early](loops.md#ending-a-loop-early).

## A run of workers ends otherwise than it should

- **It ends as `bound passed`.** The workers answered busy or rouse more often than the bound allows. A worker that
  has nothing to do answers idle, and rests; a run whose workers all rest ends as `exhausted`. Work the bound out
  from the structure, with room to spare: [the bound](workers.md#the-bound).
- **It ends as `exhausted` before any work is done.** Under `Opening::kExchange` every worker exchanges before any
  step, and a worker that finds nothing in the shared state then rests. Put the work into the shared state before the
  run, or open with `Opening::kStep`.
- **A step under the opportunistic schedule runs after the run was stopped.** A step may begin in the moment the run
  halts, on a thread that has not seen the halt yet: each worker takes one such step at most, its exchange is made,
  and its answer changes nothing. A step that polls `turn.is_halted()` ends early.
- **Its result differs from run to run.** The opportunistic schedule on more than one thread orders the exchanges by
  timing. [The same result on every execution](determinism.md) says what keeps a result fixed.

## Other surprises

- **A forked child hangs.** A child made by `fork` neither uses nor destroys a pool the parent made, and calls `exec`
  or `_exit`: its copy of the pool's lock may be held for good by a thread it does not have, and it has none of the
  pool's threads for a loop to wait for or for the destructor to join.
  [Threads and pools](pools.md#forking-a-process-that-holds-a-pool) says more.
- **ThreadSanitizer reports a race inside Abseil or the standard library.** The whole program, its dependencies
  included, is built with `-fsanitize=thread`, or the sanitizer misses orders that code it did not see sets up:
  [Testing](testing.md#under-threadsanitizer).
- **A class with a `CachePadded` member grows by more than its value.** That is the padding: a `CachePadded` value
  takes a distance chosen by the target architecture, 128 bytes on x86-64 and on 64-bit Arm, whatever it holds below
  that; [the table](../reference/api.md#the-distance-of-a-padded-value) has the others.
