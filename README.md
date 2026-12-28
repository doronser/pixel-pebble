# Pixel Pebble

Upload a photo, get a **living watchface** for the Pebble Time 2: an 8-bit version of your picture where the scene itself tells the time. No HUD, no status bar. Once a minute something in the picture happens and the digits change.

<p align="center">
  <img src="docs/ember-photo.jpg" height="200" alt="Input photo">
  &nbsp;&rarr;&nbsp;
  <img src="docs/ember-minute.gif" height="200" alt="Resulting watchface: an ember drops from a lantern and burns in the new minute">
</p>

*Left: the photo. Right: "Ember Light", built end to end by an AI agent. Every minute the right lantern drops an ember that burns the old digit away and lights the new one. The three lanterns are the battery gauge; they go dark if the phone disconnects.*

This was a quick hackathon project, so treat it as a demo, not a product. The slide deck lives in the companion repo [pixel-pebble-demo](https://github.com/doronser/pixel-pebble-demo).

## Why

I wanted a Pebble watchface in the spirit of [pebble-mario](https://github.com/ClusterM/pebble-mario) made from *my own* photos. A static pixelized photo with a clock stuck on top (v1 of this project) looked fine but felt dead. The more interesting question was whether an agent could do what a watchface artist does: pick a spot for the time, decide what the battery and Bluetooth states look like *inside the picture*, and choreograph a small animation for every minute change.

<p align="center"><img src="docs/scene-is-ui.png" width="720" alt="The scene is the UI: lanterns are the battery, a plaque is the date, the sign is the clock"></p>

## How it works

There are two stages: a fast, deterministic photo-to-pixel-art step, then a slow agentic step that turns that art into code.

### 1. Photo to pixel art (~20 s)

[Kling v3](https://klingai.com) restyles the photo as pixel art, then `app/pixelize.py` snaps it to the Pebble's 64-color palette at 200x228 using **Bayer 4x4 ordered dithering**. Ordered dithering rather than error diffusion, because it is stable from frame to frame once parts of the scene animate. Without Kling (no API key) the raw photo is pixelized directly.

### 2. Pixel art to living scene (~15 min, ~$2)

A Sonnet call looks at the picture and proposes three scene concepts (~2 min, ~$0.20). After the user picks one, a **director agent** (headless Claude Code, Opus) builds it, with a sprite-artist subagent, a critic subagent and two skills (`living-scene`, `pebble-watchface`) loaded on demand. A Haiku "narrator" turns the agent's log into plain-English progress lines for the UI.

```mermaid
flowchart LR
    photo[Photo] --> web[Next.js UI<br/>6 steps]
    web --> api[FastAPI<br/>job store]
    api --> kling[Kling v3<br/>pixel art]
    kling --> dither[Bayer dither<br/>64 colors]
    dither --> concepts[Sonnet<br/>3 concepts]
    concepts -->|user picks one| queue[(job queue<br/>files)]
    queue --> runner

    subgraph runner[scene-runner container]
        direction TB
        director[Director<br/>Opus, Claude Code]
        critic[Critic<br/>Sonnet]
        sprite[Sprite artist<br/>Sonnet]
        host[Host renderer<br/>exact frames in ~4 s]
        emu[QEMU emulator<br/>final check]
        build[Pebble SDK<br/>.pbw]
        director <--> critic
        director <--> sprite
        director --> host
        director --> emu
        director --> build
    end

    runner --> watch[Watch<br/>.pbw + QR]
    runner -. narrator lines .-> web
```

<p align="center"><img src="docs/system-map.png" width="900" alt="Animated-deck version of the system map with real outputs at each stage"></p>

### The trick: a fixed engine and a host renderer

Letting an agent write a whole watchface from scratch is slow and fragile. Instead:

- **`scene-kit/engine/stage.c`** is a fixed ~320-line engine that owns the window, the frame loop, and the time / tap / battery / Bluetooth services. The agent never touches it.
- The agent writes only **`scene.c`**, which implements a small contract (`scene_begin`, `scene_event_duration`, `scene_draw(ctx, bounds, t)`, `scene_battery`, `scene_bluetooth`). `scene_draw` must be a *pure function of t*.
- Because of that, the scene's own C code can be compiled against a PNG-writing stand-in for the Pebble drawing API (`scene-kit/renderer/host.c`) and rendered **frame-exact in ~4 s**, versus about a minute for 36 sampled frames in the emulator. The critic reviews those frames, so its feedback cites real frame numbers and pixel coordinates.
- The emulator is only used for a final sanity check, and the Pebble SDK produces the `.pbw`.

<p align="center"><img src="docs/engine-renderer.png" width="900" alt="stage.h contract, emulator vs renderer timing, pixel diff, and the 09:59 to 10:00 worst case"></p>

### Request flow

```mermaid
sequenceDiagram
    actor U as User
    participant F as Next.js
    participant A as FastAPI
    participant Q as /scene-jobs
    participant R as scene-runner
    U->>F: upload photo
    F->>A: POST /api/generate-avatar
    A-->>F: pixel-art preview
    F->>A: POST /scene/concepts
    A->>Q: concepts request
    Q->>R: Sonnet vision call
    R-->>A: 3 concepts
    U->>F: pick one
    F->>A: POST /scene/build
    A->>Q: build request
    R->>R: director + critic + renderer loop
    loop poll
        F->>A: GET /scene/status
        A-->>F: stage + narrator line
    end
    R-->>A: .pbw, GIFs, state shots
    U->>F: scan QR, install on watch
    U->>F: "make the ember bigger" (optional)
    F->>A: POST /scene/revise
    A->>Q: resume same agent session
```

The API and the runner talk only through files in `scene-jobs/`, so the runner has no ports and no network exposure.

## Results

Six photos, six scenes. Five were built end to end by the agent in roughly 15 minutes and $2 to $3 of API usage each; "The Bridge" was a hand-directed prototype used to design the engine.

<p align="center"><img src="docs/gallery.png" width="900" alt="Gallery of six photos and the watchfaces made from them"></p>

Another one, "Lamp Bump": Mario jogs past the Painted Ladies and bonks the streetlamp every minute, which ticks the clock forward.

<p align="center">
  <img src="docs/lamp-photo.jpg" height="200" alt="Painted Ladies photo">
  &nbsp;&rarr;&nbsp;
  <img src="docs/lamp-minute.gif" height="200" alt="Lamp Bump minute animation">
</p>

## Layout

| Path | What |
|---|---|
| `frontend/` | Next.js UI (Photo, Pixel look, Concept, Build, Install, Changes) |
| `app/` | FastAPI backend: Kling call, pixelizer, job store, `.pbw` build queue |
| `builder/` | Pebble SDK container that builds classic (static face) watchfaces from `build-queue/` |
| `scene-kit/` | The living-scene part: runner, fixed engine, host renderer, agent skills and subagents, examples |
| `watchface-template/` | Template for the static v1 watchface |
| `docs/` | Images used in this README |

## Run it

Needs Docker. The compose file expects an external `edge-pebble` network and is wired for Traefik labels, so for a local try-out you will want to adapt the ports.

```bash
docker network create edge-pebble              # if you don't have one
cat > .env <<'EOF'
KLING_API_KEY=...                  # optional: without it the photo is pixelized directly
PEBBLE_BASIC_AUTH='user:hash'      # login for the web page; hash from: openssl passwd -apr1
CLAUDE_CODE_OAUTH_TOKEN=...        # needed for the living-scene agent
SUBDOMAIN=pebbleface.example.com
EOF
docker compose up -d --build
```

The `.pbw` it produces can be sideloaded onto a Pebble Time 2 (or the emulator) via the QR code on the install step.

## Caveats

- Hackathon code. Expect rough edges and hardcoded assumptions (200x228 Time 2 screen only).
- Agent builds cost real money and sometimes need a revision round; the critic catches most, not all, glitches.
- The GIFs are renders of the scene code (host renderer/emulator), not footage of a real watch.
