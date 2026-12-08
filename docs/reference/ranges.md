# Ranges

Every sequence the library lends is a `std::ranges` range, held to the strongest concept its shape allows by a
`static_assert` beside it. A range marked borrowed keeps its iterators valid after the object it came from is gone.

| range | from | walks | concept | borrowed |
|---|---|---|---|---|
| `Partition::Indices` | `partition.indices(part)` | the indices of one part, in order | random access, sized | yes: an `std::ranges::iota_view` |
| the parts | `partition.parts()` | every part, as its `Indices` | random access, sized | no, but it holds a copy of the partition and outlives it |
| a part of a column | `partition.slice(column, part)` | the items of one part | contiguous, sized | yes: a `std::span` lent from the column |
| a part handed to work | `execution.for_each_part(...)` | the items of one part of each column | contiguous, sized | yes: a `std::span` lent from the column |
| a part handed to the work of a reduction | `execution.reduce_parts(...)` | the items of one part of each column | contiguous, sized | yes: a `std::span` lent from the column |

With Microsoft's standard library the iterators of `Partition::Indices` are iterators as C++20 defines them and not
as C++17 did, since that library counts the distance between two 64-bit indices in a type wider than any built-in
integer. A `for` over the range and every `std::ranges` algorithm take them; code that asks `std::iterator_traits`
for a C++17 input iterator, as GoogleMock's matchers of containers do, does not, and is handed a copy of the indices.

## What a loop takes

A loop takes columns, not ranges in general: a contiguous range with a size that is borrowed, `Column`. A
`std::vector&`, a `std::array&` and a `std::span` are columns; a `std::list`, a `std::views::iota` and a temporary
`std::vector` are not. A column is never copied: the loop takes a `std::span` of it, `ColumnSpan`. The states of a
run of workers are a column too, handed to `Workers::run`.

| concept or alias | what |
|---|---|
| `Column<Items>` | a contiguous, sized, borrowed range |
| `ColumnElement<Items>` | what a loop hands its work of a column: `double` of a `std::vector<double>&`, `const double` of a `const std::vector<double>&` |
| `ColumnSpan<Items>` | `std::span<ColumnElement<Items>>` |

## Inside the library

A run of workers makes its seats with `seats_of(states)`, a transform over an iota that makes each seat as it is read:
random access and sized. A seat is moved, never copied, and a run reads each one once. This range is not lent to a
user.
