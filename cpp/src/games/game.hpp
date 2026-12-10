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
    // Kateqoriya: 0 = hərəkət oyunları, 1 = oyun nəzəriyyəsi, 2 = idman oyunları, 3 = idmançılar üçün
    virtual int category() const { return 0; }
    // Nəticənin adı və göstərilməsi (ölçmə testləri üçün: "Hündürlük" / "42 sm", "Orta vaxt" / "312 ms").
    // score() həmişə "böyük = yaxşı" olmalıdır, çünki rekord ən böyük dəyərdir.
    virtual std::string scoreName() const { return "Xal"; }
    virtual std::string formatScore(int s) const { return std::to_string(s); }
    // "Necə oynanır?" animasiyası: geri sayım ekranında (və bəzi oyunların gözləmə anlarında)
    // hərəkəti göstərən panel. t — animasiya vaxtı (saniyə).
    virtual bool hasDemo() const { return false; }
    virtual void drawDemo(cv::Mat& img, cv::Rect r, float t) const { (void)img; (void)r; (void)t; }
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
// İdmançılar üçün (ölçmə testləri)
std::unique_ptr<Game> makeReactionGame();
std::unique_ptr<Game> makeJumpGame();
std::unique_ptr<Game> makeAgilityGame();
std::unique_ptr<Game> makeSpeedGame();
std::unique_ptr<Game> makeStanceGame();
std::unique_ptr<Game> makePushupGame();
std::unique_ptr<Game> makePlankGame();
std::unique_ptr<Game> makeFlexGame();
// Yeni hərəkət oyunları
std::unique_ptr<Game> makeBalloonGame();
std::unique_ptr<Game> makeMoleGame();
std::unique_ptr<Game> makeMemoryGame();
std::unique_ptr<Game> makeRhythmGame();
// Yeni idman oyunları
std::unique_ptr<Game> makeBoxingGame();
std::unique_ptr<Game> makeBasketGame();
std::unique_ptr<Game> makePenaltyGame();
std::unique_ptr<Game> makeDanceGame();
// Yeni nəzəriyyə oyunları
std::unique_ptr<Game> makeUltimatumGame();
std::unique_ptr<Game> makePenniesGame();
std::unique_ptr<Game> makeMontyGame();
std::unique_ptr<Game> makePublicGoodsGame();

}  // namespace ra
