// Qapıçı: top uzaqdan sənə tərəf vurulur (getdikcə böyüyür). Qapı xəttinə çatanda topu əllərinlə,
// başınla və ya gövdənlə tut. 20 zərbə; zərbələr getdikcə sürətlənir və künclərə gedir.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

namespace ra {
namespace {

constexpr int SHOTS = 20;

class GoalieGame : public Game {
public:
    const char* id() const override { return "qapici"; }
    std::string title() const override { return "Qapıçı"; }
    std::string hint() const override {
        return "Sənə tərəf vurulan topları əllərinlə, başınla və ya gövdənlə tut. 20 zərbə.";
    }
    cv::Scalar accent() const override { return {230, 130, 60}; }
    int category() const override { return 2; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Figure reach[2] = {[] { Figure f = withArms(stand(), 150, 145, -80, -85); f.x = -0.5f; return f; }(),
                                        [] { Figure f = withArms(stand(), -100, -95, 30, 35); f.x = 0.5f; return f; }()};
        static const Anim A =
            Anim().key(stand(), 0.45f, 0.2f).key(reach[0], 0.45f, 0.35f).key(stand(), 0.45f, 0.2f).key(reach[1], 0.45f, 0.35f);
        const float half = A.duration() / 2;
        panel(img, r, A, t, accent(), "Necə oynanır?",
              {"Top gələn tərəfə əlini uzat və tut", "Halqa topun düşəcəyi yeri göstərir"}, accent(), ui::col::WHITE,
              [half](cv::Mat& m, const Joints& j, float tt) {
                  const int side = std::fmod(tt, 2 * half) < half ? 0 : 1;
                  const float c = std::fmod(tt, half) / half;
                  if (c > 0.8f) return;
                  const float p = clampf(c / 0.45f, 0.f, 1.f);  // əl 0.45-də hədəfə çatır
                  const cv::Point2f target = joints(j.ground, j.u, reach[side]).hand[side];
                  if (p < 1) ui::ring(m, P(target), int(0.45f * j.u), 1.f, ui::col::WHITE, std::max(1, int(j.u / 12)));
                  const cv::Point2f from = j.ground + cv::Point2f(0, -4.2f * j.u);
                  sport::drawBall(m, from + (target - from) * p, (0.12f + 0.3f * p) * j.u, p * 8);
              });
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const int t = std::max(1, r / 12);
        cv::line(img, {c.x - r, c.y + r / 2}, {c.x - r, c.y - r / 2}, ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, {c.x - r, c.y - r / 2}, {c.x + r, c.y - r / 2}, ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, {c.x + r, c.y - r / 2}, {c.x + r, c.y + r / 2}, ui::col::WHITE, t, cv::LINE_AA);
        for (int i = 1; i < 4; ++i)
            cv::line(img, {c.x - r + i * r / 2, c.y - r / 2}, {c.x - r + i * r / 2, c.y + r / 2}, {150, 150, 150}, 1);
        sport::drawBall(img, cv::Point2f(c) + cv::Point2f(0.2f * r, 0.15f * r), 0.35f * r, 0.4f);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = saves_ = shot_ = streak_ = 0;
        done_ = saved_ = great_ = false;  // yenidən oynananda əvvəlki oyunun "bitdi" vəziyyəti qalmasın
        flash_ = 0;
        fx_.clear();
        fx_.setScale(sc_);
        go(Phase::AIM);
        aimT_ = 1.2f;
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        flash_ = std::max(0.f, flash_ - dt);
        phaseT_ += dt;
        switch (phase_) {
            case Phase::AIM:
                if (phaseT_ > aimT_) shoot(in);
                break;
            case Phase::FLY: {
                // Son 20%-də topa toxunmaq da qurtarışdır (yalnız qapı xəttinə çatdığı an yox)
                const float q = phaseT_ / flyT_;
                if (q >= 0.8f && q < 1.f) {
                    const cv::Point2f at = ballPos(q);
                    if (touches(in, at, ballR() * (0.18f + 0.82f * std::pow(q, 1.5f)))) resolve(true, at, in);
                } else if (q >= 1.f) {
                    resolve(touches(in, target_, ballR()), target_, in);
                }
                break;
            }
            case Phase::RESULT:
                // Qurtarılan top kənara sıçrayır
                if (saved_) {
                    rebound_.y += 1.2f * H_ * dt;
                    reboundP_ += rebound_ * dt;
                }
                if (phaseT_ > 1.1f) {
                    if (++shot_ >= SHOTS) {
                        done_ = true;
                    } else {
                        aimT_ = rnd(0.6f, 1.3f);
                        go(Phase::AIM);
                    }
                }
                break;
        }
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        drawGoal(img);
        if (phase_ == Phase::AIM && !done_) {
            ui::textMid(img, cv::format("Zərbə %d/%d", shot_ + 1, SHOTS), {W_ / 2, int(0.3f * H_)}, int(34 * s),
                        ui::col::WHITE);
            ui::textMid(img, "Hazırlaş...", {W_ / 2, int(0.38f * H_)}, int(22 * s), ui::col::GREY);
            sport::drawBall(img, start_, 0.18f * ballR(), 0);
        } else if (phase_ == Phase::FLY) {
            const float q = clampf(phaseT_ / flyT_, 0.f, 1.f);
            if (q > 0.35f)  // topun gedəcəyi yer: getdikcə aydınlaşır
                ui::ring(img, P(target_), int(ballR() * 1.15f), 1.f, {255, 255, 255}, std::max(1, int((q * 3) * s)));
            cv::Point2f p = ballPos(q);
            float r = ballR() * (0.18f + 0.82f * std::pow(q, 1.5f));
            sport::drawBall(img, p, r, q * 9);
        } else if (phase_ == Phase::RESULT) {
            if (saved_) {
                sport::drawBall(img, reboundP_, ballR(), phaseT_ * 12);
                ui::textMid(img, great_ ? "MÖHTƏŞƏM!" : "QURTARDIN!", {W_ / 2, int(0.42f * H_)}, int(56 * s),
                            ui::col::GREEN);
            } else {
                sport::drawBall(img, target_, ballR(), 0);
                ui::textMid(img, "QOL!", {W_ / 2, int(0.42f * H_)}, int(80 * s), ui::col::RED);
            }
        }
        fx_.draw(img);
        if (flash_ > 0) ui::panel(img, {0, 0, img.cols, img.rows}, {40, 40, 230}, flash_ * 0.7);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("ZƏRBƏ: %d/%d", std::min(shot_ + 1, SHOTS), SHOTS), accent()},
                      {"QURTARIŞ: " + std::to_string(saves_), ui::col::GREEN}});
    }

    bool finished() const override { return done_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("%d zərbədən %d-ni qurtardın (%d%%). Uzaq künclərə tullanıb tutduğun toplar "
                          "\"möhtəşəm\" sayılır və əlavə xal verir.",
                          SHOTS, saves_, 100 * saves_ / SHOTS);
    }

