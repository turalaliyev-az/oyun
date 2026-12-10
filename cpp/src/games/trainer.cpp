// Məşqçi: üç hərəkətin təkrarlarını sayır — çömbəlmə, ulduz tullanması, diz qaldırma.
// Hər hərəkətin hədəf sayı və vaxtı var. Təkrar yalnız tam hərəkətdə (aşağı → yuxarı) sayılır.
//
// Tanıma: çömbəlmə — diz bucağı (omba-diz-topuq); topuqlar görünmürsə omba hündürlüyünün enməsi.
//         ulduz tullanması — əllər başdan yuxarı + ayaqlar aralı → əllər aşağı + ayaqlar bitişik.
//         diz qaldırma — diz omba səviyyəsinə qalxır, ayaqlar növbə ilə.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

namespace ra {
namespace {

enum Kind { SQUAT = 0, JACK, KNEES };
constexpr int KIND_COUNT = 3;

struct Exercise {
    const char* name;
    const char* how;
    int target;
    float time;
};
const Exercise EXERCISES[KIND_COUNT] = {
    {"Çömbəlmə", "Dizlərini bük, ombanı aşağı endir, sonra qalx", 10, 45},
    {"Ulduz tullanması", "Əllər yuxarı + ayaqlar aralı, sonra geri", 12, 45},
    {"Diz qaldırma", "Dizlərini növbə ilə omba hündürlüyünə qaldır", 16, 40},
};

float kneeAngle(const Pose& p, int hip, int knee, int ankle) {
    cv::Point2f a = p.kp[hip] - p.kp[knee], b = p.kp[ankle] - p.kp[knee];
    float c = a.dot(b) / std::max(1e-3f, len(a) * len(b));
    return std::acos(clampf(c, -1.f, 1.f)) * 180.f / PI;
}

// Nümayiş fiquru: qol və ayaq bucaqları (dərəcə, 90 = yuxarı) + ombanın enməsi
struct Figure {
    float arms[4];    // sol çiyin→dirsək, sol dirsək→bilək, sağ ...
    float legs[4];    // sol omba→diz, sol diz→topuq, sağ ...
    float thigh[2];   // bud uzunluğu əmsalı (diz irəli qalxanda qısa görünür)
    float drop;       // ombanın enməsi (u vahidi ilə)
};
const Figure STAND = {{-100, -95, -80, -85}, {-95, -92, -85, -88}, {1, 1}, 0};
// Sol qolun bucaqları mənfi yazılıb (-180, -240): interpolyasiya qolu aşağıdan yana, sonra yuxarı
// aparsın, 0° (sağ) tərəfdən fırlanmasın.
const Figure POSES[KIND_COUNT][2] = {
    {STAND, {{-180, -180, 0, 0}, {-150, -95, -30, -85}, {1, 1}, 0.75f}},               // çömbəlmə
    {STAND, {{-240, -255, 60, 75}, {-118, -115, -62, -65}, {1, 1}, 0}},                 // ulduz tullanması
    {STAND, {{-100, -95, -80, -85}, {-90, -90, -85, -88}, {0.35f, 1}, 0}},              // diz (sol yuxarı)
};

Figure lerp(const Figure& a, const Figure& b, float t) {
    Figure f;
    for (int i = 0; i < 4; ++i) {
        f.arms[i] = a.arms[i] + (b.arms[i] - a.arms[i]) * t;
        f.legs[i] = a.legs[i] + (b.legs[i] - a.legs[i]) * t;
    }
    for (int i = 0; i < 2; ++i) f.thigh[i] = a.thigh[i] + (b.thigh[i] - a.thigh[i]) * t;
    f.drop = a.drop + (b.drop - a.drop) * t;
    return f;
}

void drawFigure(cv::Mat& img, cv::Point2f c, float u, const Figure& f, const cv::Scalar& col, int th) {
    auto dir = [](float d) { float r = d * PI / 180; return cv::Point2f(std::cos(r), -std::sin(r)); };
    const cv::Point2f down(0, f.drop * u);
    cv::Point2f neck = c + cv::Point2f(0, -1.2f * u) + down, pelvis = c + cv::Point2f(0, 0.5f * u) + down;
    cv::circle(img, P(neck + cv::Point2f(0, -0.5f * u)), int(0.38f * u), col, th, cv::LINE_AA);
    cv::line(img, P(neck), P(pelvis), col, th, cv::LINE_AA);
    for (int side = 0; side < 2; ++side) {
        const float sx = side == 0 ? -1.f : 1.f;
        cv::Point2f s = neck + cv::Point2f(sx * 0.55f * u, 0);
        cv::Point2f e = s + dir(f.arms[side * 2]) * (0.9f * u);
        cv::line(img, P(neck), P(s), col, th, cv::LINE_AA);
        cv::line(img, P(s), P(e), col, th, cv::LINE_AA);
        cv::line(img, P(e), P(e + dir(f.arms[side * 2 + 1]) * (0.8f * u)), col, th, cv::LINE_AA);
        cv::Point2f h = pelvis + cv::Point2f(sx * 0.3f * u, 0);
        cv::Point2f k = h + dir(f.legs[side * 2]) * (1.1f * u * f.thigh[side]);
        cv::line(img, P(pelvis), P(h), col, th, cv::LINE_AA);
        cv::line(img, P(h), P(k), col, th, cv::LINE_AA);
        cv::line(img, P(k), P(k + dir(f.legs[side * 2 + 1]) * (1.1f * u)), col, th, cv::LINE_AA);
    }
}

class TrainerGame : public Game {
public:
    const char* id() const override { return "mesqci"; }
    std::string title() const override { return "Məşqçi"; }
    std::string hint() const override {
        return "Çömbəl, tullan, dizini qaldır: hər hərəkətdə hədəf sayına vaxtında çat.";
    }
    cv::Scalar accent() const override { return {200, 230, 80}; }
    int category() const override { return 3; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        static const demo::Anim A = [] {
            demo::Figure sq = demo::withLegs(demo::withArms(demo::stand(), -180, -180, 0, 0), -150, -95, -30, -85);
            sq.drop = 0.75f;
            demo::Figure jk = demo::withLegs(demo::withArms(demo::stand(), -240, -255, 60, 75), -118, -115, -62, -65);
            demo::Figure k1 = demo::stand(), k2 = demo::stand();
            k1.thigh[0] = 0.35f;
            k1.legs[0] = -90;
            k2.thigh[1] = 0.35f;
            k2.legs[2] = -90;
            return demo::Anim().key(demo::stand(), 0.5f, 0.1f).key(sq, 0.5f, 0.2f).key(demo::stand(), 0.4f, 0.2f).key(jk, 0.4f, 0.2f)
                .key(demo::stand(), 0.3f, 0.1f).key(k1, 0.25f, 0.1f).key(demo::stand(), 0.25f, 0.1f).key(k2, 0.25f, 0.1f);
        }();
        demo::panel(img, r, A, t, accent(), "Necə edilir?",
              {"3 hərəkət: çömbəlmə, ulduz tullanması, diz qaldırma", "Hər birinin hədəf sayı və vaxtı var"}, accent(),
              accent());
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        float t = 0.5f + 0.5f * std::sin(float(cv::getTickCount()) / cv::getTickFrequency() * 3);
        drawFigure(img, cv::Point2f(c) + cv::Point2f(0, -0.1f * r), 0.32f * r, lerp(POSES[JACK][0], POSES[JACK][1], t),
                   accent(), std::max(1, r / 16));
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        ex_ = 0;
        totalReps_ = 0;
        completed_ = 0;
        finished_ = false;  // yenidən oynananda əvvəlki oyunun "bitdi" vəziyyəti qalmasın
        fx_.clear();
        fx_.setScale(sc_);
        startExercise();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        switch (phase_) {
            case Phase::INTRO:
                if (phaseT_ > 3.5f) go(Phase::ACTIVE);
                break;
            case Phase::ACTIVE: {
                timeLeft_ -= dt;
                if (detectRep(in, dt)) {
                    ++reps_;
                    ++totalReps_;
                    score_ += 10;
                    fx_.popup({W_ * 0.66f, H_ * 0.25f}, "+10", accent(), int(40 * sc_));
                    if (reps_ >= EXERCISES[ex_].target) {
                        int bonus = 50 + int(std::max(0.f, timeLeft_)) * 3;
                        score_ += bonus;
                        ++completed_;
                        success_ = true;
                        fx_.burst({W_ * 0.5f, H_ * 0.4f}, accent(), 30, 1.4f);
                        fx_.popup({W_ * 0.5f, H_ * 0.5f}, cv::format("ƏLA! bonus +%d", bonus), ui::col::GREEN,
                                  int(40 * sc_));
                        go(Phase::DONE);
                    }
                }
                if (phase_ == Phase::ACTIVE && timeLeft_ <= 0) {
                    success_ = false;
                    go(Phase::DONE);
                }
                break;
            }
            case Phase::DONE:
                if (phaseT_ > 2.0f) {
                    if (++ex_ >= KIND_COUNT) finished_ = true;
                    else startExercise();
                }
                break;
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        const Exercise& e = EXERCISES[std::min(ex_, KIND_COUNT - 1)];
        const int kind = std::min(ex_, KIND_COUNT - 1);
        // Sol tərəfdə nümayiş fiquru (davamlı hərəkət edir)
        cv::Rect demo(int(16 * s), ui::hudHeight(img) + int(16 * s), int(0.2f * W_), int(0.5f * H_));
        ui::panel(img, demo, ui::col::PANEL, 0.75, int(14 * s));
        float t = 0.5f - 0.5f * std::cos(phaseT_ * 2 * PI / 1.6f);
        Figure fig = lerp(POSES[kind][0], POSES[kind][1], t);
        if (kind == KNEES && std::fmod(phaseT_, 3.2f) > 1.6f) {  // diz qaldırmada ayaqlar növbə ilə
            std::swap(fig.thigh[0], fig.thigh[1]);
        }
        drawFigure(img, {demo.x + demo.width * 0.5f, demo.y + demo.height * 0.45f}, demo.height * 0.12f, fig, accent(),
                   std::max(2, int(3 * s)));
        ui::textMid(img, "Nümunə", {demo.x + demo.width / 2, demo.y + demo.height - int(18 * s)}, int(16 * s),
                    ui::col::GREY, false);

        const int cx = W_ / 2;
        if (phase_ == Phase::INTRO) {
            ui::textMid(img, cv::format("Hərəkət %d/%d", ex_ + 1, KIND_COUNT), {cx, int(0.24f * H_)}, int(22 * s),
                        ui::col::GREY);
            ui::textMid(img, e.name, {cx, int(0.33f * H_)}, int(52 * s), accent());
            ui::textMid(img, e.how, {cx, int(0.42f * H_)}, int(22 * s), ui::col::WHITE, false);
            ui::textMid(img, cv::format("Hədəf: %d dəfə, %d saniyə", e.target, int(e.time)), {cx, int(0.5f * H_)},
                        int(26 * s), ui::col::YELLOW);
            ui::textMid(img, std::to_string(std::max(1, 4 - int(phaseT_ + 0.5f))), {cx, int(0.63f * H_)}, int(80 * s),
                        ui::col::WHITE);
        } else {
            // Böyük sayğac və irəliləyiş zolağı
            ui::textMid(img, e.name, {cx, ui::hudHeight(img) + int(30 * s)}, int(28 * s), accent());
            ui::textMid(img, cv::format("%d / %d", reps_, e.target), {cx, int(0.25f * H_)}, int(72 * s), ui::col::WHITE);
            cv::Rect bar(int(0.3f * W_), int(0.32f * H_), int(0.4f * W_), int(14 * s));
            cv::rectangle(img, bar, {70, 70, 70}, -1);
            cv::rectangle(img, cv::Rect(bar.x, bar.y, int(bar.width * std::min(1.f, float(reps_) / e.target)), bar.height),
                          accent(), -1);
            if (phase_ == Phase::ACTIVE) {
                ui::textMid(img, cue_, {cx, int(0.4f * H_)}, int(30 * s), cueColor_);
                if (kind == SQUAT && depth_ >= 0) drawDepthGauge(img);
            } else {
                ui::textMid(img, success_ ? "Hədəfə çatdın!" : "Vaxt bitdi", {cx, int(0.42f * H_)}, int(36 * s),
                            success_ ? ui::col::GREEN : ui::col::YELLOW);
            }
            drawBodyLines(img, in);
        }
        if (in.pose.valid && !sport::legsVisible(in.pose)) sport::legsHint(img);
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("HƏRƏKƏT: %d/%d", std::min(ex_ + 1, KIND_COUNT), KIND_COUNT), accent()},
                      {"VAXT: " + std::to_string(int(std::ceil(std::max(0.f, timeLeft_)))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("Cəmi %d təkrar, %d/%d hərəkətdə hədəfə çatdın. Hər təkrar 10 xal, hədəfə çatmaq "
                          "50 xal + qalan hər saniyə üçün 3 xal verir.",
                          totalReps_, completed_, KIND_COUNT);
    }

private:
    enum class Phase { INTRO, ACTIVE, DONE };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
    }

    void startExercise() {
        reps_ = 0;
        timeLeft_ = EXERCISES[ex_].time;
        down_ = false;
        lastLeg_ = -1;
        standRise_[0] = standRise_[1] = -1;
        standHipY_ = -1;
        depth_ = -1;
        cue_ = "";
        go(Phase::INTRO);
    }

    void setCue(const char* c, const cv::Scalar& col) {
        cue_ = c;
        cueColor_ = col;
    }

    // Bir təkrar tamamlandısa true
    bool detectRep(const Input& in, float dt) {
        const Pose& p = in.pose;
        const float sw = in.shoulderWidth;
        depth_ = -1;
        if (!p.valid || sw < 10) {
            setCue("", ui::col::WHITE);
            return false;
        }
        const float shY = 0.5f * (p.kp[L_SHOULDER].y + p.kp[R_SHOULDER].y);
        switch (ex_) {
            case SQUAT: {
                if (!p.ok(L_HIP) || !p.ok(R_HIP)) return false;
                const float hipY = 0.5f * (p.kp[L_HIP].y + p.kp[R_HIP].y);
                float d;  // 0 = ayaq üstə, 1 = tam çömbəlmə
                const bool angles = p.ok(L_KNEE) && p.ok(L_ANKLE) && p.ok(R_KNEE) && p.ok(R_ANKLE);
                if (angles) {
                    float a = std::min(kneeAngle(p, L_HIP, L_KNEE, L_ANKLE), kneeAngle(p, R_HIP, R_KNEE, R_ANKLE));
                    d = clampf((170.f - a) / (170.f - 100.f), 0.f, 1.f);
                } else {
                    // Topuqlar kadrdan kənardadır: ombanın ayaq üstə vəziyyətdən nə qədər endiyinə bax
                    if (standHipY_ < 0 || hipY < standHipY_) standHipY_ = hipY;
                    else if (!down_) standHipY_ += (hipY - standHipY_) * std::min(1.f, 0.15f * dt);
                    d = clampf((hipY - standHipY_) / (0.7f * sw), 0.f, 1.f);
                }
                depth_ = d;
                if (!down_ && d > 0.75f) down_ = true;
                if (down_ && d < 0.2f) {
                    down_ = false;
                    setCue("Əla! Yenə aşağı", ui::col::GREEN);
                    return true;
                }
                if (down_) setCue("İndi qalx!", ui::col::GREEN);
                else if (d > 0.35f) setCue("Daha aşağı!", ui::col::YELLOW);
                else if (cue_.empty() || d < 0.1f) setCue("Aşağı en", ui::col::WHITE);
                return false;
            }
            case JACK: {
                if (!p.ok(L_WRIST) || !p.ok(R_WRIST)) return false;
                const bool armsUp = p.kp[L_WRIST].y < shY - 0.3f * sw && p.kp[R_WRIST].y < shY - 0.3f * sw;
                const bool armsDown = p.kp[L_WRIST].y > shY + 0.3f * sw && p.kp[R_WRIST].y > shY + 0.3f * sw;
                bool legsOpen = true, legsClosed = true;
                if (p.ok(L_ANKLE) && p.ok(R_ANKLE) && p.ok(L_HIP) && p.ok(R_HIP)) {
                    const float hipW = std::max(dist(p.kp[L_HIP], p.kp[R_HIP]), 0.5f * sw);
                    const float ankW = std::fabs(p.kp[L_ANKLE].x - p.kp[R_ANKLE].x);
                    legsOpen = ankW > 1.9f * hipW;    // açıq: təxminən iki omba eni
                    legsClosed = ankW < 1.45f * hipW; // bitişik: adi duruş da sayılsın
                }
                if (!down_ && armsUp && legsOpen) {  // down_ burada "açıq vəziyyət" deməkdir
                    down_ = true;
                    setCue("İndi geri!", ui::col::GREEN);
                }
                if (down_ && armsDown && legsClosed) {
                    down_ = false;
                    setCue("Yenə!", ui::col::GREEN);
                    return true;
                }
                if (!down_ && armsUp && !legsOpen) setCue("Ayaqlarını da aç!", ui::col::YELLOW);
                else if (!down_ && !armsUp) setCue("Əllər yuxarı, ayaqlar aralı", ui::col::WHITE);
                return false;
            }
            case KNEES: {
                if (!p.ok(L_HIP) || !p.ok(R_HIP)) return false;
                const int knees[2] = {L_KNEE, R_KNEE}, hips[2] = {L_HIP, R_HIP};
                for (int leg = 0; leg < 2; ++leg) {
                    if (!p.ok(knees[leg])) continue;
                    // Omba ilə diz arasındakı şaquli məsafə: ayaq üstə ən böyükdür, diz qalxanda azalır.
                    // Ayaq üstə dəyər oyunçunun öz ölçüsündən öyrənilir (bədən nisbətləri fərqlidir).
                    const float rise = p.kp[knees[leg]].y - p.kp[hips[leg]].y;
                    if (standRise_[leg] < 0) standRise_[leg] = std::max(rise, 0.6f * sw);
                    else if (rise > standRise_[leg]) standRise_[leg] = rise;
                    const float base = standRise_[leg];
                    if (!down_ && rise < 0.4f * base && leg != lastLeg_) {
                        down_ = true;  // "diz yuxarıdadır"
                        upLeg_ = leg;
                    }
                    if (down_ && leg == upLeg_ && rise > 0.75f * base) {
                        down_ = false;
                        lastLeg_ = leg;
                        setCue(leg == 0 ? "İndi sağ diz!" : "İndi sol diz!", ui::col::GREEN);
                        return true;
                    }
                }
                if (cue_.empty()) setCue("Dizini omba hündürlüyünə qaldır", ui::col::WHITE);
                return false;
            }
        }
        return false;
    }

    void drawDepthGauge(cv::Mat& img) const {
        const float s = sc_;
        cv::Rect g(W_ - int(70 * s), int(0.25f * H_), int(26 * s), int(0.4f * H_));
        cv::rectangle(img, g, {70, 70, 70}, -1);
        int fh = int(g.height * depth_);
        cv::rectangle(img, cv::Rect(g.x, g.y, g.width, fh), depth_ > 0.75f ? ui::col::GREEN : ui::col::YELLOW, -1);
        int ty = g.y + int(g.height * 0.75f);
        cv::line(img, {g.x - int(6 * s), ty}, {g.x + g.width + int(6 * s), ty}, ui::col::WHITE, std::max(1, int(2 * s)));
        ui::textMid(img, "Dərinlik", {g.x + g.width / 2, g.y - int(16 * s)}, int(15 * s), ui::col::GREY, false);
    }

    // Oyunçunun ayaq və qollarını hərəkət rəngində çək
    void drawBodyLines(cv::Mat& img, const Input& in) const {
        static const int BONES[][2] = {{L_HIP, L_KNEE}, {L_KNEE, L_ANKLE}, {R_HIP, R_KNEE}, {R_KNEE, R_ANKLE},
                                       {L_SHOULDER, L_ELBOW}, {L_ELBOW, L_WRIST}, {R_SHOULDER, R_ELBOW},
                                       {R_ELBOW, R_WRIST}, {L_HIP, R_HIP}, {L_SHOULDER, R_SHOULDER}};
        const Pose& p = in.pose;
        const cv::Scalar c = down_ ? ui::col::GREEN : accent();
        for (const auto& b : BONES)
            if (p.ok(b[0]) && p.ok(b[1]))
                cv::line(img, P(p.kp[b[0]]), P(p.kp[b[1]]), c, std::max(2, int(5 * sc_)), cv::LINE_AA);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, ex_ = 0, reps_ = 0, totalReps_ = 0, completed_ = 0;
    int lastLeg_ = -1, upLeg_ = 0;
    float timeLeft_ = 0, phaseT_ = 0, standHipY_ = -1, depth_ = -1;
    float standRise_[2] = {-1, -1};
    bool down_ = false, success_ = false, finished_ = false;
    std::string cue_;
    cv::Scalar cueColor_ = ui::col::WHITE;
    Phase phase_ = Phase::INTRO;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeTrainerGame() { return std::make_unique<TrainerGame>(); }

}  // namespace ra
