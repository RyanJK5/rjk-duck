#include "rjk/duck.hpp"
#include "allocators/fixtures.hpp"

#include <gtest/gtest.h>

namespace rjk_test {
namespace return_deduction_test {
TEST(ReturnDeduction, BasicIntIterator) {
    struct IntIterator : rjk::rtti {
        int& operator*();
        rjk::duck_view<IntIterator> operator++();
        rjk::duck_view<IntIterator> operator--();
    };

    std::vector data{5, 6, 7, 8};
    rjk::duck<IntIterator> it{data.begin()};
    ASSERT_EQ(*it, 5);
    ASSERT_EQ(*(++it), 6);
    ++it;
    auto view = ++it;
    ++view;
    ASSERT_EQ(rjk::get<std::vector<int>::iterator>(it), data.end());
}

TEST(ReturnDeduction, DataHolderIterator) {
    struct DataHolder {
        int getData() const;
        void setData(int data);
    };

    struct Foo {
        int data{};
        int getData() const { return data; }
        void setData(int d) { data = d; }
    };

    struct HolderIterator : rjk::rtti {
        rjk::duck_view<DataHolder> operator*();
        rjk::duck_view<HolderIterator> operator++();
        rjk::duck_view<HolderIterator> operator--();
    };

    std::vector data{Foo{5}, Foo{6}, Foo{7}, Foo{8}};
    rjk::duck<HolderIterator> it{data.begin()};
    ASSERT_EQ((*it).getData(), 5);
    ASSERT_EQ((*(++it)).getData(), 6);
    ++it;
    auto view = ++it;
    ++view;
    ASSERT_EQ(rjk::get<std::vector<Foo>::iterator>(it), data.end());
}

template <typename Trait>
struct Clonable {
    rjk::duck<Trait> clone() const;
};

TEST(ReturnDeduction, Clonable) {
    struct Fooable {
        int foo() const;
    };

    struct A {
        int foo() const { return 10; }
        A clone() const { return A{}; }
    };

    struct B {
        int foo() const { return 20; }
        B clone() const { return B{}; }
    };

    rjk::duck<Fooable, Clonable<Fooable>> d{A{}};
    EXPECT_EQ(d.foo(), 10);
    EXPECT_EQ(d.clone().foo(), 10);
    d = B{}.clone();
    EXPECT_EQ(d.foo(), 20);
    rjk::duck_view view{d};
    rjk::duck newDuck = view.clone();
    EXPECT_EQ(newDuck.foo(), 20);
}

TEST(ReturnDeduction, TakingXValue) {
    struct MyTrait : rjk::copyable {
        int foo() const;
        int bar();
    };

    struct DataHolder {
        rjk::duck_view<MyTrait> getData() &;
        rjk::duck<MyTrait> getData() const;
        rjk::duck<MyTrait> getData() &&;
    };

    struct A {
        int foo() const { return 10; }
        int bar() { return 20; }
    };

    struct B {
        A a{};

        A& getData() & { return a; }
        A getData() const& { return a; }

        A&& getData() && { return std::move(a); }
    };

    rjk::duck<DataHolder> d{B{}};
    const rjk::duck d3{std::move(d)};
    auto d4 = rjk::make_narrowed<const MyTrait>(d3.getData());

    EXPECT_EQ(d4.foo(), 10);
    // EXPECT_EQ(d4.bar(), 20);

    rjk::duck<DataHolder> d5{B{}};
    auto d6 = std::move(d5).getData();
    EXPECT_EQ(d6.foo(), 10);
    EXPECT_EQ(d6.bar(), 20);
}

template <typename Trait>
struct TraitIterator {
    rjk::duck_view<Trait> operator*() const;
    rjk::duck_ptr<Trait> operator->() const;

    rjk::duck_view<TraitIterator> operator++();
    rjk::duck_view<TraitIterator> operator--();
};

TEST(ReturnDeduction, FullIterator) {
    struct Fooable {
        int foo() const;
        int bar();
    };

    struct Foo {
        int value{};
        int foo() const { return value; }
        int bar() { return value * 2; }
    };

    // TODO: The class templates must be instantiated before use, otherwise GCC emits
    // a circular dependency. Is this correct behavior or a bug?
    TraitIterator<Fooable>{};
    TraitIterator<const Fooable>{};

    std::vector data{Foo{1}, Foo{2}, Foo{3}, Foo{4}};
    rjk::duck<TraitIterator<Fooable>> it{data.begin()};
    EXPECT_EQ(it->foo(), 1);
    EXPECT_EQ((++it)->foo(), 2);

    it = data.end();
    EXPECT_EQ((*(--it)).foo(), 4);
    EXPECT_EQ(it->bar(), 8);

    const auto data2 = data;
    rjk::duck<TraitIterator<const Fooable>> it2{data2.begin()};
    EXPECT_EQ(it2->foo(), 1);
    it2 = --data2.end();
    EXPECT_EQ(it2->foo(), 4);
}

TEST(ReturnDeduction, VoidDiscardsResult) {
    struct Pushable {
        auto push(int) -> void;
        auto operator()(int) -> void;
    };

    struct Stack {
        int count{};
        [[nodiscard]] auto push(int) -> bool { return ++count > 0; }
        [[nodiscard]] auto operator()(int) -> int { return ++count; }
    };

    rjk::duck<Pushable, rjk::rtti> d{Stack{}};
    d.push(1);
    d(2);
    EXPECT_EQ(rjk::get<Stack>(d).count, 2);
}

TEST(ReturnDeduction, Noexcept) {
    // Constructing a duck during constant evaluation allocates, so it's only
    // noexcept with an allocator whose allocate is.
    struct NoexceptTrait {
        using allocator_type = ConstexprAlloc<std::byte, true>;
        rjk::duck<NoexceptTrait> clone() noexcept;
    };

    // TODO(#137): satisfiable with std::allocator too.
    struct StdAllocNoexceptTrait {
        rjk::duck<StdAllocNoexceptTrait> clone() noexcept;
    };

    struct NoexceptA {
        NoexceptA() noexcept = default;

        NoexceptA clone() noexcept { return {}; }
    };

    struct NoexceptB {
        NoexceptB() = default;
        NoexceptB(NoexceptB&&) noexcept(false) = default;
        NoexceptB& operator=(NoexceptB&&) noexcept(false) = default;

        NoexceptB clone() noexcept { return {}; }
    };

    static_assert(rjk::satisfies<NoexceptA, NoexceptTrait>);
    static_assert(!rjk::satisfies<NoexceptB, NoexceptTrait>);
    static_assert(!rjk::satisfies<NoexceptA, StdAllocNoexceptTrait>);
}

} // namespace return_deduction_test
} // namespace rjk_test
