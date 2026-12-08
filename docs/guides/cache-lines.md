# Keeping threads off each other's lines

Memory moves between the cores of a machine in lines of the cache, of 64 or 128 bytes. Two values that different
threads write, and that share a line, slow each other down: each write takes the line away from the other core, though
neither thread reads the other's value. `CachePadded<Value>` holds one value on lines of the cache of its own, so that
values that different threads write side by side never share one.

## Places that parts write

A loop whose parts each add into a place of their own, item by item, writes its places side by side from several
threads at once. Each place is padded. From [`examples/grid.cc`](../../examples/grid.cc), where each row of a grid adds
its cells into its own sum:

```cpp
std::vector<exelix::CachePadded<std::uint64_t>> row_sums(cells.size() / kWidth);
execution.for_each_part(kWidth, cells,
                        [&row_sums](const std::size_t row, const std::span<const std::uint64_t> cells_of_row)
{
    // There is one place per row, and the loop hands out the rows of the grid alone.
    DCHECK(row < row_sums.size()) << "row " << row << " has no place among " << row_sums.size();
    for (const std::uint64_t cell : cells_of_row)
    {
        *row_sums[row] += cell;
    }
});
return row_sums;
```

A padded value is read and written through `*` and `->`, as a `std::optional` is. A `CachePadded<std::uint64_t>` made
with no argument holds 0, as a value-initialised number does.

## The states of workers

The steps of a run of workers write their workers' states at the same time, each its own. A column of padded states
keeps them apart. From [`examples/shared_best.cc`](../../examples/shared_best.cc), where four walkers search for the
number with the most divisors:

```cpp
std::array<exelix::CachePadded<Walker>, kWalkers> walkers{};
Best best;
```

The run hands each step and each exchange the padded state, and they reach the walker through `->`:

```cpp
void walk_block(exelix::CachePadded<Walker>& walker, const exelix::Turn& turn)
{
    const std::size_t block = kWalkers * walker->blocks_walked + turn.worker().value();
```

The shared state needs no padding: one exchange at a time reads and writes it.

## What it costs

Room, and nothing else: reading the value through a `CachePadded` costs what reading it costs. A padded value is
aligned to a distance chosen by the target's architecture, or to the alignment of the value where that is larger, and
its size is rounded up to a multiple of that alignment, `CachePadded<Value>::kAlignment`. `grid.cc` prints how many
of those a padded sum of 8 bytes takes, on every architecture:

```output
a row's sum takes 8 bytes, and padded, 1 distance of its own
```

The distance is 128 bytes on x86-64 and on 64-bit Arm, and other values on other architectures:
[the table in the reference](../reference/api.md#the-distance-of-a-padded-value) has them. A value larger than the
distance takes the next multiple of it.
[The design](../explanation/design.md#cachepadded-and-the-distance-between-values) says why the distance is a table
and not the standard's `std::hardware_destructive_interference_size`.

## When not to pad

- **Not the items of a column that a loop walks.** A loop over items hands each piece one item, and a loop over parts
  hands each part a run of neighbours that one thread writes. Padding every item would multiply the column's memory
  many times over, sixteen times for a column of 8-byte numbers where the distance is 128 bytes, and spread one
  part's items over as many lines. Where a loop over items is slow on a pool, the cure is a loop over parts, not
  padding.
- **Not a value one thread writes,** or that threads only read: a shared line costs only where it is written.
- **Not a place that a part writes once.** The places of [a reduction written by hand](reductions.md#a-reduction-written-by-hand)
  that each part writes once, at its end, cost one move of a line per part; padding pays where a place is written
  item by item.

## Copying and moving

A `CachePadded<Value>` is copyable, movable and trivially copyable exactly as `Value` is, so a column of them is a
`std::vector` or a `std::array` like any other. It is made from the arguments of a constructor of `Value`,
`CachePadded<Walker>(arguments...)`, and that constructor is `explicit`, so a value is never padded unseen. Made from
one value, it deduces that value's type: `CachePadded padded(std::uint64_t{42})` is a `CachePadded<std::uint64_t>`.

## Calls

| call | what |
|---|---|
| `CachePadded<Value>()` | the value-initialised value |
| `CachePadded<Value>(arguments...)` | the value made as `Value(arguments...)` makes it; `explicit` |
| `CachePadded(value)` | deduces `CachePadded<Value>` from one value |
| `*padded`, `padded->member` | the value, to read or to write |

| `CachePadded<Value>::kAlignment` | its alignment, and the multiple its size is padded to |

`CachePadded` is in `exelix/base/cache_padded.h`. A type it holds is `Paddable`: an object type that can be destroyed.
