// Plank Taymeri: plank vəziyyətində nə qədər dayana bilərsən? (maksimum 90 saniyə)
// Vəziyyət pozulanda vaxt dayanır; 4 saniyə ərzində düzəlməsən oyun bitir.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float MAX_TIME = 90.f;

class PlankGame : public Game {
public:
    const char* id() const override { return "plank"; }
    std::string title() const override { return "Plank Taymeri"; }
    std::string hint() const override {
        return "Plank pozasını saxla: bədən düz olmalıdır (çiyin-omba-topuq bir xəttdə). Nə qədər uzun, o qədər yaxşı.";
    }
    cv::Scalar accent() const override { return {90, 200, 255}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        static const demo::Anim A = [] {
            demo::Figure f = demo::withArms(demo::stand(), -150, -160, -30, -40);
            return demo::Anim().key(demo::stand(), 0.4f, 0.2f).key(f, 0.4f, 0.2f);
        }();
        demo::panel(img, r, A, t, accent(), "Necə edilir?",
                    {"Dirsəklər yerdə, bədən düz", "Ombanı qaldırma, belini əymə — nə qədər uzun, o qədər yaxşı"},
                    accent(), accent());
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const cv::Scalar col = accent();
        cv::circle(img, c + cv::Point(0, -r / 2), r / 3, col, std::max(2, r / 12), cv::LINE_AA);
        cv::line(img, {c.x - r, c.y - r / 2}, {c.x + r, c.y - r / 2}, col, std::max(2, r / 8), cv::LINE_AA);
        cv::line(img, {c.x - r, c.y - r / 2}, {c.x - r, c.y + r / 2}, col, std::max(2, r / 8), cv::LINE_AA);
        cv::line(img, {c.x + r, c.y - r / 2}, {c.x + r, c.y + r / 2}, col, std::max(2, r / 8), cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        holdT_ = 0;
        outT_ = 0;
        inPos_ = false;
        finished_ = false;
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        if (finished_) return;
        const Pose& p = in.pose;
        if (inPosition(p, in)) {
            inPos_ = true;
            holdT_ += dt;
            outT_ = std::max(0.f, outT_ - dt * 2.f);
        } else {
            outT_ += dt;
        }
        if (holdT_ >= MAX_TIME || outT_ > 4.f) finished_ = true;
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        const int cx = W_ / 2;
        const int secs = int(holdT_);
        const int dec = int(holdT_ * 10) % 10;
        ui::textMid(img, cv::format("%d.%d s", secs, dec), {cx, int(0.24f * H_)}, int(100 * s), ui::col::WHITE);
        cv::Rect bar(int(0.3f * W_), int(0.34f * H_), int(0.4f * W_), int(14 * s));
        cv::rectangle(img, bar, {70, 70, 70}, -1);
        cv::rectangle(img, cv::Rect(bar.x, bar.y, int(bar.width * clampf(holdT_ / MAX_TIME, 0.f, 1.f)), bar.height),
                      accent(), -1);
        if (inPos_) {
            ui::textMid(img, "VƏZİYYƏT: DÜZ", {cx, int(0.42f * H_)}, int(34 * s), ui::col::GREEN);
        } else {
            const bool blink = int(outT_ * 4) % 2 == 0;
            ui::textMid(img, "POZULDUN — DÜZƏL!", {cx, int(0.42f * H_)}, int(34 * s), blink ? ui::col::RED : ui::col::YELLOW);
            ui::textMid(img, cv::format("Qalan şans: %.1f s", std::max(0.f, 4.f - outT_)), {cx, int(0.50f * H_)},
                        int(24 * s), ui::col::GREY, false);
        }
        // Bədən xətti: çiyin-omba-topuq
        const Pose& p = in.pose;
        const cv::Scalar col = inPos_ ? ui::col::GREEN : ui::col::RED;
        const int lines[][3] = {{L_SHOULDER, L_HIP, L_ANKLE}, {R_SHOULDER, R_HIP, R_ANKLE}};
        for (const auto& l : lines)
            if (p.ok(l[0]) && p.ok(l[1]) && p.ok(l[2])) {
                cv::line(img, P(p.kp[l[0]]), P(p.kp[l[1]]), col, std::max(2, int(5 * s)), cv::LINE_AA);
                cv::line(img, P(p.kp[l[1]]), P(p.kp[l[2]]), col, std::max(2, int(5 * s)), cv::LINE_AA);
            }
        if (p.valid && !sport::legsVisible(p)) sport::legsHint(img);
        fx_.draw(img);
        ui::hud(img, {{"MÜDDƏT: " + cv::format("%d.%d s", secs, dec), ui::col::WHITE},
                      {inPos_ ? "VƏZİYYƏT: DÜZ" : "VƏZİYYƏT: POZULDU", inPos_ ? ui::col::GREEN : ui::col::RED},
                      {"HƏDD: 90s", ui::col::GREY}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return int(holdT_); }

    std::string scoreName() const override { return "Müddət"; }
    std::string formatScore(int s) const override { return std::to_string(s) + " s"; }

    std::string resultNote() const override {
        return "Plankda müddət saniyə ilə ölçülür və rekord kimi saxlanır. Düz forma: çiyin, omba və topuq "
               "bir xəttdə olmalıdır — ombanı qaldırmaq və ya beli əymək vəziyyəti pozur.";
    }

private:
    bool inPosition(const Pose& p, const Input& in) const {
        if (!p.valid) return false;
        const float sw = in.shoulderWidth > 0 ? in.shoulderWidth : 0.2f * H_;
        const int sh[2] = {L_SHOULDER, R_SHOULDER}, hip[2] = {L_HIP, R_HIP}, ank[2] = {L_ANKLE, R_ANKLE};
        for (int i = 0; i < 2; ++i) {
            if (!p.ok(sh[i]) || !p.ok(hip[i]) || !p.ok(ank[i])) continue;
            const float d = distToSegment(p.kp[hip[i]], p.kp[sh[i]], p.kp[ank[i]]);
            if (d < 0.30f * sw) return true;
        }
        return false;
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    float holdT_ = 0, outT_ = 0;
    bool inPos_ = false, finished_ = false;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makePlankGame() { return std::make_unique<PlankGame>(); }

}  // namespace ra
