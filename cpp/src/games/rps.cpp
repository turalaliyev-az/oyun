// Daş-Qayçı-Kağız: seçim bədən pozası ilə edilir. AI sənin vərdişlərini öyrənib istismar etməyə çalışır.
// Oyun nəzəriyyəsi: bu oyunun yeganə Nash tarazlığı hər seçimi 1/3 ehtimalla etməkdir — onda heç bir
// strategiya səni istismar edə bilməz. İnsanlar isə təsadüfi oynamaqda pisdir, AI bundan istifadə edir.
//
// Pozalar: Daş — əllər sinə qarşısında birlikdə, Kağız — hər iki əl başdan yuxarı, Qayçı — qollar yana.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

enum { ROCK = 0, PAPER = 1, SCISSORS = 2 };
const char* NAMES[3] = {"Daş", "Kağız", "Qayçı"};
constexpr int ROUNDS = 15;
constexpr float BEAT_T = 0.55f;  // "Daş... Qayçı... Kağız..." sayımında hər sözün müddəti

bool beats(int a, int b) { return (a - b + 3) % 3 == 1; }
int counterOf(int m) { return (m + 1) % 3; }  // m-i udan seçim

// Oyunçunun növbəti seçimini təxmin edən bir neçə sadə model; ən çox düz çıxan istifadə olunur.
class Predictor {
public:
    static constexpr int K = 6;

    void reset() {
        hist_.clear();
        aiHist_.clear();
        for (int k = 0; k < K; ++k) {
            score_[k] = 0;
            last_[k] = -1;
        }
    }

    int predict() {
        int best = -1;
        float bestScore = -1e9f;
        for (int k = 0; k < K; ++k) {
            last_[k] = predictWith(k);
            if (last_[k] >= 0 && score_[k] > bestScore) {
                bestScore = score_[k];
                best = k;
            }
        }
        return (hist_.size() >= 2 && best >= 0) ? last_[best] : -1;
    }

    void observe(int player, int ai) {
        for (int k = 0; k < K; ++k)
            if (last_[k] >= 0) score_[k] = 0.85f * score_[k] + (last_[k] == player ? 1.f : -0.5f);
        hist_.push_back(player);
        aiHist_.push_back(ai);
    }

private:
    static int argmax3(const int c[3]) {
        int b = 0;
        for (int i = 1; i < 3; ++i)
            if (c[i] > c[b]) b = i;
        return c[b] > 0 ? b : -1;
    }

    int predictWith(int k) const {
        const int n = int(hist_.size());
        if (n == 0) return -1;
        int c[3] = {0, 0, 0};
        switch (k) {
            case 0:  // ən çox seçdiyin
                for (int m : hist_) ++c[m];
                return argmax3(c);
            case 1:  // Markov-1: əvvəlki seçimindən sonra adətən nə seçirsən
                for (int i = 1; i < n; ++i)
                    if (hist_[i - 1] == hist_[n - 1]) ++c[hist_[i]];
                return argmax3(c);
            case 2:  // Markov-2: son iki seçimindən sonra
                for (int i = 2; i < n; ++i)
                    if (hist_[i - 2] == hist_[n - 2] && hist_[i - 1] == hist_[n - 1]) ++c[hist_[i]];
                return n >= 3 ? argmax3(c) : -1;
            case 3:  // eyni seçimi təkrarlayırsan
                return hist_.back();
            case 4:  // AI-nin əvvəlki seçimini udan seçimi edirsən
                return aiHist_.empty() ? -1 : counterOf(aiHist_.back());
            case 5:  // dövrə vurursan: daş → kağız → qayçı
                return (hist_.back() + 1) % 3;
        }
        return -1;
    }

    std::vector<int> hist_, aiHist_;
    float score_[K] = {};
    int last_[K] = {};
};

