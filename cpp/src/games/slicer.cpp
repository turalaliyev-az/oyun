// Kristal Kəsici: aşağıdan havaya atılan kristalları əlinin sürətli hərəkəti ilə kəs.
// Bir hərəkətlə bir neçə kristal kəsmək bonus verir; bombaya toxunmaq xal aparır.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

constexpr float ROUND_TIME = 60.f;

struct Crystal {
    enum Kind { NORMAL, GOLD, BOMB } kind = NORMAL;
    cv::Point2f p, v;
    float r = 0, rot = 0, spin = 0;
    int sides = 6;
    cv::Scalar color;
};

// Kəsilmiş kristalın yarısı
struct Shard {
    std::vector<cv::Point2f> poly;  // mərkəzə nisbətən
    cv::Point2f p, v;
    float rot, spin, life;
    cv::Scalar color;
};

const cv::Scalar PALETTE[] = {{255, 220, 0}, {220, 80, 255}, {120, 230, 60}, {0, 140, 255}, {230, 90, 140}};

class SlicerGame : public Game {
public:
    const char* id() const override { return "kesici"; }
    std::string title() const override { return "Kristal Kəsici"; }
    std::string hint() const override {
        return "Havaya atılan kristalları əlinin sürətli hərəkəti ilə kəs. Bombalara toxunma!";
    }
    cv::Scalar accent() const override { return {220, 80, 255}; }
    bool drawsOwnCursors() const override { return true; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        Crystal k;
        k.p = cv::Point2f(c);
        k.r = r * 0.8f;
        k.rot = 0.3f;
        k.sides = 6;
        k.color = {220, 80, 255};
        drawCrystal(img, k, std::max(1.f, r / 40.f));
        cv::line(img, {c.x - r, c.y + r / 2}, {c.x + r, c.y - r / 2}, ui::col::WHITE, std::max(2, r / 10),
                 cv::LINE_AA);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        G_ = 0.85f * H_;
        score_ = 0;
        timeLeft_ = ROUND_TIME;
        elapsed_ = 0;
        spawn_ = 0.6f;
        flash_ = 0;
        objs_.clear();
        shards_.clear();
        fx_.clear();
        fx_.setScale(sc_);
        for (int i = 0; i < 2; ++i) {
            lastSlice_[i] = -10;
            swipe_[i] = 0;
        }
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        flash_ = std::max(0.f, flash_ - dt);
        updateShards(dt);
        if (timeLeft_ <= 0) return;
        timeLeft_ = std::max(0.f, timeLeft_ - dt);
        elapsed_ += dt;

        // Dalğalar: vaxt keçdikcə bir dəfəyə daha çox obyekt atılır
        spawn_ -= dt;
        if (spawn_ <= 0) {
            int n = 1 + (elapsed_ > 15 ? rndi(0, 1) : 0) + (elapsed_ > 35 ? rndi(0, 1) : 0);
            for (int i = 0; i < n; ++i) launch();
            spawn_ = rnd(0.9f, 1.5f) * std::max(0.6f, 1.f - elapsed_ * 0.006f);
        }

        for (auto& o : objs_) {
            o.v.y += G_ * dt;
            o.p += o.v * dt;
            o.rot += o.spin * dt;
        }
        objs_.erase(std::remove_if(objs_.begin(), objs_.end(),
                                   [&](const Crystal& o) { return o.v.y > 0 && o.p.y - o.r > H_; }),
                    objs_.end());

        // Kəsmə: əl kifayət qədər sürətlə hərəkət edirsə, son kadrdakı yol xətti obyekti kəsir
        const float thr = sliceSpeed();
        for (int i = 0; i < 2; ++i) {
            const Hand& h = in.hands[i];
            if (!h.valid || !h.prevValid || h.speed < thr) continue;
            for (auto it = objs_.begin(); it != objs_.end();) {
                if (distToSegment(it->p, h.prev, h.pos) < it->r * 1.05f) {
                    slice(*it, h.pos - h.prev, i);
                    it = objs_.erase(it);
                } else {
                    ++it;
                }
            }
        }
    }

    void draw(cv::Mat& img, const Input& in) override {
        for (const auto& s : shards_) drawShard(img, s);
        for (const auto& o : objs_) {
            if (o.kind == Crystal::BOMB)
                drawBomb(img, o);
            else
                drawCrystal(img, o, sc_);
        }
        drawBlades(img, in);
        fx_.draw(img);
        if (flash_ > 0) ui::panel(img, {0, 0, img.cols, img.rows}, {40, 40, 230}, flash_ * 0.9);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {"VAXT: " + std::to_string(int(std::ceil(timeLeft_))) + "s", ui::col::GREEN}});
    }

    bool finished() const override { return timeLeft_ <= 0; }
    int score() const override { return score_; }

