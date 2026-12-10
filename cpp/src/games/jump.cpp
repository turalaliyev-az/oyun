// Tullanma: şaquli tullanma hündürlüyü havada qalma müddətindən ölçülür: h = g·t²/8.
// Bu üsul kameranın məsafəsindən asılı deyil (idman tətbiqləri də belə ölçür).
// Topuqların müəyyən səviyyədən yuxarı qalxdığı və geri endiyi anlar (kadrlar arasında interpolyasiya
// ilə) tapılır; o səviyyədən yuxarıda keçən vaxt parabola düsturu ilə tam uçuş vaxtına çevrilir.
// 3 cəhd, ən yaxşısı nəticədir.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

namespace ra {
namespace {

constexpr int JUMP_ATTEMPTS = 3;
constexpr float GRAVITY = 9.81f;

const char* jumpRating(float cm) {
    if (cm < 20) return "zəif";
    if (cm < 30) return "orta";
    if (cm < 40) return "yaxşı";
    if (cm < 55) return "çox yaxşı";
    return "əla";
}

class JumpGame : public Game {
public:
    const char* id() const override { return "tullanma"; }
    std::string title() const override { return "Tullanma"; }
    std::string hint() const override { return "Yerində bacardığın qədər yüksəyə tullan. Hündürlük santimetrlə ölçülür."; }
    cv::Scalar accent() const override { return {255, 170, 90}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = [] {
            Figure cm = withLegs(withArms(stand(), -130, -120, -50, -60), -125, -95, -55, -85);  // dizlər bükülür
            cm.drop = 0.55f;
            Figure air = withArms(stand(), 120, 110, 60, 70);  // qollar V şəklində yuxarı, havada
            air.y = -0.8f;
            Figure land = withLegs(stand(), -110, -95, -70, -85);
            land.drop = 0.3f;
            return Anim().key(stand(), 0.35f, 0.5f).key(cm, 0.22f, 0.12f).key(air, 0.3f, 0.12f).key(land, 0.35f, 0.15f);
        }();
        panel(img, r, A, t, accent(), "Necə edilir?",
              {"Dizlərini bük, qollarını yellə və yuxarı tullan", "Hündürlük havada qalma müddətindən ölçülür"}, accent(),
              accent(), [this](cv::Mat& m, const Joints& j, float) {
                  const float footY = std::max(j.foot[0].y, j.foot[1].y);
                  if (j.ground.y - footY < 0.1f * j.u) return;  // yerdədir
                  const int x = int(j.ground.x + 1.6f * j.u);
                  cv::arrowedLine(m, {x, int(j.ground.y)}, {x, int(footY)}, accent(), std::max(2, int(j.u / 10)), cv::LINE_AA, 0, 0.3);
                  cv::arrowedLine(m, {x, int(footY)}, {x, int(j.ground.y)}, accent(), std::max(2, int(j.u / 10)), cv::LINE_AA, 0, 0.3);
              });
    }
    std::string scoreName() const override { return "Hündürlük"; }
    std::string formatScore(int s) const override { return s > 0 ? cv::format("%d sm", s) : "—"; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const int t = std::max(1, r / 14);
        const cv::Point2f o(c.x - 0.2f * r, c.y - 0.15f * r);
        cv::circle(img, P(o + cv::Point2f(0, -0.55f * r)), r / 6, ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0, -0.38f * r)), P(o + cv::Point2f(0, 0.2f * r)), ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0, -0.3f * r)), P(o + cv::Point2f(-0.3f * r, -0.6f * r)), ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0, -0.3f * r)), P(o + cv::Point2f(0.3f * r, -0.6f * r)), ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0, 0.2f * r)), P(o + cv::Point2f(-0.2f * r, 0.5f * r)), ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, P(o + cv::Point2f(0, 0.2f * r)), P(o + cv::Point2f(0.2f * r, 0.5f * r)), ui::col::WHITE, t, cv::LINE_AA);
        cv::line(img, {c.x - r, c.y + r * 4 / 5}, {c.x + r / 2, c.y + r * 4 / 5}, {150, 150, 150}, t, cv::LINE_AA);
        cv::arrowedLine(img, {c.x + r * 2 / 3, c.y + r / 2}, {c.x + r * 2 / 3, c.y - r * 2 / 3}, accent(),
                        std::max(2, r / 8), cv::LINE_AA, 0, 0.35);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        attempts_.clear();
        lastCm_ = -1;
        baseline_ = -1;
        done_ = false;
        legsOk_ = true;  // ilk update-ə qədər (məs. geri sayımda) "ayaqlar görünmür" yazılmasın
        t_ = 0;
        fx_.clear();
        fx_.setScale(sc_);
        go(Phase::CALIB);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        t_ += dt;
        phaseT_ += dt;
        const Pose& p = in.pose;
        legsOk_ = p.ok(L_ANKLE) && p.ok(R_ANKLE) && p.ok(L_SHOULDER) && p.ok(R_SHOULDER);
        if (!legsOk_) {
            stillT_ = 0;
            if (phase_ == Phase::AIR) go(Phase::READY);  // izləmə itdi: bu cəhd sayılmır
            return;
        }
        const float ankleY = 0.5f * (p.kp[L_ANKLE].y + p.kp[R_ANKLE].y);
        const float lowRise = baseline_ < 0 ? 0.f : baseline_ - std::max(p.kp[L_ANKLE].y, p.kp[R_ANKLE].y);
        const float shY = 0.5f * (p.kp[L_SHOULDER].y + p.kp[R_SHOULDER].y);
        // Hərəkətsizlik: topuqlar yumşaldılmış dəyərdən az fərqlənir
        ema_ = ema_ <= 0 ? ankleY : ema_ + (ankleY - ema_) * std::min(1.f, 6 * dt);
        const float scale = std::max(50.f, (baseline_ > 0 ? baseline_ : ankleY) - shY);  // çiyindən topuğa
        const bool still = std::fabs(ankleY - ema_) < 0.012f * scale;
        stillT_ = still ? stillT_ + dt : 0.f;
        const float thr = 0.05f * scale;  // ~7 sm: bu səviyyədən yuxarı = havadadır

        switch (phase_) {
            case Phase::CALIB:
                if (stillT_ > 1.0f) {
                    baseline_ = ema_;
                    prevRise_ = 0;
                    go(Phase::READY);
                }
                break;
            case Phase::READY:
                // Dayanarkən başlanğıc səviyyəni yavaş-yavaş yenilə (oyunçu bir az yerini dəyişə bilər)
                if (still && std::fabs(lowRise) < thr * 0.5f) baseline_ += (ema_ - baseline_) * std::min(1.f, 1.0f * dt);
                if (lowRise > thr) {  // hər iki topuq yerdən ayrıldı
                    const float frac = clampf((thr - prevRise_) / std::max(1e-3f, lowRise - prevRise_), 0.f, 1.f);
                    tUp_ = t_ - dt + frac * dt;
                    peak_ = lowRise;
                    go(Phase::AIR);
                }
                break;
            case Phase::AIR:
                peak_ = std::max(peak_, lowRise);
                if (lowRise < thr) {  // yerə endi
                    const float frac = clampf((prevRise_ - thr) / std::max(1e-3f, prevRise_ - lowRise), 0.f, 1.f);
                    const float tAbove = (t_ - dt + frac * dt) - tUp_;
                    // Parabola: h(t) səviyyəsindən yuxarı vaxt = tam vaxt · sqrt(1 − thr/zirvə)
                    const float ratio = thr / std::max(peak_, thr * 1.02f);
                    const float flight = tAbove / std::sqrt(std::max(0.05f, 1.f - ratio));
                    if (flight > 0.12f && flight < 1.1f) {
                        lastCm_ = GRAVITY * flight * flight / 8.f * 100.f;
                        attempts_.push_back(lastCm_);
                        fx_.burst({W_ * 0.5f, H_ * 0.35f}, accent(), 24, 1.3f);
                    } else {
                        lastCm_ = -1;
                        fx_.popup({W_ * 0.5f, H_ * 0.4f}, "Tullanma tanınmadı", ui::col::YELLOW, int(30 * sc_));
                    }
                    go(Phase::LANDED);
                } else if (phaseT_ > 1.5f) {  // çox uzun "uçuş" = izləmə xətası
                    go(Phase::READY);
                }
                break;
            case Phase::LANDED:
                if (phaseT_ > 1.8f && stillT_ > 0.5f) {
                    if (int(attempts_.size()) >= JUMP_ATTEMPTS) done_ = true;
                    else go(Phase::READY);
                }
                break;
        }
        prevRise_ = lowRise;
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        const int cx = W_ / 2, ty = ui::hudHeight(img) + int(36 * s);
        switch (phase_) {
            case Phase::CALIB:
                drawDemo(img, cv::Rect(int(16 * sc_), ui::hudHeight(img) + int(16 * sc_), int(0.24f * W_), int(0.5f * H_)), t_);
                ui::textMid(img, "Dik dur, tərpənmə — ölçmə hazırlanır", {cx, ty}, int(28 * s), ui::col::YELLOW);
                if (legsOk_) ui::ring(img, {cx, int(0.4f * H_)}, int(40 * s), stillT_ / 1.0f, accent(), std::max(3, int(6 * s)));
                break;
            case Phase::READY:
                drawDemo(img, cv::Rect(int(16 * sc_), ui::hudHeight(img) + int(16 * sc_), int(0.24f * W_), int(0.5f * H_)), t_);
                ui::textMid(img, cv::format("Cəhd %d/%d: TULLAN!", int(attempts_.size()) + 1, JUMP_ATTEMPTS), {cx, ty},
                            int(32 * s), accent());
                break;
            case Phase::AIR:
                ui::textMid(img, "...", {cx, ty}, int(32 * s), ui::col::WHITE);
                break;
            case Phase::LANDED:
                if (lastCm_ > 0) {
                    ui::textMid(img, cv::format("%d sm", int(lastCm_ + 0.5f)), {cx, int(0.36f * H_)}, int(80 * s),
                                ui::col::WHITE);
                    ui::textMid(img, jumpRating(lastCm_), {cx, int(0.36f * H_) + int(60 * s)}, int(28 * s), accent());
                }
                if (stillT_ < 0.5f && phaseT_ > 1.8f)
                    ui::textMid(img, "Dik dur...", {cx, ty}, int(24 * s), ui::col::GREY);
                break;
        }
        drawMeter(img);
        if (in.pose.valid && !legsOk_) sport::legsHint(img);
        fx_.draw(img);
        const float best = attempts_.empty() ? 0.f : *std::max_element(attempts_.begin(), attempts_.end());
        ui::hud(img, {{cv::format("CƏHD: %d/%d", std::min(int(attempts_.size()) + 1, JUMP_ATTEMPTS), JUMP_ATTEMPTS),
                       ui::col::WHITE},
                      {lastCm_ > 0 ? cv::format("SON: %d sm", int(lastCm_ + 0.5f)) : std::string("SON: —"), accent()},
                      {best > 0 ? cv::format("ƏN YAXŞI: %d sm", int(best + 0.5f)) : std::string("ƏN YAXŞI: —"),
                       ui::col::GREEN}});
    }

    bool finished() const override { return done_; }
    int score() const override {
        return attempts_.empty() ? 0 : int(*std::max_element(attempts_.begin(), attempts_.end()) + 0.5f);
    }

    std::string resultNote() const override {
        if (attempts_.empty()) return "Tullanma ölçülmədi. Bütün bədənin (topuqlar da) kamerada görünməlidir.";
        std::string list;
        for (size_t i = 0; i < attempts_.size(); ++i) list += cv::format("%s%d", i ? ", " : "", int(attempts_[i] + 0.5f));
        return cv::format("Ən yaxşı %d sm (%s); cəhdlər: %s sm. Hündürlük havada qalma müddətindən hesablanır "
                          "(h = g·t²/8), məsafədən asılı deyil. Qolları yelləyib dizləri bükmək nəticəni artırır.",
                          score(), jumpRating(float(score())), list.c_str());
    }

