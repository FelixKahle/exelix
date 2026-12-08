# Copyright 2026 Felix Kahle
#
# Licensed under either of
#
# - Apache License, Version 2.0 (LICENSE-APACHE or http://www.apache.org/licenses/LICENSE-2.0)
# - MIT license (LICENSE-MIT or https://opensource.org/licenses/MIT)
#
# at your option. You may not use this file except in compliance with one of these licenses.
#
# Unless required by applicable law or agreed to in writing, software distributed under these licenses is
# distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the licenses for the specific language governing permissions and limitations under the licenses.
#
# SPDX-License-Identifier: MIT OR Apache-2.0

# The benchmarks: programs that fix an amount of work and print what it cost, in time and in requests to the heap.
# They are no tests of speed: nothing fails on a number. Each is compiled with the project's own flags, as the
# tests are, and is never installed. The numbers that are recorded are those of a release build, read by hand:
#
#     cmake --build --preset clang-release --target exelix_benchmark_execution
#     build/clang-release/benchmarks/exelix_benchmark_execution
#
# Each is also run as a test, small, so that it is held to run and to check what it works out in every build.

# Builds `benchmarks/<name>.cc` as the program `exelix_benchmark_<name>` and registers it as the test of that name,
# run with `ARGN` as its arguments: the small amount of work of the test. The program replaces the global
# `operator new` by the counting one of the tests' own library, to read what its work asks of the heap.
function(exelix_add_benchmark name)
    set(target "exelix_benchmark_${name}")
    add_executable(${target} "${name}.cc")
    target_link_libraries(${target} PRIVATE exelix::exelix exelix_development)
    add_test(NAME ${target} COMMAND ${target} ${ARGN})
    set_tests_properties(${target} PROPERTIES TIMEOUT 120)
endfunction()

exelix_add_benchmark(execution 100)
