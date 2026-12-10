# Reflex Arena

Kamera qarşısında bədən hərəkətləri ilə oynanan oyunlar. Kursor yoxdur — əllərin, başın və
qolların özü idarəetmədir.

| Versiya | Qovluq | Oyunlar | Poza modeli |
|---------|--------|---------|-------------|
| Python | `oyun.py` | Refleks Arenası | MediaPipe Pose Landmarker |
| C++ | [`cpp/`](cpp/README.md) | Hərəkət: Refleks Arenası, Meteor Yağışı, Kristal Kəsici, Poza Ustası, Balon Patlatma, Köstəbək Vurma, Yaddaş Ustası, Ritm Arenası. İdman oyunları: Top saxla, Divardan keç, Qapıçı, Balans, Boks Çuvalı, Basketbol, Cərimə Zərbəsi, Rəqs Meydanı. İdmançılar üçün (ölçmə testləri): Məşqçi, Reaksiya testi, Tullanma, Çeviklik, Sürət, Tarazlıq testi, Push-up Sayğacı, Plank Taymeri, Əyilmə Testi. Oyun nəzəriyyəsi: Məhbus Dilemması, Daş-Qayçı-Kağız, Nim, Ultimatum Oyunu, Qəpik Atma, Monty Hall, İctimai Sərvət | RTMPose-s + OpenCV DNN |

## Hazır proqramı yüklə

[Releases](https://github.com/turalaliyev-az/oyun/releases/latest) səhifəsindən:

- **Windows 10/11:** `ReflexArena-Windows-x64.zip` — açın və `reflex_arena.exe`-ni işə salın
  (SmartScreen xəbərdarlıq etsə: "Ətraflı məlumat" → "Hər halda işə sal"). Ətraflı: zip-in içindəki `OXU.txt`.
- **Linux:** `ReflexArena-x86_64.AppImage` — `chmod +x ReflexArena-x86_64.AppImage` və işə salın.
- **macOS:** `ReflexArena-macOS.zip` — açın və `reflex_arena`nı işə salın. İlk dəfə "naməlum tərtibatçı"
  xəbərdarlığı çıxarsa: fayla sağ klik → **Aç**, və ya terminalda `xattr -d com.apple.quarantine reflex_arena`.

Yalnız veb-kamera lazımdır, başqa heç nə quraşdırmaq lazım deyil.

## Python versiyası

```bash
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt
.venv/bin/python oyun.py
```

Wayland-da pəncərə açılmasa: `QT_QPA_PLATFORM=xcb .venv/bin/python oyun.py`.
Başlamaq üçün iki əlini çiyinlərindən yuxarı qaldırıb 1 saniyə saxla. `F` — tam ekran, `Q` / `Esc` — çıxış.

## C++ versiyası

Yığmaq, işə salmaq və idarəetmə: [cpp/README.md](cpp/README.md). Performans bayraqları:
`--backend cpu|opencl|opencl_fp16`, `--threads N`, `--bench N`, `--res`, `--lite` — ətraflı: [cpp/README.md](cpp/README.md).

Yenilik: `C` — animasiyalı xarakter seçimi (6 xarakter), `V` — görünüş rejimi. Default **Arena**:
kamera qarşısında özünü görmək lazım deyil — oyunçu virtual meydanda seçdiyi xarakter kimi görünür;
kadrdan çıxanda müvəqqəti kamera açılır.
Hazır paketlər (Linux AppImage, Windows zip, macOS) GitHub Actions ilə yığılır —
bax: [.github/workflows/build.yml](.github/workflows/build.yml).

## Modellər

- `pose_landmarker_lite.task` — [MediaPipe Pose Landmarker](https://ai.google.dev/edge/mediapipe/solutions/vision/pose_landmarker) (Google, Apache-2.0)
- `cpp/models/rtmpose-s.onnx` — [RTMPose-s](https://github.com/open-mmlab/mmpose/tree/main/projects/rtmpose) (OpenMMLab, Apache-2.0)

Lisenziyalar: kod — [MIT](LICENSE), RTMPose modeli — Apache-2.0 (`cpp/models/LICENSE.txt`),
şriftlər — DejaVu (`cpp/fonts/LICENSE.txt`).