private:
    enum class Phase { AIM, FLY, RESULT };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
    }

    float ballR() const { return 0.06f * H_; }

    cv::Point2f ballPos(float q) const {
        float e = q * q * (3 - 2 * q) * 0.35f + q * 0.65f;  // bir az yumşaq sürətlənmə
        cv::Point2f p = start_ + (target_ - start_) * e;
        p.y -= std::sin(PI * q) * arc_;  // qövs
        return p;
    }

    void shoot(const Input& in) {
        start_ = {W_ * 0.5f + rnd(-0.12f, 0.12f) * W_, 0.6f * H_};
        // Hədəf oyunçunun əli çatan yerdə: ilk zərbələr bədənə yaxın, sonra getdikcə qolun ucuna qədər
        const Pose& p = in.pose;
        const bool sh = p.ok(L_SHOULDER) && p.ok(R_SHOULDER) && in.shoulderWidth > 10;
        const float sw = sh ? in.shoulderWidth : 0.13f * H_;
        const float px = sh ? 0.5f * (p.kp[L_SHOULDER].x + p.kp[R_SHOULDER].x) : W_ * 0.5f;
        const float shY = sh ? 0.5f * (p.kp[L_SHOULDER].y + p.kp[R_SHOULDER].y) : 0.38f * H_;
        const float reach = 2.6f * sw;  // çiyin ortasından ovuca qədər (bir az əyilməklə)
        const float spread = reach * std::min(1.f, 0.55f + 0.04f * shot_);
        target_ = {clampf(px + rnd(-spread, spread), 0.1f * W_, 0.9f * W_),
                   clampf(shY + rnd(-1.4f, 1.6f) * sw, 0.17f * H_, 0.85f * H_)};
        arc_ = rnd(0.05f, 0.18f) * H_;
        flyT_ = std::max(0.75f, 1.5f - 0.04f * shot_);
        go(Phase::FLY);
    }

    // Top (at nöqtəsində, r radiusunda) əllərə, başa və ya gövdəyə dəyirmi?
    bool touches(const Input& in, cv::Point2f at, float r) const {
        for (const auto& h : in.hands)
            if (h.valid && dist(h.pos, at) < r + 0.07f * H_) return true;
        const Pose& p = in.pose;
        const float sw = in.shoulderWidth;
        if (p.ok(L_SHOULDER) && p.ok(R_SHOULDER) && sw > 10) {
            cv::Point2f sh = (p.kp[L_SHOULDER] + p.kp[R_SHOULDER]) * 0.5f;
            cv::Point2f hip = (p.ok(L_HIP) && p.ok(R_HIP)) ? (p.kp[L_HIP] + p.kp[R_HIP]) * 0.5f : sh + cv::Point2f(0, 1.5f * sw);
            if (p.ok(NOSE) && dist(p.kp[NOSE], at) < r + 0.35f * sw) return true;
            if (distToSegment(at, sh, hip) < r + 0.5f * sw) return true;
        }
        return false;
    }

    void resolve(bool saved, cv::Point2f at, const Input& in) {
        const Pose& p = in.pose;
        const float r = ballR(), sw = in.shoulderWidth;
        saved_ = saved;
        cv::Point2f body = at;
        if (p.ok(L_SHOULDER) && p.ok(R_SHOULDER) && sw > 10) {
            cv::Point2f sh = (p.kp[L_SHOULDER] + p.kp[R_SHOULDER]) * 0.5f;
            body = sh + cv::Point2f(0, 0.8f * sw);
        }
        if (saved_) {
            ++saves_;
            ++streak_;
            great_ = dist(at, body) > 2.2f * std::max(sw, 0.1f * H_);  // uzağa tullanıb tutdu
            int gained = 10 + (great_ ? 15 : 0) + 2 * (streak_ - 1);
            score_ += gained;
            fx_.burst(at, ui::col::WHITE, 16, 1.2f);
            fx_.popup(at + cv::Point2f(0, -r * 1.4f), "+" + std::to_string(gained), ui::col::GREEN);
            reboundP_ = at;
            rebound_ = {(at.x < W_ * 0.5f ? -1.f : 1.f) * 0.5f * W_, -0.6f * H_};
        } else {
            streak_ = 0;
            flash_ = 0.35f;
            fx_.burst(target_, ui::col::RED, 16);
        }
        go(Phase::RESULT);
    }

    // Qapı: dirəklər, üfüqi tir və arxada tor
    void drawGoal(cv::Mat& img) const {
        const int x0 = int(0.05f * W_), x1 = int(0.95f * W_), y0 = int(0.12f * H_), y1 = H_;
        const int t = std::max(3, int(10 * sc_));
        ui::translucent(img, 0.18, [&](cv::Mat& o) {
            const int step = std::max(10, int(40 * sc_));
            for (int x = x0; x <= x1; x += step) cv::line(o, {x, y0}, {x, y1}, {230, 230, 230}, 1, cv::LINE_AA);
            for (int y = y0; y <= y1; y += step) cv::line(o, {x0, y}, {x1, y}, {230, 230, 230}, 1, cv::LINE_AA);
        });
        cv::line(img, {x0, y1}, {x0, y0}, ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, {x0, y0}, {x1, y0}, ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, {x1, y0}, {x1, y1}, ui::col::WHITE, t, cv::LINE_AA);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, saves_ = 0, shot_ = 0, streak_ = 0;
    float phaseT_ = 0, aimT_ = 1, flyT_ = 1.5f, arc_ = 0, flash_ = 0;
    bool saved_ = false, great_ = false, done_ = false;
    cv::Point2f start_, target_, rebound_, reboundP_;
    Phase phase_ = Phase::AIM;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeGoalieGame() { return std::make_unique<GoalieGame>(); }

}  // namespace ra
