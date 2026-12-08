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

# The dependencies of exelix, fetched as sources at a pinned version and built by this build with its compiler:
# Abseil, which the library's headers use, and GoogleTest, which the tests use. Everything comes through CMake: no
# `find_package` looks for a copy a package manager put on the machine, since a library built elsewhere may have
# been built with another standard library or another language standard, and Abseil's types depend on both.
#
# A project that already defines the targets, by its own `FetchContent` or `add_subdirectory` before it adds exelix,
# keeps its own: nothing is fetched twice.
#
# Each archive is pinned by its SHA-256. To move a version: change the version and the hash together, and run the
# five workflow presets.

include(FetchContent)

# exelix names Abseil in its link interface, so an install of exelix installs Abseil beside it, by Abseil's own
# install rules. A dependency fetched with `EXCLUDE_FROM_ALL` builds only what exelix uses and runs none of its
# install rules; one that is installed is built whole, so that every file its rules install exists. Where exelix is
# not installed, as a subdirectory of another project, nothing of its dependencies is built but what it uses.
if(EXELIX_INSTALL)
    set(exelix_installed_dependency "")
else()
    set(exelix_installed_dependency EXCLUDE_FROM_ALL)
endif()

if(NOT TARGET absl::check)
    # Abseil follows the standard this build sets, and adds its install rules so that an install of exelix can name
    # it as a dependency.
    set(ABSL_PROPAGATE_CXX_STD ON)
    set(ABSL_ENABLE_INSTALL ON)
    set(ABSL_BUILD_TESTING OFF)

    FetchContent_Declare(absl
        URL https://github.com/abseil/abseil-cpp/releases/download/20260817.0/abseil-cpp-20260817.0.tar.gz
        URL_HASH SHA256=f7e05179df39c45434cad433f5783840bb3788ef322976f9138bc6b72b3a107d
        ${exelix_installed_dependency}
        SYSTEM)
    FetchContent_MakeAvailable(absl)
endif()

if(EXELIX_BUILD_TESTS AND NOT TARGET GTest::gmock_main)
    set(INSTALL_GTEST OFF)
    set(BUILD_GMOCK ON)

    FetchContent_Declare(googletest
        URL https://github.com/google/googletest/releases/download/v1.18.0/googletest-1.18.0.tar.gz
        URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
        EXCLUDE_FROM_ALL
        SYSTEM)
    FetchContent_MakeAvailable(googletest)
endif()
