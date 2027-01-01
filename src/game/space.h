// The game: one or two ships flown by the players' moves, the Shard swarm,
// weapons, waves, scoring and effects.
//
// World: right-handed, y up. The ships fly toward -z at z = 0 inside a flight
// box; everything else comes toward them from far ahead.
#pragma once
#include <string>
#include <vector>
#include "../core/math.h"
#include "pilot.h"

namespace ns {

enum class ShipKind : int { Saqr = 0, Noor = 1, Raad = 2 };
constexpr int kShipKinds = 3;

struct ShipStats {
    float agility;     // how fast it follows the body
    float hull;
    float shield;      // shield energy
    int missiles;      // per salvo / ammo
    float laserDamage;
    float novaGain;    // nova charge per kill
};
const ShipStats& shipStats(ShipKind k);

enum class EnemyKind : int { Shard = 0, Diver, Mine, Rock, Carrier };

constexpr float kBoxX = 12.0f, kBoxY = 6.5f;
constexpr float kSpawnZ = -280.0f;
constexpr int kLives = 3;

struct Ship {
    bool active = false;   // in this game
    bool alive = false;    // flying now (not waiting to respawn)
    ShipKind kind = ShipKind::Saqr;
    int lives = kLives;
    vec3 pos, vel;
    float roll = 0;        // visual bank angle
    float pitch = 0;
    float barrel = 0;      // barrel roll angle, 0 when not rolling
    float barrelDir = 0;
    float rollTime = 0;
    float invuln = 0;
    float hull = 100, shield = 100;
    bool shieldOn = false;
    float shieldHit = 0;   // flash on the shield
    float nova = 0;        // 0..1 charge
    float missiles = 4;
    float laserCool = 0, holdCool = 0;
    int laserSide = 0;
    float sweepCool = 0;
    bool boosting = false;
    float boostGlow = 0;
    float hurt = 0;
    float respawn = 0;
    float center = 0;      // x of the ship's middle position (two players sit apart)
    int score = 0, kills = 0, shots = 0, hits = 0, combo = 0, bestCombo = 0, deaths = 0;
    float comboTimer = 0;
    float weaponFlash[5] = {0, 0, 0, 0, 0};  // lasers, sweep, missiles, shield, nova (HUD)
    PilotInput in;
};

struct Enemy {
    EnemyKind kind = EnemyKind::Shard;
    int id = 0;
    vec3 pos, vel;
    quat rot;
    vec3 spin;
    float hp = 1, maxHp = 1;
    float radius = 1.5f;
    float fireT = 3;
    float t = 0;
    float phase = 0;
    float flash = 0;
    float size = 1;
    int target = 0;
    bool locked = false;
    float holdZ = -150;    // carrier
    float launchT = 4;
    float hold = 0;        // time spent hovering in front of the players
};

struct Bolt {
    vec3 pos, vel;
    bool enemy = false;
    int owner = 0;
    float life = 1;
    float damage = 1;
};

constexpr int kTrail = 20;
struct Missile {
    vec3 pos, vel;
    int target = -1;  // enemy id
    int owner = 0;
    float life = 4;
    float age = 0;
    vec3 trail[kTrail];
    int trailN = 0;
};

enum class FxKind : int { Spark = 0, Flash, Smoke, Debris, Ember };
struct Particle {
    vec3 pos, vel;
    vec3 col;
    float life = 1, maxLife = 1, size = 1;
    FxKind kind = FxKind::Spark;
};

struct Ring {
    vec3 pos;
    float radius = 0, speed = 10, life = 1, maxLife = 1;
    vec3 col;
    bool flat = false;  // lies across the flight path (nova), else faces the camera
};

struct SweepFx {
    vec3 origin;
    int dir = 1;
    float t = 0;   // 0..1
    int owner = 0;
};

struct Popup {
    vec3 pos;
    std::string text;
    vec3 color;
    float life = 1.2f, maxLife = 1.2f;
    float scale = 1;
};

enum class GameEvent : int {
    Laser, MissileLaunch, Explosion, BigExplosion, Hit, ShieldHit, ShieldOn, Sweep, Nova, Roll, WaveStart, CarrierWarn,
    CarrierDown, ShipDown, Respawn, CountdownTick, Go, Combo, GameOver
};
struct Event {
    GameEvent e;
    int player = 0;
    int value = 0;
};

class Space {
public:
    void start(int players, const ShipKind* kinds, bool demo);
    void stop() { running_ = false; }
    void update(float dt, const PilotInput* inputs);
    std::vector<Event> takeEvents() { std::vector<Event> e; e.swap(events_); return e; }

