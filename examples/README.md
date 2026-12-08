# Examples

Complete small programs, each one file that a reader can copy. Between them they use every type the library lends
and every operation of an execution. Each checks its own answer, worked by hand in its file comment, and exits with 1
where the answer is not what the work must give, so running it is a test, and what it prints is held to the file
beside it, `<name>.output`. Every piece of C++ the documentation shows is a run of lines of one of these programs,
and every output it shows a run of lines of one of those files. They are built and run with the tests, from a fresh
clone:

```sh
cmake --preset clang-debug
cmake --build --preset clang-debug --parallel 4
ctest --preset clang-debug -R exelix_example
```

The first command configures the build tree `build/clang-debug` and fetches Abseil and GoogleTest; the second compiles
them too, the first time, which takes a few minutes. The preset calls the compiler `clang++`; on a machine where it
has another name, name it at the first step, `cmake --preset clang-debug -DCMAKE_CXX_COMPILER=clang++-22
-DCMAKE_C_COMPILER=clang-22`, and [Contributing](../docs/contributing.md#what-you-need) has the other presets.

| program | shows |
|---|---|
| [`first_loop.cc`](first_loop.cc) | a pool and the two executions, the loop over the items of a column and the reduction over its parts, a sum that is the same on every execution |
| [`columns.cc`](columns.cc) | the loop over two columns at once, one read and one written, and the reduction over their parts beside the same loop over their parts written by hand |
| [`histogram.cc`](histogram.cc) | a reduction whose value is no number: a histogram per part, folded bin by bin in the order of the parts |
| [`every_execution.cc`](every_execution.cc) | a floating-point sum that is the same to the bit on the serial execution and on pools of one, two and eight threads, and how such code is tested |
| [`grid.cc`](grid.cc) | the rows of a grid as the parts of one flat column, a loop inside the work of a part, and places padded with `CachePadded` |
| [`failures.cc`](failures.cc) | work that can fail without exceptions, its failures kept in their places and counted in the parts' values; a loop that ends early on a shared flag; a reduction over an empty column; a pool sized by `ThreadCount::hardware()` |
| [`join.cc`](join.cc) | the join of sides that return nothing and of sides that return values, of two sides and of three, and a join inside a join |
| [`race.cc`](race.cc) | workers, a step that polls its turn for the halt, an exchange that stops the run, the two schedules, the bound, and the three ends |
| [`work_queue.cc`](work_queue.cc) | workers that open with an exchange to take the parts of a `Partition` from a shared queue, and rest when it is empty |
| [`shared_best.cc`](shared_best.cc) | walkers that share a best answer, under the deterministic schedule, the same on every execution, with states padded with `CachePadded` |
| [`queens.cc`](queens.cc) | a tree search whose workers hand each other nodes: busy, rouse and idle, and a run that ends because no worker has work |
| [`step_alone.cc`](step_alone.cc) | a step that runs a reduction of its own on `turn.execution()`, and the same step called and tested outside a run with `Turn::outside_run` |
| [`printing.cc`](printing.cc) | every type that prints, by `absl::StrCat`, `std::format` and `<<`, and a worker's id and a bound as keys of hash tables |

## From a task to a program

| to | read |
|---|---|
| run a loop on one thread or on a pool, with the same code | `first_loop.cc` |
| walk several columns side by side | `columns.cc` |
| reduce a result that is the same on every execution | `first_loop.cc`, `columns.cc` |
| reduce to a value that is no number | `histogram.cc` |
| sum floating-point numbers the same way everywhere | `every_execution.cc` |
| test code on the serial execution and on pools | `every_execution.cc`, `shared_best.cc` |
| walk a grid row by row | `grid.cc` |
| handle work that can fail, without exceptions | `failures.cc` |
| end a loop early | `failures.cc` |
| size a pool by the hardware | `failures.cc` |
| keep threads that write side by side off each other's lines of the cache | `grid.cc`, `shared_best.cc` |
| run two or three pieces of work at once and take their values | `join.cc` |
| split work by halving | `join.cc` |
| race workers to the first result | `race.cc` |
| hand work out from a shared queue | `work_queue.cc` |
| share the best answer so far between searchers | `shared_best.cc` |
| let workers hand each other work, and rest when there is none | `queens.cc` |
| choose between the two schedules | `race.cc`, `work_queue.cc`, `queens.cc` |
| run a loop inside a step, and test a step on its own | `step_alone.cc` |
| print a value of the library, or use one as a key | `printing.cc` |
