#ifndef RJK_ERASED_OBJECT_HPP
#define RJK_ERASED_OBJECT_HPP

#include <cassert>

#include "detail/vtable_caller.hpp"
#include "detail/duck_base.hpp"

#include <concepts>
#include <memory>
#include <utility>

// erased_object is effectively an implementation of a standard type-erased container
// like std::any. The primary use is in rjk::duck, where we use this to store
// the underlying data.
namespace rjk::detail {

template <typename T, typename Alloc, typename... Args>
constexpr T* heap_construct(Alloc& alloc, Args&&... args) {
    using traits = std::allocator_traits<Alloc>;

    auto* obj = traits::allocate(alloc, 1);
#ifdef __cpp_exceptions
    try {
        traits::construct(alloc, obj, std::forward<Args>(args)...);
    } catch (...) {
        traits::deallocate(alloc, obj, 1);
        throw;
    }
#else
    traits::construct(alloc, obj, std::forward<Args>(args)...);
#endif
    return obj;
}

template <typename T, typename Alloc>
constexpr void heap_destroy(Alloc& alloc, T* obj) {
    using traits = std::allocator_traits<Alloc>;
    traits::destroy(alloc, obj);
    traits::deallocate(alloc, obj, 1);
}

// How a T is kept in a Storage: built in its buffer if FitsBuffer, otherwise
// on the heap. These only depend on T, Storage and Allocator, so the tables of
// a duck, its traits and their const versions share one copy of each.
template <typename T, typename Storage, typename Allocator, bool FitsBuffer>
struct storage_functions {
    using traits = std::allocator_traits<Allocator>;
    using rebound_t = traits::template rebind_alloc<T>;
    using rebound_traits = traits::template rebind_traits<T>;

    // Destroying a buffered T does nothing when it's trivially destructible
    // and the allocator doesn't destroy objects itself.
    constexpr static bool destroy_is_noop =
        std::is_trivially_destructible_v<T> &&
        !requires(rebound_t& alloc, T* obj) { alloc.destroy(obj); };

    // Builds a T in dest through the allocator, which also allocates it
    // unless it's buffered.
    template <typename... Args>
    constexpr static void create(const Allocator& alloc, Storage& dest, Args&&... args) {
        rebound_t rebound{alloc};
        if !consteval {
            if constexpr (FitsBuffer) {
                rebound_traits::construct(rebound, reinterpret_cast<T*>(dest.start_buffer()),
                                          std::forward<Args>(args)...);
                return;
            }
        }

        dest.ptr = heap_construct<T>(rebound, std::forward<Args>(args)...);
    }

    constexpr static void destroy(Storage& storage, const Allocator& alloc) noexcept {
        if !consteval {
            if constexpr (FitsBuffer) {
                if constexpr (!destroy_is_noop) {
                    rebound_t rebound{alloc};
                    rebound_traits::destroy(
                        rebound, std::launder(reinterpret_cast<T*>(storage.buffer.data())));
                }
                storage.ptr = nullptr;
                return;
            }
        }

        rebound_t rebound{alloc};
        heap_destroy(rebound, static_cast<T*>(storage.ptr));
        storage.ptr = nullptr;
    }

    constexpr static void relocate(Storage& src, Storage& dest, const Allocator& alloc) noexcept {
        if !consteval {
            if constexpr (FitsBuffer) {
                rebound_t rebound{alloc};
                T* obj = std::launder(reinterpret_cast<T*>(src.buffer.data()));
                rebound_traits::construct(rebound, reinterpret_cast<T*>(dest.start_buffer()),
                                          std::move(*obj));
                if constexpr (!destroy_is_noop) {
                    rebound_traits::destroy(rebound, obj);
                }
                src.ptr = nullptr;
                return;
            }
        }

        dest.ptr = src.ptr;
        src.ptr = nullptr;
    }

    // Whether moving a T into a storage can't throw, as in erased_object::nothrow_create.
    constexpr static bool nothrow_move = FitsBuffer &&
                                         is_nothrow_allocator_constructible<rebound_t, T, T> &&
                                         noexcept(std::declval<rebound_t&>().allocate(1uz));

