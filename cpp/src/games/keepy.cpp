// Top saxla: topu başınla, əllərinlə, dizlərinlə və ayaqlarınla havada saxla, yerə düşməsin.
// Toxunuş zamanı bədən hissəsinin sürəti topa ötürülür. 3 top (can) var; 40 xaldan sonra ikinci top gəlir.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <optional>

namespace ra {
namespace {

struct Ball {
    cv::Point2f p, v;
    float r = 30, rot = 0, spin = 0;
    bool alive = true;
    float respawn = 0;
    float cooldown[6] = {};  // hər bədən hissəsi üçün təkrar toxunuş gecikməsi
};

// Topa toxuna bilən bədən hissəsi
struct Part {
    cv::Point2f p, v;
    float r;
    int points;
    const char* label;
};

enum PartId { HAND_L, HAND_R, HEAD, KNEE_L, KNEE_R, FOOT, PART_COUNT };

class KeepyGame : public Game {
public:
    const char* id() const override { return "top"; }
    std::string title() const override { return "Top saxla"; }
    std::string hint() const override {
        return "Topu başınla, əllərinlə və dizlərinlə havada saxla. Yerə düşməsin — 3 topun var.";
    }
    cv::Scalar accent() const override { return {40, 200, 255}; }
    int category() const override { return 2; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = Anim()
                                  .key(withArms(stand(), -100, -95, -60, 0), 0.5f, 0.f)   // əl aşağıda, top yuxarıda
                                  .key(withArms(stand(), -100, -95, 40, 85), 0.5f, 0.f);  // əl yuxarı vurur
        const float D = A.duration();
        panel(img, r, A, t, accent(), "Necə oynanır?",
              {"Topu əlinlə, başınla və ya dizinlə yuxarı vur", "Top yerə düşməsin — 3 topun var"}, accent(),
              ui::col::WHITE, [D](cv::Mat& m, const Joints& j, float tt) {
                  const float c = std::fmod(tt, D) / D;  // 0.5-də əl topa dəyir
                  const float h = 1.3f * j.u * std::fabs(std::cos(PI * c));
                  sport::drawBall(m, j.hand[1] + cv::Point2f(0, -0.45f * j.u - h), 0.4f * j.u, c * 6);
              });
    }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        sport::drawBall(img, cv::Point2f(c) + cv::Point2f(0, -0.25f * r), 0.5f * r, 0.3f);
        cv::circle(img, c + cv::Point(0, int(0.75f * r)), int(0.3f * r), ui::col::WHITE, std::max(1, r / 14),
                   cv::LINE_AA);  // baş
        cv::ellipse(img, c + cv::Point(0, int(0.2f * r)), {int(0.45f * r), int(0.18f * r)}, 0, 200, 340, accent(),
                    std::max(1, r / 14), cv::LINE_AA);  // hərəkət xətti
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        lives_ = 3;
        score_ = streak_ = bestStreak_ = touches_ = 0;
        t_ = 0;
        overDelay_ = 1.f;
        flash_ = 0;
        balls_.clear();
        balls_.push_back(newBall());
        for (auto& v : prevValid_) v = false;
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        flash_ = std::max(0.f, flash_ - dt);
        auto parts = collectParts(in, dt);
        if (lives_ <= 0) {
            overDelay_ -= dt;
            return;
        }
        t_ += dt;
        const float g = H_ * std::min(1.0f, 0.6f + 0.003f * t_);  // yavaş başlayır, getdikcə ağırlaşır

