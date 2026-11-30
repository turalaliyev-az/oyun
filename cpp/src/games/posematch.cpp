// Poza Ustası: ekranda göstərilən qol pozasını təkrarla və qısa müddət saxla.
// Hər qolun iki hissəsi (çiyin→dirsək, dirsək→bilək) hədəf istiqamətə uyğun olmalıdır.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 60.f;
constexpr float HOLD_TIME = 0.6f;  // pozanı nə qədər saxlamaq lazımdır (san)
constexpr float TOLERANCE = 30.f;  // bucaq fərqi (dərəcə)

// Bucaqlar dərəcə ilə, ekranda: 0 = sağa, 90 = yuxarı, 180 = sola, -90 = aşağı.
// "Sol" qol ekranın solundakı qoldur (güzgü görüntüsündə oyunçunun öz sol qolu).
struct TargetPose {
    const char* name;
    float lu, lf, ru, rf;  // sol çiyin→dirsək, sol dirsək→bilək, sağ ...
};

const TargetPose POSES[] = {
    {"Təyyarə", 180, 180, 0, 0},
    {"Qələbə", 135, 135, 45, 45},
    {"Pəhləvan", 180, 90, 0, 90},
    {"Robot", 180, -90, 0, -90},
    {"Əllər yuxarı", 90, 90, 90, 90},
    {"Sol əl yuxarı", 90, 90, -90, -90},
    {"Sağ əl yuxarı", -90, -90, 90, 90},
    {"Diaqonal", -135, -135, 45, 45},
    {"Əks diaqonal", 135, 135, -45, -45},
    {"Sol T, sağ yuxarı", 180, 180, 90, 90},
    {"Sağ T, sol yuxarı", 90, 90, 0, 0},
    {"Pinqvin", -135, -135, -45, -45},
};
constexpr int POSE_COUNT = int(sizeof(POSES) / sizeof(POSES[0]));

struct Segment {
    int a, b;
};
const Segment SEGS[4] = {{L_SHOULDER, L_ELBOW}, {L_ELBOW, L_WRIST}, {R_SHOULDER, R_ELBOW}, {R_ELBOW, R_WRIST}};

float angleDeg(cv::Point2f a, cv::Point2f b) { return std::atan2(-(b.y - a.y), b.x - a.x) * 180.f / PI; }
float angDiff(float a, float b) { return std::fabs(std::fmod(a - b + 540.f, 360.f) - 180.f); }
cv::Point2f dirOf(float deg) {
    float r = deg * PI / 180.f;
    return {std::cos(r), -std::sin(r)};
}
float targetAngle(const TargetPose& t, int seg) {
    const float a[4] = {t.lu, t.lf, t.ru, t.rf};
    return a[seg];
}

// Kiçik çöp adam: hədəf pozanın sxemi
void drawStickFigure(cv::Mat& img, cv::Point2f c, float u, const TargetPose& t, const cv::Scalar& armCol,
                     int th) {
    const cv::Scalar body = ui::col::WHITE;
    cv::Point2f neck = c + cv::Point2f(0, -1.0f * u), hip = c + cv::Point2f(0, 1.4f * u);
    cv::circle(img, P(neck + cv::Point2f(0, -0.55f * u)), int(0.4f * u), body, th, cv::LINE_AA);
    cv::line(img, P(neck), P(hip), body, th, cv::LINE_AA);
    cv::line(img, P(hip), P(hip + cv::Point2f(-0.5f * u, 1.3f * u)), body, th, cv::LINE_AA);
    cv::line(img, P(hip), P(hip + cv::Point2f(0.5f * u, 1.3f * u)), body, th, cv::LINE_AA);
    cv::Point2f ls = neck + cv::Point2f(-0.6f * u, 0), rs = neck + cv::Point2f(0.6f * u, 0);
    cv::line(img, P(ls), P(rs), body, th, cv::LINE_AA);
    for (int side = 0; side < 2; ++side) {
        cv::Point2f s = side == 0 ? ls : rs;
        cv::Point2f e = s + dirOf(targetAngle(t, side * 2)) * (1.0f * u);
        cv::Point2f w = e + dirOf(targetAngle(t, side * 2 + 1)) * (0.9f * u);
        cv::line(img, P(s), P(e), armCol, th + 1, cv::LINE_AA);
        cv::line(img, P(e), P(w), armCol, th + 1, cv::LINE_AA);
    }
}