    bool running() const { return running_; }
    bool over() const { return over_; }
    bool demo() const { return demo_; }
    int players() const { return nPlayers_; }
    const Ship& ship(int i) const { return ships_[i]; }
    const std::vector<Enemy>& enemies() const { return enemies_; }
    const std::vector<Bolt>& bolts() const { return bolts_; }
    const std::vector<Missile>& missiles() const { return missiles_; }
    const std::vector<Particle>& particles() const { return particles_; }
    const std::vector<Ring>& rings() const { return rings_; }
    const std::vector<SweepFx>& sweeps() const { return sweeps_; }
    const std::vector<Popup>& popups() const { return popups_; }
    float countdown() const { return countdown_; }
    float elapsed() const { return elapsed_; }
    int wave() const { return wave_; }
    float waveBanner() const { return waveBanner_; }
    bool carrierWave() const { return carrierWave_; }
    float speed() const { return speed_; }
    float travel() const { return travel_; }
    float shake() const { return shake_; }
    float flash() const { return flash_; }
    int teamScore() const;
    // Enemies the next missile salvo of this player would lock.
    std::vector<int> lockTargets(int player) const;
    const Enemy* enemyById(int id) const;

    // testing and screenshots
    void debugSpawn(EnemyKind k, vec3 pos);
    void debugSetWave(int w) { wave_ = w; }
    void debugCharge(int player) { ships_[player].nova = 1; ships_[player].missiles = 6; }
    void debugNoCountdown() { countdown_ = 0; }

private:
    void spawnWave();
    void spawnEnemy(EnemyKind k, vec3 pos);
    void updateShip(int i, float dt, const PilotInput& in);
    void updateEnemies(float dt);
    void updateShots(float dt);
    void damageShip(int i, float dmg, vec3 at);
    void killEnemy(size_t idx, int by);
    void hurtEnemy(size_t idx, float dmg, int by, vec3 at);
    void explode(vec3 at, float size, vec3 col, int sparks);
    void popup(vec3 pos, const std::string& text, vec3 col, float scale = 1.0f);
    void emit(GameEvent e, int player = 0, int value = 0) { events_.push_back({e, player, value}); }
    float frand() { rng_ = rng_ * 1664525u + 1013904223u; return float(rng_ >> 8) / 16777216.0f; }
    float frange(float a, float b) { return a + (b - a) * frand(); }
    int nearestShip(vec3 p) const;

    bool running_ = false, over_ = false, demo_ = false;
    int nPlayers_ = 1;
    Ship ships_[kMaxPlayers];
    std::vector<Enemy> enemies_;
    std::vector<Bolt> bolts_;
    std::vector<Missile> missiles_;
    std::vector<Particle> particles_;
    std::vector<Ring> rings_;
    std::vector<SweepFx> sweeps_;
    std::vector<Popup> popups_;
    std::vector<Event> events_;
    uint32_t rng_ = 12345;
    int nextId_ = 1;
    float countdown_ = 3, elapsed_ = 0, overTimer_ = 0;
    int wave_ = 0;
    int toSpawn_ = 0;
    float spawnTimer_ = 0, waveGap_ = 0, waveBanner_ = 0;
    bool carrierWave_ = false;
    float speed_ = 45, travel_ = 0;
    float shake_ = 0, flash_ = 0;
    int lastTick_ = 4;
};

}  // namespace ns