    constexpr static void move(void* src, Storage& dest,
                               const Allocator& alloc) noexcept(nothrow_move) {
        create(alloc, dest, std::move(*std::launder(static_cast<T*>(src))));
    }

    constexpr static void copy(const void* src, Storage& dest, const Allocator& alloc) {
        create(alloc, dest, *std::launder(static_cast<const T*>(src)));
    }
};

template <typename DuckVtableGenerator>
class erased_object {
private:
    using caller = vtable_caller<DuckVtableGenerator, typename DuckVtableGenerator::owning_table>;
    using options = options_data<DuckVtableGenerator>;
    using storage_type = DuckVtableGenerator::storage_type;

    template <typename OtherVtableGen>
    friend class erased_object;

    friend DuckVtableGenerator;

public:
    using allocator_type = options::allocator;

    using traits = std::allocator_traits<allocator_type>;

    constexpr static bool pocca = traits::propagate_on_container_copy_assignment::value;

    constexpr static bool pocma = traits::propagate_on_container_move_assignment::value;

    constexpr static bool pocs = traits::propagate_on_container_swap::value;

    constexpr static bool always_equal = traits::is_always_equal::value;

public:
    template <typename T>
    constexpr static bool fits_sbo = DuckVtableGenerator::template fits_buffer<T>;

    // Whether building a T from Args can't throw at runtime: it goes in the
    // buffer, and the allocator constructs it without throwing.
    template <typename T, typename... Args>
    constexpr static bool nothrow_in_buffer =
        fits_sbo<T> &&
        is_nothrow_allocator_constructible<typename traits::template rebind_alloc<T>, T, Args...>;

    template <typename T>
    constexpr static bool nothrow_allocate =
        noexcept(std::declval<typename traits::template rebind_alloc<T>&>().allocate(1uz));

    // Whether building a T from Args can't throw. During constant evaluation
    // every object is allocated, so allocating mustn't throw either.
    template <typename T, typename... Args>
    constexpr static bool nothrow_create = nothrow_in_buffer<T, Args...> && nothrow_allocate<T>;

    // Whether this erased_object can take over another's object as-is: only
    // if both would store it in the same place, with the same allocator type.
    template <typename OtherVtableGen>
    constexpr static bool can_take_over =
        std::same_as<allocator_type, typename erased_object<OtherVtableGen>::allocator_type> &&
        options::sbo_size == options_data<OtherVtableGen>::sbo_size &&
        options::sbo_alignment == options_data<OtherVtableGen>::sbo_alignment;

    template <typename T, typename... Args>
    constexpr explicit erased_object(const allocator_type& alloc, std::in_place_type_t<T>,
                                     Args&&... args) noexcept(nothrow_create<T, Args...>)
        : m_caller(&DuckVtableGenerator::template owning_vtable<T>), m_alloc(alloc) {
        create<T>(m_alloc, m_storage, std::forward<Args>(args)...);
    }

    template <typename T, typename... Args>
    constexpr void emplace(Args&&... args) noexcept(nothrow_create<T, Args...>) {
        const caller new_caller{&DuckVtableGenerator::template owning_vtable<T>};

        if !consteval {
            if constexpr (nothrow_in_buffer<T, Args...>) {
                // Construction can't fail, so build directly in place.
                m_caller.destroy(m_storage, m_alloc);
                create<T>(m_alloc, m_storage, std::forward<Args>(args)...);
                m_caller = new_caller;
                return;
            }
        }

        // Construct the new object before destroying the old one, so a
        // throwing constructor leaves *this unchanged.
        storage_type tmp;
        create<T>(m_alloc, tmp, std::forward<Args>(args)...);
        adopt(tmp, new_caller, m_alloc);
    }

    constexpr erased_object(const erased_object& other)
        requires(DuckVtableGenerator::can_copy)
        : erased_object(traits::select_on_container_copy_construction(other.m_alloc), other) {}

    constexpr erased_object(const allocator_type& alloc, const erased_object& other)
        requires(DuckVtableGenerator::can_copy)
        : m_caller(other.m_caller), m_alloc(alloc) {
        m_caller.copy(other.get(), m_storage, m_alloc);
    }

