// Sürət: 15 saniyə yerində qaçış — dizlərini növbə ilə qaldır. Addım sayı və tezlik ölçülür.
// Vaxt ilk addımla başlayır. Addım: diz omba səviyyəsinə yaxın qalxıb geri enəndə, ayaqlar növbə ilə.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

namespace ra {
namespace {

constexpr float SPEED_TIME = 15.f;

class SpeedGame : public Game {
public:
    const char* id() const override { return "suret"; }
    std::string title() const override { return "Sürət"; }
    std::string hint() const override { return "15 saniyə yerində qaç: dizlərini növbə ilə qaldır. Addım sayın ölçülür."; }
    cv::Scalar accent() const override { return {80, 160, 255}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = [] {
            Figure l = withArms(stand(), -110, -70, 40, 100), rr = withArms(stand(), 140, 80, -70, -110);
            l.thigh[0] = 0.25f;  // sol diz yuxarı (önden baxanda bud qısa görünür), əks qol irəli
            l.legs[0] = -90;
            l.legs[1] = -100;
            rr.thigh[1] = 0.25f;
            rr.legs[2] = -90;
            rr.legs[3] = -80;
            return Anim().key(l, 0.18f, 0.05f).key(rr, 0.18f, 0.05f);
        }();
        panel(img, r, A, t, accent(), "Necə edilir?",
              {"Yerində qaç: dizlərini növbə ilə omba hündürlüyünə qaldır", "Vaxt ilk addımla başlayır"}, ui::col::WHITE,
              accent(), [this](cv::Mat& m, const Joints& j, float) {
                  // Qalxan dizin yanında yuxarı ox
                  for (int s = 0; s < 2; ++s)
                      if (j.knee[1 - s].y - j.knee[s].y > 0.4f * j.u) {
                          const cv::Point2f k = j.knee[s] + cv::Point2f((s == 0 ? -0.7f : 0.7f) * j.u, 0.4f * j.u);
                          cv::arrowedLine(m, P(k), P(k + cv::Point2f(0, -0.9f * j.u)), accent(), std::max(2, int(j.u / 8)),
                                          cv::LINE_AA, 0, 0.35);
                      }
              });
    }
    std::string scoreName() const override { return "Addım"; }
    std::string formatScore(int s) const override { return s > 0 ? cv::format("%d addım", s) : "—"; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const int t = std::max(1, r / 14);
        const cv::Point2f o(c);
        cv::circle(img, P(o + cv::Point2f(0, -0.65f * r)), r / 6, ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0, -0.48f * r)), P(o + cv::Point2f(0, 0.1f * r)), ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0, 0.1f * r)), P(o + cv::Point2f(0.35f * r, 0.1f * r)), accent(), t + 1, cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0.35f * r, 0.1f * r)), P(o + cv::Point2f(0.35f * r, 0.45f * r)), accent(), t + 1,
                 cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0, 0.1f * r)), P(o + cv::Point2f(-0.1f * r, 0.8f * r)), ui::col::WHITE, t, cv::LINE_AA);
        for (int i = 0; i < 3; ++i)  // sürət xətləri
            cv::line(img, P(o + cv::Point2f(-0.9f * r, (-0.3f + 0.25f * i) * r)), P(o + cv::Point2f(-0.4f * r, (-0.3f + 0.25f * i) * r)),
                     {170, 170, 170}, t, cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        steps_ = 0;
        timeLeft_ = SPEED_TIME;
        started_ = done_ = false;
        legsOk_ = true;  // ilk update-ə qədər (məs. geri sayımda) "ayaqlar görünmür" yazılmasın
        up_ = false;
        lastLeg_ = -1;
        base_[0] = base_[1] = -1;
        lift_[0] = lift_[1] = 0;
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        demoT_ += dt;
        if (done_) return;
        if (started_) {
            timeLeft_ = std::max(0.f, timeLeft_ - dt);
            if (timeLeft_ <= 0) {
                done_ = true;
                return;
            }
        }
        const Pose& p = in.pose;
        const float sw = std::max(in.shoulderWidth, 10.f);
        const int knees[2] = {L_KNEE, R_KNEE}, hips[2] = {L_HIP, R_HIP};
        legsOk_ = p.ok(L_HIP) && p.ok(R_HIP) && p.ok(L_KNEE) && p.ok(R_KNEE);
        if (!legsOk_) return;
        for (int leg = 0; leg < 2; ++leg) {
            // Omba ilə diz arasındakı şaquli məsafə: ayaq üstə ən böyükdür (oyunçunun öz ölçüsündən öyrənilir)
            const float rise = p.kp[knees[leg]].y - p.kp[hips[leg]].y;
            if (base_[leg] < 0) base_[leg] = std::max(rise, 0.6f * sw);
            else if (rise > base_[leg]) base_[leg] = rise;
            lift_[leg] = clampf(1.f - rise / base_[leg], 0.f, 1.f);  // 0 = aşağı, 1 = omba səviyyəsi
            if (!up_ && rise < 0.55f * base_[leg] && leg != lastLeg_) {
                up_ = true;
                upLeg_ = leg;
            }
            if (up_ && leg == upLeg_ && rise > 0.8f * base_[leg]) {
                up_ = false;
                lastLeg_ = leg;
                ++steps_;
                started_ = true;  // vaxt ilk addımla başlayır
            }
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        const int cx = W_ / 2, ty = ui::hudHeight(img) + int(36 * s);
        if (!started_) {
            ui::textMid(img, "Başla: dizlərini növbə ilə qaldır (vaxt ilk addımla başlayır)", {cx, ty}, int(24 * s),
                        ui::col::YELLOW);
            // Diz göstəriciləri kənarlardadır: nümunəni onlarla say arasına qoy
            drawDemo(img, cv::Rect(int(0.155f * W_), ui::hudHeight(img) + int(50 * s), int(0.22f * W_), int(0.5f * H_)), demoT_);
        }
        ui::textMid(img, std::to_string(steps_), {cx, int(0.32f * H_)}, int(100 * s), ui::col::WHITE);
        const float el = SPEED_TIME - timeLeft_;
        ui::textMid(img, cv::format("saniyədə %.1f addım", el > 0.5f ? steps_ / el : 0.f), {cx, int(0.32f * H_) + int(70 * s)},
                    int(26 * s), accent());
        // Dizlərin hündürlüyü: iki sütun
        for (int leg = 0; leg < 2; ++leg) {
            cv::Rect r(int((leg == 0 ? 0.08f : 0.86f) * W_), int(0.3f * H_), int(0.06f * W_), int(0.4f * H_));
            cv::rectangle(img, r, {70, 70, 70}, -1);
            const int h = int(r.height * lift_[leg]);
            cv::rectangle(img, cv::Rect(r.x, r.y + r.height - h, r.width, h), lift_[leg] > 0.45f ? ui::col::GREEN : accent(), -1);
            const int ly = r.y + int(r.height * (1 - 0.45f));  // addım həddi
            cv::line(img, {r.x - int(6 * s), ly}, {r.x + r.width + int(6 * s), ly}, ui::col::WHITE, std::max(1, int(2 * s)));
            ui::textMid(img, leg == 0 ? "Sol diz" : "Sağ diz", {r.x + r.width / 2, r.y + r.height + int(22 * s)}, int(16 * s),
                        ui::col::GREY, false);
        }
        if (in.pose.valid && !legsOk_) sport::legsHint(img);
        fx_.draw(img);
        ui::hud(img, {{"ADDIM: " + std::to_string(steps_), ui::col::WHITE},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", accent()},
                      {cv::format("TEZLİK: %.1f/san", el > 0.5f ? steps_ / el : 0.f), ui::col::GREEN}});
    }

    bool finished() const override { return done_; }
    int score() const override { return steps_; }

    std::string resultNote() const override {
        return cv::format("15 saniyədə %d addım (saniyədə %.1f). Diz omba səviyyəsinə yaxın qalxıb enəndə addım "
                          "sayılır. Təxminən: saniyədə 3 addım yaxşı, 4-dən çox əla nəticədir.",
                          steps_, steps_ / SPEED_TIME);
    }

private:
    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int steps_ = 0, lastLeg_ = -1, upLeg_ = 0;
    float timeLeft_ = SPEED_TIME, base_[2] = {-1, -1}, lift_[2] = {0, 0};
    bool started_ = false, done_ = false, up_ = false, legsOk_ = false;
    float demoT_ = 0;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeSpeedGame() { return std::make_unique<SpeedGame>(); }

}  // namespace ra
