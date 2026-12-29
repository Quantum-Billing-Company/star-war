#pragma once
#include <atomic>

namespace ns {
extern std::atomic<bool> gCameraPermission;
extern std::atomic<bool> gCameraDenied;
}  // namespace ns
