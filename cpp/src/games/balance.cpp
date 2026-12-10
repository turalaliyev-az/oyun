// Balans: qarşında taxta peyda olur — əllərini onun sarı tutacaqlarına qoyub tut. Taxtanın üstündəki
// topu saxla: taxtanı əydikcə top yuvarlanır. Yandan uçan quşlar və yuxarıdan düşən daşlar topu vurmağa
// çalışır: quşlardan taxtanı qaldırıb-endirərək, daşlardan topu yana yuvarlayaraq qoru.
// Taxtanı buraxsan və ya top düşsə, bir can gedir və taxtanı yenidən tutmalısan. 3 can var.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <cstdio>
#include <cstdlib>

namespace ra {
namespace {

struct Obstacle {
    enum Kind { BIRD, ROCK } kind = BIRD;
    cv::Point2f p, v;
    float r = 20;
    float warn = 1;       // hərəkətə başlamazdan əvvəl xəbərdarlıq müddəti
    bool dodged = false;  // topun yanından keçdi (xal verildi)
    float flap = 0;       // quşun qanad çırpması
};

class BalanceGame : public Game {
public:
    const char* id() const override { return "balans"; }
    std::string title() const override { return "Balans"; }
    std::string hint() const override {
        return "Taxtanı tut və üstündəki topu saxla. Uçan quşlardan və düşən daşlardan topu qoru!";
    }
    cv::Scalar accent() const override { return {180, 120, 230}; }
    int category() const override { return 2; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = Anim()
                                  .key(withArms(stand(), -150, 170, -30, 10), 0.6f, 0.15f)    // taxta düz
                                  .key(withArms(stand(), -150, 145, -30, -15), 0.6f, 0.15f)   // sağ tərəf aşağı
                                  .key(withArms(stand(), -150, 170, -30, 10), 0.6f, 0.15f)
                                  .key(withArms(stand(), -150, 195, -30, 35), 0.6f, 0.15f);   // sol tərəf aşağı
        panel(img, r, A, t, accent(), "Necə oynanır?",
              {"Əllərini sarı dairələrə gətir — taxtanı tut", "Əllərini qaldırıb-endirərək topu saxla"}, accent(),
              ui::col::WHITE, [this](cv::Mat& m, const Joints& j, float) {
                  const cv::Point2f d = j.hand[1] - j.hand[0];
                  const cv::Point2f a = j.hand[0] - d * 0.18f, b = j.hand[1] + d * 0.18f;
                  cv::line(m, P(a), P(b), {40, 90, 140}, std::max(3, int(0.22f * j.u)), cv::LINE_AA);
                  for (int s = 0; s < 2; ++s)
                      cv::circle(m, P(j.hand[s]), int(0.45f * j.u), ui::col::YELLOW, std::max(1, int(j.u / 14)), cv::LINE_AA);
                  // Top aşağı tərəfə yuvarlanır
                  const float tilt = d.y / std::max(1.f, len(d));
                  const float p = clampf(0.5f + 2.2f * tilt, 0.12f, 0.88f);
                  const cv::Point2f n(d.y / std::max(1.f, len(d)), -d.x / std::max(1.f, len(d)));
                  cv::circle(m, P(a + (b - a) * p + n * (0.38f * j.u)), int(0.28f * j.u), accent(), -1, cv::LINE_AA);
              });
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const float a = -0.15f;
        const cv::Point2f d(std::cos(a), std::sin(a)), up(std::sin(a), -std::cos(a)), cc(c);
        cv::line(img, P(cc - d * float(r) + up * (-0.3f * r)), P(cc + d * float(r) + up * (-0.3f * r)), {60, 110, 170},
                 std::max(2, r / 6), cv::LINE_AA);
        cv::circle(img, P(cc + d * (0.2f * r) + up * (-0.05f * r)), int(0.2f * r), accent(), -1, cv::LINE_AA);
        drawBird(img, cc + cv::Point2f(-0.6f * r, -0.55f * r), 0.18f * r, 1, 0.5f);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        lives_ = 3;
        scoreF_ = 0;
        stars_ = dodged_ = 0;
        t_ = 0;
        overDelay_ = 1;
        flash_ = 0;
        wind_ = windTarget_ = 0;
        gustIn_ = 6;
        gustLeft_ = 0;
        handleL_ = {W_ * 0.36f, H_ * 0.5f};
        handleR_ = {W_ * 0.64f, H_ * 0.5f};
        center_ = (handleL_ + handleR_) * 0.5f;
        sw_ = 0.13f * H_;
        len_ = dist(handleL_, handleR_) + 1.6f * sw_;
        fx_.clear();
        fx_.setScale(sc_);
        startGrab();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        flash_ = std::max(0.f, flash_ - dt);
        phaseT_ += dt;
        if (phase_ == Phase::DROP) {  // düşən topun animasiyası
            fallV_.y += 1.5f * H_ * dt;
            fallP_ += fallV_ * dt;
            if (held_) followHands(in, dt);
            if (phaseT_ > 1.3f) {
                if (lives_ > 0) startGrab();
                else overDelay_ -= dt;
            }
            return;
        }
        if (lives_ <= 0) {
            overDelay_ -= dt;
            return;
        }
        if (phase_ == Phase::GRAB) {
            updateGrab(in, dt);
            return;
        }

        // --- PLAY: taxta əllərdədir ---
        if (!followHands(in, dt)) {
            drop("Taxtanı buraxdın!", {0, 0}, false);
            return;
        }
        t_ += dt;
        scoreF_ += 10 * dt;
        updateWind(dt);

        // Yuvarlanma: a = g·sin(bucaq) + külək − sürtünmə
        const float a = 1.6f * H_ * std::sin(angle_) + wind_ - 0.6f * v_;
        v_ += a * dt;
        x_ += v_ * dt;
        if (std::fabs(x_ - starX_) < ballR() + 0.03f * H_) {
            ++stars_;
            scoreF_ += 25;
            fx_.burst(trayPoint(starX_, 2.6f), ui::col::GOLD, 16);
            fx_.popup(trayPoint(starX_, 3.5f), "+25", ui::col::GOLD);
            starX_ = newStarX();
        }
        if (std::fabs(x_) > trayLen() * 0.5f + ballR() * 0.5f) {
            const cv::Point2f d(std::cos(angle_), std::sin(angle_));
            drop("Top düşdü!", d * v_, true);
            return;
        }
        updateObstacles(dt);
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        if (phase_ == Phase::GRAB) {
            drawTray(img);
            drawBall(img, trayPoint(0, 1));
            for (int i = 0; i < 2; ++i) {
                const cv::Point2f h = i == 0 ? handleL_ : handleR_;
                if (latched_[i]) {  // bu tərəf tutulub
                    ui::translucent(img, 0.45, [&](cv::Mat& o) { cv::circle(o, P(h), int(grabR()), ui::col::GREEN, -1, cv::LINE_AA); });
                    cv::circle(img, P(h), int(grabR()), ui::col::GREEN, std::max(2, int(4 * s)), cv::LINE_AA);
                    ui::textMid(img, "✓", P(h), int(grabR() * 0.9f), ui::col::WHITE);
                } else {
                    const int pulse = int((3 + 2 * std::sin(phaseT_ * 8)) * s);
                    cv::circle(img, P(h), int(grabR()), ui::col::YELLOW, std::max(2, pulse), cv::LINE_AA);
                }
            }
            const bool one = latched_[0] || latched_[1];
            ui::textMid(img, one ? "Əla! İndi o biri əlini də sarı dairəyə gətir" : "Taxtanı tut: əllərini sarı dairələrə gətir (və ya qollarını yana aç)",
                        {W_ / 2, ui::hudHeight(img) + int(36 * s)}, int(26 * s), one ? ui::col::GREEN : ui::col::YELLOW);
        } else {
            if (held_) {
                drawTray(img);
                ui::star(img, trayPoint(starX_, 2.6f), 0.03f * H_, t_ * 2, ui::col::GOLD);
            }
            if (phase_ == Phase::DROP)
                drawBall(img, fallP_);
            else
                drawBall(img, trayPoint(x_, 1));
            for (const auto& o : obstacles_) drawObstacle(img, o);
            drawWindIndicator(img);
        }
        fx_.draw(img);
        if (flash_ > 0) ui::panel(img, {0, 0, img.cols, img.rows}, {40, 40, 230}, flash_ * 0.8);
        int sec = int(t_);
        ui::hud(img, {{"XAL: " + std::to_string(score()), ui::col::WHITE},
                      {cv::format("VAXT: %d:%02d", sec / 60, sec % 60), accent()},
                      {"", ui::col::WHITE}});
        sport::drawLives(img, lives_, 3);
    }

