// Nim: kombinator oyun nəzəriyyəsinin klassik oyunu. Növbə ilə bir sıradan istədiyin qədər daş
// götürülür, son daşı götürən qazanır. Qazanan strategiya (Bouton, 1901): gedişindən sonra bütün
// sıraların ikilik XOR-u (nim-cəmi) 0 olmalıdır. AI 3 oyunda getdikcə daha az səhv edir.
//
// İdarəetmə: daşın üzərində əlini saxla — o daş və sağındakıların hamısı götürülür.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

#include <numeric>

namespace ra {
namespace {

constexpr int MATCHES = 3;
constexpr int MAX_STONES = 7;
const float AI_MISTAKE[MATCHES] = {0.5f, 0.25f, 0.0f};  // AI-nin təsadüfi gediş ehtimalı
const char* LEVELS[MATCHES] = {"Asan", "Orta", "Çətin"};
const cv::Scalar STONE_COL(150, 165, 175);

int nimSum(const std::vector<int>& p) {
    int x = 0;
    for (int v : p) x ^= v;
    return x;
}

std::string bits(int v) {
    std::string s;
    for (int b = 2; b >= 0; --b) s += (v >> b & 1) ? '1' : '0';
    return s;
}

class NimGame : public Game {
public:
    const char* id() const override { return "nim"; }
    std::string title() const override { return "Nim"; }
    std::string hint() const override {
        return "Növbə ilə bir sıradan daş götür, sonuncunu götürən qazanır. Sirr ikilik XOR-dadır.";
    }
    cv::Scalar accent() const override { return {170, 230, 120}; }
    int category() const override { return 1; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        const int rows[3] = {1, 3, 5};
        const int sr = std::max(2, r / 7);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < rows[i]; ++j) {
                cv::Point p(c.x + (j - rows[i] / 2) * sr * 3, c.y + (i - 1) * sr * 3);
                cv::circle(img, p, sr, STONE_COL, -1, cv::LINE_AA);
                cv::circle(img, p, sr, ui::col::WHITE, 1, cv::LINE_AA);
            }
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = wins_ = match_ = 0;
        done_ = false;
        fx_.clear();
        fx_.setScale(sc_);
        startMatch();
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        switch (phase_) {
            case Phase::PLAYER:
                if (phaseT_ < 0.5f) break;
                for (int i = 0; i < int(piles_.size()); ++i)
                    for (int j = 0; j < piles_[i]; ++j)
                        if (stones_[i][j].update(in, dt, 1.1f, false)) {
                            take(i, piles_[i] - j, true);
                            return;
                        }
                break;
            case Phase::AI_THINK:
                if (phaseT_ > 1.0f) {
                    chooseAiMove();
                    go(Phase::AI_SHOW);
                }
                break;
            case Phase::AI_SHOW:
                if (phaseT_ > 1.1f) take(aiPile_, aiTake_, false);
                break;
            case Phase::MATCH_END:
                if (phaseT_ > 3.2f) {
                    if (++match_ >= MATCHES) done_ = true;
                    else startMatch();
                }
                break;
        }
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        const int hudH = ui::hudHeight(img);
        // Növbə göstəricisi
        if (phase_ == Phase::PLAYER) {
            ui::textMid(img, "SƏNİN NÖVBƏN", {W_ / 2, hudH + int(28 * s)}, int(30 * s), ui::col::GREEN);
            ui::textMid(img, "Daşın üzərində əlini saxla: o daş və sağındakıların hamısı götürülür",
                        {W_ / 2, hudH + int(58 * s)}, int(17 * s), ui::col::GREY, false);
        } else if (phase_ == Phase::AI_THINK || phase_ == Phase::AI_SHOW) {
            std::string dots(1 + int(phaseT_ * 3) % 3, '.');
            ui::textMid(img, "AI DÜŞÜNÜR" + dots, {W_ / 2, hudH + int(28 * s)}, int(30 * s), accent());
        }

        // Hover önizləməsi: hansı daşlar götürüləcək
        int hovRow = -1, hovFrom = -1;
        float hovProg = 0;
        for (int i = 0; i < int(piles_.size()); ++i)
            for (int j = 0; j < piles_[i]; ++j)
                if (phase_ == Phase::PLAYER && stones_[i][j].hovered && stones_[i][j].progress >= hovProg) {
                    hovRow = i;
                    hovFrom = j;
                    hovProg = stones_[i][j].progress;
                }

