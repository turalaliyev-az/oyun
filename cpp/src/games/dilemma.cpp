// Məhbus Dilemması (təkrarlanan): hər raundda rəqiblə eyni anda "əməkdaşlıq" və ya "xəyanət" seç.
// Hər rəqibin gizli strategiyası var (Tit-for-Tat, Grim Trigger, ...). Raundların sayı əvvəlcədən
// bilinmir — bu, "gələcəyin kölgəsi"dir: əməkdaşlığı sərfəli edən məhz budur.
//
// Xal cədvəli (sən : rəqib):  ikisi də əməkdaşlıq 3:3, ikisi də xəyanət 1:1,
//                            sən xəyanət / o əməkdaşlıq 5:0, əksinə 0:5.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

namespace ra {
namespace {

enum Move { COOP = 0, DEFECT = 1 };
const int PAYOFF[2][2] = {{3, 0}, {5, 1}};  // [mənim seçimim][rəqibin seçimi] → mənim xalım
const char* MOVE_NAME[2] = {"ƏMƏKDAŞLIQ", "XƏYANƏT"};
const cv::Scalar MOVE_COLOR[2] = {{90, 210, 90}, {70, 70, 235}};

using History = std::vector<int>;

struct Strategy {
    const char* name;
    const char* en;
    const char* desc;
    int (*decide)(const History& mine, const History& theirs);  // mine = rəqibin öz addımları
};

const Strategy STRATEGIES[] = {
    {"Güzgü", "Tit-for-Tat", "İlk raundda əməkdaşlıq edir, sonra sənin əvvəlki addımını təkrarlayır.",
     [](const History&, const History& t) { return t.empty() ? int(COOP) : t.back(); }},
    {"Kinli", "Grim Trigger", "Sən bir dəfə xəyanət edənə qədər əməkdaşlıq edir, sonra heç vaxt bağışlamır.",
     [](const History&, const History& t) {
         return std::find(t.begin(), t.end(), int(DEFECT)) != t.end() ? int(DEFECT) : int(COOP);
     }},
    {"Fırıldaqçı", "Always Defect", "Həmişə xəyanət edir. Ona qarşı əməkdaşlıq yalnız itki gətirir.",
     [](const History&, const History&) { return int(DEFECT); }},
    {"Sadəlövh", "Always Cooperate", "Nə olursa olsun əməkdaşlıq edir. Onu istismar etmək asandır.",
     [](const History&, const History&) { return int(COOP); }},
    {"Təsadüfi", "Random", "Hər raundda 50/50 seçir. Davranışını təxmin etmək mümkün deyil.",
     [](const History&, const History&) { return rndi(0, 1); }},
    {"Pavlov", "Win-Stay, Lose-Shift",
     "Əvvəlki raundda ikiniz eyni seçimi etmisinizsə əməkdaşlıq edir, fərqli olubsa xəyanət edir.",
     [](const History& m, const History& t) {
         return m.empty() ? int(COOP) : (m.back() == t.back() ? int(COOP) : int(DEFECT));
     }},
    {"Səbirli Güzgü", "Tit-for-Two-Tats", "Yalnız sən iki dəfə ardıcıl xəyanət etsən, xəyanətlə cavab verir.",
     [](const History&, const History& t) {
         size_t n = t.size();
         return (n >= 2 && t[n - 1] == DEFECT && t[n - 2] == DEFECT) ? int(DEFECT) : int(COOP);
     }},
};
constexpr int STRATEGY_COUNT = int(sizeof(STRATEGIES) / sizeof(STRATEGIES[0]));
constexpr int OPPONENTS = 4;
const cv::Scalar OPP_COLORS[OPPONENTS] = {{200, 120, 80}, {90, 160, 220}, {170, 100, 190}, {100, 190, 150}};

class DilemmaGame : public Game {
public:
    const char* id() const override { return "dilemma"; }
    std::string title() const override { return "Məhbus Dilemması"; }
    std::string hint() const override {
        return "Hər raundda əməkdaşlıq və ya xəyanət seç. Rəqiblərin gizli strategiyasını tap.";
    }
    cv::Scalar accent() const override { return {80, 200, 250}; }
    int category() const override { return 1; }

    void drawIcon(cv::Mat& img, cv::Point c, int r) const override {
        // 2x2 xal cədvəli
        const int h = r * 8 / 10;
        const cv::Scalar cells[4] = {MOVE_COLOR[COOP], {60, 60, 60}, {60, 60, 60}, MOVE_COLOR[DEFECT]};
        for (int i = 0; i < 4; ++i) {
            cv::Rect q(c.x - h + (i % 2) * h, c.y - h + (i / 2) * h, h, h);
            cv::rectangle(img, q, cells[i], -1);
            cv::rectangle(img, q, ui::col::WHITE, std::max(1, r / 20));
        }
        ui::textMid(img, "3:3", {c.x - h / 2, c.y - h / 2}, std::max(8, r * 3 / 10), ui::col::WHITE, true, false);
        ui::textMid(img, "1:1", {c.x + h / 2, c.y + h / 2}, std::max(8, r * 3 / 10), ui::col::WHITE, true, false);
    }

