// Reflex Arena (C++): kamera + bədən izləmə ilə oynanan mini oyunlar toplusu.
//
// İdarəetmə:
//   Menyu   : əlini qaldırıb kartın üzərində saxla, və ya 1-9 (cari bölmədə); Tab — növbəti bölmə
//   Oyunda  : Esc / M — menyuya qayıt; P — fasilə; nəzəriyyə oyunlarında 1-3 — seçim
//   Nəticə  : "Yenidən" / "Menyu" düymələri (əl ilə), R — yenidən, M / Esc — menyu
//   Hər yerdə: F — tam ekran, S — skelet, Q — çıxış
#include "common.hpp"
#include "games/game.hpp"
#include "input.hpp"
#include "pose.hpp"
#include "avatar.hpp"
#include "ui.hpp"

#include <opencv2/core/ocl.hpp>
#include <opencv2/dnn.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX  // windows.h-ın min/max makroları std::min/std::max-ı sındırır
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

using namespace ra;
namespace fs = std::filesystem;

namespace {

const char* WIN = "Reflex Arena";
const char* MODEL_FILE = "rtmpose-s.onnx";
const cv::Scalar HAND_COLORS[2] = {{255, 190, 0}, {255, 90, 200}};

fs::path exeDir() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH] = {0};
    GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return fs::path(buf).parent_path();
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::vector<char> buf(size + 1, 0);
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return fs::current_path();
    return fs::path(buf.data()).parent_path();
#else
    std::error_code ec;
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::current_path() : p.parent_path();
#endif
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

// Yazıla bilən məlumat qovluğu: exe qovluğu yazıla bilirsə orası (portativ rejim),
// əks halda ~/.reflex_arena (məs. AppImage read-only squashfs içindən işləyəndə).
fs::path dataDir() {
    const fs::path dir = exeDir();
    const fs::path probe = dir / ".ra_write_test";
    std::ofstream t(probe);
    if (t) {
        t.close();
        std::error_code ec;
        fs::remove(probe, ec);
        return dir;
    }
    const char* home = std::getenv("HOME");
    if (home && *home) {
        const fs::path hd = fs::path(home) / ".reflex_arena";
        std::error_code ec;
        fs::create_directories(hd, ec);
        return hd;
    }
    return fs::current_path();
}
fs::path recordsPath() { return dataDir() / "rekordlar.txt"; }
fs::path settingsPath() { return dataDir() / "ayarlar.txt"; }

// Xarakter/görünüş ayarları (ayarlar.txt)
struct Settings {
    int avatar = 0;  // seçilmiş xarakter
    int view = 1;    // 0 kamera, 1 arena, 2 arena+pip
};

Settings loadSettings(const fs::path& f) {
    Settings st;
    std::ifstream in(f);
    std::string line;
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const int v = std::atoi(line.c_str() + eq + 1);
        if (line.compare(0, eq, "avatar") == 0) st.avatar = v;
        else if (line.compare(0, eq, "gorunus") == 0) st.view = v;
    }
    return st;
}

void saveSettings(const fs::path& f, const Settings& st) {
    std::ofstream out(f);
    out << "avatar=" << st.avatar << std::endl;
    out << "gorunus=" << st.view << std::endl;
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

using ui::HoverButton;

constexpr int CATEGORIES = 4;
const char* CATEGORY_NAMES[CATEGORIES] = {"Hərəkət oyunları", "İdman oyunları", "İdmançılar üçün",
                                          "Oyun nəzəriyyəsi"};
const cv::Scalar CATEGORY_COLORS[CATEGORIES] = {{0, 220, 255}, {90, 140, 255}, {120, 230, 120}, {250, 190, 90}};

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

// Dev aləti: nümunə poza ilə arena + xarakter + ikonları PNG-yə yaz (kamera/pəncərə lazım deyil).
int renderTest(const std::string& out) {
    cv::Mat img(720, 1280, CV_8UC3);
    avatar::arena(img, cv::Scalar(90, 140, 255), 1.2f);
    Pose p;
    p.valid = true;
    auto set = [&](int i, float x, float y) {
        p.kp[i] = {x, y};
        p.score[i] = 1.f;
    };
    set(NOSE, 640, 240);
    set(L_EAR, 610, 225);
    set(R_EAR, 670, 225);
    set(L_SHOULDER, 560, 300);
    set(R_SHOULDER, 720, 300);
    set(L_ELBOW, 500, 430);
    set(R_ELBOW, 780, 400);
    set(L_WRIST, 470, 560);
    set(R_WRIST, 800, 520);
    set(L_HIP, 600, 520);
    set(R_HIP, 680, 520);
    set(L_KNEE, 590, 640);
    set(R_KNEE, 690, 640);
    set(L_ANKLE, 585, 720);
    set(R_ANKLE, 695, 720);
    avatar::draw(img, p, 2, 1.f);
    const int n = avatar::STYLE_COUNT;
    const int cw = img.cols / n;
    for (int i = 0; i < n; ++i) {
        avatar::icon(img, {cw * i + cw / 2, 600}, 95, i);
        ui::textMid(img, avatar::styleName(i), {cw * i + cw / 2, 700}, 22, ui::col::WHITE);
    }
    return cv::imwrite(out, img) ? 0 : 1;
}


bool openCamera(cv::VideoCapture& cap, int index, int w, int h) {
    cap.release();
#ifdef _WIN32
    if (!cap.open(index, cv::CAP_DSHOW) && !cap.open(index, cv::CAP_ANY)) return false;
#elif defined(__APPLE__)
    if (!cap.open(index, cv::CAP_AVFOUNDATION) && !cap.open(index, cv::CAP_ANY)) return false;
#else
    if (!cap.open(index, cv::CAP_V4L2) && !cap.open(index, cv::CAP_ANY)) return false;
#endif
    cap.set(cv::CAP_PROP_FOURCC, cv::VideoWriter::fourcc('M', 'J', 'P', 'G'));
    cap.set(cv::CAP_PROP_FRAME_WIDTH, w);
    cap.set(cv::CAP_PROP_FRAME_HEIGHT, h);
    cap.set(cv::CAP_PROP_FPS, 60);
    cap.set(cv::CAP_PROP_BUFFERSIZE, 1);
    return true;
}

// Linux-da kameranın adı (/sys/class/video4linux/videoN/name), məs. "Integrated Camera: Integrated C"
std::string cameraName(int idx) {
#ifdef __linux__
    std::ifstream f("/sys/class/video4linux/video" + std::to_string(idx) + "/name");
    std::string s;
    std::getline(f, s);
    return s;
#else
    (void)idx;
    return "";
#endif
}

std::vector<int> cameraIndices() {
    std::vector<int> v;
#ifdef __linux__
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/sys/class/video4linux", ec)) {
        const std::string n = e.path().filename().string();
        if (n.rfind("video", 0) == 0) v.push_back(std::atoi(n.c_str() + 5));
    }
#else
    for (int i = 0; i < 4; ++i) v.push_back(i);  // Windows/macOS: ilk indeksləri sına
#endif
    std::sort(v.begin(), v.end());
    return v;
}

