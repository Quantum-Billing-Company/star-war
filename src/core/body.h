// Body and face tracking data shared between the camera code (platform) and the
// game. Landmark numbering follows the 33-point body model used by the tracker.
#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <vector>
#include "math.h"

namespace ns {

enum Lm : int {
    Nose = 0, LeftEyeInner, LeftEye, LeftEyeOuter, RightEyeInner, RightEye, RightEyeOuter, LeftEar, RightEar,
    MouthLeft, MouthRight, LeftShoulder, RightShoulder, LeftElbow, RightElbow, LeftWrist, RightWrist,
    LeftPinky, RightPinky, LeftIndex, RightIndex, LeftThumb, RightThumb, LeftHip, RightHip, LeftKnee, RightKnee,
    LeftAnkle, RightAnkle, LeftHeel, RightHeel, LeftFootIndex, RightFootIndex, kLandmarks
};

struct Landmark {
    float x = 0, y = 0, z = 0;  // image coordinates 0..1 (x right, y down), z relative depth
    float vis = 0;               // 0..1 visibility
};

struct BodyFrame {
    std::array<Landmark, kLandmarks> lm{};
};

constexpr int kFacePoints = 478;
struct FaceFrame {
    std::vector<vec3> pts;  // kFacePoints image-normalized points (x, y, z)
    float matrix[16] = {0};  // face pose: canonical face space -> camera space (column major)
    bool hasMatrix = false;
};

// One camera frame: upright, mirrored like a selfie, RGBA8.
struct CameraImage {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    uint32_t serial = 0;
};

// Filled from the camera threads, read by the game thread.
struct VisionFeed {
    std::mutex m;
    std::vector<BodyFrame> bodies;
    double bodyTime = 0;       // seconds (monotonic) of the frame the bodies came from
    uint32_t bodySerial = 0;
    std::vector<FaceFrame> faces;
    uint32_t faceSerial = 0;
    CameraImage image;         // last frame, full tracker resolution
    float imageAspect = 4.0f / 3.0f;
    bool cameraRunning = false;
    bool cameraDenied = false;
};

VisionFeed& visionFeed();

}  // namespace ns
