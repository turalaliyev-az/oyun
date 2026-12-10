// Qəpik Atma (Matching Pennies): hər iki tərəf gizli üz seçir. Üzlər eyni olsa sən qazanırsan.
// AI vərdişlərini öyrənir — ən yaxşı strategiya 1/2 ehtimalla təsadüfi oynamaqdır. 15 raund.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr int ROUNDS = 15;
const char* SIDES[2] = {"YAZI", "LOQO"};

class PenniesGame : public Game {
public:
    const char* id() const override { return "qepik"; }
    std::string title() const override { return "Qəpik Atma"; }
    std::string hint() const override {
        return "Yazı və ya Loqo seç. AI-nin seçimi ilə eyni olsa qazanırsan (hər raund +10).";
    }
    cv::Scalar accent() const override { return {230, 230, 100}; }
    int category() const override { return 1; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::circle(img, c, r, accent(), -1, cv::LINE_AA);
        cv::circle(img, c, r, ui::col::WHITE, std::max(2, r / 10), cv::LINE_AA);
        cv::line(img, {c.x, c.y - r}, {c.x, c.y + r}, ui::col::WHITE, std::max(2, r / 8), cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        round_ = 0;
        wins_ = 0;
        freq_[0] = freq_[1] = 1.f;
        hist_.clear();
        fx_.clear();
        fx_.setScale(sc_);
        newRound();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        if (phase_ == CHOOSE) {
            for (int i = 0; i < 2; ++i)
                if (buttons_[i].update(in, dt, 0.8f, false)) {
                    choose(i);
                    break;
                }
        } else if (phase_ == REVEAL) {
            if (phaseT_ > 1.9f) {
                ++round_;
                if (round_ >= ROUNDS)
                    finished_ = true;
                else
                    newRound();
            }
        }
    }

    void onKey(int key) override {
        if (phase_ == CHOOSE && (key == '1' || key == '2')) choose(key - '1');
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        const int cx = W_ / 2;
        ui::textMid(img, "Üz seç: AI ilə eyni olsa qazanarsan", {cx, int(0.18f * H_)}, int(28 * s), ui::col::YELLOW);
        // İki böyük kart
        for (int i = 0; i < 2; ++i) {
            buttons_[i].rect = cv::Rect(int(0.24f * W_) + i * int(0.30f * W_), int(0.28f * H_), int(0.22f * W_),
                                        int(0.20f * H_));
            ui::button(img, buttons_[i], SIDES[i], accent(), int(36 * s));
        }
        if (phase_ == REVEAL) {
            const bool win = won_;
            ui::textMid(img, win ? "QAZANDIN! +10" : "AI QAZANDI", {cx, int(0.58f * H_)}, int(40 * s),
                        win ? ui::col::GREEN : ui::col::RED);
            ui::textMid(img, cv::format("Sən: %s    |    AI: %s", SIDES[my_], SIDES[ai_]), {cx, int(0.66f * H_)},
                        int(26 * s), ui::col::WHITE, false);
        } else {
            ui::textMid(img, "1 / 2 düymələri də seçim edir", {cx, int(0.58f * H_)}, int(16 * s), ui::col::GREY,
                        false);
        }
        // Nəticə zolağı
        const int d0 = int(0.14f * W_) + int(16 * s);
        const int dy = int(0.80f * H_);
        for (int i = 0; i < ROUNDS; ++i) {
            const cv::Point p(d0 + i * (int(0.06f * W_)), dy);
            const cv::Scalar c = i < int(hist_.size()) ? (hist_[i] ? ui::col::GREEN : ui::col::RED)
                                                       : cv::Scalar(80, 80, 80);
            cv::circle(img, p, int(10 * s), c, -1, cv::LINE_AA);
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("RAUND: %d/%d", std::min(round_ + 1, ROUNDS), ROUNDS), accent()},
                      {"QƏLƏBƏ: " + std::to_string(wins_), ui::col::GREEN}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("%d/%d raund qazandın. AI seçimlərini izləyir: ən yaxşı müdafiə hər üzü 1/2 ehtimalla "
                          "tam təsadüfi seçməkdir (qarışıq Nash tarazlığı) — proqnozlaşdırıla bilən oyunçu uduzur.",
                          wins_, ROUNDS);
    }

private:
    enum Phase { CHOOSE, REVEAL };

    void newRound() {
        my_ = -1;
        ai_ = -1;
        won_ = false;
        go(CHOOSE);
    }

    void go(Phase ph) {
        phase_ = ph;
        phaseT_ = 0;
        for (auto& b : buttons_) {
            b.progress = 0;
            b.armed = false;
        }
    }

    int predictAi() {
        // Oyunçunun ən çox seçdiyi üzün ƏKSİNİ seç (0.75 ehtimalla), bəzən təsadüfi
        const int likely = freq_[0] >= freq_[1] ? 0 : 1;
        if (rnd(0.f, 1.f) < 0.75f) return 1 - likely;
        return rndi(0, 1);
    }

    void choose(int i) {
        my_ = i;
        freq_[i] += 1.f;
        freq_[0] *= 0.98f;
        freq_[1] *= 0.98f;
        ai_ = predictAi();
        won_ = my_ == ai_;
        hist_.push_back(won_);
        if (won_) {
            ++wins_;
            score_ += 10;
            fx_.burst({W_ * 0.5f, H_ * 0.5f}, ui::col::GREEN, 14);
        }
        go(REVEAL);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, round_ = 0, wins_ = 0, my_ = -1, ai_ = -1;
    bool won_ = false, finished_ = false;
    float phaseT_ = 0, freq_[2] = {1.f, 1.f};
    Phase phase_ = CHOOSE;
    std::vector<bool> hist_;
    std::array<ui::HoverButton, 2> buttons_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makePenniesGame() { return std::make_unique<PenniesGame>(); }

}  // namespace ra
