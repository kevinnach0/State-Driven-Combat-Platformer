#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <deque>
#include <string>
#include <vector>

// ============================================================================
// APEX BLADE - Vertical State-Machine Combat Platformer (Raylib + C++17)
// Compile (Linux): g++ apex_blade.cpp -o apex_blade -lraylib -lGL -lm -lpthread -ldl -lrt -lX11
// Compile (Win/MinGW): g++ apex_blade.cpp -o apex_blade.exe -lraylib -lopengl32 -lgdi32 -lwinmm
// ============================================================================

enum class VerticalState {
    Grounded,
    Jumping,
    Falling
};

enum class AttackType {
    None,
    GroundSlash,     // Grounded: J
    UppercutLaunch,  // Grounded: W + J  -> forces Grounded -> Jumping
    RisingSpin,      // Jumping:  J
    PogoThrust,      // Falling:  J      -> on hit, forces Falling -> Jumping
    MeteorSlam       // Falling:  S + J  -> on landing, Falling -> Grounded triggers shockwave
};

static const char* StateToString(VerticalState s) {
    switch (s) {
        case VerticalState::Grounded: return "GROUNDED";
        case VerticalState::Jumping:  return "JUMPING";
        case VerticalState::Falling:  return "FALLING";
    }
    return "UNKNOWN";
}

static Color StateToColor(VerticalState s) {
    switch (s) {
        case VerticalState::Grounded: return Color{ 62, 207, 142, 255 };  // Emerald
        case VerticalState::Jumping:  return Color{ 56, 189, 248, 255 };  // Sky Blue
        case VerticalState::Falling:  return Color{ 251, 146, 60, 255 };  // Amber Orange
    }
    return WHITE;
}

struct TransitionEvent {
    std::string text;
    Color color;
};

struct Platform {
    Rectangle rect;
    bool oneWay;
};

struct Shockwave {
    Vector2 origin;
    float radius;
    float maxRadius;
    float life;
    float maxLife;
    bool active;
};

struct Particle {
    Vector2 pos;
    Vector2 vel;
    float life;
    float maxLife;
    float size;
    Color color;
};

struct Enemy {
    Rectangle rect;
    Vector2 vel;
    int hp;
    int maxHp;
    float hitFlash;
    float patrolDir;
    float minX;
    float maxX;
    bool isGrounded;
    bool alive;
};

struct Player {
    Rectangle rect = { 220, 480, 34, 48 };
    Vector2 vel = { 0, 0 };
    float facing = 1.0f;

    // ------------------------------------------------------------------------
    // SINGLE SOURCE OF TRUTH: Vertical state + synced convenience flags
    // ------------------------------------------------------------------------
    VerticalState state = VerticalState::Falling;
    bool isGrounded = false;
    bool isJumping  = false;
    bool isFalling  = true;

    // Jump feel timers
    float coyoteTimer = 0.0f;
    float jumpBufferTimer = 0.0f;
    int airJumpsLeft = 1;
    bool slamArmed = false;

    // Attack state
    AttackType attack = AttackType::None;
    float attackTimer = 0.0f;
    float attackDuration = 0.0f;
    float attackCooldown = 0.0f;
    Rectangle attackHitbox = { 0, 0, 0, 0 };
    bool attackConnected = false;

    // Combat feedback
    int combo = 0;
    float comboTimer = 0.0f;
    int score = 0;
    float shakeTimer = 0.0f;

    // Live log of state transitions for debugging/learning
    std::deque<TransitionEvent> transitionLog;

    void SyncFlags() {
        isGrounded = (state == VerticalState::Grounded);
        isJumping  = (state == VerticalState::Jumping);
        isFalling  = (state == VerticalState::Falling);
    }

