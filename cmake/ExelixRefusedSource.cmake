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

# The check that a source is refused for what it means to be refused, and for nothing else: run as a test, as
# `cmake -P` of this file. It compiles the one source, for its syntax and its meaning alone, with the compiler and the
# flags the test names, and reads the compiler's messages. It runs no build system, so a test run in parallel with
# others reconfigures nothing, and it reads the compiler's own output, which no other tool's lines are mixed into.
#
# The test names, each with `-D`:
#
# - `EXELIX_COMPILER`, the compiler, and `EXELIX_ARGUMENTS`, its arguments before the source, separated by `|`;
# - `EXELIX_SOURCE`, the source;
# - `EXELIX_REFUSALS`, the messages the compiler must give, each a piece of text, separated by `|`;
# - `EXELIX_ACCEPTED`, the names no message may mention, those of what the source means to be taken, separated by `|`.
#
# The check passes where the compiler fails, gives every message of `EXELIX_REFUSALS`, and mentions no name of
# `EXELIX_ACCEPTED`.

foreach(variable EXELIX_COMPILER EXELIX_ARGUMENTS EXELIX_SOURCE EXELIX_REFUSALS EXELIX_ACCEPTED)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR "the check of a refused source needs ${variable}")
    endif()
endforeach()

string(REPLACE "|" ";" arguments "${EXELIX_ARGUMENTS}")
string(REPLACE "|" ";" refusals "${EXELIX_REFUSALS}")
string(REPLACE "|" ";" accepted "${EXELIX_ACCEPTED}")

execute_process(
    COMMAND "${EXELIX_COMPILER}" ${arguments} "${EXELIX_SOURCE}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE output
    ERROR_VARIABLE output)

set(failures "")
if(result EQUAL 0)
    string(APPEND failures "the compiler took the source\n")
endif()
foreach(refusal IN LISTS refusals)
    string(FIND "${output}" "${refusal}" place)
    if(place EQUAL -1)
        string(APPEND failures "the compiler did not refuse: ${refusal}\n")
    endif()
endforeach()
foreach(name IN LISTS accepted)
    string(FIND "${output}" "${name}" place)
    if(NOT place EQUAL -1)
        string(APPEND failures "the compiler refused what the source means to be taken: ${name}\n")
    endif()
endforeach()

if(failures)
    message(FATAL_ERROR "${failures}the compiler answered (${result}):\n${output}")
endif()
message(STATUS "the compiler refused what the source means to be refused, and nothing else")
