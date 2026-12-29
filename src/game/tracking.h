// Turns the tracker's bodies (camera picture coordinates) into smoothed bodies
// in stage coordinates and keeps each player on the same body.
//
// Stage coordinates: x right, y up, one unit = the height of the camera picture
// as it is fitted to the screen. z is MediaPipe's depth in the same units,
// negative toward the camera. The picture is mirrored like a selfie, so the
// player's left hand is on the left of the stage.
#pragma once
#include <vector>
#include "../core/body.h"
#include "../core/math.h"

namespace ns {

constexpr int kMaxPlayers = 2;

struct StageBody {
    vec3 p[kLandmarks];
    float vis[kLandmarks] = {0};
    bool valid = false;
};

struct OneEuro {
    float x = 0, dx = 0;
    bool init = false;
    static float alpha(float cutoff, float dt) {
        float tau = 1.0f / (kTau * cutoff);
        return 1.0f / (1.0f + tau / dt);
    }
    float filter(float v, float dt, float minCut, float beta);
    void reset() { init = false; }
};

class BodyTracker {
public:
    void setStage(float aspect, float imageAspect);
    vec2 toStage(float u, float v) const;
    float aspect() const { return aspect_; }
    void reset();
    // players: how many people to follow (1 or 2). Two players are kept left
    // and right of each other.
    void feed(const std::vector<BodyFrame>& bodies, double time, int players);
    void tick(float dt);
    const StageBody& body(int i) const { return bodies_[i]; }
    bool tracked(int i) const { return tracked_[i]; }
    float lostTime(int i) const { return lost_[i]; }
    float lane(int i) const { return lane_[i]; }
    double lastTime() const { return lastTime_; }

private:
    float aspect_ = 16.0f / 9.0f, imageAspect_ = 4.0f / 3.0f, imgW_ = 4.0f / 3.0f, imgX0_ = 0;
    StageBody bodies_[kMaxPlayers];
    bool tracked_[kMaxPlayers] = {false, false};
    float lost_[kMaxPlayers] = {10, 10};
    float lane_[kMaxPlayers] = {0, 0};
    bool laneSet_[kMaxPlayers] = {false, false};
    OneEuro filters_[kMaxPlayers][kLandmarks][3];
    double lastTime_ = -1;
};

}  // namespace ns
