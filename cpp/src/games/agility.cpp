// Çeviklik: ekranın iki tərəfində zolaq var. Yanan zolağa yan addımlarla keç (bədənin — ombanın
// ortası — zolağa girməlidir), sonra o biri tərəf yanır. 30 saniyədə neçə keçid edə bilərsən?
#include "games/sport_util.hpp"
#include "games/demo.hpp"

namespace ra {
namespace {

constexpr float AGILITY_TIME = 30.f;
constexpr float LANE_X[2] = {0.3f, 0.7f};  // zolaqların mərkəzi (ekran eninin hissəsi)
constexpr float LANE_HALF = 0.06f;

class AgilityGame : public Game {
public:
    const char* id() const override { return "ceviklik"; }
    std::string title() const override { return "Çeviklik"; }
    std::string hint() const override { return "Yan addımlarla yanan zolağa keç, sonra o biri tərəfə. 30 saniyədə neçə dəfə?"; }
    cv::Scalar accent() const override { return {150, 230, 90}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = [] {
            const Figure apart = withLegs(withArms(stand(), -125, -110, -55, -70), -115, -100, -65, -80);
            const float xs[8] = {-1.7f, -0.85f, 0, 0.85f, 1.7f, 0.85f, 0, -0.85f};
            Anim a;
            for (int i = 0; i < 8; ++i) {  // yan addım: ayaqlar növbə ilə aralı / bitişik
                Figure f = i % 2 == 0 ? apart : stand();
                f.x = xs[i];
                a.key(f, 0.22f, (i == 0 || i == 4) ? 0.3f : 0.f);
            }
            return a;
        }();
        const float D = A.duration();
        panel(img, r, A, t, accent(), "Necə edilir?",
              {"Yan addımlarla yanan zolağa keç", "Sonra o biri tərəfə — ayaqlarını çarpazlama"}, ui::col::WHITE, accent(), {},
              [this, D](cv::Mat& m, const Joints& j, float tt) {
                  const int active = std::fmod(tt, D) < D / 2 ? 1 : 0;  // əvvəl sağa, sonra sola
                  for (int i = 0; i < 2; ++i) {
                      const float x = j.ground.x + (i == 0 ? -1.7f : 1.7f) * j.u;
                      ui::panel(m, cv::Rect(P({x - 0.45f * j.u, j.ground.y - 5.2f * j.u}), P({x + 0.45f * j.u, j.ground.y})),
                                i == active ? accent() : cv::Scalar(90, 90, 90), i == active ? 0.45 : 0.25);
                  }
              });
    }
    std::string scoreName() const override { return "Nəticə"; }
    std::string formatScore(int s) const override { return s > 0 ? cv::format("%d keçid", s) : "—"; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::rectangle(img, cv::Rect(c.x - r, c.y - r, r / 2, 2 * r), accent(), -1);
        cv::rectangle(img, cv::Rect(c.x + r / 2, c.y - r, r / 2, 2 * r), {90, 90, 90}, -1);
        cv::arrowedLine(img, {c.x - r / 3, c.y}, {c.x + r / 3, c.y}, ui::col::WHITE, std::max(2, r / 8), cv::LINE_AA, 0, 0.4);
        cv::arrowedLine(img, {c.x + r / 3, c.y + r / 3}, {c.x - r / 3, c.y + r / 3}, ui::col::WHITE, std::max(2, r / 8),
                        cv::LINE_AA, 0, 0.4);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        count_ = 0;
        timeLeft_ = AGILITY_TIME;
        splits_.clear();
        done_ = false;
        fx_.clear();
        fx_.setScale(sc_);
        go(Phase::START);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        haveX_ = bodyX(in, x_);
        switch (phase_) {
            case Phase::START:  // ortada dur
                centerT_ = (haveX_ && std::fabs(x_ - 0.5f * W_) < 0.08f * W_) ? centerT_ + dt : 0.f;
                if (centerT_ > 0.6f) {
                    target_ = rndi(0, 1);
                    lastHit_ = 0;
                    elapsed_ = 0;
                    go(Phase::GO);
                }
                break;
            case Phase::GO:
                timeLeft_ = std::max(0.f, timeLeft_ - dt);
                elapsed_ += dt;
                if (haveX_ && std::fabs(x_ - LANE_X[target_] * W_) < LANE_HALF * W_) {
                    ++count_;
                    splits_.push_back(elapsed_ - lastHit_);
                    lastHit_ = elapsed_;
                    fx_.burst({x_, H_ * 0.5f}, accent(), 14);
                    fx_.popup({x_, H_ * 0.4f}, "+1", accent());
                    target_ = 1 - target_;
                }
                if (timeLeft_ <= 0) done_ = true;
                break;
        }
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        const int top = ui::hudHeight(img);
        // Zolaqlar: aktiv olan yanır
        ui::translucent(img, 0.35, [&](cv::Mat& o) {
            for (int i = 0; i < 2; ++i) {
                const bool act = phase_ == Phase::GO && i == target_;
                const int x0 = int((LANE_X[i] - LANE_HALF) * W_), x1 = int((LANE_X[i] + LANE_HALF) * W_);
                const cv::Scalar c = act ? accent() * (0.75 + 0.25 * std::sin(phaseT_ * 10)) : cv::Scalar(90, 90, 90);
                cv::rectangle(o, cv::Rect(x0, top, x1 - x0, H_ - top), c, -1);
            }
            if (phase_ == Phase::START)  // orta zona
                cv::rectangle(o, cv::Rect(int(0.42f * W_), top, int(0.16f * W_), H_ - top), ui::col::YELLOW, -1);
        });
        if (haveX_) {  // bədənin yeri
            cv::line(img, {int(x_), top}, {int(x_), H_}, ui::col::WHITE, std::max(2, int(3 * s)), cv::LINE_AA);
            if (phase_ == Phase::GO) {
                const int dir = LANE_X[target_] * W_ > x_ ? 1 : -1;
                cv::arrowedLine(img, {int(x_), int(0.55f * H_)}, {int(x_ + dir * 0.08f * W_), int(0.55f * H_)},
                                accent(), std::max(3, int(6 * s)), cv::LINE_AA, 0, 0.4);
            }
        }
        const int cx = W_ / 2, ty = top + int(36 * s);
        if (phase_ == Phase::START) {
            drawDemo(img, cv::Rect(int(16 * sc_), ui::hudHeight(img) + int(16 * sc_), int(0.24f * W_), int(0.5f * H_)), phaseT_);
            ui::textMid(img, "Ortadakı sarı zolaqda dur — başlayırıq", {cx, ty}, int(28 * s), ui::col::YELLOW);
            if (haveX_) ui::ring(img, {cx, int(0.4f * H_)}, int(40 * s), centerT_ / 0.6f, ui::col::YELLOW, std::max(3, int(6 * s)));
        } else {
            ui::textMid(img, std::to_string(count_), {cx, int(0.3f * H_)}, int(90 * s), ui::col::WHITE);
        }
        fx_.draw(img);
        ui::hud(img, {{"KEÇİD: " + std::to_string(count_), ui::col::WHITE},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", accent()},
                      {splits_.empty() ? std::string("ORTA: —") : cv::format("ORTA: %.2f san", avgSplit()), ui::col::GREEN}});
    }

