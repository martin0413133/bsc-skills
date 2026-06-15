# BSC Borrow Checking Errors (BSC-E02xx)

This document covers all borrow checking diagnostics emitted by BishengC (BSC).
BSC enforces Rust-like borrow rules at compile time: a value may have **at most one
mutable borrow** or **any number of immutable borrows** at a time, and every borrow
must not outlive the value it borrows from.

> **Controlling these diagnostics.** All borrow errors fall under `-Wbsc-borrow`.
> Individual flags are listed with each error below.

---

## Borrow State Conflict Errors (New Borrow Checker)

---

## BSC-E0201: Cannot assign to a borrowed variable

**Diagnostic:** `err_borrow_assign_when_borrowed`
**Flag:** `-Wassign-borrowed`
**Message:** `cannot assign to '%0' because it is borrowed`

**Cause:**
You attempted to write to a variable while an outstanding borrow (via a `BORROW`
pointer) still exists. The borrow guarantees the pointed-to value will not change
for the lifetime of the borrow. Assigning through the original name would violate
that guarantee and could cause the borrower to observe unexpected mutations.

**Example (bad):**

```c
void f(void) {
    int x = 10;
    const int *BORROW bp = &BSC_CONST x;  // immutable borrow of x
    x = 20;          // ERROR: cannot assign to 'x' because it is borrowed
    printf("%d", *bp);
}
```

**Fix:**
- End the borrow before assigning by limiting the scope of the borrow pointer.
- Restructure code so that the assignment occurs before the borrow is created.

```c
void f(void) {
    int x = 10;
    {
        const int *BORROW bp = &BSC_CONST x;
        printf("%d", *bp);
    }
    x = 20;  // OK: borrow has ended
}
```

**See also:** BSC-E0203, BSC-E0204, BSC-E0212

---

## BSC-E0202: Cannot move out of a borrowed variable

**Diagnostic:** `err_borrow_move_when_borrowed`
**Flag:** `-Wmove-borrowed`
**Message:** `cannot move out of '%0' because it is borrowed`

**Cause:**
Moving an `OWNED` value transfers ownership and invalidates the source. If any
borrow exists that points into that value, the move would leave the borrow dangling.
BSC prohibits moves while any borrow (mutable or immutable) is active on the value.

**Example (bad):**

```c
void f(void) {
    int *OWNED p = safe_malloc<int>(42);
    const int *BORROW bp = &BSC_CONST *p;
    int *OWNED q = p;   // ERROR: cannot move out of 'p' because it is borrowed
    printf("%d", *bp);
}
```

**Fix:**
- End the borrow before the move.
- Clone / copy the value instead of moving it, if applicable.

```c
void f(void) {
    int *OWNED p = safe_malloc<int>(42);
    {
        const int *BORROW bp = &BSC_CONST *p;
        printf("%d", *bp);
    }
    int *OWNED q = p;  // OK: borrow has ended
    free_owned<int>(q);
}
```

**See also:** BSC-E0201, BSC-E0216

---

## BSC-E0203: Cannot use a mutably borrowed variable

**Diagnostic:** `err_borrow_use_when_mut_borrowed`
**Flag:** `-Wuse-mutably-borrowed`
**Message:** `cannot use '%0' because it was mutably borrowed`

**Cause:**
While a mutable borrow is active, the original variable cannot be read through its
original path. A mutable borrow grants exclusive access to the borrower; allowing
reads through the original name would break this exclusivity and could lead to
observing partially updated state.

**Example (bad):**

```c
void f(void) {
    int x = 5;
    int *BORROW mp = &MUT x;  // mutable borrow of x
    int y = x;       // ERROR: cannot use 'x' because it was mutably borrowed
    *mp = 10;
}
```

**Fix:**
- Read the value through the mutable borrow pointer instead.
- End the mutable borrow before reading the original variable.

```c
void f(void) {
    int x = 5;
    int *BORROW mp = &MUT x;
    int y = *mp;     // OK: read through the borrow
    *mp = 10;
}
```

**See also:** BSC-E0201, BSC-E0204, BSC-E0213

---

## BSC-E0204: Cannot borrow as mutable more than once

**Diagnostic:** `err_borrow_mut_borrow_more_than_once`
**Flag:** `-Wrepeated-borrow`
**Message:** `cannot borrow '%0' as mutable more than once at a time`

