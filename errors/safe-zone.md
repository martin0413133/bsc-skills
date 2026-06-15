# Safe Zone Errors (BSC-E03xx)

BSC's safe zone system (`SAFE` functions and blocks) restricts operations that could lead to undefined behavior. Code in a safe zone cannot perform unsafe casts, access union fields, use raw pointer arithmetic, or call unsafe functions.

---

## BSC-E0301: Unsafe Action in Safe Zone

**Diagnostic:** `err_unsafe_action`

**Message:** `<action> is forbidden in the safe zone`

**Cause:**
You performed an operation that BSC considers unsafe inside a `SAFE` function or block. Unsafe operations include raw pointer arithmetic, calling functions not marked `SAFE`, and certain type punning operations. These operations must be moved to an `UNSAFE` block.

**Example (bad):**
```c
SAFE void f(int *p) {
    p++;  // ERROR: pointer arithmetic is forbidden in the safe zone
}
```

**Fix:**
- Wrap the unsafe operation in an `UNSAFE { }` block
- Refactor to use safe alternatives

```c
SAFE void f_fixed(int *p) {
    UNSAFE {
        p++;  // OK: explicitly marked as unsafe
    }
}
```

**See also:** BSC-E0307

---

## BSC-E0302: Invalid Safe/Unsafe Declaration Position

**Diagnostic:** `err_safe_zone_decl`

**Message:** `'SAFE'|'UNSAFE' can only appear before on function or statement or parenthesized expression`

**Cause:**
You placed `SAFE` or `UNSAFE` in a syntactically invalid position. These qualifiers can only appear on function declarations, before statements (as block qualifiers), or on parenthesized expressions.

**Example (bad):**
```c
int SAFE x = 5;  // ERROR: SAFE can only appear on function or statement
```

**Fix:**
- Move the qualifier to a valid position (function declaration or block statement)

```c
SAFE void f() {   // OK: on function declaration
    // ...
}
void g() {
    SAFE { /* ... */ }  // OK: on block statement
}
```

---

## BSC-E0303: Union Member Access in Safe Zone

**Diagnostic:** `err_union_member_access_in_safe_zone`

**Message:** `access to union field is UNSAFE and requires UNSAFE block`

**Cause:**
Accessing a union member is inherently unsafe because unions allow type punning — reading a member that wasn't the last one written is undefined behavior. BSC requires union field access to be wrapped in an `UNSAFE` block.

**Example (bad):**
```c
union Data { int i; float f; };

SAFE void f(union Data *d) {
    int x = d->i;  // ERROR: access to union field is UNSAFE
}
```

**Fix:**
- Wrap the union access in an `UNSAFE` block

```c
SAFE void f_fixed(union Data *d) {
    int x;
    UNSAFE { x = d->i; }  // OK
}
```

---

## BSC-E0304: Forbidden Cast in Safe Zone

**Diagnostic:** `err_unsafe_cast`

**Message:** `conversion from type <src> to <dst> is forbidden in the safe zone`

**Cause:**
You performed an explicit type cast that BSC considers unsafe inside a safe zone. This includes casts between incompatible pointer types, pointer-to-integer casts, and other conversions that could violate type safety or memory safety.

**Example (bad):**
```c
SAFE void f(void *p) {
    int *q = (int *)p;  // ERROR: conversion forbidden in safe zone
}
```

**Fix:**
- Wrap the cast in an `UNSAFE` block
- Use a safer alternative (e.g., pass the correct pointer type)

```c
SAFE void f_fixed(void *p) {
    int *q;
    UNSAFE { q = (int *)p; }
}
```

**See also:** BSC-E0305, BSC-E0306

---

## BSC-E0305: Forbidden Implicit Cast in Safe Zone

**Diagnostic:** `err_unsafe_implicit_cast`

**Message:** `implicit conversion from type <src> to <dst> is forbidden in the safe zone; please use explicit cast or other means instead`

**Cause:**
An implicit type conversion that BSC considers unsafe occurred in a safe zone. Unlike BSC-E0304, this happens without an explicit cast — the compiler would normally perform the conversion silently, but BSC flags it because the conversion could violate safety guarantees.

**Example (bad):**
```c
SAFE void f(int *p, void (*callback)(void *)) {
    callback(p);  // ERROR: implicit conversion from int* to void* is forbidden
}
```

**Fix:**
- Use an explicit cast inside an `UNSAFE` block
- Change the function signature to accept the correct type

```c
SAFE void f_fixed(int *p, void (*callback)(void *)) {
    UNSAFE { callback((void *)p); }
}
```

