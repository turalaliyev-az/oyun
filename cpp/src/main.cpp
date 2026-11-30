// Reflex Arena (C++): kamera + bədən izləmə ilə oynanan mini oyunlar toplusu.
//
// İdarəetmə:
//   Menyu   : əlini qaldırıb kartın üzərində saxla, və ya 1-4 düymələri
//   Oyunda  : Esc / M — menyuya qayıt
//   Nəticə  : "Yenidən" / "Menyu" düymələri (əl ilə), R — yenidən, M / Esc — menyu
//   Hər yerdə: F — tam ekran, S — skelet, Q — çıxış
#include "common.hpp"
#include "games/game.hpp"
#include "pose.hpp"
#include "ui.hpp"

#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>

using namespace ra;
namespace fs = std::filesystem;

namespace {

const char* WIN = "Reflex Arena";
const char* MODEL_FILE = "rtmpose-s.onnx";
const cv::Scalar HAND_COLORS[2] = {{255, 190, 0}, {255, 90, 200}};

fs::path exeDir() {
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::current_path() : p.parent_path();
}

std::string findModel(const std::string& arg) {
    std::vector<fs::path> candidates;
    if (!arg.empty()) candidates.emplace_back(arg);
    const fs::path e = exeDir();
    candidates.push_back(e / "models" / MODEL_FILE);
    candidates.push_back(e / ".." / "models" / MODEL_FILE);
#ifdef RA_SOURCE_DIR
    candidates.push_back(fs::path(RA_SOURCE_DIR) / "models" / MODEL_FILE);
#endif
    candidates.push_back(fs::path("models") / MODEL_FILE);
    for (const auto& p : candidates)
        if (fs::exists(p)) return p.string();
    return "";
}

// Hər oyunun ən yaxşı nəticəsi sadə mətn faylında saxlanır: "<id> <xal>"
class Records {
public:
    explicit Records(fs::path file) : file_(std::move(file)) {
        std::ifstream in(file_);
        std::string id;
        int v;
        while (in >> id >> v) data_[id] = v;
    }
    int get(const std::string& id) const {
        auto it = data_.find(id);
        return it == data_.end() ? 0 : it->second;
    }
    bool submit(const std::string& id, int score) {
        if (score <= get(id)) return false;
        data_[id] = score;
        std::ofstream out(file_);
        for (const auto& [k, v] : data_) out << k << ' ' << v << '\n';
        return true;
    }

private:
    fs::path file_;
    std::map<std::string, int> data_;
};

// Əl ilə "basılan" düymə: qaldırılmış əl düymənin üzərində hold saniyə qalmalıdır
struct HoverButton {
    cv::Rect rect;
    float progress = 0;  // 0..1

