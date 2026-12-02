#include "ui.hpp"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

#ifdef RA_HAVE_FREETYPE
#include <opencv2/freetype.hpp>
#endif

// Freetype olmayan quruluşlarda (məs. Windows, sadə OpenCV) Azərbaycan hərflərini
// göstərmək üçün paketdəki TTF şrifti ilə işləyən fallback rastrayzer.
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace ra::ui {

namespace {

#ifdef RA_HAVE_FREETYPE
cv::Ptr<cv::freetype::FreeType2> g_regular, g_bold;
#endif
bool g_ft = false;

struct StbFont {
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
    bool ok = false;
};
StbFont g_stbR, g_stbB;
bool g_stb = false;

// Hershey şrifti yalnız ASCII göstərir: Azərbaycan hərflərini latın qarşılığı ilə əvəz et
std::string translit(const std::string& s) {
    static const std::pair<const char*, const char*> table[] = {
        {"ə", "e"}, {"Ə", "E"}, {"ş", "s"}, {"Ş", "S"}, {"ç", "c"}, {"Ç", "C"}, {"ğ", "g"},
        {"Ğ", "G"}, {"ı", "i"}, {"İ", "I"}, {"ö", "o"}, {"Ö", "O"}, {"ü", "u"}, {"Ü", "U"},
        {"–", "-"}, {"—", "-"}, {"×", "x"}, {"•", "*"}, {"✓", "v"}};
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

// ---- stb_truetype fallback (freetype yoxdursa) ----

// UTF-8 sətrini kod nöqtələrinə çevir
std::vector<int> utf8codepoints(const std::string& s) {
    std::vector<int> cp;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = s[i];
        int v = 0, extra = 0;
        if ((c & 0x80) == 0) {
            v = c;
        } else if ((c & 0xE0) == 0xC0) {
            v = c & 0x1F; extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            v = c & 0x0F; extra = 2;
        } else if ((c & 0xF8) == 0xF0) {
            v = c & 0x07; extra = 3;
        }
        if (extra > 0 && i + extra < s.size()) {
            for (int k = 0; k < extra; ++k) v = (v << 6) | (s[i + 1 + k] & 0x3F);
            i += extra + 1;
        } else {
            ++i;
        }
        cp.push_back(v);
    }
    return cp;
}

bool loadStb(StbFont& f, const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    f.data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (f.data.empty()) return false;
    f.ok = stbtt_InitFont(&f.info, f.data.data(), stbtt_GetFontOffsetForIndex(f.data.data(), 0)) != 0;
    return f.ok;
}

void shareStb(StbFont& dst, const StbFont& src) {
    dst.data = src.data;  // fontinfo strukturunu yenidən qurmaq lazımdır (data ünvanı dəyişir)
    dst.ok = !dst.data.empty() && stbtt_InitFont(&dst.info, dst.data.data(),
                                                 stbtt_GetFontOffsetForIndex(dst.data.data(), 0));
}

int stbWidth(const StbFont& f, const std::string& s, int h) {
    if (!f.ok || s.empty()) return 0;
    const float sc = stbtt_ScaleForPixelHeight(&f.info, float(h));
    float x = 0;
    for (int c : utf8codepoints(s)) {
        if (!c) continue;
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&f.info, c, &adv, &lsb);
        x += adv * sc;
    }
    return int(std::ceil(x));
}

// Sətri boz bitmap-a çəkib rənglə qarışdıraraq şəklin üstünə yaz
void rawStb(cv::Mat& img, const StbFont& f, const std::string& s, cv::Point org, int h,
            const cv::Scalar& color) {
    if (!f.ok || s.empty() || h <= 0) return;
    const float sc = stbtt_ScaleForPixelHeight(&f.info, float(h));
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&f.info, &ascent, &descent, &lineGap);
    const std::vector<int> cps = utf8codepoints(s);
    const int w = stbWidth(f, s, h);
    const int topPad = int(h * 0.25f), botPad = int(h * 0.3f);
    const int H = int((ascent - descent) * sc) + topPad + botPad;
    if (w <= 0 || H <= 0) return;
    cv::Mat gray = cv::Mat::zeros(H, w, CV_8UC1);
    const int baseline = topPad + int(ascent * sc);
    float x = 0;
    for (int c : cps) {
        if (!c) continue;
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&f.info, c, &adv, &lsb);
        int gw, gh, x0, y0;
        unsigned char* bmp = stbtt_GetCodepointBitmap(&f.info, sc, sc, c, &gw, &gh, &x0, &y0);
        if (bmp) {
            const int dx = int(x) + x0, dy = baseline + y0;
            for (int yy = 0; yy < gh; ++yy) {
                const int ty = dy + yy;
                if (ty < 0 || ty >= H) continue;
                for (int xx = 0; xx < gw; ++xx) {
                    const int tx = dx + xx;
                    if (tx < 0 || tx >= w) continue;
                    uchar& d = gray.at<uchar>(ty, tx);
                    d = std::max(d, bmp[yy * gw + xx]);
                }
            }
            stbtt_FreeBitmap(bmp, nullptr);
        }
        x += adv * sc;
    }
    // Alpha qarışdırma: gray/255
    const int ox = org.x, oy = org.y - baseline;
    for (int yy = 0; yy < H; ++yy) {
        const int ty = oy + yy;
        if (ty < 0 || ty >= img.rows) continue;
        const uchar* g = gray.ptr<uchar>(yy);
        cv::Vec3b* d = img.ptr<cv::Vec3b>(ty);
        for (int xx = 0; xx < w; ++xx) {
            const int tx = ox + xx;
            if (tx < 0 || tx >= img.cols) continue;
            const int a = g[xx];
            if (!a) continue;
            const float t = a / 255.f;
            d[tx][0] = uchar(d[tx][0] * (1 - t) + color[0] * t);
            d[tx][1] = uchar(d[tx][1] * (1 - t) + color[1] * t);
            d[tx][2] = uchar(d[tx][2] * (1 - t) + color[2] * t);
        }
    }
}

