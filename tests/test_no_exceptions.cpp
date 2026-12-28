// Built with -fno-exceptions, where an invalid trait makes satisfies false
// instead of a compile error.
#include "rjk/duck.hpp"

#include <gtest/gtest.h>

namespace rjk_test {
namespace no_exceptions_test {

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
static_assert(rjk::why_not<HasFoo, Fooable>.empty());
static_assert(rjk::why_not<int, Fooable>.ends_with("'foo' is not a member"));
static_assert(!rjk::trait<StaticFooable>);
static_assert(!rjk::satisfies<HasFoo, StaticFooable>);

TEST(NoExceptions, DucksWork) {
    rjk::duck<Fooable> d{HasFoo{}};
    EXPECT_EQ(d.foo(), 1);
}

} // namespace no_exceptions_test
} // namespace rjk_test
