#include "ui.hpp"

#include <cstring>
#include <filesystem>
#include <sstream>

#ifdef RA_HAVE_FREETYPE
#include <opencv2/freetype.hpp>
#endif

namespace ra::ui {

namespace {

#ifdef RA_HAVE_FREETYPE
cv::Ptr<cv::freetype::FreeType2> g_regular, g_bold;
#endif
bool g_ft = false;

// Hershey şrifti yalnız ASCII göstərir: Azərbaycan hərflərini latın qarşılığı ilə əvəz et
std::string translit(const std::string& s) {
    static const std::pair<const char*, const char*> table[] = {
        {"ə", "e"}, {"Ə", "E"}, {"ş", "s"}, {"Ş", "S"}, {"ç", "c"}, {"Ç", "C"}, {"ğ", "g"},
        {"Ğ", "G"}, {"ı", "i"}, {"İ", "I"}, {"ö", "o"}, {"Ö", "O"}, {"ü", "u"}, {"Ü", "U"},
        {"–", "-"}, {"—", "-"}, {"×", "x"}, {"•", "*"}};
    std::string out = s;
    for (const auto& [from, to] : table) {
        size_t pos = 0;
        const size_t fl = std::strlen(from), tl = std::strlen(to);
        while ((pos = out.find(from, pos)) != std::string::npos) {
            out.replace(pos, fl, to);
            pos += tl;
        }
    }
    return out;
}

double hScale(int h) { return h / 30.0; }
int hThick(int h, bool bold) { return std::max(1, int(std::lround(h / (bold ? 13.0 : 20.0)))); }

void rawText(cv::Mat& img, const std::string& s, cv::Point org, int h, const cv::Scalar& c, bool bold) {
#ifdef RA_HAVE_FREETYPE
    if (g_ft) {
        (bold ? g_bold : g_regular)->putText(img, s, org, h, c, -1, cv::LINE_AA, true);
        return;
    }
#endif
    cv::putText(img, translit(s), org, cv::FONT_HERSHEY_DUPLEX, hScale(h), c, hThick(h, bold), cv::LINE_AA);
}

void fillRoundRect(cv::Mat& img, cv::Rect r, int rad, const cv::Scalar& c) {
    rad = std::max(0, std::min(rad, std::min(r.width, r.height) / 2));
    cv::rectangle(img, cv::Rect(r.x + rad, r.y, r.width - 2 * rad, r.height), c, -1);
    cv::rectangle(img, cv::Rect(r.x, r.y + rad, r.width, r.height - 2 * rad), c, -1);
    if (rad == 0) return;
    const int x0 = r.x + rad, x1 = r.x + r.width - 1 - rad;
    const int y0 = r.y + rad, y1 = r.y + r.height - 1 - rad;
    for (cv::Point p : {cv::Point(x0, y0), cv::Point(x1, y0), cv::Point(x0, y1), cv::Point(x1, y1)})
        cv::circle(img, p, rad, c, -1, cv::LINE_AA);
}

}  // namespace

bool initFonts() {
#ifdef RA_HAVE_FREETYPE
    const char* regular[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                             "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
                             "/usr/share/fonts/TTF/DejaVuSans.ttf"};
    const char* bold[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                          "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf",
                          "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"};
    auto load = [](const char* const* list, size_t n) -> cv::Ptr<cv::freetype::FreeType2> {
        for (size_t i = 0; i < n; ++i) {
            if (!std::filesystem::exists(list[i])) continue;
            try {
                auto ft = cv::freetype::createFreeType2();
                ft->loadFontData(list[i], 0);
                return ft;
            } catch (const cv::Exception&) {
            }
        }
        return nullptr;
    };
    g_regular = load(regular, 3);
    g_bold = load(bold, 3);
    if (!g_bold) g_bold = g_regular;
    if (!g_regular) g_regular = g_bold;
    g_ft = static_cast<bool>(g_regular);
#endif
    return g_ft;
}

cv::Size textSize(const std::string& s, int h, bool bold) {
    int base = 0;
#ifdef RA_HAVE_FREETYPE
    if (g_ft) return (bold ? g_bold : g_regular)->getTextSize(s, h, -1, &base);
#endif
    return cv::getTextSize(translit(s), cv::FONT_HERSHEY_DUPLEX, hScale(h), hThick(h, bold), &base);
}

void text(cv::Mat& img, const std::string& s, cv::Point org, int h, const cv::Scalar& color, Align align,
          bool bold, bool shadow) {
    if (s.empty() || h <= 0) return;
    if (align != LEFT) {
        int w = textSize(s, h, bold).width;
        org.x -= (align == CENTER) ? w / 2 : w;
    }
    if (shadow) {
        int o = std::max(1, h / 16);
        rawText(img, s, org + cv::Point(o, o), h, col::BLACK, bold);
    }
    rawText(img, s, org, h, color, bold);
}

void textMid(cv::Mat& img, const std::string& s, cv::Point c, int h, const cv::Scalar& color, bool bold,
             bool shadow) {
    // Böyük hərflərin hündürlüyü ~0.72h: baza xəttini mərkəzdən 0.36h aşağı qoy
    text(img, s, {c.x, c.y + int(h * 0.36f)}, h, color, CENTER, bold, shadow);
}

std::vector<std::string> wrap(const std::string& s, int h, int maxWidth, bool bold) {
    std::vector<std::string> lines;
    std::istringstream iss(s);
    std::string word, cur;
    while (iss >> word) {
        std::string trial = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && textSize(trial, h, bold).width > maxWidth) {
            lines.push_back(cur);
            cur = word;
        } else {
            cur = trial;
        }
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

void panel(cv::Mat& img, cv::Rect r, const cv::Scalar& color, double alpha, int radius) {
    cv::Rect clip = r & cv::Rect(0, 0, img.cols, img.rows);
    if (clip.empty() || alpha <= 0) return;
    cv::Mat roi = img(clip);
    cv::Mat over;
    if (radius <= 0) {
        over = cv::Mat(roi.size(), roi.type(), color);
    } else {
        over = roi.clone();
        fillRoundRect(over, cv::Rect(r.x - clip.x, r.y - clip.y, r.width, r.height), radius, color);
    }
    alpha = std::min(alpha, 1.0);
    cv::addWeighted(over, alpha, roi, 1.0 - alpha, 0, roi);
}

void roundRect(cv::Mat& img, cv::Rect r, int rad, const cv::Scalar& c, int t) {
    rad = std::max(1, std::min(rad, std::min(r.width, r.height) / 2));
    const int x0 = r.x, y0 = r.y, x1 = r.x + r.width, y1 = r.y + r.height;
    cv::line(img, {x0 + rad, y0}, {x1 - rad, y0}, c, t, cv::LINE_AA);
    cv::line(img, {x0 + rad, y1}, {x1 - rad, y1}, c, t, cv::LINE_AA);
    cv::line(img, {x0, y0 + rad}, {x0, y1 - rad}, c, t, cv::LINE_AA);
    cv::line(img, {x1, y0 + rad}, {x1, y1 - rad}, c, t, cv::LINE_AA);
    cv::ellipse(img, {x0 + rad, y0 + rad}, {rad, rad}, 0, 180, 270, c, t, cv::LINE_AA);
    cv::ellipse(img, {x1 - rad, y0 + rad}, {rad, rad}, 0, 270, 360, c, t, cv::LINE_AA);
    cv::ellipse(img, {x1 - rad, y1 - rad}, {rad, rad}, 0, 0, 90, c, t, cv::LINE_AA);
    cv::ellipse(img, {x0 + rad, y1 - rad}, {rad, rad}, 0, 90, 180, c, t, cv::LINE_AA);
}

void ring(cv::Mat& img, cv::Point c, int r, float frac, const cv::Scalar& color, int thickness) {
    frac = clampf(frac, 0.f, 1.f);
    if (frac <= 0) return;
    cv::ellipse(img, c, {r, r}, -90, 0, 360.0 * frac, color, thickness, cv::LINE_AA);
}

void star(cv::Mat& img, cv::Point2f c, float r, float angle, const cv::Scalar& color, int thickness) {
    std::vector<cv::Point> pts;
    for (int i = 0; i < 10; ++i) {
        float rr = (i % 2 == 0) ? r : r * 0.45f;
        float a = angle + i * PI / 5 - PI / 2;
        pts.push_back(P(c + cv::Point2f(std::cos(a) * rr, std::sin(a) * rr)));
    }
    std::vector<std::vector<cv::Point>> poly{pts};
    if (thickness < 0)
        cv::fillPoly(img, poly, color, cv::LINE_AA);
    else
        cv::polylines(img, poly, true, color, thickness, cv::LINE_AA);
}

void heart(cv::Mat& img, cv::Point c, int size, const cv::Scalar& color) {
    float r = size / 4.f;
    cv::circle(img, P({c.x - 0.95f * r, c.y - 0.3f * r}), int(r), color, -1, cv::LINE_AA);
    cv::circle(img, P({c.x + 0.95f * r, c.y - 0.3f * r}), int(r), color, -1, cv::LINE_AA);
    std::vector<cv::Point> tri{P({c.x - 1.9f * r, float(c.y)}), P({c.x + 1.9f * r, float(c.y)}),
                               P({float(c.x), c.y + 2.0f * r})};
    cv::fillConvexPoly(img, tri, color, cv::LINE_AA);
}

void translucent(cv::Mat& img, double alpha, const std::function<void(cv::Mat&)>& fn) {
    cv::Mat over = img.clone();
    fn(over);
    cv::addWeighted(over, alpha, img, 1.0 - alpha, 0, img);
}

int hudHeight(const cv::Mat& img) { return int(64 * img.rows / 720.f); }

void hud(cv::Mat& img, const std::vector<HudItem>& items) {
    const float s = img.rows / 720.f;
    const int bh = hudHeight(img);
    panel(img, {0, 0, img.cols, bh}, col::PANEL, 0.6);
    const int n = int(items.size());
    for (int i = 0; i < n; ++i) {
        if (items[i].text.empty()) continue;
        int cx = int((i + 0.5f) * img.cols / n);
        textMid(img, items[i].text, {cx, bh / 2}, int(30 * s), items[i].color);
    }
}

// ---------------- Effects ----------------

void Effects::burst(cv::Point2f p, const cv::Scalar& color, int n, float speed) {
    for (int i = 0; i < n; ++i) {
        float a = rnd(0.f, 2 * PI);
        float sp = rnd(120.f, 380.f) * scale_ * speed;
        float life = rnd(0.25f, 0.5f);
        parts_.push_back({p, {std::cos(a) * sp, std::sin(a) * sp}, color, life, life, rnd(5.f, 9.f) * scale_});
    }
}

void Effects::popup(cv::Point2f p, const std::string& s, const cv::Scalar& color, int height) {
    texts_.push_back({p, s, color, 0.8f, height > 0 ? height : int(34 * scale_)});
}

void Effects::update(float dt) {
    for (auto& q : parts_) {
        q.p += q.v * dt;
        q.v.y += 400.f * scale_ * dt;  // yüngül cazibə
        q.life -= dt;
    }
    parts_.erase(std::remove_if(parts_.begin(), parts_.end(), [](const Particle& q) { return q.life <= 0; }),
                 parts_.end());
    for (auto& t : texts_) {
        t.p.y -= 70.f * scale_ * dt;
        t.life -= dt;
    }
    texts_.erase(std::remove_if(texts_.begin(), texts_.end(), [](const FloatText& t) { return t.life <= 0; }),
                 texts_.end());
}

void Effects::draw(cv::Mat& img) const {
    for (const auto& q : parts_) {
        int r = std::max(2, int(q.size * q.life / q.maxLife));
        cv::circle(img, P(q.p), r, q.color, -1, cv::LINE_AA);
    }
    for (const auto& t : texts_) textMid(img, t.text, P(t.p), t.height, t.color);
}

void Effects::clear() {
    parts_.clear();
    texts_.clear();
}

}  // namespace ra::ui
