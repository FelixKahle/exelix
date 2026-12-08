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

// Every type of the library that prints, printed three ways, and the two that hash, used as keys.
//
// A value prints by `absl::StrCat(value)`, by `std::format("{}", value)` and by `stream << value`, and the three
// give one text. The program prints a value of each type that prints, with the name of its type, and holds that
// each value's three texts are the one written beside it here. `std::format` takes the specification of a string, so
// a value can be padded and aligned as a string can.
//
// A worker's id and a bound on busy turns hash by `absl::Hash` and by `std::hash`, and the two give one hash. The
// program keeps a name for each of two workers in a `std::unordered_map` keyed by their ids, and looks one up.
//
// It shows the printing of `ThreadCount`, `Execution`, `Partition`, `WorkerId`, `BusyTurnBound`, `Opening`,
// `Schedule`, `Status` and `End`, and the hashing of `WorkerId` and `BusyTurnBound`.

#include <algorithm>
#include <array>
#include <format>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

#include "absl/hash/hash.h"
#include "absl/strings/str_cat.h"

#include "exelix/exelix.h"

namespace
{
    bool expect(const bool holds, const std::string_view what)
    {
        if (!holds)
        {
            std::cerr << "wrong answer: " << what << '\n';
        }
        return holds;
    }

    // Prints `value` beside the name of its type, and says whether it prints as `text` all three ways.
    template<typename Value>
        requires(std::formattable<Value, char>)
    bool prints_as(const std::string_view type, const Value& value, const std::string_view text)
    {
        const std::string by_str_cat = absl::StrCat(value);
        const std::string by_format = std::format("{}", value);
        std::ostringstream stream;
        stream << value;

        std::cout << std::format("{:<15}{}", type, value) << '\n';
        return by_str_cat == text && by_format == text && stream.str() == text;
    }
} // namespace

int main()
{
    exelix::ThreadPool pool(exelix::ThreadCount::of(4));
    const exelix::Execution on_pool = exelix::Execution::on(pool);

    const std::array<bool, 19> prints_alike{
        prints_as("ThreadCount", exelix::ThreadCount::of(8), "8 threads"),
        prints_as("ThreadCount", exelix::ThreadCount::one(), "1 thread"),
        prints_as("Execution", exelix::Execution::serial(), "serial"),
        prints_as("Execution", on_pool, "pool of 4 threads"),
        prints_as("Partition", exelix::Partition(10, 3), "10 indices in parts of 3"),
        prints_as("WorkerId", exelix::WorkerId{3}, "worker 3"),
        prints_as("BusyTurnBound", exelix::BusyTurnBound::of(20), "20 busy turns"),
        prints_as("BusyTurnBound", exelix::BusyTurnBound::of(1), "1 busy turn"),
        prints_as("Opening", exelix::Opening::kStep, "step"),
        prints_as("Opening", exelix::Opening::kExchange, "exchange"),
        prints_as("Schedule", exelix::Schedule::kDeterministic, "deterministic"),
        prints_as("Schedule", exelix::Schedule::kOpportunistic, "opportunistic"),
        prints_as("Status", exelix::Status::kBusy, "busy"),
        prints_as("Status", exelix::Status::kRouse, "rouse"),
        prints_as("Status", exelix::Status::kIdle, "idle"),
        prints_as("Status", exelix::Status::kStop, "stop"),
        prints_as("End", exelix::End::kStopped, "stopped"),
        prints_as("End", exelix::End::kExhausted, "exhausted"),
        prints_as("End", exelix::End::kBoundPassed, "bound passed"),
    };

    const std::string padded = std::format("[{:^21}]", on_pool);
    std::cout << padded << '\n';

    const std::unordered_map<exelix::WorkerId, std::string_view> names{
        {exelix::WorkerId{0}, "the searcher"},
        {exelix::WorkerId{1}, "the reporter"},
    };
    const exelix::WorkerId reporter{1};
    const auto found = names.find(reporter);
    if (found != names.end())
    {
        std::cout << reporter << " is " << found->second << '\n';
    }
    const bool hash_alike = absl::Hash<exelix::WorkerId>{}(reporter) == std::hash<exelix::WorkerId>{}(reporter);

    const std::unordered_set<exelix::BusyTurnBound> bounds{
        exelix::BusyTurnBound::of(20),
        exelix::BusyTurnBound::of(20),
        exelix::BusyTurnBound::of(1000),
    };

    const bool correct = expect(std::ranges::all_of(prints_alike, std::identity{}),
                                "each value prints as its text, by absl::StrCat, std::format and <<") &&
        expect(padded == "[  pool of 4 threads  ]", "std::format pads the text as it pads a string") &&
        expect(found != names.end() && found->second == "the reporter", "the id of worker 1 finds its name") &&
        expect(hash_alike, "absl::Hash and std::hash give one hash") &&
        expect(bounds.size() == 2, "two equal bounds are one key");
    return correct ? 0 : 1;
}
