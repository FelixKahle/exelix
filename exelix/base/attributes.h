// Copyright 2026 Felix Kahle
//
// Licensed under either of
//
// - Apache License, Version 2.0 (LICENSE-APACHE or http://www.apache.org/licenses/LICENSE-2.0)
// - MIT license (LICENSE-MIT or https://opensource.org/licenses/MIT)
//
// at your option. You may not use this file except in compliance with one of these licenses.
//
// Unless required by applicable law or agreed to in writing, software distributed under these licenses is
// distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the licenses for the specific language governing permissions and limitations under the licenses.
//
// SPDX-License-Identifier: MIT OR Apache-2.0

/// @file
/// The attributes, compiler hints and build conditions of exelix, each defined
/// once.
///
/// Every attribute the library uses that the language has no word for is a
/// macro of this file, and this file is the only one that names a compiler
/// extension or asks the preprocessor how the build was configured. A
/// compiler that lacks a word gets an empty definition, so the library builds
/// with it and is only slower or less checked there.
///
/// Each macro states a fact about the code it stands on. Where the fact is
/// one the compiler acts on (`EXELIX_RESTRICT`, `EXELIX_ASSUME`,
/// `EXELIX_UNREACHABLE`), a false one is undefined behaviour, so each use has
/// a comment beside it that names the invariant that proves it.
///
/// The file uses nothing of the library, and every other file may use it.

#ifndef EXELIX_BASE_ATTRIBUTES_H_8067891A_D44A_423A_989A_A27AC07B25C7
#define EXELIX_BASE_ATTRIBUTES_H_8067891A_D44A_423A_989A_A27AC07B25C7

// `std::unreachable`, in the expansion of `EXELIX_UNREACHABLE`.
#include <utility> // IWYU pragma: keep

// `DCHECK`, in the expansions of `EXELIX_ASSUME` and `EXELIX_UNREACHABLE`.
#include "absl/log/check.h" // IWYU pragma: keep

/// 1 where `DCHECK` checks its condition and 0 where it does not.
///
/// It is always defined, so it is asked with `#if EXELIX_ASSERTIONS_ON` and a
/// misspelling is an error. It follows the condition `DCHECK` itself goes by.
/// It guards what exists only for the checks: a test that a broken
/// precondition ends the program, a function called only inside a `DCHECK`.
/// It never guards a member, a parameter or a signature, so code built with
/// assertions links code built without.
#ifdef NDEBUG
#define EXELIX_ASSERTIONS_ON 0
#else
#define EXELIX_ASSERTIONS_ON 1
#endif

/// What this pointer points to is reached through this pointer alone for as
/// long as the pointer is in use.
///
/// It stands after the `*` of a pointer parameter or of a local pointer:
/// `double* EXELIX_RESTRICT sums`. It is never put on a pointer that comes
/// from a caller of the library, whose spans may overlap.
#if defined(__GNUC__) || defined(__clang__) || defined(_MSC_VER)
#define EXELIX_RESTRICT __restrict
#else
#define EXELIX_RESTRICT
#endif

/// This function is never inlined into a caller. It stands before the
/// declaration, with a comment that says why.
#if defined(__GNUC__) || defined(__clang__)
#define EXELIX_NOINLINE __attribute__((noinline))
#elif defined(_MSC_VER)
#define EXELIX_NOINLINE __declspec(noinline)
#else
#define EXELIX_NOINLINE
#endif

/// This function is inlined into every caller. It stands before the
/// declaration of a function that is `inline` or defined in its class, with a
/// comment that says why.
#if defined(__GNUC__) || defined(__clang__)
#define EXELIX_ALWAYS_INLINE __attribute__((always_inline))
#elif defined(_MSC_VER)
#define EXELIX_ALWAYS_INLINE [[msvc::forceinline]]
#else
#define EXELIX_ALWAYS_INLINE
#endif

/// This function is rarely called, as one that builds the message of a
/// failure is. It stands before the declaration.
#if defined(__GNUC__) || defined(__clang__)
#define EXELIX_COLD __attribute__((cold))
#else
#define EXELIX_COLD
#endif

/// This member takes no room of its own where its type is empty: a
/// projection or a comparison with no state, held by a class that also holds
/// data. It stands before the declaration of a data member.
///
/// The language has the word, `[[no_unique_address]]`, but one compiler takes
/// it only under its own name, so the library writes this macro and never the
/// attribute itself.
#if defined(_MSC_VER)
#define EXELIX_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#define EXELIX_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

