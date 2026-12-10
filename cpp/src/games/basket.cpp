// Basketbol: əlini çiynindən yuxarı qaldırıb topu tut, sürətlə yuxarı yelləyib səbətə at.
// Uzaq məsafədən atış əlavə xal verir. 12 top.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr int BALLS = 12;
constexpr float GRAV = 1100.f;

class BasketGame : public Game {
public:
    const char* id() const override { return "basket"; }
    std::string title() const override { return "Basketbol"; }
    std::string hint() const override {
        return "Əlini çiynindən yuxarı qaldırıb topu tut, sonra sürətlə yuxarı yellə: top səbətə uçsun.";
    }
    cv::Scalar accent() const override { return {60, 160, 255}; }

    int category() const override { return 2; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = Anim()
                                  .key(withArms(stand(), -100, -95, -100, -95), 0.4f, 0.4f)  // top aşağıda
                                  .key(withArms(stand(), -100, -95, 90, 90), 0.2f, 0.4f)     // top yuxarı qalxır
                                  .key(withArms(stand(), -100, -95, 110, 130), 0.5f, 0.2f);  // atış
        panel(img, r, A, t, accent(), "Necə oynanır?",
              {"Əlini çiynindən yuxarı qaldır — top əlindədir", "Sürətlə yuxarı yellə: top səbətə uçsun"}, accent(),
              ui::col::WHITE,
              [](cv::Mat& m, const Joints& j, float) {  // öndə: top
                  sport::drawBall(m, j.hand[1] + cv::Point2f(0, -0.35f * j.u), 0.4f * j.u, 0.4f);
              },
              [this](cv::Mat& m, const Joints& j, float) {  // arxada: səbət
                  const float u = j.u;
                  const cv::Point c = P(j.ground + cv::Point2f(2.2f * u, -3.3f * u));
                  cv::ellipse(m, c, {int(0.55f * u), int(0.2f * u)}, 0, 0, 360, accent(),
                              std::max(2, int(0.08f * u)), cv::LINE_AA);
                  cv::line(m, c + cv::Point(-int(0.55f * u), 0), c + cv::Point(-int(0.35f * u), int(0.4f * u)),
                           ui::col::WHITE, std::max(1, int(0.04f * u)), cv::LINE_AA);
                  cv::line(m, c + cv::Point(int(0.55f * u), 0), c + cv::Point(int(0.35f * u), int(0.4f * u)),
                           ui::col::WHITE, std::max(1, int(0.04f * u)), cv::LINE_AA);
              });
    }


    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::ellipse(img, {c.x, c.y + r / 3}, {r, int(r * 0.45f)}, 0, 0, 360, accent(), std::max(2, r / 8), cv::LINE_AA);
        sport::drawBall(img, cv::Point2f(float(c.x - r), float(c.y - r / 2)), r * 0.4f, 0.5f);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        balls_ = 0;
        goals_ = 0;
        held_ = false;
        flying_ = false;
        prevX_ = 0;
        ball_ = {0.24f * W_, 0.88f * H_};
        v_ = {0, 0};
        launchX_ = 0;
        rot_ = 0;
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        if (finished()) return;

        const float shY = shoulderY(in);
        int holdHand = -1;
        if (shY > 0)
            for (int i = 0; i < 2; ++i)
                if (in.hands[i].valid && in.hands[i].pos.y < shY - 0.2f * sw(in)) holdHand = i;

        if (flying_) {
            prevX_ = ball_.x;
            v_.y += GRAV * sc_ * dt;
            ball_.x += v_.x * dt;
            ball_.y += v_.y * dt;
            rot_ += len(v_) * dt * 0.008f;
            if (ball_.x > boardX()) {
                ball_.x = boardX();
                if (v_.x > 0) v_.x = -v_.x * 0.55f;
            }
            bool resolved = false;
            if (prevX_ <= rimX() && ball_.x > rimX() && v_.x > 0 && std::fabs(ball_.y - rimY()) < rimR() * 0.9f) {
                const int gained = 10 + distBonus();
                score_ += gained;
                ++goals_;
                ++balls_;
                resolved = true;
                fx_.popup({rimX(), rimY() - 40.f * sc_}, "+" + std::to_string(gained), ui::col::GREEN, int(30 * sc_));
                fx_.burst({rimX(), rimY()}, accent(), 18, 1.3f);
            } else if (ball_.y > 0.97f * H_ || ball_.x < -0.05f * W_) {
                ++balls_;
                resolved = true;
                fx_.popup({0.5f * W_, 0.5f * H_}, "qaçdı", ui::col::GREY, int(28 * sc_));
            }
            if (resolved) {
                flying_ = false;
                held_ = false;
                ball_ = {0.24f * W_, 0.88f * H_};
                v_ = {0, 0};
            }
            return;
        }

