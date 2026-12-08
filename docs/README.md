# The documentation of exelix

exelix is a C++23 library for where work runs and how workers take turns. These pages are of four kinds: a tutorial
to start with, guides for a task at hand, reference to look things up, and explanation to read once for the reasons.
Every piece of C++ on them is a run of lines of one of the [example programs](../examples/README.md), which are built
and run as tests.

## Start here

| page | for |
|---|---|
| [Getting started](getting-started.md) | from an empty folder to a loop and a reduction that run on one thread and on a pool and give the same answer on both |

## Guides

Each answers "how do I ..." for one task, the common case first, and ends with a table of its calls.

| page | how to |
|---|---|
| [Getting exelix into a project](guides/installing.md) | add the library by `FetchContent`, by `add_subdirectory` or from an install; what a compiler must have |
| [Threads and pools](guides/pools.md) | make a pool, choose its size, hand it on as an execution, nest loops, call one pool from several threads or from another pool, and what a forked child must not do |
| [Loops](guides/loops.md) | loop over indices, over the items of one or more columns, over their parts, and over the rows of a grid; an empty column, work that can fail, ending early, scratch space per part |
| [Reductions](guides/reductions.md) | reduce a column to a value that is the same on every execution: a sum, a value that is no number, floating point, failures counted, by hand |
| [Joins](guides/joins.md) | run two or more pieces of work side by side, take what each returned, and split work by halving |
| [Workers](guides/workers.md) | run workers that step on their own and exchange with a shared state: answers, a step's own loops, the opening, the bound, the halt, the schedules |
| [Keeping threads off each other's lines](guides/cache-lines.md) | pad the places and the states that different threads write side by side, and when not to |
| [The same result on every execution](guides/determinism.md) | keep a result fixed across executions with parts, joins and rounds, and what breaks it |
| [Printing and hashing](guides/printing-and-hashing.md) | print a value of the library three ways, and use an id or a bound as a key |
| [Testing code that takes an execution](guides/testing.md) | test on the serial execution and on pools, compare to the bit, test a step on its own, and run under ThreadSanitizer |
| [Troubleshooting](guides/troubleshooting.md) | read what the compiler refuses and what a failed check says; a slow loop; a run that ends otherwise than it should |

## Reference

| page | for |
|---|---|
| [The API at a glance](reference/api.md) | every lent type, concept and member, one line each, by header; building the full reference |
| [Preconditions](reference/preconditions.md) | what is checked, when, and what is undefined in a release build |
| [Ranges](reference/ranges.md) | every range the library lends: what it walks, its concept, whether it is borrowed |
| [Glossary](reference/glossary.md) | the words the pages use: execution, piece, column, part, fold, worker, step, exchange, round, ... |
| [Compatibility](reference/compatibility.md) | compilers, standard libraries, platforms and CMake; what a 0.x version promises; exceptions and assertions |
| [Examples](../examples/README.md) | thirteen complete programs, and a table from a task to the program that does it |
| [Changelog](../CHANGELOG.md) | what each version holds |

## Explanation

| page | for |
|---|---|
| [Design](explanation/design.md) | how the library is built and why: the pool that is the program's, one loop written once, the caller that takes part, the reduction, the opening, the padding, the table of a run, and the types that refuse the wrong call |
| [Words from other libraries](explanation/other-libraries.md) | the words a reader brings for splitting work, mapped onto the library's own, and why some have no place |
| [What the operations cost](explanation/performance.md) | one measurement of each way of work, on one thread and on a pool, and what it says about how to write a loop |

## Working on exelix

| page | for |
|---|---|
| [Contributing](contributing.md) | building and testing with the presets, the checks, the rules of the code, how a change is made, and the editor |
