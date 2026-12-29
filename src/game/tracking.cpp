#include "tracking.h"
#include <algorithm>
#include <cmath>

namespace ns {

float OneEuro::filter(float v, float dt, float minCut, float beta) {
    if (!init) {
        init = true;
        x = v;
        dx = 0;
        return v;
    }
    float d = (v - x) / std::max(dt, 1e-3f);
    dx += (d - dx) * alpha(1.0f, dt);
    float cut = minCut + beta * std::fabs(dx);
    x += (v - x) * alpha(cut, dt);
    return x;
}

void BodyTracker::setStage(float aspect, float imageAspect) {
    aspect_ = std::max(1.0f, aspect);
    imageAspect_ = std::max(0.5f, imageAspect);
    imgW_ = std::min(imageAspect_, aspect_);
    imgX0_ = (aspect_ - imgW_) * 0.5f;
}

vec2 BodyTracker::toStage(float u, float v) const {
    float imgH = imgW_ / imageAspect_;
    float y0 = (1.0f - imgH) * 0.5f;
    return {imgX0_ + u * imgW_, y0 + (1.0f - v) * imgH};
}

void BodyTracker::reset() {
    for (int i = 0; i < kMaxPlayers; ++i) {
        bodies_[i] = StageBody();
        tracked_[i] = false;
        lost_[i] = 10;
        laneSet_[i] = false;
        for (auto& lm : filters_[i])
            for (auto& f : lm) f.reset();
    }
    lastTime_ = -1;
}

void BodyTracker::tick(float dt) {
    for (int i = 0; i < kMaxPlayers; ++i)
        if (!tracked_[i]) lost_[i] += dt;
}

void BodyTracker::feed(const std::vector<BodyFrame>& bodies, double time, int players) {
    float dt = lastTime_ < 0 ? 1.0f / 30 : float(time - lastTime_);
    if (dt <= 0) return;
    dt = std::min(dt, 0.2f);
    lastTime_ = time;
    players = std::max(1, std::min(kMaxPlayers, players));

    std::vector<float> hipX;
    for (const auto& b : bodies) hipX.push_back(toStage((b.lm[LeftHip].x + b.lm[RightHip].x) * 0.5f, 0.5f).x);
    int assign[kMaxPlayers] = {-1, -1};
    if (players == 1) {
        float best = -1e9f;
        for (size_t i = 0; i < bodies.size(); ++i) {
            float sw = std::fabs(bodies[i].lm[LeftShoulder].x - bodies[i].lm[RightShoulder].x);
            float s = sw - (laneSet_[0] ? std::fabs(hipX[i] - lane_[0]) * 0.3f : 0.0f);
            if (s > best) { best = s; assign[0] = int(i); }
        }
    } else if (bodies.size() == 1) {
        int who = hipX[0] < aspect_ * 0.5f ? 0 : 1;
        if (laneSet_[0] && laneSet_[1]) who = std::fabs(hipX[0] - lane_[0]) <= std::fabs(hipX[0] - lane_[1]) ? 0 : 1;
        assign[who] = 0;
    } else if (bodies.size() >= 2) {
        // the two biggest bodies, left one is player 1
        std::vector<int> order;
        for (size_t i = 0; i < bodies.size(); ++i) order.push_back(int(i));
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            auto sw = [&](int k) { return std::fabs(bodies[size_t(k)].lm[LeftShoulder].x - bodies[size_t(k)].lm[RightShoulder].x); };
            return sw(a) > sw(b);
        });
        int a = order[0], b = order[1];
        if (hipX[size_t(a)] > hipX[size_t(b)]) std::swap(a, b);
        assign[0] = a;
        assign[1] = b;
    }

    for (int pi = 0; pi < kMaxPlayers; ++pi) {
        int bi = pi < players ? assign[pi] : -1;
        if (bi < 0) {
            tracked_[pi] = false;
            continue;
        }
        const BodyFrame& bf = bodies[size_t(bi)];
        StageBody& sb = bodies_[pi];
        if (lost_[pi] > 1.0f)
            for (auto& lm : filters_[pi])
                for (auto& f : lm) f.reset();
        tracked_[pi] = true;
        lost_[pi] = 0;
        for (int k = 0; k < kLandmarks; ++k) {
            vec2 s = toStage(bf.lm[k].x, bf.lm[k].y);
            float z = bf.lm[k].z * imgW_;
            bool fast = (k >= LeftWrist && k <= RightThumb) || k >= LeftKnee;
            float minCut = fast ? 2.4f : 1.4f, beta = fast ? 2.0f : 0.8f;
            sb.p[k].x = filters_[pi][k][0].filter(s.x, dt, minCut, beta);
            sb.p[k].y = filters_[pi][k][1].filter(s.y, dt, minCut, beta);
            sb.p[k].z = filters_[pi][k][2].filter(z, dt, 1.2f, 0.8f);
            sb.vis[k] = bf.lm[k].vis;
        }
        sb.valid = true;
        float hx = (sb.p[LeftHip].x + sb.p[RightHip].x) * 0.5f;
        lane_[pi] = laneSet_[pi] ? lerpf(lane_[pi], hx, 0.1f) : hx;
        laneSet_[pi] = true;
    }
}

}  // namespace ns
