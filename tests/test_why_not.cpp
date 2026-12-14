#include "rjk/duck.hpp"

#include <concepts>
#include <string_view>
#include <type_traits>
#include <utility>

// At namespace scope, so the messages name the types plainly.
struct Drawable {
    auto draw() const -> void;
};
struct Sized {
    auto size() const noexcept -> int;
};
struct StrictlySized {
    static constexpr rjk::lookup_rule rule = rjk::lookup_rule::strict;
    auto size() const -> int;
};
struct Equatable {
    auto operator==(int) const -> bool;
};

struct Widget {
    auto draw() const -> void {}
};
struct MutableWidget {
    auto draw() -> void {}
};
struct Blank {};
struct LongSize {
    auto size() const -> long { return 0; }
};
struct IntSize {
    auto size() const -> int { return 0; }
};
struct ThrowingSize {
    auto size() const -> int { return 0; }
};
struct VoidSize {
    auto size() const noexcept -> void {}
};
struct SizeWithArg {
    auto size(int) const noexcept -> int { return 0; }
};
class PrivateDraw {
    auto draw() const -> void {}
};
struct MoveOnly {
    MoveOnly() = default;
    MoveOnly(MoveOnly&&) = default;
    auto draw() const -> void {}
};

// A satisfied type has no reason.
static_assert(rjk::satisfies<Widget, Drawable>);
static_assert(rjk::why_not<Widget, Drawable>.empty());

static_assert(rjk::why_not<MutableWidget, Drawable> ==
              "'MutableWidget' doesn't satisfy 'Drawable': 'draw' is not const");
static_assert(rjk::why_not<Blank, Drawable> ==
              "'Blank' doesn't satisfy 'Drawable': 'draw' is not a member");
static_assert(rjk::why_not<PrivateDraw, Drawable> ==
              "'PrivateDraw' doesn't satisfy 'Drawable': 'draw' is not public");
static_assert(rjk::why_not<int, Drawable> ==
              "'int' doesn't satisfy 'Drawable': 'draw' is not a member");
static_assert(rjk::why_not<ThrowingSize, Sized> ==
              "'ThrowingSize' doesn't satisfy 'Sized': 'size' is not noexcept");
static_assert(rjk::why_not<VoidSize, Sized> ==
              "'VoidSize' doesn't satisfy 'Sized': 'size' has an incompatible return type");
static_assert(rjk::why_not<SizeWithArg, Sized> ==
              "'SizeWithArg' doesn't satisfy 'Sized': 'size' can't be called with the trait's "
              "parameters");
static_assert(rjk::why_not<IntSize, StrictlySized>.empty());
static_assert(rjk::why_not<LongSize, StrictlySized> ==
              "'LongSize' doesn't satisfy 'StrictlySized': 'size' doesn't match exactly (required "
              "by lookup_rule::strict)");
static_assert(rjk::why_not<MoveOnly, Drawable, rjk::copyable> ==
              "'MoveOnly' doesn't satisfy 'rjk::copyable': not copy constructible");
static_assert(rjk::why_not<Widget, Equatable> ==
              "'Widget' doesn't satisfy 'Equatable': nothing matches 'bool "
              "Equatable::operator==(int) const'");

// The first unsatisfied trait is named.
static_assert(rjk::why_not<Widget, Drawable, Sized> ==
              "'Widget' doesn't satisfy 'Sized': 'size' is not a member");

// A duck can't be made from, or assigned, a type that doesn't satisfy its traits.
static_assert(std::constructible_from<rjk::duck<Drawable>, Widget>);
static_assert(!std::constructible_from<rjk::duck<Drawable>, MutableWidget>);
static_assert(std::constructible_from<rjk::duck<Drawable>, std::in_place_type_t<Widget>>);
static_assert(!std::constructible_from<rjk::duck<Drawable>, std::in_place_type_t<MutableWidget>>);
static_assert(std::is_assignable_v<rjk::duck<Drawable>&, Widget>);
static_assert(!std::is_assignable_v<rjk::duck<Drawable>&, MutableWidget>);
static_assert(std::constructible_from<rjk::duck_view<Drawable>, Widget&>);
static_assert(!std::constructible_from<rjk::duck_view<Drawable>, MutableWidget&>);

// Usable as a static_assert message.
static_assert(rjk::satisfies<Widget, Drawable>, rjk::why_not<Widget, Drawable>);