// --- Simvollar ---
void drawRock(cv::Mat& img, cv::Point2f c, float r) {
    static const float f[9] = {1.0f, 0.85f, 0.95f, 0.8f, 1.0f, 0.9f, 0.82f, 0.97f, 0.88f};
    std::vector<cv::Point> pts;
    for (int i = 0; i < 9; ++i) {
        float a = i * 2 * PI / 9;
        pts.push_back(P(c + cv::Point2f(std::cos(a), std::sin(a)) * (r * f[i])));
    }
    cv::fillPoly(img, std::vector<std::vector<cv::Point>>{pts}, {125, 125, 135}, cv::LINE_AA);
    cv::circle(img, P(c + cv::Point2f(-0.3f, -0.3f) * r), std::max(1, int(r * 0.22f)), {175, 175, 185}, -1,
               cv::LINE_AA);
    cv::polylines(img, std::vector<std::vector<cv::Point>>{pts}, true, {60, 60, 70}, std::max(1, int(r / 12)),
                  cv::LINE_AA);
}

void drawPaper(cv::Mat& img, cv::Point2f c, float r) {
    cv::Rect q(P(c - cv::Point2f(0.72f * r, r)), P(c + cv::Point2f(0.72f * r, r)));
    cv::rectangle(img, q, {245, 245, 245}, -1);
    cv::rectangle(img, q, {150, 150, 150}, std::max(1, int(r / 14)));
    for (int i = 1; i <= 4; ++i) {
        int y = q.y + q.height * i / 5;
        cv::line(img, {q.x + q.width / 6, y}, {q.x + q.width * 5 / 6, y}, {170, 170, 170}, std::max(1, int(r / 18)));
    }
}

void drawScissors(cv::Mat& img, cv::Point2f c, float r) {
    const int t = std::max(2, int(r / 6));
    const cv::Scalar blade(215, 215, 225), handle(60, 60, 220);
    cv::line(img, P(c + cv::Point2f(-0.45f, 0.55f) * r), P(c + cv::Point2f(0.55f, -0.95f) * r), blade, t, cv::LINE_AA);
    cv::line(img, P(c + cv::Point2f(0.45f, 0.55f) * r), P(c + cv::Point2f(-0.55f, -0.95f) * r), blade, t, cv::LINE_AA);
    cv::circle(img, P(c + cv::Point2f(-0.55f, 0.75f) * r), int(0.28f * r), handle, t, cv::LINE_AA);
    cv::circle(img, P(c + cv::Point2f(0.55f, 0.75f) * r), int(0.28f * r), handle, t, cv::LINE_AA);
    cv::circle(img, P(c + cv::Point2f(0, 0.02f) * r), std::max(2, int(r / 10)), {90, 90, 90}, -1, cv::LINE_AA);
}

void drawMoveIcon(cv::Mat& img, int m, cv::Point2f c, float r) {
    if (m == ROCK) drawRock(img, c, r);
    else if (m == PAPER) drawPaper(img, c, r);
    else drawScissors(img, c, r);
}

// Pozanı izah edən kiçik çöp adam (qol bucaqları dərəcə ilə, 90 = yuxarı)
void drawGuideFigure(cv::Mat& img, int m, cv::Point2f c, float u, const cv::Scalar& col, int th) {
    static const float ARMS[3][4] = {{-75, 15, -105, 165},   // daş: əllər sinə qarşısında
                                     {110, 100, 70, 80},     // kağız: əllər yuxarı
                                     {180, 180, 0, 0}};      // qayçı: qollar yana
    auto dir = [](float d) { float r = d * PI / 180; return cv::Point2f(std::cos(r), -std::sin(r)); };
    cv::Point2f neck = c + cv::Point2f(0, -u), hip = c + cv::Point2f(0, 1.3f * u);
    cv::circle(img, P(neck + cv::Point2f(0, -0.5f * u)), int(0.38f * u), ui::col::WHITE, th, cv::LINE_AA);
    cv::line(img, P(neck), P(hip), ui::col::WHITE, th, cv::LINE_AA);
    cv::line(img, P(hip), P(hip + cv::Point2f(-0.45f * u, 1.1f * u)), ui::col::WHITE, th, cv::LINE_AA);
    cv::line(img, P(hip), P(hip + cv::Point2f(0.45f * u, 1.1f * u)), ui::col::WHITE, th, cv::LINE_AA);
    for (int side = 0; side < 2; ++side) {
        cv::Point2f s = neck + cv::Point2f(side == 0 ? -0.55f * u : 0.55f * u, 0);
        cv::Point2f e = s + dir(ARMS[m][side * 2]) * (0.9f * u);
        cv::Point2f w = e + dir(ARMS[m][side * 2 + 1]) * (0.8f * u);
        cv::line(img, P(s), P(e), col, th + 1, cv::LINE_AA);
        cv::line(img, P(e), P(w), col, th + 1, cv::LINE_AA);
    }
}