    bool finished() const override { return lives_ <= 0 && overDelay_ <= 0; }
    int score() const override { return int(scoreF_); }

    std::string resultNote() const override {
        int sec = int(t_);
        return cv::format("Topu cəmi %d:%02d saxladın, %d maneədən yayındın, %d ulduz topladın. Quşlardan "
                          "taxtanı qaldırıb-endirərək, daşlardan isə topu yana yuvarlayaraq qoru.",
                          sec / 60, sec % 60, dodged_, stars_);
    }

private:
    enum class Phase { GRAB, PLAY, DROP };

    float ballR() const { return 0.032f * H_; }
    float grabR() const { return std::max(0.9f * sw_, 0.09f * H_); }
    float trayLen() const { return len_ * std::max(0.72f, 1.f - 0.002f * t_); }  // getdikcə qısalır
    float newStarX() const { return rnd(-0.38f, 0.38f) * trayLen(); }

    // Taxta üzərində (yerli x) nöqtə; up — taxtadan yuxarı, topun radiusu vahidi ilə
    cv::Point2f trayPoint(float x, float up) const {
        const cv::Point2f d(std::cos(angle_), std::sin(angle_)), n(std::sin(angle_), -std::cos(angle_));
        return center_ + d * x + n * (ballR() * up + 0.015f * H_);
    }

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
    }