    bool update(const Input& in, float dt, float hold) {
        bool inside = false;
        for (const auto& h : in.hands)
            if (h.valid && h.up && rect.contains(P(h.pos))) inside = true;
        progress = inside ? progress + dt / hold : std::max(0.f, progress - 2 * dt / hold);
        if (progress >= 1.f) {
            progress = 0;
            return true;
        }
        return false;
    }
};

void buildInput(Input& in, const Pose& pose, float dt, cv::Size screen) {
    in.pose = pose;
    in.screen = screen;
    const bool lsh = pose.ok(L_SHOULDER), rsh = pose.ok(R_SHOULDER);
    in.shoulderWidth = (lsh && rsh) ? dist(pose.kp[L_SHOULDER], pose.kp[R_SHOULDER]) : 0;
    const float sw = in.shoulderWidth > 0 ? in.shoulderWidth : 0.2f * screen.height;
    const float shY = lsh && rsh ? std::min(pose.kp[L_SHOULDER].y, pose.kp[R_SHOULDER].y)
                                 : (lsh ? pose.kp[L_SHOULDER].y : pose.kp[R_SHOULDER].y);

    const int wr[2] = {L_WRIST, R_WRIST}, el[2] = {L_ELBOW, R_ELBOW};
    for (int i = 0; i < 2; ++i) {
        Hand& h = in.hands[i];
        h.prevValid = h.valid;
        h.prev = h.pos;
        h.valid = pose.ok(wr[i]);
        if (!h.valid) {
            h.trail.clear();
            h.vel = {0, 0};
            h.speed = 0;
            h.up = false;
            continue;
        }
        // Ovucun mərkəzi biləkdən bir az irəlidədir (dirsək→bilək istiqamətində)
        cv::Point2f p = pose.kp[wr[i]];
        if (pose.ok(el[i])) p += (p - pose.kp[el[i]]) * 0.22f;
        h.pos = p;
        // Bir kadrda çox böyük sıçrayış = izləmə xətası; onu sürətli hərəkət saymırıq
        if (h.prevValid && dist(h.pos, h.prev) > 0.3f * screen.height) {
            h.prevValid = false;
            h.trail.clear();
        }
        if (h.prevValid && dt > 0) {
            cv::Point2f v = (h.pos - h.prev) * (1.f / dt);
            h.vel = h.vel * 0.3f + v * 0.7f;
        } else {
            h.vel = {0, 0};
        }
        h.speed = len(h.vel);
        h.up = !(lsh || rsh) || h.pos.y < shY + 0.8f * sw;
        h.trail.push_back(h.pos);
        if (h.trail.size() > 8) h.trail.erase(h.trail.begin());
    }

    in.handsRaised = false;
    if (lsh && rsh && pose.ok(L_WRIST) && pose.ok(R_WRIST)) {
        in.handsRaised = pose.kp[L_WRIST].y < shY - 0.35f * sw && pose.kp[R_WRIST].y < shY - 0.35f * sw;
    }
}

void drawSkeleton(cv::Mat& img, const Pose& p, float s) {
    static const int BONES[][2] = {{5, 6},   {5, 7},   {7, 9},   {6, 8},   {8, 10},  {5, 11},
                                   {6, 12},  {11, 12}, {11, 13}, {13, 15}, {12, 14}, {14, 16}};
    if (!p.valid) return;
    const cv::Scalar c(210, 210, 210);
    for (const auto& b : BONES)
        if (p.ok(b[0]) && p.ok(b[1]))
            cv::line(img, P(p.kp[b[0]]), P(p.kp[b[1]]), c, std::max(1, int(3 * s)), cv::LINE_AA);
    for (int j = 0; j < KP_COUNT; ++j)
        if (p.ok(j)) cv::circle(img, P(p.kp[j]), std::max(2, int(4 * s)), c, -1, cv::LINE_AA);
}

void drawHands(cv::Mat& img, const Input& in, float s) {
    for (int i = 0; i < 2; ++i) {
        const Hand& h = in.hands[i];
        if (!h.valid) continue;
        const cv::Scalar& c = HAND_COLORS[i];
        for (size_t k = 1; k < h.trail.size(); ++k)
            cv::line(img, P(h.trail[k - 1]), P(h.trail[k]), c, std::max(1, int((k + 2) * s)), cv::LINE_AA);
        cv::circle(img, P(h.pos), int(24 * s), c, std::max(2, int((h.up ? 4 : 2) * s)), cv::LINE_AA);
        cv::circle(img, P(h.pos), int(8 * s), ui::col::WHITE, -1, cv::LINE_AA);
    }
}

// Pəncərə X düyməsi ilə bağlanıbmı? Qt/Win32 WND_PROP_VISIBLE-i 0 qaytarır. GTK bu xassəni
// dəstəkləmir (-1), amma bağlanmış pəncərənin en/hündürlük nisbəti NaN olur. Başlanğıcda pəncərə
// hələ ölçülənməmiş ola bilər, ona görə yalnız bir dəfə açıq görünəndən sonra yoxlayırıq.
bool windowClosed() {
    static bool seenOpen = false;
    double vis = cv::getWindowProperty(WIN, cv::WND_PROP_VISIBLE);
    if (vis >= 0) {
        if (vis > 0) seenOpen = true;
        return seenOpen && vis == 0;
    }
    double ar = cv::getWindowProperty(WIN, cv::WND_PROP_ASPECT_RATIO);
    if (ar > 0) {
        seenOpen = true;
        return false;
    }
    return seenOpen;  // NaN / mənfi: pəncərə yoxdur
}

void drawButton(cv::Mat& img, const HoverButton& b, const std::string& label, const cv::Scalar& accent, float s) {
    const int rad = int(14 * s);
    ui::panel(img, b.rect, ui::col::PANEL, 0.85, rad);
    if (b.progress > 0) {
        cv::Rect fill(b.rect.x, b.rect.y, int(b.rect.width * b.progress), b.rect.height);
        ui::panel(img, fill, accent, 0.55, rad);
    }
    ui::roundRect(img, b.rect, rad, accent, std::max(2, int((b.progress > 0 ? 5 : 3) * s)));
    ui::textMid(img, label, {b.rect.x + b.rect.width / 2, b.rect.y + b.rect.height / 2}, int(30 * s),
                ui::col::WHITE);
}

}  // namespace

