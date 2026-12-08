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
/// Numbers for tests that look random and are not: `scramble`.
///
/// A test that wants weights, a column of data or an amount of work that differs from worker to worker takes them
/// from `scramble`, so that every run of the test has the same data and no test reads a clock or a random device.
///
/// The file uses nothing of the library. Tests and benchmarks use it.

#ifndef EXELIX_TESTING_SCRAMBLE_H_4FFB1B09_D4DC_457F_ACC6_4E997EA22656
#define EXELIX_TESTING_SCRAMBLE_H_4FFB1B09_D4DC_457F_ACC6_4E997EA22656

#include <cstdint>

namespace exelix::testing
{
    /// A number that depends on every bit of `seed`: the output of the SplitMix64 generator whose state is `seed`.
    ///
    /// Consecutive seeds give numbers with no visible relation, and the same seed gives the same number on every
    /// machine.
    ///
    /// @param seed Any number.
    /// @return The scrambled number.
    [[nodiscard]] constexpr std::uint64_t scramble(const std::uint64_t seed)
    {
        constexpr std::uint64_t kGoldenStep = 0x9E3779B97F4A7C15ULL;
        constexpr std::uint64_t kFirstFactor = 0xBF58476D1CE4E5B9ULL;
        constexpr std::uint64_t kSecondFactor = 0x94D049BB133111EBULL;

        // Unsigned arithmetic wraps, which is what the generator is written with.
        std::uint64_t mixed = seed + kGoldenStep;
        mixed = (mixed ^ (mixed >> 30U)) * kFirstFactor;
        mixed = (mixed ^ (mixed >> 27U)) * kSecondFactor;
        return mixed ^ (mixed >> 31U);
    }
} // namespace exelix::testing

#endif // EXELIX_TESTING_SCRAMBLE_H_4FFB1B09_D4DC_457F_ACC6_4E997EA22656
