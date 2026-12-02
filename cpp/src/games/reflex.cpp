// Refleks Arenası: Python versiyasının (oyun.py) C++ köçürməsi.
// Hədəflərə əl ilə toxun, bombalardan qaç, ardıcıl vuruşlar kombo verir.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 45.f;

struct Target {
    enum Kind { NORMAL, GOLD, BOMB } kind = NORMAL;
    cv::Point2f p;
    float r = 0, life = 0, maxLife = 1;
    cv::Scalar color;
    int points = 0;
};

class ReflexGame : public Game {
public:
    const char* id() const override { return "refleks"; }
    std::string title() const override { return "Refleks Arenası"; }
    std::string hint() const override {
        return "Hədəflərə əlinlə toxun, qırmızı bombalardan qaç. Ardıcıl vuruşlar kombo verir.";
    }
    cv::Scalar accent() const override { return {90, 230, 60}; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::circle(img, c, r, {90, 230, 60}, -1, cv::LINE_AA);
        cv::circle(img, c, r * 2 / 3, {0, 215, 255}, -1, cv::LINE_AA);
        cv::circle(img, c, r / 3, {45, 45, 235}, -1, cv::LINE_AA);
        cv::circle(img, c, r, ui::col::WHITE, std::max(2, r / 12), cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        combo_ = 1;
        timeLeft_ = ROUND_TIME;
        spawn_ = 0;
        flash_ = 0;
        targets_.clear();
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        flash_ = std::max(0.f, flash_ - dt);
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);

        // Hədəf yaratma (vaxt keçdikcə sürətlənir)
        float interval = std::max(0.45f, 1.05f - (ROUND_TIME - timeLeft_) * 0.012f);
        spawn_ -= dt;
        if (spawn_ <= 0 && targets_.size() < 5) {
            targets_.push_back(makeTarget(in));
            spawn_ = interval;
        }

        // Toqquşma yoxlanışı
        std::vector<Target> keep;
        for (auto& t : targets_) {
            bool hit = false;
            for (const auto& h : in.hands) {
                if (!h.valid || dist(h.pos, t.p) > t.r + 26 * sc_) continue;
                hit = true;
                if (t.kind == Target::BOMB) {
                    score_ = std::max(0, score_ + t.points);
                    combo_ = 1;
                    fx_.popup(t.p, "-20", ui::col::RED);
                    flash_ = 0.25f;
                } else {
                    int gained = t.points * std::min(combo_, 5);
                    score_ += gained;
                    ++combo_;
                    fx_.popup(t.p, "+" + std::to_string(gained), t.color);
                }
                fx_.burst(t.p, t.color, 14);
                break;
            }
            if (!hit) {
                t.life -= dt;
                if (t.life > 0) {
                    keep.push_back(t);
                } else if (t.kind != Target::BOMB && combo_ > 1) {  // hədəfi qaçırdın: kombo qırılır
                    combo_ = 1;
                    fx_.popup(t.p, "kombo itdi", ui::col::GREY, int(24 * sc_));
                }
            }
        }
        targets_.swap(keep);
    }

    void draw(cv::Mat& img, const Input&) override {
        for (const auto& t : targets_) drawTarget(img, t);
        fx_.draw(img);
        if (flash_ > 0) ui::panel(img, {0, 0, img.cols, img.rows}, {40, 40, 230}, flash_ * 0.8);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"KOMBO: x" + std::to_string(std::min(combo_, 5)), ui::col::YELLOW},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

private:
    // Yeni hədəf: əllərin hazırkı yerindən və digər hədəflərdən uzaqda yaransın
    // (əks halda hədəf — bomba da — birbaşa əlin altında yaranıb özbaşına "vurula" bilər)
    Target makeTarget(const Input& in) const {
        Target t;
        float u = rnd(0.f, 1.f);
        if (u < 0.18f) {
            t.kind = Target::BOMB; t.r = 40; t.maxLife = 2.4f; t.color = {45, 45, 235}; t.points = -20;
        } else if (u < 0.35f) {
            t.kind = Target::GOLD; t.r = 32; t.maxLife = 1.7f; t.color = {0, 215, 255}; t.points = 30;
        } else {
            t.kind = Target::NORMAL; t.r = 44; t.maxLife = 2.6f; t.color = {90, 230, 60}; t.points = 10;
        }
        t.r *= sc_;
        t.life = t.maxLife;
        for (int attempt = 0; attempt < 20; ++attempt) {
            t.p = {rnd(0.14f, 0.86f) * W_, rnd(0.20f, 0.78f) * H_};
            bool ok = true;
            for (const auto& h : in.hands)
                if (h.valid && dist(h.pos, t.p) < t.r + 0.16f * H_) ok = false;
            for (const auto& o : targets_)
                if (dist(o.p, t.p) < t.r + o.r + 0.03f * H_) ok = false;
            if (ok) break;
        }
        return t;
    }

    void drawTarget(cv::Mat& img, const Target& t) const {
        float ratio = std::max(0.f, t.life / t.maxLife);
        cv::Point c = P(t.p);
        int r = int(t.r);
        // Xarici vaxt halqası
        cv::circle(img, c, int(t.r * (1.f + 0.35f * ratio)), t.color, std::max(1, int(2 * sc_)), cv::LINE_AA);
        cv::circle(img, c, r, t.color, -1, cv::LINE_AA);
        cv::circle(img, c, r, ui::col::WHITE, std::max(2, int(3 * sc_)), cv::LINE_AA);
        std::string label = t.kind == Target::BOMB ? "X" : "+" + std::to_string(t.points);
        ui::textMid(img, label, c, int(24 * sc_), {20, 20, 20}, true, false);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, combo_ = 1;
    float timeLeft_ = ROUND_TIME, spawn_ = 0, flash_ = 0;
    std::vector<Target> targets_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeReflexGame() { return std::make_unique<ReflexGame>(); }

}  // namespace ra