/// The distance, in bytes, that keeps two things written by different threads off each other's lines of the
/// cache: the alignment and the size of a thing that stands on lines of its own.
///
/// It is chosen by the architecture the build targets, and by nothing else: not by the compiler, its version, its
/// tuning flags or whether assertions are on, so that every build for one architecture lays a type out alike. It
/// is not `std::hardware_destructive_interference_size`, whose value differs between compilers for one machine.
/// Where the table names no architecture it is 64. It is a value no smaller than the line of the cache of the
/// machines of the architecture; a larger one only costs room.
// x86-64: lines of 64 bytes, which the spatial prefetcher of Intel's processors since Sandy Bridge fetches in pairs.
#if defined(__x86_64__) || defined(_M_X64) || defined(_M_AMD64)
#define EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE 128
// 64-bit Arm, Arm64EC included: the large cores of a big.LITTLE design have lines of 128 bytes.
#elif defined(__aarch64__) || defined(_M_ARM64) || defined(_M_ARM64EC)
#define EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE 128
// 64-bit POWER: lines of 128 bytes.
#elif defined(__powerpc64__)
#define EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE 128
// s390x: lines of 256 bytes.
#elif defined(__s390x__)
#define EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE 256
// 32-bit Arm, MIPS of 32 and of 64 bits, and Hexagon: lines of 32 bytes.
#elif defined(__arm__) || defined(_M_ARM) || defined(__mips__) || defined(__hexagon__)
#define EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE 32
// m68k: lines of 16 bytes.
#elif defined(__m68k__)
#define EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE 16
// Every other architecture: 32-bit x86, RISC-V, WebAssembly and SPARC among them have lines of 64 bytes or fewer.
#else
#define EXELIX_DESTRUCTIVE_INTERFERENCE_SIZE 64
#endif

/// What the function returns must not outlive this parameter, or, after the
/// declarator of a member function, the object it is called on.
#if defined(__clang__)
#define EXELIX_LIFETIME_BOUND [[clang::lifetimebound]]
#else
#define EXELIX_LIFETIME_BOUND
#endif

/// This member is read and written only by a thread that holds the lock
/// `lock`. It stands after the name of a data member:
/// `std::size_t stepping_ EXELIX_GUARDED_BY(mutex_) = 0;`. The lock is of a
/// class marked `EXELIX_CAPABILITY`.
///
/// Clang refuses a read or a write of the member without the lock, where the
/// build asks it to check the locks; another compiler takes the macro as
/// nothing.
#if defined(__clang__)
#define EXELIX_GUARDED_BY(lock) __attribute__((guarded_by(lock)))
#else
#define EXELIX_GUARDED_BY(lock)
#endif

/// The caller of this function holds the lock `lock`, and holds it when the
/// function returns. It stands after the declarator of a member function:
/// `void exchange_while_due() EXELIX_REQUIRES(mutex_);`.
///
/// Clang refuses a call without the lock, and a return without it, where the
/// build asks it to check the locks; another compiler takes the macro as
/// nothing.
#if defined(__clang__)
#define EXELIX_REQUIRES(lock) __attribute__((exclusive_locks_required(lock)))
#else
#define EXELIX_REQUIRES(lock)
#endif

/// This class is a lock: a member may be guarded by an object of it, and a
/// function may take, release or need one. It stands between `class` and the
/// name, with the word the analysis calls the lock by:
/// `class EXELIX_CAPABILITY("mutex") Mutex`.
///
/// Clang reads the class as a lock where the build asks it to check the
/// locks; another compiler takes the macro as nothing.
#if defined(__clang__)
#define EXELIX_CAPABILITY(name) __attribute__((capability(name)))
#else
#define EXELIX_CAPABILITY(name)
#endif

/// This class holds a lock for as long as an object of it lives: its
/// constructor takes the lock, as `EXELIX_ACQUIRE` says, and its destructor
/// releases it. It stands between `class` and the name:
/// `class EXELIX_SCOPED_CAPABILITY MutexLock`.
///
/// Clang counts the lock held until the object's scope ends, where the build
/// asks it to check the locks; another compiler takes the macro as nothing.
#if defined(__clang__)
#define EXELIX_SCOPED_CAPABILITY __attribute__((scoped_lockable))
#else
#define EXELIX_SCOPED_CAPABILITY
#endif

