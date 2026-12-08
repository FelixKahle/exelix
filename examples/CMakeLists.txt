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

# The examples: complete small programs, each one file that a reader can copy, which between them use every type
# the library lends and every operation of an execution. Each checks its own answer, worked by hand in its file
# comment, and exits with 1 where the answer is not what the work must give, so that running it is a test; what it
# prints is held to the file of its expected output beside it. They are built and run with the tests, and never
# installed.
#
# An example is compiled with the project's own warnings as errors and without exceptions, as the tests are, and
# links `exelix::exelix` alone.

# Builds `examples/<name>.cc` as the program `exelix_example_<name>` and registers it as the test of that name, which
# fails where the program exits with anything but 0 or prints anything but what `examples/<name>.output` holds, byte
# for byte: what a page shows a program print is a run of lines of that file. Each
# example's work is small, and each run of workers carries a bound far above what it needs; the timeout is the bound
# on a program that hangs.
function(exelix_add_example name)
    set(target "exelix_example_${name}")
    add_executable(${target} "${name}.cc")
    target_link_libraries(${target} PRIVATE exelix::exelix exelix_development)
    add_test(NAME ${target}
        COMMAND "${CMAKE_COMMAND}" "-DEXELIX_PROGRAM=$<TARGET_FILE:${target}>"
            "-DEXELIX_EXPECTED=${CMAKE_CURRENT_SOURCE_DIR}/${name}.output"
            -P "${PROJECT_SOURCE_DIR}/cmake/ExelixExampleOutput.cmake")
    set_tests_properties(${target} PROPERTIES TIMEOUT 60)
endfunction()

exelix_add_example(first_loop)
exelix_add_example(columns)
exelix_add_example(histogram)
exelix_add_example(every_execution)
exelix_add_example(grid)
exelix_add_example(failures)
exelix_add_example(join)
exelix_add_example(race)
exelix_add_example(work_queue)
exelix_add_example(shared_best)
exelix_add_example(queens)
exelix_add_example(step_alone)
exelix_add_example(printing)
