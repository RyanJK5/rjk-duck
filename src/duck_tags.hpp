#ifndef RJK_DUCK_TAGS_HPP
#define RJK_DUCK_TAGS_HPP

#include "generated/do_unary_op.hpp"
#include "generated/do_binary_op.hpp"
#include "detail/fixed_string.hpp"
#include "detail/flag_enum.hpp"
#include "detail/fn_traits.hpp"
#include "detail/remove_fn_qualifiers.hpp"
#include "detail/display_error.hpp"
#include "detail/meta_util.hpp"
#include "detail/overload_resolution.hpp"

#include <array>
#include <functional>

namespace rjk::detail {
consteval std::vector<std::meta::info> all_trait_members(std::meta::info trait);

// NOTE: duck_ptr is not a duck type, it's just a wrapper around duck_view.
consteval static bool is_duck_type(std::meta::info type) {
    type = dealias(decay(type));

    if (!has_template_arguments(type)) {
        return false;
    }
    if (template_of(type) != ^^duck&& template_of(type) != ^^duck_view) {
        return false;
    }
    return true;
}

template <typename T>
concept duck_type = (is_duck_type(^^T));

// A duck type or a duck_ptr: what a trait's member may return in place of a
// type that satisfies its traits.
consteval bool is_duck_or_ptr(std::meta::info type) {
    type = decay(type);
    return is_duck_type(type) || (has_template_arguments(type) && template_of(type) == ^^duck_ptr);
}

consteval static bool is_duck_container(std::meta::info type) {
    type = dealias(decay(type));
    return has_template_arguments(type) && is_type(type) && template_of(type) == ^^duck;
}

consteval bool is_conversion_noexcept_type(std::meta::info trait_ret, std::meta::info actual_ret);

consteval bool satisfies_trait(std::meta::info member, std::meta::info trait);

consteval bool is_return_compatible(std::meta::info ret, std::meta::info tested_type,
                                    std::meta::info trait_ret) {

    if (ret == trait_ret) {
        return true;
    }
    if (!is_duck_or_ptr(trait_ret)) {
        return false;
    }

    const auto decayed_ret = decay(remove_pointer(decay(ret)));

    const auto meets_interface = [&] {
        return std::ranges::all_of(template_arguments_of(trait_ret),
                                   [&](auto trait) { return satisfies_trait(decayed_ret, trait); });
    };

    if (template_of(trait_ret) == ^^duck_view) {
        if (!is_lvalue_reference_type(ret)) {
            return false;
        }

        const bool all_const =
            std::ranges::all_of(template_arguments_of(trait_ret), std::meta::is_const);

        if (!all_const && is_const(remove_reference(ret))) {
            return false;
        }

        if (decay(tested_type) != decayed_ret) {
            return meets_interface();
        }
        return true;
    }
    if (template_of(trait_ret) == ^^duck_ptr) {
        if (!is_pointer_type(ret)) {
            return false;
        }

        const bool all_const =
            std::ranges::all_of(template_arguments_of(trait_ret), std::meta::is_const);

        if (!all_const && is_const(remove_pointer(ret))) {
            return false;
        }

        if (decay(tested_type) != decayed_ret) {
            return meets_interface();
        }
        return true;
    }
    if (template_of(trait_ret) == ^^duck) {
        if (is_lvalue_reference_type(ret)) {
            return false;
        }
        if (is_rvalue_reference_type(ret) && is_const(remove_reference(ret))) {
            return false;
        }

        if (decay(tested_type) != decayed_ret) {
            return meets_interface();
        }
        return true;
    }
    return false;
}

// The default lookup also lets a void member discard any result.
consteval bool is_return_accepted(std::meta::info ret, std::meta::info tested_type,
                                  std::meta::info trait_ret) {
    return is_void_type(dealias(trait_ret)) || is_return_compatible(ret, tested_type, trait_ret);
}

template <typename T, typename TraitRet>
consteval bool check_return_value(std::meta::info ret) {
    return is_return_accepted(ret, ^^T, ^^TraitRet);
}

consteval bool is_strictly_compatible(std::meta::info member, std::meta::info sig,
                                      std::meta::info test_type) {

    const auto same_params =
        std::ranges::equal(parameters_of(member) | std::views::transform(std::meta::type_of) |
                               std::views::transform(std::meta::dealias),
                           parameters_of(sig));

    const auto same_qualifiers = detail::qualifiers_of(member) == detail::qualifiers_of(sig);

    const auto ret = dealias(return_type_of(member));
    const auto trait_ret = dealias(return_type_of(sig));
    const auto same_returns = detail::is_return_compatible(ret, test_type, trait_ret);
    if (same_returns && is_noexcept(sig) && !is_conversion_noexcept_type(trait_ret, ret)) {
        return false;
    }

    const auto same_noexcept = !is_noexcept(sig) || is_noexcept(member);

    return same_params && same_qualifiers && same_returns && same_noexcept;
}

// The types a trait may declare static constexpr members of, to configure
// the ducks it's used in (rjk::options) or its own lookup (rjk::lookup_rule).
constexpr inline std::array setting_types{^^options, ^^lookup_rule};

// The static constexpr members of type setting in trait and its bases.
consteval std::vector<std::meta::info> settings_of(std::meta::info trait, std::meta::info setting) {
    trait = dealias(remove_const(trait));
    constexpr static auto ctx = std::meta::access_context::unprivileged();

    auto ret = members_of(trait, ctx) | std::views::filter([setting](std::meta::info member) {
                   return is_variable(member) && is_const(type_of(member)) &&
                          remove_cv(type_of(member)) == setting;
               }) |
               std::ranges::to<std::vector>();
    for (const auto base : bases_of(trait, ctx)) {
        ret.append_range(settings_of(type_of(base), setting));
    }
    return ret;
}

// Describes a setting given different values by two classes. The classes are
// shown without const, since the const versions of a duck's tables read the
// same settings.
consteval std::string conflict_message(std::string_view setting, std::meta::info prev_source,
                                       std::string_view prev_value, std::meta::info source,
                                       std::string_view value) {
    return std::string{setting} + " is " + prev_value + " in '" +
           display_string_of(remove_const(prev_source)) + "' but " + value + " in '" +
           display_string_of(remove_const(source)) + "'";
}

// Reports an option set to different values by two classes.
consteval void option_conflict(std::string_view option, std::meta::info prev_source,
                               std::string_view prev_value, std::meta::info source,
                               std::string_view value) {
    display_error(conflict_message(option, prev_source, prev_value, source, value), source);
}

// The lookup rule trait or its bases declare, or lookup_rule::none. A trait
// whose classes disagree isn't a valid trait, so they're taken to agree.
consteval lookup_rule function_lookup_rule_for(std::meta::info trait) {
    const auto rules = settings_of(trait, ^^lookup_rule);
    return rules.empty() ? lookup_rule::none : extract<lookup_rule>(rules.front());
}

// Whether a call's return type satisfies the trait member `sig`: accepted, or
// only compatible under lookup_rule::strict, and for a noexcept member,
// converted without throwing.
consteval auto return_check_for(std::meta::info type, std::meta::info sig, lookup_rule rule) {
    return [=](auto ret) {
        const auto same_returns = rule == lookup_rule::strict
                                      ? is_return_compatible(ret, type, return_type_of(sig))
                                      : is_return_accepted(ret, type, return_type_of(sig));

        const auto trait_ret = dealias(return_type_of(sig));
        if (same_returns && is_noexcept(sig) && !is_conversion_noexcept_type(trait_ret, ret)) {
            return false;
        }

        return same_returns;
    };
}

// Whether calling `set` on `self` with the trait member `sig`'s arguments
// compiles, passes check_ret, and is noexcept if require_noexcept.
consteval bool set_satisfies_with(std::meta::info set, std::meta::info self, std::meta::info sig,
                                  bool require_noexcept, auto check_ret) {
    std::vector args{std::meta::reflect_constant(set),
                     std::meta::reflect_constant(require_noexcept), self,
                     std::meta::reflect_constant(check_ret)};
    args.append_range(parameters_of(sig));

    return extract<bool>(substitute(^^set_satisfies, args));
}

// Whether calling `set` as the trait member `sig` is called satisfies it.
consteval bool set_satisfies_sig(std::meta::info set, std::meta::info type, std::meta::info sig,
                                 lookup_rule rule) {
    return set_satisfies_with(set, self_type_for(sig, type), sig, is_noexcept(sig),
                              return_check_for(type, sig, rule));
}

// Like set_satisfies_with, for the overloads of type's members named by info,
// as chosen for self. why_not relaxes self, require_noexcept and check_ret to
// find what fails.
consteval bool member_satisfies_with(std::meta::info type, const member_info& info,
                                     std::meta::info sig, std::meta::info self,
                                     bool require_noexcept, auto check_ret) {
    const auto set = choose_set(decay(type), info, self, parameters_of(sig));
    return set_satisfies_with(set, self, sig, require_noexcept, check_ret);
}

// Under lookup_rule::strict, an impl function matches only if its parameters
// are exactly the trait member's object type followed by its parameter types.
consteval std::meta::info strict_impl_set(std::meta::info impl, const member_info& info,
                                          std::meta::info self, std::meta::info sig) {
    std::vector expected{self};
    expected.append_range(parameters_of(sig));

    for (const auto member : impl_overloads_named(impl, impl_member_info(info))) {
        if (!is_function(member) || is_deleted(member)) {
            continue;
        }
        const auto params = parameters_of(member) | std::views::transform(std::meta::type_of);
        if (std::ranges::equal(params, expected)) {
            return impl_call_for(member, self, parameters_of(sig));
        }
    }
    return ^^overload_set<>;
}

// The callable an impl specialization provides for a trait member, if it
// satisfies it. Specializations for the trait's bases are searched too.
consteval std::optional<std::meta::info> find_impl_specialization(std::meta::info type,
                                                                  std::meta::info trait,
                                                                  std::string_view member_name,
                                                                  std::meta::info full_sig) {
    const auto rule = function_lookup_rule_for(trait);
    const member_info info{.identifier = fixed_string{member_name},
                           .param_count = parameters_of(full_sig).size()};
    const auto self = self_type_for(full_sig, type);

    for (const auto base : family_tree_for(trait)) {
        const auto impl_struct = substitute(^^impl, {type, remove_const(base)});
        const auto set = rule == lookup_rule::strict
                             ? strict_impl_set(impl_struct, info, self, full_sig)
                             : choose_impl_set(impl_struct, info, self, parameters_of(full_sig));
        if (set_satisfies_sig(set, type, full_sig, rule)) {
            return set;
        }
    }
    return std::nullopt;
}

consteval bool has_member(const member_info& info, std::meta::info type, std::meta::info sig,
                          lookup_rule rule) {
    if (rule == lookup_rule::strict) {
        return std::ranges::any_of(
            all_members_of(type) | std::views::filter(std::meta::is_function) |
                std::views::filter(std::meta::has_identifier) |
                std::views::filter([=](auto member) {
                    return identifier_of(member) == std::string_view{info.identifier};
                }),
            [=](auto member) { return is_strictly_compatible(member, sig, type); });
    }

    return member_satisfies_with(type, info, sig, self_type_for(sig, type), is_noexcept(sig),
                                 return_check_for(type, sig, rule));
}

consteval bool matches_function(std::meta::info type, std::meta::info trait,
                                std::meta::info member) {
    if (!is_class_type(type) && !is_union_type(type)) {
        return false;
    }

    const member_info info{.identifier = fixed_string{identifier_of(member)},
                           .param_count = parameters_of(member).size()};

    const auto rule = function_lookup_rule_for(trait);
    const bool has_interface = has_member(info, type, type_of(member), rule);

    if (has_interface) {
        return true;
    } else {
        const auto specialization =
            detail::find_impl_specialization(type, trait, identifier_of(member), type_of(member));
        if (specialization.has_value()) {
            return true;
        }

        return false;
    }
}

enum struct op_overload_kind { any_kind, binary_lhs, binary_rhs, unary, variadic };

consteval op_overload_kind op_kind_of(std::meta::info op_func) {
    const auto params = parameters_of(op_func);
    const auto op = operator_of(op_func);
    if (op == op_parentheses || op == op_square_brackets) {
        return op_overload_kind::variadic;
    }
    if (params.size() == 0uz) {
        return op_overload_kind::unary;
    }
    if (detail::is_flag_set(op_func, right_side)) {
        return op_overload_kind::binary_rhs;
    }
    return op_overload_kind::binary_lhs;
}

// Why a trait's own member isn't allowed in a trait definition, if it isn't.
consteval std::optional<std::string_view> unsupported_reason(std::meta::info trait,
                                                             std::meta::info member) {
    if (is_function_template(member)) {
        return "member function templates are not allowed in a trait definition";
    }

    // Static data members are reflected as variables.
    const bool is_data_member = is_nonstatic_data_member(member) || is_variable(member);
    if (is_data_member) {
        if (!std::ranges::contains(setting_types, remove_cv(type_of(member)))) {
            return "data members other than rjk::options and rjk::lookup_rule are not allowed in "
                   "a trait definition";
        }
        if (!is_variable(member) || !is_const(type_of(member))) {
            return "rjk::options and rjk::lookup_rule members must be declared static constexpr";
        }
        return std::nullopt;
    }

    // Implicit members aren't part of the interface.
    if (!is_function(member) || !is_user_declared(member)) {
        return std::nullopt;
    }
    if (is_copy_constructor(member) && is_defaulted(member)) {
        return std::nullopt;
    }
    if (is_constructor(member) || is_destructor(member)) {
        return "constructors and destructors are not allowed in a trait definition, except a "
               "defaulted copy constructor";
    }
    // Whether a duck can be assigned depends on the traits that make it
    // copyable, not on a trait's own assignment.
    if (is_copy_assignment(member) || is_move_assignment(member)) {
        return "copy and move assignment operators are not allowed in a trait definition";
    }
    if (is_conversion_function(member)) {
        return "conversion functions are not allowed in a trait definition";
    }
    if (is_static_member(member)) {
        return "static member functions are not allowed in a trait definition";
    }
    if (is_vararg_function(member)) {
        return "C-style variadic functions are not allowed in a trait definition";
    }

    const bool takes_own_type =
        std::ranges::any_of(parameters_of(member), [trait](std::meta::info param) {
            return remove_cvref(type_of(param)) == remove_const(trait);
        });
    if (takes_own_type) {
        return "parameters of the trait's own type are not allowed in a trait definition";
    }
    return std::nullopt;
}

// What makes something not a trait, and the entity it's about.
struct trait_issue {
    std::string message;
    std::meta::info from;
};

// The duck types in member's signature, e.g. a duck-covariant return type.
consteval std::vector<std::meta::info> ducks_in_signature(std::meta::info member) {
    std::vector types{return_type_of(member)};
    types.append_range(parameters_of(member) | std::views::transform(std::meta::type_of));
    return types | std::views::transform(std::meta::decay) | std::views::filter(is_duck_or_ptr) |
           std::ranges::to<std::vector>();
}

// The first reason trait isn't a valid trait, if any. A trait is only valid if
// the ducks in its signatures have valid traits too; visiting holds the traits
// being checked, so a trait taking a duck of itself doesn't recurse forever.
// like traits model any type, so they skip the members a trait can't have.
consteval std::optional<trait_issue> find_trait_issue(std::meta::info trait,
                                                      std::vector<std::meta::info>& visiting) {
    trait = dealias(remove_const(trait));
    if (!is_class_type(trait)) {
        return trait_issue{"'" + std::string{display_string_of(trait)} +
                               "' is not a class, so it can't be a trait",
                           trait};
    }
    if (extract<bool>(substitute(^^is_like, {trait})) || std::ranges::contains(visiting, trait)) {
        return std::nullopt;
    }
    visiting.push_back(trait);
    const auto issue = [trait](std::meta::info member, std::string_view reason) {
        return trait_issue{"Trait '" + std::string{display_string_of(trait)} + "' member '" +
                               display_string_of(member) + "': " + std::string{reason},
                           member};
    };

    constexpr static auto ctx = std::meta::access_context::unprivileged();
    std::vector<std::meta::info> declared_settings{};
    for (const auto member : members_of(trait, ctx)) {
        if (const auto reason = unsupported_reason(trait, member)) {
            return issue(member, *reason);
        }
        if (is_function(member) && is_user_declared(member) && !is_constructor(member)) {
            for (const auto duck : ducks_in_signature(member)) {
                for (const auto duck_trait : template_arguments_of(duck)) {
                    if (auto duck_issue = find_trait_issue(duck_trait, visiting)) {
                        return duck_issue;
                    }
                }
            }
        }
        if (!is_variable(member)) {
            continue;
        }
        const auto type = remove_cv(type_of(member));
        if (!std::ranges::contains(setting_types, type)) {
            continue;
        }
        if (std::ranges::contains(declared_settings, type)) {
            return issue(member,
                         std::string{"a trait may declare only one "} + display_string_of(type));
        }
        declared_settings.push_back(type);
    }
    for (const auto base : bases_of(trait, ctx)) {
        if (auto base_issue = find_trait_issue(type_of(base), visiting)) {
            return base_issue;
        }
    }

    std::optional<lookup_rule> rule{};
    std::meta::info source{};
    for (const auto member : settings_of(trait, ^^lookup_rule)) {
        const auto declared = extract<lookup_rule>(member);
        if (rule && *rule != declared) {
            return trait_issue{conflict_message("lookup_rule", source, enum_to_string(*rule),
                                                parent_of(member), enum_to_string(declared)),
                               parent_of(member)};
        }
        rule = declared;
        source = parent_of(member);
    }
    return std::nullopt;
}

consteval std::optional<trait_issue> find_trait_issue(std::meta::info trait) {
    std::vector<std::meta::info> visiting{};
    return find_trait_issue(trait, visiting);
}

struct static_trait_issue {
    std::string_view message;
    std::meta::info from;
};

// find_trait_issue for Trait, computed once.
template <typename Trait>
constexpr inline std::optional<static_trait_issue> trait_issue_for =
    [] consteval -> std::optional<static_trait_issue> {
    if (const auto issue = find_trait_issue(^^Trait)) {
        return static_trait_issue{std::define_static_string(issue->message), issue->from};
    }
    return std::nullopt;
}();

// Reports why Trait isn't a valid trait, and returns whether it is. Without
// exceptions, the report is lost when a concept is checked.
template <typename Trait>
consteval bool report_trait_issue() {
    if (const auto& issue = trait_issue_for<Trait>) {
        display_error(issue->message, issue->from);
        return false;
    }
    return true;
}

consteval std::vector<std::meta::info> all_trait_members(std::meta::info trait) {
    trait = dealias(trait);

    const auto using_like = extract<bool>(substitute(^^is_like, {trait}));

    const auto subject = using_like ? template_arguments_of(trait)[0] : trait;

    constexpr static auto ctx = std::meta::access_context::unprivileged();

    auto starting_list = using_like ? all_members_of(subject) : members_of(subject, ctx);
    auto ret = starting_list | std::views::filter([=](auto member) {
                   // find_trait_issue reports these; like skips them.
                   if (unsupported_reason(subject, member)) {
                       return false;
                   }
                   if (!is_user_declared(member) && !is_user_provided(member)) {
                       return false;
                   }
                   if (is_copy_constructor(member) && is_defaulted(member)) {
                       return true;
                   }
                   if (is_function(member) && has_identifier(member)) {
                       return true;
                   }
                   return is_operator_function(member);
               }) |
               std::views::filter([=](auto member) {
                   if (is_const(trait)) {
                       return is_copy_constructor(member) || is_const(member);
                   }
                   return true;
               }) |
               std::views::filter([=](auto member) {
                   if (!using_like) {
                       return true;
                   }
                   return std::invoke(
                       extract<bool (*)(std::meta::info)>(template_arguments_of(trait)[1]), member);
               }) |
               std::ranges::to<std::vector>();

    if (!using_like) {
        auto base_members = bases_of(trait, ctx) | std::views::transform([trait](auto base) {
                                const auto base_type = type_of(base);
                                if (is_const(trait)) {
                                    return add_const(base_type);
                                }
                                return base_type;
                            }) |
                            std::views::transform(all_trait_members) | std::views::join;
        ret.append_range(base_members);
    }

    return ret;
}

template <typename Trait>
constexpr inline auto members_for = define_static_array(all_trait_members(^^Trait));

consteval bool matches_operator(std::meta::info type, std::meta::info op_member) {
    const auto member_op = operator_of(op_member);

    const auto obj_type = is_const(op_member) ? add_const(type) : type;
    const auto ref_type = is_rvalue_reference_qualified(op_member) ? add_rvalue_reference(obj_type)
                                                                   : add_lvalue_reference(obj_type);

    const auto params = parameters_of(op_member);
    const auto param_types = params | std::views::transform(std::meta::type_of);

    const auto member_noexcept = std::meta::reflect_constant(is_noexcept(op_member));

    // Special cases: operator() / operator[] can have more than two arguments
    if (member_op == op_parentheses) {
        if (!is_invocable_type(ref_type, param_types)) {
            return false;
        }
        if (is_noexcept(op_member) && !is_nothrow_invocable_type(ref_type, param_types)) {
            return false;
        }
        const auto ret_type = invoke_result(ref_type, param_types);
        const auto has_member =
            detail::is_return_accepted(ret_type, type, return_type_of(op_member));
        return has_member;
    }
    if (member_op == op_square_brackets) {
        if (!detail::is_subscriptable(ref_type, param_types)) {
            return false;
        }
        if (is_noexcept(op_member) && !detail::is_nothrow_subscriptable(ref_type, param_types)) {
            return false;
        }
        const auto ret_type = detail::subscript_result(ref_type, param_types);
        const auto has_member =
            detail::is_return_accepted(ret_type, type, return_type_of(op_member));
        return has_member;
    }

    const auto check_ret = substitute(^^check_return_value, {type, return_type_of(op_member)});

    if (param_types.size() == 0) {
        const bool has_unary = extract<bool (*)()>(
            substitute(^^detail::check_unary_op,
                       {reflect_constant(member_op), member_noexcept, ref_type, check_ret}))();
        return has_unary;
    }

    const auto arg1 = param_types[0];
    if (!detail::is_flag_set(op_member, right_side)) {
        const bool has_binary_lhs = extract<bool (*)()>(
            substitute(^^detail::check_binary_op, {reflect_constant(member_op), member_noexcept,
                                                   ref_type, arg1, check_ret}))();
        return has_binary_lhs;
    } else {
        const bool has_binary_rhs = extract<bool (*)()>(
            substitute(^^detail::check_binary_op, {reflect_constant(member_op), member_noexcept,
                                                   arg1, ref_type, check_ret}))();
        return has_binary_rhs;
    }
}

consteval bool satisfies_member(std::meta::info type, std::meta::info trait,
                                std::meta::info member) {
    if (is_copy_constructor(member)) {
        return is_copy_constructible_type(type);
    }
    if (is_operator_function(member)) {
        return matches_operator(type, member);
    }
    return matches_function(type, trait, member);
}

consteval bool satisfies_trait(std::meta::info type, std::meta::info trait,
                               const std::meta::reflection_range auto& members) {
    return std::ranges::all_of(members,
                               [=](auto member) { return satisfies_member(type, trait, member); });
}

consteval bool satisfies_trait(std::meta::info type, std::meta::info trait) {
    const auto mems = all_trait_members(trait);
    return satisfies_trait(type, trait, mems);
}

consteval std::string operator_to_string(std::meta::info member) {
    const auto kind_identifier = [=] -> std::string_view {
        switch (op_kind_of(member)) {
            using enum op_overload_kind;
        case variadic:
            return "";
        case unary:
            return "unary_";
        case binary_lhs:
            return "lhs_";
        case binary_rhs:
            return "rhs_";
        default:
            return "";
        }
    }();

    return std::string{"_rjk_"} + kind_identifier + enum_to_string(operator_of(member));
}

consteval std::string pretty_name_of(std::meta::info member) {
    if (is_operator_function(member)) {
        return operator_to_string(member);
    } else {
        return std::string{identifier_of(member)};
    }
}

// Why type's members don't satisfy the named trait member. Each check relaxes
// one requirement of the call, so the first that passes names what's wrong.
consteval std::string function_mismatch(std::meta::info type, std::meta::info trait,
                                        std::meta::info member) {
    const auto name = "'" + std::string{identifier_of(member)} + "'";
    if (!is_class_type(type) && !is_union_type(type)) {
        return name + " is not a member";
    }
    const auto named = [=](std::meta::info candidate) {
        return has_identifier(candidate) && identifier_of(candidate) == identifier_of(member);
    };
    if (!std::ranges::any_of(all_members_of(type), named)) {
        constexpr static auto unchecked = std::meta::access_context::unchecked();
        const bool hidden = std::ranges::any_of(
            recursive_search(type, std::meta::members_of, unchecked, unchecked), named);
        return name + (hidden ? " is not public" : " is not a member");
    }
    if (function_lookup_rule_for(trait) == lookup_rule::strict) {
        return name + " doesn't match exactly, as lookup_rule::strict requires";
    }

    const auto sig = type_of(member);
    const member_info info{.identifier = fixed_string{identifier_of(member)},
                           .param_count = parameters_of(sig).size()};
    const auto self = self_type_for(sig, type);
    const auto any_return = [](auto) { return true; };

    if (member_satisfies_with(type, info, sig, self, false,
                              return_check_for(type, sig, lookup_rule::none))) {
        return name + " is not noexcept";
    }
    if (member_satisfies_with(type, info, sig, self, false, any_return)) {
        return name + " has an incompatible return type";
    }
    if (is_const(remove_reference(self)) &&
        member_satisfies_with(type, info, sig,
                              add_lvalue_reference(remove_const(remove_reference(self))), false,
                              any_return)) {
        return name + " is not const";
    }
    return name + " can't be called with the trait's parameters";
}

// Why type doesn't satisfy the trait member, if it doesn't.
consteval std::optional<std::string> member_mismatch(std::meta::info type, std::meta::info trait,
                                                     std::meta::info member) {
    if (satisfies_member(type, trait, member)) {
        return std::nullopt;
    }
    if (is_copy_constructor(member)) {
        return std::string{"it isn't copy constructible"};
    }
    if (is_operator_function(member)) {
        return "nothing matches '" + std::string{display_string_of(member)} + "'";
    }
    return function_mismatch(type, trait, member);
}

// Names the first trait member type doesn't satisfy and why, or is empty.
consteval std::string_view why_not_message(std::meta::info type,
                                           std::span<const std::meta::info> traits) {
    for (const auto trait : traits) {
        for (const auto member : all_trait_members(trait)) {
            if (const auto reason = member_mismatch(type, trait, member)) {
                return std::define_static_string("'" + std::string{display_string_of(type)} +
                                                 "' doesn't satisfy '" + display_string_of(trait) +
                                                 "': " + *reason);
            }
        }
    }
    return {};
}

} // namespace rjk::detail

namespace rjk {

// Whether Trait is a trait: a class whose members are all allowed in one.
template <typename Trait>
concept trait = !detail::trait_issue_for<Trait>.has_value();

// An invalid trait is a compile error naming the problem, or, without
// exceptions, makes this false.
template <typename T, typename... Traits>
concept satisfies = (detail::report_trait_issue<Traits>() && ...) && [] consteval {
    std::vector<std::meta::info> traits{^^Traits...};
    return std::ranges::all_of(
        traits, [](auto trait) { return detail::satisfies_trait(decay(^^T), trait); });
}();

// Why T doesn't satisfy Traits, for a static_assert message. Empty if it does.
template <typename T, typename... Traits>
constexpr std::string_view why_not = [] consteval -> std::string_view {
    if (!(detail::report_trait_issue<Traits>() && ...)) {
        return {};
    }
    constexpr static std::array<std::meta::info, sizeof...(Traits)> traits{^^Traits...};
    return detail::why_not_message(decay(^^T), traits);
}();

} // namespace rjk

#endif