/// This function takes the locks it names, and returns holding them; with no
/// argument, on a member function of a lock, the lock it is called on. It
/// stands after the declarator: `void lock() EXELIX_ACQUIRE();`.
///
/// Clang refuses a call that takes a lock the caller holds, where the build
/// asks it to check the locks; another compiler takes the macro as nothing.
#if defined(__clang__)
#define EXELIX_ACQUIRE(...) __attribute__((acquire_capability(__VA_ARGS__)))
#else
#define EXELIX_ACQUIRE(...)
#endif

/// This function releases the locks it names, which its caller holds; with no
/// argument, on a member function of a lock, the lock it is called on, and on
/// the destructor of a class marked `EXELIX_SCOPED_CAPABILITY`, the scope of
/// the object: a hold gives its lock back, and a release takes its lock again.
/// It stands after the declarator: `void unlock() EXELIX_RELEASE();`. On the
/// constructor of a class marked `EXELIX_SCOPED_CAPABILITY` it names the lock
/// that the object lets go of for its scope: `explicit MutexRelease(Mutex&
/// mutex) EXELIX_RELEASE(mutex);`.
///
/// Clang refuses a call that releases a lock the caller does not hold, where
/// the build asks it to check the locks; another compiler takes the macro as
/// nothing.
#if defined(__clang__)
#define EXELIX_RELEASE(...) __attribute__((release_capability(__VA_ARGS__)))
#else
#define EXELIX_RELEASE(...)
#endif

/// The caller of this function does not hold the locks it names, since the
/// function takes them itself. It stands after the declarator:
/// `void serve() EXELIX_EXCLUDES(mutex_);`.
///
/// Clang refuses a call made while one of the locks is held, where the build
/// asks it to check the locks; another compiler takes the macro as nothing.
#if defined(__clang__)
#define EXELIX_EXCLUDES(...) __attribute__((locks_excluded(__VA_ARGS__)))
#else
#define EXELIX_EXCLUDES(...)
#endif

/// The analysis of locks does not read the body of this function. It stands
/// before the declaration, with a comment that says why: in the body of a
/// lock itself, which takes and releases a lock of the standard library that
/// the analysis knows on one standard library and not on another, and in a
/// test that reads, without the lock, a member the lock guards at a point
/// where no other thread uses it.
/// What the function's own declaration says about locks is still held at
/// every call.
#if defined(__clang__)
#define EXELIX_NO_THREAD_SAFETY_ANALYSIS __attribute__((no_thread_safety_analysis))
#else
#define EXELIX_NO_THREAD_SAFETY_ANALYSIS
#endif

/// `condition` holds here: a build with assertions checks it, and a build
/// without them takes it as given.
///
/// @pre `condition` is true and has no side effect.
#if defined(__has_cpp_attribute) && __has_cpp_attribute(assume) >= 202207L
#define EXELIX_ASSUME(condition)                                                                                       \
    do                                                                                                                 \
    {                                                                                                                  \
        DCHECK(condition);                                                                                             \
        [[assume(condition)]];                                                                                         \
    }                                                                                                                  \
    while (false)
#else
#define EXELIX_ASSUME(condition) DCHECK(condition)
#endif

/// The value of `condition`, which is usually true.
#if defined(__GNUC__) || defined(__clang__)
#define EXELIX_PREDICT_TRUE(condition) (__builtin_expect(static_cast<bool>(condition), true))
#else
#define EXELIX_PREDICT_TRUE(condition) (static_cast<bool>(condition))
#endif

/// The value of `condition`, which is usually false.
#if defined(__GNUC__) || defined(__clang__)
#define EXELIX_PREDICT_FALSE(condition) (__builtin_expect(static_cast<bool>(condition), false))
#else
#define EXELIX_PREDICT_FALSE(condition) (static_cast<bool>(condition))
#endif

/// Control never comes here: a build with assertions ends the program where
/// it does, and a build without them takes it as given.
///
/// @pre No run reaches this statement.
#define EXELIX_UNREACHABLE()                                                                                           \
    do                                                                                                                 \
    {                                                                                                                  \
        DCHECK(false) << "reached a statement marked EXELIX_UNREACHABLE";                                              \
        std::unreachable();                                                                                            \
    }                                                                                                                  \
    while (false)

#endif // EXELIX_BASE_ATTRIBUTES_H_8067891A_D44A_423A_989A_A27AC07B25C7
