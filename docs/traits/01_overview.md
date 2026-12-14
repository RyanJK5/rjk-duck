# Traits

Traits are the fundamental building block of the duck library. Their primary purpose is
to specify the **interface** for ducks. They add functionality on top of the general member functions
that ducks have. 

## Basics

Traits are expected to contain *only* non-static member functions, which represent the interface. For example,
consider `MyTrait`:

```c++
struct MyTrait {
    auto foo() -> int;
    auto bar(bool someParam) -> int;
};
```

This defines an interface with member functions `foo` and `bar`. Note that the member
functions are only *declared*, not *defined*. Any definition for a member function in a trait will
be ignored.

> [!NOTE]
> Both trailing return and regular return syntax are accepted. For consistency,
> this library uses trailing return types.

Traits entirely respect `const` and reference-qualification.

A type is considered to satisfy a trait if it defines all of the requisite member functions
declared in the trait's interface. This can be verified using the `rjk::satisfies` concept:

```c++
struct Fooable {
    auto foo() -> int;
};

struct MyStruct {
    auto foo() -> int { return 25; }
};

struct MyOtherStruct {
    auto foo(int input) -> int { return input * 2; }
};

static_assert(rjk::satisfies<MyStruct, Fooable>);
static_assert(!rjk::satisfies<MyOtherStruct, Fooable>);
```

`rjk::why_not` says why a type doesn't satisfy its traits, as a `static_assert` message:

```c++
static_assert(rjk::satisfies<MyOtherStruct, Fooable>, rjk::why_not<MyOtherStruct, Fooable>);
// error: static assertion failed: 'MyOtherStruct' doesn't satisfy 'Fooable': 'foo' can't be
// called with the trait's parameters
```

## Copyability

If a trait has an **user-declared** default copy constructor,
it will require that all types passed in be copy constructible. It's the only constructor,
destructor or assignment operator a trait may declare, so a deleted copy constructor or a
defaulted move constructor is an error.

```c++
struct copyable {
    copyable(const copyable&) = default;
};

struct Struct1 {};

static_assert(rjk::satisfies<Struct1, copyable>);

struct Struct2 {
    Struct2(const Struct2&) = delete;
};
static_assert(!rjk::satisfies<Struct2, copyable>);

struct Struct3 {
    Struct3(const Struct3) = default;
    Struct3& operator=(const Struct3&) = delete;
};
// Struct3 is still copy constructible, so this is OK
static_assert(rjk::satisfies<Struct3, copyable>);
```

The `copyable` trait from above is provided by this library as `rjk::copyable` for your convenience.

## Invalid Traits

Only public members and public bases are checked. A duck type in a trait's signatures, like a
`clone` returning `rjk::duck<Other>`, must have valid traits too. `rjk::trait<T>` checks these rules
without a compile error.
All of the following are ill-formed:

```c++
struct TraitA {
    template <typename T>
    auto doSmth(T) -> void; // member function template
};

struct TraitB {
    static auto doSmth() -> void; // static function
};

struct TraitC {
    auto doSmth(const char*, ...) -> void; // C-style variadic function
};

struct TraitD {
    int someMember; // data member other than rjk::options or rjk::lookup_rule
};

struct TraitE {
    auto operator==(const TraitE&) const -> bool; // parameter of the trait's own type
};

struct TraitF {
    ~TraitF(); // constructor or destructor
};

struct TraitG {
    explicit operator bool() const; // conversion function
};

struct TraitH {
    auto operator=(const TraitH&) -> TraitH&; // copy or move assignment
};
```
