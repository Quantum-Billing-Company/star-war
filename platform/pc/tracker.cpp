#include "tracker.h"
#include <onnxruntime_cxx_api.h>
#include <algorithm>
#include <cmath>
#include <string>
#include "../../src/core/body.h"
#include "../../src/core/math.h"

namespace ns {

namespace {

constexpr int kN = 256;             // both models take 256 x 256 RGB in 0..1
constexpr int kPosePoints = 39;     // 33 body points and 6 helpers
constexpr int kMeshPoints = 478;

struct Roi {
    float cx = 0, cy = 0, size = 0, angle = 0;  // image pixels
};

inline float sigmoid(float x) { return 1.0f / (1.0f + std::exp(-x)); }

// Samples a rotated square of the image into a kN x kN RGB float tensor.
void cropTo(const uint8_t* img, int w, int h, const Roi& r, float* out) {
    float c = std::cos(r.angle), s = std::sin(r.angle);
    for (int v = 0; v < kN; ++v) {
        float ly = ((v + 0.5f) / kN - 0.5f) * r.size;
        for (int u = 0; u < kN; ++u) {
            float lx = ((u + 0.5f) / kN - 0.5f) * r.size;
            float x = r.cx + lx * c - ly * s - 0.5f, y = r.cy + lx * s + ly * c - 0.5f;
            float* o = out + (size_t(v) * kN + u) * 3;
            int x0 = int(std::floor(x)), y0 = int(std::floor(y));
            float fx = x - x0, fy = y - y0;
            float acc[3] = {0, 0, 0};
            for (int k = 0; k < 4; ++k) {
                int xx = x0 + (k & 1), yy = y0 + (k >> 1);
                float wgt = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy);
                if (xx < 0 || yy < 0 || xx >= w || yy >= h || wgt <= 0) continue;
                const uint8_t* p = img + (size_t(yy) * w + xx) * 4;
                acc[0] += p[0] * wgt;
                acc[1] += p[1] * wgt;
                acc[2] += p[2] * wgt;
            }
            o[0] = acc[0] / 255.0f;
            o[1] = acc[1] / 255.0f;
            o[2] = acc[2] / 255.0f;
        }
    }
}

// A point of the crop (in model pixels) back to image pixels.
vec2 unmap(const Roi& r, float px, float py) {
    float lx = (px / kN - 0.5f) * r.size, ly = (py / kN - 0.5f) * r.size;
    float c = std::cos(r.angle), s = std::sin(r.angle);
    return {r.cx + lx * c - ly * s, r.cy + lx * s + ly * c};
}

struct Model {
    std::unique_ptr<Ort::Session> session;
    std::string input;
    std::vector<std::string> outputs;
    std::vector<int64_t> outSizes;

    bool load(Ort::Env& env, const std::vector<uint8_t>& bytes, const Ort::SessionOptions& opt) {
        if (bytes.empty()) return false;
        try {
            session = std::make_unique<Ort::Session>(env, bytes.data(), bytes.size(), opt);
            Ort::AllocatorWithDefaultOptions al;
            input = session->GetInputNameAllocated(0, al).get();
            for (size_t i = 0; i < session->GetOutputCount(); ++i) outputs.push_back(session->GetOutputNameAllocated(i, al).get());
        } catch (const Ort::Exception&) {
            session.reset();
            return false;
        }
        return true;
    }
    // Runs on one 256 x 256 crop; returns every output, flattened.
    bool run(std::vector<float>& tensor, std::vector<std::vector<float>>& out) {
        if (!session) return false;
        try {
            Ort::MemoryInfo mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
            int64_t shape[4] = {1, kN, kN, 3};
            Ort::Value in = Ort::Value::CreateTensor<float>(mem, tensor.data(), tensor.size(), shape, 4);
            const char* inName = input.c_str();
            std::vector<const char*> outNames;
            for (auto& o : outputs) outNames.push_back(o.c_str());
            auto res = session->Run(Ort::RunOptions{nullptr}, &inName, &in, 1, outNames.data(), outNames.size());
            out.resize(res.size());
            for (size_t i = 0; i < res.size(); ++i) {
                size_t n = res[i].GetTensorTypeAndShapeInfo().GetElementCount();
                const float* p = res[i].GetTensorData<float>();
                out[i].assign(p, p + n);
            }
        } catch (const Ort::Exception&) {
            return false;
        }
        return true;
    }
};

}  // namespace

