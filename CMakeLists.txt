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

# exelix: where work runs, and how workers take turns, for C++23. A header-only library: the one target is
# `exelix::exelix`, an interface library that carries the headers under `exelix/`, the language standard, the
# threads of the system and what the headers use of Abseil.
#
# A project takes it by `add_subdirectory`, by `FetchContent`, or by `find_package(exelix CONFIG)` after an install.
# The tests, on where this is the top-level project, stand beside the files they test, as `exelix/<name>_test.cc`.
#
# Configure through the presets of `CMakePresets.json`. Each has a workflow that configures, builds and tests it,
# `cmake --workflow --preset <name>`; the preset `lint` reads every source with clang-tidy and runs the checks no
# compiler makes.

# 3.30: `FILE_SET HEADERS` with `VERIFY_INTERFACE_HEADER_SETS` (3.24), `EXCLUDE_FROM_ALL` and `SYSTEM` on a fetched
# dependency (3.28, 3.25), and the policies of a current CMake up to the newest this file was run with.
cmake_minimum_required(VERSION 3.30...4.5)

project(exelix
    VERSION 0.1.0
    DESCRIPTION "Where work runs, and how workers take turns, for C++23"
    LANGUAGES CXX)

if(PROJECT_SOURCE_DIR STREQUAL PROJECT_BINARY_DIR)
    message(FATAL_ERROR "exelix: build in a directory of its own, as the presets do: cmake --preset <name>")
endif()

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

option(EXELIX_BUILD_TESTS "Build the tests and register them with CTest" ${PROJECT_IS_TOP_LEVEL})
option(EXELIX_BUILD_EXAMPLES "Build the examples and run them as tests" ${PROJECT_IS_TOP_LEVEL})
option(EXELIX_BUILD_BENCHMARKS "Build the benchmarks and run each, small, as a test" ${PROJECT_IS_TOP_LEVEL})
option(EXELIX_INSTALL "Add the install rules of the library" ${PROJECT_IS_TOP_LEVEL})
option(EXELIX_SANITIZE
    "Build everything under AddressSanitizer, and exelix's own code under UndefinedBehaviorSanitizer" OFF)
option(EXELIX_SANITIZE_THREADS "Build everything under ThreadSanitizer" OFF)

if(EXELIX_SANITIZE AND EXELIX_SANITIZE_THREADS)
    message(FATAL_ERROR
        "exelix: AddressSanitizer and ThreadSanitizer do not share a build; set one of EXELIX_SANITIZE and "
        "EXELIX_SANITIZE_THREADS")
endif()

# The standard of everything this build compiles that does not set its own: Abseil's types depend on it, so the
# library and Abseil must agree. A project that takes exelix as a subdirectory sets its own.
if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_CXX_STANDARD 23)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    # No source of this project or of its dependencies imports a module, so none is scanned for imports, and CMake
    # builds no module of the standard library for them. With GCC that module is otherwise compiled with this
    # project's warnings, which its sources do not pass.
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
endif()

# A sanitizer that watches memory or threads is a flag of the whole build, set before the dependencies are fetched,
# so that Abseil is instrumented too. Under AddressSanitizer a container grown by code that does not keep the
# sanitizer's annotations and read by code that does is reported as an overflow that is not one. Under
# ThreadSanitizer an order that code the sanitizer does not see sets up is no order to it: what Abseil's checks and
# logging share between threads, ordered inside Abseil, would be reported as a race. UndefinedBehaviorSanitizer is
# exelix's own and is a flag of `exelix_development`.
if(CMAKE_CXX_COMPILER_ID STREQUAL "MSVC" AND (EXELIX_SANITIZE OR EXELIX_SANITIZE_THREADS))
    message(FATAL_ERROR
        "exelix: the sanitizers of this build are written for GCC and Clang; with Microsoft's compiler, set "
        "EXELIX_SANITIZE and EXELIX_SANITIZE_THREADS to OFF, as the presets `msvc-debug` and `msvc-release` do")
endif()
if(EXELIX_SANITIZE)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()
if(EXELIX_SANITIZE_THREADS)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif()

