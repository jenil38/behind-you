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

## Entity-component system (`src/ecs`)

An **entity** is only an ID. **Components** are plain data attached to it (`Position`, `Health`).
**Systems** are functions that loop over every entity with certain components. Behaviour comes from
which components an entity has, not from a class hierarchy.

**Sparse set.** Each component type keeps its values packed side by side in one array, plus a lookup
from entity to array position. Looping is fast because the CPU reads memory in order. Removal moves
the last value into the gap, so there are never holes.

**Generations.** IDs get reused, so each carries a counter that goes up on reuse. An old handle then
fails cleanly instead of pointing at a stranger.

- *In my own words, why this suits a game better than `class Player : public Entity`:*

## Fixed ticks and collision (`src/sim`)

The game always advances by exactly 1/60 s, whatever the speed of the computer. The same inputs then
give the same result, which makes the rules testable and fair.

**Movement** is resolved one axis at a time. A blocked axis stops and the others continue, which is
why players slide along walls.

**Projectiles** move about 0.6 m per tick, so checking only where they land could skip thin walls.
The whole segment travelled is tested against each box instead.

- *In my own words, what would go wrong if movement used the time since the last frame:*

## TCP framing (`src/net`)

TCP is a stream of bytes with no message boundaries. One send can arrive in pieces, or several can
arrive together. Each message is therefore sent as `[length][type][payload]`, and the receiver
buffers until a whole one is there. HTTP's `Content-Length` solves the same problem.

**Never trust the length.** It is checked before waiting for that many bytes; otherwise a client
could claim a huge message and make the server store it.

**Nagle's algorithm** holds small sends back to batch them. Good for web pages, bad for games, so it
is off (`TCP_NODELAY`).

- *In my own words, why `recv` returning 20 bytes says nothing about messages:*

## Server authority (`src/server`)

The client sends what the player is *trying* to do. The server decides what *happened*. A modified
client can lie about its own buttons, but no message exists that says "I hit them". FastAPI
equivalent: never trust a price sent by the browser; look it up on the server.

Only the latest input counts per tick, so sending more gains nothing. A quick tap is remembered until
the next tick, so it is not lost either.

- *In my own words, one kind of cheating this does **not** prevent:*

## Interpolation (`src/client_core`)

Snapshots arrive unevenly. The client draws the world 3 ticks in the past, so it nearly always has
one snapshot before and one after the moment shown, and blends between them. The price is 50 ms of
delay. **Prediction**, not built here, would hide it by simulating your own movement locally and
correcting it when the server disagrees.

- *In my own words, interpolation versus prediction:*

## 3D pipeline (`src/render`, `src/math`)

Each corner of a shape goes through three matrices, applied right to left:

1. **Model** places the shape in the world.
2. **View** moves the world so that the camera is at the origin: the inverse of the camera's own
   placement.
3. **Projection** sets up the division by distance that makes far things small.

The **vertex shader** does this per corner, the GPU fills the triangles, and the **fragment shader**
picks each pixel's colour. The **depth buffer** remembers the nearest surface at each pixel, so
drawing order does not matter.

**Lighting** compares the direction a surface faces (its normal) with the direction of the sun, using
a dot product: 1 facing it, 0 side-on.

- *In my own words, why the view matrix is an inverse:*

## C++ habits used throughout

- **RAII:** an object acquires a resource in its constructor and releases it in its destructor, like
  a `with` block that is part of the type. See `Socket`, `Window`, `Mesh`.
- **Move, don't copy:** a `Socket` can be handed over but not duplicated, because two owners would
  close it twice.
- **Reference invalidation:** growing a `std::vector` can move its contents, leaving old references
  dangling. That is why nothing is added to or removed from the ECS while looping over it.
