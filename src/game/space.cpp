#include "space.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "../ui/strings.h"

namespace ns {

namespace {
const ShipStats kStats[kShipKinds] = {
    // agility hull shield missiles laser novaGain
    {7.0f, 100, 100, 4, 1.0f, 0.06f},   // Saqr: balanced
    {9.5f, 80, 70, 3, 0.9f, 0.08f},     // Noor: fast scout
    {5.2f, 140, 140, 6, 1.25f, 0.05f},  // Raad: heavy gunship
};
const vec3 kOrange(1.0f, 0.55f, 0.15f);
const vec3 kPink(1.0f, 0.2f, 0.65f);
const vec3 kCyan(0.35f, 0.8f, 1.0f);
const vec3 kGoldC(1.0f, 0.75f, 0.25f);

int killPoints(EnemyKind k) {
    switch (k) {
        case EnemyKind::Shard: return 100;
        case EnemyKind::Diver: return 150;
        case EnemyKind::Mine: return 120;
        case EnemyKind::Rock: return 50;
        case EnemyKind::Carrier: return 5000;
    }
    return 100;
}
}  // namespace

const ShipStats& shipStats(ShipKind k) { return kStats[std::max(0, std::min(kShipKinds - 1, int(k)))]; }

void Space::start(int players, const ShipKind* kinds, bool demo) {
    nPlayers_ = std::max(1, std::min(kMaxPlayers, players));
    demo_ = demo;
    running_ = true;
    over_ = false;
    enemies_.clear(); bolts_.clear(); missiles_.clear(); particles_.clear();
    rings_.clear(); sweeps_.clear(); popups_.clear(); events_.clear();
    countdown_ = demo ? 0.0f : 3.0f;
    elapsed_ = 0;
    overTimer_ = 0;
    wave_ = 0;
    toSpawn_ = 0;
    spawnTimer_ = 0;
    waveGap_ = demo ? 0.5f : 1.0f;
    waveBanner_ = 0;
    carrierWave_ = false;
    speed_ = 45;
    travel_ = 0;
    shake_ = flash_ = 0;
    lastTick_ = 4;
    rng_ = demo ? 777u : 12345u + uint32_t(players) * 31u;
    for (int i = 0; i < kMaxPlayers; ++i) {
        Ship s;
        s.active = i < nPlayers_;
        s.alive = s.active;
        s.kind = kinds ? kinds[i] : ShipKind(i);
        const ShipStats& st = shipStats(s.kind);
        s.hull = st.hull;
        s.shield = st.shield;
        s.missiles = float(st.missiles);
        s.center = nPlayers_ == 1 ? 0.0f : (i == 0 ? -6.0f : 6.0f);
        s.pos = vec3(s.center, 0.5f, 0);
        ships_[i] = s;
    }
}

int Space::teamScore() const {
    int s = 0;
    for (int i = 0; i < nPlayers_; ++i) s += ships_[i].score;
    return s;
}

const Enemy* Space::enemyById(int id) const {
    for (const auto& e : enemies_)
        if (e.id == id) return &e;
    return nullptr;
}

int Space::nearestShip(vec3 p) const {
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < nPlayers_; ++i) {
        if (!ships_[i].alive) continue;
        float d = length2(ships_[i].pos - p);
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

std::vector<int> Space::lockTargets(int player) const {
    const Ship& s = ships_[player];
    std::vector<std::pair<float, int>> c;
    for (const auto& e : enemies_) {
        if (e.pos.z > -8 || e.pos.z < -230) continue;
        float lateral = std::hypot(e.pos.x - s.pos.x, e.pos.y - s.pos.y);
        c.push_back({lateral * 2.0f - e.pos.z * 0.15f + (e.kind == EnemyKind::Carrier ? -40.0f : 0.0f), e.id});
    }
    std::sort(c.begin(), c.end());
    std::vector<int> out;
    int n = shipStats(s.kind).missiles;
    for (size_t i = 0; i < c.size() && int(out.size()) < n; ++i) out.push_back(c[i].second);
    return out;
}

void Space::popup(vec3 pos, const std::string& text, vec3 col, float scale) {
    Popup p;
    p.pos = pos;
    p.text = text;
    p.color = col;
    p.scale = scale;
    popups_.push_back(p);
}

void Space::explode(vec3 at, float size, vec3 col, int sparks) {
    Particle f;
    f.pos = at;
    f.kind = FxKind::Flash;
    f.col = col * 3.0f + vec3(1.5f);
    f.size = size * 3.2f;
    f.life = f.maxLife = 0.32f;
    particles_.push_back(f);
    for (int i = 0; i < sparks; ++i) {
        Particle p;
        vec3 d = normalize(vec3(frange(-1, 1), frange(-1, 1), frange(-1, 1)));
        p.pos = at + d * size * 0.3f;
        p.vel = d * frange(8, 28) * size + vec3(0, 0, speed_ * 0.4f);
        p.col = lerp(col, vec3(1.0f, 0.9f, 0.6f), frand() * 0.6f) * 3.0f;
        p.kind = FxKind::Spark;
        p.size = frange(0.12f, 0.3f) * size;
        p.life = p.maxLife = frange(0.35f, 0.9f);
        particles_.push_back(p);
    }
    for (int i = 0; i < sparks / 3; ++i) {
        Particle p;
        vec3 d = normalize(vec3(frange(-1, 1), frange(-1, 1), frange(-1, 1)));
        p.pos = at;
        p.vel = d * frange(3, 10) * size + vec3(0, 0, speed_ * 0.6f);
        p.col = vec3(0.35f, 0.3f, 0.32f);
        p.kind = FxKind::Debris;
        p.size = frange(0.25f, 0.6f) * size;
        p.life = p.maxLife = frange(0.8f, 1.6f);
        particles_.push_back(p);
        Particle s;
        s.pos = at + d * size * 0.5f;
        s.vel = d * frange(1, 4) * size + vec3(0, 0, speed_ * 0.7f);
        s.col = col * 0.6f + vec3(0.25f);
        s.kind = FxKind::Smoke;
        s.size = frange(1.2f, 2.4f) * size;
        s.life = s.maxLife = frange(0.6f, 1.1f);
        particles_.push_back(s);
    }
    Ring r;
    r.pos = at;
    r.col = col * 2.0f;
    r.speed = 14.0f * size;
    r.life = r.maxLife = 0.45f;
    rings_.push_back(r);
}

void Space::spawnEnemy(EnemyKind k, vec3 pos) {
    Enemy e;
    e.kind = k;
    e.id = nextId_++;
    e.pos = pos;
    e.phase = frange(0, kTau);
    e.rot = quat::axisAngle(normalize(vec3(frange(-1, 1), frange(-1, 1), frange(-1, 1))), frange(0, kTau));
    e.spin = vec3(frange(-1, 1), frange(-1, 1), frange(-1, 1)) * 1.5f;
    e.target = nPlayers_ > 1 ? int(frand() * 2) % 2 : 0;
    int sector = wave_ / 5;
    switch (k) {
        case EnemyKind::Shard:
            e.hp = 1 + (wave_ >= 8 ? 1 : 0);
            e.radius = 3.2f;
            e.fireT = frange(1.2f, 3.0f);
            e.holdZ = frange(-115.0f, -70.0f);
            e.vel = vec3(0, 0, frange(18, 26));
            break;
        case EnemyKind::Diver:
            e.hp = 1;
            e.radius = 2.6f;
            e.vel = vec3(0, 0, frange(38, 48));
            break;
        case EnemyKind::Mine:
            e.hp = 2;
            e.radius = 2.6f;
            e.vel = vec3(frange(-1, 1), frange(-1, 1), 4);
            break;
        case EnemyKind::Rock:
            e.size = frange(0.8f, 2.2f);
            e.hp = std::ceil(e.size * 2.0f);
            e.radius = 2.2f * e.size;
            e.vel = vec3(frange(-1.5f, 1.5f), frange(-1, 1), frange(0, 6));
            e.spin = e.spin * 0.5f;
            break;
        case EnemyKind::Carrier:
            e.hp = 70 + 30 * sector;
            e.radius = 7.0f;  // carrier hits are tested on a stretched ellipsoid
            e.vel = vec3(0, 0, 30);
            e.holdZ = -150;
            e.fireT = 3.5f;
            e.launchT = 3.0f;
            e.rot = quat();
            break;
    }
    e.maxHp = e.hp;
    enemies_.push_back(e);
}

void Space::debugSpawn(EnemyKind k, vec3 pos) { spawnEnemy(k, pos); }

void Space::spawnWave() {
    wave_++;
    carrierWave_ = wave_ % 5 == 0;
    waveBanner_ = 2.2f;
    toSpawn_ = carrierWave_ ? 4 : 7 + wave_ * 2 + (nPlayers_ - 1) * 3;
    spawnTimer_ = 0.6f;
    if (carrierWave_) {
        spawnEnemy(EnemyKind::Carrier, vec3(0, 3.0f, kSpawnZ - 60));
        emit(GameEvent::CarrierWarn);
    }
    emit(GameEvent::WaveStart, 0, wave_);
}

void Space::update(float dt, const PilotInput* inputs) {
    if (!running_) return;
    dt = std::min(dt, 0.05f);
    shake_ = std::max(0.0f, shake_ - dt * 2.5f);
    flash_ = std::max(0.0f, flash_ - dt * 2.0f);
    waveBanner_ = std::max(0.0f, waveBanner_ - dt);
    if (countdown_ > 0) {
        countdown_ -= dt;
        int n = int(std::ceil(std::max(0.0f, countdown_)));
        if (n != lastTick_) {
            lastTick_ = n;
            emit(n > 0 ? GameEvent::CountdownTick : GameEvent::Go);
        }
    } else {
        elapsed_ += dt;
    }
    bool live = countdown_ <= 0;
    // world speed: faster when someone boosts
    bool boost = false;
    for (int i = 0; i < nPlayers_; ++i) boost |= ships_[i].alive && ships_[i].boosting;
    speed_ = approach(speed_, boost ? 75.0f : 45.0f + std::min(15.0f, wave_ * 1.0f), 2.0f, dt);
    travel_ += speed_ * dt;

    for (int i = 0; i < nPlayers_; ++i) updateShip(i, dt, inputs ? inputs[i] : PilotInput());

    if (live) {
        // waves
        if (toSpawn_ <= 0) {
            bool clear = true;
            for (const auto& e : enemies_)
                if (e.kind != EnemyKind::Rock) clear = false;
            if (clear) {
                waveGap_ -= dt;
                if (waveGap_ <= 0) {
                    spawnWave();
                    waveGap_ = 2.5f;
                }
            }
        } else {
            spawnTimer_ -= dt;
            if (spawnTimer_ <= 0) {
                toSpawn_--;
                float r = frand();
                EnemyKind k = EnemyKind::Shard;
                if (wave_ >= 2 && r < 0.25f) k = EnemyKind::Diver;
                else if (wave_ >= 3 && r < 0.38f) k = EnemyKind::Mine;
                if (carrierWave_) k = r < 0.5f ? EnemyKind::Shard : EnemyKind::Diver;
                // a small group in formation
                int group = k == EnemyKind::Shard ? 1 + int(frand() * 3) : 1;
                vec3 c(frange(-kBoxX * 0.8f, kBoxX * 0.8f), frange(-kBoxY * 0.6f, kBoxY * 0.8f), kSpawnZ);
                for (int g = 0; g < group; ++g) spawnEnemy(k, c + vec3((g - (group - 1) * 0.5f) * 4.0f, std::fabs(g - (group - 1) * 0.5f) * -1.5f, -g * 6.0f));
                spawnTimer_ = carrierWave_ ? 3.5f : std::max(0.55f, 1.6f - wave_ * 0.08f);
            }
        }
        // drifting rocks now and then from wave 4
        if (wave_ >= 4 && frand() < dt * 0.35f)
            spawnEnemy(EnemyKind::Rock, vec3(frange(-kBoxX, kBoxX), frange(-kBoxY, kBoxY), kSpawnZ));
    }
    updateEnemies(dt);
    updateShots(dt);

    // effects
    for (auto& p : particles_) {
        p.life -= dt;
        p.pos += p.vel * dt;
        if (p.kind == FxKind::Smoke) p.vel = p.vel * std::exp(-dt * 1.5f) + vec3(0, 0, speed_ * 0.5f) * (1 - std::exp(-dt * 1.5f));
        else if (p.kind == FxKind::Spark || p.kind == FxKind::Ember) p.vel = p.vel * std::exp(-dt * 2.0f);
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(), [](const Particle& p) { return p.life <= 0; }), particles_.end());
    for (auto& r : rings_) {
        r.life -= dt;
        r.radius += r.speed * dt;
        if (!r.flat) r.pos.z += speed_ * 0.5f * dt;
    }
    rings_.erase(std::remove_if(rings_.begin(), rings_.end(), [](const Ring& r) { return r.life <= 0; }), rings_.end());
    for (auto& s : sweeps_) s.t += dt / 0.35f;
    sweeps_.erase(std::remove_if(sweeps_.begin(), sweeps_.end(), [](const SweepFx& s) { return s.t >= 1.3f; }), sweeps_.end());
    for (auto& p : popups_) {
        p.life -= dt;
        p.pos.y += dt * 1.5f;
    }
    popups_.erase(std::remove_if(popups_.begin(), popups_.end(), [](const Popup& p) { return p.life <= 0; }), popups_.end());

    // game over when nobody has a ship left
    if (!demo_ && live && !over_) {
        bool anyone = false;
        for (int i = 0; i < nPlayers_; ++i) anyone |= ships_[i].alive || ships_[i].lives > 0;
        if (!anyone) {
            overTimer_ += dt;
            if (overTimer_ > 2.0f) {
                over_ = true;
                emit(GameEvent::GameOver);
            }
        }
    }
}

void Space::updateShip(int i, float dt, const PilotInput& in) {
    Ship& s = ships_[i];
    if (!s.active) return;
    const ShipStats& st = shipStats(s.kind);
    s.in = in;
    s.hurt = std::max(0.0f, s.hurt - dt * 2.5f);
    s.shieldHit = std::max(0.0f, s.shieldHit - dt * 3.0f);
    for (float& f : s.weaponFlash) f = std::max(0.0f, f - dt * 2.0f);
    s.comboTimer -= dt;
    if (s.comboTimer <= 0) s.combo = 0;
    if (!s.alive) {
        if (s.lives > 0 || demo_) {
            s.respawn -= dt;
            if (s.respawn <= 0) {
                s.alive = true;
                s.hull = st.hull;
                s.shield = st.shield;
                s.invuln = 2.5f;
                s.pos = vec3(s.center, -kBoxY - 4, 0);
                s.vel = vec3(0, 12, 0);
                emit(GameEvent::Respawn, i);
            }
        }
        return;
    }
    bool live = countdown_ <= 0;
    s.invuln = std::max(0.0f, s.invuln - dt);
    s.laserCool = std::max(0.0f, s.laserCool - dt);
    s.holdCool = std::max(0.0f, s.holdCool - dt);
    s.sweepCool = std::max(0.0f, s.sweepCool - dt);
    s.missiles = std::min(float(st.missiles), s.missiles + dt / 2.5f);

    // ---- flying
    // in co-op each ship keeps to its own half of the sky so they never sit on top of each other
    float half = nPlayers_ > 1 ? kBoxX * 0.55f : kBoxX;
    float lo = -kBoxX, hi = kBoxX;
    if (nPlayers_ > 1) {
        if (s.center < 0) hi = 1.0f; else lo = -1.0f;
    }
    float tx = clampf(s.center + in.steerX * half, lo, hi);
    float ty = clampf(in.steerY * kBoxY, -kBoxY, kBoxY);
    float k = st.agility * (in.boost ? 1.2f : 1.0f);
    vec3 target(tx, ty, 0);
    vec3 acc = (target - s.pos) * (k * k * 0.35f) - s.vel * (k * 0.9f);
    acc.x += in.bank * 55.0f;
    if (s.rollTime > 0) acc.x += s.barrelDir * 120.0f * (s.rollTime / 0.55f);
    s.vel += acc * dt;
    s.vel.z = 0;
    s.pos += s.vel * dt;
    if (s.pos.x < -kBoxX - 1) { s.pos.x = -kBoxX - 1; s.vel.x = std::max(0.0f, s.vel.x); }
    if (s.pos.x > kBoxX + 1) { s.pos.x = kBoxX + 1; s.vel.x = std::min(0.0f, s.vel.x); }
    if (s.pos.y < -kBoxY - 1) { s.pos.y = -kBoxY - 1; s.vel.y = std::max(0.0f, s.vel.y); }
    if (s.pos.y > kBoxY + 1) { s.pos.y = kBoxY + 1; s.vel.y = std::min(0.0f, s.vel.y); }
    s.roll = approach(s.roll, clampf(-s.vel.x * 0.045f - in.bank * 0.5f, -1.2f, 1.2f), 8.0f, dt);
    s.pitch = approach(s.pitch, clampf(s.vel.y * 0.03f, -0.4f, 0.4f), 8.0f, dt);
    s.boosting = in.boost;
    s.boostGlow = approach(s.boostGlow, in.boost ? 1.0f : 0.0f, 6.0f, dt);

    // barrel roll
    if (in.roll != 0 && s.rollTime <= 0) {
        s.rollTime = 0.55f;
        s.barrelDir = float(in.roll);
        s.invuln = std::max(s.invuln, 0.6f);
        emit(GameEvent::Roll, i);
    }
    if (s.rollTime > 0) {
        s.rollTime -= dt;
        s.barrel = -s.barrelDir * kTau * (1.0f - std::max(0.0f, s.rollTime) / 0.55f);
        if (s.rollTime <= 0) s.barrel = 0;
    }

    // ---- shield
    bool wantShield = in.shield && s.shield > 2;
    if (wantShield && !s.shieldOn) { emit(GameEvent::ShieldOn, i); s.weaponFlash[3] = 1; }
    s.shieldOn = wantShield;
    if (s.shieldOn) s.shield = std::max(0.0f, s.shield - 22.0f * dt);
    else s.shield = std::min(st.shield, s.shield + 10.0f * dt);
    if (!live) return;

    // ---- lasers
    auto fireLasers = [&]() {
        s.laserSide ^= 1;
        for (int side = 0; side < 2; ++side) {
            float sx = side == 0 ? -1.0f : 1.0f;
            vec3 from = s.pos + quat::axisAngle(vec3(0, 0, 1), s.roll + s.barrel).rotate(vec3(sx * 2.1f, -0.1f, -1.0f));
            // gentle aim help toward the nearest enemy ahead
            vec3 dir(0, 0, -1);
            float best = 0.25f;
            for (const auto& e : enemies_) {
                if (e.pos.z > -10 || e.pos.z < -165) continue;
                vec3 d = normalize(e.pos - s.pos);
                float off = std::hypot(d.x, d.y);
                if (off < best) { best = off; dir = d; }
            }
            Bolt b;
            b.pos = from;
            b.vel = normalize(dir) * 260.0f;
            b.owner = i;
            b.life = 0.75f;
            b.damage = st.laserDamage;
            bolts_.push_back(b);
        }
        s.shots++;
        s.weaponFlash[0] = 1;
        emit(GameEvent::Laser, i);
    };
    for (int n = 0; n < in.lasers && s.laserCool <= 0; ++n) {
        fireLasers();
        s.laserCool = 0.09f;
        s.holdCool = 0.3f;
    }
    if (in.laserHold && s.holdCool <= 0) {
        fireLasers();
        s.holdCool = 0.26f;
    }

    // ---- missiles
    if (in.missiles && s.missiles >= 1) {
        std::vector<int> t = lockTargets(i);
        int n = std::min(int(s.missiles), std::max(1, int(t.size())));
        for (int m = 0; m < n; ++m) {
            Missile mi;
            float side = (m % 2 == 0 ? -1.0f : 1.0f) * (1.0f + m / 2);
            mi.pos = s.pos + vec3(side * 1.2f, -0.5f, -0.5f);
            mi.vel = vec3(side * 10.0f, 6.0f + m * 2.0f, -30.0f);
            mi.target = m < int(t.size()) ? t[size_t(m)] : -1;
            mi.owner = i;
            missiles_.push_back(mi);
            s.missiles -= 1;
        }
        s.weaponFlash[2] = 1;
        emit(GameEvent::MissileLaunch, i, n);
    }

    // ---- ion sweep
    if (in.sweep != 0 && s.sweepCool <= 0) {
        SweepFx f;
        f.origin = s.pos;
        f.dir = in.sweep;
        f.owner = i;
        sweeps_.push_back(f);
        s.sweepCool = 1.6f;
        s.weaponFlash[1] = 1;
        emit(GameEvent::Sweep, i);
        // everything in a wide slab ahead at the ship's height
        for (size_t e = 0; e < enemies_.size(); ++e) {
            Enemy& en = enemies_[e];
            if (en.pos.z > 2 || en.pos.z < -130) continue;
            if (std::fabs(en.pos.y - s.pos.y) > 4.5f + en.radius * 0.5f) continue;
            hurtEnemy(e, en.kind == EnemyKind::Carrier ? 8.0f : 4.0f, i, en.pos);
        }
    }

    // ---- nova
    if (in.nova && s.nova >= 1.0f) {
        s.nova = 0;
        s.weaponFlash[4] = 1;
        Ring r;
        r.pos = s.pos + vec3(0, 0, -6);
        r.flat = true;
        r.col = vec3(0.6f, 1.2f, 2.4f);
        r.speed = 70;
        r.life = r.maxLife = 1.1f;
        rings_.push_back(r);
        flash_ = 0.8f;
        shake_ = 0.8f;
        emit(GameEvent::Nova, i);
        popup(s.pos + vec3(0, 3, -12), tr(S::PopNova), vec3(0.5f, 0.85f, 1.0f), 1.6f);
        for (auto& b : bolts_)
            if (b.enemy) b.life = 0;
        for (size_t e = enemies_.size(); e-- > 0;) {
            Enemy& en = enemies_[e];
            if (en.pos.z < -220 || en.pos.z > 5) continue;
            hurtEnemy(e, en.kind == EnemyKind::Carrier ? 25.0f : 99.0f, i, en.pos);
        }
    }
}

void Space::hurtEnemy(size_t idx, float dmg, int by, vec3 at) {
    Enemy& e = enemies_[idx];
    e.hp -= dmg;
    e.flash = 1;
    if (e.hp <= 0) {
        killEnemy(idx, by);
    } else {
        Particle p;
        p.pos = at;
        p.kind = FxKind::Flash;
        p.col = vec3(2.0f, 1.2f, 0.6f);
        p.size = 1.2f;
        p.life = p.maxLife = 0.12f;
        particles_.push_back(p);
    }
}

void Space::killEnemy(size_t idx, int by) {
    Enemy e = enemies_[idx];
    enemies_.erase(enemies_.begin() + long(idx));
    bool big = e.kind == EnemyKind::Carrier;
    vec3 col = e.kind == EnemyKind::Rock ? vec3(0.9f, 0.6f, 0.4f) : (e.kind == EnemyKind::Mine ? kOrange : kPink);
    explode(e.pos, big ? 4.0f : (e.kind == EnemyKind::Rock ? e.size : 1.3f), col, big ? 80 : 26);
    if (big) {
        for (int k = 0; k < 6; ++k) explode(e.pos + vec3(frange(-9, 9), frange(-3, 3), frange(-8, 8)), 2.0f, kOrange, 20);
        shake_ = 1.0f;
        flash_ = 0.6f;
        emit(GameEvent::CarrierDown, by);
        popup(e.pos + vec3(0, 6, 0), tr(S::PopCarrierDown), kGoldC, 1.5f);
    } else {
        emit(GameEvent::Explosion, by, int(e.kind));
        shake_ = std::max(shake_, 0.15f);
    }
    if (by < 0 || by >= nPlayers_) return;
    Ship& s = ships_[by];
    s.kills++;
    s.combo++;
    s.comboTimer = 2.5f;
    s.bestCombo = std::max(s.bestCombo, s.combo);
    float mult = 1.0f + std::min(3.0f, (s.combo - 1) * 0.2f);
    if (s.boosting) mult *= 1.5f;
    int pts = int(std::round(killPoints(e.kind) * mult / 10.0f)) * 10;
    s.score += pts;
    s.nova = std::min(1.0f, s.nova + (big ? 0.35f : shipStats(s.kind).novaGain));
    char b[32];
    std::snprintf(b, sizeof(b), "+%d", pts);
    popup(e.pos + vec3(0, 1.5f, 0), b, by == 0 ? kGoldC : kCyan, big ? 1.5f : 1.0f);
    if (s.combo > 0 && s.combo % 5 == 0) {
        char c[64];
        std::snprintf(c, sizeof(c), tr(S::PopComboFmt), s.combo);
        popup(s.pos + vec3(0, 3.5f, -10), c, kGoldC, 1.2f);
        emit(GameEvent::Combo, by, s.combo);
    }
}

void Space::damageShip(int i, float dmg, vec3 at) {
    Ship& s = ships_[i];
    if (!s.alive || s.invuln > 0) return;
    if (s.shieldOn) {
        s.shield = std::max(0.0f, s.shield - dmg * 0.6f);
        s.shieldHit = 1;
        emit(GameEvent::ShieldHit, i);
        Particle p;
        p.pos = at;
        p.kind = FxKind::Flash;
        p.col = kCyan * 2.0f;
        p.size = 1.5f;
        p.life = p.maxLife = 0.2f;
        particles_.push_back(p);
        return;
    }
    s.hull -= dmg;
    s.hurt = 1;
    s.combo = 0;
    shake_ = std::max(shake_, 0.5f);
    emit(GameEvent::Hit, i, int(dmg));
    if (s.hull <= 0) {
        s.alive = false;
        s.deaths++;
        if (!demo_) s.lives--;
        s.respawn = 2.5f;
        s.shieldOn = false;
        explode(s.pos, 2.5f, kOrange, 60);
        shake_ = 1.0f;
        emit(GameEvent::ShipDown, i);
    }
}

void Space::updateEnemies(float dt) {
    for (size_t idx = 0; idx < enemies_.size(); ++idx) {
        Enemy& e = enemies_[idx];
        e.t += dt;
        e.flash = std::max(0.0f, e.flash - dt * 6.0f);
        vec3 spin = e.spin * dt;
        if (length2(spin) > 1e-8f) e.rot = (quat::axisAngle(spin, length(spin)) * e.rot).normalized();
        int tgt = e.target < nPlayers_ && ships_[e.target].alive ? e.target : nearestShip(e.pos);
        vec3 tp = tgt >= 0 ? ships_[tgt].pos : vec3(0, 0, 0);
        switch (e.kind) {
            case EnemyKind::Shard: {
                // weave toward the player's height and side, then fly past
                float far = saturate((e.pos.z + 40.0f) / -160.0f);
                vec3 want(tp.x + std::sin(e.t * 1.3f + e.phase) * 6.0f * far, tp.y + std::cos(e.t * 0.9f + e.phase) * 3.0f * far, 0);
                e.vel.x = approach(e.vel.x, (want.x - e.pos.x) * 0.6f, 1.5f, dt);
                e.vel.y = approach(e.vel.y, (want.y - e.pos.y) * 0.6f, 1.5f, dt);
                e.rot = quatLookRotation(normalize(vec3(-e.vel.x * 0.02f, -e.vel.y * 0.02f, 1)), vec3(0, 1, 0)) *
                        quat::axisAngle(vec3(0, 0, 1), std::sin(e.t * 2 + e.phase) * 0.4f);
                // hover in front of the players for a while, then fly past
                if (e.pos.z > e.holdZ && e.hold < 5.0f) {
                    e.hold += dt;
                    e.vel.z = approach(e.vel.z, -speed_ + 3.0f, 2.5f, dt);
                } else if (e.hold >= 5.0f) {
                    e.vel.z = approach(e.vel.z, 20.0f, 1.0f, dt);
                }
                e.fireT -= dt;
                if (e.fireT <= 0 && e.pos.z > -200 && e.pos.z < -35 && tgt >= 0 && countdown_ <= 0) {
                    e.fireT = std::max(1.4f, 3.2f - wave_ * 0.12f) + frand();
                    Bolt b;
                    b.enemy = true;
                    b.pos = e.pos + vec3(0, 0, 1.5f);
                    vec3 lead = ships_[tgt].pos + ships_[tgt].vel * 0.4f;
                    b.vel = normalize(lead - b.pos) * (60.0f + wave_ * 2.0f);
                    b.vel.z += speed_ * 0.25f;
                    b.life = 4;
                    b.damage = 12;
                    bolts_.push_back(b);
                }
                break;
            }
            case EnemyKind::Diver: {
                if (e.pos.z > -120 && e.pos.z < -15) {
                    e.vel.x = approach(e.vel.x, (tp.x - e.pos.x) * 1.4f, 3.0f, dt);
                    e.vel.y = approach(e.vel.y, (tp.y - e.pos.y) * 1.4f, 3.0f, dt);
                }
                e.rot = quatLookRotation(normalize(vec3(-e.vel.x * 0.03f, -e.vel.y * 0.03f, 1)), vec3(0, 1, 0)) *
                        quat::axisAngle(vec3(0, 0, 1), e.t * 5.0f);
                break;
            }
            case EnemyKind::Mine:
                // pulled gently toward the nearest ship once close
                if (e.pos.z > -60 && tgt >= 0) {
                    e.vel.x = approach(e.vel.x, (tp.x - e.pos.x) * 0.25f, 1.0f, dt);
                    e.vel.y = approach(e.vel.y, (tp.y - e.pos.y) * 0.25f, 1.0f, dt);
                }
                break;
            case EnemyKind::Rock:
                break;
            case EnemyKind::Carrier: {
                // comes in, then holds its distance and sways
                if (e.pos.z >= e.holdZ) e.vel.z = approach(e.vel.z, -speed_, 2.0f, dt);
                e.vel.x = std::sin(e.t * 0.35f) * 5.0f;
                e.vel.y = std::cos(e.t * 0.27f) * 1.5f;
                e.rot = quat::axisAngle(vec3(0, 0, 1), std::sin(e.t * 0.35f) * 0.12f);
                if (e.pos.z > e.holdZ - 20 && countdown_ <= 0) {
                    e.launchT -= dt;
                    if (e.launchT <= 0) {
                        e.launchT = 4.0f;
                        for (int k = 0; k < 2 + wave_ / 10; ++k)
                            spawnEnemy(EnemyKind::Shard, e.pos + vec3((k % 2 ? 6.0f : -6.0f), -1.0f, 4.0f + k * 3.0f));
                    }
                    e.fireT -= dt;
                    if (e.fireT <= 0 && tgt >= 0) {
                        e.fireT = 3.0f;
                        for (int k = -2; k <= 2; ++k) {
                            Bolt b;
                            b.enemy = true;
                            b.pos = enemies_[idx].pos + vec3(k * 2.5f, -1.5f, 9.0f);
                            vec3 aim = ships_[tgt].pos + vec3(k * 3.0f, 0, 0);
                            b.vel = normalize(aim - b.pos) * 55.0f;
                            b.life = 5;
                            b.damage = 14;
                            bolts_.push_back(b);
                        }
                    }
                }
                break;
            }
        }
        Enemy& en = enemies_[idx];  // spawnEnemy may have moved the array
        en.pos += (en.vel + vec3(0, 0, speed_)) * dt;
    }
    // collisions with the ships, and leaving the screen
    for (size_t idx = enemies_.size(); idx-- > 0;) {
        Enemy& e = enemies_[idx];
        if (e.pos.z > 25) {
            enemies_.erase(enemies_.begin() + long(idx));
            continue;
        }
        for (int i = 0; i < nPlayers_; ++i) {
            Ship& s = ships_[i];
            if (!s.alive) continue;
            float reach = e.radius * 0.7f + (s.shieldOn ? 3.0f : 1.3f);
            if (e.kind == EnemyKind::Mine) reach = std::max(reach, 3.6f);
            if (e.kind == EnemyKind::Carrier) continue;
            if (length2(e.pos - s.pos) < reach * reach) {
                float dmg = e.kind == EnemyKind::Mine ? 35.0f : (e.kind == EnemyKind::Rock ? 20.0f * e.size : 28.0f);
                vec3 at = e.pos;
                bool shielded = s.shieldOn;
                damageShip(i, dmg, at);
                if (shielded) s.shield = std::max(0.0f, s.shield - 10.0f);
                killEnemy(idx, shielded ? i : -1);
                break;
            }
        }
    }
}

void Space::updateShots(float dt) {
    for (auto& b : bolts_) {
        b.life -= dt;
        b.pos += b.vel * dt;
        if (b.life <= 0) continue;
        if (b.enemy) {
            for (int i = 0; i < nPlayers_; ++i) {
                const Ship& s = ships_[i];
                if (!s.alive) continue;
                float r = s.shieldOn ? 3.0f : 1.4f;
                if (length2(b.pos - s.pos) < r * r) {
                    damageShip(i, b.damage, b.pos);
                    b.life = 0;
                    break;
                }
            }
        } else {
            for (size_t e = 0; e < enemies_.size(); ++e) {
                Enemy& en = enemies_[e];
                vec3 d = b.pos - en.pos;
                float r = en.radius;
                if (en.kind == EnemyKind::Carrier) d = vec3(d.x / 2.2f, d.y / 0.8f, d.z / 1.6f);
                // test the segment the bolt moved, so fast bolts do not skip
                vec3 prev = d - b.vel * dt * (en.kind == EnemyKind::Carrier ? 0.6f : 1.0f);
                float t = 0;
                vec3 seg = d - prev;
                float l2 = length2(seg);
                if (l2 > 1e-6f) t = clampf(-dot(prev, seg) / l2, 0, 1);
                vec3 closest = prev + seg * t;
                if (length2(closest) < r * r) {
                    ships_[b.owner].hits++;
                    hurtEnemy(e, b.damage, b.owner, b.pos);
                    b.life = 0;
                    break;
                }
            }
        }
    }
    bolts_.erase(std::remove_if(bolts_.begin(), bolts_.end(), [](const Bolt& b) { return b.life <= 0 || b.pos.z > 30; }), bolts_.end());

    for (auto& m : missiles_) {
        m.life -= dt;
        m.age += dt;
        const Enemy* t = enemyById(m.target);
        vec3 want = t ? t->pos : m.pos + vec3(0, 0, -100);
        vec3 dir = normalize(want - m.pos);
        float spd = 40.0f + m.age * 120.0f;
        float turn = m.age < 0.15f ? 0.0f : 6.0f;
        m.vel = normalize(m.vel + (dir * spd - m.vel) * std::min(1.0f, turn * dt)) * std::min(spd, 160.0f);
        m.pos += m.vel * dt;
        if (m.trailN == kTrail) {
            for (int k = 1; k < kTrail; ++k) m.trail[k - 1] = m.trail[k];
            m.trailN = kTrail - 1;
        }
        m.trail[m.trailN++] = m.pos;
        // the trail stays where it was left, which drifts back with the world
        for (int k = 0; k < m.trailN; ++k) m.trail[k].z += speed_ * dt * 0.6f;
        if (t && length2(t->pos - m.pos) < (t->radius + 1.0f) * (t->radius + 1.0f)) {
            for (size_t e = 0; e < enemies_.size(); ++e)
                if (enemies_[e].id == m.target) {
                    hurtEnemy(e, 6.0f, m.owner, m.pos);
                    break;
                }
            m.life = 0;
        }
        if (m.pos.z < -320) m.life = 0;
    }
    missiles_.erase(std::remove_if(missiles_.begin(), missiles_.end(), [](const Missile& m) { return m.life <= 0; }), missiles_.end());
}

}  // namespace ns
