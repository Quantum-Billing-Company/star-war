// JNI entry points used by WingActivity: camera frames to RGBA (rotated
// upright and mirrored like a selfie), body and face landmarks, camera state.
#include <jni.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include "../../src/core/body.h"
#include "camera_bridge.h"

using namespace ns;

namespace ns {
std::atomic<bool> gCameraPermission{false};
std::atomic<bool> gCameraDenied{false};
std::atomic<bool> gDeviceStrained{false};
}

static inline uint8_t clamp8(int v) { return uint8_t(v < 0 ? 0 : (v > 255 ? 255 : v)); }

extern "C" JNIEXPORT void JNICALL Java_com_quantumbilling_wing_WingActivity_nativeConvertFrame(
    JNIEnv* env, jclass, jobject yBuf, jobject uBuf, jobject vBuf, jint w, jint h, jint yStride, jint uvStride, jint uvPixelStride,
    jint rotation, jobject outBuf, jint ow, jint oh) {
    const uint8_t* Y = static_cast<const uint8_t*>(env->GetDirectBufferAddress(yBuf));
    const uint8_t* U = static_cast<const uint8_t*>(env->GetDirectBufferAddress(uBuf));
    const uint8_t* V = static_cast<const uint8_t*>(env->GetDirectBufferAddress(vBuf));
    uint8_t* out = static_cast<uint8_t*>(env->GetDirectBufferAddress(outBuf));
    if (!Y || !U || !V || !out) return;
    jlong yCap = env->GetDirectBufferCapacity(yBuf), uCap = env->GetDirectBufferCapacity(uBuf), vCap = env->GetDirectBufferCapacity(vBuf);
    for (int oy = 0; oy < oh; ++oy) {
        uint8_t* row = out + size_t(oy) * ow * 4;
        for (int ox = 0; ox < ow; ++ox) {
            // mirror like a selfie, then undo the sensor rotation
            int mx = ow - 1 - ox;
            int sx, sy;
            switch (rotation) {
                case 90: sx = oy; sy = h - 1 - mx; break;
                case 180: sx = w - 1 - mx; sy = h - 1 - oy; break;
                case 270: sx = w - 1 - oy; sy = mx; break;
                default: sx = mx; sy = oy; break;
            }
            jlong yi = jlong(sy) * yStride + sx;
            jlong ci = jlong(sy / 2) * uvStride + jlong(sx / 2) * uvPixelStride;
            int yy = yi < yCap ? Y[yi] : 0;
            int uu = (ci < uCap ? U[ci] : 128) - 128;
            int vv = (ci < vCap ? V[ci] : 128) - 128;
            int c = (yy - 16) * 298;
            row[ox * 4 + 0] = clamp8((c + 409 * vv + 128) >> 8);
            row[ox * 4 + 1] = clamp8((c - 100 * uu - 208 * vv + 128) >> 8);
            row[ox * 4 + 2] = clamp8((c + 516 * uu + 128) >> 8);
            row[ox * 4 + 3] = 255;
        }
    }
    // The game only needs the picture's shape here; the pixels go to the body
    // tracker from Java. (Copying every 1.2 MB frame into the feed as well cost
    // memory bandwidth on phones for nothing.)
    VisionFeed& f = visionFeed();
    std::lock_guard<std::mutex> lk(f.m);
    f.imageAspect = float(ow) / float(oh);
    f.cameraRunning = true;
}

// Every few seconds from Java: average body tracker time per frame and the
// phone's thermal status (PowerManager: 2 = moderate, 3 = severe and up).
extern "C" JNIEXPORT void JNICALL Java_com_quantumbilling_wing_WingActivity_nativeTrackerLoad(JNIEnv*, jclass, jfloat detectMs,
                                                                                                jfloat fps, jint thermal) {
    static float best = 1e9f;
    static int slowReports = 0;
    (void)fps;
    if (detectMs > 0) best = std::min(best, detectMs);
    bool slow = detectMs > 22.0f && detectMs > best * 1.5f;
    slowReports = slow ? slowReports + 1 : 0;
    if (thermal >= 2 || slowReports >= 2) gDeviceStrained = true;
}

extern "C" JNIEXPORT void JNICALL Java_com_quantumbilling_wing_WingActivity_nativeOnPoses(JNIEnv* env, jclass, jfloatArray data,
                                                                                            jint count, jlong timeNanos) {
    std::vector<BodyFrame> bodies;
    if (count > 0) {
        jfloat* d = env->GetFloatArrayElements(data, nullptr);
        for (int b = 0; b < count; ++b) {
            BodyFrame bf;
            for (int k = 0; k < kLandmarks; ++k) {
                const float* p = d + (b * kLandmarks + k) * 5;
                bf.lm[size_t(k)] = {p[0], p[1], p[2], std::min(p[3], p[4])};
            }
            bodies.push_back(bf);
        }
        env->ReleaseFloatArrayElements(data, d, JNI_ABORT);
    }
    VisionFeed& f = visionFeed();
    std::lock_guard<std::mutex> lk(f.m);
    f.bodies = std::move(bodies);
    f.bodyTime = double(timeNanos) * 1e-9;
    f.bodySerial++;
}

extern "C" JNIEXPORT void JNICALL Java_com_quantumbilling_wing_WingActivity_nativeOnFaces(JNIEnv* env, jclass, jfloatArray points,
                                                                                            jfloatArray matrices, jint count) {
    std::vector<FaceFrame> faces;
    if (count > 0) {
        jfloat* p = env->GetFloatArrayElements(points, nullptr);
        jfloat* m = env->GetFloatArrayElements(matrices, nullptr);
        for (int i = 0; i < count; ++i) {
            FaceFrame ff;
            ff.pts.resize(kFacePoints);
            for (int k = 0; k < kFacePoints; ++k) {
                const float* q = p + (i * kFacePoints + k) * 3;
                ff.pts[size_t(k)] = vec3(q[0], q[1], q[2]);
            }
            std::memcpy(ff.matrix, m + i * 16, sizeof(ff.matrix));
            ff.hasMatrix = true;
            faces.push_back(std::move(ff));
        }
        env->ReleaseFloatArrayElements(points, p, JNI_ABORT);
        env->ReleaseFloatArrayElements(matrices, m, JNI_ABORT);
    }
    VisionFeed& f = visionFeed();
    std::lock_guard<std::mutex> lk(f.m);
    f.faces = std::move(faces);
    f.faceSerial++;
}

extern "C" JNIEXPORT void JNICALL Java_com_quantumbilling_wing_WingActivity_nativeCameraState(JNIEnv*, jclass, jboolean permission,
                                                                                                jboolean denied, jboolean running) {
    gCameraPermission = permission != JNI_FALSE;
    gCameraDenied = denied != JNI_FALSE;
    VisionFeed& f = visionFeed();
    std::lock_guard<std::mutex> lk(f.m);
    f.cameraDenied = denied != JNI_FALSE;
    f.cameraRunning = running != JNI_FALSE;
}
