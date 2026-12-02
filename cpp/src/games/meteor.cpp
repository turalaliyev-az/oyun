// Meteor Yağışı: başını və gövdəni düşən meteorlardan qoru, əllərinlə ulduz topla.
// 3 can var; yaşadığın hər saniyə və hər ulduz xal gətirir. Oyun getdikcə çətinləşir.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

struct Meteor {
    cv::Point2f p, v;
    float r, rot;
};

struct Star {
    cv::Point2f p, v;
    float r, rot, spin;
};

// Oyunçunun "vurulma zonası": baş dairəsi + gövdə kapsulu (çiyin ortasından omba ortasına)
struct Body {
    bool valid = false;
    cv::Point2f head, ta, tb;
    float headR = 0, torsoR = 0;
};

class MeteorGame : public Game {
public:
    const char* id() const override { return "meteor"; }
    std::string title() const override { return "Meteor Yağışı"; }
    std::string hint() const override {
        return "Başını və gövdəni meteorlardan qoru, əllərinlə ulduz topla. 3 canın var.";
    }
    cv::Scalar accent() const override { return {0, 140, 255}; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::Point2f m(c.x + r * 0.25f, c.y + r * 0.25f);
        drawMeteor(img, {m, {-0.7f, 1.f}, r * 0.55f, 0.f}, std::max(1.f, r / 40.f));
        ui::star(img, {c.x - r * 0.55f, c.y - r * 0.5f}, r * 0.32f, 0.2f, ui::col::GOLD);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        lives_ = 3;
        scoreF_ = 0;
        t_ = 0;
        spawnM_ = 1.5f;  // ilk meteor bir az gec gəlsin
        spawnS_ = 2.0f;
        invuln_ = 0;
        flash_ = 0;
        overDelay_ = 1.0f;
        meteors_.clear();
        stars_.clear();
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        flash_ = std::max(0.f, flash_ - dt);
        invuln_ = std::max(0.f, invuln_ - dt);
        if (lives_ <= 0) {  // son partlayış görünsün deyə bir az gözlə
            overDelay_ -= dt;
            return;
        }
        t_ += dt;
        if (in.pose.valid) scoreF_ += 10.f * dt;  // yaşamaq üçün xal (yalnız oyunçu görünəndə)

        // Meteorlar: getdikcə daha tez-tez və daha sürətli
        spawnM_ -= dt;
        if (spawnM_ <= 0) {
            Meteor m;
            m.r = rnd(0.035f, 0.065f) * H_;
            m.p = {rnd(0.08f, 0.92f) * W_, -m.r};
            m.v = {rnd(-0.08f, 0.08f) * W_, H_ * (0.3f + 0.012f * t_) * rnd(0.8f, 1.2f)};
            m.rot = rnd(0.f, 2 * PI);
            meteors_.push_back(m);
            spawnM_ = std::max(0.3f, 1.4f - 0.02f * t_) * rnd(0.7f, 1.3f);  // yavaş başlayır
        }
        spawnS_ -= dt;
        if (spawnS_ <= 0) {
            float r = 0.035f * H_;
            stars_.push_back({{rnd(0.1f, 0.9f) * W_, -r}, {0, 0.25f * H_}, r, 0, rnd(-2.f, 2.f)});
            spawnS_ = rnd(1.8f, 3.2f);
        }

        for (auto& m : meteors_) m.p += m.v * dt;
        for (auto& s : stars_) {
            s.p += s.v * dt;
            s.rot += s.spin * dt;
        }

        const Body b = body(in);
        for (auto it = meteors_.begin(); it != meteors_.end();) {
            bool remove = it->p.y - it->r > H_ || it->p.x < -3 * it->r || it->p.x > W_ + 3 * it->r;
            if (!remove && b.valid && invuln_ <= 0 && hits(b, *it)) {
                --lives_;
                invuln_ = 2.0f;
                flash_ = 0.35f;
                fx_.burst(it->p, {0, 140, 255}, 24, 1.3f);
                fx_.popup(it->p, "-1 CAN", ui::col::RED);
                remove = true;
            }
            it = remove ? meteors_.erase(it) : it + 1;
        }
        for (auto it = stars_.begin(); it != stars_.end();) {
            bool caught = false;
            for (const auto& h : in.hands)
                if (h.valid && dist(h.pos, it->p) < it->r + 30 * sc_) caught = true;
            if (!caught && b.valid && dist(b.head, it->p) < it->r + b.headR) caught = true;
            if (caught) {
                scoreF_ += 25;
                fx_.burst(it->p, ui::col::GOLD, 16);
                fx_.popup(it->p, "+25", ui::col::GOLD);
            }
            bool remove = caught || it->p.y - it->r > H_;
            it = remove ? stars_.erase(it) : it + 1;
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const Body b = body(in);
        if (b.valid) {
            // Vurulma zonasını yarımşəffaf göstər; vurulandan sonra qırmızı yanıb-sönür
            bool blink = invuln_ > 0 && std::fmod(invuln_, 0.2f) < 0.1f;
            cv::Scalar c = invuln_ > 0 ? cv::Scalar(60, 60, 255) : cv::Scalar(255, 255, 255);
            if (!blink) {
                ui::translucent(img, 0.22, [&](cv::Mat& o) {
                    cv::circle(o, P(b.head), int(b.headR), c, -1, cv::LINE_AA);
                    cv::line(o, P(b.ta), P(b.tb), c, std::max(1, int(2 * b.torsoR)), cv::LINE_AA);
                });
            }
        }
        for (const auto& s : stars_) {
            ui::star(img, s.p, s.r, s.rot, ui::col::GOLD);
            ui::star(img, s.p, s.r, s.rot, ui::col::WHITE, std::max(1, int(2 * sc_)));
        }
        for (const auto& m : meteors_) drawMeteor(img, m, sc_);
        fx_.draw(img);
        if (flash_ > 0) ui::panel(img, {0, 0, img.cols, img.rows}, {40, 40, 230}, flash_ * 0.9);

        int sec = int(t_);
        ui::hud(img, {{"XAL: " + std::to_string(score()), ui::col::WHITE},
                      {cv::format("VAXT: %d:%02d", sec / 60, sec % 60), ui::col::GREEN},
                      {"", ui::col::WHITE}});
        // Canlar (ürəklər) üst panelin üçüncü hissəsində
        const int bh = ui::hudHeight(img);
        const int hs = int(30 * sc_);
        const int cx = img.cols * 5 / 6;
        for (int i = 0; i < 3; ++i) {
            cv::Point c(cx + (i - 1) * int(hs * 1.4f), bh / 2 - hs / 6);
            ui::heart(img, c, hs, i < lives_ ? cv::Scalar(70, 60, 240) : cv::Scalar(90, 90, 90));
        }
    }

    bool finished() const override { return lives_ <= 0 && overDelay_ <= 0; }
    int score() const override { return int(scoreF_); }

private:
    Body body(const Input& in) const {
        const Pose& p = in.pose;
        Body b;
        const float sw = in.shoulderWidth;
        if (!p.ok(L_SHOULDER) || !p.ok(R_SHOULDER) || sw < 10) return b;
        cv::Point2f sh = (p.kp[L_SHOULDER] + p.kp[R_SHOULDER]) * 0.5f;
        cv::Point2f head;
        if (p.ok(NOSE))
            head = p.kp[NOSE];
        else if (p.ok(L_EAR) && p.ok(R_EAR))
            head = (p.kp[L_EAR] + p.kp[R_EAR]) * 0.5f;
        else
            head = sh + cv::Point2f(0, -0.55f * sw);
        b.head = head + cv::Point2f(0, -0.08f * sw);  // başın mərkəzi burundan bir az yuxarıdadır
        b.headR = 0.36f * sw;
        b.ta = sh;
        b.tb = (p.ok(L_HIP) && p.ok(R_HIP)) ? (p.kp[L_HIP] + p.kp[R_HIP]) * 0.5f : sh + cv::Point2f(0, 1.5f * sw);
        b.torsoR = 0.45f * sw;
        b.valid = true;
        return b;
    }

    static bool hits(const Body& b, const Meteor& m) {
        float r = m.r * 0.75f;  // bir az bağışlayan toqquşma
        return dist(m.p, b.head) < r + b.headR || distToSegment(m.p, b.ta, b.tb) < r + b.torsoR;
    }

    static void drawMeteor(cv::Mat& img, const Meteor& m, float sc) {
        cv::Point2f dir = m.v * (1.f / std::max(1.f, len(m.v)));
        // Alov izi: uzaqda qırmızı və kiçik, yaxında sarı və böyük
        for (int k = 5; k >= 1; --k) {
            float t = (k - 1) / 4.f;
            cv::Point2f q = m.p - dir * (m.r * 0.55f * k);
            float rr = m.r * (1.f - 0.15f * k);
            cv::Scalar c(0, 200 - 140 * t, 255 - 55 * t);
            cv::circle(img, P(q), std::max(1, int(rr)), c, -1, cv::LINE_AA);
        }
        cv::circle(img, P(m.p), int(m.r), {50, 70, 110}, -1, cv::LINE_AA);
        for (int k = 0; k < 3; ++k) {  // kraterlər
            float a = m.rot + k * 2.1f;
            cv::Point2f q = m.p + cv::Point2f(std::cos(a), std::sin(a)) * (m.r * 0.45f);
            cv::circle(img, P(q), std::max(1, int(m.r * 0.18f)), {35, 50, 80}, -1, cv::LINE_AA);
        }
        cv::circle(img, P(m.p), int(m.r), {0, 140, 255}, std::max(2, int(3 * sc)), cv::LINE_AA);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int lives_ = 3;
    float scoreF_ = 0, t_ = 0, spawnM_ = 0, spawnS_ = 0, invuln_ = 0, flash_ = 0, overDelay_ = 1;
    std::vector<Meteor> meteors_;
    std::vector<Star> stars_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeMeteorGame() { return std::make_unique<MeteorGame>(); }

}  // namespace ra
