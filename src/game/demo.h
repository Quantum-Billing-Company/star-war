// Pretend players: bodies made from a few intentions (lean, crouch, punch...)
// for the title screen, the move guide, the desktop build, screenshots and
// tests. The bodies go through the same tracker and move reader as real ones.
#pragma once
#include "../core/body.h"
#include "../core/math.h"

namespace ns {

class Space;

struct PoseIntent {
    float lean = 0;        // -1..1, body shift to the side
    float crouch = 0;      // 0..1
    float rise = 0;        // 0..1, standing on the toes
    bool armsOut = false;
    float tilt = 0;        // -1..1, arms out: positive puts the right hand lower
    bool run = false;
    float hop = 0;         // extra sideways shift, in shoulder widths
    float punch[2] = {0, 0};  // 0..1 how far each fist is pushed toward the camera
    int sweepHand = -1;    // 0 left, 1 right, -1 none
    float sweepT = 0;      // 0..1 across the body
    bool shield = false;
    float handsUp = 0;     // 0..1
};

// Image coordinates (0..1, y down), mirrored like the camera picture.
BodyFrame makePose(const PoseIntent& in, float centerX, float time, float scale = 1.0f, float imageAspect = 4.0f / 3.0f);

// Plays the game for one player by choosing intentions from what it sees.
class DemoBrain {
public:
    void reset(uint32_t seed);
    PoseIntent think(const Space& s, int player, float dt);
    // For the move guide: one move on a loop (0 fly .. 8 nova).
    static PoseIntent showMove(int move, float t);

private:
    uint32_t rng_ = 1;
    float t_ = 0;
    float punchT_[2] = {-1, -1};
    int nextHand_ = 0;
    float fireWait_ = 0.3f;
    float sweepT_ = -1, sweepCool_ = 3.0f;
    int sweepHand_ = 1;
    float novaT_ = -1;
    float shieldT_ = 0, shieldCool_ = 2;
    float missileT_ = -1, missileCool_ = 4;
    float runT_ = 0, runCool_ = 5;
    float hopT_ = -1, hopDir_ = 1, hopCool_ = 6;
    float lean_ = 0, crouch_ = 0;
    float frand();
};

}  // namespace ns