// Kameranı aç və həqiqətən kadr verdiyini yoxla (metadata qovşaqları kadr vermir)
bool tryCamera(cv::VideoCapture& cap, int idx, int w, int h) {
    cv::Mat probe;
    if (openCamera(cap, idx, w, h) && cap.read(probe) && !probe.empty()) return true;
    cap.release();
    return false;
}

// Əvvəlcə üstünlük verilən nömrəni, sonra eyni adlı (name boşdursa istənilən) kameraları yoxla.
// USB kamera qopub qayıdanda başqa nömrə ala bilər (/dev/video0 → /dev/video1).
int findCamera(cv::VideoCapture& cap, int preferred, const std::string& name, int w, int h) {
    if (preferred >= 0 && (name.empty() || cameraName(preferred) == name) && tryCamera(cap, preferred, w, h))
        return preferred;
    for (int i : cameraIndices()) {
        if (i == preferred || (!name.empty() && cameraName(i) != name)) continue;
        if (tryCamera(cap, i, w, h)) return i;
    }
    return -1;
}

bool windowClosed();

// Kamera itəndə: son kadrın üstündə mesaj göstər və 20 saniyə ərzində eyni kameranı yenidən tapmağa çalış.
// Q / Esc və ya pəncərəni bağlamaq gözləməni dayandırır.
bool reconnectCamera(cv::VideoCapture& cap, int& index, const std::string& name, const cv::Mat& lastFrame, int w,
                     int h) {
    cap.release();  // köhnə qovşağı dərhal burax ki, qayıdan kamera onu yenidən ala bilsin
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count() < 20.f) {
        cv::Mat view = lastFrame.empty() ? cv::Mat(720, 1280, CV_8UC3, cv::Scalar::all(0)) : lastFrame.clone();
        const float s = view.rows / 720.f;
        ui::panel(view, {0, 0, view.cols, view.rows}, ui::col::PANEL, 0.7);
        ui::textMid(view, "Kamera bağlantısı itdi", {view.cols / 2, int(0.42f * view.rows)}, int(40 * s),
                    ui::col::YELLOW);
        ui::textMid(view, "Yenidən qoşulur...", {view.cols / 2, int(0.52f * view.rows)}, int(26 * s), ui::col::WHITE);
        cv::imshow(WIN, view);
        int k = cv::waitKey(500);
        if (k == 'q' || k == 'Q' || k == 27 || windowClosed()) return false;
        int found = findCamera(cap, index, name, w, h);
        if (found >= 0) {
            index = found;
            return true;
        }
    }
    return false;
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
    void avatarPicker(cv::Mat& f, float dt);
    void countdown(cv::Mat& f);
    void playing(cv::Mat& f, float dt);
    void result(cv::Mat& f, float dt);
    std::vector<int> gamesInCategory(int c) const;

    std::vector<std::unique_ptr<Game>> games_;
    std::vector<HoverButton> cards_;  // games_ ilə eyni indekslər
    std::vector<HoverButton> avatarCards_;  // xarakter seçim kartları
    bool avatarPicker_ = false;
    int avatar_ = 0;   // seçilmiş xarakter
    int view_ = 1;     // 0 kamera, 1 arena, 2 arena+pip
    fs::path settingsFile_;
    HoverButton btnAgain_, btnMenu_, tabs_[CATEGORIES];
    int category_ = 0;  // menyu sırası: 0 = hərəkət, 1 = idman oyunları, 2 = idmançılar üçün, 3 = oyun nəzəriyyəsi
    std::unique_ptr<Records> rec_;
    Game* cur_ = nullptr;
    int curIdx_ = 0;
    State state_ = State::MENU;
    float stateTime_ = 0;
    int lastScore_ = 0, prevRecord_ = 0;
    bool newRecord_ = false;
    bool showSkeleton_ = false;
    bool fullscreen_ = false;
    bool manualPause_ = false;  // P düyməsi
    float hiddenT_ = 0;         // oyunçu nə qədər vaxtdır görünmür
    Input in_;
    cv::Size screen_{1280, 720};
    float s_ = 1;  // ölçü əmsalı: kadr hündürlüyü / 720
};

