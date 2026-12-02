#pragma once
// İdman oyunlarının ortaq köməkçiləri: futbol topu, canlar, bədənin görünməsi.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra::sport {

// Ağ-qara futbol topu (rot — fırlanma bucağı)
inline void drawBall(cv::Mat& img, cv::Point2f c, float r, float rot) {
    const int ir = std::max(2, int(r));
    cv::circle(img, P(c), ir, {245, 245, 245}, -1, cv::LINE_AA);
    std::vector<cv::Point> pent;
    for (int k = 0; k < 5; ++k) {
        float a = rot + k * 2 * PI / 5 - PI / 2;
        pent.push_back(P(c + cv::Point2f(std::cos(a), std::sin(a)) * (0.34f * r)));
    }
    cv::fillConvexPoly(img, pent, {30, 30, 30}, cv::LINE_AA);
    for (int k = 0; k < 5; ++k) {
        float a = rot + k * 2 * PI / 5 + PI / 2;
        cv::circle(img, P(c + cv::Point2f(std::cos(a), std::sin(a)) * (0.74f * r)), std::max(1, int(0.2f * r)),
                   {30, 30, 30}, -1, cv::LINE_AA);
    }
    cv::circle(img, P(c), ir, {40, 40, 40}, std::max(1, int(r / 14)), cv::LINE_AA);
}

// Üst paneldə (sağ hissədə) ürəklər
inline void drawLives(cv::Mat& img, int lives, int total) {
    const float s = img.rows / 720.f;
    const int bh = ui::hudHeight(img), hs = int(30 * s), cx = img.cols * 5 / 6;
    for (int i = 0; i < total; ++i) {
        cv::Point c(cx + int((i - (total - 1) / 2.f) * hs * 1.4f), bh / 2 - hs / 6);
        ui::heart(img, c, hs, i < lives ? cv::Scalar(70, 60, 240) : cv::Scalar(90, 90, 90));
    }
}

// Ayaqlar (dizlər) görünürmü? Görünmürsə oyunçuya geri çəkilməyi xatırlat.
inline bool legsVisible(const Pose& p) { return p.ok(L_KNEE) && p.ok(R_KNEE) && p.ok(L_HIP) && p.ok(R_HIP); }

inline void legsHint(cv::Mat& img) {
    const float s = img.rows / 720.f;
    ui::textMid(img, "Ayaqların görünsün — kameradan 2.5–3 metr aralı dur", {img.cols / 2, int(0.84f * img.rows)},
                int(24 * s), ui::col::YELLOW);
}

}  // namespace ra::sport
