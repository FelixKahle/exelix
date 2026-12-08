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

# `exelix_development`: what the project's own code is compiled with, and no user of the library is: its tests, its
# benchmarks and its programs, and through them every header of the library. The warnings as errors, no exceptions
# and no RTTI, the standard library's own checks in a build with assertions, and UndefinedBehaviorSanitizer where
# `EXELIX_SANITIZE` is on. It is linked privately and never installed. No dependency is compiled with it: Abseil and
# GoogleTest keep their own flags.

add_library(exelix_development INTERFACE)

# The warnings both drivers of Clang and GCC take under these names, beyond each driver's own set of the usual ones.
set(exelix_warnings
    -Wpedantic
    -Wconversion
    -Wsign-conversion
    -Wshadow
    -Wnon-virtual-dtor
    -Wold-style-cast
    -Wcast-align
    -Wimplicit-fallthrough
    -Wundef)

# Clang reads which lock guards a member and which lock a function needs held, as `EXELIX_GUARDED_BY` and
# `EXELIX_REQUIRES` say them, and refuses a read, a write or a call without that lock. GCC has no such analysis.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    list(APPEND exelix_warnings -Wthread-safety)
endif()

if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    # clang-cl, which builds for Microsoft's ABI against Microsoft's standard library, and takes that compiler's
    # options: `/W4` is Clang's `-Wall -Wextra`, where its `-Wall` would be every warning there is. Microsoft's
    # standard library throws unless `_HAS_EXCEPTIONS` is 0, which is what no exceptions is there.
    target_compile_options(exelix_development INTERFACE /W4 ${exelix_warnings} /WX /EHs-c- /GR-)
    target_compile_definitions(exelix_development INTERFACE _HAS_EXCEPTIONS=0)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(exelix_development INTERFACE
        -Wall -Wextra ${exelix_warnings} -Werror -fno-exceptions -fno-rtti)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    # Microsoft's own compiler, `cl`: its fourth level of warnings as errors, the standard without the compiler's
    # leniencies, the sources read as the UTF-8 they are, no exceptions and no RTTI. Three warnings are left out:
    # - C4324, a structure padded because of its alignment, which is what `CachePadded` is for;
    # - C4577, `noexcept` in a build without exceptions, where it promises what the build already holds;
    # - C4702, unreachable code, which the compiler reports from the code it generates, where it no longer knows
    #   that the template came from a header of a dependency: Abseil's hash tables, used by tests, would fail
    #   this build.
    target_compile_options(exelix_development INTERFACE
        /W4 /WX /permissive- /utf-8 /EHs-c- /GR- /wd4324 /wd4577 /wd4702)
    target_compile_definitions(exelix_development INTERFACE _HAS_EXCEPTIONS=0)
else()
    message(FATAL_ERROR
        "exelix: its own code is built with GCC, Clang, clang-cl or Microsoft's compiler; "
        "${CMAKE_CXX_COMPILER_ID} has no flags written here")
endif()

# The standard library checks its own preconditions (an index of a span, of a vector) wherever assertions are on:
# libc++, libstdc++ and Microsoft's, each by its own switch.
target_compile_definitions(exelix_development INTERFACE
    $<$<CONFIG:Debug>:_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG>
    $<$<CONFIG:Debug>:_GLIBCXX_ASSERTIONS>
    $<$<CONFIG:Debug>:_MSVC_STL_HARDENING=1>)

# AddressSanitizer is set for the whole build, in the top-level file. This is the part that is exelix's alone.
if(EXELIX_SANITIZE)
    set(exelix_undefined -fsanitize=undefined -fno-sanitize-recover=undefined)
    # GCC 16, with its checks of null pointers on, does not take the comparison of the address of a function
    # template with `nullptr` as a constant expression, which Abseil's hash tables need at compile time: with them
    # on, no `absl::flat_hash_map` compiles, and leaving out fewer than all three does not help. The three are left
    # out for GCC alone. What they check is then checked under Clang only: a member called through a null pointer, a
    # null pointer passed where a parameter is declared never null, and one returned where the result is. A null
    # pointer that is read or written is still reported under GCC, by AddressSanitizer.
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        list(APPEND exelix_undefined -fno-sanitize=null,nonnull-attribute,returns-nonnull-attribute)
    endif()
    target_compile_options(exelix_development INTERFACE ${exelix_undefined})
    target_link_options(exelix_development INTERFACE ${exelix_undefined})
endif()
