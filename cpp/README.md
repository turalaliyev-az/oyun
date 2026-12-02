# Reflex Arena (C++)

Kamera ilə bədən hərəkətləri üzərindən oynanan mini oyunlar toplusu. Mediapipe əvəzinə
OpenCV DNN + RTMPose modeli istifadə olunur.

## Oyunlar

Menyuda üç bölmə var: **Hərəkət oyunları**, **İdman** və **Oyun nəzəriyyəsi**. Rəqəmlər hər bölmədə ayrıca sayılır.

| Bölmə | Oyun | Qısa qayda |
|---|------|------------|
| Hərəkət | Refleks Arenası | 45 saniyə: hədəflərə əl ilə toxun, bombalardan qaç, kombo yığ |
| Hərəkət | Meteor Yağışı | Başını və gövdəni meteorlardan qoru, əllərinlə ulduz topla, 3 can |
| Hərəkət | Kristal Kəsici | 60 saniyə: atılan kristalları sürətli əl hərəkəti ilə kəs, bombaya toxunma |
| Hərəkət | Poza Ustası | 60 saniyə: göstərilən qol pozasını təkrarla və 0.6 saniyə saxla |
| Nəzəriyyə | Məhbus Dilemması | 4 rəqib, hər birinin gizli strategiyası var (Tit-for-Tat, Grim Trigger, Pavlov...). Hər raundda əməkdaşlıq və ya xəyanət seç; raund sayı bilinmir |
| Nəzəriyyə | Daş-Qayçı-Kağız | 15 raund, seçim bədən pozası ilə. AI vərdişlərini öyrənib istismar edir; ən yaxşı müdafiə — Nash tarazlığı (hər seçim 1/3) |
| Nəzəriyyə | Nim | 3 oyun, AI getdikcə güclənir. Bir sıradan daş götür, sonuncunu götürən qazanır; strategiya ikilik XOR-dadır |
| İdman | Top saxla | Topu başla, əllə, dizlə və ayaqla havada saxla; 3 top (can), 40 xaldan sonra ikinci top |
| İdman | Məşqçi | Çömbəlmə (10), ulduz tullanması (12), diz qaldırma (16) — hər birinin vaxtı var, təkrarlar avtomatik sayılır |
| İdman | Divardan keç | 12 divar: bədənini boşluğun formasına sal, boşluq bəzən yandadır; sarı kontur hara durmalı olduğunu göstərir |
| İdman | Qapıçı | 20 zərbə: topu əllə, başla və ya gövdə ilə tut (uçuşun sonunda toxunmaq da sayılır); zərbələr əlin çatdığı yerə gedir, uzaq künclər əlavə xal verir |
| İdman | Balans | Qarşında taxta peyda olur — əllərini sarı tutacaqlara qoyub tut. Taxtanı əyərək üstündəki topu saxla; yandan uçan quşlardan taxtanı qaldırıb-endirərək, yuxarıdan düşən daşlardan topu yana yuvarlayaraq qoru. Taxtanı buraxsan və ya top düşsə, can gedir |

Oyun nəzəriyyəsi oyunlarının sonunda nəticə ekranı öyrənilən dərsi izah edir.

Rekordlar `build/rekordlar.txt` faylında saxlanır.

## Yığmaq və işə salmaq

Tələblər: CMake 3.16+, C++17 kompilyatoru, **OpenCV 4.8+** (`dnn`, `videoio`, `highgui`;
`freetype` modulu varsa Azərbaycan hərfləri düzgün görünür). Ubuntu-nun OpenCV 4.6-sı modeli
aça bilmir, ona görə `/usr/local`-dakı 4.10 istifadə olunur.

```bash
cmake -S . -B build -G Ninja
cmake --build build
./build/reflex_arena              # əlavə: --camera 1  --fullscreen  --model yol.onnx
./build/reflex_arena --bench 300  # 300 kadr: performans statistikası çap olunur, sonra çıxır
```

## Performans

- Kamera **60 FPS** istənilir (dəstəklənməsə 30-a düşür, logda görünür). AI təhlili özünü tənzimləyir:
  AI kadr dövrünün yarısından çoxunu yeyirsə hər 2–4-cü kadrda işləyir, tezdirsə hər kadrda.
  Atlanan kadrda əvvəlki poza istifadə olunur; One Euro filtri boşluğu nəzərə alır. HUD-da
  `AI ... Hz / ... ms` göstərilir.
