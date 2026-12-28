#ifndef RJK_OVERLOAD_RESOLUTION_HPP
#define RJK_OVERLOAD_RESOLUTION_HPP

#include <array>
#include <concepts>
#include <meta>
#include <span>
#include <vector>

#include "detail/fixed_string.hpp"
#include "detail/fn_traits.hpp"
#include "detail/meta_util.hpp"
#include "duck_utils.hpp"

namespace rjk::detail {

struct member_info {
    fixed_string identifier;
    std::size_t param_count;
};

consteval bool uses_explicit_object(const std::meta::reflection_range auto& params) {
    return !params.empty() && is_explicit_object_parameter(params[0]);
}

consteval bool uses_explicit_object(std::meta::info member) {
    return is_function(member) && uses_explicit_object(parameters_of(member));
}

consteval bool is_invocable_field(std::meta::info member) {
    if (!is_variable(member) && !is_nonstatic_data_member(member)) {
        return false;
    }

    return is_function_type(remove_reference(type_of(member))) ||
           is_function_type(remove_pointer(type_of(member)));
}

consteval std::vector<std::meta::info> arg_types_for(std::meta::info member,
                                                     const member_info& info) {
    if (is_invocable_field(member)) {
        return parameters_of(remove_pointer(decay(type_of(member))));
    }

    const auto fullParams = [&] {
        auto params = parameters_of(member);
        if (uses_explicit_object(params)) {
            // The explicit object parameter is the candidate's Self, not an argument.
            params.erase(params.begin());
        }
        return params;
    }();

    // The call doesn't pass defaulted parameters past the trait's arguments.
    std::vector<std::meta::info> types{};
    for (const auto param : fullParams) {
        if (types.size() >= info.param_count && has_default_argument(param)) {
            break;
        }
        types.push_back(type_of(param));
    }
    return types;
}

consteval std::meta::info self_type_for(std::meta::info member, std::meta::info type) {
    if (is_function(member)) {
        const auto params = parameters_of(member);
        if (!params.empty() && is_explicit_object_parameter(params[0])) {
            return type_of(params[0]);
        }
    }

    const auto base =
        (is_static_member(member) || is_nonstatic_data_member(member) || is_const(member))
            ? add_const(type)
            : type;

    if (is_rvalue_reference_qualified(member)) {
        return add_rvalue_reference(base);
    } else {
        return add_lvalue_reference(base);
    }
}

// {Self, Args...}: the object type and parameter types an overload is ranked
// by. Self is the member's own object parameter type (as declared, for an
// explicit object member), so ranking matches the real overloads.
consteval std::vector<std::meta::info>
candidate_parameters(std::meta::info member, std::meta::info type, const member_info& info) {
    std::vector signature{self_type_for(member, type)};
    append(signature, arg_types_for(member, info));
    return signature;
}

// Choosing an overload takes two steps. First, one probe per overload goes into
// a single overload set, and the compiler chooses the best one using C++ overload
// resolution rules. Then, the winning candidate returns its index, and we create
// a call candidate for that one overload to use as the canonical dispatch function.

// Why? This allows us to gracefully handle some subtleties when ranking template
// and non-template overloads against each other, as well as with explicit object
// parameters.

template <std::size_t I>
struct overload_tag {
    static constexpr std::size_t index{I};
};

// Ranks a non-template overload by its own object and parameter types. A
// deleted overload is ranked too: if it wins, its call candidate fails.
template <std::size_t I, typename Self, typename... Params>
struct overload_probe {
    auto operator()(Self, Params...) const -> overload_tag<I>;
};

template <std::size_t I, std::meta::info Callable>
struct template_probe {
    template <typename Self, typename... Args>
        requires requires {
            // clang-format off
            std::declval<Self>().template [:Callable:](std::declval<Args>()...);
            // clang-format on
        }
    auto operator()(Self&&, Args&&...) const -> overload_tag<I>;
};

inline constexpr std::size_t no_overload{static_cast<std::size_t>(-1)};

// Calls the probe set `Probes` (an overload_set of probes) with the trait's
// object and arguments, and gives the winning probe's index, or no_overload if
// none can be called or the call is ambiguous. Used by winning_overload.
template <typename Probes, typename RefType, typename... Args>
constexpr std::size_t probe_call_winner = [] {
    if constexpr (requires {
                      std::declval<const Probes&>()(std::declval<RefType>(),
                                                    std::declval<Args>()...);
                  }) {
        return decltype(std::declval<const Probes&>()(std::declval<RefType>(),
                                                      std::declval<Args>()...))::index;
    } else {
        return no_overload;
    }
}();

// Calls the chosen member with member syntax on the original object.
template <std::meta::info Callable, typename Obj, typename... Args>
struct member_call {
    constexpr decltype(auto) operator()(Obj obj, Args... args) const
        noexcept(noexcept(std::declval<Obj>().[:Callable:](std::declval<Args>()...))) {
        return std::forward<Obj>(obj).[:Callable:](std::forward<Args>(args)...);
    }
};

template <std::meta::info Callable, typename Obj, typename... Args>
struct member_template_call {
    constexpr decltype(auto) operator()(Obj obj, Args... args) const
        // clang-format off
    noexcept(noexcept(std::declval<Obj>().template [:Callable:](std::declval<Args>()...))) {
        return std::forward<Obj>(obj).template [:Callable:](std::forward<Args>(args)...);
        // clang-format on
    }
};

// impl members are static functions that take the duck's object as their first
// parameter. They're called directly, so default arguments work.
template <std::meta::info Callable, typename... Args>
struct impl_call {
    static_assert(is_static_member(Callable), "rjk::impl member functions must be static");

