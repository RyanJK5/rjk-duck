// error: Trait 'Other' member .*: static member functions are not allowed in a trait definition
#include "rjk/duck.hpp"

struct Other {
    static auto make() -> int;
    auto get() const -> int;
};

// A trait is only valid if the ducks in its signatures have valid traits.
struct Clonable {
    auto clone() const -> rjk::duck<Other>;
};

struct Impl {
    auto get() const -> int { return 1; }
    auto clone() const -> Impl { return *this; }
};

static_assert(rjk::satisfies<Impl, Clonable>);