**Cause:**
BSC enforces that only one mutable borrow of a given value can exist at any time.
Multiple mutable borrows would allow aliased mutation, which can cause data races
in concurrent code and undefined behavior even in single-threaded code.

**Example (bad):**

```c
void f(void) {
    int x = 1;
    int *BORROW m1 = &MUT x;
    int *BORROW m2 = &MUT x;  // ERROR: cannot borrow 'x' as mutable more than once
    *m1 = 2;
    *m2 = 3;
}
```

**Fix:**
- Use a single mutable borrow and pass it to the code that needs it.
- End the first mutable borrow before creating the second.

```c
void f(void) {
    int x = 1;
    {
        int *BORROW m1 = &MUT x;
        *m1 = 2;
    }
    {
        int *BORROW m2 = &MUT x;
        *m2 = 3;
    }
}
```

**See also:** BSC-E0205, BSC-E0206, BSC-E0210

---

## BSC-E0205: Cannot borrow as immutable while mutably borrowed

**Diagnostic:** `err_borrow_immut_borrow_when_mut_borrowed`
**Flag:** `-Wrepeated-borrow`
**Message:** `cannot borrow '%0' as immutable because it is also borrowed as mutable`

**Cause:**
You cannot create an immutable borrow while a mutable borrow of the same value
exists. The mutable borrow has exclusive access; an immutable borrow would allow
observing the value through a second path, violating exclusivity.

**Example (bad):**

```c
void f(void) {
    int x = 1;
    int *BORROW mp = &MUT x;
    const int *BORROW bp = &BSC_CONST x;  // ERROR: cannot borrow 'x' as immutable
                                         //        because it is also borrowed as mutable
    *mp = 2;
    printf("%d", *bp);
}
```

**Fix:**
- End the mutable borrow before creating the immutable borrow.
- Use only one kind of borrow at a time.

```c
void f(void) {
    int x = 1;
    {
        int *BORROW mp = &MUT x;
        *mp = 2;
    }
    const int *BORROW bp = &BSC_CONST x;  // OK: mutable borrow has ended
    printf("%d", *bp);
}
```

**See also:** BSC-E0204, BSC-E0206

---

## BSC-E0206: Cannot borrow as mutable while immutably borrowed

**Diagnostic:** `err_borrow_mut_borrow_when_immut_borrowed`
**Flag:** `-Wrepeated-borrow`
**Message:** `cannot borrow '%0' as mutable because it is also borrowed as immutable`

**Cause:**
You cannot create a mutable borrow while one or more immutable borrows of the same
value are still active. Immutable borrowers expect the value to remain unchanged;
a mutable borrow could modify it and break that expectation.

**Example (bad):**

```c
void f(void) {
    int x = 1;
    const int *BORROW bp = &BSC_CONST x;
    int *BORROW mp = &MUT x;  // ERROR: cannot borrow 'x' as mutable
                                 //        because it is also borrowed as immutable
    *mp = 2;
    printf("%d", *bp);
}
```

**Fix:**
- End all immutable borrows before creating a mutable borrow.
- Restructure code to separate read and write phases.

```c
void f(void) {
    int x = 1;
    {
        const int *BORROW bp = &BSC_CONST x;
        printf("%d", *bp);
    }
    int *BORROW mp = &MUT x;  // OK: immutable borrow has ended
    *mp = 2;
}
```

**See also:** BSC-E0204, BSC-E0205

---

## Borrow Lifetime Errors

---

## BSC-E0207: Cannot return reference to local variable

**Diagnostic:** `err_borrow_return_local_borrow`
**Flag:** `-Wreturn-local-borrow`
**Message:** `cannot return reference to local variable '%0'`

**Cause:**
Local variables are destroyed when the function returns. Returning a `BORROW`
pointer to a local variable would create a dangling pointer: the caller would
receive a reference to memory that is no longer valid. BSC detects this at compile
time and rejects it.

**Example (bad):**

```c
const int *BORROW bad(void) {
    int x = 42;
    return &BSC_CONST x;  // ERROR: cannot return reference to local variable 'x'
}
```

**Fix:**
- Return an `OWNED` pointer to heap-allocated memory instead.
- Pass the result through an output parameter that the caller owns.
- Return the value by copy (non-pointer) when possible.

```c
int *OWNED good_heap(void) {
    int *OWNED p = safe_malloc<int>(42);
    return p;  // OK: ownership transferred to caller
}

int good_copy(void) {
    int x = 42;
    return x;  // OK: returned by value
}
```

