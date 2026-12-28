#include <gtest/gtest.h>
#include <array>
#include <numeric>
#include <vector>

#include "rjk/duck.hpp"

namespace rjk_test {
namespace subsumption_test {

// ============================================================
// Trait Definitions & Mock Objects
// ============================================================

struct Alpha : rjk::rtti {
    void setA(int v);
    int getA() const;
};
struct Beta : rjk::rtti {
    void setB(int v);
    int getB() const;
};
struct Gamma {
    void setG(int v);
    int getG() const;
};

struct ObjABG {
    int a = 0, b = 0, g = 0;
    void setA(int v) { a = v; }
    int getA() const { return a; }
    void setB(int v) { b = v; }
    int getB() const { return b; }
    void setG(int v) { g = v; }
    int getG() const { return g; }
};

// Free functions to verify implicit conversions
static int f_readA(rjk::duck_view<const Alpha> v) { return v.getA(); }

template <typename T>
static int f_template_read(rjk::duck_view<const T> v);
template <>
int f_template_read<Alpha>(rjk::duck_view<const Alpha> v) {
    return v.getA();
}
template <>
int f_template_read<Beta>(rjk::duck_view<const Beta> v) {
    return v.getB();
}

// ============================================================
// Rule 1 – Identity: D<Ts...> from D<Ts...>
// ============================================================
TEST(SubsumptionSuite, Rule1_Identity) {
    ObjABG obj{.a = 1, .b = 2};
    rjk::duck<Alpha, Beta> d{obj};

    // Copy-construction from matching duck
    rjk::duck_view<Alpha, Beta> view_from_duck{d};
    EXPECT_EQ(view_from_duck.getA(), 1);

    // Copy-construction/assignment from matching view (aliasing check)
    rjk::duck_view<Alpha, Beta> view_from_view{view_from_duck};
    view_from_view.setA(42);
    EXPECT_EQ(d.getA(), 42);
    EXPECT_EQ(view_from_duck.getA(), 42);
}

// ============================================================
// Rule 2 – All-const: D<const Ts...> from D<Ts...>
// ============================================================
TEST(SubsumptionSuite, Rule2_AllConst) {
    ObjABG obj{.a = 1, .b = 2};
    rjk::duck<Alpha, Beta> d{obj};
    rjk::duck_view<Alpha, Beta> wide_view{d};

    // Construction and implicit conversion from mutable/const anchors
    rjk::duck_view<const Alpha, const Beta> c_view{wide_view};
    EXPECT_EQ(c_view.getA(), 1);
    EXPECT_EQ(f_readA(d), 1); // Implicitly creates duck_view<const Alpha> from duck

    // Rebinding via assignment
    rjk::duck<Alpha, Beta> d2{ObjABG{.a = 9}};
    c_view = d2;
    EXPECT_EQ(c_view.getA(), 9);
}

// ============================================================
// Rule 3 – Single-trait extraction: D<T> from D<Ts...>
// ============================================================
TEST(SubsumptionSuite, Rule3_SingleTraitExtraction) {
    ObjABG obj{.a = 10, .b = 20, .g = 30};
    rjk::duck<Alpha, Beta, Gamma> d{obj};
    rjk::duck_view<Alpha, Beta, Gamma> wide{d};

    // Slice out the middle trait (Beta) from a 3-trait view and duck
    rjk::duck_view<Beta> narrow_from_view{wide};
    rjk::duck_view<Beta> narrow_from_duck{d};

    EXPECT_EQ(narrow_from_view.getB(), 20);
    EXPECT_EQ(narrow_from_duck.getB(), 20);

    // Mutation propagation & structural isolation
    narrow_from_view.setB(99);
    EXPECT_EQ(d.getB(), 99);
    EXPECT_EQ(wide.getA(), 10); // Siblings remain intact
}

// ============================================================
// Rule 4 – Single const-trait extraction: D<const T> from D<Ts...>
// ============================================================
TEST(SubsumptionSuite, Rule4_SingleConstTraitExtraction) {
    ObjABG obj{.a = 10, .b = 20};
    const rjk::duck<Alpha, Beta> const_d{obj};
    rjk::duck_view<const Alpha, const Beta> wide{const_d};

    // Extracting const views from mutable wide views and const containers
    rjk::duck_view<const Alpha> c_view_from_wide{wide};
    rjk::duck_view<const Beta> c_view_from_const_duck{const_d};

    EXPECT_EQ(c_view_from_wide.getA(), 10);
    EXPECT_EQ(c_view_from_const_duck.getB(), 20);
}

// ============================================================
// Every conversion from a duck to a view keeps the stored type
// ============================================================
struct OtherAB {
    void setA(int) {}
    int getA() const { return 0; }
    void setB(int) {}
    int getB() const { return 0; }
};

template <typename View>
static void expect_holds_obj(View view, const ObjABG* obj) {
    EXPECT_EQ(rjk::get_if<ObjABG>(&view), obj);
    EXPECT_EQ(rjk::get_if<OtherAB>(&view), nullptr);
    EXPECT_EQ(rjk::typeid_of(view), typeid(ObjABG));
}

template <typename View>
static void expect_empty(View view) {
    EXPECT_EQ(rjk::get_if<ObjABG>(&view), nullptr);
    EXPECT_EQ(rjk::typeid_of(view), typeid(void));
    EXPECT_FALSE(rjk::duck_ptr{view}.has_value());
}

TEST(SubsumptionSuite, ViewsOfDuckKeepType) {
    rjk::duck<Alpha, Beta> d{ObjABG{.a = 1, .b = 2}};
    const ObjABG* obj = rjk::get_if<ObjABG>(&d);
    ASSERT_NE(obj, nullptr);

    expect_holds_obj(rjk::duck_view<Alpha, Beta>{d}, obj);
    expect_holds_obj(rjk::duck_view<const Alpha, const Beta>{d}, obj);
    expect_holds_obj(rjk::duck_view<Beta>{d}, obj);
    expect_holds_obj(rjk::duck_view<const Beta>{d}, obj);

    rjk::duck<Alpha> single{ObjABG{.a = 3}};
    expect_holds_obj(rjk::duck_view<const Alpha>{single}, rjk::get_if<ObjABG>(&single));

    rjk::duck<Alpha, Beta> empty{ObjABG{}};
    auto sink = std::move(empty);
    ASSERT_TRUE(rjk::is_valueless(empty));

    expect_empty(rjk::duck_view<Alpha, Beta>{empty});
    expect_empty(rjk::duck_view<const Alpha, const Beta>{empty});
    expect_empty(rjk::duck_view<Beta>{empty});
    expect_empty(rjk::duck_view<const Beta>{empty});
}

// ============================================================
// Complex Combinatorics, Lifecycles & Heterogeneous Containers
// ============================================================
TEST(SubsumptionSuite, ArchitecturalEdgeCases) {
    ObjABG obj1{.a = 1, .b = 2}, obj2{.a = 100, .b = 200};
    rjk::duck<Alpha, Beta> d1{obj1}, d2{obj2};

    // 1. Rebinding Correctness (Ensure the old target object is isolated after rebind)
    rjk::duck_view<Alpha> target_view{d1};
    target_view = d2;
    target_view.setA(999);
    EXPECT_EQ(d1.getA(), 1);   // Unchanged
    EXPECT_EQ(d2.getA(), 999); // Mutated

    // 2. Transitivity (Multi-step subsumptions: Duck -> Wide View -> Narrow View -> Const Narrow
    // View)
    rjk::duck_view<const Alpha> transitive_view{rjk::duck_view<Alpha>{d2}};
    EXPECT_EQ(transitive_view.getA(), 999);

    // 3. Template Deduction with Concepts
    EXPECT_EQ(f_template_read<Alpha>(d2), 999);
    EXPECT_EQ(f_template_read<Beta>(d2), 200);

    // 4. Heterogeneous Pipeline (Using Rule 2, 3, and 4 variants in std containers)
    std::vector<rjk::duck_view<const Alpha>> heterogeneous_vec;
    heterogeneous_vec.emplace_back(obj1); // From concrete type
    heterogeneous_vec.emplace_back(d2);   // Subsumed from duck

    int total = std::accumulate(heterogeneous_vec.begin(), heterogeneous_vec.end(), 0,
                                [](int acc, const auto& view) { return acc + view.getA(); });
    EXPECT_EQ(total, 1 + 999);
}

// ============================================================
// make_narrowed Facility
// ============================================================

struct CopyableA : Alpha, rjk::copyable {};
struct CopyableB : Beta, rjk::copyable {};
struct CopyableG : Gamma, rjk::copyable {};

TEST(SubsumptionSuite, NarrowDuck_BasicFromDuck) {
    ObjABG obj{.a = 10, .b = 20, .g = 30};
    rjk::duck<CopyableA, CopyableB, CopyableG> wide{obj};

    auto a_duck = rjk::make_narrowed<CopyableA>(wide);
    auto b_duck = rjk::make_narrowed<CopyableB>(wide);
    auto g_duck = rjk::make_narrowed<CopyableG>(wide);

    EXPECT_EQ(a_duck.getA(), 10);
    EXPECT_EQ(b_duck.getB(), 20);
    EXPECT_EQ(g_duck.getG(), 30);

    a_duck.setA(50);
    b_duck.setB(50);
    g_duck.setG(50);
    EXPECT_EQ(wide.getA(), 10);
    EXPECT_EQ(wide.getB(), 20);
    EXPECT_EQ(wide.getG(), 30);
}

// clang-format off
struct BigBuffer { static constexpr rjk::options options{.sbo_size = 64}; };
// clang-format on

struct ObjA40 {
    std::array<char, 40> pad{};
    int a = 7;
    void setA(int v) { a = v; }
    int getA() const { return a; }
};

TEST(SubsumptionSuite, NarrowDuck_IntoSmallerBuffer) {
    static_assert(sizeof(ObjA40) > sizeof(void*) * 2 && sizeof(ObjA40) <= 64);

    rjk::duck<Alpha, BigBuffer> big{ObjA40{}};
    auto narrowed = rjk::make_narrowed<Alpha>(std::move(big));
    EXPECT_EQ(narrowed.getA(), 7);
    narrowed.setA(8);
    EXPECT_EQ(narrowed.getA(), 8);

    // Moving into a smaller buffer may allocate; matching buffers can't.
    static_assert(
        !noexcept(rjk::make_narrowed<Alpha>(std::declval<rjk::duck<Alpha, BigBuffer>>())));
    static_assert(noexcept(rjk::make_narrowed<Alpha>(std::declval<rjk::duck<Alpha, Beta>>())));
}

// ============================================================
// Negative / compile-time assertions
// ============================================================

TEST(SubsumptionSuite, NarrowDuck_StaticAssertions) {
    // These should all be well-formed type relationships
    static_assert(std::same_as<decltype(rjk::make_narrowed<CopyableA>(
                                   std::declval<rjk::duck<CopyableA, CopyableB>&>())),
                               rjk::duck<CopyableA>>);

    // make_narrowed from a matching single-trait duck is a no-op copy
    static_assert(
        std::same_as<decltype(rjk::make_narrowed<CopyableA>(std::declval<rjk::duck<CopyableA>&>())),
                     rjk::duck<CopyableA>>);
}

TEST(SubsumptionSuite, PermutationConversion) {
    rjk::duck<Alpha, Beta, Gamma> orig{ObjABG{1, 2, 3}};

    rjk::duck_view<Beta, Alpha, Gamma> view1{orig};
    EXPECT_EQ(orig.getA(), view1.getA());

    rjk::duck_view<Gamma, Beta, Alpha> view2{orig};
    EXPECT_EQ(orig.getB(), view2.getB());

    rjk::duck<Alpha, Gamma, Beta> duck2{std::move(orig)};
    EXPECT_EQ(3, duck2.getG());
}

} // namespace subsumption_test
} // namespace rjk_test
