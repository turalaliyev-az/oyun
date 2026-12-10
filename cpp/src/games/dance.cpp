// Rəqs Meydanı: yanan xanaya ayağını bas. 4 xana (sol, yuxarı, aşağı, sağ oxları);
// hədəf vaxtında basılmalıdır, sürət getdikcə artır. 45 saniyə.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 45.f;
constexpr int PADS = 4;

class DanceGame : public Game {
public:
    const char* id() const override { return "reqs"; }
    std::string title() const override { return "Rəqs Meydanı"; }
    std::string hint() const override {
        return "Yanan xananın üstünə ayağını bas: oxun istiqaməti fərq etmir, yerinə basmaq kifayətdir.";
    }
    cv::Scalar accent() const override { return {255, 120, 90}; }

    int category() const override { return 2; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = Anim()
                                  .key([] { Figure f = stand(); f.x = -1.3f; return f; }(), 0.4f, 0.3f)
                                  .key([] { Figure f = stand(); f.x = 1.3f; return f; }(), 0.4f, 0.3f);
        panel(img, r, A, t, accent(), "Necə oynanır?",
              {"Yanan xananın üstünə ayağını bas", "Oxun istiqaməti fərq etmir — yerinə basmaq kifayətdir"}, accent(),
              ui::col::WHITE, {},
              [this](cv::Mat& m, const Joints& j, float tt) {  // arxada: 4 xana, fiqurun altındakı yanır
                  const float u = j.u;
                  const Figure f = A.at(tt);
                  for (int i = 0; i < 4; ++i) {
                      const float x = (i - 1.5f) * 1.15f * u;
                      const int sx = int(j.ground.x + x), sy = int(j.ground.y - 0.15f * u), sz = int(0.85f * u);
                      const bool lit = std::fabs(f.x * u - x) < 0.55f * u;
                      const cv::Scalar col = lit ? accent() : cv::Scalar(70, 70, 70);
                      cv::rectangle(m, {sx - sz / 2, sy - sz, sz, sz}, col, lit ? -1 : std::max(1, int(0.05f * u)),
                                    cv::LINE_AA);
                  }
              });
    }


    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        for (int i = 0; i < 4; ++i) {
            cv::Point p(c.x + (i % 2 ? r / 2 : -r / 2), c.y + (i / 2 ? r / 2 : -r / 2));
            cv::rectangle(img, {p.x - r / 2, p.y - r / 2, r, r}, accent(), std::max(1, r / 8), cv::LINE_AA);
        }
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        combo_ = 1;
        timeLeft_ = ROUND_TIME;
        elapsed_ = 0;
        target_ = -1;
        targetLife_ = 0;
        targetMax_ = 1;
        spawn_ = 0.4f;
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);
        elapsed_ += dt;

        const Pose& p = in.pose;
        if (target_ >= 0) {
            targetLife_ -= dt;
            if (targetLife_ <= 0) {
                if (combo_ > 1) {
                    combo_ = 1;
                    fx_.popup(padCenter(target_), "qaçırdın", ui::col::GREY, int(24 * sc_));
                }
                target_ = -1;
                spawn_ = 0.35f;
            } else {
                const cv::Rect r = padRect(target_);
                const cv::Rect big(r.x - int(0.03f * W_), r.y - int(0.03f * H_), r.width + int(0.06f * W_),
                                   r.height + int(0.06f * H_));
                bool hit = false;
                const int ank[2] = {L_ANKLE, R_ANKLE};
                for (int i = 0; i < 2 && !hit; ++i)
                    if (p.ok(ank[i]) && big.contains(P(p.kp[ank[i]]))) hit = true;
                if (hit) {
                    score_ += 10;
                    ++combo_;
                    fx_.popup(padCenter(target_), "+10", accent(), int(26 * sc_));
                    fx_.burst(padCenter(target_), accent(), 10);
                    target_ = -1;
                    spawn_ = 0.35f;
                }
            }
        } else {
            spawn_ -= dt;
            if (spawn_ <= 0) {
                target_ = rndi(0, PADS - 1);
                targetMax_ = targetLife_ = std::max(0.75f, 1.1f - elapsed_ * 0.006f);
            }
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        for (int i = 0; i < PADS; ++i) {
            const cv::Rect r = padRect(i);
            const bool tgt = i == target_;
            ui::panel(img, r, tgt ? accent() : cv::Scalar(60, 60, 60), tgt ? 0.55 : 0.6, int(18 * s));
            ui::roundRect(img, r, int(18 * s), tgt ? accent() : ui::col::GREY, std::max(2, int((tgt ? 4 : 2) * s)));
            drawArrow(img, {r.x + r.width / 2, r.y + r.height / 2}, i, tgt ? ui::col::WHITE : ui::col::GREY);
            if (tgt)
                ui::ring(img, {r.x + r.width / 2, r.y + r.height / 2}, int(70 * s),
                         clampf(targetLife_ / targetMax_, 0.f, 1.f), ui::col::WHITE, std::max(2, int(5 * s)));
        }
        ui::textMid(img, "Ayaqlarını yanan xanaya bas!", {W_ / 2, int(0.30f * H_)}, int(26 * s), ui::col::YELLOW);
        if (in.pose.valid && !sport::legsVisible(in.pose)) sport::legsHint(img);
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"KOMBO: x" + std::to_string(combo_), ui::col::YELLOW},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

