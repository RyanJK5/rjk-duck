#ifndef RJK_DUCK_BASE_HPP
#define RJK_DUCK_BASE_HPP

#include <meta>
#include <string>
#include <vector>

#include "duck_tags.hpp"
#include "meta_util.hpp"
#include "detail/vtable_generator.hpp"
#include "detail/vtable_caller.hpp"
#include "detail/vtable_fn_maker.hpp"
#include "detail/subsumption_utils.hpp"

namespace rjk::detail {

template <typename Derived, typename... Traits>
class duck_base {
    // First, so it runs before any trait member is used. In satisfies, the
    // error would only make the constraint fail.
    consteval { (report_trait_issue<Traits>(), ...); }

public:
protected:
    using vtable_gen_t = vtable_generator<Traits...>;

    using util = subsumption_utils<Derived, Traits...>;

protected:
    // Wraps a vtable_function with a name, so we can get myDuck.foo() syntax.
    template <fixed_string Identifier>
    struct vtable_function_wrapper;

    consteval static auto vtable_function_wrapper_for(std::meta::info member) {
        const auto name = pretty_name_of(member);
        const fixed_string str{std::string_view{name}};
        return substitute(^^vtable_function_wrapper, {std::meta::reflect_constant(str)});
    }

    // The callable object that acts as the member function (myDuck.foo()).
    // It's syntax sugar for directly accessing the static vtable and placing
    // the duck in the first void* slot.
    template <slot_id Slot, typename Wrapper, fn_qualifiers Qualifiers, typename Func>
    class vtable_function;

    template <slot_id Slot, typename Wrapper, fn_qualifiers Qualifiers, bool Noexcept, typename Ret,
              typename... Args>
    class vtable_function<Slot, Wrapper, Qualifiers, Ret(Args...) noexcept(Noexcept)> {
    public:
        constexpr Ret operator()(Args... args) noexcept(Noexcept)
            requires(Qualifiers == fn_qualifiers::none);

        constexpr Ret operator()(Args... args) & noexcept(Noexcept)
            requires(Qualifiers == fn_qualifiers::lvalue_ref);

        constexpr Ret operator()(Args... args) && noexcept(Noexcept)
            requires(Qualifiers == fn_qualifiers::rvalue_ref);

        constexpr Ret operator()(Args... args) const noexcept(Noexcept)
            requires(Qualifiers == fn_qualifiers::is_const);

        constexpr Ret operator()(Args... args) const& noexcept(Noexcept)
            requires(Qualifiers == (fn_qualifiers::is_const | fn_qualifiers::lvalue_ref));

        constexpr Ret operator()(Args... args) const&& noexcept(Noexcept)
            requires(Qualifiers == (fn_qualifiers::is_const | fn_qualifiers::rvalue_ref));

        constexpr ~vtable_function() = default;

    private:
        constexpr vtable_function() noexcept = default;
        constexpr vtable_function(const vtable_function&) noexcept = default;
        constexpr vtable_function(vtable_function&&) noexcept = default;
        constexpr vtable_function& operator=(const vtable_function&) noexcept = default;
        constexpr vtable_function& operator=(vtable_function&&) noexcept = default;

        // These functions let us find the enclosing duck without having to
        // store a pointer to it.
        constexpr Derived& trace_to_duck() noexcept;
        constexpr const Derived& trace_to_duck() const noexcept;

        template <fixed_string Identifier>
        friend struct vtable_function_wrapper;

        friend Derived;

        template <typename... Callables>
        friend struct overload_set;
    };

protected:
    consteval static std::meta::info make_wrapper(std::meta::info member, slot_id slot) {
        const auto full_sig = type_of(member);
        const auto sig = remove_fn_qualifiers(full_sig);

        auto qualifiers =
            is_duck_view(^^Derived) ? fn_qualifiers::is_const : qualifiers_of(full_sig);

        return substitute(^^vtable_function,
                          {std::meta::reflect_constant(slot), vtable_function_wrapper_for(member),
                           std::meta::reflect_constant(qualifiers), sig});
    }

    // TODO: Rewrite using map / unordered_map once constexpr support is available
    consteval static std::vector<std::string> group_by_name() {
        std::vector<std::string> names{};
        template for (constexpr auto trait : vtable_gen_t::traits) {
            // clang-format off
            for (const auto member : members_for<typename [:trait:]>) {
                // clang-format on
                if (!is_user_provided(member)) {
                    continue;
                }

                const auto name = pretty_name_of(member);
                bool seen{false};
                for (const auto& n : names) {
                    seen = seen || n == name;
                }
                if (!seen) {
                    names.push_back(name);
                }
            }
        }
        return names;
    }

    consteval static std::meta::info overload_set_for([[maybe_unused]] std::string_view name) {
        std::vector<std::meta::info> wrappers{};

        template for (constexpr auto trait_index : indices<sizeof...(Traits)>) {
            std::vector<std::ptrdiff_t> const_indices{};
            bool has_mutable{false};
            const auto is_mutable_view =
                is_duck_view(^^Derived) && !is_const(vtable_gen_t::traits[trait_index]);

            const auto& members = members_for<Traits...[trait_index]>;
            for (std::ptrdiff_t index{}; index < std::ssize(members); ++index) {
                const auto member = members[static_cast<std::size_t>(index)];
                if (!is_user_provided(member) || pretty_name_of(member) != name) {
                    continue;
                }

                if (is_mutable_view) {
                    if (!is_const(member)) {
                        has_mutable = true;
                    } else if (!has_mutable) {
                        const_indices.push_back(index);
                    } else {
                        continue;
                    }
                }

                const slot_id slot{trait_index, static_cast<std::size_t>(index)};
                const auto wrapper = make_wrapper(member, slot);
                wrappers.push_back(wrapper);
            }

            if (has_mutable) {
                for (const auto index : const_indices) {
                    wrappers.erase(wrappers.begin() + index);
                }
            }
        }

        return substitute(^^overload_set, wrappers);
    }

    // This generates a unique vtable_function_wrapper for each overload set
    // in the tags.
    consteval {
        for (const auto& name : group_by_name()) {
            const fixed_string fixed_str{name};
            const auto wrapper_type =
                substitute(^^vtable_function_wrapper, {std::meta::reflect_constant(fixed_str)});

            const auto overload_set = overload_set_for(name);
            const auto member_spec =
                data_member_spec(overload_set, {.name = name, .no_unique_address = true});
            define_aggregate(wrapper_type, {member_spec});
        }
    }

    // vtable_wrapper inherits from all of the vtable_function_wrappers we just
    // defined. When duck inherits from this class, it will therefore pull in
    // all of the .foo() and .bar() methods directly.
    template <typename... VtableFuncs>
    struct vtable_wrapper_impl : VtableFuncs... {};

    consteval static auto create_vtable_wrapper_impl() {
        const auto names = group_by_name();
        std::vector<std::meta::info> bases{};
        for (const auto& name : names) {
            const fixed_string fixed_str{name};
            bases.push_back(
                substitute(^^vtable_function_wrapper, {std::meta::reflect_constant(fixed_str)}));
        }

        return substitute(^^vtable_wrapper_impl, bases);
    }

    using vtable_wrapper = [:create_vtable_wrapper_impl():];
};

consteval std::meta::info make_duck_base(std::meta::info derived) {
    std::vector args{derived};
    args.append_range(sorted(template_arguments_of(derived)));
    return substitute(^^duck_base, args);
}

template <typename Duck>
using make_duck_base_t = [:make_duck_base(^^Duck):];

} // namespace rjk::detail

#endif