// Menyu bölməsi c-dəki oyunların games_ indeksləri
std::vector<int> App::gamesInCategory(int c) const {
    static const int ORDER[CATEGORIES] = {0, 3, 1, 2};  // Game::category() → menyu sırası
    std::vector<int> v;
    for (int i = 0; i < int(games_.size()); ++i)
        if (ORDER[games_[i]->category()] == c) v.push_back(i);
    return v;
}

void App::enter(State st) {
    state_ = st;
    stateTime_ = 0;
    manualPause_ = false;
    hiddenT_ = 0;
    for (auto& c : cards_) c.progress = 0;
    btnAgain_.progress = btnMenu_.progress = 0;
    for (auto& t : tabs_) t.progress = 0;
}

void App::startGame(int idx) {
    curIdx_ = idx;
    cur_ = games_[idx].get();
    cur_->reset(screen_);
    enter(State::COUNTDOWN);
}

bool App::handleKey(int k) {
    if (avatarPicker_) {
        if (k == 27 || k == 'c' || k == 'C') {
            avatarPicker_ = false;
            return true;
        }
        if (k >= '1' && k <= '6') {
            avatar_ = k - '1';
            saveSettings(settingsFile_, Settings{avatar_, view_});
            avatarPicker_ = false;
            return true;
        }
        return true;  // seçim ekranında başqa düymələr yeyilir
    }
    if (k == 'c' || k == 'C') {
        if (state_ == State::MENU) {
            avatarPicker_ = !avatarPicker_;
            for (auto& b : avatarCards_) b.progress = 0;
        }
        return true;
    }
    if (k == 'v' || k == 'V') {
        view_ = (view_ + 1) % 3;
        saveSettings(settingsFile_, Settings{avatar_, view_});
        return true;
    }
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
    } else if (state_ == State::MENU && k >= '1' && k <= '9') {  // cari bölmədəki N-ci oyun
        auto idx = gamesInCategory(category_);
        if (k - '1' < int(idx.size())) startGame(idx[k - '1']);
    } else if (state_ == State::MENU && k == 9) {  // Tab: növbəti bölmə
        category_ = (category_ + 1) % CATEGORIES;
        enter(State::MENU);
    } else if (state_ == State::RESULT && (k == 'r' || k == 'R' || k == 13 || k == 10 || k == ' ')) {
        startGame(curIdx_);
    } else if (state_ != State::MENU && (k == 'm' || k == 'M')) {
        enter(State::MENU);
    } else if (state_ == State::PLAYING && (k == 'p' || k == 'P')) {
        manualPause_ = !manualPause_;
    } else if (state_ == State::PLAYING && cur_) {
        cur_->onKey(k);
    }
    return true;
}