class App {
public:
    int run(int argc, char** argv);

private:
    enum class State { MENU, COUNTDOWN, PLAYING, RESULT };

    void enter(State st);
    void startGame(int idx);
    bool handleKey(int key);
    void menu(cv::Mat& f, float dt);
    void countdown(cv::Mat& f);
    void playing(cv::Mat& f, float dt);
    void result(cv::Mat& f, float dt);

    std::vector<std::unique_ptr<Game>> games_;
    std::vector<HoverButton> cards_;
    HoverButton btnAgain_, btnMenu_;
    std::unique_ptr<Records> rec_;
    Game* cur_ = nullptr;
    int curIdx_ = 0;
    State state_ = State::MENU;
    float stateTime_ = 0;
    int lastScore_ = 0, prevRecord_ = 0;
    bool newRecord_ = false;
    bool showSkeleton_ = false;
    bool fullscreen_ = false;
    Input in_;
    cv::Size screen_{1280, 720};
    float s_ = 1;  // ölçü əmsalı: kadr hündürlüyü / 720
};

void App::enter(State st) {
    state_ = st;
    stateTime_ = 0;
    for (auto& c : cards_) c.progress = 0;
    btnAgain_.progress = btnMenu_.progress = 0;
}

void App::startGame(int idx) {
    curIdx_ = idx;
    cur_ = games_[idx].get();
    cur_->reset(screen_);
    enter(State::COUNTDOWN);
}

bool App::handleKey(int k) {
    if (k == 'q' || k == 'Q') return false;
    if (k == 27) {  // Esc
        if (state_ == State::MENU) return false;
        enter(State::MENU);
        return true;
    }
    if (k == 'f' || k == 'F') {
        fullscreen_ = !fullscreen_;
        cv::setWindowProperty(WIN, cv::WND_PROP_FULLSCREEN, fullscreen_ ? cv::WINDOW_FULLSCREEN : cv::WINDOW_NORMAL);
    } else if (k == 's' || k == 'S') {
        showSkeleton_ = !showSkeleton_;
    } else if (state_ == State::MENU && k >= '1' && k < '1' + int(games_.size())) {
        startGame(k - '1');
    } else if (state_ == State::RESULT && (k == 'r' || k == 'R' || k == 13 || k == 10 || k == ' ')) {
        startGame(curIdx_);
    } else if (state_ != State::MENU && (k == 'm' || k == 'M')) {
        enter(State::MENU);
    }
    return true;
}