include(ExelixDependencies)
# What exelix's own programs are compiled with, and the compilers whose flags it knows, only where it builds programs
# of its own: a project that takes exelix as a subdirectory, with these off, gets no target it did not ask for, and
# may build with any compiler.
if(EXELIX_BUILD_TESTS OR EXELIX_BUILD_EXAMPLES OR EXELIX_BUILD_BENCHMARKS)
    include(ExelixDevelopment)
endif()
include(ExelixLint)

add_library(exelix INTERFACE)
add_library(exelix::exelix ALIAS exelix)

# The headers, in two sets, each in the order of its layers. A header that is listed in neither set is not installed
# and not verified to compile on its own.
#
# - `HEADERS`, the lent set: the map `exelix/exelix.h` and the headers of what it lends. This is the interface: what
#   a user includes and what the documentation of the interface is built from.
# - `implementation`, the private set: every other header a lent header includes. A template's body must reach the
#   compiler of a user, so they are installed beside the lent set; that they are a set of their own is what says
#   they are no interface.
#
# The headers under `exelix/testing/`, which only tests and benchmarks use, belong to neither set and are never
# installed.
target_sources(exelix INTERFACE
    FILE_SET HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}"
    FILES
        exelix/exelix.h
        exelix/base/cache_padded.h
        exelix/pool/thread_count.h
        exelix/pool/thread_pool.h
        exelix/parallel/column.h
        exelix/parallel/partition.h
        exelix/parallel/execution.h
        exelix/turns/worker_id.h
        exelix/turns/status.h
        exelix/turns/schedule.h
        exelix/turns/busy_turn_bound.h
        exelix/turns/opening.h
        exelix/turns/turn.h
        exelix/turns/workers.h
    FILE_SET implementation
    TYPE HEADERS
    BASE_DIRS "${PROJECT_SOURCE_DIR}"
    FILES
        exelix/base/attributes.h
        exelix/base/mutex.h
        exelix/base/printing.h
        exelix/container/bounded_queue.h
        exelix/turns/halt.h
        exelix/turns/seat.h
        exelix/turns/table.h
        exelix/turns/run.h
        exelix/turns/deterministic.h
        exelix/turns/opportunistic.h)

target_compile_features(exelix INTERFACE cxx_std_23)

# The threads of the system, which the pool starts and joins, and whose lock and condition variables the standard's
# mutex and condition variable are.
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

# The headers write the checks of the preconditions, with `absl::check`; the text a type prints as, with
# `absl::strings` and `absl::str_format`; the hash a type has, with `absl::hash`; and the reference to the work of a
# loop that the pool's threads call, with `absl::function_ref`. The lock of the pool and of a run of workers, and the
# waits under it, are the standard library's.
target_link_libraries(exelix INTERFACE
    absl::check absl::function_ref absl::hash absl::str_format absl::strings Threads::Threads)

# Each header of the two sets is compiled alone, by the target `all_verify_interface_header_sets`, with what a user
# of exelix compiles with: a header includes what it uses.
set_target_properties(exelix PROPERTIES VERIFY_INTERFACE_HEADER_SETS ON)

if(EXELIX_BUILD_TESTS OR EXELIX_BUILD_EXAMPLES OR EXELIX_BUILD_BENCHMARKS)
    enable_testing()
endif()

