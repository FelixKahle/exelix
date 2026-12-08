# Reductions

A reduction turns the items of a column into one value: a sum, a count, a histogram. On a pool it is not written into
one variable from many threads. It goes by parts: each part reduces its own items into a value of its own, and the
values of the parts are folded in the order of the parts. The parts depend on the column's length and the part size
alone, never on the number of threads, so the result is the same on every execution.

## A sum

`reduce_parts(part_size, columns..., initial, part_work, fold)` calls `part_work(part, items...)` once per part, and
folds the values of the parts from `initial`, in the order of the parts, with `fold(reduced, value)`. From
[`examples/first_loop.cc`](../../examples/first_loop.cc):

```cpp
constexpr std::size_t kPartSize = 100;
return execution.reduce_parts(kPartSize, squares, std::uint64_t{0},
                              [](const std::size_t /*part*/, const std::span<const std::uint64_t> items)
{
    return std::accumulate(items.begin(), items.end(), std::uint64_t{0});
}, std::plus<>{});
```

The result is the left fold `fold(...fold(fold(initial, v0), v1)..., vn)`, where `vk` is the value of part `k`:
exactly what `std::accumulate` over the parts' values from `initial` gives. No part is handed `initial`, so it need
not be an identity of the fold.

- **The work of a part** may run on several threads at once. It is called through a reference to `const`, keeps no
  state of its own, and reads only the items it is handed.
- **The fold** runs on the calling thread alone, after every part has returned, one call after another. It may keep
  state of its own.
- **The value** is of the type of `initial`, without its reference and its `const`. It is made from `initial` once,
  a copy where `initial` is a named variable and a move where it is a temporary, and only moved after that, so it
  needs no default constructor.
