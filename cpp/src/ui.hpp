#pragma once
// Çəkmə köməkçiləri: mətn (FreeType ilə Azərbaycan hərfləri), panellər, effektlər.
#include "common.hpp"

#include <opencv2/imgproc.hpp>

#include <functional>

namespace ra::ui {

namespace col {  // BGR rəngləri
inline const cv::Scalar WHITE{255, 255, 255};
inline const cv::Scalar BLACK{0, 0, 0};
inline const cv::Scalar PANEL{30, 22, 18};
inline const cv::Scalar GREY{175, 175, 175};
inline const cv::Scalar GREEN{100, 255, 120};
inline const cv::Scalar YELLOW{0, 220, 255};
inline const cv::Scalar GOLD{0, 215, 255};
inline const cv::Scalar RED{60, 60, 255};
}  // namespace col

enum Align { LEFT, CENTER, RIGHT };

// FreeType şriftlərini yüklə. Əvvəl paketdəki (exe yanında /fonts), sonra sistem yolları sınanır.
// false = sadə Hershey şrifti (hərflər transliterasiya olunur). exeDir boş ola bilər.
bool initFonts(const std::string& exeDir);
// İstifadə olunan şrift yolunun adı (log üçün)
std::string fontBackend();

// org: sətrin baza xətti (sol / orta / sağ nöqtəsi, align-a görə). height: piksel.
void text(cv::Mat& img, const std::string& s, cv::Point org, int height, const cv::Scalar& color,
          Align align = LEFT, bool bold = true, bool shadow = true);
// Mətni (x, y) mərkəzinə yerləşdir
void textMid(cv::Mat& img, const std::string& s, cv::Point center, int height, const cv::Scalar& color,
             bool bold = true, bool shadow = true);
cv::Size textSize(const std::string& s, int height, bool bold = true);
std::vector<std::string> wrap(const std::string& s, int height, int maxWidth, bool bold = false);

void panel(cv::Mat& img, cv::Rect r, const cv::Scalar& color, double alpha, int radius = 0);
void roundRect(cv::Mat& img, cv::Rect r, int radius, const cv::Scalar& color, int thickness);
void ring(cv::Mat& img, cv::Point c, int r, float frac, const cv::Scalar& color, int thickness);
void star(cv::Mat& img, cv::Point2f c, float r, float angle, const cv::Scalar& color, int thickness = -1);
void heart(cv::Mat& img, cv::Point c, int size, const cv::Scalar& color);
// fn-in çəkdiyi hər şeyi alpha şəffaflığı ilə şəklin üstünə qoy
void translucent(cv::Mat& img, double alpha, const std::function<void(cv::Mat&)>& fn);

// Əl ilə "basılan" düymə: əl düymənin üzərində hold saniyə qalmalıdır.
// Basılandan sonra əl çəkilməyincə yenidən basılmır.
struct HoverButton {
    cv::Rect rect;
    float progress = 0;  // 0..1
    bool armed = true;
    bool hovered = false;
    // requireUp: true = yalnız qaldırılmış əl (Hand::up), false = sallanmayan əl (Hand::active)
    bool update(const Input& in, float dt, float hold, bool requireUp = true);
};
void button(cv::Mat& img, const HoverButton& b, const std::string& label, const cv::Scalar& accent,
            int fontPx = 0, const std::string& sub = "");

struct HudItem {
    std::string text;
    cv::Scalar color;
};
int hudHeight(const cv::Mat& img);
void hud(cv::Mat& img, const std::vector<HudItem>& items);  // üst panel

// Partlayış hissəcikləri və uçan yazılar
class Effects {
public:
    void setScale(float s) { scale_ = s; }
    void burst(cv::Point2f p, const cv::Scalar& color, int n, float speed = 1.f);
    void popup(cv::Point2f p, const std::string& s, const cv::Scalar& color, int height = 0);
    void update(float dt);
    void draw(cv::Mat& img) const;
    void clear();

private:
    struct Particle {
        cv::Point2f p, v;
        cv::Scalar color;
        float life, maxLife, size;
    };
    struct FloatText {
        cv::Point2f p;
        std::string text;
        cv::Scalar color;
        float life;
        int height;
    };
    std::vector<Particle> parts_;
    std::vector<FloatText> texts_;
    float scale_ = 1.f;
};

}  // namespace ra::ui