class PoseGame : public Game {
public:
    const char* id() const override { return "poza"; }
    std::string title() const override { return "Poza Ustası"; }
    std::string hint() const override {
        return "Göstərilən pozanı təkrarla: qollarını işarələnən istiqamətə qaldır və saxla.";
    }
    cv::Scalar accent() const override { return {255, 200, 40}; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        drawStickFigure(img, cv::Point2f(c) + cv::Point2f(0, r * 0.1f), r * 0.38f, POSES[1], accent(),
                        std::max(2, r / 14));
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        timeLeft_ = ROUND_TIME;
        streak_ = 0;
        done_ = 0;
        hold_ = 0;
        cur_ = -1;
        segOk_.fill(false);
        segSeen_.fill(false);
        fx_.clear();
        fx_.setScale(sc_);
        nextPose();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);
        windowLeft_ -= dt;

        evaluate(in);
        bool all = std::all_of(segOk_.begin(), segOk_.end(), [](bool b) { return b; });
        hold_ = all ? hold_ + dt : std::max(0.f, hold_ - 2 * dt);

        cv::Point2f chest = chestPoint(in);
        if (hold_ >= HOLD_TIME) {
            int pts = 100 + int(std::max(0.f, windowLeft_) * 20);
            pts = pts * (10 + std::min(streak_, 5)) / 10;  // seriya bonusu
            score_ += pts;
            ++streak_;
            ++done_;
            fx_.popup(chest, "ƏLA! +" + std::to_string(pts), ui::col::GREEN, int(40 * sc_));
            for (int w : {L_WRIST, R_WRIST})
                if (in.pose.ok(w)) fx_.burst(in.pose.kp[w], ui::col::GREEN, 14);
            nextPose();
        } else if (windowLeft_ <= 0) {
            streak_ = 0;
            ++done_;
            fx_.popup(chest, "Vaxt bitdi", ui::col::RED, int(36 * sc_));
            nextPose();
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const Pose& p = in.pose;
        const float sw = in.shoulderWidth;
        const TargetPose& t = POSES[cur_];
        const bool shoulders = p.ok(L_SHOULDER) && p.ok(R_SHOULDER) && sw > 10;

        // Hədəf qolların "kölgəsi" oyunçunun öz çiyinlərindən çıxır
        if (shoulders && timeLeft_ > 0) {
            ui::translucent(img, 0.45, [&](cv::Mat& o) {
                for (int side = 0; side < 2; ++side) {
                    cv::Point2f s = p.kp[side == 0 ? L_SHOULDER : R_SHOULDER];
                    cv::Point2f e = s + dirOf(targetAngle(t, side * 2)) * (0.95f * sw);
                    cv::Point2f w = e + dirOf(targetAngle(t, side * 2 + 1)) * (0.85f * sw);
                    int th = std::max(4, int(18 * sc_));
                    cv::line(o, P(s), P(e), ui::col::WHITE, th, cv::LINE_AA);
                    cv::line(o, P(e), P(w), ui::col::WHITE, th, cv::LINE_AA);
                    cv::circle(o, P(w), th, ui::col::WHITE, -1, cv::LINE_AA);
                }
            });
        }
        // Oyunçunun qolları: uyğun hissə yaşıl, uyğun olmayan qırmızı
        for (int k = 0; k < 4; ++k) {
            if (!segSeen_[k]) continue;
            cv::Scalar c = segOk_[k] ? cv::Scalar(80, 220, 80) : cv::Scalar(60, 80, 255);
            cv::line(img, P(p.kp[SEGS[k].a]), P(p.kp[SEGS[k].b]), c, std::max(3, int(8 * sc_)), cv::LINE_AA);
            cv::circle(img, P(p.kp[SEGS[k].b]), std::max(3, int(7 * sc_)), c, -1, cv::LINE_AA);
        }
        // Saxlama göstəricisi sinədə
        if (shoulders && hold_ > 0) {
            ui::ring(img, P(chestPoint(in)), int(0.45f * sw), hold_ / HOLD_TIME, ui::col::GREEN,
                     std::max(3, int(8 * sc_)));
        }
        drawCard(img);
        fx_.draw(img);
        if (!shoulders && p.valid)
            ui::textMid(img, "Çiyinlərin görünsün – bir az geri çəkil", {W_ / 2, int(H_ * 0.84f)}, int(26 * sc_),
                        ui::col::YELLOW);

        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"SERİYA: x" + std::to_string(streak_), ui::col::YELLOW},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

private:
    void nextPose() {
        int n;
        do n = rndi(0, POSE_COUNT - 1);
        while (n == cur_);
        cur_ = n;
        window_ = windowLeft_ = std::max(3.5f, 7.f - 0.3f * done_);
        hold_ = 0;
    }