void App::menu(cv::Mat& f, float dt) {
    using namespace ui;
    const int W = f.cols, H = f.rows;
    const float s = s_;
    panel(f, {0, 0, W, H}, col::PANEL, 0.35);
    textMid(f, "REFLEX ARENA", {W / 2, int(0.09f * H)}, int(56 * s), col::WHITE);
    textMid(f, "Oyun seç: əlini qaldırıb kartın üzərində saxla və ya 1–" + std::to_string(games_.size()) +
                   " düyməsini bas",
            {W / 2, int(0.165f * H)}, int(22 * s), col::YELLOW, false);

    const int n = int(games_.size());
    const float gap = 0.022f * W;
    const int cw = int((W - gap * (n + 1)) / n), ch = int(0.46f * H), y0 = int(0.21f * H);
    const int rad = int(18 * s);
    int chosen = -1;
    for (int i = 0; i < n; ++i) {
        Game& g = *games_[i];
        HoverButton& card = cards_[i];
        card.rect = cv::Rect(int(gap + i * (cw + gap)), y0, cw, ch);
        if (stateTime_ > 0.8f && card.update(in_, dt, 1.2f)) chosen = i;

        const cv::Rect& r = card.rect;
        const cv::Scalar ac = g.accent();
        const int cx = r.x + r.width / 2;
        panel(f, r, col::PANEL, 0.8, rad);
        if (card.progress > 0) {
            int fh = int(r.height * card.progress);
            panel(f, {r.x, r.y + r.height - fh, r.width, fh}, ac, 0.3, rad);
        }
        roundRect(f, r, rad, ac, std::max(2, int((card.progress > 0 ? 5 : 2) * s)));

        cv::Point ic(cx, r.y + int(0.12f * H));
        g.drawIcon(f, ic, int(0.055f * H));
        if (card.progress > 0) ring(f, ic, int(0.055f * H + 12 * s), card.progress, col::WHITE, std::max(2, int(5 * s)));

        cv::Point badge(r.x + int(24 * s), r.y + int(24 * s));
        cv::circle(f, badge, int(15 * s), ac, -1, cv::LINE_AA);
        textMid(f, std::to_string(i + 1), badge, int(20 * s), col::BLACK, true, false);

        int ty = r.y + int(0.235f * H);
        for (const auto& l : wrap(g.title(), int(26 * s), r.width - int(20 * s), true)) {
            text(f, l, {cx, ty}, int(26 * s), col::WHITE, CENTER);
            ty += int(30 * s);
        }
        ty += int(4 * s);
        for (const auto& l : wrap(g.hint(), int(17 * s), r.width - int(30 * s), false)) {
            text(f, l, {cx, ty}, int(17 * s), col::GREY, CENTER, false, false);
            ty += int(22 * s);
        }
        text(f, "Rekord: " + std::to_string(rec_->get(g.id())), {cx, r.y + r.height - int(16 * s)}, int(21 * s), ac,
             CENTER);
    }
    textMid(f, "F: tam ekran     S: skelet     Q / Esc: çıxış", {W / 2, int(0.965f * H)}, int(18 * s), col::GREY,
            false);
    if (chosen >= 0) startGame(chosen);
}

void App::countdown(cv::Mat& f) {
    using namespace ui;
    const int W = f.cols, H = f.rows;
    cur_->draw(f, in_);
    const float t = stateTime_;
    textMid(f, cur_->title(), {W / 2, int(0.30f * H)}, int(44 * s_), cur_->accent());
    if (t < 3.f) {
        textMid(f, "Hazır ol!", {W / 2, int(0.40f * H)}, int(30 * s_), col::WHITE);
        float frac = t - std::floor(t);
        int size = int((150 + 60 * (1 - frac)) * s_);
        textMid(f, std::to_string(3 - int(t)), {W / 2, int(0.58f * H)}, size, col::WHITE);
    } else {
        textMid(f, "BAŞLA!", {W / 2, int(0.55f * H)}, int(110 * s_), col::GREEN);
    }
    if (t >= 3.5f) enter(State::PLAYING);
}

