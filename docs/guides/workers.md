# Workers

A run of workers suits work that is not one loop: walkers that share a best answer
([`shared_best.cc`](../../examples/shared_best.cc)), a race to the first result ([`race.cc`](../../examples/race.cc)),
counters that take blocks from a common queue ([`work_queue.cc`](../../examples/work_queue.cc)), a tree search whose
searchers hand each other nodes ([`queens.cc`](../../examples/queens.cc)). Each worker has a
state of its own. In a turn it takes a **step** on that state alone, beside the steps of the other workers. Then it
makes an **exchange** with the state the workers share, alone, since no two exchanges are made at a time. What the
exchange answers says what the worker does next.

## A run

`Workers` is an execution and a schedule. Its `run` takes the workers' states, one per worker, the shared state, a
bound on busy turns, what every worker does first, the step and the exchange. From
[`examples/race.cc`](../../examples/race.cc), where four searchers race for a divisor of a number:

```cpp
std::array<Searcher, kSearchers> searchers{};
Result result;
const exelix::End end =
    workers.run(searchers, result, busy_turn_bound, exelix::Opening::kStep, try_candidates, report);
```

Worker `i` is the state at place `i`, and its id is `WorkerId{i}`. The states are a column, as a loop's are: a
`std::vector`, a `std::array` or a `std::span`, written by the run and never copied. The step and the exchange can be
plain functions or lambdas. Where the steps write their states often, the states can stand on lines of the cache of
their own, a column of `CachePadded<State>`: [Keeping threads off each other's lines](cache-lines.md#the-states-of-workers).

## The step

A step is called as `step(state, turn)`. It works on its own worker's state and on nothing else of the run, and it
returns nothing: what the worker does next is the exchange's to say. The `Turn` gives it its worker's id, the execution
of the run, for work of its own, and whether the run is halted:

```cpp
void try_candidates(Searcher& searcher, const exelix::Turn& turn)
{
    for (std::uint64_t attempt = 0; attempt < kCandidatesPerStep && !turn.is_halted(); ++attempt)
    {
        const std::uint64_t candidate = 3 + 2 * (kSearchers * searcher.tried + turn.worker().value());
        ++searcher.tried;
        if (kNumber % candidate == 0)
        {
            searcher.found = candidate;
            return;
        }
    }
}
```

The steps of different workers may run at the same time, so a step is called through a reference to `const`, as the
work of a loop is.

## Work of a step's own

A step may run a loop, a reduction or a join of its own on the execution of its run, which its turn lends it as
`turn.execution()`. On a pool the steps are themselves pieces of a loop of the run, so the step's own loop nests in it
as [a loop inside a loop](loops.md#loops-inside-loops) does. From
[`examples/step_alone.cc`](../../examples/step_alone.cc), where each of four summers sums the squares of a column of its
own:

```cpp
void sum_squares(Summer& summer, const exelix::Turn& turn)
{
    constexpr std::size_t kPartSize = 100;
    summer.sum_of_squares = turn.execution().reduce_parts(
        kPartSize, summer.numbers, std::uint64_t{0},
        [](const std::size_t /*part*/, const std::span<const std::uint64_t> part_of_numbers)
    {
        return std::transform_reduce(part_of_numbers.begin(), part_of_numbers.end(), std::uint64_t{0},
                                     std::plus<>{}, [](const std::uint64_t number)
        {
            return number * number;
        });
    }, std::plus<>{});
}
```

A step written so is called on its own as easily, outside any run, with a turn of its own:
[Testing](testing.md#a-step-on-its-own) shows how.

## The exchange

An exchange is called as `exchange(state, worker, shared)`, with the worker's state, its id and the shared state. It is
the only place where the shared state is read or written, and it answers a `Status`:

```cpp
exelix::Status report(const Searcher& searcher, const exelix::WorkerId worker, Result& result)
{
    if (!searcher.found.has_value())
    {
        return exelix::Status::kBusy;
    }
    if (!result.divisor.has_value())
    {
        result.divisor = searcher.found;
        result.finder = worker;
    }
    return exelix::Status::kStop;
}
```

| answer | the worker |
|---|---|
| `Status::kBusy` | takes another turn |
| `Status::kRouse` | takes another turn, and every resting worker is given one after it, in the order they came to rest |
| `Status::kIdle` | rests: it takes no turn until another worker answers `kRouse` |
| `Status::kStop` | ends the run: no turn begins any more |

## Resting and rousing

A worker with nothing to do answers idle, and one that has made work for others answers rouse. From
[`examples/queens.cc`](../../examples/queens.cc), where searchers hand each other spare nodes of a tree:

```cpp
if (searcher.open.empty())
{
    if (board.spare.empty())
    {
        return exelix::Status::kIdle;
    }
    searcher.open.push_back(board.spare.back());
    board.spare.pop_back();
}
else if (searcher.open.size() > 1 && board.spare.size() < kSearchers)
{
    board.spare.push_back(searcher.open.front());
    searcher.open.erase(searcher.open.begin());
}

return board.spare.empty() ? exelix::Status::kBusy : exelix::Status::kRouse;
```

When every worker rests and none is left to rouse them, the run is over.

## How a run ends

`run` returns an `End`:

| end | where |
|---|---|
| `End::kExhausted` | every worker rests |
| `End::kStopped` | a worker answered `kStop` |
| `End::kBoundPassed` | the workers answered busy or rouse more often than the bound allows |

How a run ended is an outcome, not an error. Once a run is stopped or past its bound, the exchanges of steps already
taken are still made, and their answers change nothing.

## The opening

Every worker does one thing first, and `run` is told which, with no default:

- **`Opening::kStep`**: every worker takes a step first, then makes its exchange: the run opens with a turn of every
  worker. The race opens so: a searcher has candidates to try before it has anything to report.
- **`Opening::kExchange`**: every worker first makes an exchange, with no step before it, in the order of the workers'
  ids, and all of them are made before the first step. It suits workers that take their work from the shared state.

In [`examples/work_queue.cc`](../../examples/work_queue.cc) four counters count the primes below 100000 block by
block, and the shared state is the number of the next block no counter has taken. The exchange adds up what the
counter counted and hands it the next block:

```cpp
exelix::Status take_next_block(Counter& counter, const exelix::WorkerId /*worker*/, Tally& tally)
{
    tally.primes += counter.counted;
    counter.counted = 0;

    if (tally.next_block == kBlocks.part_count())
    {
        return exelix::Status::kIdle;
    }
    counter.block = tally.next_block;
    ++tally.next_block;
    return exelix::Status::kBusy;
}
```

The run opens with that exchange, so a counter takes its first block before its first step, and the step always holds
a block. It needs no guard against starting empty, and no empty first step:

```cpp
void count_block(Counter& counter, const exelix::Turn& /*turn*/)
{
    for (const std::size_t number : kBlocks.indices(counter.block))
    {
        if (is_prime(number))
        {
            ++counter.counted;
        }
    }
    ++counter.blocks_done;
}
```

An opening answer means what an answer always means. Busy and rouse give the worker a turn and count against the
bound, idle rests until a rouse, and stop ends the run before any step; every worker still makes its opening exchange,
also after one has stopped the run. Under the deterministic schedule the opening exchanges are one round of exchanges
with no steps before them.

## The bound

Every run carries a bound on busy turns, a `BusyTurnBound`: the number of busy and rouse answers it allows,
`BusyTurnBound::of(20)`. It is a type of its own, so a bare number is refused in its place. A run whose workers never
rest ends at the answer past the bound, as `End::kBoundPassed`, instead of running forever. The answers of the opening
exchanges count against it as any other.

Choose it from the structure of the work. In the work queue a counter answers busy once per block it is handed, so the
bound is exactly the number of blocks: a run that hands out every block needs that many, and one that passes it has
gone wrong.

```cpp
// A counter answers busy once for each block it is handed, and there are as many blocks as parts.
const exelix::End end = workers.run(counters, tally, exelix::BusyTurnBound::of(kBlocks.part_count()),
                                    exelix::Opening::kExchange, count_block, take_next_block);
```

Where the structure gives a most and no exact count, leave room above it: the walkers of
[`examples/shared_best.cc`](../../examples/shared_best.cc) answer busy 96 times, and their run allows 1000.

Each busy or rouse answer gives a turn to its worker, and a rouse one to each resting worker besides, so a run of `N`
workers under a bound of `B` takes at most `N·(B+1)` turns under `Opening::kStep`, where every worker takes a first
turn besides, and at most `N·B` under `Opening::kExchange`, where no turn is given but by an answer. A turn is a step
and its exchange; the opening exchanges are no turns.

A bound of zero allows no busy or rouse answer: the first one ends the run as bound passed. Under `Opening::kStep` the
run opens with a turn of every worker, at most `N` turns in all, and ends as exhausted where every first exchange
answers idle. Under `Opening::kExchange` no step is taken at all: the run ends with its opening exchanges, as the first
answer that is not idle decides, stopped by a stop and bound passed by a busy or a rouse, and as exhausted where every
one answers idle.

## The halt

A run is halted when a worker stops it or when the bound is passed. A step that polls `turn.is_halted()` can end early;
what it leaves is still exchanged. The answer may come late, and a step that ignores it is still correct, only slower
to finish. Once a run is halted no worker is given a further turn. Under `Schedule::kDeterministic` the round in which
the run halts is made to its end, so no step finds itself halted. Under `Schedule::kOpportunistic` on a pool a step may
still begin in the moment the run halts, on a thread that has not seen the halt yet: after the halt each worker takes
at most one more step, its exchange is made, and its answer changes nothing.

## The two schedules

```cpp
const Race in_rounds =
    race(exelix::Workers(execution, exelix::Schedule::kDeterministic), exelix::BusyTurnBound::of(1000));
const Race first_come =
    race(exelix::Workers(execution, exelix::Schedule::kOpportunistic), exelix::BusyTurnBound::of(1000));
const Race cut_short =
    race(exelix::Workers(execution, exelix::Schedule::kDeterministic), exelix::BusyTurnBound::of(20));
```

- **`Schedule::kDeterministic`** goes in rounds. Every worker that has a turn takes its step, the steps side by side on
  the execution, and then the exchanges of the round are made in the order of the workers' ids. Where the steps and the
  exchanges are deterministic themselves, the run gives the same states, the same shared state and the same end on
  every execution, serial or on a pool of any size. The round in which a worker stops the run is made to its end, so
  no step of a deterministic run finds itself halted. Under `Opening::kExchange` the opening exchanges are one round
  of exchanges with no steps before them. In the race, searcher 0 wins on every execution; in the search for a shared
  best, every walker keeps the same number on every execution, as
  [The same result on every execution](determinism.md#run-workers-in-rounds) shows.
- **`Schedule::kOpportunistic`** is first come, first served. A worker exchanges as soon as its step has ended and steps
  again at once, so a fast worker takes more turns than a slow one, and no worker waits for a round. On more than one
  thread the order, and with it the result, may differ from run to run: in the race, searcher 0 or searcher 3 wins. On
  one thread the workers take their turns in a line, and a run is the same every time.

It prints:

```output
in rounds: stopped, worker 0 found 104723
first come, first served: stopped
under a bound of 20 busy turns: bound passed
```

## What a run costs

A run allocates its room, a few blocks of one seat per worker, before its first turn, and nothing after. Under the
deterministic schedule each round is one loop of the execution over the steps; under the opportunistic schedule the
steps run on as many threads of the execution as there are workers, at most.

## What a run must not see

- The states and the shared state are read and written by the run alone while it is under way.
- A step writes only its own worker's state.
- Nothing the run is handed throws.

## Calls

| call | what |
|---|---|
| `Workers(execution, schedule)` | where the steps run and in which order the exchanges are made |
| `workers.run(states, shared, busy_turn_bound, opening, step, exchange)` | runs one worker per state; returns an `End` |
| `Schedule::kDeterministic`, `Schedule::kOpportunistic` | in rounds, or first come, first served |
| `Status::kBusy`, `kRouse`, `kIdle`, `kStop` | what an exchange answers |
| `End::kExhausted`, `kStopped`, `kBoundPassed` | how a run ended |
| `BusyTurnBound::of(n)`, `bound.count()` | the bound on busy and rouse answers, explicit both ways; prints as `20 busy turns` and hashes |
| `Opening::kStep`, `Opening::kExchange` | what every worker does first; prints as `step` or `exchange` |
| `turn.worker()`, `turn.execution()`, `turn.is_halted()` | what a step may ask of its run |
| `Turn::outside_run(worker, execution)` | a turn outside any run, never halted, to call or test a step on its own |
| `WorkerId{i}`, `worker.value()` | a worker's id, explicit both ways; prints as `worker 3` and hashes |
| `WorkerStep<Step, State>`, `WorkerExchange<Exchange, State, Shared>` | the concepts of a step and of an exchange |
