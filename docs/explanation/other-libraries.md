# Words from other libraries

A reader who has split work across threads before brings words for it. Most of them have a place in exelix under
another name, and a few have none, on purpose. This page maps the words onto the library's own, and says why the
missing ones are missing. [The glossary](../reference/glossary.md) has the library's words in full.

## The words that map

| a word you may know | in exelix |
|---|---|
| a thread pool, an executor, a scheduler | a `ThreadPool` the program makes, handed on as an `Execution` |
| a serial or sequential policy | `Execution::serial()`, a plain loop on the calling thread |
| a parallel policy | `Execution::on(pool)` |
| an iteration of a `parallel_for` | a piece of a loop: one call of its work |
| `parallel_for` over a range of indices | `for_each_index(count, work)` |
| `parallel_for` over a container, a `for_each` with a policy | `for_each(column, work)` |
| a `parallel_for` that zips several containers | `for_each(columns..., work)` |
| a chunked or blocked `parallel_for`, a grain size | `for_each_part(part_size, columns..., work)`, the part size |
| a range split into blocks | a `Partition` |
| `parallel_reduce` with a fixed grain and an ordered combine | `reduce_parts(part_size, columns..., initial, part_work, fold)` |
| an identity, a neutral element | the initial value, which need not be one |
| a combine, a join of partial results | the fold, called in the order of the parts on the calling thread |
| `invoke` of two tasks, `when_all`, a fork and a join | `join(sides...)`, which returns the sides' values as a tuple |
| a task group, a nursery | a join of its sides, or a loop over indices for a count only known at run time |
| work stealing | none by that name: the caller of a loop takes its pieces from the first, and free threads take the rest from the loop's one counter, the oldest open loop first |
| false sharing, padding to a cache line | `CachePadded` |
| an actor, an agent, a fiber that yields | a worker: a step on its own state, then an exchange with the shared state |
| a message, a mailbox | the shared state, read and written in exchanges alone, one at a time |
| a barrier at the end of each step | a round of `Schedule::kDeterministic` |
| a cancellation token | the halt a step polls through `turn.is_halted()`, set by a stop or by the bound |
| quiescence, termination detection | `End::kExhausted`: every worker rests, and none is left to rouse them |
| a step limit, a watchdog | the `BusyTurnBound` every run carries |

## The words that do not

**There is no `submit`, no `async` and no `future`.** A loop, a reduction and a join return when every piece of them
has returned, and the caller takes part in the pieces while it waits. A future would let work outlive the call that
made it, and then the work would need somewhere to run that the program had not chosen, a pool that the library
keeps or a thread it starts. exelix has neither: the pool is the program's. What would be a future is a side of a join
that returns a value, and what would be a set of tasks submitted one by one is a loop over their indices.

**There is no task graph.** A library of tasks keeps a graph of what waits for what and runs a task when the tasks
before it are done. exelix keeps none: work that depends on other work is written in the order it depends, as loops
and joins one after another or one inside another, or as a run of workers whose exchanges hand each other work.

**There is no work stealing.** No thread keeps a queue of its own that others steal from. A loop's pieces are handed
out from the loop's one counter, to its caller and to the free threads of the pool, and a free thread goes to the
oldest open loop that wants one.

**There is no asynchronous I/O.** There is no event loop and no wait on a socket or a file. A piece that blocks on a
read holds its thread for as long as the read takes, and a pool's threads are best given work that computes.

**There is no global pool and no default.** A library that keeps its own pool decides for the program how many threads
run, and two such libraries in one program start two pools that fight for the same cores. Whatever has work is handed
an `Execution` instead, and runs where its caller says.

**There is no grain size chosen for you,** no automatic partitioner. The library never works out a part size from the
number of threads or from timing: a part size that came from the machine would make a reduction's result depend on the
machine. The caller writes the part size, and the same part size gives the same parts everywhere.

**There is no lock to take around shared data in a worker.** The exchange is the one place a worker touches the shared
state, and exchanges are made one at a time; a step touches its own state alone. The structure is the lock.

**There is no priority and no affinity.** Every thread of a pool serves the oldest open loop that wants a thread, and
the operating system places the threads.