private:
    float sliceSpeed() const { return 0.9f * H_; }  // piksel/saniyə

    void launch() {
        Crystal c;
        float u = rnd(0.f, 1.f);
        if (elapsed_ > 6 && u < 0.17f) {
            c.kind = Crystal::BOMB;
            c.r = 0.05f * H_;
            c.color = {40, 40, 40};
        } else if (u < 0.27f) {
            c.kind = Crystal::GOLD;
            c.r = 0.045f * H_;
            c.sides = 6;
            c.color = ui::col::GOLD;
        } else {
            c.r = rnd(0.05f, 0.065f) * H_;
            c.sides = rndi(4, 6);
            c.color = PALETTE[rndi(0, 4)];
        }
        c.p = {rnd(0.12f, 0.88f) * W_, H_ + c.r};
        // Zirvə nöqtəsi ekranın yuxarı hissəsində olsun
        float peak = rnd(0.12f, 0.42f) * H_;
        float rise = c.p.y - peak;
        c.v.y = -std::sqrt(2 * G_ * rise);
        float flight = 2 * std::sqrt(2 * rise / G_);
        c.v.x = (rnd(0.2f, 0.8f) * W_ - c.p.x) / flight;
        c.rot = rnd(0.f, 2 * PI);
        c.spin = rnd(-2.5f, 2.5f);
        objs_.push_back(c);
    }

    void slice(const Crystal& c, cv::Point2f dir, int hand) {
        if (c.kind == Crystal::BOMB) {
            score_ = std::max(0, score_ - 30);
            flash_ = 0.4f;
            swipe_[hand] = 0;
            fx_.burst(c.p, {0, 140, 255}, 30, 1.4f);
            fx_.burst(c.p, {40, 40, 230}, 20, 1.0f);
            fx_.popup(c.p, "BOMBA! -30", ui::col::RED);
            return;
        }
        // Bir hərəkətdə ardıcıl kəsmələr kombo sayılır
        swipe_[hand] = (elapsed_ - lastSlice_[hand] < 0.35f) ? swipe_[hand] + 1 : 1;
        lastSlice_[hand] = elapsed_;
        int base = c.kind == Crystal::GOLD ? 30 : 10;
        int bonus = 5 * (swipe_[hand] - 1);
        score_ += base + bonus;
        fx_.popup(c.p, bonus > 0 ? cv::format("+%d KOMBO", base + bonus) : cv::format("+%d", base), c.color);
        fx_.burst(c.p, c.color, 12);

        // Kristalı kəsmə xətti boyunca iki yarıya böl
        auto poly = worldPoly(c);
        float l = std::max(1e-3f, len(dir));
        cv::Point2f d = dir * (1.f / l);
        cv::Point2f n(-d.y, d.x);
        for (float sign : {1.f, -1.f}) {
            std::vector<cv::Point2f> half;
            for (size_t i = 0; i < poly.size(); ++i) {
                cv::Point2f a = poly[i], b = poly[(i + 1) % poly.size()];
                float da = sign * (a - c.p).dot(n), db = sign * (b - c.p).dot(n);
                if (da >= 0) half.push_back(a);
                if ((da >= 0) != (db >= 0)) half.push_back(a + (b - a) * (da / (da - db)));
            }
            if (half.size() < 3) continue;
            cv::Point2f ctr(0, 0);
            for (auto& q : half) ctr += q;
            ctr *= 1.f / half.size();
            for (auto& q : half) q -= ctr;
            shards_.push_back({half, ctr, c.v * 0.5f + n * (sign * 0.3f * H_), 0.f, rnd(-5.f, 5.f), 1.2f, c.color});
        }
    }

    void updateShards(float dt) {
        for (auto& s : shards_) {
            s.v.y += G_ * dt;
            s.p += s.v * dt;
            s.rot += s.spin * dt;
            s.life -= dt;
        }
        shards_.erase(std::remove_if(shards_.begin(), shards_.end(),
                                     [&](const Shard& s) { return s.life <= 0 || s.p.y > H_ * 1.3f; }),
                      shards_.end());
    }

    static std::vector<cv::Point2f> worldPoly(const Crystal& c) {
        std::vector<cv::Point2f> pts;
        for (int k = 0; k < c.sides; ++k) {
            float a = c.rot + 2 * PI * k / c.sides;
            pts.push_back(c.p + cv::Point2f(std::cos(a), std::sin(a)) * c.r);
        }
        return pts;
    }

    static cv::Scalar lighten(const cv::Scalar& c, float t) { return c * (1 - t) + ui::col::WHITE * t; }

    static void drawCrystal(cv::Mat& img, const Crystal& c, float sc) {
        auto poly = worldPoly(c);
        std::vector<cv::Point> pts, inner;
        for (auto& q : poly) {
            pts.push_back(P(q));
            inner.push_back(P(c.p + (q - c.p) * 0.5f));
        }
        cv::fillConvexPoly(img, pts, c.color, cv::LINE_AA);
        cv::fillConvexPoly(img, inner, lighten(c.color, 0.45f), cv::LINE_AA);
        for (auto& q : pts) cv::line(img, P(c.p), q, lighten(c.color, 0.6f), std::max(1, int(sc)), cv::LINE_AA);
        cv::polylines(img, std::vector<std::vector<cv::Point>>{pts}, true, ui::col::WHITE,
                      std::max(2, int(2 * sc)), cv::LINE_AA);
    }

    void drawBomb(cv::Mat& img, const Crystal& c) const {
        cv::Point ctr = P(c.p);
        int r = int(c.r);
        cv::circle(img, ctr, r, {35, 35, 35}, -1, cv::LINE_AA);
        cv::circle(img, P(c.p + cv::Point2f(-0.35f, -0.35f) * c.r), std::max(2, r / 4), {90, 90, 90}, -1,
                   cv::LINE_AA);
        cv::circle(img, ctr, r, {40, 40, 230}, std::max(2, int(3 * sc_)), cv::LINE_AA);
        // Fitil və qığılcım
        cv::Point2f d(std::cos(c.rot - PI / 2), std::sin(c.rot - PI / 2));
        cv::Point2f a = c.p + d * c.r, b = c.p + d * (c.r * 1.45f);
        cv::line(img, P(a), P(b), {120, 160, 200}, std::max(2, int(3 * sc_)), cv::LINE_AA);
        cv::circle(img, P(b), std::max(2, int(rnd(4.f, 8.f) * sc_)), {0, 210, 255}, -1, cv::LINE_AA);
        ui::textMid(img, "!", ctr, int(c.r * 1.1f), {40, 40, 230}, true, false);
    }

    static void drawShard(cv::Mat& img, const Shard& s) {
        float cs = std::cos(s.rot), sn = std::sin(s.rot);
        std::vector<cv::Point> pts;
        for (auto& q : s.poly) pts.push_back(P(s.p + cv::Point2f(q.x * cs - q.y * sn, q.x * sn + q.y * cs)));
        float k = clampf(s.life / 1.2f, 0.f, 1.f);
        cv::fillConvexPoly(img, pts, s.color * (0.4 + 0.6 * k), cv::LINE_AA);
        cv::polylines(img, std::vector<std::vector<cv::Point>>{pts}, true, ui::col::WHITE, 1, cv::LINE_AA);
    }

    // Əllərin izi bıçaq kimi: sürətli hərəkətdə parlaq ağ, yavaşda sönük
    void drawBlades(cv::Mat& img, const Input& in) const {
        const cv::Scalar handCol[2] = {{255, 190, 0}, {255, 90, 200}};
        for (int i = 0; i < 2; ++i) {
            const Hand& h = in.hands[i];
            if (!h.valid) continue;
            bool active = h.speed >= sliceSpeed();
            const auto& tr = h.trail;
            for (size_t k = 1; k < tr.size(); ++k) {
                int th = std::max(1, int((k + 1) * (active ? 2.2f : 1.0f) * sc_));
                cv::line(img, P(tr[k - 1]), P(tr[k]), handCol[i], th + int(4 * sc_), cv::LINE_AA);
                if (active) cv::line(img, P(tr[k - 1]), P(tr[k]), ui::col::WHITE, th, cv::LINE_AA);
            }
            cv::circle(img, P(h.pos), int(10 * sc_), active ? ui::col::WHITE : handCol[i], -1, cv::LINE_AA);
            cv::circle(img, P(h.pos), int(18 * sc_), handCol[i], std::max(2, int(3 * sc_)), cv::LINE_AA);
        }
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1, G_ = 600;
    int score_ = 0;
    float timeLeft_ = ROUND_TIME, elapsed_ = 0, spawn_ = 0, flash_ = 0;
    float lastSlice_[2] = {-10, -10};
    int swipe_[2] = {0, 0};
    std::vector<Crystal> objs_;
    std::vector<Shard> shards_;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeSlicerGame() { return std::make_unique<SlicerGame>(); }

}  // namespace ra