class RpsGame : public Game {
public:
    const char* id() const override { return "dqk"; }
    std::string title() const override { return "Daş-Qayçı-Kağız"; }
    std::string hint() const override {
        return "Seçimi bədən pozası ilə et. AI vərdişlərini öyrənir — onu aldat!";
    }
    cv::Scalar accent() const override { return {250, 160, 90}; }
    int category() const override { return 1; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        drawRock(img, cv::Point2f(c) + cv::Point2f(-0.68f * r, 0.25f * r), 0.32f * r);
        drawPaper(img, cv::Point2f(c) + cv::Point2f(0, -0.15f * r), 0.36f * r);
        drawScissors(img, cv::Point2f(c) + cv::Point2f(0.68f * r, 0.25f * r), 0.38f * r);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = wins_ = draws_ = losses_ = round_ = 0;
        predicted_ = predictable_ = 0;
        pred_.reset();
        fx_.clear();
        fx_.setScale(sc_);
        done_ = false;
        go(Phase::READY);
    }

    void onKey(int k) override {
        if (k >= '1' && k <= '3') pendingKey_ = k - '1';
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        live_ = detect(in);
        switch (phase_) {
            case Phase::READY:
                pendingKey_ = -1;
                if (phaseT_ > 0.9f) {
                    decideAi();  // AI seçimini sənin pozandan ƏVVƏL edir
                    go(Phase::BEAT);
                }
                break;
            case Phase::BEAT:
                if (phaseT_ > 3 * BEAT_T) {
                    stable_ = -1;
                    stableT_ = 0;
                    go(Phase::SHOOT);
                }
                break;
            case Phase::SHOOT:
                if (pendingKey_ >= 0) {
                    resolve(pendingKey_);
                    break;
                }
                if (live_ >= 0 && live_ == stable_) {
                    stableT_ += dt;
                } else {
                    stable_ = live_;
                    stableT_ = 0;
                }
                if (stable_ >= 0 && stableT_ >= HOLD) resolve(stable_);
                else if (phaseT_ > 1.8f) go(Phase::MISSED);
                break;
            case Phase::REVEAL:
                if (phaseT_ > 2.2f) {
                    if (round_ >= ROUNDS) done_ = true;
                    else go(Phase::READY);
                }
                break;
            case Phase::MISSED:
                if (phaseT_ > 1.6f) go(Phase::READY);
                break;
        }
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        const int cx = W_ / 2, cy = int(0.42f * H_);
        ui::textMid(img, "AI sənin vərdişlərini öyrənir. Ən etibarlı müdafiə: tam təsadüfi oyna (Nash tarazlığı).",
                    {cx, ui::hudHeight(img) + int(22 * s)}, int(17 * s), ui::col::GREY, false);

        switch (phase_) {
            case Phase::READY:
                ui::textMid(img, cv::format("Raund %d", round_ + 1), {cx, cy - int(20 * s)}, int(48 * s),
                            ui::col::WHITE);
                ui::textMid(img, "Hazırlaş...", {cx, cy + int(36 * s)}, int(26 * s), ui::col::GREY);
                break;
            case Phase::BEAT: {
                static const char* CHANT[3] = {"DAŞ...", "QAYÇI...", "KAĞIZ..."};
                int i = std::min(2, int(phaseT_ / BEAT_T));
                float f = phaseT_ / BEAT_T - i;
                ui::textMid(img, CHANT[i], {cx, cy}, int((70 + 30 * (1 - f)) * s), accent());
                break;
            }
            case Phase::SHOOT:
                ui::textMid(img, "İNDİ!", {cx, cy - int(30 * s)}, int(90 * s), ui::col::GREEN);
                if (stable_ >= 0) {
                    ui::ring(img, {cx, cy + int(70 * s)}, int(34 * s), stableT_ / HOLD, ui::col::GREEN,
                             std::max(3, int(6 * s)));
                    ui::textMid(img, NAMES[stable_], {cx, cy + int(70 * s)}, int(20 * s), ui::col::WHITE);
                }
                break;
            case Phase::REVEAL: {
                const float ir = 0.085f * H_;
                ui::textMid(img, "SƏN", {int(0.22f * W_), cy - int(110 * s)}, int(24 * s), ui::col::GREY);
                drawMoveIcon(img, player_, {0.22f * W_, float(cy)}, ir);
                ui::textMid(img, NAMES[player_], {int(0.22f * W_), cy + int(ir + 30 * s)}, int(28 * s), ui::col::WHITE);
                ui::textMid(img, "AI", {int(0.78f * W_), cy - int(110 * s)}, int(24 * s), ui::col::GREY);
                drawMoveIcon(img, ai_, {0.78f * W_, float(cy)}, ir);
                ui::textMid(img, NAMES[ai_], {int(0.78f * W_), cy + int(ir + 30 * s)}, int(28 * s), ui::col::WHITE);
                const char* res = outcome_ > 0 ? "QAZANDIN!" : (outcome_ < 0 ? "UDUZDUN" : "HEÇ-HEÇƏ");
                cv::Scalar rc = outcome_ > 0 ? ui::col::GREEN : (outcome_ < 0 ? ui::col::RED : ui::col::YELLOW);
                ui::textMid(img, res, {cx, cy}, int(54 * s), rc);
                if (aiGuessed_)
                    ui::textMid(img, "AI sənin seçimini təxmin etdi!", {cx, cy + int(50 * s)}, int(20 * s),
                                ui::col::YELLOW, false);
                break;
            }
            case Phase::MISSED:
                ui::textMid(img, "Poza tanınmadı — yenidən!", {cx, cy}, int(36 * s), ui::col::YELLOW);
                break;
        }
        drawGuide(img);
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("RAUND: %d/%d", std::min(round_ + 1, ROUNDS), ROUNDS), accent()},
                      {cv::format("Q %d · H %d · U %d", wins_, draws_, losses_), ui::col::GREEN}});
    }

    bool finished() const override { return done_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        int pct = predictable_ > 0 ? 100 * predicted_ / predictable_ : 0;
        return cv::format("Qələbə %d, heç-heçə %d, məğlubiyyət %d. AI seçimlərinin %d%%-ni düz təxmin etdi. "
                          "Tam təsadüfi oynasan, bu ~33%% olardı — Nash tarazlığı səni istismardan qoruyur.",
                          wins_, draws_, losses_, pct);
    }