    // Every state change flows through this single function.
    // On-exit and on-enter side effects live here so mechanics stay consistent.
    void TransitionTo(VerticalState next, const char* reason, std::vector<Particle>& particles, std::vector<Shockwave>& waves) {
        if (state == next) return;
        VerticalState prev = state;

        // --- ON EXIT logic ---
        if (prev == VerticalState::Grounded && next == VerticalState::Falling) {
            // Walked off a ledge -> grant coyote time
            coyoteTimer = 0.12f;
        }

        // --- COMMIT STATE & SYNC FLAGS ---
        state = next;
        SyncFlags();

        // --- ON ENTER logic ---
        if (next == VerticalState::Grounded) {
            airJumpsLeft = 1;
            coyoteTimer = 0.12f;

            // Meteor Slam detonates on the exact Falling -> Grounded edge!
            if (prev == VerticalState::Falling && slamArmed) {
                slamArmed = false;
                attack = AttackType::None;
                attackTimer = 0.0f;
                shakeTimer = 0.22f;
                waves.push_back({ { rect.x + rect.width * 0.5f, rect.y + rect.height }, 16.0f, 190.0f, 0.35f, 0.35f, true });
                for (int i = 0; i < 18; ++i) {
                    float dir = (i % 2 == 0) ? 1.0f : -1.0f;
                    particles.push_back({
                        { rect.x + rect.width * 0.5f, rect.y + rect.height },
                        { dir * (120.0f + (float)GetRandomValue(0, 220)), (float)GetRandomValue(-280, -80) },
                        0.45f, 0.45f, 5.0f, Color{ 251, 146, 60, 255 }
                    });
                }
                reason = "Meteor Slam Impact!";
            } else if (prev == VerticalState::Falling) {
                // Soft landing dust
                for (int i = 0; i < 6; ++i) {
                    particles.push_back({
                        { rect.x + rect.width * 0.5f, rect.y + rect.height },
                        { (float)GetRandomValue(-90, 90), (float)GetRandomValue(-70, -20) },
                        0.28f, 0.28f, 4.0f, Color{ 148, 163, 184, 255 }
                    });
                }
            }
        } else if (next == VerticalState::Jumping) {
            coyoteTimer = 0.0f;
            slamArmed = false;
            for (int i = 0; i < 7; ++i) {
                particles.push_back({
                    { rect.x + rect.width * 0.5f, rect.y + rect.height },
                    { (float)GetRandomValue(-100, 100), (float)GetRandomValue(20, 120) },
                    0.25f, 0.25f, 4.0f, Color{ 56, 189, 248, 255 }
                });
            }
        }

        // Record in HUD log
        std::string entry = std::string(StateToString(prev)) + " -> " + StateToString(next) + " (" + reason + ")";
        transitionLog.push_front({ entry, StateToColor(next) });
        if (transitionLog.size() > 6) {
            transitionLog.pop_back();
        }
    }
};

static void SpawnEnemies(std::vector<Enemy>& enemies) {
    enemies.clear();
    enemies.push_back({ { 520, 560, 38, 44 }, { 0, 0 }, 6, 6, 0,  1.0f, 360, 820, false, true });
    enemies.push_back({ { 760, 560, 38, 44 }, { 0, 0 }, 6, 6, 0, -1.0f, 480, 980, false, true });
    enemies.push_back({ { 320, 360, 38, 44 }, { 0, 0 }, 4, 4, 0,  1.0f, 180, 440, false, true });
    enemies.push_back({ { 740, 310, 38, 44 }, { 0, 0 }, 4, 4, 0, -1.0f, 660, 940, false, true });
}

