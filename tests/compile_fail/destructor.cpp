// error: Trait 'Destructible' member .*: constructors and destructors are not allowed in a trait definition
#include "rjk/duck.hpp"

struct Destructible {
    ~Destructible();
    auto get() const -> int;
};

struct HasGet {
    auto get() const -> int { return 1; }
};

static_assert(rjk::satisfies<HasGet, Destructible>);
