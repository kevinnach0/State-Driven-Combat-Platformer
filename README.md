# ⚔️ Apex Blade
### A Vertical State-Machine Combat Platformer

**Apex Blade** is a 2D combat platformer built with **C++17 and Raylib**, focused on responsive movement, aerial combat, and state-driven gameplay mechanics.

The project explores how a vertical state machine can coordinate player movement, jumping, falling, and combat interactions while keeping gameplay behavior consistent.

## ✨ Features

- **State-driven movement:** Three vertical states — Grounded, Jumping, and Falling — manage the player's movement and transitions.
- **Responsive jumping:** Includes coyote time, jump buffering, double jumping, and variable jump height.
- **Context-sensitive combat:** Different attacks become available depending on the player's current vertical state.
- **Enemy interactions:** Attacks apply damage, knockback, and special combat effects.
- **Combo system:** Build combos by chaining successful hits and increase your score.
- **Visual feedback:** Includes particles, impact effects, screen shake, and shockwaves.
- **Debugging HUD:** Displays the current movement state, velocity, remaining air jumps, score, combos, and recent state transitions.

## 🎮 Combat System

Combat is designed around the player's vertical state, giving each stage of movement its own attack possibilities.

| Player State | Input | Attack |
|---|---|---|
| Grounded | J | Ground Slash |
| Grounded | W + J | Uppercut Launch |
| Jumping | J | Rising Spin |
| Jumping | S + J | Meteor Slam |
| Falling | J | Pogo Thrust |
| Falling | S + J | Meteor Slam |

### Special Mechanics

- **Uppercut Launch:** Launches the player upward while damaging and knocking enemies into the air.
- **Pogo Thrust:** Bouncing off an enemy restores an air jump and transitions the player back into the Jumping state.
- **Meteor Slam:** Accelerates the player downward and generates a shockwave upon landing.

## 🕹️ Controls

| Key | Action |
|---|---|
| A / D | Move left and right |
| Arrow Keys | Alternative movement controls |
| Space | Jump / Double Jump |
| J / K | Attack |
| W / Up | Select upward attack |
| S / Down | Select downward attack |
| R | Reset enemies and score |

## 🧠 Architecture

One of the central ideas behind Apex Blade is using a **single source of truth for vertical movement states**.

The `VerticalState` enum defines the player's current vertical condition:

- `Grounded`
- `Jumping`
- `Falling`

State changes are handled through `TransitionTo()`, which centralizes transition-related behavior, including:

- Synchronizing convenience flags.
- Resetting movement-related values.
- Triggering landing and jumping effects.
- Handling Meteor Slam impacts.
- Recording transitions for debugging.

This approach helps keep movement behavior consistent and makes it easier to understand how different gameplay mechanics interact.

## 🛠️ Technologies

- **Language:** C++17
- **Graphics and game framework:** Raylib
- **Standard Library:** STL (`vector`, `deque`, `string`, `algorithm`, and more)

## 🚀 Building the Project

Make sure you have a C++ compiler and Raylib installed.

**Linux**

```bash
g++ apex_blade.cpp -o apex_blade -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
```

**Windows (MinGW)**

```bash
g++ apex_blade.cpp -o apex_blade.exe -lraylib -lopengl32 -lgdi32 -lwinmm
```

Run the generated executable to start the game.

## 📌 Project Goals

Apex Blade is an exploration of state-machine-driven gameplay and responsive combat mechanics.

Its main goal is to demonstrate how movement states, attack conditions, physics, and combat interactions can work together through a centralized transition system.

---

**Thanks for checking out Apex Blade!** ⚔️
