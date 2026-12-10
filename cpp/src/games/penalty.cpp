// Cərimə Zərbəsi: topuqla topa sürətli zərbə vur, qapıçını keç.
// Qapıçı 4 küncdən birini bağlayır; top boş küncə getsə qol olur. 10 zərbə.
#include "games/sport_util.hpp"
#include "games/demo.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr int KICKS = 10;
constexpr float GRAV = 900.f;

class PenaltyGame : public Game {
public:
    const char* id() const override { return "penalti"; }
    std::string title() const override { return "Cərimə Zərbəsi"; }
    std::string hint() const override {
        return "Ayağınla topa sürətli zərbə vur: topu qapıçının olmadığı küncə göndər. Üst künclər +5 əlavə xal.";
    }
    cv::Scalar accent() const override { return {255, 170, 90}; }

    int category() const override { return 2; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = Anim()
                                  .key(stand(), 0.3f, 0.4f)                                // hazır
                                  .key(withLegs(stand(), -95, -92, 80, -100), 0.15f, 0.1f) // diz qaldır
                                  .key(withLegs(stand(), -95, -92, 15, 15), 0.5f, 0.3f);   // zərbə
        panel(img, r, A, t, accent(), "Necə oynanır?",
              {"Topa topuqla SÜRƏTLİ zərbə vur", "Topu qapıçının bağlamadığı küncə göndər"}, accent(),
              ui::col::WHITE,
              [](cv::Mat& m, const Joints& j, float) {  // öndə: top ayaqla birlikdə uçur
                  sport::drawBall(m, j.foot[1] + cv::Point2f(0.2f * j.u, 0.35f * j.u), 0.32f * j.u, 0.2f);
              },
              [](cv::Mat& m, const Joints& j, float) {  // arxada: qapı çərçivəsi
                  const float u = j.u;
                  const cv::Point p1 = P(j.ground + cv::Point2f(1.4f * u, -2.6f * u));
                  const cv::Point p2 = P(j.ground + cv::Point2f(3.1f * u, -0.4f * u));
                  cv::rectangle(m, {p1.x, p1.y, p2.x - p1.x, p2.y - p1.y}, ui::col::WHITE,
                                std::max(2, int(0.06f * u)), cv::LINE_AA);
              });
    }


    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::rectangle(img, {c.x - r, c.y - r / 2, r * 2, r}, ui::col::WHITE, std::max(1, r / 8), cv::LINE_AA);
        sport::drawBall(img, cv::Point2f(float(c.x - r / 2), float(c.y + r / 2)), r * 0.45f, 0.3f);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        kicks_ = 0;
        goals_ = 0;
        prevAnkle_[0] = prevAnkle_[1] = {0, 0};
        prevOk_[0] = prevOk_[1] = false;
        result_ = "";
        resultColor_ = ui::col::WHITE;
        newKick();
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;

        // Topuq sürəti (Input-da əl sürəti var, topuqları özümüz izləyirik)
        const Pose& p = in.pose;
        cv::Point2f ank[2];
        bool ok[2];
        for (int i = 0; i < 2; ++i) {
            ok[i] = p.ok(i == 0 ? L_ANKLE : R_ANKLE);
            ank[i] = p.kp[i == 0 ? L_ANKLE : R_ANKLE];
        }

