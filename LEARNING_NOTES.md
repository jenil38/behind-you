# Learning Notes

Concepts in the order I met them. Each has a short explanation and an **In my own words** line,
which I fill in from memory. If I can't, I don't understand it yet.

## M0: How C++ gets built

**Compiling and linking are separate steps.** Python finds a function while the program runs. C++
settles it beforehand, in two stages:

1. The *compiler* turns each `.cpp` file into machine code separately. It never looks at the other
   `.cpp` files.
2. The *linker* joins the pieces and connects each function call to the function's actual code.

**Declaration and definition.** A declaration (`float f(int x);`) promises that a function exists. A
definition includes the body. Headers (`.hpp`) hold declarations, much like a Python `.pyi` stub, so
other files can compile against them.

**CMake targets.** A target is something to build: a library or an executable.
`target_link_libraries(client PRIVATE sim)` means "client uses sim".

**What the errors look like.** Two deliberate breakages:

| Change | Who complains | Error |
|---|---|---|
| Remove the function body from `tick.cpp`, keep the header | Linker | `LNK2019: unresolved external symbol ... tick_duration_seconds` |
| Remove `#include "sim/tick.hpp"` from `server/main.cpp` | Compiler | `C2653: 'sim': is not a class or namespace name`, `C3861: identifier not found` |

`LNK` errors name a symbol and an `.obj` file: a promise nobody kept. `C` errors name a source line:
the compiler was never told the promise. Fix the first `C` error first; later ones are often fallout.

- *In my own words, compile error versus linker error:*
- *In my own words, why `sim` is a separate library:*

## Server authority (first look; built in M6)

The client sends what the player is *trying* to do ("moving forward, firing"). The server decides
what *happened* ("you are here, you hit player 2"). A modified client can lie about its own buttons,
but it has no message that says "I hit them". FastAPI equivalent: never trust a price sent by the
browser; look it up on the server.

- *In my own words, one kind of cheating this does **not** prevent:*
