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

# `EXELIX_LINT`: clang-tidy reads every source of exelix as it is compiled, with the checks of `.clang-tidy`, and a
# finding fails the build. A header is read through the sources that include it. Included after the dependencies
# are fetched and before the first target of exelix is made, so that the library, its tests, its examples and its
# benchmarks are read, and Abseil and GoogleTest are not.
#
# The preset `lint` sets it. A build tree lints only what it compiles, so a later build reads what changed and what
# includes it, and nothing else.

option(EXELIX_LINT "Run clang-tidy on every source of exelix as it is compiled; a finding fails the build" OFF)

if(EXELIX_LINT)
    # Homebrew keeps LLVM's tools off the path, in the directory named last.
    find_program(EXELIX_CLANG_TIDY
        NAMES clang-tidy
        PATHS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin
        DOC "The clang-tidy that reads exelix's sources where EXELIX_LINT is on"
        REQUIRED)
    set(CMAKE_CXX_CLANG_TIDY "${EXELIX_CLANG_TIDY};--quiet")
endif()
