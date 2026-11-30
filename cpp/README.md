# Reflex Arena (C++)

Kamera ilə bədən hərəkətləri üzərindən oynanan mini oyunlar toplusu. Mediapipe əvəzinə
OpenCV DNN + RTMPose modeli istifadə olunur.

## Oyunlar

| # | Oyun | Qısa qayda |
|---|------|------------|
| 1 | Refleks Arenası | 45 saniyə: hədəflərə əl ilə toxun, bombalardan qaç, kombo yığ |
| 2 | Meteor Yağışı | Başını və gövdəni meteorlardan qoru, əllərinlə ulduz topla, 3 can |
| 3 | Kristal Kəsici | 60 saniyə: atılan kristalları sürətli əl hərəkəti ilə kəs, bombaya toxunma |
| 4 | Poza Ustası | 60 saniyə: göstərilən qol pozasını təkrarla və 0.6 saniyə saxla |

Rekordlar `build/rekordlar.txt` faylında saxlanır.

## Yığmaq və işə salmaq

Tələblər: CMake 3.16+, C++17 kompilyatoru, **OpenCV 4.8+** (`dnn`, `videoio`, `highgui`;
`freetype` modulu varsa Azərbaycan hərfləri düzgün görünür). Ubuntu-nun OpenCV 4.6-sı modeli
aça bilmir, ona görə `/usr/local`-dakı 4.10 istifadə olunur.

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/reflex_arena              # əlavə: --camera 1  --fullscreen  --model yol.onnx
```

Oyunçu kameradan 1.5–2 metr aralı durmalıdır ki, çiyinləri və qolları görünsün.

## İdarəetmə

- **Menyu:** əlini qaldırıb oyun kartının üzərində 1.2 saniyə saxla, və ya `1`–`4` düymələri
- **Oyunda:** `Esc` / `M` — menyuya qayıt
- **Nəticə ekranı:** "Yenidən" / "Menyu" düymələri (əl ilə), `R` — yenidən, `M` / `Esc` — menyu
- **Hər yerdə:** `F` — tam ekran, `S` — skeleti göstər/gizlət, `Q` — çıxış

## Quruluş

```
src/main.cpp          kamera, menyu, geri sayım, nəticə ekranı, rekordlar
src/pose.cpp/.hpp     RTMPose (ONNX) + OpenCV DNN, oyunçunun izlənməsi, One Euro filtri
src/ui.cpp/.hpp       mətn (FreeType), panellər, hissəcik effektləri
src/games/game.hpp    bütün oyunların ümumi interfeysi
src/games/*.cpp       hər oyun ayrıca faylda
models/rtmpose-s.onnx bədən pozası modeli
```

**Yeni oyun əlavə etmək:** `src/games/` içində `Game` sinifindən törəyən yeni fayl yaz,
`makeXxxGame()` funksiyasını `game.hpp`-də elan et, `main.cpp`-də `games_` siyahısına və
`CMakeLists.txt`-də mənbə fayllarına əlavə et. Menyu kartı avtomatik yaranır.

## Model

`models/rtmpose-s.onnx` — RTMPose-s (body7, 256×192), OpenMMLab, Apache-2.0 lisenziyası.
Mənbə: <https://download.openmmlab.com/mmpose/v1/projects/rtmposev1/onnx_sdk/rtmpose-s_simcc-body7_pt-body7_420e-256x192-acd4a1ef_20230504.zip>
(arxivdəki `end2end.onnx` faylı).
