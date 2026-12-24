# Arena: Roadmap

**Status:** M0 to M7 are built and tested. Left in M8: a playtest by two people on two computers, and a
demo video.

A small 3D multiplayer arena shooter with a self-written renderer, ECS and networking layer.

**Finished means:** two people on two machines play a full match for 10 minutes, without a crash,
and want a rematch.

## Architecture

```
            +-------------------- sim ---------------------+
            | ECS core, movement, collision, projectiles,  |
            | match rules. No window, no OpenGL, no sockets|
            +-------^------------------------------^-------+
                    |                              |
  +-----------------+-----+                +-------+---------------+
  | server (exe)          |  <-- intent -- | client (exe)          |
  | runs sim at fixed tick|  - snapshot -> | input, camera, draws  |
  | decides every outcome |                | the server's state    |
  +-----------+-----------+                +---+---------------+---+
              |                                |               |
              +------------- net --------------+            render
                 sockets, framing, messages            OpenGL, shaders, meshes
```

The rule that matters most: **`sim` never depends on `render` or `net`**. The server is a program
with no window, so the game rules have to run without one. It also makes them easy to unit test.

## Technical decisions

| Area | Choice | Reason |
|---|---|---|
| Platform | Native Windows, MSVC, x64 | Direct GPU driver access, RenderDoc, Visual Studio debugger format |
| Build | CMake, C++20 | Industry standard; each module is its own target |
| Graphics | OpenGL 4.3 core | Close to the 3.3 that most tutorials teach, plus built-in debug messages |
| Window and GL loading | GLFW, GLAD | Plumbing only; the renderer itself is ours |
| Maths | Own small library | About 160 lines cover what the game needs, so GLM was not worth adding |
| Sockets | Raw Winsock behind a small wrapper | Hiding it behind a library would hide what this project is meant to show |
| Server concurrency | One thread, non-blocking sockets | No locks or races; plenty for 4 players |
| Weapons | Visible moving projectiles, not instant-hit | They are natural ECS entities and avoid lag compensation |
| Camera | First-person, grown out of the free-fly camera | Third-person adds camera collision and aim-offset problems |
| Tests | doctest, on `sim` and `net` | Small, and the logic there is testable without a window |

## Milestones

Hours are the original estimates for someone new to C++ writing it all by hand.

| # | Milestone | Done when | Hours |
|---|---|---|---|
| M0 | Project skeleton | Client and server both build and call shared `sim` code | 3-5 |
| M1 | Window and triangle | A coloured triangle from my own shaders; resize and close work | 10-15 |
| M2 | Real 3D | Fly around a lit arena made of cubes | 15-20 |
| M3 | ECS core | Everything on screen is an entity; ECS has unit tests | 12-18 |
| M4 | Local game | One player moves, collides and shoots targets on a fixed tick | 15-20 |
| M5 | TCP foundations | Framed messages survive split, merged and malformed input, proven by tests | 15-20 |
| M6 | Networked movement | Two clients see each other move smoothly | 20-25 |
| M7 | The match | Damage, elimination, respawn, score, win condition, restart | 12-18 |
| M8 | Ship it | Real playtest, README, demo video, architecture write-up | 10-15 |

Total 112-156 hours, or roughly **145-200 with a 30% allowance for getting stuck**.
At 12 hours a week that is 3-4 months; at 8 hours a week, 4-6 months.

## Scope rules

**Core:** everything above, including simple snapshot interpolation in M6. Snapshots arrive less
often than the screen redraws, so without it other players visibly stutter.

**Cut first, in this order:** sound, textures, more than 2 players tested, HUD beyond health and
score, lighting beyond one directional light.

**Never cut:** server authority, framing and malformed-input handling, ECS, tests on `sim` and `net`.

**Only after M8:** UDP, client-side prediction, lag compensation, model loading, shadows, Linux server.

**Checkpoints:**
- End of M1: compare actual hours with the estimate and re-plan.
- End of M2: if over 50 hours in total, freeze all visual work until M7 is done.
- End of M6: this is already showable. Write a short README and start linking to it.
