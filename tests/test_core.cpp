// Checks the move reader with pretend bodies, and that the game plays.
#include <cmath>
#include <cstdio>
#include "../src/game/demo.h"
#include "../src/game/pilot.h"
#include "../src/game/space.h"
#include "../src/game/tracking.h"

using namespace ns;

static int failures = 0;
#define CHECK(c, msg) do { if (!(c)) { std::printf("FAIL: %s\n", msg); failures++; } else std::printf("ok: %s\n", msg); } while (0)

struct Rig {
    BodyTracker tr;
    Pilot pilot;
    double t = 0;
    Rig() { tr.setStage(16.0f / 9.0f, 4.0f / 3.0f); }
    PilotInput step(const PoseIntent& in, float dt = 1.0f / 30) {
        t += dt;
        std::vector<BodyFrame> b{makePose(in, 0.5f, float(t))};
        tr.feed(b, t, 1);
        return pilot.update(tr.body(0), tr.tracked(0), dt);
    }
    void calibrate() { for (int i = 0; i < 50; ++i) step(PoseIntent()); }
};

int main() {
    {
        Rig r;
        r.calibrate();
        CHECK(r.pilot.calibrated(), "calibrates while standing");
        PilotInput in = r.step(PoseIntent());
        CHECK(std::fabs(in.steerX) < 0.1f, "standing still flies straight");
        CHECK(in.lasers == 0 && !in.shield && !in.missiles && in.sweep == 0 && !in.nova, "standing still fires nothing");
        PoseIntent lean;
        lean.lean = 0.8f;
        for (int i = 0; i < 20; ++i) in = r.step(lean);
        CHECK(in.steerX > 0.5f, "leaning right steers right");
        lean.lean = -0.8f;
        for (int i = 0; i < 30; ++i) in = r.step(lean);
        CHECK(in.steerX < -0.5f, "leaning left steers left");
        PoseIntent crouch;
        crouch.crouch = 1.0f;
        for (int i = 0; i < 30; ++i) in = r.step(crouch);
        CHECK(in.steerY < -0.6f, "crouching dives");
    }
    auto count = [](int move, int frames, auto pred) {
        Rig r;
        r.calibrate();
        int n = 0;
        for (int i = 0; i < frames; ++i) {
            PilotInput in = r.step(DemoBrain::showMove(move, i / 30.0f));
            if (pred(in)) n++;
        }
        return n;
    };
    int punches = 0;
    { Rig r; r.calibrate(); for (int i = 0; i < 96; ++i) punches += r.step(DemoBrain::showMove(4, i / 30.0f)).lasers; }
    std::printf("punches seen: %d\n", punches);
    CHECK(punches >= 3, "punches fire lasers");
    CHECK(count(6, 96, [](const PilotInput& in) { return in.missiles; }) >= 1, "two-fist push fires missiles");
    CHECK(count(7, 60, [](const PilotInput& in) { return in.shield; }) > 20, "crossed arms raise the shield");
    CHECK(count(5, 150, [](const PilotInput& in) { return in.sweep != 0; }) >= 1, "arm swipe fires the ion sweep");
    CHECK(count(8, 150, [](const PilotInput& in) { return in.nova; }) >= 1, "hands up then down fires the nova");
    CHECK(count(1, 60, [](const PilotInput& in) { return std::fabs(in.bank) > 0.3f; }) > 10, "arms out and tilted bank");
    CHECK(count(2, 90, [](const PilotInput& in) { return in.boost; }) > 20, "running in place boosts");
    CHECK(count(3, 150, [](const PilotInput& in) { return in.roll != 0; }) >= 1, "a hop does a barrel roll");
    CHECK(count(7, 60, [](const PilotInput& in) { return in.lasers > 0 || in.sweep != 0; }) == 0, "the shield does not fire");
    CHECK(count(8, 150, [](const PilotInput& in) { return in.lasers > 0; }) == 0, "the nova move does not fire lasers");

    // whole game with pretend players, 1 and 2 players
    for (int players = 1; players <= 2; ++players) {
        Space s;
        ShipKind kinds[2] = {ShipKind::Saqr, ShipKind::Raad};
        s.start(players, kinds, false);
        BodyTracker tr;
        tr.setStage(16.0f / 9.0f, 4.0f / 3.0f);
        Pilot pilots[2];
        DemoBrain brains[2];
        brains[0].reset(1);
        brains[1].reset(2);
        double t = 0;
        int maxEnemies = 0;
        bool sane = true;
        for (int f = 0; f < 60 * 120; ++f) {
            float dt = 1.0f / 60;
            t += dt;
            std::vector<BodyFrame> bodies;
            for (int i = 0; i < players; ++i)
                bodies.push_back(makePose(brains[i].think(s, i, dt), players == 1 ? 0.5f : (i == 0 ? 0.3f : 0.7f), float(t), players == 1 ? 1.0f : 0.8f));
            if (f % 2 == 0) tr.feed(bodies, t, players);
            PilotInput in[2];
            for (int i = 0; i < players; ++i) in[i] = pilots[i].update(tr.body(i), tr.tracked(i), dt);
            s.update(dt, in);
            s.takeEvents();
            maxEnemies = std::max(maxEnemies, int(s.enemies().size()));
            for (int i = 0; i < players; ++i)
                if (!std::isfinite(s.ship(i).pos.x) || !std::isfinite(s.ship(i).pos.y)) sane = false;
            if (s.over()) break;
        }
        std::printf("%dP: wave %d team score %d kills %d/%d shots %d enemies max %d over %d\n", players, s.wave(), s.teamScore(),
                    s.ship(0).kills, s.ship(1).kills, s.ship(0).shots, maxEnemies, int(s.over()));
        CHECK(sane, "ships stay finite");
        CHECK(s.wave() >= 2, "waves come");
        CHECK(s.ship(0).kills > 5, "player 1 destroys enemies");
        if (players == 2) CHECK(s.ship(1).kills > 5, "player 2 destroys enemies");
    }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
