#include "games/demo.hpp"

namespace ra::demo {

namespace {
cv::Point2f dirOf(float deg) {
    float r = deg * PI / 180.f;
    return {std::cos(r), -std::sin(r)};
}
float smooth(float t) { return t * t * (3 - 2 * t); }
}  // namespace

Figure lerp(const Figure& a, const Figure& b, float t) {
    Figure f;
    for (int i = 0; i < 4; ++i) {
        f.arms[i] = a.arms[i] + (b.arms[i] - a.arms[i]) * t;
        f.legs[i] = a.legs[i] + (b.legs[i] - a.legs[i]) * t;
    }
    for (int i = 0; i < 2; ++i) f.thigh[i] = a.thigh[i] + (b.thigh[i] - a.thigh[i]) * t;
    f.drop = a.drop + (b.drop - a.drop) * t;
    f.x = a.x + (b.x - a.x) * t;
    f.y = a.y + (b.y - a.y) * t;
    return f;
}

Figure Anim::at(float t) const {
    if (keys_.empty()) return Figure{};
    const float d = duration();
    if (d <= 0) return keys_[0].f;
    t = std::fmod(std::max(0.f, t), d);
    for (size_t i = 0; i < keys_.size(); ++i) {
        const Key& k = keys_[i];
        if (t < k.hold) return k.f;
        t -= k.hold;
        if (t < k.move) return lerp(k.f, keys_[(i + 1) % keys_.size()].f, smooth(t / k.move));
        t -= k.move;
    }
    return keys_.back().f;
}

Joints joints(cv::Point2f ground, float u, const Figure& f) {
    Joints j;
    j.u = u;
    j.ground = ground;
    j.pelvis = ground + cv::Point2f(f.x * u, (-2.2f + f.drop + f.y) * u);
    j.neck = j.pelvis + cv::Point2f(0, -1.7f * u);
    j.headR = 0.38f * u;
    j.head = j.neck + cv::Point2f(0, -0.55f * u);
    for (int s = 0; s < 2; ++s) {
        const float sx = s == 0 ? -1.f : 1.f;
        const cv::Point2f sh = j.neck + cv::Point2f(sx * 0.55f * u, 0);
        j.elbow[s] = sh + dirOf(f.arms[s * 2]) * (0.9f * u);
        j.hand[s] = j.elbow[s] + dirOf(f.arms[s * 2 + 1]) * (0.85f * u);
        const cv::Point2f hip = j.pelvis + cv::Point2f(sx * 0.3f * u, 0);
        j.knee[s] = hip + dirOf(f.legs[s * 2]) * (1.1f * u * f.thigh[s]);
        j.foot[s] = j.knee[s] + dirOf(f.legs[s * 2 + 1]) * (1.1f * u);
    }
    return j;
}

Joints draw(cv::Mat& img, cv::Point2f ground, float u, const Figure& f, const cv::Scalar& armCol,
            const cv::Scalar& legCol, int th) {
    const cv::Scalar body = ui::col::WHITE;
    const Joints j = joints(ground, u, f);
    cv::circle(img, P(j.head), int(j.headR), body, th, cv::LINE_AA);
    cv::line(img, P(j.neck), P(j.pelvis), body, th, cv::LINE_AA);
    for (int s = 0; s < 2; ++s) {
        const float sx = s == 0 ? -1.f : 1.f;
        const cv::Point2f sh = j.neck + cv::Point2f(sx * 0.55f * u, 0);
        const cv::Point2f hip = j.pelvis + cv::Point2f(sx * 0.3f * u, 0);
        cv::line(img, P(j.neck), P(sh), body, th, cv::LINE_AA);
        cv::line(img, P(sh), P(j.elbow[s]), armCol, th + 1, cv::LINE_AA);
        cv::line(img, P(j.elbow[s]), P(j.hand[s]), armCol, th + 1, cv::LINE_AA);
        cv::circle(img, P(j.hand[s]), std::max(2, th + 1), armCol, -1, cv::LINE_AA);
        cv::line(img, P(j.pelvis), P(hip), body, th, cv::LINE_AA);
        cv::line(img, P(hip), P(j.knee[s]), legCol, th + 1, cv::LINE_AA);
        cv::line(img, P(j.knee[s]), P(j.foot[s]), legCol, th + 1, cv::LINE_AA);
    }
    return j;
}

void panel(cv::Mat& img, cv::Rect r, const Anim& a, float t, const cv::Scalar& accent, const std::string& title,
           const std::vector<std::string>& lines, const cv::Scalar& armCol, const cv::Scalar& legCol,
           const Props& front, const Props& back) {
    const float s = img.rows / 720.f;
    const int rad = int(14 * s);
    ui::panel(img, r, ui::col::PANEL, 0.88, rad);
    ui::roundRect(img, r, rad, accent, std::max(2, int(3 * s)));
    const int titleH = std::max(14, std::min(int(26 * s), r.height / 12));
    ui::textMid(img, title, {r.x + r.width / 2, r.y + titleH}, titleH, accent);
    // İzah sətirləri aşağıda
    const int lineH = std::max(11, std::min({int(19 * s), r.height / 16, r.width / 19}));  // dar paneldə kiçik
    std::vector<std::string> wrapped;
    for (const auto& l : lines)
        for (const auto& w : ui::wrap(l, lineH, r.width - int(24 * s), false)) wrapped.push_back(w);
    const int textTop = r.y + r.height - int(wrapped.size() * lineH * 1.35f) - int(8 * s);
    for (size_t i = 0; i < wrapped.size(); ++i)
        ui::textMid(img, wrapped[i], {r.x + r.width / 2, textTop + int((i + 0.6f) * lineH * 1.35f)}, lineH, ui::col::WHITE,
                    false);
    // Fiqur sahəsi: başlıqla mətn arasında
    const int top = r.y + titleH * 2, bottom = textTop - int(6 * s);
    const float u = std::max(4.f, (bottom - top) / 7.0f);  // qollar yuxarı / tullanma üçün də yer qalsın
    const cv::Point2f ground(r.x + r.width * 0.5f, bottom - 0.3f * u);
    cv::line(img, P(ground + cv::Point2f(-2.6f * u, 0)), P(ground + cv::Point2f(2.6f * u, 0)), {130, 130, 130},
             std::max(1, int(2 * s)), cv::LINE_AA);
    const Figure f = a.at(t);
    if (back) back(img, joints(ground, u, f), t);  // arxa plan: fiqurdan əvvəl
    const int th = std::max(2, int(u / 7));
    const Joints j = draw(img, ground, u, f, armCol, legCol, th);
    if (front) front(img, j, t);
}

}  // namespace ra::demo
