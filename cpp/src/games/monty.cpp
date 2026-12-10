// Monty Hall: 3 qapıdan birində maşın var. Seçimindən sonra aparıcı keçili qapını açır.
// Qalmaq yoxsa dəyişdirmək? Statistika yadda qalır. 6 raund.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr int ROUNDS = 6;
constexpr int DOORS = 3;

class MontyGame : public Game {
public:
    const char* id() const override { return "monti"; }
    std::string title() const override { return "Monty Hall"; }
    std::string hint() const override {
        return "Qapını seç, aparıcı boş qapını açacaq. Sonra qalmaq və ya dəyişdirmək qərarını ver.";
    }
    cv::Scalar accent() const override { return {160, 200, 255}; }
    int category() const override { return 1; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        for (int i = 0; i < 3; ++i) {
            const int x = c.x + (i - 1) * r;
            cv::rectangle(img, {x - r / 3, c.y - r / 2, 2 * r / 3, r}, accent(), std::max(1, r / 10), cv::LINE_AA);
        }
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        round_ = 0;
        cars_ = 0;
        stayW_ = stayN_ = swW_ = swN_ = 0;
        fx_.clear();
        fx_.setScale(sc_);
        newRound();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        if (phase_ == PICK) {
            for (int i = 0; i < DOORS; ++i)
                if (doors_[i].update(in, dt, 0.7f, false)) {
                    pick(i);
                    break;
                }
        } else if (phase_ == CHOICE) {
            if (stayBtn_.update(in, dt, 0.6f, false)) decide(true);
            else if (switchBtn_.update(in, dt, 0.6f, false)) decide(false);
            else if (phaseT_ > 6.f) decide(true);  // vaxt bitdi: qal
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
        if (phase_ == PICK && key >= '1' && key <= '3') pick(key - '1');
        if (phase_ == CHOICE && (key == '1' || key == '2')) decide(key == '1');
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        const int cx = W_ / 2;
        for (int i = 0; i < DOORS; ++i) {
            doors_[i].rect = doorRect(i);
            const cv::Rect r = doors_[i].rect;
            const bool opened = phase_ == REVEAL || (phase_ == CHOICE && i == open_);
            const bool chosenMark = i == pick_;
            cv::Scalar fill = accent() * (opened ? 0.25f : 0.6f);
            if (opened && phase_ == REVEAL && i == car_) fill = ui::col::GOLD * 0.8;
            ui::panel(img, r, fill, 0.8, int(14 * s));
            ui::roundRect(img, r, int(14 * s), chosenMark ? ui::col::WHITE : accent(), std::max(2, int(3 * s)));
            cv::circle(img, {r.x + r.width - int(26 * s), r.y + r.height / 2}, int(6 * s), ui::col::WHITE, -1,
                       cv::LINE_AA);
            ui::textMid(img, std::to_string(i + 1), {r.x + int(26 * s), r.y + int(26 * s)}, int(22 * s),
                        ui::col::WHITE, true, false);
            if (opened) {
                if (phase_ == REVEAL && i == car_) {
                    ui::textMid(img, "MAŞIN", {r.x + r.width / 2, r.y + r.height / 2}, int(30 * s), ui::col::GOLD);
                } else {
                    ui::textMid(img, "KEÇİ", {r.x + r.width / 2, r.y + r.height / 2}, int(28 * s), ui::col::GREY);
                }
            } else if (chosenMark) {
                ui::textMid(img, "SEÇİLDİ", {r.x + r.width / 2, r.y + r.height / 2}, int(24 * s), ui::col::WHITE,
                            false);
            }
        }
        if (phase_ == PICK) {
            ui::textMid(img, "Qapını seç", {cx, int(0.18f * H_)}, int(36 * s), ui::col::YELLOW);
        } else if (phase_ == CHOICE) {
            stayBtn_.rect = cv::Rect(int(0.32f * W_), int(0.76f * H_), int(0.16f * W_), int(0.12f * H_));
            switchBtn_.rect = cv::Rect(int(0.52f * W_), int(0.76f * H_), int(0.16f * W_), int(0.12f * H_));
            ui::textMid(img, cv::format("Aparıcı %d-ci qapını açdı: KEÇİ. İndi nə edirsən?", open_ + 1),
                        {cx, int(0.18f * H_)}, int(24 * s), ui::col::WHITE, false);
            ui::button(img, stayBtn_, "Qal", ui::col::GREEN, int(26 * s));
            ui::button(img, switchBtn_, "Dəyiş", ui::col::YELLOW, int(26 * s));
            ui::textMid(img, "1 / 2 düymələri də seçim edir", {cx, int(0.92f * H_)}, int(16 * s), ui::col::GREY, false);
        } else {
            ui::textMid(img, won_ ? "MAŞIN QAZANDIN! +100" : "KEÇİ...", {cx, int(0.18f * H_)}, int(40 * s),
                        won_ ? ui::col::GOLD : ui::col::GREY);
            ui::textMid(img, cv::format("Qalmaqla: %d/%d   |   Dəyişməklə: %d/%d", stayW_, stayN_, swW_, swN_),
                        {cx, int(0.76f * H_)}, int(22 * s), ui::col::WHITE, false);
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("RAUND: %d/%d", std::min(round_ + 1, ROUNDS), ROUNDS), accent()},
                      {"MAŞIN: " + std::to_string(cars_), ui::col::GOLD}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("Qalmaqla %d/%d, dəyişməklə %d/%d qazandın. Riyazi fakt: dəyişdirmək 2/3 ehtimalla "
                          "qazandırır, çünki ilk seçimin doğru olma ehtimalı 1/3-dür və aparıcı həmişə boş qapı açır.",
                          stayW_, stayN_, swW_, swN_);
    }

private:
    enum Phase { PICK, CHOICE, REVEAL };

    cv::Rect doorRect(int i) const {
        const int dw = int(0.20f * W_), dh = int(0.34f * H_);
        return {int(0.10f * W_) + i * int(0.30f * W_), int(0.30f * H_), dw, dh};
    }

    void newRound() {
        car_ = rndi(0, DOORS - 1);
        pick_ = -1;
        open_ = -1;
        won_ = false;
        go(PICK);
    }

    void go(Phase ph) {
        phase_ = ph;
        phaseT_ = 0;
        for (auto& b : doors_) {
            b.progress = 0;
            b.armed = false;
        }
        stayBtn_.progress = switchBtn_.progress = 0;
        stayBtn_.armed = switchBtn_.armed = false;
    }

    int hostOpens() const {
        for (int i = 0; i < DOORS; ++i)
            if (i != pick_ && i != car_) return i;
        return -1;
    }

    int otherDoor() const {
        for (int i = 0; i < DOORS; ++i)
            if (i != pick_ && i != open_) return i;
        return -1;
    }

    void pick(int i) {
        pick_ = i;
        open_ = hostOpens();
        go(CHOICE);
    }

    void decide(bool stay) {
        const int final = stay ? pick_ : otherDoor();
        won_ = final == car_;
        if (stay) {
            ++stayN_;
            if (won_) ++stayW_;
        } else {
            ++swN_;
            if (won_) ++swW_;
        }
        if (won_) {
            ++cars_;
            score_ += 100;
            fx_.burst({float(doorRect(car_).x + doorRect(car_).width / 2), 0.45f * H_}, ui::col::GOLD, 20, 1.4f);
        }
        go(REVEAL);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, round_ = 0, cars_ = 0;
    int car_ = 0, pick_ = -1, open_ = -1;
    int stayW_ = 0, stayN_ = 0, swW_ = 0, swN_ = 0;
    bool won_ = false, finished_ = false;
    float phaseT_ = 0;
    Phase phase_ = PICK;
    std::array<ui::HoverButton, DOORS> doors_;
    ui::HoverButton stayBtn_, switchBtn_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeMontyGame() { return std::make_unique<MontyGame>(); }

}  // namespace ra