struct Tracker::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "quantum-slice"};
    Model poseLite, poseFull, face;
    std::thread worker;
    std::mutex m;
    std::condition_variable cv;
    bool quit = false, fresh = false;
    std::vector<uint8_t> pending;
    int pw = 0, ph = 0;
    double ptime = 0;
    std::atomic<int> maxBodies{0};
    std::atomic<bool> wantFaces{false}, accurate{false};

    // per player slot
    struct Slot {
        bool tracked = false;
        Roi roi, faceRoi;
        bool faceTracked = false;
        int search = 0;
        float presence = 0;
        BodyFrame body;
    };
    Slot slots[2];
    std::vector<float> tensor = std::vector<float>(size_t(kN) * kN * 3);
    std::vector<std::vector<float>> out;

    // Where to look for someone who is not tracked yet: a few places in the
    // player's half of the picture, at two sizes.
    Roi searchRoi(int slot, int nBodies, int w, int h, int step) const {
        static const float single[3] = {0.5f, 0.32f, 0.68f};
        static const float left[3] = {0.27f, 0.2f, 0.36f};
        static const float right[3] = {0.73f, 0.8f, 0.64f};
        const float* xs = nBodies == 1 ? single : (slot == 0 ? left : right);
        Roi r;
        r.cx = xs[step % 3] * w;
        r.cy = 0.52f * h;
        r.size = (step / 3) % 2 == 0 ? 1.05f * h : 0.8f * h;
        r.angle = 0;
        return r;
    }

    bool runPose(Model& model, const uint8_t* img, int w, int h, Slot& s, const Roi& roi) {
        cropTo(img, w, h, roi, tensor.data());
        if (!model.run(tensor, out) || out.size() < 2 || out[0].size() < size_t(kPosePoints) * 5 || out[1].empty()) return false;
        float presence = out[1][0];
        if (presence < 0.5f) return false;
        const float* lm = out[0].data();
        for (int k = 0; k < kLandmarks; ++k) {
            const float* p = lm + k * 5;
            vec2 q = unmap(roi, p[0], p[1]);
            Landmark& l = s.body.lm[size_t(k)];
            l.x = q.x / w;
            l.y = q.y / h;
            l.z = p[2] / kN * roi.size / w;
            l.vis = std::min(sigmoid(p[3]), sigmoid(p[4]));
        }
        // next region from the two helper points: hips centre and above the head
        vec2 a = unmap(roi, lm[33 * 5], lm[33 * 5 + 1]), b = unmap(roi, lm[34 * 5], lm[34 * 5 + 1]);
        float d = length(b - a);
        Roi next;
        next.cx = a.x;
        next.cy = a.y;
        next.size = std::clamp(2.5f * d, 0.2f * h, 2.0f * h);
        next.angle = wrapAngle(std::atan2(b.y - a.y, b.x - a.x) + kPi * 0.5f);
        s.roi = next;
        s.presence = presence;
        return true;
    }

    // The face region from the body's eyes, ears and mouth.
    Roi faceFromBody(const BodyFrame& b, int w, int h) const {
        auto P = [&](int k) { return vec2(b.lm[size_t(k)].x * w, b.lm[size_t(k)].y * h); };
        vec2 e1 = P(LeftEye), e2 = P(RightEye);
        if (e1.x > e2.x) std::swap(e1, e2);
        vec2 mouth = (P(MouthLeft) + P(MouthRight)) * 0.5f;
        vec2 eyes = (e1 + e2) * 0.5f;
        float ear = length(P(LeftEar) - P(RightEar)), eye = length(e2 - e1);
        Roi r;
        vec2 c = eyes * 0.6f + mouth * 0.4f;
        r.cx = c.x;
        r.cy = c.y;
        r.size = 1.6f * std::max(ear, 2.2f * eye);
        r.angle = std::atan2(e2.y - e1.y, e2.x - e1.x);
        return r;
    }

    bool runFace(const uint8_t* img, int w, int h, Slot& s, FaceFrame& f) {
        Roi roi = s.faceTracked ? s.faceRoi : faceFromBody(s.body, w, h);
        if (roi.size < 8) return false;
        cropTo(img, w, h, roi, tensor.data());
        if (!face.run(tensor, out) || out.size() < 2 || out[0].size() < size_t(kMeshPoints) * 3 || out[1].empty()) return false;
        if (sigmoid(out[1][0]) < 0.5f) { s.faceTracked = false; return false; }
        f.pts.resize(kMeshPoints);
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        for (int k = 0; k < kMeshPoints; ++k) {
            const float* p = out[0].data() + k * 3;
            vec2 q = unmap(roi, p[0], p[1]);
            f.pts[size_t(k)] = vec3(q.x / w, q.y / h, p[2] / kN * roi.size / w);
            minX = std::min(minX, q.x); maxX = std::max(maxX, q.x);
            minY = std::min(minY, q.y); maxY = std::max(maxY, q.y);
        }
        f.hasMatrix = false;
        // follow the face with its own region next time (eye corners 33 and 263)
        vec2 a(f.pts[33].x * w, f.pts[33].y * h), b(f.pts[263].x * w, f.pts[263].y * h);
        if (a.x > b.x) std::swap(a, b);
        s.faceRoi.cx = (minX + maxX) * 0.5f;
        s.faceRoi.cy = (minY + maxY) * 0.5f;
        s.faceRoi.size = 1.5f * std::max(maxX - minX, maxY - minY);
        s.faceRoi.angle = std::atan2(b.y - a.y, b.x - a.x);
        s.faceTracked = true;
        return true;
    }

    void process(const std::vector<uint8_t>& img, int w, int h, double time) {
        int n = std::clamp(maxBodies.load(), 0, 2);
        Model& model = accurate.load() && poseFull.session ? poseFull : poseLite;
        std::vector<BodyFrame> bodies;
        std::vector<FaceFrame> faces;
        for (int i = 0; i < 2; ++i) {
            Slot& s = slots[i];
            if (i >= n) { s.tracked = false; s.faceTracked = false; continue; }
            bool ok = false;
            if (s.tracked) ok = runPose(model, img.data(), w, h, s, s.roi);
            if (!ok) {
                Roi r = searchRoi(i, n, w, h, s.search++);
                ok = runPose(model, img.data(), w, h, s, r);
                // a second pass from the region the first one found
                if (ok) ok = runPose(model, img.data(), w, h, s, s.roi);
            }
            s.tracked = ok;
            if (!ok) s.faceTracked = false;
        }
        // two slots on the same person: keep the surer one
        if (n == 2 && slots[0].tracked && slots[1].tracked) {
            float d = std::fabs(slots[0].roi.cx - slots[1].roi.cx) / w;
            if (d < 0.12f) {
                int drop = slots[0].presence >= slots[1].presence ? 1 : 0;
                slots[drop].tracked = false;
                slots[drop].faceTracked = false;
            }
        }
        for (int i = 0; i < n; ++i) {
            Slot& s = slots[i];
            if (!s.tracked) continue;
            bodies.push_back(s.body);
            if (wantFaces.load()) {
                FaceFrame f;
                if (runFace(img.data(), w, h, s, f)) faces.push_back(std::move(f));
            } else {
                s.faceTracked = false;
            }
        }
        VisionFeed& feed = visionFeed();
        std::lock_guard<std::mutex> lk(feed.m);
        feed.bodies = std::move(bodies);
        feed.bodyTime = time;
        feed.bodySerial++;
        if (wantFaces.load()) {
            feed.faces = std::move(faces);
            feed.faceSerial++;
        }
    }

    void loop() {
        std::vector<uint8_t> img;
        for (;;) {
            int w, h;
            double t;
            {
                std::unique_lock<std::mutex> lk(m);
                cv.wait(lk, [&] { return quit || fresh; });
                if (quit) return;
                img.swap(pending);
                w = pw;
                h = ph;
                t = ptime;
                fresh = false;
            }
            if (maxBodies.load() > 0) process(img, w, h, t);
        }
    }
};

