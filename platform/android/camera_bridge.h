#pragma once
#include <atomic>

namespace ns {
extern std::atomic<bool> gCameraPermission;
extern std::atomic<bool> gCameraDenied;
// Set once the phone is hot or the body tracker has clearly slowed down.
extern std::atomic<bool> gDeviceStrained;
}  // namespace ns