**See also:** BSC-E0208, BSC-E0211

---

## BSC-E0208: Value does not live long enough

**Diagnostic:** `err_borrow_not_live_long`
**Flag:** `-Wshort-life-borrow`
**Message:** `'%0' does not live long enough`

**Cause:**
The borrowed value goes out of scope while the borrow is still active. The borrow
pointer would become dangling because the value it references has been destroyed.
This commonly happens when an inner-scope variable is borrowed and the borrow
escapes to an outer scope.

**Example (bad):**

```c
void f(void) {
    const int *BORROW bp;
    {
        int x = 10;
        bp = &BSC_CONST x;  // ERROR: 'x' does not live long enough
    }
    // x is destroyed here, but bp still references it
    printf("%d", *bp);
}
```

**Fix:**
- Extend the lifetime of the borrowed variable so it outlives the borrow.
- Move the borrow usage into the same scope as the variable.

```c
void f(void) {
    int x = 10;
    const int *BORROW bp = &BSC_CONST x;
    printf("%d", *bp);  // OK: x is still alive
}
```

**See also:** BSC-E0207, BSC-E0209

---

## Legacy Borrow Checker Errors

The following errors are emitted by the legacy borrow checker. They may overlap
with errors from the new borrow checker (BSC-E0201 through BSC-E0208) but use
different diagnostic names and message text.

---

## BSC-E0209: Borrow pointer lives longer than target variable

**Diagnostic:** `err_borrow_live_longer_than_target_var`
**Message:** `borrow pointer variable '%0' lives longer than target variable`

**Cause:**
The `BORROW` pointer variable has a lifetime that extends beyond the lifetime of
the variable it borrows from. When the target variable is destroyed, the borrow
pointer becomes dangling. This is the legacy checker's equivalent of BSC-E0208.

**Example (bad):**

```c
void f(void) {
    const int *BORROW bp;
    {
        int val = 100;
        bp = &BSC_CONST val;
    }
    // ERROR: borrow pointer variable 'bp' lives longer than target variable
    printf("%d", *bp);
}
```

**Fix:**
- Ensure the target variable's scope encloses the borrow pointer's scope.
- Declare the target variable in the same or an outer scope.

```c
void f(void) {
    int val = 100;
    const int *BORROW bp = &BSC_CONST val;
    printf("%d", *bp);  // OK: val outlives bp
}
```

**See also:** BSC-E0208, BSC-E0211

---

## BSC-E0210: At most one mutable borrow at a time

**Diagnostic:** `err_at_most_one_mut_borrow`
**Message:** `There should be at most one mutable borrow targeting to '%0' at the same time`

**Cause:**
This is the legacy checker's version of BSC-E0204. Two or more mutable `BORROW`
pointers targeting the same variable exist simultaneously, which violates the
exclusivity rule for mutable borrows.

**Example (bad):**

```c
void f(void) {
    int x = 5;
    int *BORROW a = &MUT x;
    int *BORROW b = &MUT x;
    // ERROR: There should be at most one mutable borrow targeting to 'x'
    //        at the same time
    *a = 1;
    *b = 2;
}
```

**Fix:**
- Use only one mutable borrow at a time; end the first before creating the second.

```c
void f(void) {
    int x = 5;
    {
        int *BORROW a = &MUT x;
        *a = 1;
    }
    int *BORROW b = &MUT x;  // OK: previous borrow ended
    *b = 2;
}
```

**See also:** BSC-E0204

---

## BSC-E0211: Return value cannot borrow from local variable

**Diagnostic:** `err_return_value_borrow_local`
**Message:** `Return value cannot be a borrow from local variable '%0'`

**Cause:**
This is the legacy checker's version of BSC-E0207. The function returns a `BORROW`
pointer that references a local variable. Once the function returns, the local is
destroyed and the returned pointer is dangling.

**Example (bad):**

```c
int *BORROW bad(void) {
    int local = 99;
    return &MUT local;
    // ERROR: Return value cannot be a borrow from local variable 'local'
}
```

**Fix:**
- Return an `OWNED` pointer to heap-allocated memory.
- Return by value instead of by reference.

```c
int *OWNED good(void) {
    int *OWNED p = safe_malloc<int>(99);
    return p;  // OK: ownership transferred
}
```

