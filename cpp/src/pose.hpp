#pragma once
// RTMPose (ONNX) + OpenCV DNN ilə bədən pozasının tapılması və izlənməsi.
#include "common.hpp"

#include <opencv2/dnn.hpp>

namespace ra {

// One Euro filtri: yavaş hərəkətdə titrəməni silir, sürətli hərəkətdə gecikmə vermir.
class OneEuro {
public:
    OneEuro(float minCutoff = 1.2f, float beta = 4.0f, float dCutoff = 1.0f)
        : minCutoff_(minCutoff), beta_(beta), dCutoff_(dCutoff) {}
    float filter(float x, float dt);
    void reset() { init_ = false; }

private:
    static float alpha(float cutoff, float dt) {
        float tau = 1.f / (2 * PI * cutoff);
        return 1.f / (1.f + tau / dt);
    }
    float minCutoff_, beta_, dCutoff_;
    float x_ = 0, dx_ = 0;
    bool init_ = false;
};

class PoseTracker {
public:
    // backend/target: cv::dnn::DNN_BACKEND_*, DNN_TARGET_*. İstənilən cütlük işləmirsə
    // avtomatik CPU-ya qayıdır. load həm də istiləşmə (warmup) forward-u edir.
    bool load(const std::string& modelPath, int backend = cv::dnn::DNN_BACKEND_OPENCV,
              int target = cv::dnn::DNN_TARGET_CPU);
    // frame: ekranda göstəriləcək (güzgülənmiş) kadr. Nəticə də həmin koordinatlardadır.
    // dt: son analizdən keçən vaxt (kadr atlananda da düz işləməsi üçün).
    Pose process(const cv::Mat& frame, float dt);
    float lastInferMs() const { return inferMs_; }
    // Seçilmiş backend/target-in adı (log üçün)
    std::string backendDesc() const;

private:
    bool tryBackend(int backend, int target);
    Pose infer(const cv::Mat& frame, const cv::Rect2f& box);
    cv::Rect2f roiFromPose(const Pose& p, cv::Size frameSize) const;

    cv::dnn::Net net_;
    std::vector<std::string> outNames_;
    cv::Mat blob_;
    bool tracking_ = false;
    cv::Rect2f roi_;
    OneEuro fx_[KP_COUNT], fy_[KP_COUNT];
    float inferMs_ = 0;
    int backend_ = cv::dnn::DNN_BACKEND_OPENCV;
    int target_ = cv::dnn::DNN_TARGET_CPU;
};

}  // namespace ra
