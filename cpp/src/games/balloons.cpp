// Balon Patlatma: balonlar aşağıdan yuxarı qalxır, yanlara yellənir.
// Əllə partlat: yaşıl +10, qızıl +30 (nadir, sürətli), bomba -20.
// Yuxarıdan qaçan balon kombonu qırır. 45 saniyə.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 45.f;

struct Balloon {
    enum Kind { NORMAL, GOLD, BOMB } kind = NORMAL;
    cv::Point2f p;
    float x0 = 0, t = 0, vy = 0, amp = 0, phase = 0, r = 0;
    int points = 0;
    cv::Scalar color;
};

class BalloonGame : public Game {
public:
    const char* id() const override { return "balon"; }
    std::string title() const override { return "Balon Patlatma"; }
    std::string hint() const override {
        return "Qalxan balonları əllə partlat, bomba balonlardan qaç. Qızıl balon nadir və sürətlidir.";
    }
    cv::Scalar accent() const override { return {255, 90, 200}; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::circle(img, c, r, accent(), -1, cv::LINE_AA);
        cv::circle(img, c + cv::Point(-r / 3, -r / 4), r / 4, ui::col::WHITE, -1, cv::LINE_AA);
        cv::line(img, {c.x, c.y + r - 2}, {c.x, c.y + r + 6}, accent(), std::max(2, r / 10), cv::LINE_AA);
        cv::circle(img, c, r, ui::col::WHITE, std::max(1, r / 12), cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        combo_ = 1;
        timeLeft_ = ROUND_TIME;
        spawn_ = 1.f;
        flash_ = 0;
        balloons_.clear();
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        flash_ = std::max(0.f, flash_ - dt);
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);

        float interval = std::max(0.55f, 1.1f - (ROUND_TIME - timeLeft_) * 0.012f);
        spawn_ -= dt;
        if (spawn_ <= 0 && int(balloons_.size()) < 6) {
            balloons_.push_back(makeBalloon());
            spawn_ = interval;
        }

        std::vector<Balloon> keep;
        for (auto& b : balloons_) {
            b.t += dt;
            b.p.y -= b.vy * dt;
            b.p.x = b.x0 + std::sin(b.t * 2.2f + b.phase) * b.amp;
            bool popped = false;
            for (const auto& h : in.hands) {
                if (!h.valid || dist(h.pos, b.p) > b.r + 28.f * sc_) continue;
                popped = true;
                if (b.kind == Balloon::BOMB) {
                    score_ = std::max(0, score_ + b.points);
                    combo_ = 1;
                    flash_ = 0.25f;
                    fx_.popup(b.p, "-20", ui::col::RED, int(30 * sc_));
                } else {
                    const int gained = b.points * std::min(combo_, 5);
                    score_ += gained;
                    ++combo_;
                    fx_.popup(b.p, "+" + std::to_string(gained), b.color, int(26 * sc_));
                }
                fx_.burst(b.p, b.color, 12);
                break;
            }
            if (popped) continue;
            if (b.p.y < -b.r) {  // yuxarıdan qaçdı
                if (b.kind != Balloon::BOMB && combo_ > 1) {
                    combo_ = 1;
                    fx_.popup({b.p.x, 60.f * sc_}, "kombo itdi", ui::col::GREY, int(24 * sc_));
                }
            } else {
                keep.push_back(b);
            }
        }
        balloons_.swap(keep);
    }

    void draw(cv::Mat& img, const Input&) override {
        for (const auto& b : balloons_) {
            const cv::Point c = P(b.p);
            const int r = int(b.r);
            cv::line(img, {c.x, c.y + r}, {c.x, c.y + r + int(50 * sc_)}, {210, 210, 210}, std::max(1, int(2 * sc_)),
                     cv::LINE_AA);
            cv::circle(img, c, r, b.color, -1, cv::LINE_AA);
            cv::circle(img, c + cv::Point(-r / 3, -r / 4), r / 4, ui::col::WHITE, -1, cv::LINE_AA);
            cv::circle(img, c, r, ui::col::WHITE, std::max(2, int(3 * sc_)), cv::LINE_AA);
            const std::string label = b.kind == Balloon::BOMB ? "X" : "+" + std::to_string(b.points);
            ui::textMid(img, label, c, int(20 * sc_), {20, 20, 20}, true, false);
        }
        fx_.draw(img);
        if (flash_ > 0) ui::panel(img, {0, 0, img.cols, img.rows}, {40, 40, 230}, flash_ * 0.8);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"KOMBO: x" + std::to_string(std::min(combo_, 5)), ui::col::YELLOW},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

private:
    Balloon makeBalloon() const {
        Balloon b;
        const float u = rnd(0.f, 1.f);
        if (u < 0.15f) {
            b.kind = Balloon::BOMB;
            b.r = 42 * sc_;
            b.vy = rnd(65.f, 95.f) * sc_;
            b.color = {45, 45, 235};
            b.points = -20;
        } else if (u < 0.32f) {
            b.kind = Balloon::GOLD;
            b.r = 28 * sc_;
            b.vy = rnd(120.f, 160.f) * sc_;
            b.color = {0, 215, 255};
            b.points = 30;
        } else {
            b.kind = Balloon::NORMAL;
            b.r = 40 * sc_;
            b.vy = rnd(75.f, 115.f) * sc_;
            b.color = {90, 230, 60};
            b.points = 10;
        }
        b.x0 = rnd(0.08f, 0.92f) * W_;
        b.p = {b.x0, H_ + 60.f * sc_};
        b.amp = rnd(10.f, 40.f) * sc_;
        b.phase = rnd(0.f, 2 * PI);
        return b;
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, combo_ = 1;
    float timeLeft_ = ROUND_TIME, spawn_ = 0, flash_ = 0;
    std::vector<Balloon> balloons_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeBalloonGame() { return std::make_unique<BalloonGame>(); }

}  // namespace ra
