#pragma once
// "Necə oynanır?" animasiyaları: hərəkəti göstərən çöp adam, açar kadrlar arasında hamar keçidlə.
// Oyunlar Game::drawDemo-da bir Anim qurur və demo::panel ilə çəkir; top, taxta, divar kimi
// rekvizitlər fiqurun nöqtələrinə (Joints) görə ayrıca çəkilir.
#include "games/game.hpp"

#include <opencv2/imgproc.hpp>

#include <functional>

namespace ra::demo {

// Bucaqlar dərəcə ilə: 90 = yuxarı, 0 = ekranda sağa, -90 = aşağı.
// "Sol" = ekranın solundakı qol/ayaq (güzgü görüntüsündə oyunçunun öz solu).
struct Figure {
    float arms[4] = {-100, -95, -80, -85};  // sol çiyin→dirsək, sol dirsək→bilək, sağ çiyin→dirsək, sağ dirsək→bilək
    float legs[4] = {-95, -92, -85, -88};   // sol omba→diz, sol diz→topuq, sağ ...
    float thigh[2] = {1, 1};                // bud uzunluğu əmsalı (diz irəli qalxanda qısa görünür)
    float drop = 0;                         // ombanın enməsi (çömbəlmə), u vahidi
    float x = 0, y = 0;                     // bütün bədənin yerdəyişməsi; y < 0 = havada (u vahidi)
};

// Fiqurun çəkilmiş nöqtələri (rekvizitlər üçün)
struct Joints {
    cv::Point2f ground, head, neck, pelvis, hand[2], elbow[2], knee[2], foot[2];
    float headR = 0, u = 0;
};

// Açar kadrlar: hər kadr `hold` saniyə dayanır, sonra `move` saniyədə növbətiyə keçir (dövri)
class Anim {
public:
    Anim& key(const Figure& f, float move = 0.5f, float hold = 0.15f) {
        keys_.push_back({f, hold, move});
        return *this;
    }
    float duration() const {
        float d = 0;
        for (const auto& k : keys_) d += k.hold + k.move;
        return d;
    }
    Figure at(float t) const;

private:
    struct Key {
        Figure f;
        float hold, move;
    };
    std::vector<Key> keys_;
};

Figure lerp(const Figure& a, const Figure& b, float t);

// Fiqurun nöqtələri (çəkmədən); ground — yer xəttinin ortası, u — ölçü vahidi (bədən ~5u hündürlükdədir)
Joints joints(cv::Point2f ground, float u, const Figure& f);
// Fiquru çək və nöqtələrini qaytar
Joints draw(cv::Mat& img, cv::Point2f ground, float u, const Figure& f, const cv::Scalar& armCol,
            const cv::Scalar& legCol, int th);

using Props = std::function<void(cv::Mat&, const Joints&, float)>;

// Panel: başlıq, animasiya, izah sətirləri. back — fiqurdan ƏVVƏL çəkilən (arxa plan) rekvizitlər,
// front — fiqurdan sonra. armCol/legCol: hərəkət edən əzaları rəngləmək üçün.
void panel(cv::Mat& img, cv::Rect r, const Anim& a, float t, const cv::Scalar& accent, const std::string& title,
           const std::vector<std::string>& lines, const cv::Scalar& armCol, const cv::Scalar& legCol,
           const Props& front = {}, const Props& back = {});

// Hazır fiqurlar
inline Figure stand() { return Figure{}; }
inline Figure withArms(Figure f, float lu, float lf, float ru, float rf) {
    f.arms[0] = lu; f.arms[1] = lf; f.arms[2] = ru; f.arms[3] = rf;
    return f;
}
inline Figure withLegs(Figure f, float lt, float ls, float rt, float rs) {
    f.legs[0] = lt; f.legs[1] = ls; f.legs[2] = rt; f.legs[3] = rs;
    return f;
}

}  // namespace ra::demo
