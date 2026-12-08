# Loops

Every loop of an execution calls its work once per piece and returns when every piece has returned. On a pool the
pieces run on several threads, in no fixed order, so each piece writes only what it is handed. On the serial execution
they run one after another in the order of their numbers. Either way, the caller sees what the pieces wrote once the
loop returns.

The work is called through a reference to `const`, since several threads call it at once: it keeps no state of its
own. A lambda that captures by reference what each piece writes a part of is the usual form. A callable whose call
operator changes the callable itself is refused when it is compiled.

## Over the items of a column

`for_each(column, work)` calls `work(index, item)` once per item. A column is a contiguous range with a size that
outlives the call: a `std::vector`, a `std::array` or a `std::span`. It is never copied. Its items are handed to write,
or to read where the column is `const`. From [`examples/first_loop.cc`](../../examples/first_loop.cc):

```cpp
std::vector<std::uint64_t> squares(count);
execution.for_each(squares, [](const std::size_t index, std::uint64_t& square)
{
    square = (index + 1) * (index + 1);
});
```

A temporary `std::vector` is refused as a column: its items would be gone when the loop returns.

## Over several columns at once

`for_each(columns..., work)` walks any number of columns side by side, and calls `work(index, item...)` with the item
at that index of each column, in the order the columns are written. Each column is read or written as its elements are
`const` or not. From [`examples/columns.cc`](../../examples/columns.cc), which sets each y to 2x + y:

```cpp
execution.for_each(xs, ys, [](const std::size_t /*index*/, const std::uint64_t& x, std::uint64_t& y)
{
    y = 2 * x + y;
});
```

Every column holds as many items as the first. A build with assertions ends the program where one does not, and names
the sizes: ``called `Execution::for_each` with columns of 4, 3 items``.

## Over parts