    void startGrab() {
        held_ = false;
        handlesInit_ = false;
        latched_[0] = latched_[1] = false;
        trayPoseT_ = 0;
        x_ = v_ = 0;
        angle_ = 0;
        obstacles_.clear();
        go(Phase::GRAB);
    }

    // Sarı dairələr: sinə hündürlüyündə, qollar yarım açılanda əllərin olacağı yerdə (rahat çatılır).
    // Dairələr əlin ardınca qaçmır — yalnız oyunçu yerini dəyişəndə yavaş-yavaş ona tərəf sürüşür.
    void placeHandles(const Input& in, float dt) {
        const Pose& p = in.pose;
        if (p.ok(L_SHOULDER) && p.ok(R_SHOULDER) && in.shoulderWidth > 10) {
            if (!handlesInit_) sw_ = in.shoulderWidth;
            else sw_ += (in.shoulderWidth - sw_) * std::min(1.f, 1.5f * dt);
            const cv::Point2f sh = (p.kp[L_SHOULDER] + p.kp[R_SHOULDER]) * 0.5f + cv::Point2f(0, 0.45f * sw_);
            const float r = grabR();
            auto clampIn = [&](cv::Point2f q) { return cv::Point2f(clampf(q.x, r, W_ - r), clampf(q.y, r, H_ - r)); };
            const cv::Point2f tl = clampIn(sh + cv::Point2f(-1.35f * sw_, 0)), tr = clampIn(sh + cv::Point2f(1.35f * sw_, 0));
            const float k = handlesInit_ ? std::min(1.f, 1.5f * dt) : 1.f;  // ilk dəfə birbaşa yerinə
            handleL_ += (tl - handleL_) * k;
            handleR_ += (tr - handleR_) * k;
            handlesInit_ = true;
        } else if (!handlesInit_) {
            sw_ = 0.13f * H_;
            handleL_ = {W_ * 0.36f, H_ * 0.5f};
            handleR_ = {W_ * 0.64f, H_ * 0.5f};
        }
    }

    // Əlin nöqtələri: ovucların mərkəzi və biləklər (sol/sağ fərqi yoxdur — model qarışdırsa da işləsin)
    static std::vector<cv::Point2f> handPoints(const Input& in) {
        std::vector<cv::Point2f> v;
        for (const auto& h : in.hands)
            if (h.valid) v.push_back(h.pos);
        for (int w : {L_WRIST, R_WRIST})
            if (in.pose.ok(w)) v.push_back(in.pose.kp[w]);
        return v;
    }

