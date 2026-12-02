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
    // Kateqoriya: 0 = hərəkət oyunları, 1 = oyun nəzəriyyəsi, 2 = idman
    virtual int category() const { return 0; }
    // Oyun zamanı basılan düymələr (rəqəmlər: seçimlərin klaviatura alternativi)
    virtual void onKey(int key) { (void)key; }
    // Nəticə ekranında göstərilən izah (məs. öyrənilən dərs)
    virtual std::string resultNote() const { return ""; }
};

// Hərəkət oyunları
std::unique_ptr<Game> makeReflexGame();
std::unique_ptr<Game> makeMeteorGame();
std::unique_ptr<Game> makeSlicerGame();
std::unique_ptr<Game> makePoseGame();
// Oyun nəzəriyyəsi
std::unique_ptr<Game> makeDilemmaGame();
std::unique_ptr<Game> makeRpsGame();
std::unique_ptr<Game> makeNimGame();
// İdman
std::unique_ptr<Game> makeKeepyGame();
std::unique_ptr<Game> makeTrainerGame();
std::unique_ptr<Game> makeWallGame();
std::unique_ptr<Game> makeGoalieGame();
std::unique_ptr<Game> makeBalanceGame();

}  // namespace ra
