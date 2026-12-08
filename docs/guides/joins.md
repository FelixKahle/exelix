# Joins

A join calls two or more sides, possibly at the same time, and returns when every side has returned. On the serial
execution the sides run in the order they are written. A side is called once, by one thread, so unlike the work of a
loop it may keep state of its own. The same object handed as two sides is called by two threads at a time.

## Sides that return a value

Where each side returns a value, the join returns them as a `std::tuple`, in the order of the sides, wherever the
sides ran, and the tuple is taken apart where it is received. From [`examples/join.cc`](../../examples/join.cc), three
sides that each return something else:

```cpp
const std::vector<std::uint64_t> primes = primes_between(0, 100);
const auto [least, greatest, sum] = execution.join(
    [&primes]
{
    return std::ranges::min(primes);
},
    [&primes]
{
    return std::ranges::max(primes);
}, [&primes]
{
    return std::accumulate(primes.begin(), primes.end(), std::uint64_t{0});
});
```

A value only needs to be movable: each is moved out of the slot its side put it in. A side that returns a reference is
refused; return a value or a pointer.

## Sides that return nothing

Sides that return nothing are joined the same way, and the join returns nothing. Each side writes what is its own:

```cpp
std::array<std::uint64_t, 10> squares{};
std::array<std::uint64_t, 10> cubes{};
execution.join(
    [&squares]
{
    std::uint64_t number = 1;
    for (std::uint64_t& square : squares)
    {
        square = number * number;
        ++number;
    }
}, [&cubes]
{
    std::uint64_t number = 1;
    for (std::uint64_t& cube : cubes)
    {
        cube = number * number * number;
        ++number;
    }
});
```

A join of sides that return nothing with sides that return a value is refused when it is compiled. Make every side
return a value, or join the sides that return nothing inside a side of their own.

## Splitting by halving

A join inside a side of a join runs on the same execution, so work splits itself by halving down to a size worth doing
alone. The thread that opens each inner join takes part in it, so no level waits for the pool:

```cpp
std::size_t count_primes(const exelix::Execution execution, const std::uint64_t first, const std::uint64_t end)
{
    if (end - first <= 500)
    {
        return primes_between(first, end).size();
    }

    const std::uint64_t middle = first + (end - first) / 2;
    const auto [low, high] = execution.join(
        [execution, first, middle]
    {
        return count_primes(execution, first, middle);
    }, [execution, middle, end]
    {
        return count_primes(execution, middle, end);
    });
    return low + high;
}
```

The halves depend on the range alone, so a result added up from them is the same on every execution. Each inner join
is a loop of the pool and takes its lock, so the size at which halving stops is the caller's to choose, well above the
cost of a lock.

## Calls

| call | returns |
|---|---|
| `execution.join(sides...)`, every side returning nothing | nothing |
| `execution.join(sides...)`, every side returning a value | `std::tuple` of the values, in the order of the sides |

A join takes two sides or more, and allocates nothing of its own.