    void updateGrab(const Input& in, float dt) {
        placeHandles(in, dt);
        center_ = (handleL_ + handleR_) * 0.5f + cv::Point2f(0, std::sin(phaseT_ * 3) * 4 * sc_);  // havada yırğalanır
        len_ = dist(handleL_, handleR_) + 1.6f * sw_;
        // 1) Hər hansı əl sarı dairəyə girən kimi o dairə tutulur (əllər bir-bir gətirilə bilər)
        const auto pts = handPoints(in);
        for (int i = 0; i < 2; ++i) {
            const cv::Point2f h = i == 0 ? handleL_ : handleR_;
            bool inside = false;
            for (const auto& q : pts) inside = inside || dist(q, h) < grabR();
            if (inside && !latched_[i]) {
                latched_[i] = true;
                fx_.burst(h, ui::col::GREEN, 12);
            }
        }
        // 2) Ehtiyat yol: qollar yana açılıb sinə hündürlüyündə tutulubsa — dairələrə dəqiq girməsə də tut
        const Pose& p = in.pose;
        bool trayPose = false;
        if (p.ok(L_WRIST) && p.ok(R_WRIST) && p.ok(L_SHOULDER) && p.ok(R_SHOULDER) && in.shoulderWidth > 10) {
            const float sw = in.shoulderWidth, shY = 0.5f * (p.kp[L_SHOULDER].y + p.kp[R_SHOULDER].y);
            const auto inBand = [&](cv::Point2f w) { return w.y > shY - 0.8f * sw && w.y < shY + 1.6f * sw; };
            trayPose = std::fabs(p.kp[R_WRIST].x - p.kp[L_WRIST].x) > 1.6f * sw && inBand(p.kp[L_WRIST]) &&
                       inBand(p.kp[R_WRIST]);
        }
        trayPoseT_ = trayPose ? trayPoseT_ + dt : 0.f;
        if (trayPoseT_ > 0.4f) latched_[0] = latched_[1] = true;
        debugGrab(in, pts);

        if (latched_[0] && latched_[1]) {
            held_ = true;
            lostT_ = 0;
            trayPoseT_ = 0;
            starX_ = newStarX();
            spawnIn_ = 3.f;
            fx_.popup(center_ + cv::Point2f(0, -0.12f * H_), "Tutdun!", ui::col::GREEN, int(40 * sc_));
            go(Phase::PLAY);
        }
    }

    // RA_DEBUG=1 ilə işə salınanda: hər saniyə tutma vəziyyətini terminala yaz (problem axtarmaq üçün)
    void debugGrab(const Input& in, const std::vector<cv::Point2f>& pts) {
        static const bool on = std::getenv("RA_DEBUG") != nullptr;
        if (!on || int(phaseT_) == lastDebugSec_) return;
        lastDebugSec_ = int(phaseT_);
        std::fprintf(stderr, "[balans] poza=%d sw=%.0f dairələr=(%.0f,%.0f) (%.0f,%.0f) r=%.0f tutulub=%d%d əllər:",
                     int(in.pose.valid), sw_, handleL_.x, handleL_.y, handleR_.x, handleR_.y, grabR(), int(latched_[0]),
                     int(latched_[1]));
        for (const auto& q : pts)
            std::fprintf(stderr, " (%.0f,%.0f d=%.0f/%.0f)", q.x, q.y, dist(q, handleL_), dist(q, handleR_));
        std::fprintf(stderr, " skorlar: bilək %.2f %.2f\n", in.pose.score[L_WRIST], in.pose.score[R_WRIST]);
    }

