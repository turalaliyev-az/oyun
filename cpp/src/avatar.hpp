#pragma once
// Avatar: pozadan eklemli çizgi film xarakterin çəkilməsi + virtual arena fonu.
// Oyunçu kamera görüntüsü əvəzinə virtual meydanda seçdiyi xarakter kimi görünür.
#include "common.hpp"

#include <opencv2/imgproc.hpp>

namespace ra::avatar {

// Xarakter stilləri
enum Style { BERRE = 0, MAVI, QIZIL, ROBOT, NINJA, PANDA, STYLE_COUNT };

const char* styleName(int s);

// Oyunçu pozasından xarakter çək. Yalnız görünən əzalar çəkilir; ayaq altına kölgə düşür.
void draw(cv::Mat& img, const Pose& p, int style, float s);

// Xarakter seçim kartı üçün statik önizləmə (sabit poza)
void icon(cv::Mat& img, cv::Point c, int r, int style);

// Virtual arena fonu: gradyan göy + perspektiv zəmin şəbəkəsi + parıltılar.
void arena(cv::Mat& img, const cv::Scalar& accent, float t);

}  // namespace ra::avatar