**See also:** BSC-E0207

---

## BSC-E0212: Cannot modify a borrowed variable

**Diagnostic:** `err_modify_after_be_borrow`
**Message:** `Can not modify '%0' because be borrowed`

**Cause:**
This is the legacy checker's version of BSC-E0201. You attempted to modify a
variable while it is borrowed. The borrow guarantees the value will remain stable
for the duration of the borrow.

**Example (bad):**

```c
void f(void) {
    int x = 10;
    const int *BORROW bp = &BSC_CONST x;
    x = 20;  // ERROR: Can not modify 'x' because be borrowed
    printf("%d", *bp);
}
```

**Fix:**
- End the borrow before modifying the variable.
- Move the modification before the borrow is created.

```c
void f(void) {
    int x = 10;
    {
        const int *BORROW bp = &BSC_CONST x;
        printf("%d", *bp);
    }
    x = 20;  // OK: borrow has ended
}
```

**See also:** BSC-E0201

---

## BSC-E0213: Cannot read a mutably borrowed variable

**Diagnostic:** `err_read_after_be_mut_borrow`
**Message:** `Can not read '%0' because be mut borrowed`

**Cause:**
This is the legacy checker's version of BSC-E0203. While a mutable borrow is
active, reads through the original variable name are forbidden because the mutable
borrow has exclusive access.

**Example (bad):**

```c
void f(void) {
    int x = 7;
    int *BORROW mp = &MUT x;
    int val = x;  // ERROR: Can not read 'x' because be mut borrowed
    *mp = 10;
}
```

**Fix:**
- Read through the mutable borrow pointer instead of the original variable.
- End the mutable borrow before reading the original variable.

```c
void f(void) {
    int x = 7;
    int *BORROW mp = &MUT x;
    int val = *mp;  // OK: reading through the borrow
    *mp = 10;
}
```

**See also:** BSC-E0203

---

## BSC-E0214: Cannot use an expired borrow variable

**Diagnostic:** `err_use_expired_borrow_var`
**Message:** `Can not use '%0' because expired`

**Cause:**
The `BORROW` pointer has expired -- the value it was borrowing from has gone out
of scope or has been moved. Using an expired borrow is equivalent to dereferencing
a dangling pointer, so BSC rejects it at compile time.

**Example (bad):**

```c
void f(void) {
    const int *BORROW bp;
    {
        int x = 42;
        bp = &BSC_CONST x;
    }
    printf("%d", *bp);  // ERROR: Can not use 'bp' because expired
}
```

**Fix:**
- Ensure the borrowed value outlives the borrow pointer.
- Restructure scopes so the borrow is used while the target is still alive.

```c
void f(void) {
    int x = 42;
    const int *BORROW bp = &BSC_CONST x;
    printf("%d", *bp);  // OK: x is still in scope
}
```

**See also:** BSC-E0208, BSC-E0209

---

## Borrow Type/Qualifier Errors

---

## BSC-E0215: Disallowed qualifier on a BORROW type

**Diagnostic:** `err_borrow_on_borrow`
**Message:** `%0 on a 'BORROW' qualified type is not allowed`

**Cause:**
Certain qualifiers or operations cannot be applied to a type that is already
`BORROW` qualified. For instance, applying `OWNED` on top of `BORROW` is
contradictory: a pointer is either owning or borrowing, not both.

**Example (bad):**

```c
void f(int *BORROW bp) {
    int *OWNED BORROW p = bp;
    // ERROR: OWNED on a 'BORROW' qualified type is not allowed
}
```

**Fix:**
- Remove the conflicting qualifier. Decide whether the pointer should be `OWNED` or `BORROW`.

```c
void f(int *BORROW bp) {
    int *BORROW p = bp;  // OK: just BORROW
}
```

**See also:** BSC-E0216, BSC-E0219

---

## BSC-E0216: BORROW type does not allow move ownership

**Diagnostic:** `err_move_borrow`
**Message:** `BORROW type does not allow move ownership`

**Cause:**
`BORROW` pointers do not own the data they point to. You cannot transfer ownership
of a `BORROW` pointer because there is no ownership to transfer. Only `OWNED`
pointers can be moved.

**Example (bad):**

```c
void consume(int *OWNED p) {
    free_owned<int>(p);
}

void f(void) {
    int x = 10;
    int *BORROW bp = &MUT x;
    consume(bp);  // ERROR: BORROW type does not allow move ownership
}
```