private:
    cv::Rect padRect(int i) const {
        const int pw = int(0.17f * W_), ph = int(0.20f * H_);
        return {int(0.10f * W_) + i * int(0.21f * W_), int(0.72f * H_), pw, ph};
    }
    cv::Point2f padCenter(int i) const {
        const cv::Rect r = padRect(i);
        return {float(r.x + r.width / 2), float(r.y + r.height / 2)};
    }

    void drawArrow(cv::Mat& img, cv::Point c, int dir, const cv::Scalar& col) const {
        const float s = sc_;
        const int l = int(26 * s), t = std::max(3, int(7 * s));
        cv::Point a(c), b(c);
        if (dir == 0) {  // sol
            a = c + cv::Point(l, 0);
            b = c + cv::Point(-l, 0);
        } else if (dir == 1) {  // yuxarı
            a = c + cv::Point(0, l);
            b = c + cv::Point(0, -l);
        } else if (dir == 2) {  // aşağı
            a = c + cv::Point(0, -l);
            b = c + cv::Point(0, l);
        } else {  // sağ
            a = c + cv::Point(-l, 0);
            b = c + cv::Point(l, 0);
        }
        cv::line(img, a, b, col, t, cv::LINE_AA);
        const int hl = int(12 * s);
        if (dir == 0) {
            cv::line(img, b, b + cv::Point(hl, -hl), col, t, cv::LINE_AA);
            cv::line(img, b, b + cv::Point(hl, hl), col, t, cv::LINE_AA);
        } else if (dir == 1) {
            cv::line(img, b, b + cv::Point(-hl, hl), col, t, cv::LINE_AA);
            cv::line(img, b, b + cv::Point(hl, hl), col, t, cv::LINE_AA);
        } else if (dir == 2) {
            cv::line(img, b, b + cv::Point(-hl, -hl), col, t, cv::LINE_AA);
            cv::line(img, b, b + cv::Point(hl, -hl), col, t, cv::LINE_AA);
        } else {
            cv::line(img, b, b + cv::Point(-hl, -hl), col, t, cv::LINE_AA);
            cv::line(img, b, b + cv::Point(-hl, hl), col, t, cv::LINE_AA);
        }
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, combo_ = 1, target_ = -1;
    float timeLeft_ = ROUND_TIME, elapsed_ = 0, targetLife_ = 0, targetMax_ = 1, spawn_ = 0;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeDanceGame() { return std::make_unique<DanceGame>(); }

}  // namespace ra