    constexpr decltype(auto) operator()(Args... args) const
        noexcept(noexcept([:Callable:](std::declval<Args>()...))) {
        return [:Callable:](std::forward<Args>(args)...);
    }
};

template <std::meta::info Callable, typename... Args>
struct impl_template_call {
    static_assert(is_static_member(Callable), "rjk::impl member functions must be static");

    constexpr decltype(auto) operator()(Args... args) const
        // clang-format off
    noexcept(noexcept(template [:Callable:](std::declval<Args>()...))) {
        return template [:Callable:](std::forward<Args>(args)...);
        // clang-format on
    }
};

// Ranks a static impl member template: viable when the real call compiles.
template <std::size_t I, std::meta::info Callable>
struct impl_template_probe {
    template <typename... Args>
    // clang-format off
        requires requires { template [:Callable:](std::declval<Args>()...); }
    // clang-format on
    auto operator()(Args&&...) const -> overload_tag<I>;
};

// Stands in for a deleted member that won overload resolution.
template <typename Obj, typename... Args>
struct deleted_call {
    void operator()(Obj obj, Args... args) const = delete;
};

consteval std::vector<std::meta::info> members_named(std::meta::info type,
                                                     const member_info& info) {
    const std::string_view id{info.identifier};
    std::vector<std::meta::info> named{};
    for (const auto member : all_members_of(type)) {
        if (has_identifier(member) && identifier_of(member) == id) {
            named.push_back(member);
        }
    }
    return named;
}

// The members that can be called with info's name: functions, function
// templates and fields holding something callable.
consteval std::vector<std::meta::info> overloads_named(std::meta::info type,
                                                       const member_info& info) {
    std::vector<std::meta::info> overloads{};
    for (const auto member : members_named(type, info)) {
        if (is_function(member) || is_function_template(member) || is_invocable_field(member)) {
            overloads.push_back(member);
        }
    }
    return overloads;
}

consteval std::meta::info probe_for(std::size_t index, std::meta::info member, std::meta::info type,
                                    const member_info& info) {
    const auto tag = std::meta::reflect_constant(index);
    if (is_function_template(member)) {
        return substitute(^^template_probe, {tag, std::meta::reflect_constant(member)});
    }
    std::vector targs{tag};
    append(targs, candidate_parameters(member, type, info));
    return substitute(^^overload_probe, targs);
}

// The argument lists below are spans: with vector parameters, ducks with many
// types took measurably longer to compile.
consteval std::meta::info call_for(std::meta::info member, std::meta::info ref_type,
                                   std::span<const std::meta::info> args) {
    if (is_function(member) && is_deleted(member)) {
        std::vector targs{ref_type};
        targs.append_range(args);
        return substitute(^^deleted_call, targs);
    }

    std::vector targs{std::meta::reflect_constant(member), ref_type};
    targs.append_range(args);
    return substitute(is_function_template(member) ? ^^member_template_call : ^^member_call, targs);
}

// Which of `probes` a call with the trait's object and arguments picks: their
// index, or no_overload. Builds the probe set and evaluates probe_call_winner.
consteval std::size_t winning_overload(std::span<const std::meta::info> probes,
                                       std::meta::info ref_type,
                                       std::span<const std::meta::info> args) {
    // Nothing to call, so there's no probe set to build.
    if (probes.empty()) {
        return no_overload;
    }
    std::vector targs{substitute(^^overload_set, probes), ref_type};
    targs.append_range(args);
    return extract<std::size_t>(substitute(^^probe_call_winner, targs));
}

consteval std::meta::info find_set(std::meta::info type, const member_info& info,
                                   std::meta::info ref_type,
                                   std::span<const std::meta::info> args) {
    const auto overloads = overloads_named(type, info);

    std::vector<std::meta::info> probes;
    for (std::size_t i{}; i < overloads.size(); ++i) {
        probes.push_back(probe_for(i, overloads[i], type, info));
    }

    const auto index = winning_overload(probes, ref_type, args);
    if (index == no_overload) {
        return ^^overload_set<>;
    }
    return call_for(overloads[index], ref_type, args);
}

template <std::meta::info Type, member_info Info, std::meta::info RefType, std::meta::info... Args>
constexpr inline std::meta::info chosen_set =
    find_set(Type, Info, RefType, std::array<std::meta::info, sizeof...(Args)>{Args...});

// The set of type's members named by info that a call with ref_type and args
// uses. Both checking a trait member and making its slot need it, so it's
// found once.
consteval std::meta::info choose_set(std::meta::info type, const member_info& info,
                                     std::meta::info ref_type,
                                     std::span<const std::meta::info> args) {
    std::vector targs{std::meta::reflect_constant(type), std::meta::reflect_constant(info),
                      std::meta::reflect_constant(ref_type)};
    for (const auto arg : args) {
        targs.push_back(std::meta::reflect_constant(arg));
    }
    return extract<std::meta::info>(substitute(^^chosen_set, targs));
}

// An impl function's parameters are the object followed by the trait's
// arguments, so it's looked up with one more parameter than the trait has.
consteval member_info impl_member_info(const member_info& info) {
    return {.identifier = info.identifier, .param_count = info.param_count + 1};
}

// The functions and function templates of an impl specialization with info's name.
consteval std::vector<std::meta::info> impl_overloads_named(std::meta::info impl,
                                                            const member_info& info) {
    std::vector<std::meta::info> overloads{};
    for (const auto member : members_named(impl, info)) {
        if (is_function(member) || is_function_template(member)) {
            overloads.push_back(member);
        }
    }
    return overloads;
}

// The probe for an impl member, called with the object and the trait's
// arguments. A function without parameters can't take the object.
consteval std::optional<std::meta::info> impl_probe_for(std::size_t index, std::meta::info member,
                                                        const member_info& info) {
    const auto tag = std::meta::reflect_constant(index);
    if (is_function_template(member)) {
        return substitute(^^impl_template_probe, {tag, std::meta::reflect_constant(member)});
    }
    const auto params = arg_types_for(member, impl_member_info(info));
    if (params.empty()) {
        return std::nullopt;
    }
    std::vector targs{tag};
    append(targs, params);
    return substitute(^^overload_probe, targs);
}

// The call through an impl member, given the duck's object type.
consteval std::meta::info impl_call_for(std::meta::info member, std::meta::info self,
                                        std::span<const std::meta::info> args) {
    std::vector targs{self};
    targs.append_range(args);
    if (is_function(member) && is_deleted(member)) {
        return substitute(^^deleted_call, targs);
    }
    targs.insert(targs.begin(), std::meta::reflect_constant(member));
    return substitute(is_function_template(member) ? ^^impl_template_call : ^^impl_call, targs);
}

// Like choose_set, for the members of an impl specialization.
consteval std::meta::info choose_impl_set(std::meta::info impl, const member_info& info,
                                          std::meta::info self,
                                          std::span<const std::meta::info> args) {
    std::vector<std::meta::info> overloads;
    std::vector<std::meta::info> probes;
    for (const auto member : impl_overloads_named(impl, impl_member_info(info))) {
        if (const auto probe = impl_probe_for(overloads.size(), member, info)) {
            overloads.push_back(member);
            probes.push_back(*probe);
        }
    }

    const auto index = winning_overload(probes, self, args);
    if (index == no_overload) {
        return ^^overload_set<>;
    }
    return impl_call_for(overloads[index], self, args);
}

// Whether calling the chosen set with the trait's object and arguments
// compiles, returns something compatible (CheckRet) and, for a noexcept trait
// member, is noexcept.
template <std::meta::info Set, bool Noexcept, typename RefType, auto CheckRet, typename... Args>
concept set_satisfies = [] consteval {
    using overload_set_t = [:Set:];

    constexpr static auto matches = requires(overload_set_t caller, RefType obj, Args&&... args) {
        { caller(std::forward<RefType>(obj), std::forward<Args>(args)...) } -> evaluate<CheckRet>;
    };

    if constexpr (matches) {
        return !Noexcept || noexcept(std::declval<overload_set_t&>()(std::declval<RefType>(),
                                                                     std::declval<Args>()...));
    }
    return false;
}();

} // namespace rjk::detail

#endif // RJK_OVERLOAD_RESOLUTION_HPP