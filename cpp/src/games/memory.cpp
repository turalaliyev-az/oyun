// Yaddaş Ustası (Simon): işıq ardıcıllığını yadda saxla, əl ilə eyni qaydada təkrar et.
// Hər səviyyədə ardıcıllıq bir rəng uzanır. Səhv basmaq və ya gecikmək oyunu bitirir.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float INPUT_TIME = 8.f;   // təkrar üçün vaxt
constexpr float STEP = 0.7f;        // göstərmə mərhələsində hər işığın vaxtı
constexpr int PADS = 4;
const cv::Scalar PAD_COLORS[PADS] = {{100, 255, 120}, {60, 60, 255}, {0, 220, 255}, {230, 150, 60}};

class MemoryGame : public Game {
public:
    const char* id() const override { return "yaddas"; }
    std::string title() const override { return "Yaddaş Ustası"; }
    std::string hint() const override {
        return "Yanan rənglərin ardıcıllığını yadda saxla, sonra eyni qaydada təkrar et. Hər səviyyədə bir rəng artır.";
    }
    cv::Scalar accent() const override { return {0, 220, 255}; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const int g = std::max(2, r / 6);
        for (int i = 0; i < 4; ++i) {
            cv::Point p(c.x + (i % 2 ? r / 2 : -r / 2), c.y + (i / 2 ? r / 2 : -r / 2));
            cv::circle(img, p, r / 2, PAD_COLORS[i] * 0.6, -1, cv::LINE_AA);
            cv::circle(img, p, r / 2, PAD_COLORS[i], g, cv::LINE_AA);
        }
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        len_ = 3;
        finished_ = false;
        seq_.clear();
        fx_.clear();
        fx_.setScale(sc_);
        for (int i = 0; i < PADS; ++i) pads_[i].rect = padRect(i);
        nextLevel();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        if (phase_ == SHOW) {
            if (phaseT_ > (int(seq_.size()) + 1) * STEP) go(PLAY);
        } else if (phase_ == PLAY) {
            inputT_ -= dt;
            if (inputT_ <= 0) wrong(-1);
            for (int i = 0; i < PADS; ++i)
                if (pads_[i].update(in, dt, 0.35f, false)) press(i);
        } else if (phase_ == WRONG) {
            if (phaseT_ > 1.4f) finished_ = true;
        }
    }

    void onKey(int key) override {
        if (phase_ == PLAY && key >= '1' && key <= '4') press(key - '1');
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        for (int i = 0; i < PADS; ++i) {
            const cv::Rect r = pads_[i].rect;
            const bool lit = isLit(i);
            const bool wrongFlash = phase_ == WRONG && wrongPad_ == i && int(phaseT_ * 8) % 2 == 0;
            cv::Scalar fill = PAD_COLORS[i] * (lit ? 1.f : 0.22f);
            if (wrongFlash) fill = ui::col::RED;
            ui::panel(img, r, fill, lit || wrongFlash ? 0.85 : 0.6, int(20 * s));
            ui::roundRect(img, r, int(20 * s), lit || wrongFlash ? ui::col::WHITE : PAD_COLORS[i] * 0.9,
                          std::max(2, int((lit ? 4 : 2) * s)));
            if (pads_[i].hovered && phase_ == PLAY)
                ui::ring(img, {r.x + r.width / 2, r.y + r.height / 2}, r.width / 3, pads_[i].progress, ui::col::WHITE,
                         std::max(2, int(4 * s)));
        }
        const int hudH = ui::hudHeight(img);
        if (phase_ == SHOW) {
            ui::textMid(img, "DİQQƏTLƏ BAX...", {W_ / 2, hudH + int(26 * s)}, int(28 * s), ui::col::YELLOW);
        } else if (phase_ == PLAY) {
            ui::textMid(img, "İNDİ TƏKRAR ET", {W_ / 2, hudH + int(26 * s)}, int(28 * s), ui::col::GREEN);
            ui::textMid(img, cv::format("Təkrar: %d / %d", cursor_ + 1, int(seq_.size())), {W_ / 2, int(0.93f * H_)},
                        int(20 * s), ui::col::GREY, false);
        } else {
            ui::textMid(img, "SƏHV!", {W_ / 2, hudH + int(26 * s)}, int(40 * s), ui::col::RED);
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"SƏVİYYƏ: " + std::to_string(std::max(1, len_ - 2)), accent()},
                      {phase_ == PLAY ? "VAXT: " + std::to_string(int(std::ceil(inputT_))) + "s" : "VAXT: —",
                       ui::col::GREEN}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return score_; }

private:
    enum Phase { SHOW, PLAY, WRONG };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
        for (auto& b : pads_) {
            b.progress = 0;
            b.armed = false;
        }
    }

    void nextLevel() {
        seq_.push_back(rndi(0, PADS - 1));
        cursor_ = 0;
        inputT_ = INPUT_TIME;
        go(SHOW);
    }

    void press(int i) {
        if (seq_[cursor_] != i) {
            wrong(i);
            return;
        }
        fx_.burst(padCenter(i), PAD_COLORS[i], 8);
        ++cursor_;
        if (cursor_ >= int(seq_.size())) {
            const int gained = int(seq_.size()) * 10;
            score_ += gained;
            fx_.popup({W_ * 0.5f, 0.16f * H_}, "+" + std::to_string(gained), accent(), int(30 * sc_));
            nextLevel();
        }
    }

    void wrong(int pad) {
        wrongPad_ = pad;
        if (pad >= 0) fx_.burst(padCenter(pad), ui::col::RED, 12);
        go(WRONG);
    }

    bool isLit(int i) const {
        if (phase_ != SHOW) return false;
        const int step = int(phaseT_ / STEP);
        return step == i && step < int(seq_.size());
    }

    cv::Rect padRect(int i) const {
        const int pw = int(0.20f * W_), ph = int(0.24f * H_);
        const int x = int(0.32f * W_) + (i % 2) * int(0.36f * W_);
        const int y = int(0.28f * H_) + (i / 2) * int(0.30f * H_);
        return {x, y, pw, ph};
    }
    cv::Point2f padCenter(int i) const {
        const cv::Rect r = pads_[i].rect;
        return {float(r.x + r.width / 2), float(r.y + r.height / 2)};
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, len_ = 3, cursor_ = 0, wrongPad_ = -1;
    float phaseT_ = 0, inputT_ = INPUT_TIME;
    Phase phase_ = SHOW;
    bool finished_ = false;
    std::vector<int> seq_;
    std::array<ui::HoverButton, PADS> pads_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeMemoryGame() { return std::make_unique<MemoryGame>(); }

}  // namespace ra

