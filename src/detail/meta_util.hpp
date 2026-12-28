#ifndef RJK_META_UTIL_HPP
#define RJK_META_UTIL_HPP

#include <array>
#include <concepts>
#include <initializer_list>
#include <meta>
#include <vector>

namespace rjk::detail {

template <typename... Callables>
struct overload_set : Callables... {
    using Callables::operator()...;
};

// define_static_array and define_static_string, called with template arguments
// to depend on. GCC instantiates them as soon as it sees a call that doesn't
// depend on a template parameter, even in a template, so every TU paid for them.
template <typename... Dependent, typename R>
consteval auto static_array(R&& range) {
    return std::define_static_array(std::forward<R>(range));
}

template <typename... Dependent, typename R>
consteval auto static_string(R&& range) {
    return std::define_static_string(std::forward<R>(range));
}

// Every append goes through this one append_range specialization, since each
// one costs every TU compile time. Pushing back one at a time compiles faster
// but evaluates slower, for every duck.
consteval void append(std::vector<std::meta::info>& to, const std::vector<std::meta::info>& from) {
    to.append_range(from);
}

// Searches the given type using search_func, and also all of the bases of that
// type.
consteval std::vector<std::meta::info> recursive_search(std::meta::info type, auto search_func,
                                                        std::meta::access_context ctx,
                                                        auto... search_args) {
    auto result = search_func(type, search_args...);
    for (const auto base : bases_of(type, ctx)) {
        append(result, recursive_search(type_of(base), search_func, ctx, search_args...));
    }
    return result;
}

// goes through all members of a class, including its base classes' members.
consteval std::vector<std::meta::info> all_members_of(std::meta::info class_type) {
    const auto ctx = std::meta::access_context::unprivileged();

    return recursive_search(class_type, std::meta::members_of, ctx, ctx);
}

// returns a vector of the provided type and all of its bases, all the way up
// the inheritance chain.
consteval std::vector<std::meta::info> family_tree_for(std::meta::info class_type) {
    const auto ctx = std::meta::access_context::unprivileged();

    return recursive_search(class_type, [](auto base) { return std::vector{base}; }, ctx);
}

// 0, 1, ..., N - 1, to expand over with template for.
template <std::size_t N>
constexpr inline auto indices = [] {
    std::array<std::size_t, N> is{};
    for (std::size_t i{}; i < N; ++i) {
        is[i] = i;
    }
    return is;
}();

consteval std::vector<std::meta::info> parameter_types_of(std::meta::info function) {
    std::vector<std::meta::info> types{};
    for (const auto param : parameters_of(function)) {
        types.push_back(type_of(param));
    }
    return types;
}

consteval bool contains(const std::vector<std::meta::info>& infos, std::meta::info info) {
    for (const auto i : infos) {
        if (i == info) {
            return true;
        }
    }
    return false;
}

template <std::meta::info>
struct meta_wrapper_helper {};

// Copied from https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2026/p4032r1.html#implementation
consteval std::strong_ordering compare_meta_info(std::meta::info a, std::meta::info b) {
    constexpr static auto is_exactly_type = [](std::meta::info i) {
        return is_type(i) && !is_type_alias(i);
    };
    if (is_exactly_type(a) && is_exactly_type(b)) {
        // ensure that on types meta::info ordering is consistent with type_order
        const auto ordering_info = substitute(^^std::type_order_v, {a, b});
        return extract<const std::strong_ordering&>(ordering_info);
    } else if (!is_exactly_type(a) && !is_exactly_type(b)) {
        // indirect through helper class template for non-type reflections
        const auto ordering_info =
            substitute(^^std::type_order_v,
                       {
                           substitute(^^meta_wrapper_helper, {std::meta::reflect_constant(a)}),
                           substitute(^^meta_wrapper_helper, {std::meta::reflect_constant(b)}),
                       });
        return extract<const std::strong_ordering&>(ordering_info);
    } else {
        // non-types compare less than types
        return is_exactly_type(a) <=> is_exactly_type(b);
    }
}

// Sorts by compare_meta_info. An insertion sort: there are only a few traits,
// and it's much cheaper to compile than std::ranges::sort.
consteval std::vector<std::meta::info> sorted(std::vector<std::meta::info> infos) {
    for (std::size_t i{1}; i < infos.size(); ++i) {
        for (std::size_t j{i}; j > 0 && std::is_lt(compare_meta_info(infos[j], infos[j - 1]));
             --j) {
            std::swap(infos[j], infos[j - 1]);
        }
    }
    return infos;
}

template <std::integral IndexT>
consteval std::string index_to_string(IndexT index) {
    constexpr static IndexT zero{0};
    constexpr static IndexT ten{10};

    if (index == zero)
        return std::string{'0'};
    std::string digits{};
    while (index > zero) {
        digits.insert(digits.begin(), '0' + static_cast<char>(index % ten));
        index /= ten;
    }
    return digits;
}

// prefix followed by the indices, separated by '_', e.g. "slot_0_1". Built in
// a char array: each std::string operation is slow to constant-evaluate, and
// these names are made for every table field.
consteval std::string indexed_name(std::string_view prefix,
                                   std::initializer_list<std::size_t> indices) {
    char buffer[64]{};
    std::size_t length{};
    for (const auto c : prefix) {
        buffer[length++] = c;
    }
    bool first{true};
    for (auto index : indices) {
        if (!first) {
            buffer[length++] = '_';
        }
        first = false;
        char digits[20]{};
        std::size_t count{};
        do {
            digits[count++] = static_cast<char>('0' + index % 10uz);
            index /= 10uz;
        } while (index > 0uz);
        while (count > 0uz) {
            buffer[length++] = digits[--count];
        }
    }
    return std::string(buffer, length);
}

consteval std::size_t string_to_index(std::string_view str) {
    std::size_t result{};
    for (const auto c : str) {
        result *= 10uz;
        result += static_cast<std::size_t>(c - '0');
    }
    return result;
}
} // namespace rjk::detail

#endif
