<!-- What the change does and why, in plain prose. Link the issue it settles, if there is one. -->

## Checklist

See [docs/contributing.md](https://github.com/FelixKahle/exelix/blob/main/docs/contributing.md) for each of these in full.

- [ ] A test was written first and seen to fail because the change did not exist yet; a bug fix carries its test.
- [ ] `clang-debug` builds and its tests pass; `clang-thread` too where the change touches a lock, an atomic or what two
      threads share.
- [ ] The `lint` tree builds with no finding and `ctest --preset lint` passes.
- [ ] Every new file starts with the licence header; every template has a `requires` clause; every precondition is a
      `@pre` with its `DCHECK`; a new header has a guard with a hash of its own and stands in a file set.
- [ ] The sources are formatted with `clang-format -i`.
- [ ] A change of what a user sees changes its page under `docs/`, its program under `examples/` and `CHANGELOG.md`.
- [ ] Each new test was read against the code it covers and can fail where that code is wrong.
