# Dust Language Specification

This is a living document. The compiler must implement what is described here,
not what it guesses might be useful.

## Core Syntax (Simplified)

### Expressions

```rust
// Arithmetic
x + y * z
-x  // unary minus
!x  // logical not (bool only)
~x  // bitwise not (int/float)

// Comparison
x == y
x != y
x < y, x <= y, x > y, x >= y

// Logical
x && y
x || y

// Assignment
x = y
if (cond) { ... } else if (...) { ... } else { ... }
while (cond) { ... }
for (init; cond; step) { ... }
match x {
    Case1(expr) => body1,
    Case2(expr) => body2,
}
```

### Types and Declarations

```rust
let x: int = 42;
let y: float = 3.14;
let z: bool = true;

struct Point { x: int, y: int }
enum Color { Red, Green, Blue }

fn add(a: int, b: int) -> int { a + b }
```

### Control Flow

```rust
if cond {
    // body
} else if other_cond {
    // body
} else {
    // body
}

match expr {
    Case1(pattern) => branch1,
    Case2(pattern) => branch2,
}
```

## Core Semantics (Simplified)

- **Ownership:** Variables own their data. Moving a variable transfers ownership.
- **Types:** `int`, `float`, `bool`, `string` primitives; structs, enums, arrays.
- **Errors:** Compile-time type errors and runtime errors are distinct.
- **Effects:** Functions can declare side effects (`read`, `write`, `io`).
- **Futures:** Async-like constructs for event-driven programming.

---

## Example: Hello World in Dust

```dust
fn main() {
    let greeting = "Hello, Rust!";
    print(greeting);
}
```

Generated C11 output (simplified):
```c
#include <stdio.h>

int main(void) {
    const char* greeting = "Hello, Rust!";
    printf("%s\n", greeting);
    return 0;
}
```

## Example: Struct with Ownership

```dust
struct Person {
    name: string,
    age: int,
}

fn create_person(name: string) -> Person {
    let person = Person{ name: name, age: 0 };
    return person;
}
```

## Ownership Rules (Simplified)

- A variable owns its data. Moving it transfers ownership.
- Dangling references are a compile-time error.
- Reference to `&Person` is valid only if the `Person` owner exists.
- `let x = create_person("Alice");` — x owns Person, can be moved or borrowed.
- `let ref_x = &x;` — ref_x borrows x; x cannot be moved after this.

---

## C11 Backend Rules

The compiler generates **valid C11** code that:

1. Uses no C++ features (C99/C11 only).
2. Uses `long long` for 64-bit integers, `double` for floats.
3. Generates a single `.c` file per compilation unit.
4. Includes `<stdio.h>` by default unless `extern "C"` is used.

## Error Reporting

- Errors include source location (file:line:column).
- Type errors show expected vs actual types.
- Syntax errors show the token that caused failure and the error context.
- Compilation fails with non-zero exit code on error.

---

## Build Command Reference

```bash
# Compile a Dust file to C
dustc hello.dust --emit C > hello.c

# Build the compiler itself (in Rust)
cargo build -p dustc --release
```
