# Reflex Arena

Kamera qarşısında bədən hərəkətləri ilə oynanan oyunlar. Kursor yoxdur — əllərin, başın və
qolların özü idarəetmədir.

| Versiya | Qovluq | Oyunlar | Poza modeli |
|---------|--------|---------|-------------|
| Python | `oyun.py` | Refleks Arenası | MediaPipe Pose Landmarker |
| C++ | [`cpp/`](cpp/README.md) | Hərəkət: Refleks Arenası, Meteor Yağışı, Kristal Kəsici, Poza Ustası. İdman: Top saxla, Məşqçi, Divardan keç, Qapıçı, Balans. Oyun nəzəriyyəsi: Məhbus Dilemması, Daş-Qayçı-Kağız, Nim | RTMPose-s + OpenCV DNN |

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
Hazır paketlər (Linux AppImage, Windows zip, macOS) GitHub Actions ilə yığılır —
bax: [.github/workflows/build.yml](.github/workflows/build.yml).

## Modellər

- `pose_landmarker_lite.task` — [MediaPipe Pose Landmarker](https://ai.google.dev/edge/mediapipe/solutions/vision/pose_landmarker) (Google, Apache-2.0)
- `cpp/models/rtmpose-s.onnx` — [RTMPose-s](https://github.com/open-mmlab/mmpose/tree/main/projects/rtmpose) (OpenMMLab, Apache-2.0)