private:
    enum class Phase { READY, BEAT, SHOOT, REVEAL, MISSED };
    static constexpr float HOLD = 0.25f;  // pozanın sabit qalma müddəti

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
    }

    // Bədən pozasından seçimi tanı (-1 = heç biri)
    static int detect(const Input& in) {
        const Pose& p = in.pose;
        const float sw = in.shoulderWidth;
        if (sw < 10 || !p.ok(L_WRIST) || !p.ok(R_WRIST)) return -1;
        const cv::Point2f lw = p.kp[L_WRIST], rw = p.kp[R_WRIST], ls = p.kp[L_SHOULDER], rs = p.kp[R_SHOULDER];
        const float shY = 0.5f * (ls.y + rs.y), midX = 0.5f * (ls.x + rs.x);
        if (lw.y < shY - 0.6f * sw && rw.y < shY - 0.6f * sw) return PAPER;
        if (lw.x < ls.x - 0.9f * sw && rw.x > rs.x + 0.9f * sw && std::fabs(lw.y - shY) < 0.9f * sw &&
            std::fabs(rw.y - shY) < 0.9f * sw)
            return SCISSORS;
        const cv::Point2f mid = (lw + rw) * 0.5f;
        // Daş: əllər bədənin qarşısında bir-birinə yaxın (sinədən qarına qədər). Sallanan əllər
        // bir-birindən ~1.4 çiyin eni aralı olur, ona görə 1.0 həddi onlarla qarışmır.
        if (dist(lw, rw) < 1.0f * sw && mid.y > shY - 0.5f * sw && mid.y < shY + 2.4f * sw &&
            std::fabs(mid.x - midX) < 1.0f * sw)
            return ROCK;
        return -1;
    }

    void decideAi() {
        usedPred_ = pred_.predict();
        ai_ = (usedPred_ >= 0 && rnd(0.f, 1.f) < 0.9f) ? counterOf(usedPred_) : rndi(0, 2);
    }

    void resolve(int m) {
        pendingKey_ = -1;
        player_ = m;
        outcome_ = beats(m, ai_) ? 1 : (m == ai_ ? 0 : -1);
        if (outcome_ > 0) { ++wins_; score_ += 10; }
        else if (outcome_ == 0) { ++draws_; score_ += 3; }
        else { ++losses_; }
        aiGuessed_ = usedPred_ >= 0 && usedPred_ == m;
        if (usedPred_ >= 0) {
            ++predictable_;
            if (aiGuessed_) ++predicted_;
        }
        pred_.observe(m, ai_);
        ++round_;
        const cv::Point2f c(W_ * 0.5f, H_ * 0.42f);
        if (outcome_ > 0) {
            fx_.burst(c, ui::col::GREEN, 20);
            fx_.popup(c + cv::Point2f(0, -60 * sc_), "+10", ui::col::GREEN);
        } else if (outcome_ == 0) {
            fx_.popup(c + cv::Point2f(0, -60 * sc_), "+3", ui::col::YELLOW);
        }
        go(Phase::REVEAL);
    }

    // Aşağıda üç poza izahı; hazırda tanınan poza işıqlanır
    void drawGuide(cv::Mat& img) const {
        const float s = sc_;
        const int pw = int(0.2f * W_), ph = int(0.18f * H_), y = int(0.79f * H_);
        const float xs[3] = {0.17f, 0.5f, 0.83f};
        static const char* HOW[3] = {"əllər sinədə birlikdə", "əllər yuxarı", "qollar yana"};
        for (int m = 0; m < 3; ++m) {
            cv::Rect r(int(xs[m] * W_) - pw / 2, y, pw, ph);
            const bool on = live_ == m;
            ui::panel(img, r, on ? accent() : ui::col::PANEL, on ? 0.55 : 0.7, int(12 * s));
            if (on) ui::roundRect(img, r, int(12 * s), ui::col::WHITE, std::max(2, int(3 * s)));
            // Solda çöp adam, sağ yuxarıda simvol, ortada ad və izah
            drawGuideFigure(img, m, {r.x + 0.2f * pw, r.y + 0.45f * ph}, 0.13f * ph, accent(), std::max(1, int(2 * s)));
            drawMoveIcon(img, m, {r.x + 0.84f * pw, r.y + 0.3f * ph}, 0.14f * ph);
            ui::text(img, cv::format("%d · %s", m + 1, NAMES[m]), {r.x + int(0.38f * pw), r.y + int(0.5f * ph)},
                     int(20 * s), ui::col::WHITE);
            ui::text(img, HOW[m], {r.x + int(0.38f * pw), r.y + int(0.5f * ph + 24 * s)}, int(14 * s), ui::col::GREY,
                     ui::LEFT, false, false);
        }
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, wins_ = 0, draws_ = 0, losses_ = 0, round_ = 0;
    int predicted_ = 0, predictable_ = 0;
    int ai_ = 0, player_ = 0, outcome_ = 0, usedPred_ = -1;
    bool aiGuessed_ = false, done_ = false;
    int live_ = -1, stable_ = -1, pendingKey_ = -1;
    float stableT_ = 0, phaseT_ = 0;
    Phase phase_ = Phase::READY;
    Predictor pred_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeRpsGame() { return std::make_unique<RpsGame>(); }

}  // namespace ra
