#include "rjk/duck.hpp"

#include <gtest/gtest.h>

namespace rjk_test {
namespace access_test {

// ============================================================
// Shared trait and concrete types
// ============================================================

struct Named {
    auto name() const -> std::string;
};

struct Alpha {
    auto name() const -> std::string { return "alpha"; }
};

struct Beta {
    auto name() const -> std::string { return "beta"; }
};

struct NamedPerf {
    static constexpr rjk::options options{.sbo_size = 0};
};

using NamedDuck = rjk::duck<Named, rjk::rtti>;

TEST(DuckEmplace, ConstructsTheNewObjectInPlace) {
    NamedDuck d{Alpha{}};
    rjk::emplace<Beta>(d);
    EXPECT_EQ(d.name(), "beta");
}

TEST(DuckEmplace, ReturnsAReferenceToTheNewObject) {
    NamedDuck d{Alpha{}};
    auto& ref = rjk::emplace<Beta>(d);
    EXPECT_EQ(ref.name(), "beta");
}

TEST(DuckEmplace, ForwardsConstructorArguments) {
    struct Named2 {
        std::string label;

        explicit Named2(std::string s) : label(std::move(s)) {}

        auto name() const -> std::string { return label; }
    };

    NamedDuck d{Alpha{}};
    rjk::emplace<Named2>(d, "custom");
    EXPECT_EQ(d.name(), "custom");
}

TEST(DuckEmplace, ForwardsInitializerList) {
    struct FromList {
        int sum = 0;

        FromList(std::initializer_list<int> il) {
            for (int v : il)
                sum += v;
        }

        auto name() const -> std::string { return std::to_string(sum); }
    };

    NamedDuck d{Alpha{}};
    rjk::emplace<FromList>(d, {10, 20});
    EXPECT_EQ(d.name(), "30");
}

// emplace is only viable for non-const owning ducks, not const ducks or duck_view.
struct NamedFromList {
    NamedFromList(std::initializer_list<int>) {}