**Fix:**
- Pass the borrow as a `BORROW` parameter instead of an `OWNED` parameter.
- If ownership transfer is needed, use an `OWNED` pointer from the start.

```c
void use_val(int *BORROW p) {
    printf("%d", *p);
}

void f(void) {
    int x = 10;
    int *BORROW bp = &MUT x;
    use_val(bp);  // OK: passing a borrow as a borrow
}
```

**See also:** BSC-E0202, BSC-E0215

---

## BSC-E0217: Incompatible borrow types in cast

**Diagnostic:** `err_borrow_qualcheck_incompatible`
**Message:** `incompatible borrow types, cannot cast %0 to %1`

**Cause:**
You attempted to cast between pointer types whose `BORROW` qualifications are
incompatible. BSC tracks borrow qualifiers as part of the type system and does
not allow implicit or explicit casts that would violate borrow safety.

**Example (bad):**

```c
void f(void) {
    int x = 10;
    const int *BORROW bp = &BSC_CONST x;
    int *OWNED op = (int *OWNED)bp;
    // ERROR: incompatible borrow types, cannot cast 'const int *BORROW' to 'int *OWNED'
}
```

**Fix:**
- Avoid casting between `BORROW` and `OWNED` types.
- Redesign the code to use the correct qualifier from the start.

```c
void f(void) {
    int *OWNED op = safe_malloc<int>(10);
    // work with op as OWNED directly
    free_owned<int>(op);
}
```

**See also:** BSC-E0215, BSC-E0218, BSC-E0222

---

## BSC-E0218: Incompatible borrow types in comparison

**Diagnostic:** `err_borrow_qualcheck_compare`
**Message:** `incompatible borrow types, %0 and %1 cannot be compared`

**Cause:**
You attempted to compare two pointers whose `BORROW` qualifications are
incompatible. BSC disallows comparisons between pointers with mismatched borrow
qualifiers because such comparisons are semantically meaningless and usually
indicate a logic error.

**Example (bad):**

```c
void f(void) {
    int x = 10;
    int *OWNED op = safe_malloc<int>(10);
    int *BORROW bp = &MUT x;
    if (op == bp) { }
    // ERROR: incompatible borrow types, 'int *OWNED' and 'int *BORROW' cannot be compared
    free_owned<int>(op);
}
```

**Fix:**
- Compare pointers of the same borrow qualification.
- Reconsider whether the comparison is logically correct.

```c
void f(void) {
    int x = 10;
    int y = 20;
    int *BORROW bp1 = &MUT x;
    int *BORROW bp2 = &MUT y;
    if (bp1 == bp2) { }  // OK: same qualifier
}
```

**See also:** BSC-E0217

---

## BSC-E0219: BORROW requires a pointer or reference type

**Diagnostic:** `err_typecheck_invalid_borrow_not_pointer`
**Message:** `BORROW type requires a pointer or reference (%0 is invalid)`

**Cause:**
The `BORROW` qualifier can only be applied to pointer types. Applying `BORROW` to
a non-pointer type such as `int` or a struct value is invalid because borrowing is
a concept that applies to indirection -- a borrow is a reference to data owned
elsewhere.

**Example (bad):**

```c
void f(void) {
    int BORROW x = 10;
    // ERROR: BORROW type requires a pointer or reference ('int BORROW' is invalid)
}
```

**Fix:**
- Apply `BORROW` only to pointer types.
- If you need a non-owning reference, use a pointer.

```c
void f(void) {
    int val = 10;
    int *BORROW bp = &BSC_CONST val;  // OK: BORROW on a pointer type
}
```

**See also:** BSC-E0215, BSC-E0223

---

## BSC-E0220: Return type BORROW without BORROW parameter

**Diagnostic:** `err_typecheck_borrow_func`
**Message:** `no BORROW qualified type found in the function parameters, the return type is not allowed to be BORROW qualified`

**Cause:**
A function that returns a `BORROW` pointer must receive at least one `BORROW`
parameter, because the returned borrow must refer to data that outlives the
function call. If no parameter is `BORROW` qualified, the only possible source
for the returned borrow would be a local variable, which is always invalid.

**Example (bad):**

```c
int *BORROW bad(int *OWNED p) {
    // ERROR: no BORROW qualified type found in the function parameters,
    //        the return type is not allowed to be BORROW qualified
    return &BSC_CONST *p;
}
```

