// What the game needs from the operating system. Implemented by
// platform/android and platform/desktop.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ns {

class Platform {
public:
    virtual ~Platform() = default;
    virtual std::vector<uint8_t> loadAsset(const char* path) = 0;
    virtual std::string dataDir() = 0;  // writable folder for settings, players and records
    virtual void vibrate(int ms, float strength) { (void)ms; (void)strength; }
    virtual void quit() {}
    // Camera: how many bodies the tracker should look for, whether face
    // landmarks are wanted (player setup), and the tracker accuracy.
    virtual void setTracking(int maxBodies, bool wantFaces, bool accurate) { (void)maxBodies; (void)wantFaces; (void)accurate; }
    virtual bool cameraPermission() { return true; }
    virtual void requestCameraPermission() {}
    virtual std::string platformName() { return "desktop"; }
    // True once the device is hot or struggling (phones); graphics on Auto then step down.
    virtual bool deviceStrained() { return false; }
};

// Menus and keyboard play (PC): arrows fly, Space lasers, X missiles, Z sweep,
// C shield, V nova, B boost, Q / E barrel rolls.
enum class Key : int { Up, Down, Left, Right, Enter, Back, Pause, Screenshot, Fire, Missiles, Sweep, Shield, Nova, Boost, RollLeft, RollRight, Count };

}  // namespace ns
