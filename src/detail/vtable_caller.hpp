#ifndef RJK_VTABLE_CALLER_HPP
#define RJK_VTABLE_CALLER_HPP

#include <optional>

#include "detail/perf_options.hpp"
#include "detail/flag.hpp"
#include "detail/vtable_generator.hpp"

// Abstraction around vtable to support both regular virtual dispatch and
// inlined function calls.

namespace rjk::detail {

// Holds a duck's (owning_table) or duck_view's (view_table) table, along with
// copies of its [[=rjk::direct]] slots.
template <typename VtableGenerator, typename Table>
class vtable_caller {
private:
    constexpr static auto ctx = std::meta::access_context::unprivileged();

    using allocator = options_data<VtableGenerator>::allocator;
    using storage_type = VtableGenerator::storage_type;

    constexpr static bool owning = std::same_as<Table, typename VtableGenerator::owning_table>;

    struct inlined_functions;

    consteval {
        std::vector<std::meta::info> members{};

        template for (constexpr auto trait_index : indices<VtableGenerator::traits.size()>) {
            // clang-format off
            const auto& trait_members = members_for<typename [: VtableGenerator::traits[trait_index] :]>;
            // clang-format on
            for (std::size_t index{}; index < trait_members.size(); ++index) {
                const auto member = trait_members[index];
                if (!is_user_provided(member)) {
                    continue;
                }
                if (detail::is_flag_set(member, direct)) {
                    const auto slot = VtableGenerator::make_vtable_member(
                        member, index_to_slot_name(trait_index, index),
                        owning ? ^^storage_type : ^^void);
                    members.push_back(slot);
                }
            }
        }
        define_aggregate(^^inlined_functions, members);
    }

    constexpr static auto inlined_funcs =
        static_array<VtableGenerator>(nonstatic_data_members_of(^^inlined_functions, ctx));

    consteval static std::optional<std::meta::info> inlined_function(slot_id slot) {
        const auto name = index_to_slot_name(slot.trait_index, slot.member_index);
        for (const auto member : inlined_funcs) {
            if (identifier_of(member) == name) {
                return member;
            }
        }
        return std::nullopt;
    }

    constexpr static const auto& view_of(const Table& table) noexcept {
        if constexpr (owning) {
            return table.view;
        } else {
            return table;
        }
    }

    constexpr static const Table* null_table() noexcept {
        if constexpr (owning) {
            return &VtableGenerator::null_owning_vtable;
        } else {
            return &VtableGenerator::null_vtable;
        }
    }

    // A duck calls its owning table's slots, which take its storage; a view
    // calls its view table's, which take the object's address.
    template <slot_id Slot>
    constexpr static auto slot_of(const Table& table) noexcept {
        if constexpr (owning) {
            return VtableGenerator::template owning_slot<Slot>(table);
        } else {
            return VtableGenerator::template slot<Slot>(table);
        }
    }

    constexpr static inlined_functions
    inline_from_vtable([[maybe_unused]] const Table* table) noexcept {
        inlined_functions ret;
        template for (constexpr auto member : inlined_funcs) {
            constexpr static auto indices = extract_indices(identifier_of(member));
            ret.[:member:] = slot_of<slot_id{indices.trait_index, indices.member_index}>(*table);
        }
        return ret;
    }

public:
    constexpr vtable_caller() noexcept
        : m_inlined(inline_from_vtable(null_table())), m_vtable(null_table()) {}

    constexpr explicit vtable_caller(const Table* table) noexcept
        : m_inlined(inline_from_vtable(table)), m_vtable(table) {}

    constexpr void reset() noexcept { m_vtable = null_table(); }
    constexpr const Table* get_vtable() const noexcept { return m_vtable; }

#ifdef __cpp_rtti
    constexpr const std::type_info& type_id() const noexcept
        requires VtableGenerator::has_rtti
    {
        return VtableGenerator::type_id(view_of(*m_vtable));
    }

    // Compares type_info rather than table or tag addresses, which can differ
    // for the same type across shared libraries.
    template <typename T>
    constexpr bool has_type() const noexcept
        requires VtableGenerator::has_rtti
    {
        return type_id() == typeid(T);
    }
#endif

    template <slot_id Slot, bool Noexcept, typename... Args>
    constexpr decltype(auto) call(auto* underlying, Args&&... args) const noexcept(Noexcept) {
        constexpr static auto inlined = inlined_function(Slot);
        if constexpr (inlined.has_value()) {
            return m_inlined.[:*inlined:](underlying, std::forward<Args>(args)...);
        } else {
            return slot_of<Slot>(*m_vtable)(underlying, std::forward<Args>(args)...);
        }
    }

    constexpr storage_kind get_kind() const noexcept
        requires owning
    {
        return m_vtable->kind;
    }

    constexpr void destroy(storage_type& storage, const allocator& alloc) const noexcept
        requires owning
    {
        m_vtable->destroy(storage, alloc);
    }

    constexpr void relocate(storage_type& src, storage_type& dest,
                            const allocator& alloc) const noexcept
        requires owning
    {
        m_vtable->relocate(src, dest, alloc);
    }

    constexpr void move(void* src, storage_type& dest, const allocator& alloc) const
        requires owning
    {
        m_vtable->move(src, dest, alloc);
    }

    constexpr void copy(const void* src, storage_type& dest, const allocator& alloc) const
        requires owning
    {
        m_vtable->copy(src, dest, alloc);
    }

private:
    [[no_unique_address]] inlined_functions m_inlined;
    const Table* m_vtable;
};

} // namespace rjk::detail

#endif // RJK_VTABLE_CALLER_HPP
