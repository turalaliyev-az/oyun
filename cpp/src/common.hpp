#pragma once
// Ümumi tiplər: bədən nöqtələri, əllər, oyun girişi və kiçik riyazi köməkçilər.
#include <opencv2/core.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <string>
#include <vector>

namespace ra {

constexpr float PI = 3.14159265358979f;

// COCO-17 nöqtə indeksləri (RTMPose çıxışı). "Sol" = oyunçunun sol tərəfi;
// kadr güzgüləndiyi üçün ekranda da solda görünür.
enum Kp {
    NOSE = 0, L_EYE, R_EYE, L_EAR, R_EAR,
    L_SHOULDER, R_SHOULDER, L_ELBOW, R_ELBOW, L_WRIST, R_WRIST,
    L_HIP, R_HIP, L_KNEE, R_KNEE, L_ANKLE, R_ANKLE,
    KP_COUNT
};

constexpr float KP_THR = 0.3f;  // nöqtənin "görünür" sayılması üçün minimum skor

struct Pose {
    std::array<cv::Point2f, KP_COUNT> kp{};
    std::array<float, KP_COUNT> score{};
    bool valid = false;  // kadrda adam tapıldı
    bool ok(int i, float thr = KP_THR) const { return valid && score[i] >= thr; }
};

struct Hand {
    cv::Point2f pos{}, prev{}, vel{};
    float speed = 0;         // piksel/saniyə
    bool valid = false;
    bool prevValid = false;
    bool up = false;         // əl qaldırılıb (menyu düymələri yalnız bu halda seçilir)
    bool active = false;     // əl aşağı sallanmayıb (oyun içi düymələr üçün)
    std::vector<cv::Point2f> trail;
};

struct Input {
    Pose pose;
    Hand hands[2];            // 0 = sol əl, 1 = sağ əl
    bool handsRaised = false; // hər iki əl çiyinlərdən yuxarıdadır
    float shoulderWidth = 0;  // piksel; 0 = məlum deyil
    cv::Size screen;
};

inline std::mt19937& rng() {
    static std::mt19937 g{std::random_device{}()};
    return g;
}
inline float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng()); }
inline int rndi(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng()); }

inline float len(cv::Point2f v) { return std::sqrt(v.x * v.x + v.y * v.y); }
inline float dist(cv::Point2f a, cv::Point2f b) { return len(a - b); }
inline float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
inline cv::Point P(cv::Point2f p) { return {cvRound(p.x), cvRound(p.y)}; }

// p nöqtəsindən [a, b] parçasına qədər olan məsafə
inline float distToSegment(cv::Point2f p, cv::Point2f a, cv::Point2f b) {
    cv::Point2f ab = b - a;
    float l2 = ab.dot(ab);
    if (l2 < 1e-6f) return dist(p, a);
    float t = clampf((p - a).dot(ab) / l2, 0.f, 1.f);
    return dist(p, a + ab * t);
}

}  // namespace ra
