// Built with -fno-exceptions, where an invalid trait makes satisfies false
// instead of a compile error.
#include "rjk/duck.hpp"

#include <gtest/gtest.h>

namespace rjk_test {
namespace {

struct Fooable {
    auto foo() const -> int;
};

struct StaticFooable {
    static auto foo() -> int;
};

struct HasFoo {
    auto foo() const -> int { return 1; }
};

static_assert(rjk::satisfies<HasFoo, Fooable>);
static_assert(!rjk::trait<StaticFooable>);
static_assert(!rjk::satisfies<HasFoo, StaticFooable>);

TEST(NoExceptions, DucksWork) {
    rjk::duck<Fooable> d{HasFoo{}};
    EXPECT_EQ(d.foo(), 1);
}

} // namespace
} // namespace rjk_test
