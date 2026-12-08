# Testing code that takes an execution

Code written against an `Execution` runs on whatever its caller hands it, so a test hands it several and holds that
each gives what the serial one gives. A race between the pieces of a loop shows only where pieces run at once, so the
tests run on pools of more than one thread, and once under ThreadSanitizer.

## Every execution, compared with the serial one

Make the pools in the test, hand the code each execution in turn, and compare every result with the serial result.
From [`examples/every_execution.cc`](../../examples/every_execution.cc), whose code under test is a floating-point sum
by parts:

```cpp
exelix::ThreadPool pool_of_one(exelix::ThreadCount::of(1));
exelix::ThreadPool pool_of_two(exelix::ThreadCount::of(2));
exelix::ThreadPool pool_of_eight(exelix::ThreadCount::of(8));
const std::array<exelix::Execution, 4> executions{
    exelix::Execution::serial(),
    exelix::Execution::on(pool_of_one),
    exelix::Execution::on(pool_of_two),
    exelix::Execution::on(pool_of_eight),
};

const double serial_sum = sum_of_inverse_squares(exelix::Execution::serial(), kTerms);
bool is_same_everywhere = true;
for (const exelix::Execution execution : executions)
{
    const double sum = sum_of_inverse_squares(execution, kTerms);
    std::cout << execution << ": " << std::setprecision(17) << sum << '\n';
    is_same_everywhere = is_same_everywhere && sum == serial_sum;
}
```

Each of the four finds something the others do not:

- **The serial execution** is the plain loop: the answer to compare with, and the one a debugger steps through.
- **A pool of one thread** runs on the caller too, but through the pool's code: a loop of it that differs from the
  serial one points at the code's use of the execution, not at a race.
- **A pool of two threads** is the least that runs pieces at once.
- **A pool of eight threads** runs more pieces at once than most tests have parts of a small column, and often more
  threads than a test machine has cores, which shuffles the order in which pieces run.

Compare with `==`, also for floating-point numbers, where the code reduces by parts: the promise is the same number,
not a close one. An execution prints where it runs, so a test that names the execution in its message says where it
failed.

Pools are made per test, or per fixture, and destroyed at its end; a pool must outlive every execution on it. With
GoogleTest a fixture that owns the pools and a loop over their executions in each test is the usual form, and the
execution is streamed into the failure message: `EXPECT_EQ(sum, serial_sum) << execution`.

## Runs of workers

A run of workers in a test carries a bound far above what the test needs, and the test checks how the run ended, so a
run whose workers never rest ends as `End::kBoundPassed` and fails the test, instead of hanging it. Under
`Schedule::kDeterministic` compare the states, the shared state and the end with the serial run's, as
[`examples/shared_best.cc`](../../examples/shared_best.cc) does. Under `Schedule::kOpportunistic` on a pool the order
may differ from run to run: test what holds whatever the order, as [`examples/queens.cc`](../../examples/queens.cc)
does with its count of nodes.

## A step on its own

A step is a function of its worker's state and its turn, and a test can call it without a run. A run makes the turns
of its steps; `Turn::outside_run(worker, execution)` makes one outside any run, for the worker named, whose
`execution()` is the execution given and whose `is_halted()` answers `false` for good. From
[`examples/step_alone.cc`](../../examples/step_alone.cc), which runs the step of summer 2 alone, on the serial
execution, and holds its sum against the one worked out by hand:

```cpp
Summer alone = summer_of(2);
const exelix::Turn turn = exelix::Turn::outside_run(exelix::WorkerId{2}, exelix::Execution::serial());
sum_squares(alone, turn);
```

```output
the step alone sums the squares of 2001 to 3000 to 6335833500
```

A step that runs work of its own on `turn.execution()` is tested on a pool the same way: hand `outside_run` an
execution on the pool. A step that ends early on the halt is tested only in a run, since a turn outside one is never
halted.

## Under ThreadSanitizer

A piece that writes beyond what it is handed, a step that writes another worker's state, or code that reads the
shared state outside an exchange is a data race, and ThreadSanitizer reports it where it happens on a pool. Build the
whole program with `-fsanitize=thread`, its dependencies included: set the flag before Abseil is fetched, for every
target, as exelix's own preset `clang-thread` does with `EXELIX_SANITIZE_THREADS`. A library built without it sets up
orders the sanitizer does not see, and reports races that are none.

```sh
cmake -S . -B build/thread -G Ninja -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_FLAGS=-fsanitize=thread -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread
cmake --build build/thread
ctest --test-dir build/thread
```

ThreadSanitizer and AddressSanitizer do not share a build: run the tests once under each.

## With assertions

Test in a build with assertions, where every precondition of the library is checked and a broken one ends the program
with a message that names the call and the values: columns of different sizes in one loop, a part size of zero, a pool
destroyed while a loop of it is under way. [Preconditions](../reference/preconditions.md) lists them, and
[Troubleshooting](troubleshooting.md#a-failed-check) shows what one looks like.

## Calls

| call | what for a test |
|---|---|
| `Execution::serial()` | the result to compare with |
| `ThreadPool(ThreadCount::of(n))`, `Execution::on(pool)` | a pool of `n` threads, and the execution on it |
| `stream << execution` | names the execution in a message |
| `End` of `workers.run(...)` | how a run ended: `kBoundPassed` where the bound ended it |
| `Turn::outside_run(worker, execution)` | a turn for a step called on its own, never halted |
