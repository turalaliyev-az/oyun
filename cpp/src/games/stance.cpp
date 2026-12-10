// Tarazlıq testi: əvvəl sağ ayaq üstə dur (sol ayağı qaldır), sonra sol ayaq üstə. Hər ayaqda
// 30 saniyəyə qədər vaxt ölçülür; qaldırılan ayaq yerə dəyəndə (0.3 san-dan çox) vaxt dayanır.
// Ayağın qalxması: o ayağın topuğu digərindən ~7 sm yuxarıdadır.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

namespace ra {
namespace {

constexpr float STANCE_MAX = 30.f;

class StanceGame : public Game {
public:
    const char* id() const override { return "tarazliq"; }
    std::string title() const override { return "Tarazlıq testi"; }
    std::string hint() const override { return "Bir ayaq üstə dur: əvvəl sağ, sonra sol. Hər birində 30 saniyəyə qədər."; }
    cv::Scalar accent() const override { return {200, 140, 255}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override { drawDemoRound(img, r, t, 0); }
    std::string scoreName() const override { return "Cəmi"; }
    std::string formatScore(int s) const override { return s > 0 ? cv::format("%d san", s) : "—"; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        drawOneLeg(img, cv::Point2f(c), 0.42f * r, 1, accent(), std::max(1, r / 14));
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        round_ = 0;
        times_[0] = times_[1] = 0;
        done_ = false;
        fx_.clear();
        fx_.setScale(sc_);
        go(Phase::WAIT_LIFT);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        state_ = footState(in);
        // Raund 0: sağ ayaq üstə → SOL ayaq qalxmalıdır (lifted = 0); raund 1: əksinə
        const int want = round_ == 0 ? 0 : 1;
        switch (phase_) {
            case Phase::WAIT_LIFT:
                liftT_ = state_ == want ? liftT_ + dt : 0.f;
                if (liftT_ > 0.3f) {
                    holdT_ = downT_ = 0;
                    go(Phase::HOLD);
                }
                break;
            case Phase::HOLD:
                holdT_ += dt;
                downT_ = state_ == want ? 0.f : downT_ + dt;
                if (downT_ > 0.3f || holdT_ >= STANCE_MAX) {
                    times_[round_] = std::min(STANCE_MAX, holdT_ - (holdT_ >= STANCE_MAX ? 0.f : downT_));
                    fx_.popup({W_ * 0.5f, H_ * 0.5f}, cv::format("%.1f san", times_[round_]), accent(), int(44 * sc_));
                    go(Phase::ROUND_END);
                }
                break;
            case Phase::ROUND_END:
                if (phaseT_ > 2.2f) {
                    if (++round_ >= 2) done_ = true;
                    else go(Phase::WAIT_LIFT);
                }
                break;
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        const int cx = W_ / 2, ty = ui::hudHeight(img) + int(36 * s);
        const int r = std::min(round_, 1);
        const char* title = r == 0 ? "Sağ ayaq üstə dur — sol ayağını qaldır" : "Sol ayaq üstə dur — sağ ayağını qaldır";
        // Solda nümunə: bu raundda hansı ayağın qalxdığını göstərir
        drawDemoRound(img, cv::Rect(int(16 * sc_), ui::hudHeight(img) + int(16 * sc_), int(0.24f * W_), int(0.5f * H_)), phaseT_, r);
        const cv::Point ring(cx, int(0.45f * H_));
        const int rr = int(0.13f * H_);
        switch (phase_) {
            case Phase::WAIT_LIFT:
                ui::textMid(img, title, {cx, ty}, int(28 * s), ui::col::YELLOW);
                if (state_ == 1 - (r == 0 ? 0 : 1))
                    ui::textMid(img, "O biri ayağı qaldır!", {cx, ty + int(36 * s)}, int(22 * s), ui::col::RED);
                break;
            case Phase::HOLD:
                ui::textMid(img, title, {cx, ty}, int(24 * s), ui::col::GREY, false);
                cv::circle(img, ring, rr, {70, 70, 70}, std::max(4, int(12 * s)), cv::LINE_AA);
                ui::ring(img, ring, rr, holdT_ / STANCE_MAX, accent(), std::max(4, int(12 * s)));
                ui::textMid(img, cv::format("%.1f", holdT_), ring, int(64 * s), ui::col::WHITE);
                if (downT_ > 0) ui::textMid(img, "Ayaq yerə dəydi!", {cx, ring.y + rr + int(40 * s)}, int(24 * s), ui::col::RED);
                break;
            case Phase::ROUND_END:
                ui::textMid(img, round_ == 0 ? "Sağ ayaq hazırdır. İndi sol ayaq." : "Hazırdır!", {cx, ty}, int(28 * s),
                            ui::col::GREEN);
                break;
        }
        if (in.pose.valid && (!in.pose.ok(L_ANKLE) || !in.pose.ok(R_ANKLE))) sport::legsHint(img);
        fx_.draw(img);
        ui::hud(img, {{cv::format("SAĞ AYAQ: %.1f san", times_[0]), round_ == 0 ? accent() : ui::col::WHITE},
                      {cv::format("SOL AYAQ: %.1f san", times_[1]), round_ == 1 ? accent() : ui::col::WHITE},
                      {cv::format("CƏMİ: %.0f san", times_[0] + times_[1]), ui::col::GREEN}});
    }

    bool finished() const override { return done_; }
    int score() const override { return int(times_[0] + times_[1] + 0.5f); }

    std::string resultNote() const override {
        std::string s = cv::format("Sağ ayaq %.1f san, sol ayaq %.1f san (hər biri ən çox 30). 30 saniyə dura bilmək "
                                   "yaxşı tarazlıq sayılır.",
                                   times_[0], times_[1]);
        if (std::fabs(times_[0] - times_[1]) > 5)
            s += cv::format(" %s ayaq zəifdir — ona əlavə məşq et.", times_[0] < times_[1] ? "Sağ" : "Sol");
        return s + " Daha çətin variant: gözlərini yum.";
    }

private:
    enum class Phase { WAIT_LIFT, HOLD, ROUND_END };

    // round 0: sağ ayaq üstə (sol ayaq qalxır), round 1: sol ayaq üstə
    void drawDemoRound(cv::Mat& img, cv::Rect r, float t, int round) const {
        using namespace demo;
        static const Anim A[2] = {[] {
                                      // "Leylək duruşu": qaldırılan ayağın pəncəsi o biri dizə yaxın
                                      const Figure armsOut = withArms(stand(), 180, 180, 0, 0);
                                      Figure up = armsOut, sway = withArms(stand(), 172, 172, -8, -8);
                                      up.thigh[0] = sway.thigh[0] = 0.75f;
                                      up.legs[0] = sway.legs[0] = -125;
                                      up.legs[1] = sway.legs[1] = -20;
                                      return Anim().key(armsOut, 0.5f, 0.4f).key(up, 0.6f, 0.5f).key(sway, 0.6f, 0.5f);
                                  }(),
                                  [] {
                                      const Figure armsOut = withArms(stand(), 180, 180, 0, 0);
                                      Figure up = armsOut, sway = withArms(stand(), 188, 188, 8, 8);
                                      up.thigh[1] = sway.thigh[1] = 0.75f;
                                      up.legs[2] = sway.legs[2] = -55;
                                      up.legs[3] = sway.legs[3] = -160;
                                      return Anim().key(armsOut, 0.5f, 0.4f).key(up, 0.6f, 0.5f).key(sway, 0.6f, 0.5f);
                                  }()};
        panel(img, r, A[round], t, accent(), "Necə edilir?",
              {round == 0 ? "Sağ ayaq üstə dur, sol ayağını qaldır" : "Sol ayaq üstə dur, sağ ayağını qaldır",
               "Qollarını yana aç — 30 saniyəyə qədər dur"},
              ui::col::WHITE, accent());
    }

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
        liftT_ = 0;
    }

    // Hansı ayaq qalxıb: 0 = sol, 1 = sağ, -1 = heç biri / görünmür
    static int footState(const Input& in) {
        const Pose& p = in.pose;
        if (!p.ok(L_ANKLE) || !p.ok(R_ANKLE) || !p.ok(L_SHOULDER) || !p.ok(R_SHOULDER)) return -1;
        const float lowY = std::max(p.kp[L_ANKLE].y, p.kp[R_ANKLE].y);
        const float scale = lowY - 0.5f * (p.kp[L_SHOULDER].y + p.kp[R_SHOULDER].y);  // çiyindən topuğa
        const float d = p.kp[R_ANKLE].y - p.kp[L_ANKLE].y;  // müsbət = sol topuq yuxarıda
        if (d > 0.05f * scale) return 0;
        if (-d > 0.05f * scale) return 1;
        return -1;
    }

    // Bir ayaq üstə duran fiqur; lifted: qaldırılan ayaq (0 = sol, 1 = sağ)
    static void drawOneLeg(cv::Mat& img, cv::Point2f c, float u, int lifted, const cv::Scalar& col, int th) {
        const cv::Point2f neck = c + cv::Point2f(0, -1.3f * u), hip = c + cv::Point2f(0, 0.3f * u);
        cv::circle(img, P(neck + cv::Point2f(0, -0.45f * u)), int(0.35f * u), ui::col::WHITE, th, cv::LINE_AA);
        cv::line(img, P(neck), P(hip), ui::col::WHITE, th, cv::LINE_AA);
        cv::line(img, P(neck + cv::Point2f(-1.1f * u, 0.1f * u)), P(neck + cv::Point2f(1.1f * u, 0.1f * u)), ui::col::WHITE, th,
                 cv::LINE_AA);  // qollar yana
        const float sx = lifted == 0 ? -1.f : 1.f;  // qaldırılan ayağın tərəfi (ekranda)
        cv::line(img, P(hip), P(hip + cv::Point2f(-sx * 0.2f * u, 1.5f * u)), ui::col::WHITE, th, cv::LINE_AA);  // dayaq
        const cv::Point2f knee = hip + cv::Point2f(sx * 0.35f * u, 0.6f * u);
        cv::line(img, P(hip), P(knee), col, th + 1, cv::LINE_AA);
        cv::line(img, P(knee), P(knee + cv::Point2f(-sx * 0.05f * u, 0.55f * u)), col, th + 1, cv::LINE_AA);
        cv::line(img, P(c + cv::Point2f(-0.8f * u, 1.8f * u)), P(c + cv::Point2f(0.8f * u, 1.8f * u)), {150, 150, 150}, th,
                 cv::LINE_AA);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int round_ = 0, state_ = -1;
    float times_[2] = {0, 0}, phaseT_ = 0, liftT_ = 0, holdT_ = 0, downT_ = 0;
    bool done_ = false;
    Phase phase_ = Phase::WAIT_LIFT;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeStanceGame() { return std::make_unique<StanceGame>(); }

}  // namespace ra
