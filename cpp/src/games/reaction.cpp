// Reaksiya testi: əllərini sinənin qarşısında saxla, işıq yanan kimi ona toxun. 12 cəhd.
// Ölçülən vaxt — hədəfin görünməsindən toxunuşa qədər (reaksiya + hərəkət). Gecikmə təsadüfidir,
// əllər vaxtından əvvəl tərpənsə "tez tərpəndin" sayılır və cəhd təkrarlanır.
// Qeyd: vaxta kameranın və AI-nın gecikməsi də daxildir (~50–100 ms), ona görə nəticələri eyni
// kompüterdə müqayisə etmək düzgündür.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <numeric>

namespace ra {
namespace {

constexpr int REACTION_TRIALS = 12;
constexpr float REACTION_TIMEOUT = 2.0f;  // bu müddətdə toxunmasan cəhd "gecikdi" sayılır

const char* reactionRating(float ms) {
    if (ms < 400) return "əla";
    if (ms < 500) return "yaxşı";
    if (ms < 650) return "orta";
    return "məşq lazımdır";
}

class ReactionGame : public Game {
public:
    const char* id() const override { return "reaksiya"; }
    std::string title() const override { return "Reaksiya testi"; }
    std::string hint() const override { return "Əllər sinədə: işıq yanan kimi ona toxun. Orta vaxtın ölçülür."; }
    cv::Scalar accent() const override { return {60, 230, 255}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Figure home = withArms(stand(), -93, 40, -87, 140);  // əllər sinənin qarşısında yan-yana
        static const Figure hit = withArms(stand(), -75, 45, 25, 20);      // əl işığa
        static const Anim A = Anim().key(home, 0.22f, 0.9f).key(hit, 0.5f, 0.35f);
        const float D = A.duration();
        panel(img, r, A, t, accent(), "Necə edilir?",
              {"Əllərini sinənin qarşısında saxla", "İşıq yananda ona mümkün qədər tez toxun"}, accent(), ui::col::WHITE,
              [D](cv::Mat& m, const Joints& j, float tt) {
                  const float c = std::fmod(tt, D);
                  if (c < 0.75f || c > 0.9f + 0.22f + 0.35f) return;  // işıq gözləmənin sonunda yanır
                  const cv::Point2f p = joints(j.ground, j.u, hit).hand[1];
                  cv::circle(m, P(p), int(0.42f * j.u), {60, 230, 255}, -1, cv::LINE_AA);
                  cv::circle(m, P(p), int(0.42f * j.u), ui::col::WHITE, std::max(1, int(j.u / 12)), cv::LINE_AA);
              });
    }
    std::string scoreName() const override { return "Orta vaxt"; }
    std::string formatScore(int s) const override {
        return s > 0 ? cv::format("%d ms", int(100000.f / s + 0.5f)) : "—";
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::circle(img, c, r * 3 / 4, accent(), -1, cv::LINE_AA);
        cv::circle(img, c, r, ui::col::WHITE, std::max(1, r / 12), cv::LINE_AA);
        std::vector<cv::Point> bolt{{c.x + r / 8, c.y - r / 2}, {c.x - r / 4, c.y + r / 10}, {c.x, c.y + r / 10},
                                    {c.x - r / 8, c.y + r / 2}, {c.x + r / 4, c.y - r / 10}, {c.x, c.y - r / 10}};
        cv::fillPoly(img, std::vector<std::vector<cv::Point>>{bolt}, {30, 30, 30}, cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        times_.clear();
        trial_ = misses_ = falseStarts_ = 0;
        done_ = false;
        lastMs_ = -1;
        fx_.clear();
        fx_.setScale(sc_);
        go(Phase::HOME);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        body(in);
        switch (phase_) {
            case Phase::HOME:  // əllər sinədə 0.4 san qalmalıdır
                homeT_ = handsHome(in, 1.0f) ? homeT_ + dt : 0.f;
                if (homeT_ > 0.4f) {
                    delay_ = rnd(1.0f, 2.6f);
                    go(Phase::WAIT);
                }
                break;
            case Phase::WAIT:
                if (!handsHome(in, 1.25f)) {  // işıq yanmamış tərpəndi
                    ++falseStarts_;
                    fx_.popup({W_ * 0.5f, H_ * 0.45f}, "Tez tərpəndin!", ui::col::RED, int(36 * sc_));
                    go(Phase::HOME);
                } else if (phaseT_ > delay_) {
                    placeTarget();
                    go(Phase::GO);
                }
                break;
            case Phase::GO: {
                bool hit = false;
                for (const auto& h : in.hands)
                    if (h.valid && dist(h.pos, target_) < targetR_ + 0.04f * H_) hit = true;
                if (hit) {
                    lastMs_ = phaseT_ * 1000.f;
                    times_.push_back(lastMs_);
                    fx_.burst(target_, accent(), 18, 1.2f);
                    go(Phase::RESULT);
                } else if (phaseT_ > REACTION_TIMEOUT) {
                    lastMs_ = -1;
                    ++misses_;
                    go(Phase::RESULT);
                }
                break;
            }
            case Phase::RESULT:
                if (phaseT_ > 1.0f) {
                    if (++trial_ >= REACTION_TRIALS) done_ = true;
                    else go(Phase::HOME);
                }
                break;
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        const int cx = W_ / 2, ty = ui::hudHeight(img) + int(36 * s);
        // Ev zonası (sinənin qarşısı)
        if (haveBody_ && phase_ != Phase::GO) {
            const bool home = handsHome(in, 1.0f);
            cv::circle(img, P(chest_), int(1.0f * sw_), home ? ui::col::GREEN : ui::col::GREY, std::max(2, int(3 * s)),
                       cv::LINE_AA);
        }
        switch (phase_) {
            case Phase::HOME:
                ui::textMid(img, "Əllərini sinənin qarşısına gətir", {cx, ty}, int(28 * s), ui::col::YELLOW);
                drawDemo(img, cv::Rect(int(16 * sc_), ui::hudHeight(img) + int(16 * sc_), int(0.24f * W_), int(0.5f * H_)), phaseT_);
                break;
            case Phase::WAIT:
                ui::textMid(img, "Hazır ol...", {cx, ty}, int(30 * s), ui::col::WHITE);
                break;
            case Phase::GO: {
                const float pulse = 1.f + 0.08f * std::sin(phaseT_ * 30);
                cv::circle(img, P(target_), int(targetR_ * pulse), accent(), -1, cv::LINE_AA);
                cv::circle(img, P(target_), int(targetR_ * pulse), ui::col::WHITE, std::max(2, int(4 * s)), cv::LINE_AA);
                ui::textMid(img, "TOXUN!", {cx, ty}, int(34 * s), accent());
                break;
            }
            case Phase::RESULT:
                if (lastMs_ > 0) {
                    ui::textMid(img, cv::format("%d ms", int(lastMs_)), {cx, int(0.4f * H_)}, int(72 * s), ui::col::WHITE);
                    ui::textMid(img, reactionRating(lastMs_), {cx, int(0.4f * H_) + int(56 * s)}, int(26 * s), accent());
                } else {
                    ui::textMid(img, "Gecikdin", {cx, int(0.4f * H_)}, int(56 * s), ui::col::RED);
                }
                break;
        }
        drawChart(img);
        fx_.draw(img);
        ui::hud(img, {{cv::format("CƏHD: %d/%d", std::min(trial_ + 1, REACTION_TRIALS), REACTION_TRIALS), ui::col::WHITE},
                      {lastMs_ > 0 ? cv::format("SON: %d ms", int(lastMs_)) : std::string("SON: —"), accent()},
                      {times_.empty() ? std::string("ORTA: —") : cv::format("ORTA: %d ms", int(avg())), ui::col::GREEN}});
    }

    bool finished() const override { return done_; }
    // Böyük = yaxşı olsun deyə: 100000 / orta ms (məs. 400 ms → 250). Ən az 6 uğurlu cəhd lazımdır.
    int score() const override { return int(times_.size()) >= 6 ? int(100000.f / avg() + 0.5f) : 0; }

    std::string resultNote() const override {
        if (times_.empty()) return "Uğurlu cəhd olmadı. Əllərini sinənin qarşısında saxla və işıq yanan kimi ona toxun.";
        const float best = *std::min_element(times_.begin(), times_.end());
        return cv::format("Orta %d ms (%s), ən yaxşı %d ms. %d cəhd gecikdi, %d dəfə tez tərpəndin. Vaxta kameranın "
                          "gecikməsi də daxildir — nəticələri eyni kompüterdə müqayisə et.",
                          int(avg()), reactionRating(avg()), int(best), misses_, falseStarts_);
    }

private:
    enum class Phase { HOME, WAIT, GO, RESULT };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
        homeT_ = 0;
    }

    float avg() const { return times_.empty() ? 0.f : std::accumulate(times_.begin(), times_.end(), 0.f) / times_.size(); }

    // Çiyinlərdən sinə nöqtəsi və ölçü
    void body(const Input& in) {
        const Pose& p = in.pose;
        haveBody_ = p.ok(L_SHOULDER) && p.ok(R_SHOULDER) && in.shoulderWidth > 10;
        if (!haveBody_) return;
        sw_ = in.shoulderWidth;
        shoulder_ = (p.kp[L_SHOULDER] + p.kp[R_SHOULDER]) * 0.5f;
        chest_ = shoulder_ + cv::Point2f(0, 0.9f * sw_);
    }

    // Görünən bütün əllər sinə zonasındadırmı (k — radius əmsalı)?
    bool handsHome(const Input& in, float k) const {
        if (!haveBody_) return false;
        int seen = 0;
        for (const auto& h : in.hands) {
            if (!h.valid) continue;
            ++seen;
            if (dist(h.pos, chest_) > k * sw_) return false;
        }
        return seen > 0;
    }

    // Hədəf: əlin çatdığı 4 yerdən biri (yuxarı/aşağı, sol/sağ)
    void placeTarget() {
        const int side = rndi(0, 1) ? 1 : -1, high = rndi(0, 1);
        const cv::Point2f off = high ? cv::Point2f(side * 1.9f * sw_, -0.2f * sw_) : cv::Point2f(side * 1.6f * sw_, 1.1f * sw_);
        targetR_ = std::max(0.45f * sw_, 0.05f * H_);
        target_ = shoulder_ + off;
        target_.x = clampf(target_.x, targetR_, W_ - targetR_);
        target_.y = clampf(target_.y, 64 * sc_ + targetR_, H_ - targetR_);  // üst paneldən aşağı
    }

    // Sağda hər cəhdin vaxtı sütunlarla
    void drawChart(cv::Mat& img) const {
        if (times_.empty()) return;
        const float s = sc_;
        cv::Rect r(int(0.82f * W_), int(0.24f * H_), int(0.16f * W_), int(0.42f * H_));
        ui::panel(img, r, ui::col::PANEL, 0.75, int(12 * s));
        ui::textMid(img, "Cəhdlər (ms)", {r.x + r.width / 2, r.y + int(18 * s)}, int(15 * s), ui::col::GREY, false);
        const int n = REACTION_TRIALS, bw = (r.width - int(16 * s)) / n, base = r.y + r.height - int(12 * s);
        const float maxMs = 1200.f;
        for (size_t i = 0; i < times_.size(); ++i) {
            const int h = int((r.height - int(44 * s)) * std::min(1.f, times_[i] / maxMs));
            cv::Scalar c = times_[i] < 400 ? ui::col::GREEN : (times_[i] < 650 ? ui::col::YELLOW : ui::col::RED);
            cv::rectangle(img, cv::Rect(r.x + int(8 * s) + int(i) * bw, base - h, std::max(1, bw - 2), h), c, -1);
        }
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    std::vector<float> times_;
    int trial_ = 0, misses_ = 0, falseStarts_ = 0;
    bool done_ = false, haveBody_ = false;
    float phaseT_ = 0, homeT_ = 0, delay_ = 1.5f, lastMs_ = -1, sw_ = 90, targetR_ = 40;
    cv::Point2f shoulder_, chest_, target_;
    Phase phase_ = Phase::HOME;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeReactionGame() { return std::make_unique<ReactionGame>(); }

}  // namespace ra