if(EXELIX_BUILD_TESTS)
    include(GoogleTest)

    # One test binary per tested file, named for its path: `exelix/base/attributes_test.cc` is the target
    # `exelix_base_attributes_test`.
    #
    # `ENVIRONMENT` names variables each of its tests runs with, as `NAME=value`.
    function(exelix_add_test source)
        cmake_parse_arguments(PARSE_ARGV 1 test "" "" "ENVIRONMENT")
        string(REGEX REPLACE "\\.cc$" "" name "${source}")
        string(REPLACE "/" "_" name "${name}")

        add_executable(${name} "${source}")
        # `absl::flat_hash_map`, so that a test can hold that a type that hashes is a key of Abseil's hash table.
        target_link_libraries(${name} PRIVATE exelix::exelix exelix_development absl::flat_hash_map GTest::gmock_main)
        # Without RTTI GoogleTest prints every type parameter as `<type>`; `NO_PRETTY_TYPES` names each instance of
        # a typed test by the name its suite's name generator gives instead.
        # Each test ends within 300 seconds, far above what any needs, so that a test, a death test or a thread that
        # hangs ends as a failed test.
        if(test_ENVIRONMENT)
            gtest_discover_tests(${name} DISCOVERY_MODE PRE_TEST NO_PRETTY_TYPES
                PROPERTIES TIMEOUT 300 ENVIRONMENT "${test_ENVIRONMENT}")
        else()
            gtest_discover_tests(${name} DISCOVERY_MODE PRE_TEST NO_PRETTY_TYPES PROPERTIES TIMEOUT 300)
        endif()
    endfunction()

    exelix_add_test(exelix/base/attributes_test.cc)
    exelix_add_test(exelix/base/mutex_test.cc)

    # What Clang's analysis of locks refuses, held by a test: a member that a `Mutex` guards read without the lock or
    # inside a release of it, a lock taken twice, a lock released that is not held, and a function that takes the lock
    # called with it held do not compile, and the reads beside them, made under the lock, do. The test compiles the
    # source alone, for its syntax and meaning, with this build's compiler, the flags of a target of exelix and the
    # analysis's messages as errors, and reads the messages, in `cmake/ExelixRefusedSource.cmake`: it runs no build
    # system, and no other tool reads the source. The object library is never built; it carries the include
    # directories, definitions and options a source of exelix is compiled with. GCC has no such analysis.
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        set(refused exelix_base_mutex_refused_read)
        add_library(${refused} OBJECT EXCLUDE_FROM_ALL exelix/base/mutex_refused_read.cc)
        target_link_libraries(${refused} PRIVATE exelix::exelix)

        if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
            set(refused_syntax_only /Zs)
        else()
            set(refused_syntax_only -fsyntax-only)
        endif()
        if(CMAKE_CXX_EXTENSIONS)
            set(refused_standard ${CMAKE_CXX23_EXTENSION_COMPILE_OPTION})
        else()
            set(refused_standard ${CMAKE_CXX23_STANDARD_COMPILE_OPTION})
        endif()
        separate_arguments(refused_flags NATIVE_COMMAND "${CMAKE_CXX_FLAGS}")
        set(refused_arguments ${refused_flags} ${refused_standard})
        if(CMAKE_SYSROOT)
            list(APPEND refused_arguments "${CMAKE_CXX_COMPILE_OPTIONS_SYSROOT}${CMAKE_SYSROOT}")
        endif()
        if(APPLE AND IS_ABSOLUTE "${CMAKE_OSX_SYSROOT}")
            list(APPEND refused_arguments ${CMAKE_CXX_SYSROOT_FLAG} "${CMAKE_OSX_SYSROOT}")
        endif()
        list(APPEND refused_arguments
            "$<LIST:TRANSFORM,$<REMOVE_DUPLICATES:$<TARGET_PROPERTY:${refused},INCLUDE_DIRECTORIES>>,PREPEND,-I>"
            "$<LIST:TRANSFORM,$<REMOVE_DUPLICATES:$<TARGET_PROPERTY:${refused},COMPILE_DEFINITIONS>>,PREPEND,-D>"
            "$<TARGET_PROPERTY:${refused},COMPILE_OPTIONS>"
            -Wthread-safety -Werror=thread-safety ${refused_syntax_only})

        add_test(NAME exelix_base_mutex_refused_read
            COMMAND "${CMAKE_COMMAND}"
                "-DEXELIX_COMPILER=${CMAKE_CXX_COMPILER}"
                "-DEXELIX_ARGUMENTS=$<JOIN:${refused_arguments},|>"
                "-DEXELIX_SOURCE=${PROJECT_SOURCE_DIR}/exelix/base/mutex_refused_read.cc"
                "-DEXELIX_REFUSALS=reading variable 'count_without_lock_' requires holding mutex 'mutex_'|reading variable 'count_inside_release_' requires holding mutex 'mutex_'|acquiring mutex 'mutex_' that is already held|releasing mutex 'mutex_' that was not held|cannot call function 'take_alone' while mutex 'mutex_' is held"
                "-DEXELIX_ACCEPTED=count_under_hold_|count_after_release_|count_in_wait_"
                -P "${PROJECT_SOURCE_DIR}/cmake/ExelixRefusedSource.cmake")
        set_tests_properties(exelix_base_mutex_refused_read PROPERTIES TIMEOUT 300)
    endif()
    exelix_add_test(exelix/base/standard_library_test.cc)
    exelix_add_test(exelix/base/printing_test.cc)
    exelix_add_test(exelix/base/cache_padded_test.cc)
    exelix_add_test(exelix/container/bounded_queue_test.cc)
    exelix_add_test(exelix/testing/bounded_wait_test.cc)
    # One test asks the system for 2^62 bytes and reads that it is refused. AddressSanitizer and ThreadSanitizer end
    # the program on such a request unless they are told to answer null, as the system does.
    exelix_add_test(exelix/testing/counting_new_test.cc
        ENVIRONMENT "ASAN_OPTIONS=allocator_may_return_null=1" "TSAN_OPTIONS=allocator_may_return_null=1")
    exelix_add_test(exelix/testing/scramble_test.cc)
    exelix_add_test(exelix/pool/thread_count_test.cc)
    exelix_add_test(exelix/pool/thread_pool_test.cc)
    exelix_add_test(exelix/parallel/column_test.cc)
    exelix_add_test(exelix/parallel/partition_test.cc)
    exelix_add_test(exelix/parallel/execution_test.cc)
    exelix_add_test(exelix/testing/executions_test.cc)
    exelix_add_test(exelix/turns/worker_id_test.cc)
    exelix_add_test(exelix/turns/status_test.cc)
    exelix_add_test(exelix/turns/schedule_test.cc)
    exelix_add_test(exelix/turns/busy_turn_bound_test.cc)
    exelix_add_test(exelix/turns/opening_test.cc)
    exelix_add_test(exelix/turns/halt_test.cc)
    exelix_add_test(exelix/turns/turn_test.cc)
    exelix_add_test(exelix/testing/scripted_workers_test.cc)
    exelix_add_test(exelix/turns/seat_test.cc)
    exelix_add_test(exelix/turns/table_test.cc)
    exelix_add_test(exelix/turns/run_test.cc)
    exelix_add_test(exelix/turns/deterministic_test.cc)
    exelix_add_test(exelix/turns/opportunistic_test.cc)
    exelix_add_test(exelix/turns/workers_test.cc)
    exelix_add_test(exelix/exelix_test.cc)