    template <typename OtherVtableGen>
    constexpr erased_object(const erased_object<OtherVtableGen>& other, const auto* vtable)
        requires(DuckVtableGenerator::can_copy)
        : erased_object(other, vtable,
                        traits::select_on_container_copy_construction(other.m_alloc)) {}

    template <typename OtherVtableGen>
    constexpr erased_object(const erased_object<OtherVtableGen>& other, const auto* vtable,
                            const allocator_type& alloc)
        requires(DuckVtableGenerator::can_copy)
        : m_caller(vtable), m_alloc(alloc) {
        m_caller.copy(other.get(), m_storage, m_alloc);
    }

    constexpr erased_object(erased_object&& other) noexcept(always_equal)
        : erased_object(other.m_alloc, std::move(other)) {}

    constexpr erased_object(const allocator_type& alloc,
                            erased_object&& other) noexcept(always_equal)
        : m_caller(other.m_caller), m_alloc(alloc) {
        take_from(other);
    }

    template <typename OtherVtableGen>
    constexpr erased_object(erased_object<OtherVtableGen>&& other,
                            const auto* vtable) noexcept(can_take_over<OtherVtableGen>)
        : erased_object(std::move(other), vtable, other.m_alloc) {}

    template <typename OtherVtableGen>
    constexpr erased_object(erased_object<OtherVtableGen>&& other, const auto* vtable,
                            const allocator_type& alloc) noexcept(always_equal &&
                                                                  can_take_over<OtherVtableGen>)
        : m_caller(vtable), m_alloc(alloc) {
        take_from(other);
    }

    constexpr erased_object& operator=(const erased_object& other)
        requires(DuckVtableGenerator::can_copy)
    {
        if (this == &other) {
            return *this;
        }

        // Copy into a temporary first: if the copy throws, *this is left
        // untouched.
        const allocator_type& copy_alloc = pocca ? other.m_alloc : m_alloc;
        storage_type tmp;
        other.m_caller.copy(other.get(), tmp, copy_alloc);
        adopt(tmp, other.m_caller, copy_alloc);
        if constexpr (pocca) {
            m_alloc = other.m_alloc;
        }

        return *this;
    }

    constexpr erased_object& operator=(erased_object&& other) noexcept(always_equal || pocma) {
        if (this == &other) {
            return *this;
        }

        if constexpr (always_equal || pocma) {
            adopt(other.m_storage, other.m_caller, other.m_alloc);
            if constexpr (pocma) {
                m_alloc = std::move(other.m_alloc);
            }
        } else if (m_alloc == other.m_alloc) {
            adopt(other.m_storage, other.m_caller, other.m_alloc);
        } else {
            // Move into a temporary first, so a throwing move leaves *this
            // untouched.
            storage_type tmp;
            other.m_caller.move(other.get(), tmp, m_alloc);
            other.m_caller.destroy(other.m_storage, other.m_alloc);
            adopt(tmp, other.m_caller, m_alloc);
        }

        other.m_caller.reset();

        return *this;
    }

    // Every object is on the heap in constant evaluation, where the buffer
    // can't hold one.
    constexpr storage_kind get_kind() const noexcept {
        if consteval {
            if (m_caller.get_kind() == storage_kind::buffered) {
                return storage_kind::heap;
            }
        }
        return m_caller.get_kind();
    }

    constexpr void swap(erased_object& other) noexcept(always_equal || pocs) {
        if (this == &other) {
            return;
        }

        if constexpr (!pocs && !always_equal) {
            // Swapping heap objects between unequal, non-propagating
            // allocators is undefined behavior.
            [[maybe_unused]] const bool neither_on_heap =
                get_kind() != storage_kind::heap && other.get_kind() != storage_kind::heap;
            [[maybe_unused]] const bool equal_allocs = m_alloc == other.m_alloc;
            assert((neither_on_heap || equal_allocs) &&
                   "erased_object::swap: allocators must compare equal unless "
                   "propagate_on_container_swap is true");
        }

        storage_type tmp;
        m_caller.relocate(m_storage, tmp, m_alloc);
        other.m_caller.relocate(other.m_storage, m_storage, other.m_alloc);
        m_caller.relocate(tmp, other.m_storage, m_alloc);

        using std::swap;
        swap(m_caller, other.m_caller);
        if constexpr (pocs) {
            swap(m_alloc, other.m_alloc);
        }
    }

