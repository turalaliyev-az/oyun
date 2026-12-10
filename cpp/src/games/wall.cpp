// Divardan keç: üstünə divar gəlir, divarda müəyyən pozada adam formalı boşluq var.
// Divar çatanda bədənin bütün görünən nöqtələri boşluğun içində olmalıdır. Boşluq bəzən solda və ya
// sağda olur — yerini dəyişmək lazımdır. 12 divar, 3 can; divarlar getdikcə sürətlənir.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

namespace ra {
namespace {

constexpr int WALLS = 12;

struct Shape {
    const char* name;
    float lu, lf, ru, rf;  // qol bucaqları (dərəcə, 90 = yuxarı)
    int legs;              // 0 = normal, 1 = aralı, 2 = çömbəlmiş
};
const Shape SHAPES[] = {
    {"Təyyarə", 180, 180, 0, 0, 0},       {"Qələbə", 135, 135, 45, 45, 0},
    {"Əllər yuxarı", 95, 95, 85, 85, 0},  {"Ulduz", 150, 150, 30, 30, 1},
    {"Sol əl yuxarı", 90, 90, -75, -80, 0}, {"Sağ əl yuxarı", -105, -100, 90, 90, 0},
    {"Çömbəl", 180, 180, 0, 0, 2},        {"Pəhləvan", 180, 90, 0, 90, 0},
    {"Robot", 180, -90, 0, -90, 1},       {"Diaqonal", -135, -135, 45, 45, 1},
};
constexpr int SHAPE_COUNT = int(sizeof(SHAPES) / sizeof(SHAPES[0]));

const int CHECK_KPS[] = {NOSE, L_SHOULDER, R_SHOULDER, L_ELBOW, R_ELBOW, L_WRIST, R_WRIST,
                         L_HIP, R_HIP, L_KNEE, R_KNEE, L_ANKLE, R_ANKLE};

cv::Point2f dirOf(float deg) {
    float r = deg * PI / 180;
    return {std::cos(r), -std::sin(r)};
}

class WallGame : public Game {
public:
    const char* id() const override { return "divar"; }
    std::string title() const override { return "Divardan keç"; }
    std::string hint() const override {
        return "Divar yaxınlaşır: bədənini boşluğun formasına sal. Boşluq bəzən yanda olur — yerini dəyiş!";
    }
    cv::Scalar accent() const override { return {80, 110, 230}; }
    int category() const override { return 2; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Figure target = [] {
            Figure f = withArms(stand(), 180, 180, 0, 0);
            f.x = 0.9f;
            return f;
        }();
        static const Anim A = Anim().key(stand(), 0.7f, 0.5f).key(target, 0.6f, 0.9f);
        panel(img, r, A, t, accent(), "Necə oynanır?",
              {"Divar yaxınlaşır: bədənini boşluğun formasına sal", "Boşluq yandadırsa, o tərəfə keç"}, accent(),
              ui::col::WHITE, {}, [](cv::Mat& m, const Joints& j, float) {
                  // Arxada divar və hədəf pozada boşluq
                  const float u = j.u;
                  ui::panel(m, cv::Rect(P(j.ground + cv::Point2f(-2.6f * u, -5.4f * u)), P(j.ground)), {55, 75, 145}, 0.6);
                  ui::panel(m, cv::Rect(P(j.ground + cv::Point2f(0, -5.4f * u)), P(j.ground + cv::Point2f(2.6f * u, 0))),
                            {55, 75, 145}, 0.6);
                  const Joints h = joints(j.ground, u, target);
                  const cv::Scalar hc(45, 45, 50);
                  const int th = std::max(3, int(0.55f * u));
                  cv::circle(m, P(h.head), int(h.headR * 1.5f), hc, -1, cv::LINE_AA);
                  cv::line(m, P(h.neck), P(h.pelvis), hc, th + int(0.3f * u), cv::LINE_AA);
                  for (int s = 0; s < 2; ++s) {
                      cv::line(m, P(h.neck), P(h.elbow[s]), hc, th, cv::LINE_AA);
                      cv::line(m, P(h.elbow[s]), P(h.hand[s]), hc, th, cv::LINE_AA);
                      cv::line(m, P(h.pelvis), P(h.knee[s]), hc, th, cv::LINE_AA);
                      cv::line(m, P(h.knee[s]), P(h.foot[s]), hc, th, cv::LINE_AA);
                  }
              });
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::Rect wr(c.x - r, c.y - r, 2 * r, 2 * r);
        cv::rectangle(img, wr, {60, 80, 150}, -1);
        for (int y = wr.y; y < wr.y + wr.height; y += std::max(4, r / 3))
            cv::line(img, {wr.x, y}, {wr.x + wr.width, y}, {120, 130, 150}, 1);
        cv::Mat m = cv::Mat::zeros(img.size(), CV_8U);
        drawHole(m, SHAPES[3], float(c.x), c.y - 0.35f * r, 0.32f * r);
        img.setTo(cv::Scalar(40, 40, 40), m);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        lives_ = 3;
        score_ = passed_ = streak_ = wall_ = 0;
        standY_ = -1;
        swAvg_ = 0;
        overDelay_ = 1.f;
        flash_ = 0;
        fx_.clear();
        fx_.setScale(sc_);
        bricks_ = cv::Mat(H_, W_, CV_8UC3, cv::Scalar(55, 75, 145));
        const int bh = std::max(8, int(34 * sc_)), bw = bh * 2;
        for (int y = 0, row = 0; y < H_; y += bh, ++row) {
            cv::line(bricks_, {0, y}, {W_, y}, {150, 160, 170}, std::max(1, int(3 * sc_)));
            for (int x = (row % 2) * bw / 2; x < W_; x += bw)
                cv::line(bricks_, {x, y}, {x, y + bh}, {150, 160, 170}, std::max(1, int(3 * sc_)));
        }
        go(Phase::GAP);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        flash_ = std::max(0.f, flash_ - dt);
        trackBody(in, dt);
        phaseT_ += dt;
        if (lives_ <= 0 || wall_ >= WALLS) {
            overDelay_ -= dt;
            return;
        }
        switch (phase_) {
            case Phase::GAP:
                if (phaseT_ > 1.0f) spawnWall();
                break;
            case Phase::APPROACH:
                if (phaseT_ >= approachT_) judge(in);
                break;
            case Phase::RESULT:
                if (phaseT_ > 0.9f) {
                    ++wall_;
                    go(Phase::GAP);
                }
                break;
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        if (phase_ == Phase::APPROACH || phase_ == Phase::RESULT) {
            const float q = phase_ == Phase::APPROACH ? clampf(phaseT_ / approachT_, 0.f, 1.f) : 1.f;
            const float k = 0.25f + 0.75f * q * q;  // uzaqdan yaxına
            const float alpha = phase_ == Phase::RESULT ? std::max(0.f, 0.75f - phaseT_) : 0.3f + 0.45f * q;
            drawWall(img, k, alpha);
            if (phase_ == Phase::APPROACH) {
                // Son mövqedə boşluğun konturu: hara durmaq lazım olduğunu göstərir
                cv::polylines(img, contours_, true, ui::col::YELLOW, std::max(1, int(2 * s)), cv::LINE_AA);
                drawKeypointFeedback(img, in);
                ui::textMid(img, SHAPES[shape_].name, {W_ / 2, ui::hudHeight(img) + int(30 * s)}, int(30 * s),
                            ui::col::WHITE);
            } else {
                ui::textMid(img, lastPass_ ? "KEÇDİN!" : "TOQQUŞMA!", {W_ / 2, int(0.45f * H_)}, int(64 * s),
                            lastPass_ ? ui::col::GREEN : ui::col::RED);
            }
        } else if (lives_ > 0 && wall_ < WALLS) {
            ui::textMid(img, cv::format("Divar %d/%d", wall_ + 1, WALLS), {W_ / 2, int(0.3f * H_)}, int(40 * s),
                        ui::col::WHITE);
        }
        if (in.pose.valid && !sport::legsVisible(in.pose)) sport::legsHint(img);
        fx_.draw(img);
        if (flash_ > 0) ui::panel(img, {0, 0, img.cols, img.rows}, {40, 40, 230}, flash_ * 0.8);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("DİVAR: %d/%d", std::min(wall_ + 1, WALLS), WALLS), accent()},
                      {"", ui::col::WHITE}});
        sport::drawLives(img, lives_, 3);
    }

