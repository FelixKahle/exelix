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

# The test of an example, `cmake -P` of this file: it runs the program and passes where the program exits with 0 and
# prints exactly what the file of its expected output holds. The test names, each with `-D`, `EXELIX_PROGRAM`, the
# program, and `EXELIX_EXPECTED`, the file of what it prints, `examples/<name>.output`.
#
# What the program prints is read from its standard output alone; what it writes to its standard error, as the message
# of a wrong answer, is shown where the test fails. The ends of lines are read as `\n` in both, so that a program that
# writes `\r\n` where the system's text streams do prints the same text.

foreach(variable EXELIX_PROGRAM EXELIX_EXPECTED)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR "the test of an example needs ${variable}")
    endif()
endforeach()

execute_process(
    COMMAND "${EXELIX_PROGRAM}"
    RESULT_VARIABLE result
    OUTPUT_VARIABLE printed
    ERROR_VARIABLE complained)
file(READ "${EXELIX_EXPECTED}" expected)
string(REPLACE "\r\n" "\n" printed "${printed}")
string(REPLACE "\r\n" "\n" expected "${expected}")

set(failures "")
if(NOT result EQUAL 0)
    string(APPEND failures "the program ended with ${result}\n")
endif()
if(NOT printed STREQUAL expected)
    string(APPEND failures "the program printed what ${EXELIX_EXPECTED} does not hold:\n${printed}"
        "-- instead of:\n${expected}")
endif()

if(failures)
    message(FATAL_ERROR "${failures}-- and wrote to its standard error:\n${complained}")
endif()
