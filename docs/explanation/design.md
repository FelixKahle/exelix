# Design

This page says how exelix is built and why. It describes what there is; the proofs that the waits end and that the
bounds hold sit in the comments beside the code they are about.

## The pool is the program's

A library that makes a pool of its own, or keeps a global one, decides for the program how many threads run and when
they start. Two such libraries in one program start two pools that fight for the same cores. So exelix makes no pool,
keeps none, and never picks a number of threads. The program makes a `ThreadPool` where it owns the threads, and hands
whatever has work an `Execution`. The work does not know how many threads it has, or whether it has more than one.

## The serial execution is a choice of its own

A pool of one thread would run work on the caller too, but through a lock, an atomic counter and a call through a
pointer. The serial execution has none of these. `Execution` holds a `std::variant` of two places, the calling thread
and the threads of a pool, and the calling thread's loop is a plain `for` over the indices with the work called
directly. The compiler sees through it, so code written against an execution costs nothing on the serial one beyond
the plain loop it replaces.

## One loop, written once

The pool has one operation, `run_pieces(count, piece)`. Every operation of an execution is that loop with a body of its
own: the loop over the items of columns hands each index the item of each column; the loop over parts hands each part
a span of each column; a join is a loop over its sides, each side reached through a reference of one type; a join of
values is a join of sides that each fill a slot of their own. The opportunistic driver of a run of workers is a loop
too, one piece per thread that serves the run. So what the pool promises about one loop, it promises about all of
them.

The operations that take any number of things take a parameter pack and expand it, never one overload per count. A
loop over columns takes the columns and the work in one pack, splits it by an index sequence into the columns and the
work, and takes a tuple of spans of the columns. A join of values keeps a tuple of optional slots and moves the values
out into the tuple it returns.

## The caller takes part

The thread that opens a loop takes its pieces itself, from the first, and the pool's threads that are free take the
others. Two things follow. A loop never waits for a thread to come: its caller can finish it alone. And a loop inside a
piece of another never waits for the pool, so work nests to any depth without a deadlock. The pool keeps the open loops
in a line, and a free thread goes to the oldest loop that still wants a thread. A thread waits only for threads that
are at work, each the helper of a loop it opened, so no cycle of waits can form.

Each piece is taken by a read and an addition of one atomic counter, with no lock: the counter orders no other
memory, since a piece reads what its caller wrote before the loop was opened and the caller reads what the pieces
wrote after their threads left the loop, both under the pool's lock. Every other piece of shared state of the pool is
guarded by that one lock, a `Mutex`: the standard's mutex, wrapped so that Clang's analysis of locks knows what it
guards. It is taken only by a `MutexLock`, which holds it for a scope and is where a thread waits, and let go for the
caller's code only by a `MutexRelease`, which takes it back at the end of its scope; a function that takes the lock
itself says so, and Clang refuses a call of it with the lock held. A thread waits on a standard condition variable
with its condition, which it reads under the lock before every sleep and after every wakeup. Every write that can make
a condition true is made under the lock and followed, still under it, by the notify of that condition's variable, so
no wakeup is lost: the waiting thread reads the condition after the write, or read it before and is asleep when the
notify comes. The free threads wait for a loop on one variable of the pool; an opened loop wakes as many of them as it
has pieces beyond the first, or all of them where that is as many as the pool started or more, since a thread woken
for nothing only takes the lock and sleeps again. The caller of a loop waits for its helpers on a variable of the
loop's own, which the last helper to leave notifies while it still holds the lock, so the variable, which ends with
the loop, is never touched after the caller may have returned. No lock is held while the work runs.

## Determinism comes from the structure

A result is the same on every execution where nothing in it depends on which thread ran which piece. The library makes
that easy to arrange and never breaks it itself:

- The parts of a column depend on its size and the part size alone, never on the number of threads. A result reduced
  from the parts in the order of their numbers is the same on every execution.
- The values of a join come back in the order of the sides, wherever the sides ran.
- The deterministic schedule makes the exchanges of a round in the order of the workers' ids, after every step of the
  round has ended.

The library reads no clock and no randomness, and walks no hash table. The opportunistic schedule is the one place
where an order depends on which thread is first, and its doc says so.

## A reduction is a loop and a fold

`reduce_parts` is the loop over parts with a body of its own. Before the loop it takes one slot per part, an empty
`std::optional` of the value; each part's piece puts its value into its own slot; after the loop the calling thread
folds the slots in their order, from the initial value. Three choices follow from what a reduction must promise:

- **The fold runs on the caller, after the loop.** Folding as the parts finish would fold them in the order of the
  threads' timing, and a sum of floating-point numbers would differ from run to run. Folding in the order of the parts
  makes the same calls on every execution. It also lets the fold keep state, since one thread calls it.
