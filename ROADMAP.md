# Behind You: Roadmap

**Status:** four arenas chosen on a map, four kinds of monsters, sound, music, menus, hosting, an opening and a kill-cam
are built. Left: a playtest by people on two computers, and a demo video.

**Finished means:** two people on two computers play it through and want another go.

## The idea

One rule makes it different from other co-op shooters: you cannot see what hunts you, your friends can.
Everything else follows from it. Levels force people to split their attention (carrying, standing still,
being in two places), and each monster attacks the trust between them in another way.

## Rules for the code

- `sim` never depends on `render`, `net` or `audio`. The server has no window, and tests need none.
- The server never sends a player what that player must not know.
- What is seen and heard follows from snapshots. Nothing in the client can influence the game.
- Tests for `sim` and `net` come with every change.

## Technical decisions

| Area | Choice | Reason |
|---|---|---|
| Platform | Native Windows, MSVC, x64 | Direct GPU driver access, good debuggers |
| Graphics | OpenGL 4.3 core | Compute shaders and storage buffers, without the ceremony of Vulkan |
| Content | All of it calculated | No licences, no files, and a level can be changed in code |
| Indirect light | Traced while loading | Far too slow per frame on integrated graphics, and lamps stay where they are |
| Edges | Several frames averaged | Multisampling cost a fifth of the frame and did nothing for shiny surfaces |
| Frame rate | The resolution adapts | A thin laptop slows its chips down when warm |
| Slow motion | Only in the picture of one player | The world has one clock, and the others are still running for their lives |
| Sockets | Raw Winsock behind a wrapper | Hiding it behind a library would hide what this project is meant to show |

## Later, if at all

More levels and monsters, UDP, encryption, a Linux server, gamepads.
