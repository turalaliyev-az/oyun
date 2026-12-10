// Köstəbək Vurma: 3x3 çuxurdan köstəbəklər təsadüfi çıxır — əllə vur.
// Yaşıl +10, qızıl +30 (qısa müddət görünür), bomba -20. 45 saniyə.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 45.f;
constexpr int CELLS = 9;

struct Mole {
    int cell = 0;   // 0..8
    float t = 0;    // çıxandan bəri vaxt
    float life = 1; // görünmə müddəti (t > 0.15-dən sonra azalır)
    int kind = 0;   // 0 = normal, 1 = qızıl, 2 = bomba
};

class MoleGame : public Game {
public:
    const char* id() const override { return "kostebek"; }
    std::string title() const override { return "Köstəbək Vurma"; }
    std::string hint() const override {
        return "Çuxurlardan çıxan köstəbəkləri sürətlə vur. Qızıl köstəbək bonus, bomba xal aparır.";
    }
    cv::Scalar accent() const override { return {150, 200, 60}; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::circle(img, c + cv::Point(-r / 2, -r / 2), r / 4, accent(), -1, cv::LINE_AA);
        cv::circle(img, c + cv::Point(r / 2, -r / 2), r / 4, accent(), -1, cv::LINE_AA);
        cv::circle(img, c, r, {120, 90, 60}, -1, cv::LINE_AA);
        cv::circle(img, c + cv::Point(-r / 3, 0), r / 5, ui::col::WHITE, -1, cv::LINE_AA);
        cv::circle(img, c + cv::Point(r / 3, 0), r / 5, ui::col::WHITE, -1, cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        combo_ = 1;
        timeLeft_ = ROUND_TIME;
        spawn_ = 0.3f;
        moles_.clear();
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);

        const float interval = std::max(0.5f, 0.95f - (ROUND_TIME - timeLeft_) * 0.008f);
        spawn_ -= dt;
        if (spawn_ <= 0 && int(moles_.size()) < 3) {
            spawnMole();
            spawn_ = interval;
        }

        std::vector<Mole> keep;
        for (auto& m : moles_) {
            m.t += dt;
            bool hit = false;
            if (m.t > 0.12f) {
                const cv::Point2f c = cellCenter(m.cell);
                for (const auto& h : in.hands) {
                    if (!h.valid || dist(h.pos, c) > holeR() + 30.f * sc_) continue;
                    hit = true;
                    if (m.kind == 2) {
                        score_ = std::max(0, score_ - 20);
                        combo_ = 1;
                        fx_.popup(c, "-20", ui::col::RED, int(30 * sc_));
                    } else {
                        const int pts = m.kind == 1 ? 30 : 10;
                        const int gained = pts * std::min(combo_, 5);
                        score_ += gained;
                        ++combo_;
                        const cv::Scalar c2 = m.kind == 1 ? cv::Scalar(0, 215, 255) : accent();
                        fx_.popup(c, "+" + std::to_string(gained), c2, int(26 * sc_));
                    }
                    fx_.burst(c, m.kind == 2 ? cv::Scalar(45, 45, 235) : accent(), 10);
                    break;
                }
            }
            if (!hit) {
                if (m.t > 0.15f) m.life -= dt;
                if (m.life > 0) keep.push_back(m);
            }
        }
        moles_.swap(keep);
    }

    void draw(cv::Mat& img, const Input&) override {
        for (int k = 0; k < CELLS; ++k) {
            const cv::Point c = P(cellCenter(k));
            cv::ellipse(img, {c.x, c.y + int(14 * sc_)}, {int(holeR()), int(holeR() * 0.45f)}, 0, 0, 360, {60, 55, 50},
                        -1, cv::LINE_AA);
            cv::ellipse(img, {c.x, c.y + int(14 * sc_)}, {int(holeR()), int(holeR() * 0.45f)}, 0, 0, 360, {110, 100, 90},
                        2, cv::LINE_AA);
        }
        for (const auto& m : moles_) {
            const cv::Point2f cc = cellCenter(m.cell);
            const float pop = clampf(m.t / 0.15f, 0.f, 1.f);
            const cv::Point c = P(cc + cv::Point2f(0, (1.f - pop) * 2.f * moleR()));
            const int r = int(moleR() * (0.7f + 0.3f * pop));
            const cv::Scalar body = m.kind == 1 ? cv::Scalar(0, 215, 255)
                                                : (m.kind == 2 ? cv::Scalar(45, 45, 235) : cv::Scalar(120, 90, 60));
            cv::circle(img, c + cv::Point(-r / 2, -r), r / 3, body, -1, cv::LINE_AA);
            cv::circle(img, c + cv::Point(r / 2, -r), r / 3, body, -1, cv::LINE_AA);
            cv::circle(img, c, r, body, -1, cv::LINE_AA);
            cv::circle(img, c, r, ui::col::WHITE, std::max(2, int(3 * sc_)), cv::LINE_AA);
            if (m.kind == 2) {
                ui::textMid(img, "X", c, int(26 * sc_), ui::col::WHITE, true, false);
            } else {
                cv::circle(img, c + cv::Point(-r / 3, -r / 6), r / 5, ui::col::WHITE, -1, cv::LINE_AA);
                cv::circle(img, c + cv::Point(r / 3, -r / 6), r / 5, ui::col::WHITE, -1, cv::LINE_AA);
                cv::circle(img, c + cv::Point(-r / 3, -r / 6), r / 10, ui::col::BLACK, -1, cv::LINE_AA);
                cv::circle(img, c + cv::Point(r / 3, -r / 6), r / 10, ui::col::BLACK, -1, cv::LINE_AA);
                cv::circle(img, c + cv::Point(0, r / 4), r / 5, {50, 40, 90}, -1, cv::LINE_AA);
            }
            if (m.life < 0.6f)
                ui::ring(img, P(cc), int(holeR() + 12 * sc_), m.life / 0.6f, ui::col::WHITE, std::max(2, int(4 * sc_)));
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"KOMBO: x" + std::to_string(std::min(combo_, 5)), ui::col::YELLOW},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

private:
    cv::Point2f cellCenter(int k) const {
        const float cx[3] = {0.17f, 0.5f, 0.83f};
        const float cy[3] = {0.33f, 0.53f, 0.73f};
        return {cx[k % 3] * W_, cy[k / 3] * H_};
    }
    float holeR() const { return 56.f * sc_; }
    float moleR() const { return 40.f * sc_; }

    void spawnMole() {
        bool used[CELLS] = {};
        for (const auto& m : moles_) used[m.cell] = true;
        int freeCells[CELLS], n = 0;
        for (int k = 0; k < CELLS; ++k)
            if (!used[k]) freeCells[n++] = k;
        Mole m;
        m.cell = freeCells[rndi(0, n - 1)];
        const float u = rnd(0.f, 1.f);
        if (u < 0.18f) {
            m.kind = 2;
            m.life = 1.4f;
        } else if (u < 0.40f) {
            m.kind = 1;
            m.life = 1.1f;
        } else {
            m.kind = 0;
            m.life = 1.7f;
        }
        moles_.push_back(m);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, combo_ = 1;
    float timeLeft_ = ROUND_TIME, spawn_ = 0;
    std::vector<Mole> moles_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeMoleGame() { return std::make_unique<MoleGame>(); }

}  // namespace ra