        if (holdHand >= 0) {
            held_ = true;
            ball_ = in.hands[holdHand].pos;
            const Hand& h = in.hands[holdHand];
            const bool fastUp = h.speed > 1400.f * sc_ && h.vel.y < -300.f * sc_;
            const bool veryHigh = h.pos.y < shY - 1.1f * sw(in);
            if (fastUp || veryHigh) {
                v_ = h.vel * 1.4f + cv::Point2f(0, -250.f * sc_);
                const float sp = len(v_);
                if (sp < 400.f * sc_) v_ = v_ * (400.f * sc_ / sp);
                if (sp > 2600.f * sc_) v_ = v_ * (2600.f * sc_ / sp);
                launchX_ = ball_.x;
                flying_ = true;
                held_ = false;
            }
        } else {
            held_ = false;
            ball_ = {0.24f * W_, 0.88f * H_};
        }
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        cv::rectangle(img, {int(boardX()), int(0.20f * H_), int(8 * s), int(0.22f * H_)}, ui::col::WHITE, -1,
                      cv::LINE_AA);
        cv::ellipse(img, {int(rimX()), int(rimY())}, {int(rimR()), int(rimR() * 0.35f)}, 0, 0, 360, accent(),
                    std::max(3, int(6 * s)), cv::LINE_AA);
        cv::line(img, {int(rimX() - rimR()), int(rimY())}, {int(rimX() - rimR() * 0.6f), int(rimY() + 0.09f * H_)},
                 ui::col::WHITE, std::max(1, int(2 * s)), cv::LINE_AA);
        cv::line(img, {int(rimX() + rimR()), int(rimY())}, {int(rimX() + rimR() * 0.6f), int(rimY() + 0.09f * H_)},
                 ui::col::WHITE, std::max(1, int(2 * s)), cv::LINE_AA);
        cv::line(img, {int(rimX() - rimR() * 0.6f), int(rimY() + 0.09f * H_)},
                 {int(rimX() + rimR() * 0.6f), int(rimY() + 0.09f * H_)}, ui::col::WHITE, std::max(1, int(2 * s)),
                 cv::LINE_AA);
        cv::line(img, {0, int(0.92f * H_)}, {W_, int(0.92f * H_)}, ui::col::GREY, std::max(1, int(3 * s)), cv::LINE_AA);
        sport::drawBall(img, ball_, 26.f * sc_, rot_);
        if (held_) {
            ui::ring(img, P(ball_), int(38 * s), 1.f, ui::col::YELLOW, std::max(2, int(4 * s)));
            ui::textMid(img, "Top əlində! Sürətlə yuxarı yellə", {W_ / 2, int(0.70f * H_)}, int(24 * s), ui::col::YELLOW);
        } else if (!flying_) {
            ui::textMid(img, "Topu götürmək üçün əlini çiynindən yuxarı qaldır", {W_ / 2, int(0.70f * H_)}, int(22 * s),
                        ui::col::GREY, false);
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("TOP: %d/%d", balls_, BALLS), accent()},
                      {"QOL: " + std::to_string(goals_), ui::col::GREEN}});
    }

    bool finished() const override { return balls_ >= BALLS; }
    int score() const override { return score_; }

private:
    float boardX() const { return 0.80f * W_; }
    float rimX() const { return 0.745f * W_; }
    float rimY() const { return 0.32f * H_; }
    float rimR() const { return 0.05f * W_; }
    float sw(const Input& in) const { return in.shoulderWidth > 0 ? in.shoulderWidth : 0.2f * H_; }
    float shoulderY(const Input& in) const {
        const Pose& p = in.pose;
        if (p.ok(L_SHOULDER) && p.ok(R_SHOULDER)) return std::min(p.kp[L_SHOULDER].y, p.kp[R_SHOULDER].y);
        if (p.ok(L_SHOULDER)) return p.kp[L_SHOULDER].y;
        if (p.ok(R_SHOULDER)) return p.kp[R_SHOULDER].y;
        return -1;
    }
    int distBonus() const { return launchX_ < 0.45f * W_ ? 8 : (launchX_ < 0.60f * W_ ? 4 : 0); }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, balls_ = 0, goals_ = 0;
    bool held_ = false, flying_ = false;
    cv::Point2f ball_{0, 0}, v_{0, 0};
    float prevX_ = 0, launchX_ = 0, rot_ = 0;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeBasketGame() { return std::make_unique<BasketGame>(); }

}  // namespace ra

