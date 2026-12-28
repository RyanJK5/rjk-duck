#ifndef RJK_DUCK_BEHAVIOR_BASE_HPP
#define RJK_DUCK_BEHAVIOR_BASE_HPP

#include "detail/duck_base.hpp"

#include <cassert>
#include <exception>

namespace rjk {
class bad_duck_access final : public std::exception {
public:
    constexpr explicit bad_duck_access(const char* str) : m_str(str) {}

    const char* what() const noexcept override { return m_str; }

private:
    const char* m_str;
};

namespace detail {
// duck_behavior_base holds all of the methods that grant duck its functionality,
// such as operator overloading and user-defined vtable functions. Both duck
// and duck_view inherit from this class to avoid code duplication.
template <typename Derived>
class duck_behavior_base : protected make_duck_base_t<Derived>,
                           public make_duck_base_t<Derived>::vtable_wrapper {
private:
    using duck_base_t = detail::make_duck_base_t<Derived>;

// most operators are generated as friends via generate_operators.py,
// since there is currently no way to easily reflect between std::meta::operators
// and the actual operator functions.
#include "generated/operator_friends.inl"

    // The following operators are special cases.

    // operator++/operator-- (postfix): explicitly use int as the second argument

    template <typename This>
        requires std::same_as<std::decay_t<This>, Derived> &&
                 requires(This lhs) { std::forward<This>(lhs)._rjk_lhs_op_plus_plus(0); }
    friend constexpr decltype(auto)
    operator++(This&& lhs, int) noexcept(noexcept(std::declval<This>()._rjk_lhs_op_plus_plus(0))) {
        return std::forward<This>(lhs)._rjk_lhs_op_plus_plus(0);
    }

    template <typename This>
        requires std::same_as<std::decay_t<This>, Derived> &&
                 requires(This lhs) { std::forward<This>(lhs)._rjk_lhs_op_minus_minus(0); }
    friend constexpr decltype(auto)
    operator--(This&& lhs,
               int) noexcept(noexcept(std::declval<This>()._rjk_lhs_op_minus_minus(0))) {
        return std::forward<This>(lhs)._rjk_lhs_op_minus_minus(0);
    }

public:
    // operator->: must be defined as member function.
    template <typename This>
        requires std::same_as<std::decay_t<This>, Derived> &&
                 requires(This operand) { std::forward<This>(operand)._rjk_unary_op_arrow(); }
                 constexpr decltype(auto) operator->(this This&& operand) noexcept(
                     noexcept(std::declval<This>()._rjk_unary_op_arrow())) {
        return std::forward<This>(operand)._rjk_unary_op_arrow();
    }

    // operator() / operator[]: can have an arbitrary number of arguments,
    // must be defined as member functions
    template <typename This, typename... Args>
        requires std::same_as<std::decay_t<This>, Derived> && requires(This operand, Args... args) {
            std::forward<This>(operand)._rjk_op_parentheses(std::forward<Args>(args)...);
        }
    constexpr decltype(auto) operator()(this This&& operand, Args&&... args) noexcept(
        noexcept(std::declval<This>()._rjk_op_parentheses(std::declval<Args>()...))) {
        return std::forward<This>(operand)._rjk_op_parentheses(std::forward<Args>(args)...);
    }

    template <typename This, typename... Args>
        requires std::same_as<std::decay_t<This>, Derived> && requires(This operand, Args... args) {
            std::forward<This>(operand)._rjk_op_square_brackets(std::forward<Args>(args)...);
        }
    constexpr decltype(auto) operator[](this This&& operand, Args&&... args) noexcept(
        noexcept(std::declval<This>()._rjk_op_square_brackets(std::declval<Args>()...))) {
        return std::forward<This>(operand)._rjk_op_square_brackets(std::forward<Args>(args)...);
    }
};

}; // namespace detail

namespace detail {
// The type get/get_if hand out: const T if the duck is const or is a view of
// const traits (its underlying pointer is then const void*). Underlying is
// passed in because object_address() is only accessible to get/get_if.
template <typename T, typename Duck, typename Underlying>
using duck_access_t = std::conditional_t<std::is_const_v<std::remove_reference_t<Duck>> ||
                                             std::is_const_v<std::remove_pointer_t<Underlying>>,
                                         const std::remove_const_t<T>, T>;
} // namespace detail

#ifdef __cpp_rtti
template <typename T, typename Duck>
    requires detail::valid_duck_and_type<T, Duck> && (detail::has_rtti(^^Duck))
constexpr auto* get_if(Duck* self) noexcept {
    assert(self != nullptr && "cannot pass nullptr into rjk::get_if");

    using held_type = std::remove_const_t<T>;
    using ret_type = detail::duck_access_t<T, Duck, decltype(self->object_address())>;

    if (!self->template has_type<held_type>()) {
        return static_cast<ret_type*>(nullptr);
    }

    // A duck's object may be in its buffer, so the address is laundered.
    return std::launder(static_cast<ret_type*>(self->object_address()));
}

template <typename T, typename Duck>
    requires detail::valid_duck_and_type<T, Duck> && (detail::has_rtti(^^Duck))
constexpr decltype(auto) get(Duck&& self) {
    constexpr static auto error_str = detail::static_string<T>(std::string{"duck does not hold '"} +
                                                               display_string_of(^^T) + "'");
    // Only used by an assert without exceptions.
    using held_type [[maybe_unused]] = std::remove_const_t<T>;
#ifdef __cpp_exceptions
    if (!self.template has_type<held_type>()) {
        throw bad_duck_access{error_str};
    }
#else
    assert(self.template has_type<held_type>() && error_str);
#endif

    using obj_type = detail::duck_access_t<T, Duck, decltype(self.object_address())>;

    return std::forward_like<Duck>(*std::launder(static_cast<obj_type*>(self.object_address())));
}

template <detail::duck_type Duck>
    requires(detail::has_rtti(^^Duck))
constexpr const std::type_info& typeid_of(const Duck& d) noexcept {
    return d.get_callable().type_id();
}
#endif

template <typename T, typename Duck>
    requires detail::valid_duck_and_type<T, Duck> && (!detail::has_rtti(^^Duck))
constexpr auto* get_if(Duck* self) noexcept = delete ("get_if requires rjk::rtti");

template <typename T, typename Duck>
    requires detail::valid_duck_and_type<T, Duck> && (!detail::has_rtti(^^Duck))
constexpr decltype(auto) get(Duck&& self) = delete ("get requires rjk::rtti");

template <detail::duck_type Duck>
    requires(!detail::has_rtti(^^Duck))
constexpr const std::type_info&
typeid_of(const Duck& d) noexcept = delete ("typeid_of requires rjk::rtti");

} // namespace rjk
#endif