void App::menu(cv::Mat& f, float dt) {
    using namespace ui;
    const int W = f.cols, H = f.rows;
    const float s = s_;
    if (avatarPicker_) {
        avatarPicker(f, dt);
        return;
    }
    panel(f, {0, 0, W, H}, col::PANEL, 0.35);
    textMid(f, "REFLEX ARENA", {W / 2, int(0.075f * H)}, int(50 * s), col::WHITE);

    // Bölmə sekmələri: o birinin üzərində əli saxlayanda bölmə dəyişir
    const int tw = int(0.215f * W), th = int(0.07f * H), ty = int(0.13f * H), tg = int(0.012f * W);
    const int tx0 = (W - CATEGORIES * tw - (CATEGORIES - 1) * tg) / 2;
    for (int c = 0; c < CATEGORIES; ++c) {
        HoverButton& t = tabs_[c];
        t.rect = cv::Rect(tx0 + c * (tw + tg), ty, tw, th);
        const bool act = c == category_;
        if (!act && stateTime_ > 0.8f && t.update(in_, dt, 0.8f)) {
            category_ = c;
            enter(State::MENU);
            stateTime_ = 0.5f;  // yeni bölmənin kartları dərhal seçilməsin
        }
        const cv::Scalar& cc = CATEGORY_COLORS[c];
        const int tr = int(12 * s);
        panel(f, t.rect, act ? cc : col::PANEL, act ? 0.5 : 0.8, tr);
        if (!act && t.progress > 0)
            panel(f, {t.rect.x, t.rect.y, std::max(1, int(t.rect.width * t.progress)), t.rect.height}, cc, 0.35, tr);
        roundRect(f, t.rect, tr, cc, std::max(2, int((act || t.hovered ? 3 : 2) * s)));
        textMid(f, CATEGORY_NAMES[c], {t.rect.x + tw / 2, t.rect.y + th / 2}, int(21 * s),
                act ? col::WHITE : col::GREY);
    }
    textMid(f, "Əlini qaldırıb kartın üzərində saxla  ·  1–" + std::to_string(gamesInCategory(category_).size()) +
                   ": oyun  ·  Tab: bölmə",
            {W / 2, int(0.245f * H)}, int(19 * s), col::YELLOW, false);

    const std::vector<int> idx = gamesInCategory(category_);
    const int n = int(idx.size());
    // Çox oyunlu bölmələrdə kartlar iki sətirdə düzülür (7-9 oyun bir sətirə sığmır)
    const bool twoRows = n > 6;
    const int cols = twoRows ? (n + 1) / 2 : std::max(4, n);
    const float gap = 0.022f * W;
    const int cw = int((W - gap * (cols + 1)) / cols);
    const int ch = twoRows ? int(0.30f * H) : int(0.44f * H);
    const int y0 = int((twoRows ? 0.26f : 0.28f) * H);
    const int rowStep = ch + int(0.03f * H);
    const int rad = int(18 * s);
    const float fs = clampf(cw / (0.22f * W), 0.72f, 1.f);  // dar kartlarda şriftlər kiçilir
    int chosen = -1;
    for (int k = 0; k < n; ++k) {
        const int i = idx[k];
        Game& g = *games_[i];
        HoverButton& card = cards_[i];
        const int row = twoRows ? k / cols : 0;
        const int col = twoRows ? k % cols : k;
        const int rowCount = twoRows ? std::min(cols, n - row * cols) : n;
        const int x0r = (W - (rowCount * cw + (rowCount - 1) * int(gap))) / 2;  // sətri ortala
        card.rect = cv::Rect(x0r + col * (cw + int(gap)), y0 + row * rowStep, cw, ch);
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

        // İki sətirli rejimdə kart alçaqdır: ikon, başlıq və mətn yığcam düzülür
        const int iconR = int((twoRows ? 0.038f : 0.05f) * H);
        cv::Point ic(cx, r.y + (twoRows ? int(0.13f * ch) : int(0.105f * H)));
        g.drawIcon(f, ic, iconR);
        if (card.progress > 0) ring(f, ic, iconR + int(12 * s), card.progress, col::WHITE, std::max(2, int(5 * s)));

        cv::Point badge(r.x + int((twoRows ? 20 : 24) * s), r.y + int((twoRows ? 20 : 24) * s));
        cv::circle(f, badge, int((twoRows ? 13 : 15) * s), ac, -1, cv::LINE_AA);
        textMid(f, std::to_string(k + 1), badge, int((twoRows ? 18 : 20) * s), col::BLACK, true, false);

        const int titleH = int((twoRows ? 23 : 26) * s * fs);
        int ty = r.y + (twoRows ? int(0.40f * ch) : int(0.215f * H));
        int lineNo = 0;
        for (const auto& l : wrap(g.title(), titleH, r.width - int(16 * s), true)) {
            if (lineNo++ >= (twoRows ? 2 : 4)) break;
            text(f, l, {cx, ty}, titleH, col::WHITE, CENTER);
            ty += int((twoRows ? 26 : 30) * s * fs);
        }
        ty += int(4 * s);
        const int hintH = int((twoRows ? 14 : 17) * s * fs);
        lineNo = 0;
        for (const auto& l : wrap(g.hint(), hintH, r.width - int(22 * s), false)) {
            if (lineNo++ >= (twoRows ? 2 : 5)) break;
            text(f, l, {cx, ty}, hintH, col::GREY, CENTER, false, false);
            ty += int((twoRows ? 19 : 22) * s * fs);
        }
        const int best = rec_->get(g.id());
        text(f, "Rekord: " + (best > 0 ? g.formatScore(best) : std::string("—")),
             {cx, r.y + r.height - int((twoRows ? 14 : 16) * s)}, int((twoRows ? 17 : 21) * s * fs), ac, CENTER);
    }
    textMid(f, "C: xarakter   V: görünüş   F: tam ekran   S: skelet   P: fasilə   Q / Esc: çıxış",
            {W / 2, int(0.965f * H)}, int(18 * s), col::GREY, false);
    if (chosen >= 0) startGame(chosen);
}

// Xarakter seçim ekranı: 6 kart, əllə və ya 1-6 ilə
void App::avatarPicker(cv::Mat& f, float dt) {
    using namespace ui;
    const int W = f.cols, H = f.rows;
    const float s = s_;
    panel(f, {0, 0, W, H}, col::PANEL, 0.85);
    textMid(f, "XARAKTER SEÇ", {W / 2, int(0.08f * H)}, int(44 * s), col::WHITE);
    const int cols = 3;
    const int cw = int(0.24f * W), ch = int(0.36f * H);
    const int gapX = int(0.045f * W), gapY = int(0.04f * H);
    const int x0 = (W - cols * cw - (cols - 1) * gapX) / 2;
    const int y0 = int(0.16f * H);
    int chosen = -1;
    for (int i = 0; i < avatar::STYLE_COUNT; ++i) {
        const int cx = x0 + (i % cols) * (cw + gapX);
        const int cy = y0 + (i / cols) * (ch + gapY);
        HoverButton& b = avatarCards_[i];
        b.rect = cv::Rect(cx, cy, cw, ch);
        if (b.update(in_, dt, 0.8f)) chosen = i;
        panel(f, b.rect, col::PANEL, 0.9, int(16 * s));
        roundRect(f, b.rect, int(16 * s), i == avatar_ ? col::GREEN : col::GREY,
                  std::max(2, int((b.progress > 0 ? 5 : 2) * s)));
        if (b.progress > 0)
            ring(f, {b.rect.x + cw / 2, b.rect.y + ch / 2}, int(0.32f * ch), b.progress, col::WHITE,
                 std::max(2, int(5 * s)));
        avatar::icon(f, {b.rect.x + cw / 2, b.rect.y + int(0.40f * ch)}, int(0.30f * ch), i);
        textMid(f, avatar::styleName(i), {b.rect.x + cw / 2, b.rect.y + int(0.88f * ch)}, int(24 * s),
                i == avatar_ ? col::GREEN : col::WHITE);
        textMid(f, std::to_string(i + 1), {b.rect.x + int(22 * s), b.rect.y + int(24 * s)}, int(18 * s), col::BLACK,
                true, false);
    }
    textMid(f, "Əlini kartın üzərində saxla  ·  1–6: seç  ·  Esc / C: bağla", {W / 2, int(0.95f * H)}, int(20 * s),
            col::GREY, false);
    if (chosen >= 0) {
        avatar_ = chosen;
        saveSettings(settingsFile_, Settings{avatar_, view_});
        avatarPicker_ = false;
    }
}