**Fix:**
- Add a `BORROW` parameter that the return value can borrow from.
- Change the return type to `OWNED` and transfer ownership instead.

```c
int *BORROW good(int *BORROW p) {
    return p;  // OK: returned borrow comes from a BORROW parameter
}
```

**See also:** BSC-E0207, BSC-E0211

---

## BSC-E0221: Subscript of BORROW pointer is not allowed

**Diagnostic:** `err_typecheck_borrow_subscript`
**Message:** `subscript of BORROW pointer is not allowed`

**Cause:**
`BORROW` pointers represent a borrow of a single value, not an array. Array
subscript operations (`bp[i]`) on a `BORROW` pointer are disallowed because BSC
cannot verify that the subscript stays within the bounds of valid memory. This
prevents out-of-bounds access through borrowed pointers.

**Example (bad):**

```c
void f(int *BORROW bp) {
    int val = bp[1];  // ERROR: subscript of BORROW pointer is not allowed
}
```

**Fix:**
- Access the value through simple dereference (`*bp`) instead of subscript.
- If array access is needed, use a different pointer type with appropriate bounds guarantees.

```c
void f(int *BORROW bp) {
    int val = *bp;  // OK: single-value dereference
}
```

**See also:** BSC-E0219

---

## BSC-E0222: Incompatible BORROW function pointer types

**Diagnostic:** `err_funcPtr_incompatible`
**Message:** `incompatible BORROW function pointer types, cannot cast %0 to %1`

**Cause:**
You attempted to cast between function pointer types that have different `BORROW`
qualifications on their parameters or return types. BSC prevents this because
changing the borrow qualifier on a function pointer could lead to incorrect
lifetime tracking when the function is called through the cast pointer.

**Example (bad):**

```c
typedef int *BORROW (*fn_borrow)(int *BORROW);
typedef int *OWNED (*fn_owned)(int *OWNED);

void f(void) {
    fn_borrow fb = some_func;
    fn_owned fo = (fn_owned)fb;
    // ERROR: incompatible BORROW function pointer types, cannot cast
    //        'fn_borrow' to 'fn_owned'
}
```

**Fix:**
- Use function pointers with matching `BORROW` qualifications.
- Wrap the call in a new function with the correct signature.

```c
typedef int *BORROW (*fn_borrow)(int *BORROW);

void f(fn_borrow fb) {
    int x = 10;
    int *BORROW bp = &MUT x;
    int *BORROW result = fb(bp);  // OK: types match
}
```

**See also:** BSC-E0217, BSC-E0225

---

## BSC-E0223: BORROW variable must be initialized at declaration

**Diagnostic:** `err_borrow_not_init`
**Message:** `variable declarations of BORROW qualified must be initialized`

**Cause:**
A `BORROW` pointer must always refer to valid data. An uninitialized `BORROW`
variable would be a dangling reference from the start. BSC requires that every
`BORROW` variable is initialized at the point of declaration to ensure it
immediately references valid memory.

**Example (bad):**

```c
void f(void) {
    int *BORROW bp;  // ERROR: variable declarations of BORROW qualified must be initialized
    int x = 10;
    bp = &BSC_CONST x;
}
```

**Fix:**
- Initialize the `BORROW` variable at declaration.

```c
void f(void) {
    int x = 10;
    int *BORROW bp = &BSC_CONST x;  // OK: initialized at declaration
}
```

**See also:** BSC-E0219

---

## Mutable Borrow Specific Errors

---

## BSC-E0224: Expression after &MUT must be modifiable

**Diagnostic:** `err_mut_expr_unmodifiable`
**Message:** `the expression after '&MUT' must be modifiable`

**Cause:**
The `&MUT` operator creates a mutable borrow, which allows writing to the
referenced value. The target expression must therefore be a modifiable lvalue.
Taking a mutable borrow of a `const` variable, a literal, or any other
non-modifiable expression is invalid.

**Example (bad):**

```c
void f(const int x) {
    int *BORROW mp = &MUT x;
    // ERROR: the expression after '&MUT' must be modifiable
}
```

**Fix:**
- Use `&BSC_CONST` if you only need to read the value.
- Remove the `const` qualifier if the variable should be mutable.

```c
void f(int x) {
    int *BORROW mp = &MUT x;  // OK: x is modifiable
    *mp = 42;
}
```

