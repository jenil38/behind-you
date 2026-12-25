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

One input counts per tick, so sending more gains nothing. A few wait in a short queue, because
networks deliver unevenly.

**Secrets stay on the server.** Hiding the monster that hunts you in the client would only be a polite
request. `World::view_for` leaves it out of that player's snapshot, so there is nothing to find.

- *In my own words, one kind of cheating this does **not** prevent:*

## Interpolation (`src/client_core`)

Snapshots arrive unevenly. The client draws the world 3 ticks in the past, so it nearly always has
one snapshot before and one after the moment shown, and blends between them. The price is 50 ms of
delay.

**Prediction** hides that delay for your own body. The client runs the same movement code as the server
at once, and keeps the inputs it has sent. Each snapshot says which input the server heard last. The
client then starts from the server's position and replays the inputs after that one. If both agree,
nothing is visible. If not, the small error fades out over a few frames.

- *In my own words, interpolation versus prediction:*

## Slow motion in a multiplayer game (`src/client_core/kill_cam.cpp`)

Time cannot slow down for one player: there is one world, and the server keeps its clock. But the display is
already a playback of old snapshots, so it can play them more slowly. During a kill-cam it falls up to two seconds
behind, and then jumps back to the present while the screen is black for a moment. The player cannot see what is
coming, so meanwhile the client sends no buttons and the server lets nothing hurt them.

**Where to put the camera.** It tries 24 places around the monster and gives each one points: is the way there
free, is the face visible, is anybody in front, does the sun shine on that side? The best one wins. Nobody can look
at every case, so a test tries hundreds of random situations in every arena and counts the bad pictures.

- *In my own words, why the other players notice nothing:*

## 3D pipeline (`src/render`, `src/math`)

Each corner of a shape goes through three matrices, applied right to left:

1. **Model** places the shape in the world.
2. **View** moves the world so that the camera is at the origin: the inverse of the camera's own
   placement.
3. **Projection** sets up the division by distance that makes far things small.

The **vertex shader** does this per corner, the GPU fills the triangles, and the **fragment shader**
picks each pixel's colour. The **depth buffer** remembers the nearest surface at each pixel, so
drawing order does not matter.

**Physically based light.** A material is described by its colour, its roughness and whether it is metal. The same
formula (GGX) then looks right under every lamp, because it never reflects more light than arrives.

**Baked light.** Light that bounces off walls costs too much per frame. While a level loads, the graphics
card follows rays from every point of every surface and stores the result in a texture, the light map.
Things that move read a coarse 3D grid instead.

**Shadow map.** The scene is drawn from the lamp first, keeping only distances. A point is in shadow if the
lamp saw something nearer in that direction.

**Building a picture over time.** Each frame looks through slightly different points of its pixels. The last
picture is moved along with everything in it and averaged in. Where something was hidden before, the past
is thrown away; otherwise things would leave ghosts.

- *In my own words, why the view matrix is an inverse:*

## Frame pacing (`src/render/window.cpp`)

The game once ran at exactly 30 frames a second although each frame took 12 ms. Waiting for the screen left the
graphics card idle, so it lowered its clock to save power, so every frame came slightly too late and had to wait for
the next refresh. The lesson: time spent is not time needed. The resolution now reacts to frames that really
are late.

- *In my own words, why a faster frame rate can need a lower resolution, but not the other way round:*

**The average hides the worst.** Sixty frames a second can still feel bad if one of them takes a quarter of a second.
So the display on F3 also shows the slowest one. It pointed to two stumbles:

- A shouted warning shrinks through 26 sizes, and each size drew a whole new alphabet. Now a letter is drawn
  when it is first needed.
- The next arena went to the graphics card in the very moment the last monster fell. Now that waits until the
  screen is black.

## Finding a freeze

The game sometimes stopped for good when an arena appeared. The way to the cause:

1. **Where?** Another program can read which function a stuck one is in. It was inside the graphics driver, waiting
   for a graphics card that no longer answered.
2. **Since when?** Windows keeps a log of every time the graphics card had to be restarted. The first entry was
   minutes before one particular commit.
3. **What changed?** The difference to the commit before had a few hundred lines, not the 23 000 of the whole program.
4. **Which line?** A small program did only that, again and again, with one suspect switched off at a time.

It was the clearing of the smaller versions of a texture, which the driver makes itself anyway. OpenGL allows it, but this
driver hangs on it now and then. The fix has a comment, or somebody would tidy it up again.

- *In my own words, why small commits made this easy:*

## Sound (`src/audio`)

A sound is a list of 48 000 numbers per second, and mixing is adding. The sound card asks for the next few hundred
from its own thread, and being late once is a crackle, so that thread only ever waits for a very short lock.

**Direction** comes from three small differences between the ears: the far one hears it up to 0.7 ms later, quieter,
and duller, because the head is in the way. What is behind sounds duller in both.

**Echo** is eight delays of different lengths that feed into each other.

**Music** is three loops of exactly the same length, on the same chords. All of them always run, and the game only
changes how loud each one is, so a fight can fade in on the beat. It steps back when something is behind you, because
then listening matters more. Low notes are equal in both ears: small speakers would add them up to nothing otherwise.

## C++ habits used throughout

- **RAII:** an object acquires a resource in its constructor and releases it in its destructor, like
  a `with` block that is part of the type. See `Socket`, `Window`, `Mesh`.
- **Move, don't copy:** a `Socket` can be handed over but not duplicated, because two owners would
  close it twice.
- **Reference invalidation:** growing a `std::vector` can move its contents, leaving old references
  dangling. That is why nothing is added to or removed from the ECS while looping over it.
