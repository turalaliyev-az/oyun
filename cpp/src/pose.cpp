#include "pose.hpp"

#include <opencv2/imgproc.hpp>

#include <chrono>
#include <iostream>

namespace ra {

namespace {
// RTMPose-s (body7) giriş ölçüsü və SimCC parametrləri
constexpr int IN_W = 192, IN_H = 256;
constexpr float SIMCC_SPLIT = 2.0f;
constexpr float BOX_PADDING = 1.25f;
const float MEAN[3] = {123.675f, 116.28f, 103.53f};  // RGB
const float STDV[3] = {58.395f, 57.12f, 57.375f};
}  // namespace

float OneEuro::filter(float x, float dt) {
    if (!init_) {
        init_ = true;
        x_ = x;
        dx_ = 0;
        return x;
    }
    float dx = (x - x_) / dt;
    float ad = alpha(dCutoff_, dt);
    dx_ = ad * dx + (1 - ad) * dx_;
    float a = alpha(minCutoff_ + beta_ * std::fabs(dx_), dt);
    x_ = a * x + (1 - a) * x_;
    return x_;
}

bool PoseTracker::tryBackend(int backend, int target) {
    net_.setPreferableBackend(backend);
    net_.setPreferableTarget(target);
    try {
        // İstiləşmə: ilk forward-larda jit / tuned kernel yığımı olur; bunu oyun başlamazdan edirik.
        cv::Mat blob(std::vector<int>{1, 3, IN_H, IN_W}, CV_32F);
        cv::randu(blob, 0.f, 1.f);
        net_.setInput(blob);
        net_.forward();
        net_.forward();
        backend_ = backend;
        target_ = target;
        return true;
    } catch (const cv::Exception& e) {
        std::cerr << "Xəbərdarlıq: backend işləmədi (" << e.what() << ")\n";
        return false;
    }
}

bool PoseTracker::load(const std::string& modelPath, int backend, int target) {
    try {
        net_ = cv::dnn::readNetFromONNX(modelPath);
    } catch (const cv::Exception& e) {
        std::cerr << "Xəta: model yüklənmədi: " << e.what() << '\n';
        return false;
    }
    outNames_ = net_.getUnconnectedOutLayersNames();
    if (outNames_.size() != 2) {
        std::cerr << "Xəta: gözlənilməz model (2 çıxış olmalıdır: simcc_x, simcc_y)\n";
        return false;
    }
    const bool isCpu = backend == cv::dnn::DNN_BACKEND_OPENCV && target == cv::dnn::DNN_TARGET_CPU;
    if (!tryBackend(backend, target) && !isCpu) {
        std::cerr << "CPU-ya qayıdıram.\n";
        tryBackend(cv::dnn::DNN_BACKEND_OPENCV, cv::dnn::DNN_TARGET_CPU);
    }
    return true;
}

std::string PoseTracker::backendDesc() const {
    std::string b = "backend " + std::to_string(backend_);
    if (backend_ == cv::dnn::DNN_BACKEND_OPENCV) b = "OpenCV";
    else if (backend_ == cv::dnn::DNN_BACKEND_INFERENCE_ENGINE) b = "OpenVINO";
    std::string t = "target " + std::to_string(target_);
    if (target_ == cv::dnn::DNN_TARGET_CPU) t = "CPU";
    else if (target_ == cv::dnn::DNN_TARGET_OPENCL) t = "OpenCL";
    else if (target_ == cv::dnn::DNN_TARGET_OPENCL_FP16) t = "OpenCL FP16";
    else if (target_ == cv::dnn::DNN_TARGET_CUDA) t = "CUDA";
    else if (target_ == cv::dnn::DNN_TARGET_CUDA_FP16) t = "CUDA FP16";
    return b + " / " + t;
}

Pose PoseTracker::infer(const cv::Mat& frame, const cv::Rect2f& box) {
    // Bbox-u 1.25 dəfə genişləndir və modelin 3:4 nisbətinə gətir
    const float cx = box.x + box.width / 2, cy = box.y + box.height / 2;
    float w = box.width * BOX_PADDING, h = box.height * BOX_PADDING;
    const float ar = float(IN_W) / IN_H;
    if (w > h * ar) h = w / ar; else w = h * ar;

    cv::Point2f src[3] = {{cx - w / 2, cy - h / 2}, {cx + w / 2, cy - h / 2}, {cx - w / 2, cy + h / 2}};
    cv::Point2f dst[3] = {{0, 0}, {float(IN_W), 0}, {0, float(IN_H)}};
    cv::Mat M = cv::getAffineTransform(src, dst);
    cv::Mat crop;
    cv::warpAffine(frame, crop, M, {IN_W, IN_H}, cv::INTER_LINEAR, cv::BORDER_CONSTANT, cv::Scalar::all(0));

    // NCHW float blob: RGB sırası, (x - mean) / std
    const int sz[4] = {1, 3, IN_H, IN_W};
    blob_.create(4, sz, CV_32F);
    cv::Mat bgr[3];
    cv::split(crop, bgr);
    for (int c = 0; c < 3; ++c) {
        cv::Mat plane(IN_H, IN_W, CV_32F, blob_.ptr<float>(0, c));
        bgr[2 - c].convertTo(plane, CV_32F, 1.0 / STDV[c], -MEAN[c] / STDV[c]);
    }

    auto t0 = std::chrono::steady_clock::now();
    net_.setInput(blob_);
    std::vector<cv::Mat> outs;
    net_.forward(outs, outNames_);
    inferMs_ = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();

    // simcc_x: [1,17,384], simcc_y: [1,17,512]
    cv::Mat sx = outs[0], sy = outs[1];
    if (sx.size[2] > sy.size[2]) std::swap(sx, sy);
    sx = sx.reshape(1, KP_COUNT);
    sy = sy.reshape(1, KP_COUNT);

    Pose p;
    int visible = 0;
    for (int j = 0; j < KP_COUNT; ++j) {
        double mx = 0, my = 0;
        cv::Point ix, iy;
        cv::minMaxLoc(sx.row(j), nullptr, &mx, nullptr, &ix);
        cv::minMaxLoc(sy.row(j), nullptr, &my, nullptr, &iy);
        float xin = ix.x / SIMCC_SPLIT, yin = iy.x / SIMCC_SPLIT;
        p.kp[j] = {xin / IN_W * w + cx - w / 2, yin / IN_H * h + cy - h / 2};
        p.score[j] = float(std::min(mx, my));
        if (j <= R_HIP && p.score[j] >= KP_THR) ++visible;
    }
    // Adam var sayılması üçün: ən azı bir çiyin və yuxarı bədəndən 5 nöqtə
    p.valid = visible >= 5 && (p.score[L_SHOULDER] >= KP_THR || p.score[R_SHOULDER] >= KP_THR);
    return p;
}

cv::Rect2f PoseTracker::roiFromPose(const Pose& p, cv::Size fs) const {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    int n = 0;
    for (int j = 0; j < KP_COUNT; ++j) {
        if (p.score[j] < KP_THR) continue;
        x0 = std::min(x0, p.kp[j].x); x1 = std::max(x1, p.kp[j].x);
        y0 = std::min(y0, p.kp[j].y); y1 = std::max(y1, p.kp[j].y);
        ++n;
    }
    cv::Rect2f full(0, 0, float(fs.width), float(fs.height));
    if (n < 4) return full;
    float sw = (p.score[L_SHOULDER] >= KP_THR && p.score[R_SHOULDER] >= KP_THR)
                   ? dist(p.kp[L_SHOULDER], p.kp[R_SHOULDER])
                   : (x1 - x0) * 0.4f;
    sw = std::max(sw, fs.height * 0.08f);
    // Qollar sürətlə hərəkət edir: kənarlarda geniş boşluq saxla (yuxarıda daha çox)
    x0 -= 0.9f * sw; x1 += 0.9f * sw;
    y0 -= 1.0f * sw; y1 += 0.5f * sw;
    return cv::Rect2f(x0, y0, x1 - x0, y1 - y0) & full;
}

Pose PoseTracker::process(const cv::Mat& frame, float dt) {
    const cv::Rect2f full(0, 0, float(frame.cols), float(frame.rows));
    Pose raw = infer(frame, tracking_ ? roi_ : full);
    if (!raw.valid && tracking_) raw = infer(frame, full);  // izləmə itdi: bütün kadra bax

    if (raw.valid) {
        cv::Rect2f t = roiFromPose(raw, frame.size());
        if (!tracking_) {
            roi_ = t;
        } else {
            // Genişlənmə dərhal, daralma yavaş-yavaş
            const float k = 0.3f;
            float l = std::min(t.x, roi_.x + (t.x - roi_.x) * k);
            float tp = std::min(t.y, roi_.y + (t.y - roi_.y) * k);
            float r = std::max(t.br().x, roi_.br().x + (t.br().x - roi_.br().x) * k);
            float b = std::max(t.br().y, roi_.br().y + (t.br().y - roi_.br().y) * k);
            roi_ = cv::Rect2f(l, tp, r - l, b - tp) & full;
        }
        tracking_ = roi_.width > 8 && roi_.height > 8;
    } else {
        tracking_ = false;
    }

    Pose out = raw;
    if (!raw.valid) {
        for (int j = 0; j < KP_COUNT; ++j) { fx_[j].reset(); fy_[j].reset(); }
        return out;
    }
    // Koordinatları kadr hündürlüyünə görə normallaşdırıb filtrlə (ölçüdən asılı olmasın)
    const float norm = float(frame.rows);
    for (int j = 0; j < KP_COUNT; ++j) {
        if (raw.score[j] < KP_THR * 0.5f) {
            fx_[j].reset();
            fy_[j].reset();
            continue;
        }
        out.kp[j].x = fx_[j].filter(raw.kp[j].x / norm, dt) * norm;
        out.kp[j].y = fy_[j].filter(raw.kp[j].y / norm, dt) * norm;
    }
    return out;
}

}  // namespace ra