    bool finished() const override { return done_; }
    int score() const override { return count_; }

    std::string resultNote() const override {
        if (splits_.empty()) return "Keçid olmadı. Bədəninin ortası (omba) yanan zolağa girməlidir.";
        const float best = *std::min_element(splits_.begin(), splits_.end());
        return cv::format("30 saniyədə %d keçid; bir keçid orta hesabla %.2f san, ən sürətlisi %.2f san. Yan addımla "
                          "hərəkət et, ayaqlarını çarpazlama, dizlərini bir az bükülü saxla.",
                          count_, avgSplit(), best);
    }

private:
    enum class Phase { START, GO };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
        centerT_ = 0;
    }

    float avgSplit() const {
        float a = 0;
        for (float v : splits_) a += v;
        return splits_.empty() ? 0.f : a / splits_.size();
    }

    // Bədənin ortası: omba (yoxdursa çiyinlər)
    static bool bodyX(const Input& in, float& x) {
        const Pose& p = in.pose;
        if (p.ok(L_HIP) && p.ok(R_HIP)) x = 0.5f * (p.kp[L_HIP].x + p.kp[R_HIP].x);
        else if (p.ok(L_SHOULDER) && p.ok(R_SHOULDER)) x = 0.5f * (p.kp[L_SHOULDER].x + p.kp[R_SHOULDER].x);
        else return false;
        return true;
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int count_ = 0, target_ = 0;
    float timeLeft_ = AGILITY_TIME, phaseT_ = 0, centerT_ = 0, elapsed_ = 0, lastHit_ = 0, x_ = 0;
    bool done_ = false, haveX_ = false;
    std::vector<float> splits_;
    Phase phase_ = Phase::START;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeAgilityGame() { return std::make_unique<AgilityGame>(); }

}  // namespace ra
