#pragma once
// Bütün oyunların ümumi interfeysi. Yeni oyun əlavə etmək üçün bu sinifdən törət
// və main.cpp-də games_ siyahısına əlavə et.
#include "common.hpp"
#include "ui.hpp"

#include <memory>

namespace ra {

class Game {
public:
    virtual ~Game() = default;

    virtual const char* id() const = 0;           // rekord faylında açar (ASCII)
    virtual std::string title() const = 0;        // menyuda görünən ad
    virtual std::string hint() const = 0;         // qısa qaydalar
    virtual cv::Scalar accent() const = 0;        // kartın rəngi
    virtual void drawIcon(cv::Mat& img, cv::Point c, int r) const = 0;

    virtual void reset(cv::Size screen) = 0;
    virtual void update(float dt, const Input& in) = 0;
    virtual void draw(cv::Mat& img, const Input& in) = 0;  // oyun obyektləri + üst panel
    virtual bool finished() const = 0;
    virtual int score() const = 0;

    // true: oyun əl kursorlarını özü çəkir (məs. kəsici bıçaq izi)
    virtual bool drawsOwnCursors() const { return false; }
};

std::unique_ptr<Game> makeReflexGame();
std::unique_ptr<Game> makeMeteorGame();
std::unique_ptr<Game> makeSlicerGame();
std::unique_ptr<Game> makePoseGame();

}  // namespace ra
