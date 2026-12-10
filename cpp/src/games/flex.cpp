// Əyilmə Testi: ayaq üstə irəli əyil, əllərini mümkün qədər aşağı sal.
// Dərinlik sm ilə ölçülür (çiyin eni ~40 sm etalon kimi). 3 cəhd, ən yaxşısı saxlanır.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr int ATTEMPTS = 3;
constexpr float ATTEMPT_TIME = 4.5f;

class FlexGame : public Game {
public:
    const char* id() const override { return "eyilme"; }
    std::string title() const override { return "Əyilmə Testi"; }
    std::string hint() const override {
        return "Ayaq üstə dur, dizlərini bükmədən irəli əyil: əllərin nə qədər aşağı enə bilsin?";
    }
    cv::Scalar accent() const override { return {255, 220, 100}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        static const demo::Anim A = [] {
            demo::Figure f = demo::withArms(demo::stand(), -180, -180, 0, 0);
            f.drop = 0.75f;
            return demo::Anim().key(demo::stand(), 0.4f, 0.2f).key(f, 0.4f, 0.2f);
        }();
        demo::panel(img, r, A, t, accent(), "Necə edilir?",
                    {"Ayaq üstə dur, dizlər düz", "İrəli əyil, əllərini mümkün qədər aşağı sal"}, accent(), accent());
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const cv::Scalar col = accent();
        cv::circle(img, c + cv::Point(0, -r), r / 3, col, std::max(2, r / 12), cv::LINE_AA);
        cv::line(img, c + cv::Point(0, -r / 2), c + cv::Point(0, r / 2), col, std::max(2, r / 8), cv::LINE_AA);
        cv::line(img, {c.x, c.y - r / 2}, {c.x - r, c.y + r}, col, std::max(2, r / 8), cv::LINE_AA);
        cv::line(img, {c.x, c.y - r / 2}, {c.x + r, c.y + r}, col, std::max(2, r / 8), cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        best_ = -1000.f;
        attempt_ = 0;
        live_ = -1000.f;
        go(TRY);
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        if (phase_ == TRY) {
            if (phaseT_ > ATTEMPT_TIME) {
                commit();
            } else {
                live_ = measure(in);
            }
        } else if (phase_ == WAIT) {
            if (phaseT_ > 1.6f) {
                ++attempt_;
                if (attempt_ >= ATTEMPTS)
                    finished_ = true;
                else
                    go(TRY);
            }
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        const int cx = W_ / 2;
        ui::textMid(img, cv::format("Cəhd %d/%d", std::min(attempt_ + 1, ATTEMPTS), ATTEMPTS), {cx, int(0.16f * H_)},
                    int(26 * s), ui::col::GREY);
        const float cm = live_;
        if (cm > -999.f) {
            ui::textMid(img, cv::format("%d sm", int(std::round(cm))), {cx, int(0.24f * H_)}, int(80 * s),
                        cm >= 0 ? ui::col::GREEN : ui::col::YELLOW);
        } else {
            ui::textMid(img, "İrəli əyil...", {cx, int(0.24f * H_)}, int(44 * s), ui::col::YELLOW);
        }
        // Şkala: -20 sm ... +40 sm, 0 = topuq səviyyəsi
        cv::Rect bar(int(0.2f * W_), int(0.38f * H_), int(0.6f * W_), int(22 * s));
        cv::rectangle(img, bar, {70, 70, 70}, -1);
        const float frac = clampf((cm + 20.f) / 60.f, 0.f, 1.f);
        cv::rectangle(img, cv::Rect(bar.x, bar.y, int(bar.width * frac), bar.height), accent(), -1);
        const int zeroX = bar.x + int(bar.width * (20.f / 60.f));
        cv::line(img, {zeroX, bar.y - int(6 * s)}, {zeroX, bar.y + bar.height + int(6 * s)}, ui::col::WHITE,
                 std::max(2, int(3 * s)), cv::LINE_AA);
        ui::textMid(img, "0 = topuq", {zeroX, bar.y + bar.height + int(20 * s)}, int(15 * s), ui::col::GREY, false);
        if (best_ > -999.f)
            ui::textMid(img, "Ən yaxşı: " + cv::format("%d sm", int(std::round(best_))), {cx, int(0.52f * H_)},
                        int(28 * s), ui::col::GOLD);
        if (phase_ == WAIT)
            ui::textMid(img, cv::format("Cəhd nəticəsi: %d sm", int(std::round(live_))), {cx, int(0.60f * H_)},
                        int(28 * s), ui::col::GREEN);
        if (in.pose.valid && !sport::legsVisible(in.pose)) sport::legsHint(img);
        fx_.draw(img);
        const std::string bestText = best_ > -999.f ? cv::format("%d sm", int(std::round(best_))) : std::string("—");
        ui::hud(img, {{"ƏN YAXŞI: " + bestText, ui::col::WHITE},
                      {cv::format("CƏHD: %d/%d", std::min(attempt_ + 1, ATTEMPTS), ATTEMPTS), accent()},
                      {phase_ == TRY
                           ? "VAXT: " + std::to_string(int(std::ceil(std::max(0.f, ATTEMPT_TIME - phaseT_)))) + "s"
                           : "VAXT: —",
                       ui::col::GREEN}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return std::max(0, int(std::round(best_))); }

    std::string scoreName() const override { return "Dərinlik"; }
    std::string formatScore(int s) const override { return std::to_string(s) + " sm"; }

    std::string resultNote() const override {
        return "Əllərin topuq səviyyəsindən nə qədər aşağı endiyi sm ilə ölçülür (çiyin eni ~40 sm etalon). "
               "Nəticələri eyni məsafədən və eyni kompüterdə müqayisə et.";
    }

private:
    enum Phase { TRY, WAIT };

    void go(Phase ph) {
        phase_ = ph;
        phaseT_ = 0;
    }

    float measure(const Input& in) const {
        const Pose& p = in.pose;
        if ((!p.ok(L_ANKLE) && !p.ok(R_ANKLE)) || (!p.ok(L_WRIST) && !p.ok(R_WRIST))) return -1000.f;
        const float sw = in.shoulderWidth > 0 ? in.shoulderWidth : 0.2f * H_;
        float ankleY = 0;
        int n = 0;
        if (p.ok(L_ANKLE)) {
            ankleY += p.kp[L_ANKLE].y;
            ++n;
        }
        if (p.ok(R_ANKLE)) {
            ankleY += p.kp[R_ANKLE].y;
            ++n;
        }
        ankleY /= float(n);
        float best = -1000.f;
        if (p.ok(L_WRIST)) best = std::max(best, (ankleY - p.kp[L_WRIST].y) / sw * 40.f);
        if (p.ok(R_WRIST)) best = std::max(best, (ankleY - p.kp[R_WRIST].y) / sw * 40.f);
        return best;
    }

    void commit() {
        if (live_ > best_) best_ = live_;
        fx_.popup({W_ * 0.5f, H_ * 0.3f}, cv::format("Cəhd: %d sm", int(std::round(live_))), ui::col::GREEN,
                  int(30 * sc_));
        go(WAIT);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    float best_ = -1000.f, live_ = -1000.f, phaseT_ = 0;
    int attempt_ = 0;
    bool finished_ = false;
    Phase phase_ = TRY;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeFlexGame() { return std::make_unique<FlexGame>(); }

}  // namespace ra