**See also:** BSC-E0225, BSC-E0227

---

## BSC-E0225: &MUT for function pointer is not allowed

**Diagnostic:** `err_mut_expr_func`
**Message:** `'&MUT' for function pointer is not allowed`

**Cause:**
Function pointers refer to code, not data. Taking a mutable borrow of a function
pointer with `&MUT` is meaningless because you cannot mutate a function's code
through a borrow. BSC prohibits this to prevent confusion and misuse.

**Example (bad):**

```c
void my_func(void) { }

void f(void) {
    void (*fp)(void) = my_func;
    void (**BORROW mp)(void) = &MUT fp;
    // ERROR: '&MUT' for function pointer is not allowed
}
```

**Fix:**
- Use `&BSC_CONST` if you need a reference to the function pointer for reading.
- Pass the function pointer by value instead.

```c
void my_func(void) { }

void call_it(void (*fn)(void)) {
    fn();  // OK: passed by value
}

void f(void) {
    call_it(my_func);
}
```

**See also:** BSC-E0222, BSC-E0224

---

## BSC-E0226: Mutable borrow of global/static in safe zone

**Diagnostic:** `err_safe_mut`
**Message:** `global or static variables are not allowed to be mutably borrowed within the safe zone`

**Cause:**
Within a `SAFE` function or `SAFE` block, mutable borrows of global or static
variables are prohibited. Global and static variables can be accessed from multiple
threads or re-entrant calls; allowing mutable borrows in safe code would undermine
the data-race prevention that safe zones provide.

**Example (bad):**

```c
int global_counter = 0;

SAFE void increment(void) {
    int *BORROW mp = &MUT global_counter;
    // ERROR: global or static variables are not allowed to be mutably
    //        borrowed within the safe zone
    *mp += 1;
}
```

**Fix:**
- Move the operation outside the safe zone.
- Use atomic operations or synchronization primitives for thread-safe mutation.
- Redesign the code to avoid mutable global state in safe contexts.

```c
void increment(int *BORROW counter) {
    *counter += 1;  // OK: borrowing a parameter, not a global
}
```

**See also:** BSC-E0204, BSC-E0224

---

## BSC-E0227: Cannot take mutable borrow of string literal

**Diagnostic:** `err_mut_borrow_string_literal`
**Message:** `cannot take mutable borrow of string literal with '&MUT'; string literals are immutable`

**Cause:**
String literals are stored in read-only memory and are inherently immutable. Taking
a mutable borrow with `&MUT` on a string literal would imply the ability to
modify the string contents, which is undefined behavior. BSC rejects this at
compile time.

**Example (bad):**

```c
void f(void) {
    char *BORROW mp = &MUT "hello";
    // ERROR: cannot take mutable borrow of string literal with '&MUT';
    //        string literals are immutable
}
```

**Fix:**
- Use `&BSC_CONST` for an immutable borrow of the string literal.
- Copy the string into a mutable buffer if modification is needed.

```c
void f(void) {
    const char *BORROW bp = &BSC_CONST "hello";  // OK: immutable borrow

    char buf[] = "hello";
    char *BORROW mp = &MUT buf[0];  // OK: mutable borrow of a mutable array
}
```

**See also:** BSC-E0224, BSC-E0228, BSC-E0229

---

## BSC-E0228: Cannot take mutable borrow through string literal indirection

**Diagnostic:** `err_mut_borrow_string_literal_indirect`
**Message:** `cannot take mutable borrow through string literal with '&MUT *'; string literals are immutable`

**Cause:**
Even when dereferencing a string literal pointer and then taking a mutable borrow
(`&MUT *`), BSC still detects that the underlying data is a string literal and
rejects the operation. String literals are immutable regardless of how they are
accessed.

**Example (bad):**

```c
void f(void) {
    const char *s = "hello";
    char *BORROW mp = &MUT *s;
    // ERROR: cannot take mutable borrow through string literal with '&MUT *';
    //        string literals are immutable
}
```

**Fix:**
- Use `&BSC_CONST` for an immutable borrow.
- Copy the string into a mutable buffer first.

```c
void f(void) {
    char buf[] = "hello";
    char *BORROW mp = &MUT buf[0];  // OK: mutable borrow of a mutable copy
}
```

**See also:** BSC-E0227, BSC-E0229

---

## BSC-E0229: Cannot pass string literal to mutable borrow parameter