- **A slot is an optional.** The value is made by the work of its part and moved into the slot, so it needs no default
  and no identity, and `initial` is handed to no part: it is where the fold starts, nothing more.
- **The slots are one block, taken per call that has a part.** That is the one allocation of the reduction, made
  before any piece runs. A caller who reduces often keeps places of its own and writes the loop over parts by hand.

## A run opens with a step or with an exchange

What a worker does first belongs to the algorithm. A worker whose work comes from the shared state has nothing to step
on until it has exchanged, and a worker that brings its work with it has nothing to report until it has stepped. An
`Opening` says which, beside the step and the exchange, with no default: a default would be right for half the
algorithms and silently wrong for the rest. An opening exchange is an exchange like any other: the table decides what
its answer means, and a busy answer counts against the bound. So the bound on the turns of a run follows from the
opening: at most one turn per worker for each busy or rouse answer the bound allows, and one more per worker where the
run opens with a step.

## CachePadded and the distance between values

The flag that the steps of a run poll for the halt is read by every step and must not share its line with what the
run writes; the states of workers and the places of parts are written by different threads side by side. Each wants a
value alone on its lines of the cache, and `CachePadded` is that value: aligned to a distance, and padded to a multiple
of it.

The distance is a table in `exelix/base/attributes.h`, chosen by the target's architecture alone: 128 bytes on x86-64,
where the processor fetches lines of 64 bytes in pairs, and on 64-bit Arm, whose large cores have lines of 128 bytes;
other values for the architectures whose lines differ. The standard offers
`std::hardware_destructive_interference_size` for this, and exelix does not use it. Its value is the compiler's
choice, and compilers choose differently for one target: for arm64, Apple Clang 21 and GCC 16 give 256 where Clang 23
gives 128. A type laid out with it would differ between two builds of one program for one machine, which
is exactly what a header-only library cannot have, since every file that includes it lays its types out anew. GCC
also warns on any use of it in a header, for that reason. A table by architecture gives every build for one
architecture one layout, whichever compiler and flags made it.

## A run of workers: seats and a table

A worker's **seat** is its id and the address of its state. A run makes one seat per worker and never a second, and a
seat can be moved but not copied, so whoever holds a seat is the only one who can reach that worker's state. A seat is
always in exactly one place: with a step under way, in a line for its next step or its exchange, or resting in the
table.

The **table** makes the exchanges, one at a time, and decides what an answer means: which seats take a turn after it,
when the run is closed, and how it ended. Both drivers make their exchanges through the table, so the meaning of
busy, rouse, idle and stop is written once.

- The deterministic driver runs a round as one loop of the execution over the steps of the seats that have a turn,
  then makes the exchanges in the order of the ids, and sorts the seats the exchanges gave a turn into the next round.
- The opportunistic driver serves a **desk** from as many threads as there are workers, at most. A thread takes a ready
  seat, takes its step with no lock held, and hands the seat back as due. If no thread holds the table, it takes the
  table and makes the exchanges that are due, each with no lock held. A thread that finds the table held leaves its seat
  and takes the next ready one. No thread waits for the table.

Every run carries a bound on busy turns, so a run whose workers never rest ends as `End::kBoundPassed` instead of
looping forever. The most turns a run can take follow from the bound: each busy or rouse answer gives at most one turn
to each worker, and under `Opening::kStep` every worker takes a first turn besides. Each driver's loop carries that
number as its bound, checked in a build with assertions. A run takes its room before its first turn, three or four
blocks of one seat per worker, and allocates nothing after.

## Types that refuse the wrong call

Where the wrong call can be made not to compile, it does not compile:

- The work of a loop is called through a reference to `const`, and the concepts say so. A callable that changes itself
  is refused, since several threads call it.
- A column is borrowed. A temporary `std::vector` is refused, since its items would be gone when the loop returns.
- A step returns nothing. One that returns a value, likely an answer meant for the exchange, is refused rather than
  dropped.
- A join of sides that return nothing with sides that return a value is a deleted overload, whose doc says what to do.
- A thread count is a type that is never zero; a worker's id and a bound on busy turns are types, explicit both ways,
  so neither is swapped with a count; a schedule, an opening, an answer and an end are each an enum.
- A reduction's work returns what converts to the value of its initial value without narrowing, and its fold the
  same: a `double` is not cut to an `int`, nor the `int` that `std::plus<>` makes of two bytes back to a byte, unseen.

What cannot be refused by a type is a precondition, checked with `DCHECK` in a build with assertions and free in a
release build: [Preconditions](../reference/preconditions.md) lists them.

## No exceptions, no allocation in a loop

The library is built with `-fno-exceptions` and throws nothing. A refusal would be a `std::expected`, and how a run of
workers ended is an outcome, an `End`, never an error. A failed allocation and a thread the system refuses to start end
the program. A loop allocates nothing, and a turn of a worker allocates nothing: what a run needs is taken before its
first turn.
