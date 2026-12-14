#ifndef RJK_DUCK_UTILS_HPP
#define RJK_DUCK_UTILS_HPP

#include "detail/fixed_string.hpp"
#include "detail/meta_util.hpp"
#include "detail/flag_enum.hpp"
#include "detail/flag.hpp"

#include <cstddef>
#include <optional>

namespace rjk {

namespace detail {
template <typename... Traits>
concept valid_trait_set = [] consteval {
    const auto traits = sorted({^^Traits...});
    for (std::size_t i{1}; i < traits.size(); ++i) {
        if (decay(traits[i - 1]) == decay(traits[i])) {
            return false;
        }
    }
    return true;
}();

template <typename T>
concept function_signature = std::is_function_v<T>;

using enum std::meta::operators;

template <typename E, bool Enumerable = std::meta::is_enumerable_type(^^E)>
    requires std::is_enum_v<E>
constexpr std::string_view enum_to_string(E value) {
    if constexpr (Enumerable) {
        template for (constexpr auto e : std::define_static_array(std::meta::enumerators_of(^^E))) {
            if (value == [:e:]) {
                return std::meta::identifier_of(e);
            }
        }
    } else {
        return "<unnamed>";
    }
}
} // namespace detail

template <typename Func>
concept meta_predicate = std::invocable<Func, std::meta::info> &&
                         std::same_as<std::invoke_result_t<Func, std::meta::info>, bool>;

// Models a trait based on the type's public interface and the provided predicate.
template <typename T,
          meta_predicate auto Predicate = [](std::meta::info) consteval { return true; }>
struct like {};

template <meta_predicate auto... Predicates>
constexpr inline auto all_of =
    [](std::meta::info member) { return (std::invoke(Predicates, member) && ...); };

template <meta_predicate auto... Predicates>
constexpr inline auto any_of =
    [](std::meta::info member) { return (std::invoke(Predicates, member) || ...); };

template <meta_predicate auto... Predicates>
constexpr inline auto none_of =
    [](std::meta::info member) { return !(std::invoke(Predicates, member) || ...); };

template <detail::fixed_string... Whitelist>
constexpr inline auto include = [](std::meta::info member) {
    if (!has_identifier(member)) {
        return false;
    }
    const auto whitelist = std::array<detail::fixed_string, sizeof...(Whitelist)>{Whitelist...} |
                           std::views::transform([](auto str) { return std::string_view{str}; });
    return std::ranges::contains(whitelist, identifier_of(member));
};

template <detail::fixed_string... Blacklist>
constexpr inline auto exclude = [](std::meta::info member) {
    if (!has_identifier(member)) {
        return true;
    }

    const auto blacklist = std::array<detail::fixed_string, sizeof...(Blacklist)>{Blacklist...} |
                           std::views::transform([](auto str) { return std::string_view{str}; });
    return !std::ranges::contains(blacklist, identifier_of(member));
};

// Passed as a trait to rjk::duck to allow copying.
struct copyable {
    copyable(const copyable&) = default;
};

// Passed as a trait to rjk::duck, directly or as a base of another trait, to
// store the held type's std::type_info. get, get_if and typeid_of need it.
struct rtti {};

// The following are meant to be used as annotations.

// [[=rjk::right_side]] specifies that an operator function is being defined with self as the last
// argument.
constexpr inline detail::flag right_side{};

// [[=rjk::direct]] specifies that a function should be inlined.
constexpr inline detail::flag direct{};

namespace detail {
template <typename T>
concept is_like = (has_template_arguments(^^T) && template_of(^^T) == ^^like);
} // namespace detail

template <typename... Traits>
    requires detail::valid_trait_set<Traits...>
class duck;

template <typename... Traits>
    requires detail::valid_trait_set<Traits...>
class duck_view;

template <typename... Traits>
    requires detail::valid_trait_set<Traits...>
class duck_ptr;

// Allows users to add additional methods to existing types.
template <typename T, typename Trait>
struct impl {};

// Various rules for member function lookup.
// clang-format off
enum struct [[=detail::flag_enum]] lookup_rule {
    // clang-format on
    none = 0,
    strict = 1
};

// Options a trait sets for the ducks it's used in, declared as a static
// constexpr member of the trait under any name. An unset option doesn't
// conflict with another trait's.
struct options {
    std::optional<std::size_t> sbo_size{};
    std::optional<std::size_t> sbo_alignment{};
};

} // namespace rjk

#endif