    constexpr ~erased_object() { m_caller.destroy(m_storage, m_alloc); }

    constexpr void* get() noexcept { return address_in(m_storage, get_kind()); }

    constexpr const void* get() const noexcept { return address_in(m_storage, get_kind()); }

    constexpr bool has_value() const noexcept { return m_caller.get_kind() != storage_kind::none; }

    template <typename T>
    constexpr bool has_type() const noexcept {
        return m_caller.template has_type<T>();
    }

    constexpr const auto& callable() const noexcept { return m_caller; }

    constexpr const auto* get_vtable() const noexcept { return m_caller.get_vtable(); }

    // What a duck's owning vtable entries take.
    constexpr storage_type* storage() noexcept { return &m_storage; }

    constexpr const storage_type* storage() const noexcept { return &m_storage; }

    constexpr const allocator_type& get_allocator() const noexcept { return m_alloc; }

private:
    // The object's address. A buffered object's has to be laundered once
    // it's cast to the object's type.
    template <typename Storage>
    constexpr static auto* address_in(Storage& storage, storage_kind kind) noexcept {
        using address_t = std::conditional_t<std::is_const_v<Storage>, const void*, void*>;
        if (kind == storage_kind::buffered) {
            return static_cast<address_t>(storage.buffer.data());
        }
        return static_cast<address_t>(storage.ptr);
    }

    template <typename T>
    using functions_for = storage_functions<T, storage_type, allocator_type, fits_sbo<T>>;

    // Builds a T in dest through the allocator, which also allocates it
    // unless it's buffered.
    template <typename T, typename... Args>
    constexpr static void create(const allocator_type& alloc, storage_type& dest, Args&&... args) {
        functions_for<T>::create(alloc, dest, std::forward<Args>(args)...);
    }

    // Takes other's object, which m_caller describes, leaving other empty.
    template <typename OtherVtableGen>
    constexpr void take_from(erased_object<OtherVtableGen>& other) {
        if constexpr (can_take_over<OtherVtableGen>) {
            if constexpr (always_equal) {
                m_caller.relocate(other.m_storage, m_storage, m_alloc);
            } else if (m_alloc == other.m_alloc) {
                m_caller.relocate(other.m_storage, m_storage, m_alloc);
            } else {
                m_caller.move(other.get(), m_storage, m_alloc);
                other.m_caller.destroy(other.m_storage, other.m_alloc);
            }
        } else {
            m_caller.move(other.get(), m_storage, m_alloc);
            other.m_caller.destroy(other.m_storage, other.m_alloc);
        }

        other.m_caller.reset();
    }

    // Replaces the current object with one that has already been built in
    // another storage of this duck with built_alloc, leaving that storage
    // empty.
    constexpr void adopt(storage_type& built, caller new_caller,
                         const allocator_type& built_alloc) noexcept {
        m_caller.destroy(m_storage, m_alloc);
        new_caller.relocate(built, m_storage, built_alloc);
        m_caller = new_caller;
    }

private:
    storage_type m_storage{};

    caller m_caller;

    [[no_unique_address]] allocator_type m_alloc;
};

template <typename... Traits>
template <typename T>
consteval void vtable_generator<Traits...>::set_storage_functions(owning_table& static_vtable) {
    using functions = erased_object<vtable_generator>::template functions_for<T>;

    static_vtable.kind = erased_object<vtable_generator>::template fits_sbo<T>
                             ? storage_kind::buffered
                             : storage_kind::heap;
    static_vtable.destroy = &functions::destroy;
    static_vtable.relocate = &functions::relocate;
    static_vtable.move = &functions::move;
    if constexpr (can_copy) {
        static_vtable.copy = &functions::copy;
    }
}

} // namespace rjk::detail

#endif
