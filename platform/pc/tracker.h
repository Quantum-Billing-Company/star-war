// Body and face tracking for Windows and Linux: the MediaPipe pose and face
// landmark models (converted to ONNX, see tools/pc/convert_models.py) run with
// ONNX Runtime on webcam frames, on a thread of their own. Results go to the
// shared VisionFeed, exactly as the Android camera code does.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace ns {

class Tracker {
public:
    Tracker();
    ~Tracker();
    // Model files: pose (fast and accurate) and the face mesh.
    bool init(const std::vector<uint8_t>& poseLite, const std::vector<uint8_t>& poseFull, const std::vector<uint8_t>& face);
    void setTracking(int maxBodies, bool wantFaces, bool accurate);
    // A mirrored RGBA frame; the tracker keeps only the newest one.
    void submit(const uint8_t* rgba, int w, int h, double time);
    void shutdown();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ns