**Diagnostic:** `err_pass_string_literal_to_mut_borrow`
**Message:** `cannot pass string literal to parameter of type %0; string literals are immutable`

**Cause:**
A function parameter expects a mutable `BORROW` pointer, but you passed a string
literal. Since string literals are immutable, they cannot satisfy a mutable borrow
requirement. BSC catches this at the call site to prevent the function from
attempting to modify read-only memory.

**Example (bad):**

```c
void modify(char *BORROW mp) {
    *mp = 'H';
}

void f(void) {
    modify("hello");
    // ERROR: cannot pass string literal to parameter of type 'char *BORROW';
    //        string literals are immutable
}
```

**Fix:**
- Copy the string literal into a mutable buffer and pass that instead.
- Change the function signature to accept `const char *BORROW` if it does not need mutation.

```c
void modify(char *BORROW mp) {
    *mp = 'H';
}

void f(void) {
    char buf[] = "hello";
    modify(&MUT buf[0]);  // OK: mutable buffer
}
```

**See also:** BSC-E0227, BSC-E0228

---

## Quick Reference Table

| Code | Diagnostic | Flag | Summary |
|------|-----------|------|---------|
| BSC-E0201 | `err_borrow_assign_when_borrowed` | `-Wassign-borrowed` | Assign while borrowed |
| BSC-E0202 | `err_borrow_move_when_borrowed` | `-Wmove-borrowed` | Move while borrowed |
| BSC-E0203 | `err_borrow_use_when_mut_borrowed` | `-Wuse-mutably-borrowed` | Use while mutably borrowed |
| BSC-E0204 | `err_borrow_mut_borrow_more_than_once` | `-Wrepeated-borrow` | Multiple mutable borrows |
| BSC-E0205 | `err_borrow_immut_borrow_when_mut_borrowed` | `-Wrepeated-borrow` | Immutable + mutable borrow |
| BSC-E0206 | `err_borrow_mut_borrow_when_immut_borrowed` | `-Wrepeated-borrow` | Mutable + immutable borrow |
| BSC-E0207 | `err_borrow_return_local_borrow` | `-Wreturn-local-borrow` | Return reference to local |
| BSC-E0208 | `err_borrow_not_live_long` | `-Wshort-life-borrow` | Value does not live long enough |
| BSC-E0209 | `err_borrow_live_longer_than_target_var` | (legacy) | Borrow outlives target |
| BSC-E0210 | `err_at_most_one_mut_borrow` | (legacy) | Duplicate mutable borrow |
| BSC-E0211 | `err_return_value_borrow_local` | (legacy) | Return borrow of local |
| BSC-E0212 | `err_modify_after_be_borrow` | (legacy) | Modify while borrowed |
| BSC-E0213 | `err_read_after_be_mut_borrow` | (legacy) | Read while mutably borrowed |
| BSC-E0214 | `err_use_expired_borrow_var` | (legacy) | Use expired borrow |
| BSC-E0215 | `err_borrow_on_borrow` | | Conflicting qualifier on BORROW |
| BSC-E0216 | `err_move_borrow` | | Move a BORROW type |
| BSC-E0217 | `err_borrow_qualcheck_incompatible` | | Incompatible borrow cast |
| BSC-E0218 | `err_borrow_qualcheck_compare` | | Incompatible borrow compare |
| BSC-E0219 | `err_typecheck_invalid_borrow_not_pointer` | | BORROW on non-pointer |
| BSC-E0220 | `err_typecheck_borrow_func` | | Return BORROW without BORROW param |
| BSC-E0221 | `err_typecheck_borrow_subscript` | | Subscript of BORROW pointer |
| BSC-E0222 | `err_funcPtr_incompatible` | | BORROW function pointer cast |
| BSC-E0223 | `err_borrow_not_init` | | Uninitialized BORROW variable |
| BSC-E0224 | `err_mut_expr_unmodifiable` | | &MUT on non-modifiable |
| BSC-E0225 | `err_mut_expr_func` | | &MUT on function pointer |
| BSC-E0226 | `err_safe_mut` | | Mutable borrow in safe zone |
| BSC-E0227 | `err_mut_borrow_string_literal` | | &MUT on string literal |
| BSC-E0228 | `err_mut_borrow_string_literal_indirect` | | &MUT * on string literal |
| BSC-E0229 | `err_pass_string_literal_to_mut_borrow` | | String literal to mut param |
