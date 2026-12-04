#include "factories.hpp"

#include <array>
#include <cstddef>
#include <utility>

namespace rjk_bench {

// 16 bytes fits every small buffer compared here; 64 bytes fits none of them.
template <Footprint F>
constexpr std::size_t DataSize = F == Footprint::Small ? 16 : 64;

template <int Kind, Footprint F>
struct Element {
    int data{};
    std::byte padding[DataSize<F> - sizeof(int)]{};

    auto getData() const -> int {
        return data * (Kind + 1) + Kind;
    }
};

template <int Kind, Footprint F>
struct VirtualElement final : ICounter {
    int data{};
    std::byte padding[DataSize<F> - sizeof(int)]{};

    explicit VirtualElement(int d) : data{d} { }

    auto getData() const -> int override {
        return data * (Kind + 1) + Kind;
    }
};

// Calls Make::make<Kind, F>(initial) for a runtime kind and footprint, through
// a table so every kind is instantiated.
template <typename Make>
static auto Dispatch(int kind, Footprint footprint, int initial) {
    using Result = decltype(Make::template make<0, Footprint::Small>(0));
    auto table = []<Footprint F>() {
        return []<int... Kinds>(std::integer_sequence<int, Kinds...>) {
            return std::array<Result (*)(int), MaxKinds>{&Make::template make<Kinds, F>...};
        }(std::make_integer_sequence<int, MaxKinds>{});
    };
    static constexpr auto small = table.template operator()<Footprint::Small>();
    static constexpr auto large = table.template operator()<Footprint::Large>();
    return (footprint == Footprint::Small ? small : large)[kind](initial);
}

struct MakeDuck {
    template <int K, Footprint F>
    static auto make(int initial) -> DuckCounter {
        return DuckCounter{std::in_place_type<Element<K, F>>, initial};
    }
};

struct MakeVirtual {
    template <int K, Footprint F>
    static auto make(int initial) -> std::unique_ptr<ICounter> {
        return std::make_unique<VirtualElement<K, F>>(initial);
    }
};

struct MakeAnyAny {
    template <int K, Footprint F>
    static auto make(int initial) -> AnyAnyCounter {
        return AnyAnyCounter{std::in_place_type<Element<K, F>>, initial};
    }
};

struct MakeProxy {
    template <int K, Footprint F>
    static auto make(int initial) -> ProxyCounter {
        return pro::make_proxy<CounterFacade, Element<K, F>>(initial);
    }
};

auto MakeDuckCounter(int kind, Footprint footprint, int initial) -> DuckCounter {
    return Dispatch<MakeDuck>(kind, footprint, initial);
}

auto MakeVirtualCounter(int kind, Footprint footprint, int initial) -> std::unique_ptr<ICounter> {
    return Dispatch<MakeVirtual>(kind, footprint, initial);
}

auto MakeAnyAnyCounter(int kind, Footprint footprint, int initial) -> AnyAnyCounter {
    return Dispatch<MakeAnyAny>(kind, footprint, initial);
}

auto MakeProxyCounter(int kind, Footprint footprint, int initial) -> ProxyCounter {
    return Dispatch<MakeProxy>(kind, footprint, initial);
}

}