endif()

if(EXELIX_BUILD_EXAMPLES)
    # The examples of `examples/`, each a program run as a test; `examples/CMakeLists.txt` lists them.
    add_subdirectory(examples)
endif()

if(EXELIX_BUILD_BENCHMARKS)
    # The benchmarks of `benchmarks/`, each a program run small as a test; `benchmarks/CMakeLists.txt` lists them.
    add_subdirectory(benchmarks)
endif()

if(EXELIX_INSTALL)
    include(GNUInstallDirs)
    include(CMakePackageConfigHelpers)

    set(exelix_cmake_dir "${CMAKE_INSTALL_LIBDIR}/cmake/exelix")

    install(TARGETS exelix EXPORT exelix_targets FILE_SET HEADERS FILE_SET implementation)
    install(EXPORT exelix_targets
        FILE exelix-targets.cmake
        NAMESPACE exelix::
        DESTINATION "${exelix_cmake_dir}")

    configure_package_config_file(cmake/exelix-config.cmake.in exelix-config.cmake
        INSTALL_DESTINATION "${exelix_cmake_dir}")
    # While the major version is 0, a minor version may break the interface. The library is headers alone, so one
    # install serves every architecture.
    write_basic_package_version_file(exelix-config-version.cmake
        COMPATIBILITY SameMinorVersion
        ARCH_INDEPENDENT)
    install(FILES
        "${PROJECT_BINARY_DIR}/exelix-config.cmake"
        "${PROJECT_BINARY_DIR}/exelix-config-version.cmake"
        DESTINATION "${exelix_cmake_dir}")

    # The check that an installed exelix is found and used from outside the tree, as a test: this build is installed,
    # with Abseil beside it, into a prefix inside the build tree; a project of its own, written there, builds the
    # first example, `examples/first_loop.cc`, as a user of exelix would: it finds exelix with `find_package` against
    # that prefix alone, every other place `find_package` looks switched off, links `exelix::exelix` and nothing
    # else, and is compiled with none of this project's own flags. It is built and run. Where the build runs under a
    # sanitizer, its installed libraries hold the sanitizer's calls, so the consumer is compiled and linked with it
    # too. Nothing is written outside `install_check/` of the build tree.
    if(EXELIX_BUILD_TESTS OR EXELIX_BUILD_EXAMPLES)
        set(exelix_install_check "${PROJECT_BINARY_DIR}/install_check")
        if(EXELIX_SANITIZE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            # GCC compiles no Abseil hash table with these three checks on, as `exelix_development` says.
            set(exelix_consumer_flags
                "-fsanitize=address -fsanitize=undefined -fno-sanitize=null,nonnull-attribute,returns-nonnull-attribute")
        elseif(EXELIX_SANITIZE)
            set(exelix_consumer_flags "-fsanitize=address -fsanitize=undefined")
        elseif(EXELIX_SANITIZE_THREADS)
            set(exelix_consumer_flags "-fsanitize=thread")
        else()
            set(exelix_consumer_flags "")
        endif()
        # Without a sanitizer the consumer keeps the flags CMake starts a project with, which for clang-cl turn on
        # the exceptions Microsoft's standard library is written for.
        set(exelix_consumer_flag_arguments "")
        if(exelix_consumer_flags)
            set(exelix_consumer_flag_arguments
                "\"-DCMAKE_CXX_FLAGS=${exelix_consumer_flags}\" \"-DCMAKE_EXE_LINKER_FLAGS=${exelix_consumer_flags}\"")
        endif()
        # The consumer looks nowhere on the system, so it is told the tools of the build that CMake otherwise finds
        # on the path and that do not stand beside the compiler: with Microsoft's compiler, the tool that embeds a
        # manifest and the compiler of resources.
        set(exelix_consumer_tool_arguments "")
        foreach(tool CMAKE_MT CMAKE_RC_COMPILER)
            if(${tool})
                string(APPEND exelix_consumer_tool_arguments " \"-D${tool}=${${tool}}\"")
            endif()
        endforeach()
        file(CONFIGURE OUTPUT "${exelix_install_check}.cmake" @ONLY CONTENT [==[
# The check of exelix's install, written by exelix's configure and run as a test: `cmake -P` of this file.

# Runs `ARGN` as a step of the check named `step`, and ends the check where it fails.
function(exelix_check_step step)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "the install check failed to ${step} (${result}):
${output}")
    endif()
endfunction()

set(check "@exelix_install_check@")
file(REMOVE_RECURSE "${check}")
file(MAKE_DIRECTORY "${check}")

exelix_check_step("install exelix" "@CMAKE_COMMAND@" --install "@PROJECT_BINARY_DIR@" --prefix "${check}/prefix")
file(COPY "@PROJECT_SOURCE_DIR@/examples/first_loop.cc" DESTINATION "${check}/consumer")
file(WRITE "${check}/consumer/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.30)
project(first_loop LANGUAGES CXX)

find_package(exelix 0.1 CONFIG REQUIRED)

add_executable(first_loop first_loop.cc)
target_link_libraries(first_loop PRIVATE exelix::exelix)
]=])
exelix_check_step("configure the consumer" "@CMAKE_COMMAND@" -S "${check}/consumer" -B "${check}/build"
    -G "@CMAKE_GENERATOR@" "-DCMAKE_MAKE_PROGRAM=@CMAKE_MAKE_PROGRAM@" "-DCMAKE_BUILD_TYPE=@CMAKE_BUILD_TYPE@"
    "-DCMAKE_CXX_COMPILER=@CMAKE_CXX_COMPILER@" @exelix_consumer_flag_arguments@ @exelix_consumer_tool_arguments@
    "-DCMAKE_PREFIX_PATH=${check}/prefix"
    -DCMAKE_FIND_USE_CMAKE_ENVIRONMENT_PATH=OFF -DCMAKE_FIND_USE_CMAKE_SYSTEM_PATH=OFF
    -DCMAKE_FIND_USE_SYSTEM_ENVIRONMENT_PATH=OFF -DCMAKE_FIND_USE_PACKAGE_REGISTRY=OFF
    -DCMAKE_FIND_USE_SYSTEM_PACKAGE_REGISTRY=OFF -DCMAKE_FIND_USE_INSTALL_PREFIX=OFF)
exelix_check_step("build the consumer" "@CMAKE_COMMAND@" --build "${check}/build")
exelix_check_step("run the consumer" "${check}/build/first_loop")
# Every step passed: the check leaves nothing behind.
file(REMOVE_RECURSE "${check}")
]==])
        add_test(NAME exelix_install_check COMMAND "${CMAKE_COMMAND}" -P "${exelix_install_check}.cmake")
        # The install copies the libraries, and the consumer is compiled and linked: seconds, far within the limit.
        set_tests_properties(exelix_install_check PROPERTIES TIMEOUT 600)
    endif()