    // Taxtanın mərkəzi və bucağı biləklərdən (yumşaldılmış). Əllər uzun müddət itərsə və ya
    // birləşərsə taxta buraxılmış sayılır → false.
    bool followHands(const Input& in, float dt) {
        const Pose& p = in.pose;
        const float sw = in.shoulderWidth > 10 ? in.shoulderWidth : sw_;
        if (p.ok(L_WRIST) && p.ok(R_WRIST) && std::fabs(p.kp[R_WRIST].x - p.kp[L_WRIST].x) > 0.8f * sw) {
            lostT_ = 0;
            // Soldakı və sağdakı bilək (sol/sağ etiketindən asılı olmadan)
            cv::Point2f lw = p.kp[L_WRIST], rw = p.kp[R_WRIST];
            if (lw.x > rw.x) std::swap(lw, rw);
            const float k = std::min(1.f, 12 * dt);
            center_ += ((lw + rw) * 0.5f - center_) * k;
            float target = clampf(std::atan2(rw.y - lw.y, rw.x - lw.x) * 1.3f, -0.6f, 0.6f);
            angle_ += (target - angle_) * k;
            return true;
        }
        lostT_ += dt;  // qısa itkilərdə son vəziyyət saxlanır
        return lostT_ < 1.0f;
    }

    void drop(const char* why, cv::Point2f vel, bool stillHeld) {
        --lives_;
        flash_ = 0.35f;
        fallP_ = trayPoint(x_, 1);
        fallV_ = vel;
        held_ = stillHeld;
        obstacles_.clear();
        fx_.popup(fallP_ + cv::Point2f(0, -0.05f * H_), why, ui::col::RED, int(34 * sc_));
        go(Phase::DROP);
    }

    void updateWind(float dt) {
        if (t_ < 20) return;  // külək 20 saniyədən sonra başlayır
        gustIn_ -= dt;
        if (gustIn_ <= 0 && gustLeft_ <= 0) {
            gustLeft_ = rnd(1.2f, 2.0f);
            windTarget_ = (rndi(0, 1) ? 1.f : -1.f) * rnd(0.1f, 0.25f) * H_ * (1 + t_ / 60.f);
        }
        if (gustLeft_ > 0) {
            gustLeft_ -= dt;
            if (gustLeft_ <= 0) {
                windTarget_ = 0;
                gustIn_ = rnd(4.f, 8.f);
            }
        }
        wind_ += (windTarget_ - wind_) * std::min(1.f, 3 * dt);
    }

    void spawnObstacle() {
        const cv::Point2f ball = trayPoint(x_, 1);
        Obstacle o;
        if (t_ < 8 || rnd(0.f, 1.f) < 0.62f) {
            // Quş: topun hündürlüyündə yandan uçur
            o.kind = Obstacle::BIRD;
            o.r = 0.035f * H_;
            const bool fromRight = rndi(0, 1);
            o.p = {fromRight ? W_ + o.r : -o.r, ball.y + rnd(-0.03f, 0.03f) * H_};
            o.v = {(fromRight ? -1.f : 1.f) * rnd(0.3f, 0.45f) * W_ * (1 + t_ / 120.f), 0};
            o.warn = 1.1f;
        } else {
            // Daş: topun üstünə yuxarıdan düşür
            o.kind = Obstacle::ROCK;
            o.r = 0.04f * H_;
            o.p = {ball.x + rnd(-0.02f, 0.02f) * W_, -o.r};
            o.v = {0, 0.1f * H_};
            o.warn = 0.9f;
        }
        obstacles_.push_back(o);
    }

