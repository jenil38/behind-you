# Behind You

A co-op survival shooter for one to four people, in C++20, with its own renderer, sound, physics,
entity-component system and network layer. No game engine, and no downloaded assets: every texture,
model, animation and sound is calculated by the program itself.

**The monster that hunts you is invisible to you. Your friends can see it, and you can see theirs.**
So watch each other's backs, and shout.

![On the desert airfield, while a teammate shouts a warning](docs/playing.jpg)

Kill your own hunter, and for two seconds you see what was behind you all the time.

![The kill-cam: slow motion, a second camera, and the name of the monster](docs/kill-cam.jpg)

![The map where you choose an arena](docs/map.jpg)

## Play

You need Windows, a graphics card with OpenGL 4.3, CMake 3.24 or newer, and Visual Studio 2022 or its
Build Tools with C++.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
.\build\Release\client.exe
```

- **Play** opens a map of the region. Click an arena and start, with computer players on your side.
  Finish it and the next one follows.
- **Host for friends** opens the same map and shows an address. Friends on the same network choose **Join a friend** and type
  it. Windows asks once whether others may reach the game: allow private networks. Only play on
  networks you trust, as traffic is not encrypted.

| Control | Action |
|---|---|
| W A S D, Space | Move, jump |
| Mouse, left button | Aim, fire |
| Right button or F | Warn whoever the monster you point at is hunting. Anywhere else: mark the place for everybody |
| R | Reload, or put down what you carry |
| Tab | Map of the arena, and how everybody is doing |
| Esc | Menu (the game goes on) |
| F11, F3, F12 | Full screen, timings, save a picture |

Stand next to a fallen friend to help them up. Your own hunter gives itself away by its shadow in the
sun, by lightning, by rings in the water, and by your heartbeat.

| Arena | What to do | What is there |
|---|---|---|
| Container yard, at sunset | Carry five fuel cans to the generator. No hand is left to shoot | Stalkers come up from behind |
| Flooded station | Start three pumps | Crawlers use walls and ceilings. A Mimic looks like a friend, but only to you |
| Power plant, in a daytime storm | Hold two breakers at the same moment | The Warden changes whom it hunts in mid-fight |
| Desert airfield, 104 by 76 m in the sun | Switch on five radio beacons, in hangars, a plane and far corners | Everything at once, long ways between, and the Warden |

The pictures are the game itself, at 1600 by 900 on a laptop without a separate graphics card.

## How it works

```
 client: keys and mouse                   server: 60 ticks per second
 +-----------------------------+          +--------------------------------+
 | send buttons + aim direction| --TCP--> | check every message            |
 | show own steps at once      |          | move, collide, shoot, hunt     |
 | blend snapshots, draw, mix  | <--TCP-- | tell each player what they see |
 +-----------------------------+          +--------------------------------+
```

**The server decides everything.** A client can send two messages: a greeting, and the buttons it holds
plus where it is aiming. No message can claim a position or a hit, and only one input counts per tick.

**The server also keeps the secret.** It does not send you the monster that hunts you and ask the client
to hide it. It leaves it out of your messages, so no modified client can show it.

**Slow motion for one player only.** The world has one clock, and it belongs to the server. But a client
always shows moments that are already over, from the snapshots it has collected. In a kill-cam it plays them
back slowly, at first at a tenth of the speed, and returns to the present while the screen is black. Nobody
else notices, and the server lets nothing hurt you meanwhile.

| Module | Job |
|---|---|
| `src/math`, `src/ecs` | Vectors and matrices; entities and components in sparse sets |
| `src/sim` | The rules: movement, path finding, monsters, levels. Knows nothing of graphics or networking |
| `src/net` | Winsock wrapper, message framing, encoding and strict decoding |
| `src/server`, `src/host` | Connections, validation, the fixed-rate loop; the same server inside the game |
| `src/client_core` | Prediction of your own movement, interpolation of everything else |
| `src/bot` | Computer players. They use the same protocol as people, and see no more than people do |
| `src/render` | OpenGL renderer, see below |
| `src/audio` | Mixer with direction, distance and echo, on top of WASAPI |
| `src/client` | How it looks and sounds: places, bodies, animation, screen texts, map, menus |

Third-party code: GLFW (window and input), glad (loads OpenGL functions), doctest (tests).

**The renderer.** Physically based materials in HDR. Indirect light is ray-traced on the graphics card
while a level loads, into light maps and a light volume for whatever moves. Shadows from the sun and from up to four
flashlights, mirror images in water and wet ground, ray-marched haze, lightning, rain, bloom and a film curve. Each
picture is built up over several frames, which smooths edges and allows drawing fewer pixels: the
resolution follows the speed of the computer. Characters are modelled with distance functions, turned
into meshes, and animated by code.

## Design choices

- **TCP, with Nagle's algorithm off.** Ordered and reliable, so the protocol stays simple. The cost is
  that one lost packet delays everything behind it, which shows on poor connections.
- **Prediction only for your own body.** Your steps show at once and are replayed on top of each answer
  from the server. Everybody else is drawn 50 ms in the past, blended between two snapshots.
- **Moving projectiles, not instant hits,** so the server need not rewind time to be fair.
- **One server thread, non-blocking sockets.** No locks. Clients that stall, flood or send nonsense are
  disconnected without affecting the others.

## Other programs

```powershell
.\build\Release\server.exe --level 2          # a server without a window
.\build\Release\bot.exe 3 127.0.0.1           # three computer players
.\build\Release\client.exe --demo --level 3   # the game plays itself
```

## Tests

```powershell
ctest --test-dir build -C Release --output-on-failure -j 4
```

They cover the maths, the ECS, the rules of every monster and level, decoding of random bytes, a real
server with well-behaved and hostile clients over loopback TCP, prediction, the kill-cam's camera in
more than a thousand random places, the mixer and every sound, and the renderer by reading back pixels.

## Limits

Windows only. No encryption, no accounts, and only a direct connection to an address.
