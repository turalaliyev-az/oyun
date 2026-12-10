// Push-up Sayğacı: 30 saniyədə nə qədər təkan çəkə bilərsən?
// Təkan: bədən düz (çiyinlər-omba eyni hündürlükdə), dirsəklər bükülür (aşağı) və açılır (yuxarı).
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 30.f;

float elbowAngle(const Pose& p, int sh, int el, int wr) {
    const cv::Point2f a = p.kp[sh] - p.kp[el], b = p.kp[wr] - p.kp[el];
    const float c = a.dot(b) / std::max(1e-3f, len(a) * len(b));
    return std::acos(clampf(c, -1.f, 1.f)) * 180.f / PI;
}

class PushupGame : public Game {
public:
    const char* id() const override { return "pushup"; }
    std::string title() const override { return "Push-up Sayğacı"; }
    std::string hint() const override {
        return "30 saniyə: bədənin düz, dirsəkləri büküb tam qaldır. Hər tam təkan 10 xal.";
    }
    cv::Scalar accent() const override { return {120, 230, 120}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        static const demo::Anim A = [] {
            demo::Figure down = demo::withArms(demo::stand(), -180, -180, 0, 0);
            down.drop = 0.75f;
            return demo::Anim().key(demo::stand(), 0.4f, 0.2f).key(down, 0.4f, 0.2f);
        }();
        demo::panel(img, r, A, t, accent(), "Necə edilir?",
                    {"Əllər çiyin altında, bədən düz", "Dirsəkləri bük: aşağı en, sonra tam qalx"}, accent(), accent());
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const cv::Scalar col = accent();
        cv::circle(img, c + cv::Point(0, -r), r / 3, col, std::max(2, r / 12), cv::LINE_AA);
        cv::line(img, c + cv::Point(-r, r / 2), c + cv::Point(r, r / 2), col, std::max(2, r / 8), cv::LINE_AA);
        cv::line(img, c + cv::Point(-r, r / 2), c + cv::Point(-r, r), col, std::max(2, r / 8), cv::LINE_AA);
        cv::line(img, c + cv::Point(r, r / 2), c + cv::Point(r, r), col, std::max(2, r / 8), cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        reps_ = 0;
        timeLeft_ = ROUND_TIME;
        down_ = false;
        depth_ = 0;
        cue_ = "Aşağı en";
        cueColor_ = ui::col::WHITE;
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);

        const Pose& p = in.pose;
        const float sw = in.shoulderWidth;
        if (!p.valid || sw < 10) {
            setCue("Kameranın qarşısına keç", ui::col::WHITE);
            return;
        }
        if (!p.ok(L_SHOULDER) || !p.ok(R_SHOULDER) || !p.ok(L_HIP) || !p.ok(R_HIP)) {
            setCue("Çiyinlər və omba görünsün", ui::col::YELLOW);
            return;
        }
        const float shY = 0.5f * (p.kp[L_SHOULDER].y + p.kp[R_SHOULDER].y);
        const float hipY = 0.5f * (p.kp[L_HIP].y + p.kp[R_HIP].y);
        if (std::fabs(shY - hipY) > 0.5f * sw) {
            setCue("Bədənini düz saxla!", ui::col::YELLOW);
            down_ = false;
            return;
        }
        float a = 181.f;
        bool any = false;
        const int sh[2] = {L_SHOULDER, R_SHOULDER}, el[2] = {L_ELBOW, R_ELBOW}, wr[2] = {L_WRIST, R_WRIST};
        for (int i = 0; i < 2; ++i) {
            if (!p.ok(sh[i]) || !p.ok(el[i]) || !p.ok(wr[i])) continue;
            a = std::min(a, elbowAngle(p, sh[i], el[i], wr[i]));
            any = true;
        }
        if (!any) {
            setCue("Qolların görünsün", ui::col::YELLOW);
            return;
        }
        depth_ = clampf((160.f - a) / 60.f, 0.f, 1.f);
        if (!down_ && a < 100.f) {
            down_ = true;
            setCue("İndi qalx!", ui::col::GREEN);
        } else if (down_ && a > 150.f) {
            down_ = false;
            ++reps_;
            score_ += 10;
            setCue("Əla! Yenə aşağı", ui::col::GREEN);
            fx_.popup({W_ * 0.66f, H_ * 0.25f}, "+10", accent(), int(40 * sc_));
            fx_.burst({W_ * 0.5f, H_ * 0.4f}, accent(), 12);
        } else if (!down_ && cue_ == "Əla! Yenə aşağı" && a > 130.f) {
            setCue("Aşağı en", ui::col::WHITE);
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        const int cx = W_ / 2;
        ui::textMid(img, cv::format("%d", reps_), {cx, int(0.22f * H_)}, int(110 * s), ui::col::WHITE);
        ui::textMid(img, "təkan", {cx, int(0.32f * H_)}, int(28 * s), ui::col::GREY, false);
        cv::Rect bar(int(0.3f * W_), int(0.38f * H_), int(0.4f * W_), int(14 * s));
        cv::rectangle(img, bar, {70, 70, 70}, -1);
        cv::rectangle(img, cv::Rect(bar.x, bar.y, int(bar.width * depth_), bar.height), accent(), -1);
        ui::textMid(img, cue_, {cx, int(0.47f * H_)}, int(30 * s), cueColor_);
        const Pose& p = in.pose;
        const cv::Scalar col = down_ ? ui::col::GREEN : accent();
        static const int BONES[][2] = {{L_SHOULDER, L_ELBOW}, {L_ELBOW, L_WRIST}, {R_SHOULDER, R_ELBOW},
                                       {R_ELBOW, R_WRIST},  {L_SHOULDER, R_SHOULDER}, {L_SHOULDER, L_HIP},
                                       {R_SHOULDER, R_HIP}, {L_HIP, R_HIP}};
        for (const auto& b : BONES)
            if (p.ok(b[0]) && p.ok(b[1]))
                cv::line(img, P(p.kp[b[0]]), P(p.kp[b[1]]), col, std::max(2, int(5 * s)), cv::LINE_AA);
        if (p.valid && (!p.ok(L_HIP) || !p.ok(R_HIP))) sport::legsHint(img);
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"TƏKAN: " + std::to_string(reps_), accent()},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("30 saniyədə %d təkan. Düzgün forma: bədən düz, dirsək bükülür, tam qalxma sayılır. "
                          "Hər təkan 10 xal.",
                          reps_);
    }

private:
    void setCue(const char* c, const cv::Scalar& col) {
        cue_ = c;
        cueColor_ = col;
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, reps_ = 0;
    float timeLeft_ = ROUND_TIME, depth_ = 0;
    bool down_ = false;
    std::string cue_;
    cv::Scalar cueColor_ = ui::col::WHITE;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makePushupGame() { return std::make_unique<PushupGame>(); }

}  // namespace ra

