# Glossary

The words the pages and the reference use, each in the sense the library gives it.

| word | meaning |
|---|---|
| **execution** | where work runs: on the calling thread alone, the serial execution, or on a pool and the calling thread. An `Execution`. |
| **pool** | a fixed number of threads the program owns, a `ThreadPool`. A pool of `n` starts `n - 1` threads; the caller of a loop is the last. |
| **thread count** | how many threads work runs on, the calling thread included; never zero. A `ThreadCount`. |
| **loop** | one call of an operation of an execution: it calls its work once per piece and returns when every piece has returned. |
| **piece** | one call of a loop's work: an index, an item, a part, a side. |
| **open loop** | a loop on a pool that may still have a piece for a further thread. A pool keeps its open loops in a line, and a free thread goes to the oldest. |
| **work** | what a loop calls per piece. Called through a reference to `const`, by several threads at once. |
| **item** | one element of a column, handed to the work of a loop over items with its index. |
| **column** | what a loop walks by index: a contiguous, sized, borrowed range, never copied. |
| **part** | a run of consecutive indices of a fixed size, the last of which may be shorter. The parts depend on the sizes alone, never on the number of threads. |
| **partition** | the split of a run of indices into parts, a `Partition`. |
| **join** | the call of two or more sides, possibly at the same time. |
| **side** | one piece of work of a join, called once by one thread; it may keep state of its own. |
| **reduction by parts** | each part reduces its items into a place of its own, and the places are reduced in the order of the parts: the same result on every execution. `reduce_parts` is that reduction in one call. |
| **initial value** | where the fold of a reduction starts, and what fixes the type of its value. No part is handed it. |
| **fold** | what folds the values of the parts of a reduction, one after another in the order of the parts, on the calling thread: `fold(reduced, value)`. |
| **padded value** | a value on lines of the cache of its own, a `CachePadded`, so that threads that write values side by side do not take each other's lines. |
| **distance** | the bytes a padded value is aligned and padded to, chosen by the target architecture: 128 on x86-64 and 64-bit Arm, [others](api.md#the-distance-of-a-padded-value) elsewhere. |
| **worker** | one state of a run of workers, and what is done with it. Its id is its place among the states, a `WorkerId`. |
| **turn** | a worker's step followed by its exchange. Under `Opening::kExchange` the opening exchange is no turn: it has no step before it. |
| **opening** | what every worker of a run does first, an `Opening`: a step, or an exchange with no step before it. |
| **step** | what a worker does on its own state in a turn, beside the steps of other workers. |
| **exchange** | what a worker does with the shared state after its step, alone. It answers a `Status`. |
| **shared state** | the state every worker reads and writes, in its exchange only. |
| **answer** | what an exchange returns, a `Status`: busy, rouse, idle or stop. |
| **busy turn** | a busy or a rouse answer, an opening exchange's included, made while the run is open. Each takes one from the bound and gives its worker a turn; the turns a rouse gives the resting workers take nothing from it. The busy or rouse answer that finds the bound used up ends the run as bound passed. |
| **bound** | the number of busy and rouse answers a run allows before it ends as `End::kBoundPassed`, a `BusyTurnBound`. |
| **rest** | what a worker does after it answers idle: it takes no turn until another worker answers rouse. |
| **end** | how a run ended, an `End`: exhausted, where every worker rests; stopped; or bound passed. An outcome, not an error. |
| **halt** | the flag of a run that its steps poll to end early, once a worker has stopped the run or the bound is passed. |
| **round** | under the deterministic schedule, the steps of every worker that has a turn, then their exchanges in the order of the workers' ids. |
| **schedule** | the order in which the exchanges are made: deterministic, in rounds, or opportunistic, first come, first served. |
| **lent** | of a name or a header: part of the interface, which `exelix/exelix.h` includes. The other headers are the implementation. |
| **seat** | inside the library, a worker's id and the address of its state; whoever holds it may take the worker's next turn. |
| **table** | inside the library, what makes the exchanges of a run one at a time and decides who takes a turn after each. |