void App::countdown(cv::Mat& f) {
    using namespace ui;
    const int W = f.cols, H = f.rows;
    cur_->draw(f, in_);
    const float t = stateTime_;
    // Animasiyası olan oyunlarda solda "Necə oynanır?" paneli, geri sayım sağda və daha uzun (5 san)
    const bool demo = cur_->hasDemo();
    const float total = demo ? 5.f : 3.f;
    if (demo) {  // oyun qatını tündləşdir ki, panel və geri sayım aydın görünsün
        panel(f, {0, 0, W, H}, col::PANEL, 0.7);
        const cv::Rect dr(int(16 * s_), int(80 * s_), int(0.42f * W), H - int(96 * s_));
        panel(f, dr, col::PANEL, 1.0, int(14 * s_));  // altdakı oyunun öz kiçik paneli görünməsin
        cur_->drawDemo(f, dr, t);
    }
    const int cx = demo ? int(0.74f * W) : W / 2;
    textMid(f, cur_->title(), {cx, int(0.30f * H)}, int((demo ? 38 : 44) * s_), cur_->accent());
    if (t < total) {
        textMid(f, "Hazır ol!", {cx, int(0.40f * H)}, int(30 * s_), col::WHITE);
        float frac = t - std::floor(t);
        int size = int((150 + 60 * (1 - frac)) * s_);
        textMid(f, std::to_string(int(total) - int(t)), {cx, int(0.58f * H)}, size, col::WHITE);
    } else {
        textMid(f, "BAŞLA!", {cx, int(0.55f * H)}, int((demo ? 90 : 110) * s_), col::GREEN);
    }
    if (t >= total + 0.5f) enter(State::PLAYING);
}

void App::playing(cv::Mat& f, float dt) {
    // Oyunçu kadrdan çıxanda (və ya P basılanda) oyun dayanır: vaxt getmir, can itmir
    hiddenT_ = in_.pose.valid ? 0.f : hiddenT_ + dt;
    const bool paused = manualPause_ || hiddenT_ > 0.5f;
    if (!paused) cur_->update(dt, in_);
    cur_->draw(f, in_);
    if (paused) {
        ui::panel(f, {0, 0, f.cols, f.rows}, ui::col::PANEL, 0.45);
        ui::textMid(f, "FASİLƏ", {f.cols / 2, int(0.42f * f.rows)}, int(64 * s_), ui::col::WHITE);
        ui::textMid(f, manualPause_ ? "Davam etmək üçün P düyməsini bas" : "Oyun səni gözləyir — kameranın qarşısına qayıt",
                    {f.cols / 2, int(0.52f * f.rows)}, int(24 * s_), ui::col::YELLOW, false);
        return;
    }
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
    // Panel ortada, düymələr onun iki yanında sinə hündürlüyündə: əl rahat çatır
    cv::Rect box(int(0.32f * W), int(0.10f * H), int(0.36f * W), int(0.78f * H));
    panel(f, box, col::PANEL, 0.85, int(24 * s));
    roundRect(f, box, int(24 * s), cur_->accent(), std::max(2, int(3 * s)));

    const int cx = W / 2;
    textMid(f, cur_->title(), {cx, box.y + int(0.06f * H)}, int(30 * s), cur_->accent());
    textMid(f, "Oyun bitdi!", {cx, box.y + int(0.14f * H)}, int(46 * s), col::WHITE);
    textMid(f, cur_->scoreName() + ": " + cur_->formatScore(lastScore_), {cx, box.y + int(0.25f * H)}, int(56 * s),
            col::WHITE);
    if (newRecord_)
        textMid(f, "YENİ REKORD!", {cx, box.y + int(0.33f * H)}, int(32 * s), col::GOLD);
    else
        textMid(f, "Rekord: " + (prevRecord_ > 0 ? cur_->formatScore(prevRecord_) : std::string("—")),
                {cx, box.y + int(0.33f * H)}, int(26 * s), col::GREY);
    // Oyunun izahı / dərsi (ən çox 4 sətir)
    int ny = box.y + int(0.41f * H);
    auto lines = wrap(cur_->resultNote(), int(17 * s), box.width - int(40 * s), false);
    for (size_t i = 0; i < lines.size() && i < 7; ++i, ny += int(24 * s))
        textMid(f, lines[i], {cx, ny}, int(17 * s), col::WHITE, false);

    const int bw = int(0.19f * W), bh = int(0.24f * H), by = int(0.36f * H);
    btnAgain_.rect = cv::Rect(box.x - bw - int(0.012f * W), by, bw, bh);
    btnMenu_.rect = cv::Rect(box.x + box.width + int(0.012f * W), by, bw, bh);
    bool again = false, toMenu = false;
    if (stateTime_ > 1.0f) {  // oyunun sonunda düymənin üstündə qalmış əl dərhal basmasın
        again = btnAgain_.update(in_, dt, 1.0f, false);  // sallanmayan istənilən əl (qaldırmaq şərt deyil)
        toMenu = btnMenu_.update(in_, dt, 1.0f, false);
    }
    button(f, btnAgain_, "Yenidən", col::GREEN);
    button(f, btnMenu_, "Menyu", col::YELLOW);
    textMid(f, "R: yenidən     M / Esc: menyu", {cx, box.y + box.height - int(0.025f * H)}, int(17 * s), col::GREY,
            false);
    if (again)
        startGame(curIdx_);
    else if (toMenu)
        enter(State::MENU);
}

