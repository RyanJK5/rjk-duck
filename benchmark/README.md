## Table of Contents

* [Dispatch Benchmark](#dispatch-benchmark)
* [Lifetime Benchmark](#lifetime-benchmark)
* [Heterogeneous Container Benchmark](#heterogeneous-container-benchmark)
* [Assembly Comparison](#assembly-comparison)

This document contains explanations and discussions of various benchmarks comparing
`rjk::duck` against alternative approaches to solving similar problems.
Currently, we compare against virtual functions, `std::function`, and the
type erasure libraries [AnyAny](https://github.com/kelbon/AnyAny) and
[proxy](https://github.com/ngcpp/proxy).

The source code, written using Google Benchmark, is available for all benchmarks in
the subfolders of this directory.

# Dispatch Benchmark

Here we compare `std::unique_ptr`, `std::function`, and `rjk::duck`'s
performance executing single-function virtual dispatch. The implementation
includes a header with factory functions for each of the types, and an
implementation file that controls the runtime type returned from the factory
functions.

This is a very simple benchmark. It tests the types' ability to dispatch
through the same object repeatedly. The regular access pattern likely
causes aggressive optimization from the hardware, and therefore cannot
be considered conclusive in the general case.

For `rjk::duck`, we also inspect its performance when the indirect call
is inlined, like so:

```c++
template <bool Direct = false>
struct Trait {
    [[=rjk::direct(Direct)]]
    auto getData() const -> int;
};

using InlinedDuck = rjk::duck<Trait<true>>;
```

For more information about how this might change `rjk::duck`, see 
[05_performance_tuning.md](../docs/ducks/05_performance_tuning.md).

All source code is available in the [dispatch](./dispatch/) directory.

### Discussion

All six types dispatched in roughly one nanosecond, and the differences between them
were too small to be explained by the generated code. For instance, `rjk::duck` and
`std::unique_ptr` execute the same two instructions at the call site, but measured
0.2 ns apart. At this scale, the results suggest the optimizer and the hardware are
able to predict the behavior of each of the benchmarks, so this benchmark cannot
distinguish between them. See the [assembly comparison](#assembly-comparison) for a
closer look at dispatch, and the
[heterogeneous container benchmark](#heterogeneous-container-benchmark) for dispatch
that the hardware can't predict.

# Lifetime Benchmark

The lifetime benchmark computes the amortized cost of constructing
and destructing a `std::unique_ptr<ICounter>`, `rjk::duck<Counter>`,
and `std::function<int()>`. We measure the cost of these operations
across objects of various sizes to demonstrate the effects of small
buffer optimization (SBO). A trivially constructible and destructible type was
used to isolate construction and destruction without any noise from other operations.

All source code is available in [benchmark.cpp](lifetime/benchmark.cpp).

### Summary Table

| Type              | Buffer size |
|-------------------|------------:|
| `rjk::duck`       |    24 bytes |
| `std::function`   |    16 bytes |
| `aa::any_with`    |    40 bytes |
| `pro::proxy`      |    16 bytes |
| `std::unique_ptr` |        none |

### Discussion

The results illustrate that type-erased containers outperform
direct heap allocation when using SBO. Objects that fit in the buffer were
constructed and destroyed in roughly 1-2 ns, while objects that required
allocation took roughly 6-10 ns, regardless of the type used. Beyond the size
of each type's buffer, the differences between them were within noise.

# Heterogeneous Container Benchmark

Here we iterate a `std::vector` of type-erased objects, summing the result of one
`const` member function on each. We compare `std::unique_ptr` to a virtual base,
`rjk::duck`, AnyAny, and proxy. The concrete types are built in a separate translation
unit so the compiler can't see them.

Each type is measured with:

* 1, 2, 4, 16 and 64 distinct concrete types in the vector, spread evenly.
* 1,024 and 65,536 elements, so the data fits in the fastest caches or spills out of
  them.
* The concrete types either grouped together, or shuffled with a fixed seed, so the
  indirect call is either almost always predicted or hard to predict.
* Objects of 16 bytes, which fit in every type's small buffer, or 64 bytes, which fit
  in none of them. `std::unique_ptr` allocates both.

All source code is available in the [container](./container/) directory.

### Discussion

How many concrete types the vector held, and in what order, had the largest effect.
Grouped elements took roughly 2-3 ns per element when they fit in the buffer, no
matter how many types there were. With 65,536 shuffled elements, the cost grew with
the number of types, from roughly 6-10 ns per element with two types to roughly
10-18 ns with 64, as fewer calls could be predicted. A container that holds only a
few types, or keeps them sorted, will dispatch far faster than one that mixes many.

With 1,024 shuffled elements, the cost did not grow steadily. Four types were
consistently about twice as fast as two or sixteen, likely because the hardware can
partially learn a sequence that repeats on every pass. Explaining this would need
hardware performance counters.

When the calls were predictable and the elements didn't fit in cache, storing objects
in the buffer mattered. Small objects took roughly 2 ns per element with `rjk::duck`,
AnyAny and proxy, while large objects, which they had to allocate, took roughly
1.5-2.5 times as long. With 1,024 elements, object size made no measurable difference.

Some differences between libraries were consistent across runs. With 65,536 shuffled
elements, proxy was roughly 1.5 times faster than `std::unique_ptr`, with `rjk::duck`
and AnyAny in between. With large, grouped objects, `std::unique_ptr` was faster than
the type-erased containers. These differences would also need hardware performance
counters to explain, so this benchmark should not be read as ranking the libraries.

The objects are allocated in order, so heap-allocated objects are likely laid out
contiguously. This is the best case for pointer chasing, and a long-lived container
with scattered allocations will likely see a larger difference.

# Assembly Comparison

In this section, we will compare the generated assembly for single-function dispatch
through `rjk::duck`, both with and without inlining, against virtual functions,
`std::function`, [AnyAny](https://github.com/kelbon/AnyAny) (v1.2.1), and
[proxy](https://github.com/ngcpp/proxy) (4.1.0).

All experiments were conducted on [Compiler Explorer](https://godbolt.org/z/vh3zx4rPq)
using both `x86-64 gcc (trunk)` and `ARM64 gcc (trunk)`. Compiler Explorer does not
provide AnyAny, so its headers were added to the source, and it is left out of the link.
The following command-line arguments were used:

```
-std=c++26 -freflection -O3 -fno-rtti -DNDEBUG
```

RTTI was disabled to prevent as much noise as possible in the generated assembly.
Exceptions remain enabled because AnyAny requires them. `NDEBUG` removes `rjk::duck`'s
debug assertion that it holds an object.

At the time of writing, all assembly generation is from `rjk::duck`
[version 0.3.0](https://github.com/RyanJK5/rjk-duck/releases/tag/v0.3.0).

The generated assembly of the following functions will be compared:

```c++
struct Trait {
    int foo() const;
};

struct DirectTrait {
    [[=rjk::direct]] int foo() const;
};

struct ITrait {
    virtual int foo() const = 0;
};

anyany_method(foo, (const& self) requires(self.foo()) -> int);
using AnyAny = aa::any_with<foo>;

PRO_DEF_MEM_DISPATCH(MemFoo, foo);
struct Facade : pro::facade_builder
    ::add_convention<MemFoo, int() const>
    ::build {};

int duck(const rjk::duck<Trait>& d) {
    return d.foo();
}

int direct_duck(const rjk::duck<DirectTrait>& d) {
    return d.foo();
}

int virtual_call(const ITrait& t) {
    return t.foo();
}

int function(const std::function<int()>& f) {
    return f();
}

int anyany(const AnyAny& a) {
    return a.foo();
}

int proxy(const pro::proxy<Facade>& p) {
    return p->foo();
}
```

### Summary Table

| Function       | x86-64 instructions | ARM64 instructions |
|----------------|--------------------:|-------------------:|
| `duck`         |                   2 |                  4 |
| `direct_duck`  |                   1 |                  2 |
| `virtual_call` |                   2 |                  4 |
| `function`     |                   3 |                  4 |
| `anyany`       |                   4 |                  4 |
| `proxy`        |                   1 |                  2 |

### x86-64

```asm
; In all examples, rdi initially holds the 'this' pointer
"duck(rjk::duck<Trait> const&)":
        mov     rax, QWORD PTR [rdi+24] ; Load vtable
        jmp     [QWORD PTR [rax+48]]    ; Look up function pointer and jump
"direct_duck(rjk::duck<DirectTrait> const&)":
        jmp     [QWORD PTR [rdi+24]]    ; Jump to the inlined function pointer
"virtual_call(ITrait const&)":
        mov     rax, QWORD PTR [rdi]    ; Load vtable
        jmp     [QWORD PTR [rax]]       ; Look up function pointer and jump
"function(std::function<int ()> const&)":
        cmp     QWORD PTR [rdi+16], 0   ; Check if the object is empty
        je      .L7                     ; If null, jump below for exception
        jmp     [QWORD PTR [rdi+24]]    ; Jump to the function pointer
"function(std::function<int ()> const&) [clone .cold]":
.L7:
        push    rax
        call    "std::__throw_bad_function_call()"
"anyany(aa::basic_any<std::allocator<std::byte>, 40ul, aa::destroy, foo> const&)":
        mov     rax, QWORD PTR [rdi]    ; Load vtable
        mov     rdi, QWORD PTR [rdi+8]  ; Load the erased object
        mov     rax, QWORD PTR [rax+8]  ; Load function pointer
        jmp     rax                     ; Jump to the function
"proxy(pro::v4::proxy<Facade> const&)":
        jmp     [QWORD PTR [rdi+8]]     ; Jump to the inlined function pointer
```

### ARM64

```asm
; In all examples, x0 initially holds the 'this' pointer
duck(rjk::duck<Trait> const&):
        ldr     x1, [x0, 24]  ; Load vtable pointer
        ldr     x1, [x1, 48]  ; Load function pointer
        mov     x16, x1       ; ARM calling convention
        br      x16           ; Call the function pointer
direct_duck(rjk::duck<DirectTrait> const&):
        ldr     x16, [x0, 24] ; Load the inlined function pointer
        br      x16           ; Call the function pointer
virtual_call(ITrait const&):
        ldr     x1, [x0]      ; Load vtable pointer
        ldr     x1, [x1]      ; Load function pointer
        mov     x16, x1       ; ARM calling convention
        br      x16           ; Call the function pointer
function(std::function<int ()> const&):
        ldr     x2, [x0, 16]  ; Load the manager pointer
        cbz     x2, .L10      ; If null, jump below for exception
        ldr     x16, [x0, 24] ; Load the function pointer
        br      x16           ; Call the function pointer
.L10:
        stp     x29, x30, [sp, -16]!
        mov     x29, sp
        bl      std::__throw_bad_function_call()
anyany(aa::basic_any<std::allocator<std::byte>, 40ul, aa::destroy, foo> const&):
        ldp     x1, x0, [x0]  ; Load vtable pointer and the erased object
        ldr     x1, [x1, 8]   ; Load function pointer
        mov     x16, x1       ; ARM calling convention
        br      x16           ; Call the function pointer
proxy(pro::v4::proxy<Facade> const&):
        ldr     x16, [x0, 8]  ; Load the inlined function pointer
        br      x16           ; Call the function pointer
```

### Discussion

`rjk::duck` passes its own address to the function, so the object doesn't need to be
loaded first, and `this` is forwarded as-is. As a result, `duck` generates the same
instructions as `virtual_call` on both architectures, with two dependent loads before
the jump. Only the offset of the vtable differs, since `rjk::duck` keeps its small
buffer first.

`direct_duck` avoids loading a vtable, so it dispatches with a single load from the `duck`
itself. This comes at the cost of an additional pointer being stored flatly in the `duck`.
`proxy` stores the function pointer of its single-convention facade in the same way, and
generates equivalent assembly. `std::function` also stores its function pointer directly,
but must check that it isn't empty first. The lack of an empty state for `rjk::duck`
prevents this branching overhead. Though debug assertions are provided, this makes
dispatch slightly more dangerous in release builds.

AnyAny stores a pointer to its object, even when the object is in its buffer, so it must
load that pointer before dispatching, in addition to its vtable and function pointer.

x86 permits an indirect jump to take a memory operand directly, whereas ARM's branch
instruction can only accept a register. This is why most examples generate more
instructions on ARM, though the number of loads is the same. AnyAny is the exception,
since ARM's `ldp` instruction loads both its vtable and object pointers at once.

This constrained example does not allow the compiler to perform most optimizations,
and therefore cannot be considered conclusive for standard use-cases.

> [!NOTE]
> `rjk::duck_view` points to its object instead of storing it, so its calls pass that
> pointer instead of the view's own address.