- **The values the work and the fold return** convert to the value without narrowing, or the call does not compile:
  a `double` is not cut to an `int` unseen. Mind the fold too: `std::plus<>` adds two `std::uint8_t` into an `int`,
  so a reduction of bytes from `std::uint8_t{0}` with `std::plus<>` is refused. Reduce into a wider type, as a sum of
  bytes into `std::uint64_t{0}`, or write a fold that returns the byte with the cut written out,
  `static_cast<std::uint8_t>(reduced + value)`. [Troubleshooting](troubleshooting.md#a-value-that-would-be-narrowed)
  shows what the compiler says.

## Over several columns

A reduction walks any number of columns side by side, as a loop does: the work of a part is handed one span per
column, each part of one column beside the same part of every other. From
[`examples/columns.cc`](../../examples/columns.cc), the sum of the products x y:

```cpp
const auto sum_of_products = [](const std::size_t /*part*/, const std::span<const std::uint64_t> part_of_xs,
                                const std::span<const std::uint64_t> part_of_ys)
{
    return std::inner_product(part_of_xs.begin(), part_of_xs.end(), part_of_ys.begin(), std::uint64_t{0});
};
return execution.reduce_parts(kPartSize, xs, ys, std::uint64_t{0}, sum_of_products, std::plus<>{});
```

Every column holds as many items as the first; a build with assertions ends the program where one does not.

## A value that is no number

The value can be anything that moves. [`examples/histogram.cc`](../../examples/histogram.cc) counts the last digits of
the squares of 0 to 9999 into ten bins. The work of each part returns a histogram of its own, and the fold adds it, bin
by bin, into the histogram reduced so far:

```cpp
using Histogram = std::array<std::size_t, 10>;
```

```cpp
return execution.reduce_parts(kPartSize, numbers, Histogram{},
                              [](const std::size_t /*part*/, const std::span<const std::size_t> part_of_numbers)
{
    Histogram bins{};
    for (const std::size_t number : part_of_numbers)
    {
        const std::size_t digit = number * number % 10;
        DCHECK(digit < bins.size()) << "a last digit is below 10, not " << digit;
        ++bins[digit];
    }
    return bins;
}, [](Histogram reduced, const Histogram& bins_of_part)
{
    std::ranges::transform(reduced, bins_of_part, reduced.begin(), std::plus<>{});
    return reduced;
});
```

It prints, on the calling thread and on a pool of four threads:

```output
serial: 1000 2000 0 0 2000 1000 2000 0 0 2000
pool of 4 threads: 1000 2000 0 0 2000 1000 2000 0 0 2000
```

The bins are the part's own: the work makes them on its stack, fills them and returns them. That is how a piece gets
scratch space of its own: per part, made by the work of the part, never per thread. The library does not say which
thread runs which part, and keeps no slot per thread, since a result that depended on which thread ran a part would
not be the same on every execution; [Loops](loops.md#scratch-space-per-part) says more.

The fold is handed both values as rvalues, so it may take the first by value, change it and return it, as this one
does, and move nothing more than it must. A fold whose order matters, one that appends the parts' lists one after
another, gives the same result on every execution too: the order of the parts is fixed.

## Floating point

A sum of floating-point numbers depends on the order of its additions. A reduction by parts makes the same additions
in the same order on every execution, so its result is the same to the last bit, serial or on a pool of any size.
[`examples/every_execution.cc`](../../examples/every_execution.cc) sums 1 / k² for k up to 100000:

```cpp
return execution.reduce_parts(kPartSize, terms, 0.0,
                              [](const std::size_t /*part*/, const std::span<const double> part_of_terms)
{
    return std::accumulate(part_of_terms.begin(), part_of_terms.end(), 0.0);
}, std::plus<>{});
```

```output
serial: 1.6449240668982281
pool of 1 thread: 1.6449240668982281
pool of 2 threads: 1.6449240668982281
pool of 8 threads: 1.6449240668982281
a plain loop: 1.6449240668982423
```

The plain loop adds the same terms one after another, which is another order, and so another number in the last
digits. Neither is wrong; what a reduction by parts promises is that its number does not depend on where it ran. The
part size is part of the order: change it, and the last digits may change with it.
[The same result on every execution](determinism.md) says what else keeps a result fixed.

## Choosing the part size

The part size is the caller's, and it is a number of items, never a number of threads: the library never picks one.
On a pool each part is a piece of a loop, with [what a piece costs](../reference/api.md#what-a-loop-costs), an
addition of an atomic counter among it, so a part holds enough work to outweigh that, thousands of cheap items or a
few costly ones. A part size fixed in the code keeps the result fixed; one worked out from the
number of threads would make the result depend on the machine. [What the operations cost](../explanation/performance.md)
measures one column by items and by parts.

## A reduction written by hand

`reduce_parts` takes [one block](../reference/api.md#what-a-reduction-takes) before its loop, every call that has a
part. Where a reduction runs often on
columns of one size, the loop over parts written by hand keeps its places from one call to the next and allocates
nothing: each part reduces its items into a place of its own, and the places are reduced after the loop, in the order
of the parts. From [`examples/columns.cc`](../../examples/columns.cc):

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

The places are sized from a `Partition` of the same length and part size, so there is one per part. Each part writes
its place once here. A part that writes its place many times, item by item, writes beside the places of other parts
on other threads; such places stand on lines of the cache of their own, as
[Keeping threads off each other's lines](cache-lines.md) shows.

## Work that can fail

There are no exceptions to carry a failure out of a loop, and none may pass through one. Work that can fail records
its failure where it records its result, and the loop ends as every loop does, once every piece has returned.
[`examples/failures.cc`](../../examples/failures.cc) reads lines of text into numbers, each into a
`std::expected<std::uint64_t, ReadError>` beside it, and then reduces them; the value of a part counts its errors
beside its sum:

```cpp
Total total;
for (const Read& number : part_of_numbers)
{
    if (number.has_value())
    {
        total.sum += *number;
    }
    else
    {
        ++total.errors;
    }
}
return total;
```

```output
the numbers sum to 55, and 2 lines cannot be read
```

A part's value can as well be a `std::expected` of its own, and the fold keep the first error in the order of the
parts, which is then the same on every execution.

## An empty column

A reduction over an empty column has no part: it takes nothing, calls neither the work nor the fold, and returns the
initial value. From the same example:

```output
no lines: the sum is 0, and 0 lines cannot be read
```

## Calls

| call | what |
|---|---|
| `execution.reduce_parts(part_size, columns..., initial, part_work, fold)` | `part_work(part, items...)` per part, then `fold(reduced, value)` over the parts' values in their order from `initial`; returns the value |
| `execution.for_each_part(part_size, columns..., work)` | `work(part, items...)` per part, for a reduction written by hand |
| `exelix::Partition(count, part_size).part_count()` | how many parts, and so how many places a reduction by hand needs |

`reduce_parts` takes [one block of slots](../reference/api.md#what-a-reduction-takes) before its loop and nothing in
it; `for_each_part` allocates nothing. Both take the pool's lock as any loop does. The concepts are
`PartReduction` and `ColumnsThenPartReduction`, in `exelix/parallel/column.h`.