        for (int i = 0; i < int(piles_.size()); ++i) {
            const int y = rowY(i);
            ui::textMid(img, std::string(1, char('A' + i)), {stoneX(0) - int(0.07f * W_), y}, int(34 * s), accent());
            for (int j = 0; j < MAX_STONES; ++j) {
                cv::Point c(stoneX(j), y);
                if (j >= piles_[i]) {  // götürülmüş yer
                    cv::circle(img, c, stoneR(), {90, 90, 90}, std::max(1, int(2 * s)), cv::LINE_AA);
                    continue;
                }
                const bool aiMark = phase_ == Phase::AI_SHOW && i == aiPile_ && j >= piles_[i] - aiTake_;
                const bool myMark = i == hovRow && j >= hovFrom;
                cv::Scalar fill = STONE_COL;
                if (myMark) fill = {80, 80, 220};
                if (aiMark) fill = (int(phaseT_ * 6) % 2) ? cv::Scalar(80, 80, 220) : STONE_COL;
                cv::circle(img, c, stoneR(), fill, -1, cv::LINE_AA);
                cv::circle(img, c + cv::Point(-stoneR() / 3, -stoneR() / 3), stoneR() / 4, {220, 225, 230}, -1,
                           cv::LINE_AA);
                cv::circle(img, c, stoneR(), ui::col::WHITE, std::max(1, int(2 * s)), cv::LINE_AA);
                if (i == hovRow && j == hovFrom)
                    ui::ring(img, c, stoneR() + int(8 * s), hovProg, ui::col::WHITE, std::max(2, int(5 * s)));
            }
        }
        drawBinaryPanel(img);
        ui::textMid(img, "Strategiya: gedişindən sonra bütün sıraların XOR-u (nim-cəmi) 0 olsun.",
                    {W_ / 2, int(0.93f * H_)}, int(18 * s), ui::col::GREY, false);

        if (phase_ == Phase::MATCH_END) {
            cv::Rect box(int(0.25f * W_), int(0.36f * H_), int(0.5f * W_), int(0.2f * H_));
            ui::panel(img, box, ui::col::PANEL, 0.9, int(18 * s));
            ui::roundRect(img, box, int(18 * s), playerWon_ ? ui::col::GREEN : ui::col::RED, std::max(2, int(3 * s)));
            ui::textMid(img, playerWon_ ? "QAZANDIN!" : "AI QAZANDI", {W_ / 2, box.y + int(48 * s)}, int(48 * s),
                        playerWon_ ? ui::col::GREEN : ui::col::RED);
            ui::textMid(img, playerWon_ ? cv::format("+%d xal", 100 * (match_ + 1)) : "Son daşı AI götürdü",
                        {W_ / 2, box.y + int(100 * s)}, int(24 * s), ui::col::WHITE);
        }
        fx_.draw(img);
        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("OYUN %d/%d · %s", std::min(match_ + 1, MATCHES), MATCHES, LEVELS[std::min(match_, MATCHES - 1)]),
                       accent()},
                      {cv::format("QƏLƏBƏ: %d", wins_), ui::col::GREEN}});
    }

    bool finished() const override { return done_; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        return cv::format("%d/%d oyunu qazandın. Nim-in sirri: hər gedişdən sonra sıraların ikilik XOR-u "
                          "(nim-cəmi) 0 olsun — onda rəqib nə etsə də, son daşı sən götürəcəksən.",
                          wins_, MATCHES);
    }