    void updateObstacles(float dt) {
        spawnIn_ -= dt;
        if (spawnIn_ <= 0) {
            spawnObstacle();
            spawnIn_ = std::max(2.0f, 4.2f - 0.03f * t_) * rnd(0.8f, 1.2f);  // getdikcə sıxlaşır
        }
        const cv::Point2f ball = trayPoint(x_, 1);
        const cv::Point2f d(std::cos(angle_), std::sin(angle_));
        const cv::Point2f a = center_ - d * (trayLen() * 0.5f), b = center_ + d * (trayLen() * 0.5f);
        for (size_t i = 0; i < obstacles_.size();) {
            Obstacle& o = obstacles_[i];
            bool remove = false;
            if (o.warn > 0) {
                o.warn -= dt;
                ++i;
                continue;
            }
            if (o.kind == Obstacle::BIRD) {
                o.p += o.v * dt;
                o.flap += dt * 14;
            } else {
                o.v.y += 1.2f * H_ * dt;
                o.p += o.v * dt;
            }
            if (dist(o.p, ball) < o.r + ballR() * 0.9f) {  // topu vurdu
                const bool bird = o.kind == Obstacle::BIRD;
                drop(bird ? "Quş topu vurdu!" : "Daş topu vurdu!",
                     bird ? cv::Point2f((o.v.x > 0 ? 1.f : -1.f) * 0.5f * W_, -0.4f * H_)
                          : cv::Point2f(rnd(-0.2f, 0.2f) * W_, 0.3f * H_),
                     true);
                return;  // drop maneələri təmizləyir
            }
            if (o.kind == Obstacle::BIRD) {
                const bool passed = o.v.x > 0 ? o.p.x > ball.x + 2 * o.r : o.p.x < ball.x - 2 * o.r;
                if (passed && !o.dodged) dodge(o);
                remove = o.p.x < -3 * o.r || o.p.x > W_ + 3 * o.r;
            } else {
                if (distToSegment(o.p, a, b) < o.r + 0.015f * H_) {  // daş taxtaya dəyib parçalandı
                    fx_.burst(o.p, {120, 120, 130}, 14);
                    dodge(o);
                    remove = true;
                } else if (o.p.y - o.r > H_) {
                    dodge(o);
                    remove = true;
                }
            }
            if (remove) obstacles_.erase(obstacles_.begin() + long(i));
            else ++i;
        }
    }

    void dodge(Obstacle& o) {
        if (o.dodged) return;
        o.dodged = true;
        ++dodged_;
        scoreF_ += 15;
        fx_.popup(trayPoint(x_, 4), "Yayındın! +15", ui::col::GREEN);
    }

    void drawTray(cv::Mat& img) const {
        const float L = phase_ == Phase::GRAB ? len_ : trayLen();
        const cv::Point2f d(std::cos(angle_), std::sin(angle_));
        const int th = std::max(4, int(0.03f * H_));
        cv::line(img, P(center_ - d * (L * 0.5f)), P(center_ + d * (L * 0.5f)), {40, 90, 140}, th, cv::LINE_AA);
        cv::line(img, P(center_ - d * (L * 0.5f)), P(center_ + d * (L * 0.5f)), {70, 140, 200}, std::max(2, th / 3),
                 cv::LINE_AA);
    }

    void drawBall(cv::Mat& img, cv::Point2f c) const {
        const int r = int(ballR());
        cv::circle(img, P(c), r, accent(), -1, cv::LINE_AA);
        cv::circle(img, P(c + cv::Point2f(-0.35f, -0.35f) * float(r)), std::max(2, r / 3), {240, 220, 250}, -1,
                   cv::LINE_AA);
        cv::circle(img, P(c), r, ui::col::WHITE, std::max(1, int(2 * sc_)), cv::LINE_AA);
    }

    static void drawBird(cv::Mat& img, cv::Point2f c, float r, int dirn, float flap) {
        const int t = std::max(2, int(r / 4));
        const float w = std::sin(flap) * 0.8f * r;
        cv::line(img, P(c), P(c + cv::Point2f(-1.1f * r, -w)), {50, 50, 60}, t, cv::LINE_AA);
        cv::line(img, P(c), P(c + cv::Point2f(1.1f * r, -w)), {50, 50, 60}, t, cv::LINE_AA);
        cv::ellipse(img, P(c), {int(0.7f * r), int(0.4f * r)}, 0, 0, 360, {40, 40, 50}, -1, cv::LINE_AA);
        std::vector<cv::Point> beak{P(c + cv::Point2f(dirn * 0.65f * r, -0.12f * r)),
                                    P(c + cv::Point2f(dirn * 1.05f * r, 0)),
                                    P(c + cv::Point2f(dirn * 0.65f * r, 0.12f * r))};
        cv::fillConvexPoly(img, beak, {0, 150, 255}, cv::LINE_AA);
        cv::circle(img, P(c + cv::Point2f(dirn * 0.4f * r, -0.12f * r)), std::max(1, int(r / 8)), ui::col::WHITE, -1,
                   cv::LINE_AA);
    }