- `--backend cpu|opencl|opencl_fp16` — default `cpu`. İstənilən backend işləməzsə avtomatik CPU-ya qayıdır.
  Ölçülmüş dəyərlər (RTMPose-s, RTX 4050 + i5-13450HX): **CPU/TBB ~14–19 ms, OpenCL ~100 ms**.
  OpenCV-nin ocl4dnn-ü bu model üçün CPU-dan xeyli yavaşdır; OpenCL-i yalnız `--bench` ilə
  ölçüb istifadə etməyə dəyər.
- `--threads N` — AI üçün thread sayı (default: OpenCV avtomatik; TBB istifadə olunur).
- `--bench N` — N kadr üçün dövrə FPS-i və AI vaxtını (ort/min/max) çap edir; kamera yoxdursa
  sintetik kadrlarla yalnız AI ötürücülüyünü ölçür.

Oyunçu kameradan 1.5–2 metr aralı durmalıdır ki, çiyinləri və qolları görünsün. İdman oyunlarında
(xüsusilə Məşqçi və Divardan keç) ayaqlar da görünməlidir — 2.5–3 metr.

## Daşınan istifadə (heç bir yığım olmadan)

Hazır paketlər [GitHub Actions](.github/workflows/build.yml) ilə yığılır (artifact kimi yüklənir):

- **Linux:** `ReflexArena-x86_64.AppImage` — tək fayl, Ubuntu 20.04+ / Debian 11+ / Fedora 32+
  üzərində işləyir. `chmod +x` verib ikicliklə işlət. FUSE olmayan sistemlərdə:
  `APPIMAGE_EXTRACT_AND_RUN=1 ./ReflexArena-x86_64.AppImage`. Lokal yığmaq: `packaging/build_appimage.sh`
  (Docker tələb olunur).
- **Windows:** `ReflexArena-Windows-x64.zip` — aç, `reflex_arena.exe` işlət (OpenCV DLL-ləri, model və
  şrift paket içindədir).
- **macOS:** `ReflexArena-macOS.zip` — eyni qaydada.
- Rekordlar yazıla bilən qovluqda saxlanır: portativ qovluq yazıla bilirsə orada, yoxsa
  `~/.reflex_arena/rekordlar.txt` (AppImage içi read-only olduğu üçün).

Zəif kompüterlər üçün: `--lite` (640×360 + 4 thread) və ya `--res 640x360`; FPS aşağı qalarsa
çözünürlük avtomatik düşür.

## İdarəetmə

- **Menyu:** əlini qaldırıb oyun kartının üzərində 1.2 saniyə saxla, və ya `1`–`5` (cari bölmədəki oyun).
  Bölməni dəyişmək üçün digər bölmənin adının üzərində əlini saxla və ya `Tab` bas
- **Oyunda:** `Esc` / `M` — menyuya qayıt, `P` — fasilə. Kadrdan çıxanda (oyunçu görünməyəndə) oyun özü
  dayanır: vaxt getmir, can itmir; qayıdanda davam edir
- **Daş-Qayçı-Kağız pozaları:** Daş — əllər sinə qarşısında birlikdə, Kağız — hər iki əl başdan yuxarı,
  Qayçı — qollar yana açılmış. Klaviatura ilə: `1` / `2` / `3`
- **Məhbus Dilemması:** düymə üzərində əl saxla, və ya `1` (əməkdaşlıq) / `2` (xəyanət)
- **Nim:** daşın üzərində əlini saxla — o daş və sağındakıların hamısı götürülür
- **Nəticə ekranı:** "Yenidən" / "Menyu" düymələri (əl ilə), `R` — yenidən, `M` / `Esc` — menyu
- **Hər yerdə:** `F` — tam ekran, `S` — skeleti göstər/gizlət, `Q` — çıxış

## Quruluş

```
src/main.cpp          kamera, menyu, geri sayım, nəticə ekranı, rekordlar
src/pose.cpp/.hpp     RTMPose (ONNX) + OpenCV DNN, oyunçunun izlənməsi, One Euro filtri
src/input.hpp         pozadan əllərə/sürətə çevirmə, atlanan AI kadrları üçün proqnoz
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