int App::run(int argc, char** argv) {
    int camIndex = 0;
    bool camExplicit = false;
    std::string modelArg;
    int backend = cv::dnn::DNN_BACKEND_OPENCV;
    int target = cv::dnn::DNN_TARGET_CPU;
    int threads = 0;       // 0 = OpenCV default
    int benchFrames = 0;   // >0: N kadr işlə, statistikanı çap et, çıx
    int camW = 1280, camH = 720;
    std::string renderTestOut;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if ((a == "--camera" || a == "-c") && i + 1 < argc) {
            camIndex = std::atoi(argv[++i]);
            camExplicit = true;
        } else if (a == "--model" && i + 1 < argc) {
            modelArg = argv[++i];
        } else if (a == "--res" && i + 1 < argc) {
            std::string r = argv[++i];
            if (r == "1280x720") {
                camW = 1280; camH = 720;
            } else if (r == "960x540") {
                camW = 960; camH = 540;
            } else if (r == "640x360") {
                camW = 640; camH = 360;
            } else {
                std::cerr << "Naməlum çözünürlük: " << r << " (1280x720, 960x540, 640x360)\n";
                return 1;
            }
        } else if (a == "--lite") {  // zəif PC profili
            camW = 640; camH = 360;
            if (threads == 0) threads = 4;
        } else if (a == "--backend" && i + 1 < argc) {
            std::string b = argv[++i];
            if (b == "cpu") {
                target = cv::dnn::DNN_TARGET_CPU;
            } else if (b == "opencl") {
                target = cv::dnn::DNN_TARGET_OPENCL;
            } else if (b == "opencl_fp16") {
                target = cv::dnn::DNN_TARGET_OPENCL_FP16;
            } else {
                std::cerr << "Naməlum backend: " << b << " (cpu, opencl, opencl_fp16)\n";
                return 1;
            }
        } else if (a == "--threads" && i + 1 < argc) {
            threads = std::atoi(argv[++i]);
        } else if (a == "--bench" && i + 1 < argc) {
            benchFrames = std::atoi(argv[++i]);
        } else if (a == "--fullscreen") {
            fullscreen_ = true;
        } else if (a == "--render-test" && i + 1 < argc) {
            renderTestOut = argv[++i];
        } else if (a == "--help" || a == "-h") {
            std::cout << "İstifadə: " << argv[0] << " [--camera N] [--model fayl.onnx] [--fullscreen]\n"
                      << "  --res 1280x720|960x540|640x360  kamera çözünürlüyü (FPS-ə görə avtomatik dəyişir)\n"
                      << "  --lite                           zəif PC profili (640x360 + 4 thread)\n"
                      << "  --backend cpu|opencl|opencl_fp16  AI backend (default: cpu)\n"
                      << "  --threads N                        AI üçün thread sayı (default: OpenCV)\n"
                      << "  --bench N                          N kadr işlə, performans statistikasını çap et, çıx\n"
                      << "  --render-test fayl.png           nümunə arena+xarakter şəklini yaz, çıx\n";
            return 0;
        }
    }
    if (threads > 0) cv::setNumThreads(threads);

    const std::string model = findModel(modelArg);
    if (model.empty()) {
        std::cerr << "Xəta: model faylı (" << MODEL_FILE << ") tapılmadı. --model ilə yolunu göstər.\n";
        return 1;
    }
    PoseTracker tracker;
    if (!tracker.load(model, backend, target)) return 1;
    std::cout << "Model: " << model << '\n';
    std::cout << "Backend: " << tracker.backendDesc() << '\n';
    std::cout << "Threads: " << cv::getNumThreads() << (threads > 0 ? " (istifadəçi)" : " (OpenCV default)") << '\n';
    if (cv::ocl::haveOpenCL()) {
        cv::ocl::Context ctx = cv::ocl::Context::getDefault();
        if (ctx.ptr() && ctx.ndevices() > 0) std::cout << "OpenCL cihazı: " << ctx.device(0).name() << '\n';
    }
    std::cout << (ui::initFonts(exeDir().string()) ? "Şrift: " + ui::fontBackend() + "\n"
                                                    : "Şrift: Hershey (Azərbaycan hərfləri olmadan)\n");
    if (!renderTestOut.empty()) return renderTest(renderTestOut);

    // --camera verilməyibsə: 0 yoxdursa işləyən ilk kameranı tap
    cv::VideoCapture cap;
    const int found =
        camExplicit ? (tryCamera(cap, camIndex, camW, camH) ? camIndex : -1) : findCamera(cap, camIndex, "", camW, camH);
    if (found < 0) {
        if (benchFrames > 0) {
            std::cout << "Kamera tapılmadı: bench sintetik kadrlarla davam edir (yalnız AI sürəti ölçülür).\n";
        } else {
            std::cerr << "Xəta: kamera açılmadı" << (camExplicit ? " (indeks " + std::to_string(camIndex) + ")" : "")
                      << '\n';
            return 1;
        }
    }
    std::string camName;
    if (found >= 0) {
        camIndex = found;
        camName = cameraName(camIndex);
#ifdef __linux__
        std::cout << "Kamera: /dev/video" << camIndex << (camName.empty() ? "" : " (" + camName + ")") << '\n';
#else
        std::cout << "Kamera: indeks " << camIndex << (camName.empty() ? "" : " (" + camName + ")") << '\n';
#endif
    }

    games_.push_back(makeReflexGame());
    games_.push_back(makeMeteorGame());
    games_.push_back(makeSlicerGame());
    games_.push_back(makePoseGame());
    games_.push_back(makeDilemmaGame());
    games_.push_back(makeRpsGame());
    games_.push_back(makeNimGame());
    games_.push_back(makeKeepyGame());
    games_.push_back(makeTrainerGame());
    games_.push_back(makeWallGame());
    games_.push_back(makeGoalieGame());
    games_.push_back(makeBalanceGame());
    games_.push_back(makeReactionGame());
    games_.push_back(makeJumpGame());
    games_.push_back(makeAgilityGame());
    games_.push_back(makeSpeedGame());
    games_.push_back(makeStanceGame());
    games_.push_back(makePushupGame());
    games_.push_back(makePlankGame());
    games_.push_back(makeFlexGame());
    games_.push_back(makeBalloonGame());
    games_.push_back(makeMoleGame());
    games_.push_back(makeMemoryGame());
    games_.push_back(makeRhythmGame());
    games_.push_back(makeBoxingGame());
    games_.push_back(makeBasketGame());
    games_.push_back(makePenaltyGame());
    games_.push_back(makeDanceGame());
    games_.push_back(makeUltimatumGame());
    games_.push_back(makePenniesGame());
    games_.push_back(makeMontyGame());
    games_.push_back(makePublicGoodsGame());
    cards_.resize(games_.size());
    avatarCards_.resize(avatar::STYLE_COUNT);
    rec_ = std::make_unique<Records>(recordsPath());
    settingsFile_ = settingsPath();
    Settings st = loadSettings(settingsFile_);
    avatar_ = std::max(0, std::min(st.avatar, avatar::STYLE_COUNT - 1));
    view_ = std::max(0, std::min(st.view, 2));

    cv::namedWindow(WIN, cv::WINDOW_NORMAL);
    bool firstFrame = true;
    cv::Mat raw, frame;
    auto prev = std::chrono::steady_clock::now();
    auto lastInferT = prev;  // AI-nın son işləmə vaxtı (One Euro dt-si üçün)
    auto prevInferT = prev;
    Pose lastPose, prevPose;  // son iki AI nəticəsi (atlanan kadrlarda proqnoz üçün)
    float fps = 0;
    int fails = 0;
    int frameNo = 0;
    int inferEvery = 1;      // AI hər N-ci kadrda; yükə görə özünü tənzimləyir (1..4)
    Pose pose;               // atlanan kadrda əvvəlki poza istifadə olunur
    int resLevel = (camW <= 640) ? 2 : (camW <= 960) ? 1 : 0;  // 0=1280x720, 1=960x540, 2=640x360
    float lowFpsTime = 0, highFpsTime = 0;  // avtomatik çözünürlük üçün
    int benchDone = 0;
    double benchAiMin = 1e9, benchAiMax = 0, benchAiSum = 0, benchFpsSum = 0;
    int benchAiCount = 0;

    while (true) {
        if (!cap.isOpened()) {  // bench rejimində kamerasız: sintetik kadr
            raw = cv::Mat(720, 1280, CV_8UC3, cv::Scalar::all(0));
        } else if (!cap.read(raw) || raw.empty()) {
            if (++fails < 10) continue;  // qısa ilişmə
            // Kamera itdi (məs. USB qopub yenidən qoşuldu): oyunu bağlamadan yenidən qoşulmağa çalış
            std::cerr << "Kamera itdi, yenidən qoşulur...\n";
            if (!reconnectCamera(cap, camIndex, camName, frame, camW, camH)) {
                std::cerr << "Xəta: kamera geri qayıtmadı\n";
                break;
            }
            std::cerr << "Kamera yenidən qoşuldu\n";
            fails = 0;
            prev = std::chrono::steady_clock::now();  // fasilə oyun vaxtına sayılmasın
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
            std::cout << "Kadr: " << raw.cols << "x" << raw.rows << "  ekran: " << frame.cols << "x" << frame.rows
                      << '\n';
            if (cap.isOpened()) std::cout << "Kamera FPS: " << cap.get(cv::CAP_PROP_FPS) << '\n';
            cv::resizeWindow(WIN, frame.cols, frame.rows);
            if (fullscreen_) cv::setWindowProperty(WIN, cv::WND_PROP_FULLSCREEN, cv::WINDOW_FULLSCREEN);
            firstFrame = false;
        }

        auto now = std::chrono::steady_clock::now();
        float dt = std::min(0.1f, std::chrono::duration<float>(now - prev).count());
        prev = now;
        fps = 0.9f * fps + 0.1f / std::max(dt, 1e-3f);

        // --- Avtomatik çözünürlük: FPS davamlı aşağıdırsa kiçilt, yüksəkdirsə böyüt (bench-də sönülür)
        if (benchFrames == 0 && cap.isOpened()) {
            static const int RES_W[3] = {1280, 960, 640};
            static const int RES_H[3] = {720, 540, 360};
            if (fps < 18.f) {
                lowFpsTime += dt; highFpsTime = 0.f;
            } else if (fps > 42.f) {
                highFpsTime += dt; lowFpsTime = 0.f;
            } else {
                lowFpsTime = 0.f; highFpsTime = 0.f;
            }
            if (lowFpsTime > 3.f && resLevel < 2) {
                ++resLevel;
                camW = RES_W[resLevel]; camH = RES_H[resLevel];
                std::cout << "FPS aşağıdır (" << int(fps) << "): çözünürlük " << camW << "x" << camH << '\n';
                cap.release();
                const int f2 = findCamera(cap, camIndex, camName, camW, camH);
                if (f2 >= 0) camIndex = f2;
                else tryCamera(cap, camIndex, camW, camH);
                lowFpsTime = 0.f; highFpsTime = 0.f;
                prev = std::chrono::steady_clock::now();
            } else if (highFpsTime > 3.f && resLevel > 0) {
                --resLevel;
                camW = RES_W[resLevel]; camH = RES_H[resLevel];
                std::cout << "FPS yüksəkdir (" << int(fps) << "): çözünürlük " << camW << "x" << camH << '\n';
                cap.release();
                const int f2 = findCamera(cap, camIndex, camName, camW, camH);
                if (f2 >= 0) camIndex = f2;
                else tryCamera(cap, camIndex, camW, camH);
                lowFpsTime = 0.f; highFpsTime = 0.f;
                prev = std::chrono::steady_clock::now();
            }
        }

        // --- AI kadr atlama: AI-nın amortizə olunmuş yükü kadr vaxtının 30%-ni keçirsə
        //     atlamanı artır, 15%-dən azdırsa azalt. Beləliklə AI dövrə FPS-ini çox salmır.
        //     Poza itəndə növbəti kadrda mütləq analiz et.
        const float frameMs = 1000.f / std::max(fps, 1.f);
        const float util = tracker.lastInferMs() / (inferEvery * frameMs);
        if (util > 0.30f) inferEvery = std::min(4, inferEvery + 1);
        else if (util < 0.15f) inferEvery = std::max(1, inferEvery - 1);
        ++frameNo;
        const bool doInfer = (frameNo % inferEvery == 0) || !lastPose.valid;
        if (doInfer) {
            const float gap = std::min(0.2f, std::chrono::duration<float>(now - lastInferT).count());
            prevInferT = lastInferT;
            lastInferT = now;
            prevPose = lastPose;
            lastPose = tracker.process(frame, std::max(gap, 1e-3f));
            pose = lastPose;
        } else {
            pose = extrapolate(lastPose, prevPose, std::chrono::duration<float>(now - lastInferT).count(),
                               std::chrono::duration<float>(lastInferT - prevInferT).count());
        }
        buildInput(in_, pose, dt, frame.size());
        stateTime_ += dt;

        // --- Fon: virtual arena (kamera görünmür) və ya adi kamera. Oyunçu kadrdan çıxanda
        //     arena müvəqqəti kameraya keçir ki, oyunçu özünü yenidən tapa bilsin.
        const bool arenaOn = view_ >= 1 && in_.pose.valid;
        if (arenaOn) {
            const cv::Scalar ac = state_ == State::MENU ? CATEGORY_COLORS[category_] : cur_->accent();
            avatar::arena(frame, ac, stateTime_);
            avatar::draw(frame, in_.pose, avatar_, s_);
            if (showSkeleton_) drawSkeleton(frame, in_.pose, s_);
        } else if (showSkeleton_ || state_ != State::PLAYING) {
            drawSkeleton(frame, in_.pose, s_);
        }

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
        ui::text(frame,
                 cv::format("FPS %d  |  AI %d Hz / %.1f ms", int(fps + 0.5f),
                            int(fps / std::max(1, inferEvery) + 0.5f), tracker.lastInferMs()),
                 {frame.cols - int(12 * s_), frame.rows - int(10 * s_)}, int(15 * s_), ui::col::GREY, ui::RIGHT, false);

        if (benchFrames > 0) {
            ++benchDone;
            benchFpsSum += fps;
            if (doInfer) {
                benchAiSum += tracker.lastInferMs();
                benchAiMin = std::min(benchAiMin, double(tracker.lastInferMs()));
                benchAiMax = std::max(benchAiMax, double(tracker.lastInferMs()));
                ++benchAiCount;
            }
        }

        if (view_ == 2 && in_.pose.valid) {  // Arena+PİP: köşədə kiçik kamera önizlemesi
            cv::Mat pip;
            cv::flip(raw, pip, 1);
            cv::resize(pip, pip, cv::Size(int(0.24f * frame.cols), int(0.24f * frame.rows)));
            const int px = frame.cols - pip.cols - int(10 * s_), py = frame.rows - pip.rows - int(10 * s_);
            cv::rectangle(frame, {px - 2, py - 2, pip.cols + 4, pip.rows + 4}, ui::col::GREY, 2);
            pip.copyTo(frame(cv::Rect(px, py, pip.cols, pip.rows)));
        }
        cv::imshow(WIN, frame);
        int key = cv::waitKey(1);
        if (key >= 0 && !handleKey(key & 0xFF)) break;
        if (windowClosed()) break;
        if (benchFrames > 0 && benchDone >= benchFrames) break;
    }
    if (benchFrames > 0) {
        std::cout << "Bench (" << benchDone << " kadr): dövrə " << (benchFpsSum / std::max(1, benchDone))
                  << " FPS ort  |  AI "
                  << (benchAiCount > 0 ? benchAiSum / benchAiCount : 0.0) << " ms ort (min " << benchAiMin
                  << ", max " << benchAiMax << ")  |  AI hər " << inferEvery << "-ci kadrda\n";
    }
    cap.release();
    cv::destroyAllWindows();
    return 0;
}

int main(int argc, char** argv) {
    App app;
    return app.run(argc, argv);
}