endif()

# The check that exelix taken as a subdirectory of another project, with its tests, examples and benchmarks off as a
# subdirectory has them, defines `exelix::exelix` and nothing of its own development, as a test: a project of its own,
# written inside the build tree, adds this source tree with `add_subdirectory` and is configured. Abseil is not
# fetched again: the consumer is pointed at the sources this build fetched. It is only configured, which is where a
# development setting would stop it or define a target it did not ask for. Nothing is written outside
# `subdirectory_check/` of the build tree.
if(PROJECT_IS_TOP_LEVEL AND (EXELIX_BUILD_TESTS OR EXELIX_BUILD_EXAMPLES) AND DEFINED absl_SOURCE_DIR)
    set(exelix_subdirectory_check "${PROJECT_BINARY_DIR}/subdirectory_check")
    file(CONFIGURE OUTPUT "${exelix_subdirectory_check}.cmake" @ONLY CONTENT [==[
# The check of exelix as a subdirectory, written by exelix's configure and run as a test: `cmake -P` of this file.

set(check "@exelix_subdirectory_check@")
file(REMOVE_RECURSE "${check}")
file(MAKE_DIRECTORY "${check}/consumer")
file(WRITE "${check}/consumer/CMakeLists.txt" [=[
cmake_minimum_required(VERSION 3.30)
project(consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory("@PROJECT_SOURCE_DIR@" exelix)

if(NOT TARGET exelix::exelix)
    message(FATAL_ERROR "exelix as a subdirectory defines no exelix::exelix")
endif()
foreach(target exelix_development GTest::gmock_main)
    if(TARGET ${target})
        message(FATAL_ERROR "exelix as a subdirectory defines ${target}, which its user did not ask for")
    endif()
endforeach()
]=])
execute_process(
    COMMAND "@CMAKE_COMMAND@" -S "${check}/consumer" -B "${check}/build" -G "@CMAKE_GENERATOR@"
        "-DCMAKE_MAKE_PROGRAM=@CMAKE_MAKE_PROGRAM@" "-DCMAKE_CXX_COMPILER=@CMAKE_CXX_COMPILER@"
        "-DFETCHCONTENT_SOURCE_DIR_ABSL=@absl_SOURCE_DIR@" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
        "-DFETCHCONTENT_BASE_DIR=${check}/dependencies"
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE output)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "the subdirectory check failed to configure the consumer (${result}):
${output}")
endif()
# The check passed: it leaves nothing behind.
file(REMOVE_RECURSE "${check}")
]==])
    add_test(NAME exelix_subdirectory_check COMMAND "${CMAKE_COMMAND}" -P "${exelix_subdirectory_check}.cmake")
    # A configure that fetches nothing: seconds, far within the limit.
    set_tests_properties(exelix_subdirectory_check PROPERTIES TIMEOUT 600)
endif()

# The checks of the sources that no compiler makes, as tests, where `EXELIX_BUILD_CHECKS` is on.
include(ExelixChecks)