    bool finished() const override { return (lives_ <= 0 || wall_ >= WALLS) && overDelay_ <= 0; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("%d/%d divardan keçdin. Sarı kontur divarın çatacağı yeri göstərir; yaşıl nöqtələr "
                          "boşluğun içində, qırmızılar kənardadır.",
                          passed_, std::min(wall_, WALLS));
    }

private:
    enum class Phase { GAP, APPROACH, RESULT };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
    }

    // Ayaq üstə çiyin hündürlüyü və çiyin eni (çömbələndə dəyişməsin deyə yavaş izlənir)
    void trackBody(const Input& in, float dt) {
        const Pose& p = in.pose;
        if (!p.ok(L_SHOULDER) || !p.ok(R_SHOULDER) || in.shoulderWidth < 10) return;
        const float shY = 0.5f * (p.kp[L_SHOULDER].y + p.kp[R_SHOULDER].y);
        if (standY_ < 0 || shY < standY_) standY_ = shY;
        else standY_ += (shY - standY_) * std::min(1.f, 0.2f * dt);
        swAvg_ = swAvg_ <= 0 ? in.shoulderWidth : swAvg_ + (in.shoulderWidth - swAvg_) * std::min(1.f, 1.0f * dt);
    }

    // Boşluğun formasını maskaya çək (255 = boşluq). Bütün ölçülər çiyin eninə (sw) görədir.
    static void drawHole(cv::Mat& m, const Shape& sh, float cx, float shoulderY, float sw) {
        const float th = 0.62f * sw;  // əza qalınlığı (bədəndən geniş: səhvə yer qalsın)
        const int t = std::max(2, int(th));
        const float drop = sh.legs == 2 ? 1.1f * sw : 0.f;
        const cv::Point2f neck(cx, shoulderY + drop);
        const cv::Point2f ls = neck + cv::Point2f(-0.5f * sw, 0), rs = neck + cv::Point2f(0.5f * sw, 0);
        const cv::Point2f lh = neck + cv::Point2f(-0.42f * sw, 1.7f * sw), rh = neck + cv::Point2f(0.42f * sw, 1.7f * sw);
        cv::circle(m, P(neck + cv::Point2f(0, -0.8f * sw)), int(0.58f * sw), 255, -1, cv::LINE_AA);
        cv::line(m, P(neck), P(neck + cv::Point2f(0, -0.6f * sw)), 255, t, cv::LINE_AA);
        std::vector<cv::Point> torso{P(ls + cv::Point2f(-0.2f * sw, -0.15f * sw)), P(rs + cv::Point2f(0.2f * sw, -0.15f * sw)),
                                     P(rh + cv::Point2f(0.3f * sw, 0.1f * sw)), P(lh + cv::Point2f(-0.3f * sw, 0.1f * sw))};
        cv::fillConvexPoly(m, torso, 255, cv::LINE_AA);
        const float arms[4] = {sh.lu, sh.lf, sh.ru, sh.rf};
        for (int side = 0; side < 2; ++side) {
            cv::Point2f s = side == 0 ? ls : rs;
            cv::Point2f e = s + dirOf(arms[side * 2]) * (1.0f * sw);
            cv::Point2f w = e + dirOf(arms[side * 2 + 1]) * (1.05f * sw);
            cv::line(m, P(s), P(e), 255, t, cv::LINE_AA);
            cv::line(m, P(e), P(w), 255, t, cv::LINE_AA);
            cv::circle(m, P(w), int(0.42f * sw), 255, -1, cv::LINE_AA);
        }
        // Ayaqlar
        static const float LEGS[3][4] = {{-96, -92, -84, -88}, {-122, -115, -58, -65}, {-160, -95, -20, -85}};
        for (int side = 0; side < 2; ++side) {
            cv::Point2f h = side == 0 ? lh : rh;
            cv::Point2f k = h + dirOf(LEGS[sh.legs][side * 2]) * (1.25f * sw);
            cv::Point2f a = k + dirOf(LEGS[sh.legs][side * 2 + 1]) * (1.3f * sw);
            cv::line(m, P(h), P(k), 255, t, cv::LINE_AA);
            cv::line(m, P(k), P(a), 255, t, cv::LINE_AA);
            cv::line(m, P(a), P(a + cv::Point2f(0, 2 * sw)), 255, t, cv::LINE_AA);  // ayaq altı açıq qalsın
        }
    }

    void spawnWall() {
        int s;
        do s = rndi(0, SHAPE_COUNT - 1);
        while (s == shape_);
        shape_ = s;
        // İlk divarlar mərkəzdə, sonra bəzən solda / sağda
        float off = 0;
        if (wall_ >= 2 && rnd(0.f, 1.f) < 0.55f) off = (rndi(0, 1) ? 1.f : -1.f) * 0.2f * W_;
        const float sw = swAvg_ > 10 ? swAvg_ : 0.13f * H_;
        const float shY = standY_ > 0 ? standY_ : 0.38f * H_;
        hole_ = cv::Mat::zeros(H_, W_, CV_8U);
        holeX_ = W_ * 0.5f + off;
        drawHole(hole_, SHAPES[shape_], holeX_, shY, sw);
        cv::dilate(hole_, holeCheck_, cv::getStructuringElement(cv::MORPH_ELLIPSE, {int(0.2f * sw) | 1, int(0.2f * sw) | 1}));
        contours_.clear();
        cv::findContours(hole_.clone(), contours_, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
        approachT_ = std::max(2.4f, 4.6f - 0.2f * wall_);
        go(Phase::APPROACH);
    }

    bool inside(const cv::Mat& mask, cv::Point2f p) const {
        cv::Point q = P(p);
        if (q.x < 0 || q.y < 0 || q.x >= mask.cols || q.y >= mask.rows) return q.y >= mask.rows;  // aşağıda = ayaq
        return mask.at<uchar>(q) > 0;
    }

    void judge(const Input& in) {
        const Pose& p = in.pose;
        int seen = 0, out = 0;
        for (int k : CHECK_KPS) {
            if (!p.ok(k)) continue;
            ++seen;
            if (!inside(holeCheck_, p.kp[k])) ++out;
        }
        lastPass_ = p.valid && seen >= 6 && out <= 1;  // bir nöqtəyə güzəşt
        if (lastPass_) {
            ++passed_;
            ++streak_;
            int gained = 100 + 20 * (streak_ - 1);
            score_ += gained;
            fx_.popup({W_ * 0.5f, H_ * 0.55f}, "+" + std::to_string(gained), ui::col::GREEN, int(44 * sc_));
            fx_.burst({W_ * 0.5f, H_ * 0.45f}, ui::col::GREEN, 30, 1.5f);
        } else {
            --lives_;
            streak_ = 0;
            flash_ = 0.45f;
            fx_.burst({W_ * 0.5f, H_ * 0.45f}, {60, 80, 150}, 40, 1.8f);
        }
        go(Phase::RESULT);
    }

    // Divarı k miqyasında (ekranın mərkəzinə nisbətən) çək; boşluq kəsilmiş qalır
    void drawWall(cv::Mat& img, float k, float alpha) {
        cv::Mat M = (cv::Mat_<double>(2, 3) << k, 0, (1 - k) * W_ / 2, 0, k, (1 - k) * H_ / 2);
        cv::Mat holeS;
        cv::warpAffine(hole_, holeS, M, img.size(), cv::INTER_NEAREST);
        cv::Mat area = cv::Mat::zeros(img.size(), CV_8U);
        cv::rectangle(area, cv::Rect(int((1 - k) * W_ / 2), int((1 - k) * H_ / 2), int(k * W_), int(k * H_)), 255, -1);
        area.setTo(0, holeS);
        cv::Mat blended;
        cv::addWeighted(img, 1 - alpha, bricks_, alpha, 0, blended);
        blended.copyTo(img, area);
        // Boşluğun kənarı
        std::vector<std::vector<cv::Point>> cs = contours_;
        for (auto& c : cs)
            for (auto& q : c) q = cv::Point(int(q.x * k + (1 - k) * W_ / 2), int(q.y * k + (1 - k) * H_ / 2));
        cv::polylines(img, cs, true, {30, 30, 40}, std::max(2, int(5 * sc_ * k)), cv::LINE_AA);
    }

    void drawKeypointFeedback(cv::Mat& img, const Input& in) const {
        const Pose& p = in.pose;
        for (int k : CHECK_KPS) {
            if (!p.ok(k)) continue;
            bool ok = inside(holeCheck_, p.kp[k]);
            cv::circle(img, P(p.kp[k]), std::max(3, int(8 * sc_)), ok ? cv::Scalar(80, 220, 80) : cv::Scalar(60, 60, 255),
                       -1, cv::LINE_AA);
        }
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int lives_ = 3, score_ = 0, passed_ = 0, streak_ = 0, wall_ = 0, shape_ = -1;
    float holeX_ = 0;  // boşluğun mərkəzi (x)
    float standY_ = -1, swAvg_ = 0, approachT_ = 4, phaseT_ = 0, overDelay_ = 1, flash_ = 0;
    bool lastPass_ = false;
    Phase phase_ = Phase::GAP;
    cv::Mat bricks_, hole_, holeCheck_;
    std::vector<std::vector<cv::Point>> contours_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeWallGame() { return std::make_unique<WallGame>(); }

}  // namespace ra
