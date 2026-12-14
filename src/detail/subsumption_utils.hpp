#ifndef RJK_SUBSUMPTION_UTILS_HPP
#define RJK_SUBSUMPTION_UTILS_HPP

#include <meta>

#include "detail/vtable_generator.hpp"
#include "duck_tags.hpp"
#include "remove_fn_qualifiers.hpp"

#include <algorithm>
#include <concepts>
#include <meta>
#include <type_traits>

namespace rjk::detail {

consteval static bool is_duck_view(std::meta::info type) {
    type = decay(type);
    return has_template_arguments(type) && is_type(type) && template_of(type) == ^^duck_view;
}

template <typename T, typename Duck>
concept valid_duck_and_type =
    (is_duck_type(^^Duck) &&
     extract<bool>(
         substitute(^^satisfies, std::views::concat(std::views::single(^^T),
                                                    template_arguments_of(decay(^^Duck))))));

// Whether one of Duck's traits is or derives from rjk::rtti.
consteval bool has_rtti(std::meta::info duck) {
    for (const auto trait : template_arguments_of(decay(duck))) {
        if (is_rtti_trait(trait)) {
            return true;
        }
    }
    return false;
}

template <duck_type SelfDuck, typename... Traits>
struct subsumption_utils {
    constexpr static std::array<std::meta::info, sizeof...(Traits)> traits{^^Traits...};

    using base_gen_t = [:make_vtable_generator(^^SelfDuck):];

    template <duck_type Duck>
    constexpr static bool is_permutation = [] consteval {
        constexpr auto duck_t = decay(^^Duck);

        if (duck_t == ^^SelfDuck) {
            return false;
        }

        using dest_gen = [:make_vtable_generator(duck_t):];
        return std::same_as<base_gen_t, dest_gen>;
    }();

    template <duck_type Duck>
    constexpr static bool can_convert_from = [] consteval {
        constexpr auto duck_t = decay(^^Duck);
        using dest_gen = [:make_vtable_generator(duck_t):];
        using const_dest_gen = [:make_vtable_generator(template_arguments_of(duck_t) |
                                                       std::views::transform(std::meta::add_const) |
                                                       std::ranges::to<std::vector>()):];

        if (duck_t == ^^SelfDuck) {
            return false;
        } else if (std::same_as<base_gen_t, dest_gen>) {
            return true;
        } else if (std::same_as<base_gen_t, const_dest_gen>) {
            return true;
        } else if constexpr (sizeof...(Traits) == 1UZ) {
            // A const trait accepts either constness; a mutable one needs a mutable source trait.
            constexpr static auto self_trait = traits[0UZ];
            return std::ranges::any_of(template_arguments_of(duck_t), [](auto t) {
                return is_const(self_trait) ? remove_const(t) == remove_const(self_trait)
                                            : t == self_trait;
            });
        } else {
            return false;
        }
    }();

    // The table a Duck's table converts to. A view of a duck takes the view
    // table inside the duck's owning table, so it never holds an owning table.
    template <typename Duck>
    constexpr static const auto* convert_from(const auto* table) noexcept {
        using src_gen = [:make_vtable_generator(decay(^^Duck)):];
        if constexpr (is_duck_container(^^Duck) && !is_duck_container(^^SelfDuck)) {
            return convert_table<src_gen>(&table->view);
        } else {
            return convert_table<src_gen>(table);
        }
    }

private:
    template <typename SrcGen>
    constexpr static const auto* convert_table(const auto* table) noexcept {
        using const_src_gen = [:make_vtable_generator(template_arguments_of(^^SrcGen) |
                                                      std::views::transform(std::meta::add_const) |
                                                      std::ranges::to<std::vector>()):];

        if constexpr (std::same_as<base_gen_t, SrcGen>) {
            return table;
        } else if constexpr (std::same_as<base_gen_t, const_src_gen>) {
            return SrcGen::to_const(table);
        } else if constexpr (sizeof...(Traits) == 1UZ) {
            return SrcGen::template convert<Traits...[0]>(table);
        } else {
            display_error("no conversion found", ^^SrcGen);
        }
    }
};
} // namespace rjk::detail

#endif