Tracker::Tracker() : impl_(new Impl) {}
Tracker::~Tracker() { shutdown(); }

bool Tracker::init(const std::vector<uint8_t>& poseLite, const std::vector<uint8_t>& poseFull, const std::vector<uint8_t>& face) {
    Ort::SessionOptions opt;
    opt.SetIntraOpNumThreads(2);
    opt.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    bool ok = impl_->poseLite.load(impl_->env, poseLite, opt);
    impl_->poseFull.load(impl_->env, poseFull, opt);
    impl_->face.load(impl_->env, face, opt);
    if (!ok) return false;
    impl_->worker = std::thread([this] { impl_->loop(); });
    return true;
}

void Tracker::setTracking(int maxBodies, bool wantFaces, bool accurate) {
    impl_->maxBodies = maxBodies;
    impl_->wantFaces = wantFaces;
    impl_->accurate = accurate;
}

void Tracker::submit(const uint8_t* rgba, int w, int h, double time) {
    std::lock_guard<std::mutex> lk(impl_->m);
    impl_->pending.assign(rgba, rgba + size_t(w) * h * 4);
    impl_->pw = w;
    impl_->ph = h;
    impl_->ptime = time;
    impl_->fresh = true;
    impl_->cv.notify_one();
}

void Tracker::shutdown() {
    if (!impl_) return;
    {
        std::lock_guard<std::mutex> lk(impl_->m);
        impl_->quit = true;
    }
    impl_->cv.notify_all();
    if (impl_->worker.joinable()) impl_->worker.join();
}

}  // namespace ns
