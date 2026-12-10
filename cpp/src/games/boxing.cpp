// Boks Çuvalı: çuval sağda-solda peyda olur, sürətli yumruqla vur.
// Zərbə gücü əl sürətinə görə hesablanır; ardıcıl vuruşlar kombo verir. 45 saniyə.
#include "games/game.hpp"
#include "games/demo.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 45.f;
constexpr float PUNCH_SPEED = 1300.f;  // px/s həddi (sc ilə vurulur)

class BoxingGame : public Game {
public:
    const char* id() const override { return "boks"; }
    std::string title() const override { return "Boks Çuvalı"; }
    std::string hint() const override {
        return "Çuvala sürətli yumruq at: əl sürətin nə qədər yüksəkdirsə, zərbə o qədər güclüdür.";
    }
    cv::Scalar accent() const override { return {60, 230, 255}; }

    int category() const override { return 2; }

    bool hasDemo() const override { return true; }
    void drawDemo(cv::Mat& img, cv::Rect r, float t) const override {
        using namespace demo;
        static const Anim A = Anim()
                                  .key(withArms(stand(), -100, -95, -60, 25), 0.2f, 0.4f)  // hazır, sonra sürətli uzanır
                                  .key(withArms(stand(), -100, -95, 0, 0), 0.6f, 0.2f);    // yumruq, sonra yavaş qayıdır
        panel(img, r, A, t, accent(), "Necə oynanır?",
              {"Əlini SÜRƏTLƏ çuvala tərəf uzat", "Sürət nə qədər yüksəkdirsə, zərbə o qədər güclüdür"}, accent(),
              ui::col::WHITE, {},
              [](cv::Mat& m, const Joints& j, float) {  // arxada: çuval
                  const float u = j.u;
                  const int x = P(j.ground + cv::Point2f(2.4f * u, 0)).x;
                  const int top = int(j.ground.y - 4.4f * u), bot = int(j.ground.y - 1.5f * u);
                  const int bw = int(0.95f * u);
                  cv::line(m, {x, top}, {x, int(j.ground.y - 5.6f * u)}, ui::col::GREY, std::max(1, int(0.05f * u)),
                           cv::LINE_AA);
                  cv::rectangle(m, {x - bw / 2, top, bw, bot - top}, {60, 80, 160}, -1, cv::LINE_AA);
                  cv::rectangle(m, {x - bw / 2, top, bw, bot - top}, ui::col::WHITE, std::max(1, int(0.05f * u)),
                                cv::LINE_AA);
              });
    }


    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        cv::line(img, {c.x, c.y - r}, {c.x, c.y - r / 2}, ui::col::GREY, std::max(2, r / 8), cv::LINE_AA);
        cv::rectangle(img, {c.x - r / 2, c.y - r / 2, r, int(1.4f * r)}, {60, 80, 160}, -1, cv::LINE_AA);
        cv::rectangle(img, {c.x - r / 2, c.y - r / 2, r, int(1.4f * r)}, ui::col::WHITE, std::max(1, r / 12), cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        combo_ = 1;
        timeLeft_ = ROUND_TIME;
        bagSide_ = 0;
        nextSide_ = -1;
        cooldown_ = 0.6f;
        knock_ = 0;
        hitTimer_ = 0;
        lastGain_ = 0;
        lastPower_ = 0;
        fx_.clear();
        fx_.setScale(sc_);
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        knock_ = std::max(0.f, knock_ - dt * 2.2f);
        if (nextSide_ >= 0 && knock_ < 0.35f) {  // yellənmə bitəndə çuval qarşı tərəfə keçir
            bagSide_ = nextSide_;
            nextSide_ = -1;
        }
        hitTimer_ += dt;
        if (combo_ > 1 && hitTimer_ > 4.f) combo_ = 1;
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);

