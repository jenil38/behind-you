# Arena

A small 3D multiplayer arena shooter in C++20, with its own renderer, entity-component system and
network layer. No game engine. Two to four players, first to 10 eliminations.

![Two opponents seen in first person](docs/playing.png)

## Play

You need Windows, CMake 3.24 or newer, and Visual Studio 2022 or its Build Tools with C++.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

One person runs the server and tells the others their IP address (`ipconfig` shows it):

```powershell
.\build\Release\server.exe
```

Everyone, including that person, runs a client:

```powershell
.\build\Release\client.exe 192.168.1.20 YourName
```

Without arguments the client asks for both. Windows asks once whether the server may use the
network: allow private networks. Only play on networks you trust, as traffic is not encrypted.

**On your own:** start `server.exe --local`, add computer players with `bot.exe 3`, then run
`client.exe 127.0.0.1 YourName`.

| Control | Action |
|---|---|
| W A S D | Move |
| Space | Jump |
| Mouse, left button | Aim, fire |
| Esc | Free the cursor |

## How it works

```
 client: read keys and mouse              server: 60 ticks per second
 +-----------------------------+          +-------------------------------+
 | send buttons + aim direction| --TCP--> | check every message           |
 |                             |          | move, collide, shoot, score   |
 | blend snapshots, draw       | <--TCP-- | send everyone a snapshot      |
 +-----------------------------+          +-------------------------------+
```

**The server decides everything.** A client can send exactly two messages: a greeting, and the
buttons it holds plus where it is aiming. No message can claim a position, a hit or a score.
Sending input faster does not help either, because only one input counts per tick. This does not stop
software that aims for the player: that is legitimate input, produced by a program.

| Module | Job |
|---|---|
| `src/math` | Vectors, matrices, camera projection |
| `src/ecs` | Entities and components, stored in sparse sets |
| `src/sim` | The rules: movement, collision, projectiles, matches. Knows nothing of graphics or networking |
| `src/net` | Winsock wrapper, message framing, encoding and strict decoding |
| `src/server` | Connections, validation, timeouts, the fixed-rate loop |
| `src/client_core` | Client side of the protocol, snapshot interpolation |
| `src/render` | OpenGL 4.3: window, shaders, lit boxes, text |
| `src/client` | The game as the player sees it |
| `src/bot` | Computer players that use the same protocol as people |

Third-party code: GLFW (window and input), glad (loads OpenGL functions), doctest (tests).

## Design choices

- **TCP, with Nagle's algorithm off.** Ordered and reliable, so the protocol stays simple. The cost
  is that one lost packet delays everything behind it, which shows on poor connections.
- **Whole snapshots, not changes.** A full one is at most about 1.2 KB, and usually far less.
- **Interpolation, no prediction.** Clients draw the world 3 ticks (50 ms) in the past to hide uneven
  arrival. Your own movement therefore lags by that plus the round trip: fine on a home network,
  noticeable over the internet. Turning the view is immediate.
- **Moving projectiles, not instant hits.** Players lead their shots, so the server need not rewind
  time to be fair.
- **One server thread, non-blocking sockets.** No locks. Clients that stall, flood or send nonsense
  are disconnected without affecting the others.

## Tests

```powershell
ctest --test-dir build -C Release --output-on-failure -j 4
```

They cover the maths, the ECS, the game rules, message decoding with random bytes, a real server with
well-behaved and hostile clients over loopback TCP, and the renderer by reading back pixels.

## Possible next steps

Client-side prediction, UDP, lag compensation, sound, and a Linux server.