    void drawObstacle(cv::Mat& img, const Obstacle& o) const {
        const float s = sc_;
        const bool blink = int(o.warn * 8) % 2 == 0;
        if (o.warn > 0) {  // xəbərdarlıq: haradan gələcək
            if (!blink) return;
            cv::Point2f at = o.kind == Obstacle::BIRD
                                 ? cv::Point2f(o.v.x > 0 ? 34 * s : W_ - 34 * s, o.p.y)
                                 : cv::Point2f(o.p.x, ui::hudHeight(img) + 34 * s);
            std::vector<cv::Point> tri{P(at + cv::Point2f(0, -24 * s)), P(at + cv::Point2f(-22 * s, 16 * s)),
                                       P(at + cv::Point2f(22 * s, 16 * s))};
            cv::fillConvexPoly(img, tri, {40, 40, 230}, cv::LINE_AA);
            ui::textMid(img, "!", P(at + cv::Point2f(0, 2 * s)), int(26 * s), ui::col::WHITE, true, false);
            if (o.kind == Obstacle::ROCK)
                for (float y = at.y + 30 * s; y < center_.y; y += 24 * s)
                    cv::line(img, P({o.p.x, y}), P({o.p.x, y + 12 * s}), {60, 60, 230}, std::max(1, int(2 * s)));
            return;
        }
        if (o.kind == Obstacle::BIRD) {
            drawBird(img, o.p, o.r, o.v.x > 0 ? 1 : -1, o.flap);
        } else {
            static const float f[8] = {1.0f, 0.82f, 0.95f, 0.78f, 1.0f, 0.86f, 0.92f, 0.8f};
            std::vector<cv::Point> pts;
            for (int i = 0; i < 8; ++i) {
                float a = i * 2 * PI / 8 + 0.3f;
                pts.push_back(P(o.p + cv::Point2f(std::cos(a), std::sin(a)) * (o.r * f[i])));
            }
            cv::fillConvexPoly(img, pts, {110, 115, 125}, cv::LINE_AA);
            cv::polylines(img, std::vector<std::vector<cv::Point>>{pts}, true, {50, 50, 60}, std::max(1, int(2 * s)),
                          cv::LINE_AA);
        }
    }

    void drawWindIndicator(cv::Mat& img) const {
        if (std::fabs(wind_) < 0.03f * H_) return;
        const float s = sc_;
        const float k = clampf(std::fabs(wind_) / (0.4f * H_), 0.f, 1.f);
        // Aşağıda: yuxarı hissə daşların xəbərdarlıqları üçündür
        const int dirn = wind_ > 0 ? 1 : -1, y = int(0.88f * H_);
        for (int i = 0; i < 3; ++i) {
            int x = W_ / 2 + dirn * int((i - 1) * 60 * s);
            cv::arrowedLine(img, {x - dirn * int(25 * s), y}, {x + dirn * int(25 * s), y}, {230, 230, 230},
                            std::max(2, int(4 * s * (0.5f + k))), cv::LINE_AA, 0, 0.4);
        }
        ui::textMid(img, "KÜLƏK", {W_ / 2, y + int(30 * s)}, int(18 * s), ui::col::GREY);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int lives_ = 3, stars_ = 0, dodged_ = 0;
    float scoreF_ = 0, t_ = 0, overDelay_ = 1, flash_ = 0, phaseT_ = 0;
    float x_ = 0, v_ = 0, angle_ = 0, len_ = 400, sw_ = 90, starX_ = 0;
    float wind_ = 0, windTarget_ = 0, gustIn_ = 6, gustLeft_ = 0, spawnIn_ = 3, lostT_ = 0, trayPoseT_ = 0;
    int lastDebugSec_ = -1;
    bool held_ = false, handlesInit_ = false, latched_[2] = {false, false};  // latched_: hansı tərəf tutulub
    cv::Point2f center_, handleL_, handleR_, fallP_, fallV_;
    std::vector<Obstacle> obstacles_;
    Phase phase_ = Phase::GRAB;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeBalanceGame() { return std::make_unique<BalanceGame>(); }

}  // namespace ra
