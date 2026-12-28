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
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
        for (const auto trait : template_arguments_of(trait_ret)) {
            if (!satisfies_trait(decayed_ret, trait)) {
                return false;
            }
        }
        return true;
    };
    const auto all_const = [&] {
        for (const auto trait : template_arguments_of(trait_ret)) {
            if (!is_const(trait)) {
                return false;
            }
        }
        return true;
    };

    if (template_of(trait_ret) == ^^duck_view) {
        if (!is_lvalue_reference_type(ret)) {
            return false;
        }

        if (!all_const() && is_const(remove_reference(ret))) {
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

        if (!all_const() && is_const(remove_pointer(ret))) {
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

    std::vector<std::meta::info> param_types{};
    for (const auto type : parameter_types_of(member)) {
        param_types.push_back(dealias(type));
    }
    const auto same_params = param_types == parameters_of(sig);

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
consteval bool is_setting_type(std::meta::info type) {
    return type == ^^options || type == ^^lookup_rule;
}

// The static constexpr members of type setting in trait and its bases.
consteval std::vector<std::meta::info> settings_of(std::meta::info trait, std::meta::info setting) {
    trait = dealias(remove_const(trait));
    constexpr static auto ctx = std::meta::access_context::unprivileged();

    std::vector<std::meta::info> ret{};
    for (const auto member : members_of(trait, ctx)) {
        if (is_variable(member) && is_const(type_of(member)) &&
            remove_cv(type_of(member)) == setting) {
            ret.push_back(member);
        }
    }
    for (const auto base : bases_of(trait, ctx)) {
        append(ret, settings_of(type_of(base), setting));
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
template <typename Trait>
constexpr inline lookup_rule lookup_rule_of = [] consteval {
    const auto rules = settings_of(^^Trait, ^^lookup_rule);
    return rules.empty() ? lookup_rule::none : extract<lookup_rule>(rules.front());
}();

// lookup_rule_of, looked up once per trait rather than once per member.
consteval lookup_rule function_lookup_rule_for(std::meta::info trait) {
    return extract<lookup_rule>(substitute(^^lookup_rule_of, {dealias(remove_const(trait))}));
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
    // An empty set has no call operator, so nothing can call it.
    if (set == ^^overload_set<>) {
        return false;
    }
    std::vector args{std::meta::reflect_constant(set),
                     std::meta::reflect_constant(require_noexcept), self,
                     std::meta::reflect_constant(check_ret)};
    append(args, parameters_of(sig));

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
    append(expected, parameters_of(sig));

    for (const auto member : impl_overloads_named(impl, impl_member_info(info))) {
        if (!is_function(member) || is_deleted(member)) {
            continue;
        }
        if (parameter_types_of(member) == expected) {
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
        for (const auto member : all_members_of(type)) {
            if (is_function(member) && has_identifier(member) &&
                identifier_of(member) == std::string_view{info.identifier} &&
                is_strictly_compatible(member, sig, type)) {
                return true;
            }
        }
        return false;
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
        if (!is_setting_type(remove_cv(type_of(member)))) {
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

    for (const auto param : parameters_of(member)) {
        if (remove_cvref(type_of(param)) == remove_const(trait)) {
            return "parameters of the trait's own type are not allowed in a trait definition";
        }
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
    append(types, parameter_types_of(member));
    std::vector<std::meta::info> ducks{};
    for (const auto type : types) {
        if (is_duck_or_ptr(decay(type))) {
            ducks.push_back(decay(type));
        }
    }
    return ducks;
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
    if (extract<bool>(substitute(^^is_like, {trait})) || contains(visiting, trait)) {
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
        if (!is_setting_type(type)) {
            continue;
        }
        if (contains(declared_settings, type)) {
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
        return static_trait_issue{static_string<Trait>(issue->message), issue->from};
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
    const auto is_interface_member = [=](std::meta::info member) {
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
    };
    const auto keep = [=](std::meta::info member) {
        if (!is_interface_member(member)) {
            return false;
        }
        if (is_const(trait) && !is_copy_constructor(member) && !is_const(member)) {
            return false;
        }
        return !using_like ||
               extract<bool (*)(std::meta::info)>(template_arguments_of(trait)[1])(member);
    };

    std::vector<std::meta::info> ret{};
    for (const auto member : starting_list) {
        if (keep(member)) {
            ret.push_back(member);
        }
    }

    if (!using_like) {
        for (const auto base : bases_of(trait, ctx)) {
            const auto base_type = type_of(base);
            append(ret, all_trait_members(is_const(trait) ? add_const(base_type) : base_type));
        }
    }

    return ret;
}

template <typename Trait>
constexpr inline auto members_for = static_array<Trait>(all_trait_members(^^Trait));

// members_for the trait, computed once per trait.
consteval std::span<const std::meta::info> trait_members(std::meta::info trait) {
    return extract<const std::span<const std::meta::info>&>(substitute(^^members_for, {trait}));
}

consteval bool matches_operator(std::meta::info type, std::meta::info op_member) {
    const auto member_op = operator_of(op_member);

    const auto obj_type = is_const(op_member) ? add_const(type) : type;
    const auto ref_type = is_rvalue_reference_qualified(op_member) ? add_rvalue_reference(obj_type)
                                                                   : add_lvalue_reference(obj_type);

    const auto param_types = parameter_types_of(op_member);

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
    for (const auto member : members) {
        if (!satisfies_member(type, trait, member)) {
            return false;
        }
    }
    return true;
}

consteval bool satisfies_trait(std::meta::info type, std::meta::info trait) {
    return satisfies_trait(type, trait, trait_members(trait));
}

// Whether Type satisfies Trait, checked once for every spelling of Type (T&,
// const T&, ...) that decays to it.
template <std::meta::info Type, typename Trait>
constexpr inline bool satisfies_trait_v = satisfies_trait(Type, ^^Trait, members_for<Trait>);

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

// A static string, so comparing and copying names doesn't build std::strings,
// which is slow to constant-evaluate.
consteval std::string_view pretty_name_of(std::meta::info member) {
    if (is_operator_function(member)) {
        return std::define_static_string(operator_to_string(member));
    } else {
        return identifier_of(member);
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
    const auto any_named = [=](const std::vector<std::meta::info>& candidates) {
        for (const auto candidate : candidates) {
            if (named(candidate)) {
                return true;
            }
        }
        return false;
    };
    if (!any_named(all_members_of(type))) {
        constexpr static auto unchecked = std::meta::access_context::unchecked();
        const bool hidden =
            any_named(recursive_search(type, std::meta::members_of, unchecked, unchecked));
        return name + (hidden ? " is not public" : " is not a member");
    }
    if (function_lookup_rule_for(trait) == lookup_rule::strict) {
        return name + " doesn't match exactly (required by lookup_rule::strict)";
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

// Why type doesn't satisfy the trait member, or empty if it does. Not an
// optional: std::optional<std::string> costs every TU a lot to compile.
consteval std::string member_mismatch(std::meta::info type, std::meta::info trait,
                                      std::meta::info member) {
    if (satisfies_member(type, trait, member)) {
        return {};
    }
    if (is_copy_constructor(member)) {
        return std::string{"not copy constructible"};
    }
    if (is_operator_function(member)) {
        return "nothing matches '" + std::string{display_string_of(member)} + "'";
    }
    return function_mismatch(type, trait, member);
}

// Names the first trait member type doesn't satisfy and why, or is empty.
consteval std::string why_not_message(std::meta::info type,
                                      const std::vector<std::meta::info>& traits) {
    for (const auto trait : traits) {
        for (const auto member : trait_members(trait)) {
            if (const auto reason = member_mismatch(type, trait, member); !reason.empty()) {
                return "'" + std::string{display_string_of(type)} + "' doesn't satisfy '" +
                       display_string_of(trait) + "': " + reason;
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
concept satisfies = (detail::report_trait_issue<Traits>() && ...) &&
                    (detail::satisfies_trait_v<decay(^^T), Traits> && ...);

// Why T doesn't satisfy Traits, for a static_assert message. Empty if it does.
template <typename T, typename... Traits>
constexpr std::string_view why_not = [] consteval -> std::string_view {
    if (!(detail::report_trait_issue<Traits>() && ...)) {
        return {};
    }
    return detail::static_string<T>(detail::why_not_message(decay(^^T), {^^Traits...}));
}();

} // namespace rjk

#endif