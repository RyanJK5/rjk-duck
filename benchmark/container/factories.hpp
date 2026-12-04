// The elements are built in a separate translation unit so the compiler can't
// see their concrete types while iterating.

#ifndef RJK_BENCH_CONTAINER_FACTORIES_HPP
#define RJK_BENCH_CONTAINER_FACTORIES_HPP

#include "rjk/duck.hpp"
#include <anyany/anyany.hpp>
#include <anyany/anyany_macro.hpp>
#include <memory>
#include <proxy/proxy.h>

namespace rjk_bench {

// Every element type has this many bytes of data, which decides whether it
// fits in a type's small buffer.
enum class Footprint : bool { Small, Large };

// Each kind in [0, MaxKinds) is a distinct concrete type with its own getData.
constexpr int MaxKinds = 64;

// Duck
struct Counter {
    auto getData() const -> int;
};

using DuckCounter = rjk::duck<Counter>;
auto MakeDuckCounter(int kind, Footprint footprint, int initial) -> DuckCounter;

// Virtual function
struct ICounter {
    virtual ~ICounter() = default;
    virtual auto getData() const -> int = 0;
};

auto MakeVirtualCounter(int kind, Footprint footprint, int initial) -> std::unique_ptr<ICounter>;

// AnyAny
anyany_method(getData, (const& self) requires(self.getData()) -> int);
// Movable, so it can be stored in a vector.
using AnyAnyCounter = aa::any_with<getData, aa::move>;

auto MakeAnyAnyCounter(int kind, Footprint footprint, int initial) -> AnyAnyCounter;

// Proxy
PRO_DEF_MEM_DISPATCH(MemGetData, getData);

struct CounterFacade : pro::facade_builder
    ::add_convention<MemGetData, int() const>
    ::build {};

using ProxyCounter = pro::proxy<CounterFacade>;
auto MakeProxyCounter(int kind, Footprint footprint, int initial) -> ProxyCounter;

}

#endif
