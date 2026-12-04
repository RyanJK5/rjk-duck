// error: Trait 'Trait' member .*: rjk::options and rjk::lookup_rule members must be declared static constexpr
#include "rjk/duck.hpp"

struct Trait {
    rjk::lookup_rule rule = rjk::lookup_rule::strict;
    auto foo(int) -> int;
};

struct T {
    auto foo(double) -> int;
};

static_assert(!rjk::satisfies<T, Trait>);
