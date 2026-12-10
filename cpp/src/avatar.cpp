#include "avatar.hpp"

namespace ra::avatar {

namespace {

enum Head { HEAD_BERET, HEAD_BAND, HEAD_CROWN, HEAD_ANTENNA, HEAD_MASK, HEAD_EARS };

struct StyleDef {
    const char* name;
    cv::Scalar outfit;  // gövdə və qollar
    cv::Scalar accent;  // aksesuar
    cv::Scalar skin;
    int head;
};

const cv::Scalar SKIN(170, 140, 120);

const StyleDef DEFS[STYLE_COUNT] = {
    {"Bərə", {60, 60, 220}, {40, 40, 140}, SKIN, HEAD_BERET},
    {"Mavi", {190, 130, 60}, {140, 90, 40}, SKIN, HEAD_BAND},
    {"Qızıl", {70, 170, 240}, {0, 170, 230}, SKIN, HEAD_CROWN},
    {"Robot", {165, 165, 175}, {90, 90, 110}, {205, 205, 215}, HEAD_ANTENNA},
    {"Ninja", {70, 70, 70}, {50, 50, 190}, SKIN, HEAD_MASK},
    {"Panda", {255, 255, 255}, {50, 50, 50}, {255, 255, 255}, HEAD_EARS},
};

inline cv::Point2f midp(const Pose& p, int a, int b) { return (p.kp[a] + p.kp[b]) * 0.5f; }

// Yumru uclu qalın xətt
inline void capsule(cv::Mat& img, cv::Point2f a, cv::Point2f b, const cv::Scalar& c, int th) {
    if (dist(a, b) < 1.f) return;
    cv::line(img, P(a), P(b), c, th, cv::LINE_AA);
    cv::circle(img, P(a), th / 2, c, -1, cv::LINE_AA);
    cv::circle(img, P(b), th / 2, c, -1, cv::LINE_AA);
}

inline cv::Scalar dark(const cv::Scalar& c) { return {c[0] * 0.6f, c[1] * 0.6f, c[2] * 0.6f}; }

}  // namespace

const char* styleName(int s) { return DEFS[std::max(0, std::min(s, STYLE_COUNT - 1))].name; }

void draw(cv::Mat& img, const Pose& p, int style, float s) {
    (void)s;
    if (!p.valid) return;
    const float sw = (p.ok(L_SHOULDER) && p.ok(R_SHOULDER)) ? dist(p.kp[L_SHOULDER], p.kp[R_SHOULDER])
                                                            : 0.2f * img.rows;
    if (sw < 8.f) return;
    const StyleDef& d = DEFS[std::max(0, std::min(style, STYLE_COUNT - 1))];
    const bool hipsOk = p.ok(L_HIP) && p.ok(R_HIP);
    const cv::Point2f shm = midp(p, L_SHOULDER, R_SHOULDER);
    const cv::Point2f hip = hipsOk ? midp(p, L_HIP, R_HIP) : shm + cv::Point2f(0, 1.6f * sw);
    cv::Point2f headC;
    if (p.ok(L_EAR) && p.ok(R_EAR)) headC = midp(p, L_EAR, R_EAR);
    else if (p.ok(NOSE)) headC = p.kp[NOSE] + cv::Point2f(0, -0.42f * sw);
    else headC = shm + cv::Point2f(0, -0.95f * sw);
    const float headR = 0.36f * sw;
    const int th = std::max(3, int(0.32f * sw));
    const int lim = std::max(2, int(0.14f * sw));
    const int leg = std::max(2, int(0.18f * sw));

    // Kölgə
    float gy = hip.y + 1.1f * sw;
    if (p.ok(L_ANKLE)) gy = std::max(gy, p.kp[L_ANKLE].y);
    if (p.ok(R_ANKLE)) gy = std::max(gy, p.kp[R_ANKLE].y);
    gy = std::min(gy, float(img.rows) - 2.f);
    cv::ellipse(img, {P(shm).x, int(gy)}, {int(0.62f * sw), std::max(2, int(0.09f * sw))}, 0, 0, 360,
                cv::Scalar(0, 0, 0), -1, cv::LINE_AA);

    // Ayaqlar
    auto legDraw = [&](int hI, int kI, int aI) {
        if (!p.ok(hI) || !p.ok(kI)) return;
        capsule(img, p.kp[hI], p.kp[kI], d.outfit, leg);
        if (p.ok(aI)) {
            capsule(img, p.kp[kI], p.kp[aI], d.outfit, leg);
            cv::ellipse(img, P(p.kp[aI]), {leg, leg / 2}, 0, 0, 360, dark(d.outfit), -1, cv::LINE_AA);
        }
    };
    legDraw(L_HIP, L_KNEE, L_ANKLE);
    legDraw(R_HIP, R_KNEE, R_ANKLE);

    // Gövdə
    if (p.ok(L_SHOULDER) && p.ok(R_SHOULDER)) capsule(img, shm, hip, d.outfit, th);

    // Qollar
    auto armDraw = [&](int sI, int eI, int wI) {
        if (!p.ok(sI) || !p.ok(eI)) return;
        capsule(img, p.kp[sI], p.kp[eI], d.outfit, lim);
        if (p.ok(wI)) {
            capsule(img, p.kp[eI], p.kp[wI], d.outfit, lim);
            cv::circle(img, P(p.kp[wI]), lim / 2 + 2, d.skin, -1, cv::LINE_AA);
        }
    };
    armDraw(L_SHOULDER, L_ELBOW, L_WRIST);
    armDraw(R_SHOULDER, R_ELBOW, R_WRIST);

    // Baş + aksesuar + üz
    const int HX = P(headC).x, HY = P(headC).y;
    cv::circle(img, P(headC), std::max(3, int(headR)), d.skin, -1, cv::LINE_AA);
    switch (d.head) {
        case HEAD_BERET:  // bərə
            cv::ellipse(img, {HX, HY - int(0.58f * headR)}, {int(0.52f * headR), int(0.3f * headR)}, 0, 0, 180, d.accent,
                        -1, cv::LINE_AA);
            cv::rectangle(img, {HX - std::max(1, int(0.05f * headR)), HY - int(0.92f * headR),
                                std::max(2, int(0.1f * headR)), std::max(2, int(0.14f * headR))},
                          d.accent, -1, cv::LINE_AA);
            break;
        case HEAD_BAND:  // bant
            cv::line(img, {HX - int(0.34f * headR), HY - int(0.52f * headR)},
                     {HX + int(0.34f * headR), HY - int(0.52f * headR)}, d.accent, std::max(2, int(0.13f * headR)),
                     cv::LINE_AA);
            cv::circle(img, {HX + int(0.36f * headR), HY - int(0.52f * headR)}, std::max(2, int(0.09f * headR)), d.accent,
                       -1, cv::LINE_AA);
            break;
        case HEAD_CROWN: {  // tac
            const int ty = HY - int(0.62f * headR), by = HY - int(0.38f * headR);
            cv::rectangle(img, {HX - int(0.32f * headR), ty, int(0.64f * headR), by - ty}, d.accent, -1, cv::LINE_AA);
            for (int i = -1; i <= 1; ++i) {
                cv::Point pts[3] = {{HX + i * int(0.16f * headR) - int(0.07f * headR), ty},
                                    {HX + i * int(0.16f * headR), HY - int(0.84f * headR)},
                                    {HX + i * int(0.16f * headR) + int(0.07f * headR), ty}};
                cv::fillConvexPoly(img, pts, 3, d.accent, cv::LINE_AA);
            }
            break;
        }
        case HEAD_ANTENNA:  // robot antenası
            cv::line(img, {HX + int(0.12f * headR), HY - int(0.78f * headR)},
                     {HX + int(0.16f * headR), HY - int(1.25f * headR)}, d.accent, std::max(1, int(0.06f * headR)),
                     cv::LINE_AA);
            cv::circle(img, {HX + int(0.16f * headR), HY - int(1.3f * headR)}, std::max(2, int(0.1f * headR)),
                       cv::Scalar(60, 60, 255), -1, cv::LINE_AA);
            break;
        case HEAD_MASK:  // ninja maskası + bandana ucları
            cv::rectangle(img, {HX - int(0.36f * headR), HY - int(0.28f * headR), int(0.72f * headR),
                                std::max(2, int(0.3f * headR))},
                          d.accent, -1, cv::LINE_AA);
            cv::line(img, {HX - int(0.3f * headR), HY - int(0.62f * headR)},
                     {HX + int(0.3f * headR), HY - int(0.62f * headR)}, d.accent, std::max(2, int(0.11f * headR)),
                     cv::LINE_AA);
            cv::line(img, {HX - int(0.3f * headR), HY - int(0.62f * headR)},
                     {HX - int(0.52f * headR), HY - int(0.48f * headR)}, d.accent, std::max(1, int(0.07f * headR)),
                     cv::LINE_AA);
            break;
        case HEAD_EARS:  // panda qulaqları + göz ləkələri
            cv::circle(img, {HX - int(0.34f * headR), HY - int(0.6f * headR)}, std::max(2, int(0.16f * headR)), d.accent,
                       -1, cv::LINE_AA);
            cv::circle(img, {HX + int(0.34f * headR), HY - int(0.6f * headR)}, std::max(2, int(0.16f * headR)), d.accent,
                       -1, cv::LINE_AA);
            cv::ellipse(img, {HX - int(0.17f * headR), HY - int(0.18f * headR)},
                        {std::max(2, int(0.14f * headR)), std::max(1, int(0.1f * headR))}, 0, 0, 360, d.accent, -1,
                        cv::LINE_AA);
            cv::ellipse(img, {HX + int(0.17f * headR), HY - int(0.18f * headR)},
                        {std::max(2, int(0.14f * headR)), std::max(1, int(0.1f * headR))}, 0, 0, 360, d.accent, -1,
                        cv::LINE_AA);
            break;
    }
    const cv::Scalar eyeCol = (d.head == HEAD_MASK || d.head == HEAD_EARS) ? cv::Scalar(255, 255, 255)
                                                                          : cv::Scalar(30, 30, 30);
    if (d.head == HEAD_ANTENNA) {  // robot gözləri
        const int ew = std::max(2, int(0.16f * headR)), eh = std::max(2, int(0.12f * headR));
        cv::rectangle(img, {HX - int(0.26f * headR) - ew / 2, HY - int(0.2f * headR) - eh / 2, ew, eh}, eyeCol, -1,
                      cv::LINE_AA);
        cv::rectangle(img, {HX + int(0.26f * headR) - ew / 2, HY - int(0.2f * headR) - eh / 2, ew, eh}, eyeCol, -1,
                      cv::LINE_AA);
        cv::line(img, {HX - int(0.12f * headR), HY + int(0.26f * headR)}, {HX + int(0.12f * headR), HY + int(0.26f * headR)},
                 eyeCol, std::max(1, int(0.05f * headR)), cv::LINE_AA);
    } else {
        cv::circle(img, {HX - int(0.17f * headR), HY - int(0.18f * headR)}, std::max(1, int(0.07f * headR)), eyeCol, -1,
                   cv::LINE_AA);
        cv::circle(img, {HX + int(0.17f * headR), HY - int(0.18f * headR)}, std::max(1, int(0.07f * headR)), eyeCol, -1,
                   cv::LINE_AA);
        cv::ellipse(img, {HX, HY + int(0.24f * headR)},
                    {std::max(2, int(0.17f * headR)), std::max(1, int(0.1f * headR))}, 0, 10, 170, eyeCol,
                    std::max(1, int(0.045f * headR)), cv::LINE_AA);
    }
}

void icon(cv::Mat& img, cv::Point c, int r, int style) {
    const float u = r / 4.8f;
    Pose p;
    auto set = [&](int i, float x, float y) {
        p.kp[i] = cv::Point2f(c) + cv::Point2f(x * u, y * u);
        p.score[i] = 1.f;
    };
    set(NOSE, 0, -3.9f);
    set(L_EAR, -0.35f, -3.8f);
    set(R_EAR, 0.35f, -3.8f);
    set(L_SHOULDER, -0.9f, -3.0f);
    set(R_SHOULDER, 0.9f, -3.0f);
    set(L_ELBOW, -1.5f, -2.0f);
    set(R_ELBOW, 1.5f, -2.0f);
    set(L_WRIST, -1.6f, -1.0f);
    set(R_WRIST, 1.6f, -1.0f);
    set(L_HIP, -0.45f, -1.6f);
    set(R_HIP, 0.45f, -1.6f);
    set(L_KNEE, -0.5f, -0.6f);
    set(R_KNEE, 0.5f, -0.6f);
    set(L_ANKLE, -0.5f, 0.4f);
    set(R_ANKLE, 0.5f, 0.4f);
    p.valid = true;
    draw(img, p, style, 1.f);
}

void arena(cv::Mat& img, const cv::Scalar& accent, float t) {
    const int W = img.cols, H = img.rows;
    const float sc = H / 720.f;
    for (int y = 0; y < H; ++y) {  // gradyan göy
        const float k = float(y) / H;
        cv::Scalar c(int(64 + 48 * k + accent[0] * 0.05f * k), int(34 + 34 * k + accent[1] * 0.05f * k),
                     int(22 + 10 * k + accent[2] * 0.05f * k));
        cv::line(img, {0, y}, {W, y}, c, 1);
    }
    const int hy = int(0.62f * H);
    cv::line(img, {0, hy}, {W, hy}, cv::Scalar(120, 120, 140), std::max(1, int(2 * sc)));
    for (int i = -8; i <= 8; ++i) {  // perspektiv dikeylər
        const int x0 = int(W * 0.5f + i * W * 0.012f);
        const int x1 = int(W * 0.5f + i * W * 0.11f);
        cv::line(img, {x0, hy}, {x1, H}, cv::Scalar(60, 70, 90), std::max(1, int(1.5f * sc)), cv::LINE_AA);
    }
    for (int r = 0; r < 6; ++r) {  // üfqət xətlər
        const float k = std::pow(float(r + 1) / 6.f, 2.f);
        const int y = hy + int((H - hy) * k);
        cv::line(img, {0, y}, {W, y}, cv::Scalar(60, 70, 90), std::max(1, int(1.5f * sc)), cv::LINE_AA);
    }
    for (int i = 0; i < 24; ++i) {  // parıltılar
        const float a = i * 2.399963f;
        const float fx = std::fmod(std::fabs(std::sin(a) * 12.9898f), 1.f);
        const float fy = std::fmod(std::fabs(std::sin(a) * 78.233f), 1.f);
        if (fy > 0.9f) continue;
        const float tw = 0.5f + 0.5f * std::sin(t * 1.7f + i * 1.3f);
        cv::circle(img, {int(fx * W), int(fy * H * 0.62f)}, int(1 + 2 * tw), cv::Scalar(210, 210, 230), -1, cv::LINE_AA);
    }
}

}  // namespace ra::avatar