    auto name() const -> std::string { return "list"; }
};

template <typename D>
concept can_emplace = requires(D& d) { rjk::emplace<Beta>(d); };

template <typename D>
concept can_emplace_il = requires(D& d) { rjk::emplace<NamedFromList>(d, {1, 2}); };

static_assert(can_emplace<NamedDuck>);
static_assert(can_emplace_il<NamedDuck>);
static_assert(!can_emplace<const NamedDuck>);
static_assert(!can_emplace_il<const NamedDuck>);
static_assert(!can_emplace<rjk::duck_view<Named>>);
static_assert(!can_emplace<const rjk::duck_view<Named>>);
static_assert(!can_emplace_il<rjk::duck_view<Named>>);

TEST(DuckGet, LvalueSucceedsForTheHeldType) {
    NamedDuck x{Alpha{}};
    EXPECT_NO_THROW(rjk::get<Alpha>(x));
}

TEST(DuckGet, ConstLvalueSucceedsForTheHeldType) {
    const NamedDuck x{Alpha{}};
    EXPECT_NO_THROW(rjk::get<Alpha>(x));
}

TEST(DuckGet, RvalueSucceedsForTheHeldType) {
    NamedDuck x{Alpha{}};
    EXPECT_NO_THROW(rjk::get<Alpha>(std::move(x)));
}

TEST(DuckGet, ConstRvalueSucceedsForTheHeldType) {
    const NamedDuck x{Alpha{}};
    EXPECT_NO_THROW(rjk::get<Alpha>(std::move(x)));
}

TEST(DuckGet, LvalueThrowsOnTypeMismatch) {
    NamedDuck x{Alpha{}};
    EXPECT_THROW(rjk::get<Beta>(x), rjk::bad_duck_access);
}

TEST(DuckGet, RvalueThrowsOnTypeMismatch) {
    NamedDuck x{Alpha{}};
    EXPECT_THROW(rjk::get<Beta>(std::move(x)), rjk::bad_duck_access);
}

TEST(DuckGet, ConstRvalueThrowsOnTypeMismatch) {
    const NamedDuck x{Alpha{}};
    EXPECT_THROW(rjk::get<Beta>(std::move(x)), rjk::bad_duck_access);
}

TEST(DuckGetIf, ReturnsNonNullForTheHeldType) {
    NamedDuck x{Alpha{}};
    EXPECT_NE(rjk::get_if<Alpha>(&x), nullptr);
}

TEST(DuckGetIf, ReturnsNullOnTypeMismatch) {
    NamedDuck x{Alpha{}};
    EXPECT_EQ(rjk::get_if<Beta>(&x), nullptr);
}

TEST(DuckGetIf, RespectsConstness) {
    const NamedDuck x{Alpha{}};
    EXPECT_NE(rjk::get_if<Alpha>(&x), nullptr);
    EXPECT_EQ(rjk::get_if<Beta>(&x), nullptr);
}

TEST(DuckQualifiers, ConstMethod) {
    struct WithConst {
        int value = 42;
        auto doSmth() const -> int { return value; }
    };

    struct DoSmth {
        int doSmth() const;
    };

    rjk::duck<DoSmth> d{WithConst{}};
    EXPECT_EQ(d.doSmth(), 42);
}

TEST(DuckQualifiers, ConstMethodOnConstDuck) {
    struct WithConst {
        int value = 42;
        auto doSmth() const -> int { return value; }
    };

    struct DoSmth {
        int doSmth() const;
    };

    const rjk::duck<DoSmth> d{WithConst{}};
    EXPECT_EQ(d.doSmth(), 42);
}

TEST(DuckQualifiers, LvalueRefQualifiedMethod) {
    struct WithLvalueRef {
        auto lvalue_fn() & -> int { return 1; }
    };

    struct Lvalue {
        auto lvalue_fn() & -> int;
    };

    rjk::duck<Lvalue> d{WithLvalueRef{}};
    EXPECT_EQ(d.lvalue_fn(), 1);
}

TEST(DuckQualifiers, RvalueRefQualifiedMethod) {
    struct WithRvalueRef {
        auto rvalue_fn() && -> int { return 2; }
    };

    struct Rvalue {
        auto rvalue_fn() && -> int;
    };

    rjk::duck<Rvalue> d{WithRvalueRef{}};
    EXPECT_EQ(std::move(d).rvalue_fn(), 2);
}

TEST(DuckQualifiers, LvalueReturningMethodIsAssignableThrough) {
    struct WithMutableRef {
        int x = 10;
        auto lvalue_ret() -> int& { return x; }
    };

    struct LvalueRet {
        auto lvalue_ret() -> int&;
    };

    rjk::duck<LvalueRet> d{WithMutableRef{}};
    EXPECT_EQ(d.lvalue_ret(), 10);
    d.lvalue_ret() = 5;
    EXPECT_EQ(d.lvalue_ret(), 5);
}

TEST(DuckQualifiers, NoexceptMethodPropagatesNoexcept) {
    struct NoexceptTrait {
        auto foo() noexcept -> int;
    };

    struct WithNoexcept {
        auto foo() noexcept -> int { return 10; }
    };

    rjk::duck<NoexceptTrait> d{WithNoexcept{}};
    EXPECT_EQ(d.foo(), 10);
    static_assert(noexcept(d.foo()));
}

TEST(DuckTypeId, BlankDuck) {
    struct T {};
    rjk::duck<rjk::rtti> d{T{}};
    EXPECT_EQ(rjk::typeid_of(d), typeid(T));
}

TEST(DuckTypeId, SwappedDuck) {
    struct A {
        auto foo() {}
    };
    struct B {
        auto foo() {}
    };

    struct Trait : rjk::rtti {
        auto foo() -> void;
    };

    rjk::duck<Trait> d{A{}};
    EXPECT_EQ(rjk::typeid_of(d), typeid(A));
    d = B{};
    EXPECT_EQ(rjk::typeid_of(d), typeid(B));

    rjk::duck_view<Trait> view{d};
    EXPECT_EQ(rjk::typeid_of(view), typeid(B));
    d = A{};
    EXPECT_EQ(rjk::typeid_of(d), typeid(A));
}

// get, get_if and typeid_of need rjk::rtti, listed or as a base of a trait.
template <typename Duck>
concept has_rtti_access = requires(Duck d) {
    rjk::get_if<Alpha>(&d);
    rjk::get<Alpha>(d);
    rjk::typeid_of(d);
};

struct NamedWithRtti : Named, rjk::rtti {};
struct IndirectRtti : NamedWithRtti {};

static_assert(has_rtti_access<rjk::duck<Named, rjk::rtti>>);
static_assert(has_rtti_access<rjk::duck<NamedWithRtti>>);
static_assert(has_rtti_access<rjk::duck<IndirectRtti>>);
static_assert(has_rtti_access<rjk::duck_view<const Named, const rjk::rtti>>);
static_assert(!has_rtti_access<rjk::duck<Named>>);
static_assert(!has_rtti_access<rjk::duck_view<const Named>>);

TEST(DuckRtti, InheritedFromATrait) {
    rjk::duck<IndirectRtti> d{Alpha{}};
    EXPECT_EQ(rjk::typeid_of(d), typeid(Alpha));
    EXPECT_NE(rjk::get_if<Alpha>(&d), nullptr);

    rjk::duck_view<const IndirectRtti> view{d};
    EXPECT_EQ(rjk::typeid_of(view), typeid(Alpha));
}

TEST(DuckRtti, ConstRttiIsTheSame) {
    rjk::duck<Named, rjk::rtti> d{Alpha{}};
    rjk::duck_view<const Named, const rjk::rtti> view{d};
    EXPECT_EQ(rjk::get_if<Alpha>(&view), rjk::get_if<Alpha>(&d));
    EXPECT_EQ(rjk::get_if<Beta>(&view), nullptr);
}

TEST(DuckRtti, ViewOfOnlyRtti) {
    rjk::duck<Named, rjk::rtti> d{Alpha{}};
    rjk::duck_view<rjk::rtti> view{d};
    EXPECT_EQ(rjk::get_if<Alpha>(&view), rjk::get_if<Alpha>(&d));
    EXPECT_EQ(rjk::typeid_of(view), typeid(Alpha));
}

TEST(DuckRtti, NarrowingDropsRtti) {
    static_assert(!has_rtti_access<rjk::duck_view<Named>>);

    rjk::duck<Named, rjk::rtti> d{Alpha{}};
    rjk::duck_view<Named> view{d};
    EXPECT_EQ(view.name(), "alpha");
}

TEST(DuckQualifiers, UnqualifiedTrait) {
    struct UnqualifiedTrait {
        auto foo() -> int;
    };

    struct QualifiedType {
        auto foo() & -> int { return 5; }
        auto foo() && -> int { return 10; }
    };

    // Duck will prefer the lvalue overload if the interface member is unqualified,
    // regardless of its own qualification.
    rjk::duck<UnqualifiedTrait> d{QualifiedType{}};
    EXPECT_EQ(d.foo(), 5);
    EXPECT_EQ(std::move(d).foo(), 5);
}

} // namespace access_test
} // namespace rjk_test