void App::playing(cv::Mat& f, float dt) {
    cur_->update(dt, in_);
    cur_->draw(f, in_);
    if (cur_->finished()) {
        lastScore_ = cur_->score();
        prevRecord_ = rec_->get(cur_->id());
        newRecord_ = rec_->submit(cur_->id(), lastScore_);
        enter(State::RESULT);
    }
}

void App::result(cv::Mat& f, float dt) {
    using namespace ui;
    const int W = f.cols, H = f.rows;
    const float s = s_;
    cur_->draw(f, in_);
    panel(f, {0, 0, W, H}, col::PANEL, 0.45);
    cv::Rect box(int(0.2f * W), int(0.14f * H), int(0.6f * W), int(0.66f * H));
    panel(f, box, col::PANEL, 0.85, int(24 * s));
    roundRect(f, box, int(24 * s), cur_->accent(), std::max(2, int(3 * s)));

    const int cx = W / 2;
    textMid(f, cur_->title(), {cx, box.y + int(0.07f * H)}, int(30 * s), cur_->accent());
    textMid(f, "Oyun bitdi!", {cx, box.y + int(0.16f * H)}, int(50 * s), col::WHITE);
    textMid(f, "Xal: " + std::to_string(lastScore_), {cx, box.y + int(0.28f * H)}, int(64 * s), col::WHITE);
    if (newRecord_)
        textMid(f, "YENİ REKORD!", {cx, box.y + int(0.37f * H)}, int(34 * s), col::GOLD);
    else
        textMid(f, "Rekord: " + std::to_string(prevRecord_), {cx, box.y + int(0.37f * H)}, int(28 * s), col::GREY);

    const int bw = int(0.2f * W), bh = int(0.11f * H), by = box.y + box.height - bh - int(0.06f * H);
    btnAgain_.rect = cv::Rect(cx - bw - int(16 * s), by, bw, bh);
    btnMenu_.rect = cv::Rect(cx + int(16 * s), by, bw, bh);
    bool again = false, toMenu = false;
    if (stateTime_ > 1.0f) {  // oyunun sonunda qaldırılmış əl dərhal düyməni basmasın
        again = btnAgain_.update(in_, dt, 1.0f);
        toMenu = btnMenu_.update(in_, dt, 1.0f);
    }
    drawButton(f, btnAgain_, "Yenidən", col::GREEN, s);
    drawButton(f, btnMenu_, "Menyu", col::YELLOW, s);
    textMid(f, "R: yenidən     M / Esc: menyu", {cx, box.y + box.height - int(0.025f * H)}, int(17 * s), col::GREY,
            false);
    if (again)
        startGame(curIdx_);
    else if (toMenu)
        enter(State::MENU);
}