    void evaluate(const Input& in) {
        const Pose& p = in.pose;
        for (int k = 0; k < 4; ++k) {
            segSeen_[k] = p.ok(SEGS[k].a) && p.ok(SEGS[k].b);
            segOk_[k] = segSeen_[k] &&
                        angDiff(angleDeg(p.kp[SEGS[k].a], p.kp[SEGS[k].b]), targetAngle(POSES[cur_], k)) <= TOLERANCE;
        }
    }

    cv::Point2f chestPoint(const Input& in) const {
        const Pose& p = in.pose;
        if (p.ok(L_SHOULDER) && p.ok(R_SHOULDER))
            return (p.kp[L_SHOULDER] + p.kp[R_SHOULDER]) * 0.5f + cv::Point2f(0, 0.7f * in.shoulderWidth);
        return {W_ * 0.5f, H_ * 0.5f};
    }

    // Sağ yuxarıda hədəf poza kartı + qalan vaxt zolağı
    void drawCard(cv::Mat& img) const {
        const int cw = int(0.23f * W_), ch = int(0.40f * H_);
        const int m = int(16 * sc_);
        cv::Rect r(W_ - cw - m, ui::hudHeight(img) + m, cw, ch);
        ui::panel(img, r, ui::col::PANEL, 0.8, int(16 * sc_));
        ui::roundRect(img, r, int(16 * sc_), accent(), std::max(2, int(3 * sc_)));
        ui::textMid(img, "Hədəf poza", {r.x + cw / 2, r.y + int(22 * sc_)}, int(18 * sc_), ui::col::GREY, false);
        // Uzun adlar kartın içinə sığsın deyə şrifti kiçilt
        int nh = int(26 * sc_);
        while (nh > 12 && ui::textSize(POSES[cur_].name, nh).width > cw - 2 * m) nh -= 2;
        ui::textMid(img, POSES[cur_].name, {r.x + cw / 2, r.y + int(52 * sc_)}, nh, ui::col::WHITE);
        // Fiqur: başdan (qollar yuxarı olanda ~2.9u) ayağa (~2.7u) qədər adın altına və zolağın üstünə sığır
        float u = ch * 0.10f;
        drawStickFigure(img, {r.x + cw * 0.5f, r.y + ch * 0.60f}, u, POSES[cur_], accent(), std::max(2, int(4 * sc_)));
        // Vaxt zolağı
        float k = clampf(windowLeft_ / window_, 0.f, 1.f);
        cv::Rect bar(r.x + m, r.y + ch - int(22 * sc_), cw - 2 * m, int(10 * sc_));
        cv::rectangle(img, bar, {80, 80, 80}, -1);
        cv::Scalar bc = k > 0.5f ? cv::Scalar(80, 220, 80) : (k > 0.25f ? ui::col::YELLOW : ui::col::RED);
        cv::rectangle(img, cv::Rect(bar.x, bar.y, int(bar.width * k), bar.height), bc, -1);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, streak_ = 0, done_ = 0, cur_ = 0;
    float timeLeft_ = ROUND_TIME, window_ = 7, windowLeft_ = 7, hold_ = 0;
    std::array<bool, 4> segOk_{}, segSeen_{};
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makePoseGame() { return std::make_unique<PoseGame>(); }

}  // namespace ra
