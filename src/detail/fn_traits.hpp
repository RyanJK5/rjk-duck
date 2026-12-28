#ifndef RJK_FN_TRAITS_HPP
#define RJK_FN_TRAITS_HPP

#include <type_traits>
#include <meta>
#include <vector>

#include "detail/meta_util.hpp"

namespace rjk::detail {

// Allows easy translation between concepts and meta-functions.
template <typename T, auto Func>
concept evaluate = Func(^^T);

template <typename Ret, typename... Args>
using make_func_t = Ret(Args...);

template <std::meta::info Ret, std::meta::info... Args>
// clang-format off
using make_func_meta = make_func_t<typename [:Ret:], typename [:Args:]...>;
// clang-format on

// Creates a function type from its return type followed by its parameter types.
consteval std::meta::info make_func(const std::vector<std::meta::info>& ret_and_args) {
    std::vector<std::meta::info> template_args{};
    for (const auto arg : ret_and_args) {
        template_args.push_back(reflect_constant(arg));
    }
    return dealias(substitute(^^make_func_meta, template_args));
}

// Creates a function type with the given argument as the first.
consteval std::meta::info prepend_arg(std::meta::info to_prepend, std::meta::info func) {
    std::vector ret_and_args{return_type_of(func), to_prepend};
    append(ret_and_args, parameters_of(func));
    return make_func(ret_and_args);
}

// type followed by parameters, as template arguments.
consteval std::vector<std::meta::info> with_first(std::meta::info type,
                                                  const std::vector<std::meta::info>& parameters) {
    std::vector args{type};
    append(args, parameters);
    return args;
}

template <typename T, typename... Args>
concept subscriptable = requires(T t, Args&&... args) { t[std::forward<Args>(args)...]; };

consteval bool is_subscriptable(std::meta::info type,
                                const std::vector<std::meta::info>& parameters) {
    return extract<bool>(substitute(^^subscriptable, with_first(type, parameters)));
}

template <typename T, typename... Args>
using subscript_result_t = decltype(std::declval<T>()[std::declval<Args>()...]);

template <typename T, typename... Args>
constexpr inline bool nothrow_subscript_v = noexcept(std::declval<T>()[std::declval<Args>()...]);

consteval bool is_nothrow_subscriptable(std::meta::info type,
                                        const std::vector<std::meta::info>& parameters) {
    return extract<bool>(substitute(^^nothrow_subscript_v, with_first(type, parameters)));
}

consteval std::meta::info subscript_result(std::meta::info type,
                                           const std::vector<std::meta::info>& parameters) {
    return dealias(substitute(^^subscript_result_t, with_first(type, parameters)));
}
} // namespace rjk::detail

#endif