    void reset(cv::Size s) override {
        W_ = s.width;
        H_ = s.height;
        sc_ = H_ / 720.f;
        score_ = 0;
        results_.clear();
        // Təsadüfi 4 fərqli strategiya
        std::vector<int> all(STRATEGY_COUNT);
        for (int i = 0; i < STRATEGY_COUNT; ++i) all[i] = i;
        std::shuffle(all.begin(), all.end(), rng());
        order_.assign(all.begin(), all.begin() + OPPONENTS);
        opp_ = 0;
        // Düymələr rəqib panelinin (yuxarıda) və xal cədvəlinin (aşağıda) arasında, çiyin hündürlüyündə
        btn_[COOP].rect = cv::Rect(int(0.10f * W_), int(0.41f * H_), int(0.25f * W_), int(0.25f * H_));
        btn_[DEFECT].rect = cv::Rect(int(0.65f * W_), int(0.41f * H_), int(0.25f * W_), int(0.25f * H_));
        fx_.clear();
        fx_.setScale(sc_);
        startOpponent();
    }

    void onKey(int k) override {
        if (k == '1' || k == '2') pendingKey_ = k - '1';
    }

    void update(float dt, const Input& in) override {
        fx_.update(dt);
        phaseT_ += dt;
        switch (phase_) {
            case Phase::CHOOSE: {
                int choice = -1;
                for (int i = 0; i < 2; ++i)
                    if (btn_[i].update(in, dt, 1.0f, false) && choice < 0) choice = i;
                if (pendingKey_ >= 0) choice = pendingKey_;
                pendingKey_ = -1;
                if (choice >= 0) play(choice);
                break;
            }
            case Phase::REVEAL:
                pendingKey_ = -1;
                if (phaseT_ > 2.0f) {
                    if (round_ >= rounds_) {
                        results_.push_back({order_[opp_], oppMe_, oppAi_});
                        go(Phase::OPP_END);
                    } else {
                        go(Phase::CHOOSE);
                    }
                }
                break;
            case Phase::OPP_END:
                if (phaseT_ > OPP_END_TIME || (pendingKey_ >= 0 && phaseT_ > 0.5f)) {
                    pendingKey_ = -1;
                    if (++opp_ >= OPPONENTS)
                        go(Phase::DONE);
                    else
                        startOpponent();
                }
                break;
            case Phase::DONE: break;
        }
    }

    void draw(cv::Mat& img, const Input&) override {
        const float s = sc_;
        drawOpponentPanel(img);
        drawMatrix(img);

        if (phase_ == Phase::CHOOSE) {
            ui::button(img, btn_[COOP], MOVE_NAME[COOP], MOVE_COLOR[COOP], int(28 * s), "əlini burada saxla · 1");
            ui::button(img, btn_[DEFECT], MOVE_NAME[DEFECT], MOVE_COLOR[DEFECT], int(28 * s), "əlini burada saxla · 2");
        } else if (phase_ == Phase::REVEAL) {
            const int y = int(0.42f * H_);
            const int me = mine_.back(), ai = ai_.back();
            ui::textMid(img, "SƏN", {int(0.23f * W_), y - int(40 * s)}, int(22 * s), ui::col::GREY);
            ui::textMid(img, MOVE_NAME[me], {int(0.23f * W_), y}, int(36 * s), MOVE_COLOR[me]);
            ui::textMid(img, "RƏQİB", {int(0.77f * W_), y - int(40 * s)}, int(22 * s), ui::col::GREY);
            ui::textMid(img, MOVE_NAME[ai], {int(0.77f * W_), y}, int(36 * s), MOVE_COLOR[ai]);
            ui::textMid(img, cv::format("+%d : +%d", PAYOFF[me][ai], PAYOFF[ai][me]), {W_ / 2, y + int(70 * s)},
                        int(44 * s), ui::col::WHITE);
        } else if (phase_ == Phase::OPP_END) {
            drawOpponentReveal(img);
        }
        fx_.draw(img);

        ui::hud(img, {{"XAL: " + std::to_string(score_), ui::col::WHITE},
                      {cv::format("RƏQİB: %d/%d", std::min(opp_ + 1, OPPONENTS), OPPONENTS), accent()},
                      {"RAUND: " + std::to_string(std::max(1, round_ + (phase_ == Phase::CHOOSE ? 1 : 0))),
                       ui::col::GREEN}});
    }

    bool finished() const override { return phase_ == Phase::DONE; }
    int score() const override { return score_; }