void rawText(cv::Mat& img, const std::string& s, cv::Point org, int h, const cv::Scalar& c, bool bold) {
#ifdef RA_HAVE_FREETYPE
    if (g_ft) {
        (bold ? g_bold : g_regular)->putText(img, s, org, h, c, -1, cv::LINE_AA, true);
        return;
    }
#endif
    if (g_stb) {
        rawStb(img, bold ? g_stbB : g_stbR, s, org, h, c);
        return;
    }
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

bool initFonts(const std::string& exeDir) {
    namespace fs = std::filesystem;
    // Axtarış qovluqları: əvvəl paket (exe yanında /fonts), sonra mənbə qovluğu, sonra sistem
    std::vector<fs::path> dirs;
    if (!exeDir.empty()) {
        dirs.push_back(fs::path(exeDir) / "fonts");
        dirs.push_back(fs::path(exeDir) / ".." / "fonts");
    }
#ifdef RA_SOURCE_DIR
    dirs.push_back(fs::path(RA_SOURCE_DIR) / "fonts");
#endif
    std::vector<fs::path> regCand, boldCand;
    for (const auto& d : dirs) {
        regCand.push_back(d / "DejaVuSans.ttf");
        boldCand.push_back(d / "DejaVuSans-Bold.ttf");
    }
    regCand.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf");
    regCand.push_back("/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf");
    regCand.push_back("/usr/share/fonts/TTF/DejaVuSans.ttf");
    boldCand.push_back("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf");
    boldCand.push_back("/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf");
    boldCand.push_back("/usr/share/fonts/TTF/DejaVuSans-Bold.ttf");

    g_ft = false;
#ifdef RA_HAVE_FREETYPE
    auto loadFt = [](const std::vector<fs::path>& list) -> cv::Ptr<cv::freetype::FreeType2> {
        for (const auto& p : list) {
            if (!fs::exists(p)) continue;
            try {
                auto ft = cv::freetype::createFreeType2();
                ft->loadFontData(p.string(), 0);
                return ft;
            } catch (const cv::Exception&) {
            }
        }
        return nullptr;
    };
    g_regular = loadFt(regCand);
    g_bold = loadFt(boldCand);
    if (!g_bold) g_bold = g_regular;
    if (!g_regular) g_regular = g_bold;
    g_ft = static_cast<bool>(g_regular);
#endif

    g_stb = false;
    if (!g_ft) {
        for (const auto& p : regCand)
            if (fs::exists(p) && loadStb(g_stbR, p)) break;
        for (const auto& p : boldCand)
            if (fs::exists(p) && loadStb(g_stbB, p)) break;
        if (!g_stbB.ok && g_stbR.ok) shareStb(g_stbB, g_stbR);
        g_stb = g_stbR.ok;
    }
    return g_ft || g_stb;
}

std::string fontBackend() {
    if (g_ft) return "FreeType (DejaVu Sans)";
    if (g_stb) return "stb_truetype (paket şrifti)";
    return "Hershey (Azərbaycan hərfləri olmadan)";
}

cv::Size textSize(const std::string& s, int h, bool bold) {
    int base = 0;
#ifdef RA_HAVE_FREETYPE
    if (g_ft) return (bold ? g_bold : g_regular)->getTextSize(s, h, -1, &base);
#endif
    if (g_stb) return {stbWidth(bold ? g_stbB : g_stbR, s, h), int(h * 1.5f)};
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

bool HoverButton::update(const Input& in, float dt, float hold, bool requireUp) {
    hovered = false;
    for (const auto& h : in.hands)
        if (h.valid && (requireUp ? h.up : h.active) && rect.contains(P(h.pos))) hovered = true;
    if (!hovered) {
        armed = true;
        progress = std::max(0.f, progress - 2 * dt / hold);
        return false;
    }
    if (!armed) return false;
    progress += dt / hold;
    if (progress >= 1.f) {
        progress = 0;
        armed = false;
        return true;
    }
    return false;
}

void button(cv::Mat& img, const HoverButton& b, const std::string& label, const cv::Scalar& accent, int fontPx,
            const std::string& sub) {
    const float s = img.rows / 720.f;
    const int rad = int(14 * s);
    panel(img, b.rect, col::PANEL, 0.85, rad);
    if (b.progress > 0) {
        cv::Rect fill(b.rect.x, b.rect.y, std::max(1, int(b.rect.width * b.progress)), b.rect.height);
        panel(img, fill, accent, 0.55, rad);
    }
    roundRect(img, b.rect, rad, accent, std::max(2, int((b.hovered ? 5 : 3) * s)));
    int fh = fontPx > 0 ? fontPx : int(30 * s);
    while (fh > 10 && textSize(label, fh).width > b.rect.width - int(16 * s)) fh -= 2;
    cv::Point c(b.rect.x + b.rect.width / 2, b.rect.y + b.rect.height / 2);
    if (sub.empty()) {
        textMid(img, label, c, fh, col::WHITE);
    } else {
        textMid(img, label, {c.x, c.y - int(fh * 0.4f)}, fh, col::WHITE);
        textMid(img, sub, {c.x, c.y + int(fh * 0.75f)}, std::max(10, int(fh * 0.55f)), col::GREY, false);
    }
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