private:
    enum class Phase { PLAYER, AI_THINK, AI_SHOW, MATCH_END };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
        // Gedişdən sonra əl çəkilməyincə növbəti daş götürülməsin
        for (auto& row : stones_)
            for (auto& b : row) {
                b.progress = 0;
                b.armed = false;
            }
    }

    void startMatch() {
        const int rows = match_ == MATCHES - 1 ? 4 : 3;
        // Oyunçu birinci gedir: başlanğıc nim-cəmi 0 olmamalıdır ki, düzgün oynayan qazana bilsin
        do {
            piles_.assign(rows, 0);
            for (auto& p : piles_) p = rndi(1, MAX_STONES);
        } while (nimSum(piles_) == 0 || std::accumulate(piles_.begin(), piles_.end(), 0) < 3 * rows + 2);
        stones_.assign(rows, std::vector<ui::HoverButton>(MAX_STONES));
        for (int i = 0; i < rows; ++i)
            for (int j = 0; j < MAX_STONES; ++j) {
                int w = stoneX(1) - stoneX(0), h = int(rowStep() * 0.9f);
                stones_[i][j].rect = cv::Rect(stoneX(j) - w / 2, rowY(i) - h / 2, w, h);
            }
        go(Phase::PLAYER);
    }

    void take(int pile, int n, bool byPlayer) {
        for (int j = piles_[pile] - n; j < piles_[pile]; ++j)
            fx_.burst(cv::Point2f(float(stoneX(j)), float(rowY(pile))), byPlayer ? cv::Scalar(80, 80, 220) : accent(), 6);
        piles_[pile] -= n;
        if (std::all_of(piles_.begin(), piles_.end(), [](int v) { return v == 0; })) {
            playerWon_ = byPlayer;
            if (byPlayer) {
                ++wins_;
                score_ += 100 * (match_ + 1);
                fx_.burst({W_ * 0.5f, H_ * 0.45f}, ui::col::GREEN, 30, 1.5f);
            }
            go(Phase::MATCH_END);
            return;
        }
        go(byPlayer ? Phase::AI_THINK : Phase::PLAYER);
    }

    void chooseAiMove() {
        const int ns = nimSum(piles_);
        if (ns != 0 && rnd(0.f, 1.f) >= AI_MISTAKE[match_]) {
            // Optimal gediş: nim-cəmini 0 edən sıranı tap
            for (int i = 0; i < int(piles_.size()); ++i) {
                int target = piles_[i] ^ ns;
                if (target < piles_[i]) {
                    aiPile_ = i;
                    aiTake_ = piles_[i] - target;
                    return;
                }
            }
        }
        if (ns == 0) {  // uduzan vəziyyət: ən böyük sıradan 1 daş götürüb vaxt qazan
            aiPile_ = int(std::max_element(piles_.begin(), piles_.end()) - piles_.begin());
            aiTake_ = 1;
            return;
        }
        std::vector<int> nonEmpty;  // "səhv": təsadüfi gediş
        for (int i = 0; i < int(piles_.size()); ++i)
            if (piles_[i] > 0) nonEmpty.push_back(i);
        aiPile_ = nonEmpty[rndi(0, int(nonEmpty.size()) - 1)];
        aiTake_ = rndi(1, piles_[aiPile_]);
    }

    // Sağda: hər sıranın ikilik yazılışı və XOR
    void drawBinaryPanel(cv::Mat& img) const {
        const float s = sc_;
        const int n = int(piles_.size());
        cv::Rect r(int(0.80f * W_), rowY(0) - int(0.06f * H_), int(0.17f * W_), rowStep() * n + int(0.12f * H_));
        ui::panel(img, r, ui::col::PANEL, 0.75, int(12 * s));
        ui::textMid(img, "İkilik", {r.x + r.width / 2, r.y + int(18 * s)}, int(16 * s), ui::col::GREY, false);
        for (int i = 0; i < n; ++i)
            ui::textMid(img, cv::format("%c  %d = %s", 'A' + i, piles_[i], bits(piles_[i]).c_str()),
                        {r.x + r.width / 2, rowY(i)}, int(20 * s), ui::col::WHITE, true, false);
        const int ly = rowY(n - 1) + rowStep() / 2;
        cv::line(img, {r.x + int(12 * s), ly}, {r.x + r.width - int(12 * s), ly}, ui::col::GREY, 1);
        const int ns = nimSum(piles_);
        ui::textMid(img, "XOR = " + bits(ns), {r.x + r.width / 2, ly + int(24 * s)}, int(22 * s),
                    ns == 0 ? ui::col::RED : ui::col::GREEN);
        ui::textMid(img, ns == 0 ? "növbədəki uduzur" : "növbədəki qazana bilər", {r.x + r.width / 2, ly + int(48 * s)},
                    int(14 * s), ui::col::GREY, false);
    }

    int rowStep() const { return int((piles_.size() > 3 ? 0.115f : 0.14f) * H_); }
    int rowY(int i) const { return int(0.30f * H_) + i * rowStep(); }
    int stoneX(int j) const { return int(0.30f * W_ + j * 0.068f * W_); }
    int stoneR() const { return int(0.024f * W_); }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    std::vector<int> piles_;
    std::vector<std::vector<ui::HoverButton>> stones_;
    Phase phase_ = Phase::PLAYER;
    float phaseT_ = 0;
    int match_ = 0, wins_ = 0, score_ = 0, aiPile_ = 0, aiTake_ = 1;
    bool playerWon_ = false, done_ = false;
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeNimGame() { return std::make_unique<NimGame>(); }

}  // namespace ra
