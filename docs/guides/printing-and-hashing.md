# Printing and hashing

Every value of the library that a program would want to see prints as a short text: an execution as
`pool of 8 threads`, a worker's id as `worker 3`, how a run ended as `bound passed`. A worker's id and a bound on busy
turns also hash, so they can be keys of a hash table.

## Printing a value

A value prints three ways, and the three give one text:

```cpp
const std::string by_str_cat = absl::StrCat(value);
const std::string by_format = std::format("{}", value);
std::ostringstream stream;
stream << value;
```

`absl::StrCat` needs `absl/strings/str_cat.h`, which a target that links `exelix::exelix` can include: Abseil comes
with it. `std::format` needs `<format>`, and `<<` any stream. From
[`examples/printing.cc`](../../examples/printing.cc), which prints a value of each type that prints beside the name of
its type:

```output
ThreadCount    8 threads
ThreadCount    1 thread
Execution      serial
Execution      pool of 4 threads
Partition      10 indices in parts of 3
WorkerId       worker 3
BusyTurnBound  20 busy turns
BusyTurnBound  1 busy turn
Opening        step
Opening        exchange
Schedule       deterministic
Schedule       opportunistic
Status         busy
Status         rouse
Status         idle
Status         stop
End            stopped
End            exhausted
End            bound passed
```

A `ThreadPool` does not print: print `Execution::on(pool)`, or `pool.thread_count()`. A `CachePadded` value does not
print either; print the value it holds, `*padded`.

## Padding and aligning

`std::format` takes the specification of a string, so a value is padded and aligned as a string is:

```cpp
const std::string padded = std::format("[{:^21}]", on_pool);
```

```output
[  pool of 4 threads  ]
```

## Keys of a hash table

`WorkerId` and `BusyTurnBound` hash by `absl::Hash` and by `std::hash`, and the two give one hash. Either is a key of
a standard hash table as it is:

```cpp
const std::unordered_map<exelix::WorkerId, std::string_view> names{
    {exelix::WorkerId{0}, "the searcher"},
    {exelix::WorkerId{1}, "the reporter"},
};
const exelix::WorkerId reporter{1};
const auto found = names.find(reporter);
if (found != names.end())
{
    std::cout << reporter << " is " << found->second << '\n';
}
```

```output
worker 1 is the reporter
```

And of Abseil's hash tables, `absl::flat_hash_map` and its kin, which find the hash through `AbslHashValue`. A hash
of Abseil differs from one run of the program to the next, so a program that must give the same result on every run
does not walk a hash table in its order.

## In a type of your own

Each type that prints has a `friend` function `AbslStringify`, which is how Abseil's printing, `absl::StrCat`,
`absl::StrFormat("%v", ...)` and Abseil's logging, finds the text. A struct of your own that holds library values
prints them in its own `AbslStringify` with `absl::Format(&sink, "%v", value)`.

## Calls

| type | prints as | hashes |
|---|---|---|
| `ThreadCount` | `8 threads`, `1 thread` | no |
| `Execution` | `serial`, `pool of 8 threads` | no |
| `Partition` | `10 indices in parts of 3` | no |
| `WorkerId` | `worker 3` | `absl::Hash`, `std::hash` |
| `BusyTurnBound` | `20 busy turns`, `1 busy turn` | `absl::Hash`, `std::hash` |
| `Opening` | `step`, `exchange` | as an enum |
| `Schedule` | `deterministic`, `opportunistic` | as an enum |
| `Status` | `busy`, `rouse`, `idle`, `stop` | as an enum |
| `End` | `stopped`, `exhausted`, `bound passed` | as an enum |

Printing allocates the text it makes; nothing of the library prints on its own.