    std::string resultNote() const override {
        std::string s = "Rəqiblər (sən : o): ";
        for (size_t i = 0; i < results_.size(); ++i) {
            const auto& r = results_[i];
            s += cv::format("%s %d:%d%s", STRATEGIES[r.strat].name, r.me, r.them, i + 1 < results_.size() ? ", " : ". ");
        }
        return s + "Dərs: xəyanət bir dəfə qazandırır, təkrarlanan oyunda isə əməkdaşlıq və ədalətli "
                   "qisas (Güzgü) daha sərfəlidir.";
    }

private:
    enum class Phase { CHOOSE, REVEAL, OPP_END, DONE };
    static constexpr float OPP_END_TIME = 7.f;

    struct Result {
        int strat, me, them;
    };

    void go(Phase p) {
        phase_ = p;
        phaseT_ = 0;
        for (auto& b : btn_) b.progress = 0;
    }

    void startOpponent() {
        mine_.clear();
        ai_.clear();
        rounds_ = rndi(4, 7);  // oyunçuya göstərilmir
        round_ = 0;
        oppMe_ = oppAi_ = 0;
        go(Phase::CHOOSE);
    }

    void play(int me) {
        const Strategy& st = STRATEGIES[order_[opp_]];
        int ai = st.decide(ai_, mine_);  // rəqib sənin bu raunddakı seçimini görmür
        mine_.push_back(me);
        ai_.push_back(ai);
        int gain = PAYOFF[me][ai], aiGain = PAYOFF[ai][me];
        score_ += gain;
        oppMe_ += gain;
        oppAi_ += aiGain;
        ++round_;
        const cv::Point2f mid(W_ * 0.5f, H_ * 0.42f);
        fx_.burst(mid, MOVE_COLOR[me], 10);
        fx_.burst(mid, MOVE_COLOR[ai], 10);
        go(Phase::REVEAL);
    }

    void drawOpponentPanel(cv::Mat& img) const {
        const float s = sc_;
        cv::Rect op(int(0.31f * W_), ui::hudHeight(img) + int(12 * s), int(0.38f * W_), int(0.27f * H_));
        ui::panel(img, op, ui::col::PANEL, 0.8, int(16 * s));
        ui::roundRect(img, op, int(16 * s), accent(), std::max(2, int(2 * s)));
        // Avatar
        const cv::Scalar oc = OPP_COLORS[std::min(opp_, OPPONENTS - 1)];
        cv::Point av(op.x + int(52 * s), op.y + int(52 * s));
        const int ar = int(34 * s);
        cv::circle(img, av, ar, oc, -1, cv::LINE_AA);
        for (int e : {-1, 1}) {
            cv::circle(img, av + cv::Point(e * ar / 3, -ar / 6), ar / 5, ui::col::WHITE, -1, cv::LINE_AA);
            cv::circle(img, av + cv::Point(e * ar / 3, -ar / 6), ar / 10, {30, 30, 30}, -1, cv::LINE_AA);
        }
        cv::ellipse(img, av + cv::Point(0, ar / 3), {ar / 3, ar / 6}, 0, 0, 180, {30, 30, 30},
                    std::max(1, int(2 * s)), cv::LINE_AA);

        const bool revealed = phase_ == Phase::OPP_END || phase_ == Phase::DONE;
        const Strategy& st = STRATEGIES[order_[std::min(opp_, OPPONENTS - 1)]];
        std::string name = cv::format("Rəqib %d", std::min(opp_ + 1, OPPONENTS));
        if (revealed) name += std::string(": ") + st.name;
        ui::text(img, name, {op.x + int(100 * s), op.y + int(42 * s)}, int(24 * s), ui::col::WHITE);
        ui::text(img, revealed ? st.en : "Strategiyası gizlidir", {op.x + int(100 * s), op.y + int(70 * s)},
                 int(16 * s), ui::col::GREY, ui::LEFT, false, false);

        // Tarixçə: hər raund bir nöqtə (yaşıl = əməkdaşlıq, qırmızı = xəyanət)
        const History* rows[2] = {&mine_, &ai_};
        const char* labels[2] = {"Sən", "Rəqib"};
        for (int r = 0; r < 2; ++r) {
            int y = op.y + int((112 + 32 * r) * s);
            ui::text(img, labels[r], {op.x + int(20 * s), y + int(6 * s)}, int(18 * s), ui::col::GREY, ui::LEFT, false,
                     false);
            for (size_t k = 0; k < rows[r]->size(); ++k) {
                cv::Point c(op.x + int((100 + 28 * k) * s), y);
                cv::circle(img, c, int(10 * s), MOVE_COLOR[(*rows[r])[k]], -1, cv::LINE_AA);
            }
        }
        ui::textMid(img, cv::format("Bu rəqiblə: sən %d : %d rəqib", oppMe_, oppAi_),
                    {op.x + op.width / 2, op.y + op.height - int(16 * s)}, int(18 * s), ui::col::WHITE, false);
    }