Each piece of a loop on a pool costs a read and an addition of an atomic counter that every thread of the loop shares,
and a call through a pointer: [what a loop costs](../reference/api.md#what-a-loop-costs). Where the work per item is
small, that is most of what the loop costs, so such a loop goes by parts. `for_each_part(part_size, columns...,
work)` calls `work(part, items...)` once per part, with the number of the part and a `std::span` of its items in each
column. From [`examples/columns.cc`](../../examples/columns.cc), where each part sums its products into a place of its
own. The index of a part is checked against its places in front of the access, as every index is:

```cpp
constexpr std::size_t kPartSize = 100;
std::vector<std::uint64_t> sums(exelix::Partition(xs.size(), kPartSize).part_count());
execution.for_each_part(kPartSize, xs, ys,
                        [&sums](const std::size_t part, const std::span<const std::uint64_t> part_of_xs,
                                const std::span<std::uint64_t> part_of_ys)
{
    // The places were sized by a partition of the same columns, so there is one for every part.
    DCHECK(part < sums.size()) << "part " << part << " has no place among " << sums.size();
    sums[part] = std::inner_product(part_of_xs.begin(), part_of_xs.end(), part_of_ys.begin(), std::uint64_t{0});
});

return std::accumulate(sums.begin(), sums.end(), std::uint64_t{0});
```

The parts are the consecutive runs of `part_size` items, the last of which may be shorter, as a `Partition` of the
column's size splits them. The part size is not zero. The parts depend on the column's size and the part size alone,
never on the number of threads, which is what makes a result reduced from them the same on every execution:
[Reductions](reductions.md) has `reduce_parts`, which does that in one call.

## The rows of a grid

A grid held as one flat column, row after row, splits into its rows as parts whose size is the width. The work of a
part is then one row, and it walks the row's cells in a loop of its own. From
[`examples/grid.cc`](../../examples/grid.cc), which fills a times table of 50 rows of 40 cells:

```cpp
execution.for_each_part(kWidth, cells, [](const std::size_t row, const std::span<std::uint64_t> cells_of_row)
{
    std::size_t column = 0;
    for (std::uint64_t& cell : cells_of_row)
    {
        cell = (row + 1) * (column + 1);
        ++column;
    }
});
```

The number of the part is the row, and the place of a cell in its span is its column. A row is a part's work worth
having where a row holds enough cells; a narrow grid takes several rows per part, with a part size of a multiple of
the width, and its work walks the rows of its span.

## What a part is handed

`Partition` says which indices each part holds, and cuts a part out of a column. It is what a loop over parts uses,
and what sizes the places of a reduction written by hand:

| call | what |
|---|---|
| `Partition(index_count, part_size)` | the split of the indices below `index_count` into parts of `part_size` |
| `partition.part_count()` | how many parts: the count divided by the part size, rounded up |
| `partition.indices(part)` | the indices of one part, an `iota_view` |
| `partition.parts()` | every part as its indices, a random-access range |
| `partition.slice(column, part)` | the items of one part of a column, as a `std::span` |

[`examples/work_queue.cc`](../../examples/work_queue.cc) hands the parts of a `Partition` out to workers one at a time,
and walks each part's indices:

```cpp
for (const std::size_t number : kBlocks.indices(counter.block))
{
    if (is_prime(number))
    {
        ++counter.counted;
    }
}
```

## Over indices

`for_each_index(count, work)` calls `work(index)` for every index below `count`. Every other loop is written with it.
It is the loop for work that is not one item of a column: one side of a join, one of a number of tasks known only
when the program runs. Where the tasks are the items of a column, `for_each` hands each its item, and no index needs a
check.

## An empty column

A loop over an empty column, or of a count of 0, calls its work never and returns at once, on every execution; a loop
over parts has no part. [A reduction](reductions.md#an-empty-column) over an empty column returns its initial value.

## Loops inside loops

A piece may call any operation of the execution it runs on: a loop, a reduction or a join. The thread that opens the
inner loop takes part in it, so it never waits for the pool, and the inner loop runs beside the outer one on whatever
threads are free. From [`examples/every_execution.cc`](../../examples/every_execution.cc), a loop over a column of
five counts, each a task that fills a column of its own and reduces it on the same execution:

```cpp
std::array<SumUpTo, kCounts.size()> sums{};
execution.for_each(kCounts, sums,
                   [execution](const std::size_t /*task*/, const std::size_t& count, SumUpTo& sum_up_to)
{
    sum_up_to = SumUpTo{
        .count = count,
        .sum = sum_of_inverse_squares(execution, count),
    };
});
return sums;
```

The execution is captured by value: it is a small value, and the pool it points at outlives the loop.
[`examples/join.cc`](../../examples/join.cc) nests joins the same way to split work by halving. An inner loop is worth
its own lock only where its work is large: a loop over the cells of a row, inside a loop over the rows, is a plain
`for`, as in the grid above.

## Work that can fail

Nothing that a loop calls may throw, and a loop has no way to carry a failure out. Work that can fail writes the
failure into what it is handed, as it would write its result: an item that is a `std::optional` or a
`std::expected`, or the value of its part. The loop still ends once every piece has returned, and the caller reads the
failures after it, in the order of the items, the same on every execution. From
[`examples/failures.cc`](../../examples/failures.cc), where each line of text is read into the number beside it, or
into the error that says why it is none:

```cpp
std::vector<Read> numbers(lines.size());
execution.for_each(lines, numbers, [](const std::size_t /*index*/, const std::string_view& line, Read& number)
{
    number = read_number(line);
});
return numbers;
```

```output
line 7, "twelve": not a number
line 11, "99999999999999999999": too large
```

[Reductions](reductions.md#work-that-can-fail) counts the failures of a part in its value.

## Ending a loop early

A loop has no cancel: it hands out every piece it was opened with, and returns when all have returned. Work that may
end early reads a flag that it shares, a `std::atomic<bool>` captured by reference, and a piece that finds the flag
set returns at once. From the same example, a search for a line that cannot be read:

```cpp
std::atomic<bool> found{false};
execution.for_each(lines, [&found](const std::size_t /*index*/, const std::string_view& line)
{
    // Relaxed: the flag carries no other data, and a piece that reads it late only does work that was not
    // needed.
    if (found.load(std::memory_order_relaxed))
    {
        return;
    }
    if (!read_number(line).has_value())
    {
        // Relaxed, as the read above: whoever reads the flag reads nothing else that this piece wrote.
        found.store(true, std::memory_order_relaxed);
    }
});
// Relaxed: the loop has returned, and its caller sees what every piece wrote.
return found.load(std::memory_order_relaxed);
```

What it saves is the work of the pieces that begin after the flag is set. What it costs is a read of the flag per
piece, which every thread of the loop reads, and the move of its line of the cache to each of them once it is set;
every piece is still handed out, so a loop that ends early is best one over parts, with the flag read once per part.
Which pieces ran their work depends on timing, so what such a loop finds is the same on every execution only where
it does not depend on which ran: whether there is a line that cannot be read, not which line was found first.

## A piece does not wait for another piece

The pieces of one loop may run one after another on one thread: on the serial execution always, and on a pool
wherever no other thread is free, since the caller of a loop takes every piece that no thread comes for. A piece that
waits for another piece of the same loop, for a flag that piece sets or a lock it holds, may so wait for a piece that
runs only after it, and the loop never ends. Pieces share nothing but what they read; what one finds for another is
handed on after the loop, or by a run of [workers](workers.md), whose exchanges are made one at a time.

## Scratch space per part

A piece that needs room to work in makes it itself. Work that runs by parts makes it once per part, on its stack or
in a `std::vector` of its own, as the work of a part of [`examples/histogram.cc`](../../examples/histogram.cc) makes
its bins; work that needs it filled across parts writes it into a place of its part, as
[a reduction](reductions.md) does. There is no slot per thread: the library never says which thread runs which piece,
and a result that depended on it would differ between executions. A part is the unit that is the same everywhere, so
room per part is the room that keeps a result fixed.

## Calls

| call | calls |
|---|---|
| `execution.for_each_index(count, work)` | `work(index)` for every index below `count` |
| `execution.for_each(column, work)` | `work(index, item)` for every item |
| `execution.for_each(columns..., work)` | `work(index, item...)`, one item of each column |
| `execution.for_each_part(part_size, columns..., work)` | `work(part, items...)`, one span of each column |
| `execution.reduce_parts(part_size, columns..., initial, part_work, fold)` | see [Reductions](reductions.md) |

A loop allocates nothing of its own. The concepts that say what each loop takes are `Column`, `ItemWork`, `PartWork`,
`ColumnsThenItemWork` and `ColumnsThenPartWork`, in `exelix/parallel/column.h`.