int App::run(int argc, char** argv) {
    int camIndex = 0;
    std::string modelArg;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if ((a == "--camera" || a == "-c") && i + 1 < argc) {
            camIndex = std::atoi(argv[++i]);
        } else if (a == "--model" && i + 1 < argc) {
            modelArg = argv[++i];
        } else if (a == "--fullscreen") {
            fullscreen_ = true;
        } else if (a == "--help" || a == "-h") {
            std::cout << "İstifadə: " << argv[0] << " [--camera N] [--model fayl.onnx] [--fullscreen]\n";
            return 0;
        }
    }

    const std::string model = findModel(modelArg);
    if (model.empty()) {
        std::cerr << "Xəta: model faylı (" << MODEL_FILE << ") tapılmadı. --model ilə yolunu göstər.\n";
        return 1;
    }
    PoseTracker tracker;
    if (!tracker.load(model)) return 1;
    std::cout << "Model: " << model << '\n';
    std::cout << (ui::initFonts() ? "Şrift: FreeType (DejaVu Sans)\n" : "Şrift: Hershey (Azərbaycan hərfləri olmadan)\n");

    cv::VideoCapture cap(camIndex, cv::CAP_V4L2);
    if (!cap.isOpened()) cap.open(camIndex, cv::CAP_ANY);
    if (!cap.isOpened()) {
        std::cerr << "Xəta: kamera açılmadı (indeks " << camIndex << ")\n";
        return 1;
    }
    cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
    cap.set(cv::CAP_PROP_FRAME_WIDTH, 1280);
    cap.set(cv::CAP_PROP_FRAME_HEIGHT, 720);
    cap.set(cv::CAP_PROP_FPS, 30);
    cap.set(cv::CAP_PROP_BUFFERSIZE, 1);

    games_.push_back(makeReflexGame());
    games_.push_back(makeMeteorGame());
    games_.push_back(makeSlicerGame());
    games_.push_back(makePoseGame());
    cards_.resize(games_.size());
    rec_ = std::make_unique<Records>(exeDir() / "rekordlar.txt");

    cv::namedWindow(WIN, cv::WINDOW_NORMAL);
    bool firstFrame = true;
    cv::Mat raw, frame;
    auto prev = std::chrono::steady_clock::now();
    float fps = 0;
    int fails = 0;

    while (true) {
        if (!cap.read(raw) || raw.empty()) {
            if (++fails > 60) {
                std::cerr << "Xəta: kameradan kadr oxunmur\n";
                break;
            }
            continue;
        }
        fails = 0;
        cv::flip(raw, frame, 1);  // güzgü effekti
        if (frame.rows < 720) {
            double k = 720.0 / frame.rows;
            cv::resize(frame, frame, cv::Size(), k, k, cv::INTER_LINEAR);
        }
        screen_ = frame.size();
        s_ = frame.rows / 720.f;
        if (firstFrame) {
            std::cout << "Kamera: " << raw.cols << "x" << raw.rows << "  ekran: " << frame.cols << "x" << frame.rows
                      << '\n';
            cv::resizeWindow(WIN, frame.cols, frame.rows);
            if (fullscreen_) cv::setWindowProperty(WIN, cv::WND_PROP_FULLSCREEN, cv::WINDOW_FULLSCREEN);
            firstFrame = false;
        }

        auto now = std::chrono::steady_clock::now();
        float dt = std::min(0.1f, std::chrono::duration<float>(now - prev).count());
        prev = now;
        fps = 0.9f * fps + 0.1f / std::max(dt, 1e-3f);

        Pose pose = tracker.process(frame, std::max(dt, 1e-3f));
        buildInput(in_, pose, dt, frame.size());
        stateTime_ += dt;

        if (showSkeleton_ || state_ != State::PLAYING) drawSkeleton(frame, in_.pose, s_);

        switch (state_) {
            case State::MENU: menu(frame, dt); break;
            case State::COUNTDOWN: countdown(frame); break;
            case State::PLAYING: playing(frame, dt); break;
            case State::RESULT: result(frame, dt); break;
        }

        if (!(state_ == State::PLAYING && cur_ && cur_->drawsOwnCursors())) drawHands(frame, in_, s_);
        if (!in_.pose.valid)
            ui::textMid(frame, "Kameranın qarşısına keç (1.5–2 metr məsafəyə)", {frame.cols / 2, int(0.84f * frame.rows)},
                        int(26 * s_), ui::col::YELLOW);
        ui::text(frame, cv::format("FPS %d  |  AI %.1f ms", int(fps + 0.5f), tracker.lastInferMs()),
                 {frame.cols - int(12 * s_), frame.rows - int(10 * s_)}, int(15 * s_), ui::col::GREY, ui::RIGHT, false);

        cv::imshow(WIN, frame);
        int key = cv::waitKey(1);
        if (key >= 0 && !handleKey(key & 0xFF)) break;
        if (windowClosed()) break;
    }
    cap.release();
    cv::destroyAllWindows();
    return 0;
}

int main(int argc, char** argv) {
    App app;
    return app.run(argc, argv);
}