    void drawMatrix(cv::Mat& img) const {
        const float s = sc_;
        cv::Rect m(int(0.30f * W_), int(0.68f * H_), int(0.40f * W_), int(0.26f * H_));
        ui::panel(img, m, ui::col::PANEL, 0.75, int(14 * s));
        ui::textMid(img, "Xal cədvəli (sən : rəqib)", {m.x + m.width / 2, m.y + int(20 * s)}, int(16 * s),
                    ui::col::GREY, false);
        const int labelW = int(m.width * 0.34f), colW = (m.width - labelW) / 2, rowH = int(m.height * 0.24f);
        const int top = m.y + int(36 * s);
        const char* colNames[2] = {"Rəqib əməkdaşlıq", "Rəqib xəyanət"};
        const char* rowNames[2] = {"Sən əməkdaşlıq", "Sən xəyanət"};
        for (int c = 0; c < 2; ++c)
            ui::textMid(img, colNames[c], {m.x + labelW + colW * c + colW / 2, top + rowH / 2}, int(15 * s),
                        MOVE_COLOR[c], true, false);
        const bool showLast = !mine_.empty() && phase_ != Phase::OPP_END;
        for (int r = 0; r < 2; ++r) {
            int y = top + rowH * (r + 1);
            ui::textMid(img, rowNames[r], {m.x + labelW / 2, y + rowH / 2}, int(15 * s), MOVE_COLOR[r], true, false);
            for (int c = 0; c < 2; ++c) {
                cv::Rect cell(m.x + labelW + colW * c + int(4 * s), y + int(3 * s), colW - int(8 * s),
                              rowH - int(6 * s));
                bool hit = showLast && mine_.back() == r && ai_.back() == c;
                ui::panel(img, cell, hit ? accent() : cv::Scalar(70, 60, 55), hit ? 0.7 : 0.6, int(8 * s));
                ui::textMid(img, cv::format("%d : %d", PAYOFF[r][c], PAYOFF[c][r]),
                            {cell.x + cell.width / 2, cell.y + cell.height / 2}, int(20 * s), ui::col::WHITE);
            }
        }
    }

    void drawOpponentReveal(cv::Mat& img) const {
        const float s = sc_;
        const Result& r = results_.back();
        const Strategy& st = STRATEGIES[r.strat];
        cv::Rect box(int(0.16f * W_), int(0.30f * H_), int(0.68f * W_), int(0.36f * H_));
        ui::panel(img, box, ui::col::PANEL, 0.92, int(18 * s));
        ui::roundRect(img, box, int(18 * s), accent(), std::max(2, int(3 * s)));
        const int cx = box.x + box.width / 2;
        ui::textMid(img, cv::format("Rəqib %d strategiyası:", opp_ + 1), {cx, box.y + int(30 * s)}, int(20 * s),
                    ui::col::GREY, false);
        ui::textMid(img, std::string(st.name) + " (" + st.en + ")", {cx, box.y + int(70 * s)}, int(34 * s), accent());
        int y = box.y + int(112 * s);
        for (const auto& l : ui::wrap(st.desc, int(20 * s), box.width - int(60 * s))) {
            ui::textMid(img, l, {cx, y}, int(20 * s), ui::col::WHITE, false);
            y += int(28 * s);
        }
        ui::textMid(img, cv::format("Nəticə: sən %d : %d rəqib", r.me, r.them), {cx, y + int(14 * s)}, int(26 * s),
                    r.me >= r.them ? ui::col::GREEN : ui::col::RED);
        // Avtomatik keçid zolağı
        float k = clampf(phaseT_ / OPP_END_TIME, 0.f, 1.f);
        cv::Rect bar(box.x + int(30 * s), box.y + box.height - int(20 * s), box.width - int(60 * s), int(6 * s));
        cv::rectangle(img, bar, {80, 80, 80}, -1);
        cv::rectangle(img, cv::Rect(bar.x, bar.y, int(bar.width * k), bar.height), accent(), -1);
    }

    int W_ = 1280, H_ = 720;
    float sc_ = 1;
    int score_ = 0;
    std::vector<int> order_;
    int opp_ = 0, rounds_ = 5, round_ = 0, oppMe_ = 0, oppAi_ = 0;
    History mine_, ai_;
    std::vector<Result> results_;
    Phase phase_ = Phase::CHOOSE;
    float phaseT_ = 0;
    int pendingKey_ = -1;
    ui::HoverButton btn_[2];
    ui::Effects fx_;
};

}  // namespace

std::unique_ptr<Game> makeDilemmaGame() { return std::make_unique<DilemmaGame>(); }

}  // namespace ra
