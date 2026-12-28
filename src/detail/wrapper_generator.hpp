#ifndef RJK_WRAPPER_GENERATOR_HPP
#define RJK_WRAPPER_GENERATOR_HPP

#include "fixed_string.hpp"
#include "vtable_generator.hpp"
#include "subsumption_utils.hpp"

namespace rjk::detail {

template <typename Derived, typename... Traits>
class wrapper_generator {
public:
    using vtable_gen_t = vtable_generator<Traits...>;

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
            requires(Qualifiers == fn_qualifiers::none)
        {
            auto& duck = trace_to_duck();
            return duck.get_callable().template call<Slot, Noexcept>(duck.dispatch_argument(),
                                                                     std::forward<Args>(args)...);
        }

        constexpr Ret operator()(Args... args) & noexcept(Noexcept)
            requires(Qualifiers == fn_qualifiers::lvalue_ref)
        {
            auto& duck = trace_to_duck();
            return duck.get_callable().template call<Slot, Noexcept>(duck.dispatch_argument(),
                                                                     std::forward<Args>(args)...);
        }

        constexpr Ret operator()(Args... args) && noexcept(Noexcept)
            requires(Qualifiers == fn_qualifiers::rvalue_ref)
        {
            auto& duck = trace_to_duck();
            return duck.get_callable().template call<Slot, Noexcept>(duck.dispatch_argument(),
                                                                     std::forward<Args>(args)...);
        }

        constexpr Ret operator()(Args... args) const noexcept(Noexcept)
            requires(Qualifiers == fn_qualifiers::is_const)
        {
            const auto& duck = trace_to_duck();
            return duck.get_callable().template call<Slot, Noexcept>(duck.dispatch_argument(),
                                                                     std::forward<Args>(args)...);
        }

        constexpr Ret operator()(Args... args) const& noexcept(Noexcept)
            requires(Qualifiers == (fn_qualifiers::is_const | fn_qualifiers::lvalue_ref))
        {
            const auto& duck = trace_to_duck();
            return duck.get_callable().template call<Slot, Noexcept>(duck.dispatch_argument(),
                                                                     std::forward<Args>(args)...);
        }

        constexpr Ret operator()(Args... args) const&& noexcept(Noexcept)
            requires(Qualifiers == (fn_qualifiers::is_const | fn_qualifiers::rvalue_ref))
        {
            const auto& duck = trace_to_duck();
            return duck.get_callable().template call<Slot, Noexcept>(duck.dispatch_argument(),
                                                                     std::forward<Args>(args)...);
        }

        constexpr ~vtable_function() = default;

    private:
        constexpr vtable_function() noexcept = default;
        constexpr vtable_function(const vtable_function&) noexcept = default;
        constexpr vtable_function(vtable_function&&) noexcept = default;
        constexpr vtable_function& operator=(const vtable_function&) noexcept = default;
        constexpr vtable_function& operator=(vtable_function&&) noexcept = default;

        // trace_to_duck lets vtable_function access a duck instance
        // without having to store a pointer to it. Each vtable_function
        // is the only member of its respective vtable_function_wrapper
        // class, which is standard layout. This makes the reinterpret_cast
        // below well-defined. Then, since duck inherits from wrapper_generator,
        // which inherits from each vtable_function_wrapper, the static_cast
        // is also a well-defined downcast.

        // We can't use reinterpret_cast at compile time, but can accomplish
        // essentially the same thing by casting to void first in the consteval
        // branch.
        constexpr Derived& trace_to_duck() noexcept {
            if consteval {
                void* voided = this;
                auto* wrapper = static_cast<Wrapper*>(voided);
                return *static_cast<Derived*>(wrapper);
            } else {
                auto* wrapper = reinterpret_cast<Wrapper*>(this);
                return *static_cast<Derived*>(wrapper);
            }
        }
        constexpr const Derived& trace_to_duck() const noexcept {
            if consteval {
                const void* voided = this;
                const auto* wrapper = static_cast<const Wrapper*>(voided);
                return *static_cast<const Derived*>(wrapper);
            } else {
                const auto* wrapper = reinterpret_cast<const Wrapper*>(this);
                return *static_cast<const Derived*>(wrapper);
            }
        }

        template <fixed_string Identifier>
        friend struct vtable_function_wrapper;

        friend Derived;

        template <typename... Callables>
        friend struct overload_set;
    };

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
                if (!std::ranges::contains(names, name)) {
                    names.push_back(name);
                }
            }
        }
        return names;
    }

    consteval static std::meta::info overload_set_for([[maybe_unused]] std::string_view name) {
        std::vector<std::meta::info> wrappers{};

        template for (constexpr auto trait_index : std::views::indices(sizeof...(Traits))) {
            std::vector<std::ptrdiff_t> const_indices{};
            bool has_mutable{false};
            const auto is_mutable_view =
                is_duck_view(^^Derived) && !is_const(vtable_gen_t::traits[trait_index]);

            const auto& members = members_for<Traits...[trait_index]>;
            for (const auto [index, member] : std::views::enumerate(members)) {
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
    consteval static void create_all_wrappers() {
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

    consteval { create_all_wrappers(); }

    // wrapper_generator inherits from all of the vtable_function_wrappers we just
    // defined. When duck inherits from this class, it will therefore pull in
    // all of the .foo() and .bar() methods directly.
    template <typename... VtableFuncs>
    struct wrapper_generator_impl : VtableFuncs... {};

    consteval static auto create_wrapper_generator() {
        const auto names = group_by_name();
        std::vector<std::meta::info> bases{};
        for (const auto& name : names) {
            const fixed_string fixed_str{name};
            bases.push_back(
                substitute(^^vtable_function_wrapper, {std::meta::reflect_constant(fixed_str)}));
        }

        return substitute(^^wrapper_generator_impl, bases);
    }

public:
    using type = [:create_wrapper_generator():];
};

} // namespace rjk::detail

#endif