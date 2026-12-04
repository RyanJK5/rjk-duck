#include <benchmark/benchmark.h>
#include <rjk/duck.hpp>

#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

#include "factories.hpp"

namespace rjk_bench {

enum class Order : bool { Grouped, Shuffled };

// Grouped runs every element of one kind before the next, so the indirect
// branch is almost always predicted. Shuffled uses a fixed seed so each run
// sees the same sequence.
static auto MakeKinds(std::size_t size, int kindCount, Order order) -> std::vector<int> {
    std::vector<int> kinds(size);
    for (std::size_t i{}; i < size; ++i) {
        kinds[i] = static_cast<int>(i * kindCount / size);
    }
    if (order == Order::Shuffled) {
        std::mt19937 rng{12345};
        std::shuffle(kinds.begin(), kinds.end(), rng);
    }
    return kinds;
}

static auto Call(const auto& element) -> int {
    if constexpr (requires { element->getData(); }) {
        return element->getData();
    } else {
        return element.getData();
    }
}

template <auto Make>
static void BM_Iterate(benchmark::State& state) {
    auto size = static_cast<std::size_t>(state.range(0));
    auto order = static_cast<Order>(state.range(1));
    auto footprint = static_cast<Footprint>(state.range(2));
    auto kindCount = static_cast<int>(state.range(3));

    using Element = decltype(Make(0, footprint, 0));
    std::vector<Element> elements;
    elements.reserve(size);
    int i{};
    for (int kind : MakeKinds(size, kindCount, order)) {
        elements.push_back(Make(kind, footprint, i++));
    }

    for (auto _ : state) {
        benchmark::DoNotOptimize(elements);
        int sum{};
        for (const auto& element : elements) {
            sum += Call(element);
        }
        benchmark::DoNotOptimize(sum);
    }
    state.SetItemsProcessed(state.iterations() * static_cast<std::int64_t>(size));
}

static void Args(benchmark::internal::Benchmark* b) {
    b->ArgNames({"size", "shuffled", "large", "kinds"});
    for (int size : {1 << 10, 1 << 16}) {
        for (int large : {0, 1}) {
            for (int kinds : {1, 2, 4, 16, MaxKinds}) {
                // With one kind, shuffling changes nothing.
                for (int shuffled = 0; shuffled <= (kinds > 1); ++shuffled) {
                    b->Args({size, shuffled, large, kinds});
                }
            }
        }
    }
}

BENCHMARK_TEMPLATE(BM_Iterate, MakeDuckCounter)->Apply(Args);
BENCHMARK_TEMPLATE(BM_Iterate, MakeVirtualCounter)->Apply(Args);
BENCHMARK_TEMPLATE(BM_Iterate, MakeAnyAnyCounter)->Apply(Args);
BENCHMARK_TEMPLATE(BM_Iterate, MakeProxyCounter)->Apply(Args);

}

BENCHMARK_MAIN();
