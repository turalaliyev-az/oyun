// Ultimatum Oyunu: 100 manatı bölüşdür, rəqib qəbul edib-etməməyə qərar verir.
// Rəqiblərin gizli "həddi" var; ədalətli təkliflər daha çox qəbul edilir. 5 raund.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr int ROUNDS = 5;
constexpr int TOTAL = 100;
const char* OFFER_LABELS[5] = {"10", "20", "30", "40", "50"};
const char* TYPES[4] = {"Rasional", "Səbirli", "Ədalətli", "Sərt"};
const int THRESHOLDS[4] = {1, 20, 40, 50};
const char* TYPE_DESC[4] = {"1-dən razıdır", "ən azı 20 istəyir", "ən azı 40 istəyir", "yalnız 50-ni qəbul edir"};

class UltimatumGame : public Game {
public:
    const char* id() const override { return "ultimatum"; }
    std::string title() const override { return "Ultimatum Oyunu"; }
    std::string hint() const override {
        return "100 manatı böl: rəqibə nə qədər təklif edirsən? Rəqib rədd etsə, heç kim heç nə almır.";
    }
    cv::Scalar accent() const override { return {250, 160, 90}; }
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
        acceptedCount_ = 0;
        fx_.clear();
        fx_.setScale(sc_);
        newRound();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        if (phase_ == CHOOSE) {
            for (int i = 0; i < 5; ++i)
                if (buttons_[i].update(in, dt, 0.8f, false)) {
                    offer(i);
                    break;
                }
        } else if (phase_ == REVEAL) {
            if (phaseT_ > 2.6f) {
                ++round_;
                if (round_ >= ROUNDS)
                    finished_ = true;
                else
                    newRound();
            }
        }
    }

    void onKey(int key) override {
        if (phase_ == CHOOSE && key >= '1' && key <= '5') offer(key - '1');
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        const int cx = W_ / 2;
        ui::textMid(img, "100 manatı böl", {cx, int(0.16f * H_)}, int(44 * s), ui::col::WHITE);
        const cv::Rect mine(int(0.22f * W_), int(0.26f * H_), int(0.24f * W_), int(0.16f * H_));
        const cv::Rect theirs(int(0.54f * W_), int(0.26f * H_), int(0.24f * W_), int(0.16f * H_));
        ui::panel(img, mine, ui::col::PANEL, 0.8, int(14 * s));
        ui::panel(img, theirs, ui::col::PANEL, 0.8, int(14 * s));
        ui::roundRect(img, mine, int(14 * s), ui::col::GREEN, std::max(2, int(3 * s)));
        ui::roundRect(img, theirs, int(14 * s), accent(), std::max(2, int(3 * s)));
        ui::textMid(img, "SƏN", {mine.x + mine.width / 2, mine.y + int(20 * s)}, int(20 * s), ui::col::GREEN);
        ui::textMid(img, "RƏQİB", {theirs.x + theirs.width / 2, theirs.y + int(20 * s)}, int(20 * s), accent());
        if (offer_ >= 0) {
            const int amt = OFFER_VALUES[offer_];
            ui::textMid(img, std::to_string(TOTAL - amt), {mine.x + mine.width / 2, mine.y + mine.height / 2},
                        int(40 * s), ui::col::WHITE);
            ui::textMid(img, std::to_string(amt), {theirs.x + theirs.width / 2, theirs.y + theirs.height / 2},
                        int(40 * s), ui::col::WHITE);
        } else {
            ui::textMid(img, "?", {mine.x + mine.width / 2, mine.y + mine.height / 2}, int(40 * s), ui::col::GREY);
            ui::textMid(img, "?", {theirs.x + theirs.width / 2, theirs.y + theirs.height / 2}, int(40 * s),
                        ui::col::GREY);
        }
        if (phase_ == CHOOSE) {
            ui::textMid(img, "Rəqibə nə qədər təklif edirsən?", {cx, int(0.48f * H_)}, int(24 * s), ui::col::YELLOW);
            for (int i = 0; i < 5; ++i) {
                buttons_[i].rect = cv::Rect(int(0.10f * W_) + i * int(0.165f * W_), int(0.56f * H_),
                                            int(0.13f * W_), int(0.14f * H_));
                ui::button(img, buttons_[i], OFFER_LABELS[i], accent(), int(30 * s));
            }
            ui::textMid(img, "1-5 düymələri də seçim edir", {cx, int(0.76f * H_)}, int(16 * s), ui::col::GREY, false);
        } else {
            const bool ok = accepted_;
            ui::textMid(img, ok ? "QƏBUL ETDİ" : "RƏDD ETDİ", {cx, int(0.48f * H_)}, int(46 * s),
                        ok ? ui::col::GREEN : ui::col::RED);
            ui::textMid(img, cv::format("Rəqib tipi: %s (%s)", TYPES[type_], TYPE_DESC[type_]), {cx, int(0.56f * H_)},
                        int(22 * s), ui::col::WHITE, false);
            ui::textMid(img, ok ? cv::format("Sənin payın: %d", TOTAL - OFFER_VALUES[offer_]) : "Heç kim heç nə almadı",
                        {cx, int(0.64f * H_)}, int(26 * s), ui::col::YELLOW);
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("RAUND: %d/%d", std::min(round_ + 1, ROUNDS), ROUNDS), accent()},
                      {"QƏBUL: " + std::to_string(acceptedCount_), ui::col::GREEN}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("%d/%d raundda qəbul olundu. Rasional rəqib istənilən müsbət təklifi qəbul edər, "
                          "amma real insanlar ədalətsiz təklifi rədd edib \"cəzalandırır\" — ədalət hissi "
                          "iqtisadi qərarlara təsir edir.",
                          acceptedCount_, ROUNDS);
    }

private:
    enum Phase { CHOOSE, REVEAL };
    static constexpr int OFFER_VALUES[5] = {10, 20, 30, 40, 50};

    void newRound() {
        type_ = rndi(0, 3);
        offer_ = -1;
        accepted_ = false;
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

    void offer(int i) {
        offer_ = i;
        accepted_ = OFFER_VALUES[i] >= THRESHOLDS[type_];
        if (accepted_) {
            ++acceptedCount_;
            score_ += TOTAL - OFFER_VALUES[i];
            fx_.burst({W_ * 0.5f, H_ * 0.42f}, ui::col::GREEN, 18, 1.2f);
        }
        go(REVEAL);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, round_ = 0, acceptedCount_ = 0, type_ = 0, offer_ = -1;
    bool accepted_ = false, finished_ = false;
    float phaseT_ = 0;
    Phase phase_ = CHOOSE;
    std::array<ui::HoverButton, 5> buttons_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeUltimatumGame() { return std::make_unique<UltimatumGame>(); }

}  // namespace ra