        if (flying_) {
            v_.y += GRAV * sc_ * dt;
            ball_.x += v_.x * dt;
            ball_.y += v_.y * dt;
            bool resolved = false;
            if (ball_.x >= planeX()) {
                resolved = true;
                if (ball_.y < crossbarY()) {
                    setResult("DİRƏKDƏN ÜSTƏ!", ui::col::YELLOW, 0);
                } else if (ball_.y > groundY()) {
                    setResult("QAPIDAN KƏNAR", ui::col::GREY, 0);
                } else {
                    int best = 0;
                    float bd = 1e9f;
                    for (int i = 0; i < 4; ++i) {
                        const float d = dist(ball_, corner(i));
                        if (d < bd) {
                            bd = d;
                            best = i;
                        }
                    }
                    if (best == goalie_) {
                        setResult("QAPICI TUTDU!", ui::col::RED, 0);
                    } else {
                        const int gained = 10 + (best < 2 ? 5 : 0);
                        ++goals_;
                        setResult(best < 2 ? "QOL! ÜST KÜNC" : "QOL!", ui::col::GREEN, gained);
                        fx_.burst(corner(best), ui::col::GREEN, 16, 1.3f);
                    }
                }
            } else if (ball_.y > groundY() + 0.03f * H_) {
                resolved = true;
                setResult("QAPIDAN KƏNAR", ui::col::GREY, 0);
            }
            if (resolved) {
                flying_ = false;
                go(REVEAL);
            }
        } else if (phase_ == READY) {
            for (int i = 0; i < 2; ++i) {
                if (!ok[i] || !prevOk_[i]) continue;
                const float speed = dist(ank[i], prevAnkle_[i]) / std::max(dt, 1e-3f);
                if (speed < 1200.f * sc_ || dist(ank[i], ball_) > 0.18f * H_) continue;
                cv::Point2f dir = ank[i] - prevAnkle_[i];
                if (len(dir) < 1e-3f) dir = {1, -1};
                dir = dir * (1.f / len(dir));
                v_ = dir * std::max(900.f * sc_, speed * 1.1f);
                flying_ = true;
                fx_.burst(ball_, ui::col::WHITE, 10);
                break;
            }
        } else if (phase_ == REVEAL) {
            if (phaseT_ > 1.9f) {
                ++kicks_;
                if (kicks_ >= KICKS)
                    finished_ = true;
                else
                    newKick();
            }
        }
        prevAnkle_[0] = ank[0];
        prevAnkle_[1] = ank[1];
        prevOk_[0] = ok[0];
        prevOk_[1] = ok[1];
    }

    void draw(cv::Mat& img, const Input& in) override {
        const float s = sc_;
        // Qapı çərçivəsi və tor
        cv::rectangle(img, {int(planeX()), int(crossbarY()), int(0.24f * W_), int(groundY() - crossbarY())},
                      {70, 70, 70}, std::max(1, int(2 * s)));
        cv::line(img, {int(planeX()), int(crossbarY())}, {int(0.98f * W_), int(crossbarY())}, ui::col::WHITE,
                 std::max(2, int(4 * s)), cv::LINE_AA);
        cv::line(img, {int(planeX()), int(groundY())}, {int(0.98f * W_), int(groundY())}, ui::col::WHITE,
                 std::max(2, int(4 * s)), cv::LINE_AA);
        cv::line(img, {int(planeX()), int(crossbarY())}, {int(planeX()), int(groundY())}, ui::col::WHITE,
                 std::max(2, int(4 * s)), cv::LINE_AA);
        cv::line(img, {int(0.98f * W_), int(crossbarY())}, {int(0.98f * W_), int(groundY())}, ui::col::WHITE,
                 std::max(2, int(4 * s)), cv::LINE_AA);
        // Qapıçı
        if (phase_ == REVEAL)
            drawGoalie(img, corner(goalie_));
        else
            drawGoalie(img, {0.86f * W_, groundY()});
        // Top
        sport::drawBall(img, ball_, 24.f * sc_, 0);
        // Nəticə
        if (phase_ == REVEAL)
            ui::textMid(img, result_, {W_ / 2, int(0.20f * H_)}, int(44 * s), resultColor_);
        else if (phase_ == READY)
            ui::textMid(img, "Topa topuqla sürətli zərbə vur!", {W_ / 2, int(0.20f * H_)}, int(26 * s), ui::col::YELLOW);
        if (in.pose.valid && !sport::legsVisible(in.pose)) sport::legsHint(img);
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("ZƏRBƏ: %d/%d", kicks_, KICKS), accent()},
                      {"QOL: " + std::to_string(goals_), ui::col::GREEN}});
    }

    bool finished() const override { return finished_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("%d qol / 10 zərbə. Qapıçı hər zərbədə bir küncü bağlayır: topu boş küncə göndər. "
                          "Üst künclər daha çox xal verir, amma dirəyə dəymək riski var.",
                          goals_);
    }

private:
    enum Phase { READY, REVEAL };

    void go(Phase ph) {
        phase_ = ph;
        phaseT_ = 0;
    }

    void newKick() {
        ball_ = {0.30f * W_, 0.80f * H_};
        v_ = {0, 0};
        flying_ = false;
        goalie_ = rndi(0, 3);
        result_ = "";
        go(READY);
    }

    void setResult(const char* text, const cv::Scalar& col, int gained) {
        result_ = text;
        resultColor_ = col;
        score_ += gained;
    }

    float planeX() const { return 0.74f * W_; }
    float crossbarY() const { return 0.26f * H_; }
    float groundY() const { return 0.82f * H_; }
    cv::Point2f corner(int i) const {
        const cv::Point2f c[4] = {{0.79f * W_, 0.30f * H_}, {0.93f * W_, 0.30f * H_}, {0.79f * W_, 0.78f * H_},
                                  {0.93f * W_, 0.78f * H_}};
        return c[i];
    }

    void drawGoalie(cv::Mat& img, cv::Point2f c) const {
        const float s = sc_;
        const cv::Scalar col(60, 120, 240);
        cv::circle(img, P(c + cv::Point2f(0, -46.f * s)), int(14 * s), col, -1, cv::LINE_AA);
        cv::line(img, P(c + cv::Point2f(0, -32.f * s)), P(c), col, std::max(2, int(5 * s)), cv::LINE_AA);
        cv::line(img, P(c + cv::Point2f(0, -24.f * s)), P(c + cv::Point2f(-22.f * s, -10.f * s)), col,
                 std::max(2, int(4 * s)), cv::LINE_AA);
        cv::line(img, P(c + cv::Point2f(0, -24.f * s)), P(c + cv::Point2f(22.f * s, -10.f * s)), col,
                 std::max(2, int(4 * s)), cv::LINE_AA);
        cv::line(img, P(c), P(c + cv::Point2f(-14.f * s, 24.f * s)), col, std::max(2, int(4 * s)), cv::LINE_AA);
        cv::line(img, P(c), P(c + cv::Point2f(14.f * s, 24.f * s)), col, std::max(2, int(4 * s)), cv::LINE_AA);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, kicks_ = 0, goals_ = 0, goalie_ = 0;
    bool flying_ = false, finished_ = false;
    cv::Point2f ball_{0, 0}, v_{0, 0};
    cv::Point2f prevAnkle_[2];
    bool prevOk_[2];
    float phaseT_ = 0;
    Phase phase_ = READY;
    std::string result_;
    cv::Scalar resultColor_ = ui::col::WHITE;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makePenaltyGame() { return std::make_unique<PenaltyGame>(); }

}  // namespace ra