int main() {
    const int screenW = 1120;
    const int screenH = 680;
    InitWindow(screenW, screenH, "APEX BLADE - Raylib Vertical State Machine Combat");
    SetTargetFPS(60);

    std::vector<Platform> platforms = {
        { { 0, 610, (float)screenW, 70 }, false },   // Main floor
        { { 160, 430, 300, 18 }, true },             // Left mid platform
        { { 640, 380, 320, 18 }, true },             // Right mid platform
        { { 420, 240, 240, 18 }, true }              // High apex platform
    };

    Player player;
    std::vector<Enemy> enemies;
    std::vector<Particle> particles;
    std::vector<Shockwave> waves;
    SpawnEnemies(enemies);

    // Physics constants
    const float MOVE_SPEED       = 360.0f;
    const float GRAVITY_UP       = 1650.0f;  // While isJumping
    const float GRAVITY_DOWN     = 2250.0f;  // While isFalling (snappier descent)
    const float JUMP_VELOCITY    = -690.0f;
    const float POGO_VELOCITY    = -610.0f;
    const float UPPERCUT_VEL     = -640.0f;
    const float SLAM_VELOCITY    = 980.0f;
    const float MAX_FALL_SPEED   = 1050.0f;

    while (!WindowShouldClose()) {
        float dt = std::min(GetFrameTime(), 0.05f);

        // Reset enemies with R
        if (IsKeyPressed(KEY_R)) {
            SpawnEnemies(enemies);
            player.combo = 0;
            player.score = 0;
        }

        // Timers
        if (player.coyoteTimer > 0)     player.coyoteTimer -= dt;
        if (player.jumpBufferTimer > 0) player.jumpBufferTimer -= dt;
        if (player.attackCooldown > 0)  player.attackCooldown -= dt;
        if (player.shakeTimer > 0)      player.shakeTimer -= dt;
        if (player.comboTimer > 0) {
            player.comboTimer -= dt;
            if (player.comboTimer <= 0) player.combo = 0;
        }

        // Input
        float moveInput = 0.0f;
        if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  moveInput -= 1.0f;
        if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) moveInput += 1.0f;
        bool holdUp   = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP);
        bool holdDown = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
        bool jumpPressed  = IsKeyPressed(KEY_SPACE);
        bool jumpReleased = IsKeyReleased(KEY_SPACE);
        bool attackPressed = IsKeyPressed(KEY_J) || IsKeyPressed(KEY_K);

        if (moveInput != 0.0f && !player.slamArmed) {
            player.facing = (moveInput > 0.0f) ? 1.0f : -1.0f;
        }

        if (jumpPressed) {
            player.jumpBufferTimer = 0.12f;
        }

        // --------------------------------------------------------------------
        // 1. STATE-DRIVEN JUMPING (Uses isGrounded, coyoteTimer, isFalling)
        // --------------------------------------------------------------------
        if (player.jumpBufferTimer > 0.0f) {
            if (player.isGrounded || player.coyoteTimer > 0.0f) {
                player.vel.y = JUMP_VELOCITY;
                player.jumpBufferTimer = 0.0f;
                const char* why = player.isGrounded ? "Jump" : "Coyote Jump";
                player.TransitionTo(VerticalState::Jumping, why, particles, waves);
            } else if ((player.isJumping || player.isFalling) && player.airJumpsLeft > 0) {
                player.vel.y = JUMP_VELOCITY * 0.90f;
                player.airJumpsLeft--;
                player.jumpBufferTimer = 0.0f;
                player.TransitionTo(VerticalState::Jumping, "Double Jump", particles, waves);
            }
        }

        // Variable jump height: releasing jump early cuts upward velocity -> Falling
        if (jumpReleased && player.isJumping && player.vel.y < -180.0f) {
            player.vel.y *= 0.45f;
        }

        // --------------------------------------------------------------------
        // 2. STATE-DRIVEN ATTACK SYSTEM
        //    Each VerticalState unlocks a distinct attack & state transition
        // --------------------------------------------------------------------
        if (attackPressed && player.attackCooldown <= 0.0f && !player.slamArmed) {
            player.attackConnected = false;

            if (player.isGrounded) {
                if (holdUp) {
                    // Uppercut launches player straight into Jumping state
                    player.attack = AttackType::UppercutLaunch;
                    player.attackDuration = 0.24f;
                    player.attackTimer = 0.24f;
                    player.attackCooldown = 0.28f;
                    player.vel.y = UPPERCUT_VEL;
                    player.vel.x = player.facing * 120.0f;
                    player.TransitionTo(VerticalState::Jumping, "Uppercut Launch", particles, waves);
                } else {
                    // Fast horizontal ground cleave
                    player.attack = AttackType::GroundSlash;
                    player.attackDuration = 0.16f;
                    player.attackTimer = 0.16f;
                    player.attackCooldown = 0.22f;
                    player.vel.x = player.facing * 420.0f;
                }
            } else if (player.isJumping) {
                if (holdDown) {
                    // Cancel upward momentum straight into Meteor Slam (Jumping -> Falling)
                    player.attack = AttackType::MeteorSlam;
                    player.attackTimer = 99.0f;
                    player.slamArmed = true;
                    player.vel.x = 0.0f;
                    player.vel.y = SLAM_VELOCITY;
                    player.TransitionTo(VerticalState::Falling, "Dive Cancel", particles, waves);
                } else {
                    // Wide rising spin slash with slight hangtime
                    player.attack = AttackType::RisingSpin;
                    player.attackDuration = 0.22f;
                    player.attackTimer = 0.22f;
                    player.attackCooldown = 0.28f;
                    player.vel.y *= 0.6f;
                }
            } else if (player.isFalling) {
                if (holdDown) {
                    // Armed Meteor Slam: detonates on Falling -> Grounded
                    player.attack = AttackType::MeteorSlam;
                    player.attackTimer = 99.0f;
                    player.slamArmed = true;
                    player.vel.x = 0.0f;
                    player.vel.y = SLAM_VELOCITY;
                } else {
                    // Pogo Downward Thrust: hitting enemy forces Falling -> Jumping
                    player.attack = AttackType::PogoThrust;
                    player.attackDuration = 0.20f;
                    player.attackTimer = 0.20f;
                    player.attackCooldown = 0.24f;
                }
            }
        }

        // --------------------------------------------------------------------
        // 3. HORIZONTAL MOVEMENT & GRAVITY (Asymmetric jump vs fall gravity)
        // --------------------------------------------------------------------
        if (!player.slamArmed) {
            float targetVx = moveInput * MOVE_SPEED;
            float accel = player.isGrounded ? 18.0f : 12.0f;
            player.vel.x += (targetVx - player.vel.x) * std::min(1.0f, accel * dt);
        }

        float gravity = player.isJumping ? GRAVITY_UP : GRAVITY_DOWN;
        if (player.attack == AttackType::RisingSpin) {
            gravity *= 0.45f; // Hangtime boost during spin slash
        }
        player.vel.y = std::min(player.vel.y + gravity * dt, MAX_FALL_SPEED);

        // Move X
        player.rect.x += player.vel.x * dt;
        if (player.rect.x < 0) player.rect.x = 0;
        if (player.rect.x + player.rect.width > screenW) player.rect.x = screenW - player.rect.width;

        // Move Y & Platform Collisions
        float prevBottom = player.rect.y + player.rect.height;
        player.rect.y += player.vel.y * dt;
        bool landedThisFrame = false;

        for (const auto& plat : platforms) {
            bool overlapsX = (player.rect.x + player.rect.width > plat.rect.x) &&
                             (player.rect.x < plat.rect.x + plat.rect.width);
            if (!overlapsX) continue;

            float newBottom = player.rect.y + player.rect.height;
            bool crossingTop = (prevBottom <= plat.rect.y + 8.0f) && (newBottom >= plat.rect.y);

            if (player.vel.y >= 0.0f && crossingTop) {
                player.rect.y = plat.rect.y - player.rect.height;
                player.vel.y = 0.0f;
                landedThisFrame = true;
                break;
            }
        }

        // --------------------------------------------------------------------
        // 4. CONTINUOUS VERTICAL STATE TRANSITION CHECK
        // --------------------------------------------------------------------
        if (landedThisFrame) {
            if (!player.isGrounded) {
                player.TransitionTo(VerticalState::Grounded, "Landed", particles, waves);
            }
        } else {
            if (player.isGrounded) {
                player.TransitionTo(VerticalState::Falling, "Left Ledge", particles, waves);
            } else if (player.isJumping && player.vel.y >= 0.0f) {
                player.TransitionTo(VerticalState::Falling, "Apex Reached", particles, waves);
            }
        }

        // --------------------------------------------------------------------
        // 5. UPDATE ACTIVE ATTACK HITBOX & COMBAT INTERACTIONS
        // --------------------------------------------------------------------
        if (player.attack != AttackType::None) {
            if (!player.slamArmed) {
                player.attackTimer -= dt;
                if (player.attackTimer <= 0.0f) {
                    player.attack = AttackType::None;
                }
            }

            Vector2 center = { player.rect.x + player.rect.width * 0.5f, player.rect.y + player.rect.height * 0.5f };
            switch (player.attack) {
                case AttackType::GroundSlash:
                    player.attackHitbox = {
                        player.facing > 0 ? player.rect.x + player.rect.width : player.rect.x - 64.0f,
                        player.rect.y + 6, 64, 34
                    };
                    break;
                case AttackType::UppercutLaunch:
                    player.attackHitbox = {
                        player.facing > 0 ? player.rect.x + 8 : player.rect.x - 42.0f,
                        player.rect.y - 26, 68, 62
                    };
                    break;
                case AttackType::RisingSpin:
                    player.attackHitbox = { center.x - 52, center.y - 44, 104, 88 };
                    break;
                case AttackType::PogoThrust:
                    player.attackHitbox = { player.rect.x - 10, player.rect.y + player.rect.height - 6, player.rect.width + 20, 44 };
                    break;
                case AttackType::MeteorSlam:
                    player.attackHitbox = { player.rect.x - 14, player.rect.y + player.rect.height - 10, player.rect.width + 28, 30 };
                    break;
                default:
                    player.attackHitbox = { 0, 0, 0, 0 };
                    break;
            }

            // Check hits against enemies
            for (auto& e : enemies) {
                if (!e.alive || e.hitFlash > 0.0f) continue;
                if (CheckCollisionRecs(player.attackHitbox, e.rect)) {
                    int dmg = (player.attack == AttackType::UppercutLaunch) ? 2 : 1;
                    e.hp -= dmg;
                    e.hitFlash = 0.16f;
                    player.combo++;
                    player.comboTimer = 2.6f;
                    player.score += 100 * player.combo;
                    player.shakeTimer = 0.08f;

                    // Impact sparks
                    for (int i = 0; i < 8; ++i) {
                        particles.push_back({
                            { e.rect.x + e.rect.width * 0.5f, e.rect.y + e.rect.height * 0.5f },
                            { (float)GetRandomValue(-220, 220), (float)GetRandomValue(-220, 120) },
                            0.25f, 0.25f, 4.0f, YELLOW
                        });
                    }

                    // Apply attack-specific knockback & player state transitions
                    if (player.attack == AttackType::UppercutLaunch) {
                        e.vel.y = -620.0f;
                        e.vel.x = player.facing * 90.0f;
                        e.isGrounded = false;
                    } else if (player.attack == AttackType::PogoThrust && !player.attackConnected) {
                        player.attackConnected = true;
                        e.vel.y = 120.0f;
                        // Signature mechanic: Pogo bounces Falling -> Jumping & restores double jump!
                        player.vel.y = POGO_VELOCITY;
                        player.airJumpsLeft = 1;
                        player.attack = AttackType::None;
                        player.TransitionTo(VerticalState::Jumping, "Pogo Bounce!", particles, waves);
                    } else if (player.attack == AttackType::RisingSpin) {
                        e.vel.y = -320.0f;
                        e.vel.x = (e.rect.x > player.rect.x ? 1.0f : -1.0f) * 180.0f;
                        e.isGrounded = false;
                    } else {
                        e.vel.x = player.facing * 260.0f;
                        e.vel.y = -180.0f;
                    }

                    if (e.hp <= 0) {
                        e.alive = false;
                        player.score += 500;
                    }
                }
            }
        }

        // --------------------------------------------------------------------
        // 6. UPDATE SHOCKWAVES (From Meteor Slam's Falling -> Grounded edge)
        // --------------------------------------------------------------------
        for (auto& w : waves) {
            if (!w.active) continue;
            w.life -= dt;
            float t = 1.0f - (w.life / w.maxLife);
            w.radius = 16.0f + t * w.maxRadius;
            if (w.life <= 0.0f) {
                w.active = false;
                continue;
            }
            for (auto& e : enemies) {
                if (!e.alive || e.hitFlash > 0.0f) continue;
                float ecx = e.rect.x + e.rect.width * 0.5f;
                float eby = e.rect.y + e.rect.height;
                float dist = std::fabs(ecx - w.origin.x);
                if (dist <= w.radius && std::fabs(eby - w.origin.y) < 40.0f) {
                    e.hp -= 2;
                    e.hitFlash = 0.25f;
                    e.vel.y = -520.0f;
                    e.vel.x = (ecx >= w.origin.x ? 1.0f : -1.0f) * 280.0f;
                    e.isGrounded = false;
                    player.combo++;
                    player.comboTimer = 2.6f;
                    player.score += 150 * player.combo;
                    if (e.hp <= 0) e.alive = false;
                }
            }
        }

        // --------------------------------------------------------------------
        // 7. UPDATE ENEMIES & PARTICLES
        // --------------------------------------------------------------------
        int aliveCount = 0;
        for (auto& e : enemies) {
            if (!e.alive) continue;
            aliveCount++;
            if (e.hitFlash > 0) e.hitFlash -= dt;

            if (e.isGrounded && e.hitFlash <= 0) {
                e.vel.x = e.patrolDir * 85.0f;
                if (e.rect.x < e.minX) e.patrolDir = 1.0f;
                if (e.rect.x + e.rect.width > e.maxX) e.patrolDir = -1.0f;
            } else {
                e.vel.x *= (1.0f - 2.0f * dt);
            }

            e.vel.y = std::min(e.vel.y + 1800.0f * dt, MAX_FALL_SPEED);
            float ePrevBottom = e.rect.y + e.rect.height;
            e.rect.x = std::clamp(e.rect.x + e.vel.x * dt, 0.0f, screenW - e.rect.width);
            e.rect.y += e.vel.y * dt;
            e.isGrounded = false;

            for (const auto& plat : platforms) {
                bool ox = (e.rect.x + e.rect.width > plat.rect.x) && (e.rect.x < plat.rect.x + plat.rect.width);
                if (ox && e.vel.y >= 0 && ePrevBottom <= plat.rect.y + 8.0f && e.rect.y + e.rect.height >= plat.rect.y) {
                    e.rect.y = plat.rect.y - e.rect.height;
                    e.vel.y = 0.0f;
                    e.isGrounded = true;
                    break;
                }
            }
        }

        if (aliveCount == 0) {
            SpawnEnemies(enemies);
        }

        for (auto& p : particles) {
            p.life -= dt;
            p.pos.x += p.vel.x * dt;
            p.pos.y += p.vel.y * dt;
            p.vel.y += 420.0f * dt;
        }
        particles.erase(std::remove_if(particles.begin(), particles.end(),
            [](const Particle& p) { return p.life <= 0.0f; }), particles.end());
        waves.erase(std::remove_if(waves.begin(), waves.end(),
            [](const Shockwave& w) { return !w.active; }), waves.end());

        // --------------------------------------------------------------------
        // 8. RENDER
        // --------------------------------------------------------------------
        BeginDrawing();
        ClearBackground(Color{ 15, 23, 42, 255 }); // Slate 900

        // Screen shake offset
        int ox = 0, oy = 0;
        if (player.shakeTimer > 0) {
            ox = GetRandomValue(-5, 5);
            oy = GetRandomValue(-5, 5);
        }

        // Subtle background grid
        for (int gx = 0; gx < screenW; gx += 40) DrawLine(gx, 0, gx, screenH, Color{ 30, 41, 59, 120 });
        for (int gy = 0; gy < screenH; gy += 40) DrawLine(0, gy, screenW, gy, Color{ 30, 41, 59, 120 });

        // Platforms
        for (const auto& plat : platforms) {
            Rectangle r = { plat.rect.x + ox, plat.rect.y + oy, plat.rect.width, plat.rect.height };
            DrawRectangleRec(r, plat.oneWay ? Color{ 51, 65, 85, 255 } : Color{ 30, 41, 59, 255 });
            DrawRectangle((int)r.x, (int)r.y, (int)r.width, 4, Color{ 100, 116, 139, 255 });
        }

        // Shockwaves
        for (const auto& w : waves) {
            float alpha = w.life / w.maxLife;
            DrawCircleLines((int)w.origin.x + ox, (int)w.origin.y + oy, w.radius, Fade(Color{ 251, 146, 60, 255 }, alpha));
            DrawRectangle((int)(w.origin.x - w.radius) + ox, (int)w.origin.y - 8 + oy, (int)(w.radius * 2), 8, Fade(ORANGE, alpha * 0.7f));
        }

        // Enemies
        for (const auto& e : enemies) {
            if (!e.alive) continue;
            Rectangle r = { e.rect.x + ox, e.rect.y + oy, e.rect.width, e.rect.height };
            Color col = (e.hitFlash > 0) ? WHITE : Color{ 239, 68, 68, 255 };
            DrawRectangleRec(r, col);
            DrawRectangleLinesEx(r, 2.0f, Color{ 127, 29, 29, 255 });
            // HP bar
            float pct = (float)e.hp / (float)e.maxHp;
            DrawRectangle((int)r.x, (int)r.y - 10, (int)r.width, 5, Color{ 30, 41, 59, 255 });
            DrawRectangle((int)r.x, (int)r.y - 10, (int)(r.width * pct), 5, Color{ 248, 113, 113, 255 });
        }

        // Player
        Color pCol = StateToColor(player.state);
        Rectangle pr = { player.rect.x + ox, player.rect.y + oy, player.rect.width, player.rect.height };
        DrawRectangleRec(pr, pCol);
        DrawRectangleLinesEx(pr, 2.0f, WHITE);
        // Facing visor
        float eyeX = (player.facing > 0) ? pr.x + pr.width - 12 : pr.x + 4;
        DrawRectangle((int)eyeX, (int)pr.y + 10, 8, 6, Color{ 15, 23, 42, 255 });

        // Attack Hitbox Visualization
        if (player.attack != AttackType::None) {
            Rectangle hb = { player.attackHitbox.x + ox, player.attackHitbox.y + oy, player.attackHitbox.width, player.attackHitbox.height };
            Color hbCol = (player.attack == AttackType::PogoThrust) ? SKYBLUE :
                          (player.attack == AttackType::MeteorSlam) ? ORANGE :
                          (player.attack == AttackType::UppercutLaunch) ? GREEN : YELLOW;
            DrawRectangleRec(hb, Fade(hbCol, 0.35f));
            DrawRectangleLinesEx(hb, 2.0f, hbCol);
        }

        // Particles
        for (const auto& p : particles) {
            float alpha = std::max(0.0f, p.life / p.maxLife);
            DrawCircle((int)p.pos.x + ox, (int)p.pos.y + oy, p.size * alpha, Fade(p.color, alpha));
        }

        // --------------------------------------------------------------------
        // HUD: Live Vertical State Pills & Transition Log
        // --------------------------------------------------------------------
        DrawRectangle(16, 16, 370, 178, Fade(Color{ 2, 6, 23, 255 }, 0.82f));
        DrawRectangleLinesEx({ 16, 16, 370, 178 }, 1.5f, Color{ 51, 65, 85, 255 });

        auto drawPill = [&](int x, int y, const char* label, bool active, Color col) {
            DrawRectangle(x, y, 108, 28, active ? col : Color{ 30, 41, 59, 255 });
            DrawText(label, x + 12, y + 7, 13, active ? Color{ 15, 23, 42, 255 } : Color{ 148, 163, 184, 255 });
        };

        drawPill(28,  28, "GROUNDED", player.isGrounded, StateToColor(VerticalState::Grounded));
        drawPill(146, 28, "JUMPING",  player.isJumping,  StateToColor(VerticalState::Jumping));
        drawPill(264, 28, "FALLING",  player.isFalling,  StateToColor(VerticalState::Falling));

        DrawText(TextFormat("vy: %.0f  |  Air Jumps: %d  |  Score: %d  |  Combo: %dx",
            player.vel.y, player.airJumpsLeft, player.score, player.combo),
            28, 66, 13, Color{ 226, 232, 240, 255 });

        DrawText("Recent Transitions:", 28, 90, 12, Color{ 148, 163, 184, 255 });
        int logY = 108;
        for (const auto& ev : player.transitionLog) {
            DrawText(ev.text.c_str(), 28, logY, 12, ev.color);
            logY += 15;
        }

        // Controls hint (top-right)
        DrawRectangle(screenW - 356, 16, 340, 108, Fade(Color{ 2, 6, 23, 255 }, 0.82f));
        DrawRectangleLinesEx({ (float)(screenW - 356), 16, 340, 108 }, 1.5f, Color{ 51, 65, 85, 255 });
        DrawText("A/D: Move   SPACE: Jump / Double Jump   R: Reset", screenW - 344, 26, 12, RAYWHITE);
        DrawText("GROUNDED: J = Dash Slash | W+J = Uppercut Launch", screenW - 344, 48, 12, StateToColor(VerticalState::Grounded));
        DrawText("JUMPING:  J = Rising Spin | S+J = Dive Cancel", screenW - 344, 68, 12, StateToColor(VerticalState::Jumping));
        DrawText("FALLING:  J = Pogo Bounce | S+J = Meteor Slam", screenW - 344, 88, 12, StateToColor(VerticalState::Falling));

        EndDrawing();
    }

    CloseWindow();
    return 0;
}
