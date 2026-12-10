// İctimai Sərvət: hər raund 10 qəpikdən neçəsini ortaq qazana qoyacaqsan?
// Ümumi qoyulan 1.6 dəfə artıb 4 oyunçuya bərabər bölünür. 5 raund.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr int ROUNDS = 5;
constexpr int TOKENS = 10;
const char* AI_NAMES[3] = {"Fribiter", "Altruist", "Tit-for-Tat"};
const char* AI_DESC[3] = {"həmişə 0 qoyur", "həmişə 10 qoyur", "əvvəlki orta payı qoyur"};

class PublicGoodsGame : public Game {
public:
    const char* id() const override { return "icimai"; }
    std::string title() const override { return "İctimai Sərvət"; }
    std::string hint() const override {
        return "10 qəpikdən nə qədərini ortaq qazana qoyursan? Cəmi 1.6 dəfə artıb hamıya bərabər bölünür.";
    }
    cv::Scalar accent() const override { return {120, 230, 200}; }
    int category() const override { return 1; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        for (int i = 0; i < 3; ++i) {
            cv::Point p(c.x + (i - 1) * r / 2, c.y + (i == 1 ? -r / 4 : r / 4));
            cv::circle(img, p, r / 2, accent(), -1, cv::LINE_AA);
            cv::circle(img, p, r / 2, ui::col::WHITE, std::max(1, r / 12), cv::LINE_AA);
        }
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        round_ = 0;
        prevAvg_ = 5.f;
        fx_.clear();
        fx_.setScale(sc_);
        newRound();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        if (phase_ == CHOOSE) {
            for (int i = 0; i < 3; ++i)
                if (buttons_[i].update(in, dt, 0.8f, false)) {
                    choose(CHOICE_VALUES[i]);
                    break;
                }
        } else if (phase_ == REVEAL) {
            if (phaseT_ > 3.8f) {
                ++round_;
                if (round_ >= ROUNDS)
                    finished_ = true;
                else
                    newRound();
            }
        }
    }

    void onKey(int key) override {
        if (phase_ == CHOOSE && key >= '1' && key <= '3') choose(CHOICE_VALUES[key - '1']);
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        const int cx = W_ / 2;
        ui::textMid(img, "Ortaq qazan", {cx, int(0.14f * H_)}, int(40 * s), ui::col::WHITE);
        ui::textMid(img, "Qoyulan cəmi x1.6 olub 4 oyunçuya bərabər bölünür", {cx, int(0.21f * H_)}, int(20 * s),
                    ui::col::GREY, false);
        if (phase_ == CHOOSE) {
            ui::textMid(img, cv::format("Sənin 10 qəpikin var. Nə qədər qoyursan? (raund %d/%d)",
                                        std::min(round_ + 1, ROUNDS), ROUNDS),
                        {cx, int(0.30f * H_)}, int(22 * s), ui::col::YELLOW, false);
            for (int i = 0; i < 3; ++i) {
                buttons_[i].rect = cv::Rect(int(0.30f * W_) + i * int(0.16f * W_), int(0.40f * H_), int(0.12f * W_),
                                            int(0.16f * H_));
                ui::button(img, buttons_[i], std::to_string(CHOICE_VALUES[i]), accent(), int(34 * s));
            }
            for (int i = 0; i < 3; ++i)
                ui::textMid(img, cv::format("%s — %s", AI_NAMES[i], AI_DESC[i]), {cx, int(0.64f * H_) + i * int(26 * s)},
                            int(18 * s), ui::col::GREY, false);
        } else {
            // Nəticə cədvəli
            ui::textMid(img, cv::format("Ortaq qazan: %d + %d + %d + %d = %d  (x1.6 → hərəyə %d)",
                                        my_, ai_[0], ai_[1], ai_[2], pool_, share_),
                        {cx, int(0.30f * H_)}, int(22 * s), ui::col::WHITE, false);
            ui::textMid(img, cv::format("Sən: qoydun %d, aldın %d", my_, myPay_), {cx, int(0.40f * H_)}, int(26 * s),
                        ui::col::GREEN);
            for (int i = 0; i < 3; ++i)
                ui::textMid(img, cv::format("%s: qoydu %d, aldı %d", AI_NAMES[i], ai_[i], aiPay_[i]),
                            {cx, int(0.48f * H_) + i * int(28 * s)}, int(20 * s), ui::col::WHITE, false);
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("RAUND: %d/%d", std::min(round_ + 1, ROUNDS), ROUNDS), accent()},
                      {"QƏPİK: " + std::to_string(score_), ui::col::GREEN}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("Cəmi %d qəpik qazandın. Hamı 10 qoysaydı hər raund 16 qazanardın. Fribiter fərdi "
                          "qazanır, amma hamı fribiter olsa hamı uduzur — ortaq sərvətdə əməkdaşlıq uzun müddətdə "
                          "hamıya fayda verir.",
                          score_);
    }

private:
    enum Phase { CHOOSE, REVEAL };
    static constexpr int CHOICE_VALUES[3] = {0, 5, 10};

    void newRound() {
        my_ = -1;
        pool_ = 0;
        share_ = 0;
        myPay_ = 0;
        for (int i = 0; i < 3; ++i) ai_[i] = aiPay_[i] = 0;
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

    void choose(int v) {
        my_ = v;
        ai_[0] = 0;
        ai_[1] = 10;
        const int tft = int(std::round(prevAvg_));
        ai_[2] = int(clampf(float(tft), 0.f, 10.f));
        pool_ = my_ + ai_[0] + ai_[1] + ai_[2];
        share_ = int(std::round(pool_ * 1.6 / 4.0));
        myPay_ = (TOKENS - my_) + share_;
        for (int i = 0; i < 3; ++i) aiPay_[i] = (TOKENS - ai_[i]) + share_;
        score_ += myPay_;
        prevAvg_ = pool_ / 4.f;
        fx_.popup({W_ * 0.5f, H_ * 0.30f}, "+" + std::to_string(myPay_), ui::col::GREEN, int(30 * sc_));
        go(REVEAL);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, round_ = 0, my_ = -1;
    int ai_[3] = {0, 0, 0}, aiPay_[3] = {0, 0, 0};
    int pool_ = 0, share_ = 0, myPay_ = 0;
    float prevAvg_ = 5.f, phaseT_ = 0;
    bool finished_ = false;
    Phase phase_ = CHOOSE;
    std::array<ui::HoverButton, 3> buttons_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makePublicGoodsGame() { return std::make_unique<PublicGoodsGame>(); }

}  // namespace ra