        cooldown_ -= dt;
        if (cooldown_ <= 0) {
            const float bx = bagX();
            for (const auto& h : in.hands) {
                if (!h.valid || h.speed < PUNCH_SPEED * sc_) continue;
                if (std::fabs(h.pos.x - bx) > 0.11f * W_) continue;
                if (h.pos.y < 0.22f * H_ || h.pos.y > 0.72f * H_) continue;
                const float power = clampf((h.speed - PUNCH_SPEED * sc_) / (2200.f * sc_), 0.f, 1.f);
                const int gained = 10 + int(power * 15.f);
                score_ += gained;
                ++combo_;
                hitTimer_ = 0;
                knock_ = 1.f;
                hitDir_ = h.pos.x < bx ? 1.f : -1.f;  // zərbə istiqamətində yellən
                cooldown_ = 1.1f;
                lastGain_ = gained;
                lastPower_ = power;
                const cv::Point2f pc(bx, 0.42f * H_);
                fx_.popup(pc, "+" + std::to_string(gained), accent(), int(30 * sc_));
                if (power > 0.6f) fx_.popup(pc + cv::Point2f(0, 40.f * sc_), "GÜCLÜ!", ui::col::GOLD, int(26 * sc_));
                fx_.burst(pc, accent(), 12, 1.2f);
                nextSide_ = bagSide_ == 0 ? 1 : 0;
                break;
            }
        }
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        const float bx = bagX() + knockOff();
        // İp və asqı
        cv::line(img, {int(bx), 0}, {int(bx), int(0.16f * H_)}, ui::col::GREY, std::max(2, int(3 * s)), cv::LINE_AA);
        cv::rectangle(img, {int(bx) - int(14 * s), 0, int(28 * s), int(10 * s)}, ui::col::GREY, -1, cv::LINE_AA);
        // Çuval
        const int bw = int(0.13f * W_), bh = int(0.30f * H_);
        const cv::Rect bag(int(bx) - bw / 2, int(0.16f * H_), bw, bh);
        cv::rectangle(img, bag, {60, 80, 160}, -1, cv::LINE_AA);
        cv::rectangle(img, bag, {110, 60, 30}, std::max(2, int(4 * s)), cv::LINE_AA);
        cv::rectangle(img, cv::Rect(bag.x + int(8 * s), bag.y + int(8 * s), bag.width - int(16 * s), bag.height - int(16 * s)),
                      {110, 60, 30}, std::max(1, int(2 * s)), cv::LINE_AA);
        cv::ellipse(img, {int(bx), bag.y}, {bw / 2, int(10 * s)}, 0, 180, 360, {45, 50, 70}, -1, cv::LINE_AA);
        // Sürət tələbi göstəricisi
        ui::textMid(img, "Zərbə üçün əlini SÜRƏTLƏ yellə!", {W_ / 2, int(0.88f * H_)}, int(22 * s), ui::col::GREY, false);
        if (lastGain_ > 0 && knock_ > 0.5f) {
            const int pw = int(0.3f * W_ * lastPower_);
            cv::Rect bar(int(0.35f * W_), int(0.80f * H_), int(0.3f * W_), int(12 * s));
            cv::rectangle(img, bar, {70, 70, 70}, -1);
            cv::rectangle(img, cv::Rect(bar.x, bar.y, pw, bar.height), lastPower_ > 0.6f ? ui::col::GOLD : accent(), -1);
            ui::textMid(img, "GÜC", {int(0.35f * W_) - int(20 * s), bar.y + bar.height / 2}, int(16 * s), ui::col::GREY,
                        false);
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"KOMBO: x" + std::to_string(std::min(combo_, 5)), ui::col::YELLOW},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

private:
    float bagX() const { return (bagSide_ == 0 ? 0.28f : 0.72f) * W_; }
    float knockOff() const { return std::sin(knock_ * PI) * 0.12f * W_ * hitDir_; }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0, combo_ = 1;
    float timeLeft_ = ROUND_TIME, cooldown_ = 0, knock_ = 0, hitTimer_ = 0;
    int bagSide_ = 0, nextSide_ = -1, lastGain_ = 0;
    float hitDir_ = 1.f, lastPower_ = 0;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeBoxingGame() { return std::make_unique<BoxingGame>(); }

}  // namespace ra
