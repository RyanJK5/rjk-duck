#ifndef RJK_CANONICAL_TRAITS_HPP
#define RJK_CANONICAL_TRAITS_HPP

#include "detail/meta_util.hpp"
#include "detail/vtable_generator.hpp"
#include "detail/wrapper_generator.hpp"

namespace rjk::detail {

template <typename Derived, typename... Traits>
struct canonical_traits_impl {
    consteval { (report_trait_issue<Traits>(), ...); }

    using wrapper_gen = wrapper_generator<Derived, Traits...>;
    using wrapper = wrapper_gen::type;

    using vtable_gen_t = vtable_generator<Traits...>;
    using util = subsumption_utils<Derived, Traits...>;
};

consteval std::meta::info make_canonical_traits(std::meta::info derived) {
    auto traits = template_arguments_of(derived);

    std::ranges::sort(traits, [](auto a, auto b) { return std::is_lt(compare_meta_info(a, b)); });

    return substitute(^^canonical_traits_impl,
                      std::views::concat(std::views::single(derived), traits));
}

template <typename Duck>
using canonical_traits = [:make_canonical_traits(^^Duck):];

} // namespace rjk::detail

#endif