**See also:** BSC-E0304

---

## BSC-E0306: Forbidden Function Type Conversion

**Diagnostic:** `err_unsafe_fun_cast`

**Message:** `conversion from type <src> to <dst> is forbidden`

**Cause:**
You attempted to convert between incompatible function pointer types. This is dangerous because calling a function through a pointer with the wrong signature is undefined behavior. BSC blocks this even when not explicitly in a safe zone for function pointer assignments.

**Example (bad):**
```c
void foo(int x);

SAFE void f() {
    void (*p)(float) = (void (*)(float))foo;  // ERROR: conversion forbidden
}
```

**Fix:**
- Ensure function pointer types match exactly
- Wrap in `UNSAFE` if the conversion is intentional and correct

---

## BSC-E0307: Forbidden Operation in Safe Function

**Diagnostic:** `err_safe_function`

**Message:** `<operation> is forbidden in the SAFE function`

**Cause:**
You performed a specific operation that is not allowed in a `SAFE` function. This is similar to BSC-E0301 but specifically targets function-level restrictions. Operations like inline assembly, `goto`, or calling `UNSAFE` functions are forbidden.

**Example (bad):**
```c
SAFE void f() {
    __asm__("nop");  // ERROR: inline assembly is forbidden in SAFE function
}
```

**Fix:**
- Move the operation to an `UNSAFE` block within the function
- Extract the unsafe operation into a separate non-safe function

---

## BSC-E0308: Mutable Global Variable in Safe Zone

**Diagnostic:** `err_safe_global_var`

**Message:** `defining mutable global variables is not allowed within the safe zone`

**Cause:**
Mutable global variables are a source of data races in concurrent programs. BSC's safe zone prohibits defining new mutable global variables. Constant globals are still allowed.

**Example (bad):**
```c
SAFE {
    int global_counter = 0;  // ERROR: mutable global not allowed in safe zone
}
```

**Fix:**
- Make the global `const` if it doesn't need to change
- Define the global outside the safe zone

```c
const int global_max = 100;  // OK: const global

int global_counter = 0;  // OK: outside safe zone
```

---

## BSC-E0309: Return Increment/Decrement in Safe Zone

**Diagnostic:** `err_return_inc_dec_void_in_safe_zone`

**Message:** `result of '++' or '--' cannot be used as return value in safe zone; move the increment/decrement out of the return statement (or add an explicit cast to void to suppress)`

**Cause:**
In BSC's safe zone, prefix/postfix `++` and `--` operators on pointers produce `void` to prevent pointer arithmetic mistakes. Returning this void result is an error.

**Example (bad):**
```c
SAFE int f(int *p) {
    return (*p)++;  // ERROR: result of ++ cannot be used as return value in safe zone
}
```

**Fix:**
- Separate the increment from the return statement

```c
SAFE int f_fixed(int *p) {
    int val = *p;
    (*p)++;
    return val;
}
```

---

## BSC-E0310: Generic Function with Both Safe and Unsafe Declarations

**Diagnostic:** `err_bsc_generic_heterogeneous_redecl`

**Message:** `generic function <name> cannot have both SAFE and UNSAFE declarations`

**Cause:**
A generic function was declared with both `SAFE` and `UNSAFE` variants, which is not allowed. Generic functions must have a single safety qualification.

**Example (bad):**
```c
SAFE void process<T>(T *p);
UNSAFE void process<T>(T *p);  // ERROR: cannot have both
```

**Fix:**
- Choose one safety qualification for the generic function
- If both variants are needed, use different function names

---

## BSC-E0311: Incompatible Heterogeneous Redeclaration

**Diagnostic:** `err_bsc_incompatible_heterogeneous_redecl`

**Message:** `function <name> has incompatible SAFE and UNSAFE declarations`

**Cause:**
A function has both `SAFE` and `UNSAFE` overloads, but their signatures are incompatible beyond the safety qualifier.

**Fix:**
- Ensure the `SAFE` and `UNSAFE` declarations have compatible parameter and return types

---

## BSC-E0312: No Matching Heterogeneous Function

**Diagnostic:** `err_bsc_no_matching_heterogeneous_function`

**Message:** `no matching function for call to <name>; argument types do not match any SAFE or UNSAFE declaration`

**Cause:**
You called a function that has `SAFE`/`UNSAFE` overloads, but the provided arguments don't match any of the declared variants.

**Fix:**
- Check the function's declared parameter types for both the `SAFE` and `UNSAFE` variants
- Adjust argument types to match one of the declarations
