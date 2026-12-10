// Ritm Arenası: dörd zolaqdan düşən notları xəttə çatanda əllə vur.
// Dəqiq vuruş (+20) və kombo; qaçırılan not kombonu qırır. 60 saniyə.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 60.f;
constexpr int LANES = 4;
const cv::Scalar LANE_COLORS[LANES] = {{100, 255, 120}, {0, 220, 255}, {255, 150, 60}, {255, 90, 200}};

struct Note {
    int lane = 0;
    float y = 0;
    bool hit = false;
};

class RhythmGame : public Game {
public:
    const char* id() const override { return "ritm"; }
    std::string title() const override { return "Ritm Arenası"; }
    std::string hint() const override {
        return "Notlar dörd zolaqdan düşür: xəttə çatanda əlini həmin zolağa vur. Dəqiq vuruş daha çox xal verir.";
    }
    cv::Scalar accent() const override { return {180, 120, 255}; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        for (int i = 0; i < 4; ++i) {
            const int x = c.x + (i - 1) * r;
            cv::line(img, {x, c.y - r}, {x, c.y + r}, LANE_COLORS[i], std::max(2, r / 5), cv::LINE_AA);
        }
        cv::circle(img, {c.x, c.y}, r / 2, ui::col::WHITE, -1, cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        combo_ = 1;
        timeLeft_ = ROUND_TIME;
        elapsed_ = 0;
        spawn_ = 0.5f;
        notes_.clear();
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);
        elapsed_ += dt;

        const float speed = (0.35f + 0.25f * elapsed_ / ROUND_TIME) * H_;  // px/s, getdikcə sürətlənir
        const float interval = std::max(0.28f, 0.85f - elapsed_ * 0.010f);
        spawn_ -= dt;
        if (spawn_ <= 0 && int(notes_.size()) < 8) {
            notes_.push_back({rndi(0, LANES - 1), -0.06f * H_, false});
            spawn_ = interval;
        }

        std::vector<Note> keep;
        for (auto& n : notes_) {
            n.y += speed * dt;
            if (n.hit) continue;
            if (n.y > lineY() + 0.10f * H_) {  // qaçırıldı
                n.hit = true;
                if (combo_ > 1) {
                    combo_ = 1;
                    fx_.popup({laneCx(n.lane), lineY() - 30.f * sc_}, "qaçırdın", ui::col::GREY, int(24 * sc_));
                }
                continue;
            }
            for (const auto& h : in.hands) {
                if (!h.valid) continue;
                if (std::fabs(h.pos.x - laneCx(n.lane)) > 0.42f * laneW()) continue;
                if (std::fabs(h.pos.y - lineY()) > 0.12f * H_) continue;
                const float dy = std::fabs(h.pos.y - lineY());
                const bool perfect = dy < 0.035f * H_;
                const int gained = perfect ? 20 : 10;
                score_ += gained;
                ++combo_;
                n.hit = true;
                const cv::Point2f c(laneCx(n.lane), lineY());
                fx_.popup(c + cv::Point2f(0, -30.f * sc_),
                          perfect ? "MÜKƏMMƏL! +20" : "+10", perfect ? ui::col::GOLD : LANE_COLORS[n.lane],
                          int(24 * sc_));
                fx_.burst(c, LANE_COLORS[n.lane], 10);
                break;
            }
        }
        for (const auto& n : notes_)
            if (!n.hit && n.y < H_ + 60.f * sc_) keep.push_back(n);
        notes_.swap(keep);
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        // Zolaqlar
        for (int l = 0; l < LANES; ++l) {
            const cv::Rect r(int(laneCx(l) - laneW() / 2), int(0.16f * H_), int(laneW()), int(0.80f * H_));
            ui::panel(img, r, LANE_COLORS[l] * 0.14, 0.5);
            ui::roundRect(img, r, int(10 * s), LANE_COLORS[l] * 0.9, std::max(1, int(2 * s)));
            const cv::Point t(int(laneCx(l)), lineY());
            cv::circle(img, t, int(26 * s), LANE_COLORS[l] * 0.35, -1, cv::LINE_AA);
            cv::circle(img, t, int(26 * s), LANE_COLORS[l], std::max(2, int(3 * s)), cv::LINE_AA);
        }
        cv::line(img, {int(0.06f * W_), lineY()}, {int(0.94f * W_), lineY()}, ui::col::WHITE, std::max(2, int(4 * s)),
                 cv::LINE_AA);
        // Notlar
        for (const auto& n : notes_) {
            if (n.hit) continue;
            const cv::Point c(int(laneCx(n.lane)), int(n.y));
            const int r = int(24 * s);
            cv::circle(img, c, r, LANE_COLORS[n.lane], -1, cv::LINE_AA);
            cv::circle(img, c, r, ui::col::WHITE, std::max(2, int(3 * s)), cv::LINE_AA);
            if (std::fabs(n.y - lineY()) < 0.15f * H_)
                ui::ring(img, c, r + int(10 * s), 1.f, ui::col::WHITE, std::max(2, int(3 * s)));
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"KOMBO: x" + std::to_string(combo_), ui::col::YELLOW},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

private:
    float laneCx(int l) const { return (0.14f + l * 0.24f) * W_; }
    float laneW() const { return 0.17f * W_; }
    int lineY() const { return int(0.82f * H_); }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, combo_ = 1;
    float timeLeft_ = ROUND_TIME, elapsed_ = 0, spawn_ = 0;
    std::vector<Note> notes_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeRhythmGame() { return std::make_unique<RhythmGame>(); }

}  // namespace ra