        for (auto& b : balls_) {
            if (!b.alive) {
                b.respawn -= dt;
                if (b.respawn <= 0) b = newBall();
                continue;
            }
            for (float& c : b.cooldown) c = std::max(0.f, c - dt);
            b.v.y += g * dt;
            b.p += b.v * dt;
            b.rot += b.spin * dt;
            // Divarlar və tavan
            if (b.p.x < b.r) { b.p.x = b.r; b.v.x = std::fabs(b.v.x) * 0.8f; }
            if (b.p.x > W_ - b.r) { b.p.x = W_ - b.r; b.v.x = -std::fabs(b.v.x) * 0.8f; }
            if (b.p.y < b.r) { b.p.y = b.r; b.v.y = std::fabs(b.v.y) * 0.5f; }

            for (int k = 0; k < PART_COUNT; ++k) {
                if (!parts[k]) continue;
                const Part& pt = *parts[k];
                cv::Point2f d = b.p - pt.p;
                float dl = len(d);
                if (dl >= b.r + pt.r) continue;
                cv::Point2f n = dl > 1e-3f ? d * (1.f / dl) : cv::Point2f(0, -1);
                cv::Point2f rel = b.v - pt.v;
                float vn = rel.dot(n);
                b.p = pt.p + n * (b.r + pt.r + 1);  // içəridən çıxar
                if (vn >= 0 || b.cooldown[k] > 0) continue;
                // Nisbi sürəti əks etdir, sonra topa yuxarı təkan ver ki, oyun oynanıla bilsin
                b.v -= n * ((1 + 0.8f) * vn);
                b.v.y = std::min(b.v.y, -(0.75f * H_ + 0.2f * std::max(0.f, -pt.v.y)));
                b.v.x = clampf(b.v.x, -0.6f * W_, 0.6f * W_);
                b.spin = clampf((pt.v.x - b.v.x) * 0.01f, -12.f, 12.f);
                b.cooldown[k] = 0.2f;
                ++streak_;
                ++touches_;
                bestStreak_ = std::max(bestStreak_, streak_);
                int gained = pt.points * (1 + streak_ / 10);  // hər 10 ardıcıl toxunuşda çarpan artır
                score_ += gained;
                fx_.popup(b.p + cv::Point2f(0, -b.r * 1.5f),
                          pt.label[0] ? cv::format("%s +%d", pt.label, gained) : cv::format("+%d", gained),
                          accent());
                fx_.burst(b.p, ui::col::WHITE, 8, 0.7f);
            }
            if (b.p.y - b.r > H_) {  // yerə düşdü
                b.alive = false;
                b.respawn = 1.5f;
                --lives_;
                streak_ = 0;
                flash_ = 0.3f;
                fx_.popup({b.p.x, H_ * 0.85f}, "-1 TOP", ui::col::RED);
            }
        }
        // İkinci top
        if (score_ >= 40 && balls_.size() == 1 && lives_ > 0) {
            balls_.push_back(newBall());
            fx_.popup({W_ * 0.5f, H_ * 0.25f}, "İKİNCİ TOP!", accent(), int(40 * sc_));
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        const Pose& p = in.pose;
        // Baş zonasını göstər
        if (p.ok(NOSE) && in.shoulderWidth > 10)
            cv::circle(img, P(headCenter(in)), int(0.38f * in.shoulderWidth), {255, 255, 255}, std::max(1, int(2 * sc_)),
                       cv::LINE_AA);
        for (int k : {L_KNEE, R_KNEE})
            if (p.ok(k)) cv::circle(img, P(p.kp[k]), int(0.045f * H_), accent(), std::max(1, int(2 * sc_)), cv::LINE_AA);
        for (const auto& b : balls_) {
            if (b.alive) {
                sport::drawBall(img, b.p, b.r, b.rot);
            } else if (lives_ > 0) {
                ui::textMid(img, "Top gəlir...", {W_ / 2, int(0.2f * H_)}, int(26 * sc_), ui::col::WHITE);
            }
        }
        fx_.draw(img);
        if (flash_ > 0) ui::panel(img, {0, 0, img.cols, img.rows}, {40, 40, 230}, flash_ * 0.8);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"ARDICIL: " + std::to_string(streak_), accent()},
                      {"", ui::col::WHITE}});
        sport::drawLives(img, lives_, 3);
    }

    bool finished() const override { return lives_ <= 0 && overDelay_ <= 0; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("Cəmi %d toxunuş, ən uzun seriya %d. Başla toxunuş 3, diz və ayaqla 2, əllə 1 xal verir; "
                          "hər 10 ardıcıl toxunuş xalı artırır.",
                          touches_, bestStreak_);
    }

private:
    Ball newBall() const {
        Ball b;
        b.r = 0.045f * H_;
        b.p = {W_ * 0.5f + rnd(-0.12f, 0.12f) * W_, 0.12f * H_};
        b.v = {rnd(-0.08f, 0.08f) * W_, 0};
        return b;
    }

    cv::Point2f headCenter(const Input& in) const {
        return in.pose.kp[NOSE] + cv::Point2f(0, -0.12f * in.shoulderWidth);
    }

    // Toxunan bədən hissələri; sürət əvvəlki kadrdakı mövqedən hesablanır
    std::array<std::optional<Part>, PART_COUNT> collectParts(const Input& in, float dt) {
        std::array<std::optional<Part>, PART_COUNT> out;
        const Pose& p = in.pose;
        const float sw = in.shoulderWidth > 10 ? in.shoulderWidth : 0.15f * H_;
        auto add = [&](int id, bool ok, cv::Point2f pos, float r, int pts, const char* label) {
            if (!ok) {
                prevValid_[id] = false;
                return;
            }
            cv::Point2f v(0, 0);
            if (prevValid_[id] && dt > 0) v = (pos - prev_[id]) * (1.f / dt);
            prev_[id] = pos;
            prevValid_[id] = true;
            out[id] = Part{pos, v, r, pts, label};
        };
        for (int i = 0; i < 2; ++i)
            add(i == 0 ? HAND_L : HAND_R, in.hands[i].valid, in.hands[i].pos, 0.065f * H_, 1, "");
        add(HEAD, p.ok(NOSE) && in.shoulderWidth > 10, p.ok(NOSE) ? headCenter(in) : cv::Point2f(), 0.38f * sw, 3,
            "BAŞ");
        add(KNEE_L, p.ok(L_KNEE), p.kp[L_KNEE], 0.045f * H_, 2, "DİZ");
        add(KNEE_R, p.ok(R_KNEE), p.kp[R_KNEE], 0.045f * H_, 2, "DİZ");
        // Ayaq: aşağıda olan topuq
        int foot = p.ok(L_ANKLE) && (!p.ok(R_ANKLE) || p.kp[L_ANKLE].y < p.kp[R_ANKLE].y) ? L_ANKLE : R_ANKLE;
        add(FOOT, p.ok(foot), p.kp[foot], 0.045f * H_, 2, "AYAQ");
        return out;
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int lives_ = 3, score_ = 0, streak_ = 0, bestStreak_ = 0, touches_ = 0;
    float t_ = 0, overDelay_ = 1, flash_ = 0;
    std::vector<Ball> balls_;
    cv::Point2f prev_[PART_COUNT];
    bool prevValid_[PART_COUNT] = {};
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeKeepyGame() { return std::make_unique<KeepyGame>(); }

}  // namespace ra