private:
    enum class Phase { CALIB, READY, AIR, LANDED };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
    }

    // Sağda 0–70 sm şkala: cəhdlər üfüqi xətlərlə
    void drawMeter(cv::Mat& img) const {
        const float s = sc_;
        cv::Rect r(int(0.85f * W_), int(0.2f * H_), int(0.11f * W_), int(0.6f * H_));
        ui::panel(img, r, ui::col::PANEL, 0.75, int(12 * s));
        const int x0 = r.x + int(0.35f * r.width), x1 = r.x + r.width - int(10 * s);
        const int top = r.y + int(20 * s), bot = r.y + r.height - int(16 * s);
        auto yOf = [&](float cm) { return int(bot - (bot - top) * std::min(cm, 70.f) / 70.f); };
        for (int cm = 0; cm <= 70; cm += 10) {
            cv::line(img, {x0 - int(6 * s), yOf(float(cm))}, {x0, yOf(float(cm))}, ui::col::GREY, 1);
            ui::text(img, std::to_string(cm), {r.x + int(6 * s), yOf(float(cm)) + int(5 * s)}, int(13 * s), ui::col::GREY,
                     ui::LEFT, false, false);
        }
        cv::line(img, {x0, top}, {x0, bot}, ui::col::GREY, 1);
        for (size_t i = 0; i < attempts_.size(); ++i) {
            const bool last = i + 1 == attempts_.size();
            cv::line(img, {x0, yOf(attempts_[i])}, {x1, yOf(attempts_[i])}, last ? accent() : ui::col::WHITE,
                     std::max(2, int((last ? 4 : 2) * s)), cv::LINE_AA);
        }
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    std::vector<float> attempts_;
    float lastCm_ = -1, baseline_ = -1, ema_ = -1, prevRise_ = 0, peak_ = 0, tUp_ = 0, t_ = 0, phaseT_ = 0, stillT_ = 0;
    bool done_ = false, legsOk_ = false;
    Phase phase_ = Phase::CALIB;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeJumpGame() { return std::make_unique<JumpGame>(); }

}  // namespace ra
