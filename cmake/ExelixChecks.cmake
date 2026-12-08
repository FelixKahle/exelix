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

# `EXELIX_BUILD_CHECKS`: the checks of the repository that no compiler makes, each registered as a test with the
# label `exelix_check` and run from the root of the sources:
#
# - `exelix_check_format`: every C++ source is laid out as `.clang-format` lays it out;
# - `exelix_check_documentation`: Doxygen builds the reference from the headers, and a warning fails.
#
# They read the sources and not the build, so one build tree runs them: the preset `lint` sets the option, and
# `ctest --preset lint` runs them and nothing else. They need `clang-format` and `doxygen` on the path.

option(EXELIX_BUILD_CHECKS "Register the checks of the sources and of the documentation as tests" OFF)

if(EXELIX_BUILD_CHECKS)
    find_program(EXELIX_CLANG_FORMAT NAMES clang-format REQUIRED
        DOC "The clang-format that checks the layout of exelix's sources")
    find_program(EXELIX_DOXYGEN NAMES doxygen REQUIRED
        DOC "The Doxygen that builds the reference of exelix")

    enable_testing()

    # Every C++ source of the project, by its path from the root. A new file is seen at the next configure, which
    # the line that adds it to the build brings about.
    file(GLOB_RECURSE exelix_cpp_sources RELATIVE "${PROJECT_SOURCE_DIR}" CONFIGURE_DEPENDS
        "${PROJECT_SOURCE_DIR}/exelix/*.h" "${PROJECT_SOURCE_DIR}/exelix/*.cc"
        "${PROJECT_SOURCE_DIR}/examples/*.cc" "${PROJECT_SOURCE_DIR}/benchmarks/*.cc")

    add_test(NAME exelix_check_format
        COMMAND "${EXELIX_CLANG_FORMAT}" --dry-run -Werror ${exelix_cpp_sources}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
    add_test(NAME exelix_check_documentation
        COMMAND "${EXELIX_DOXYGEN}" docs/Doxyfile
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")

    set_tests_properties(exelix_check_format exelix_check_documentation
        PROPERTIES LABELS exelix_check TIMEOUT 600)

    # Checks that a working copy keeps for itself, registered with the same label where it has them.
    include("${CMAKE_CURRENT_LIST_DIR}/ExelixLocalChecks.cmake" OPTIONAL)
endif()
