import cv2
import mediapipe as mp
from mediapipe.tasks.python import BaseOptions
from mediapipe.tasks.python import vision
import numpy as np
import os
import random
import time
import math

# Poza modeli (MediaPipe Tasks API). Fayl oyun.py ilə eyni qovluqda olmalıdır.
MODEL_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "pose_landmarker_lite.task")



CAM_W, CAM_H = 1280, 720       # Ekran çözünürlüyü
INFER_W, INFER_H = 480, 270    # AI analizi üçün kiçildilmiş ölçü (yüksək FPS)
ROUND_TIME = 45.0              # Bir raundun müddəti (saniyə)
SMOOTH_ALPHA = 0.55            # Kursor yumşaltma əmsalı (0.1 yavaş, 0.9 kəskin)


class Target:
    def __init__(self, w, h):
        r = random.random()
        if r < 0.18:
            self.kind = "bomb"
            self.radius = 40
            self.max_life = 2.4
            self.color = (45, 45, 235)      # Qırmızı (BGR)
            self.points = -20
        elif r < 0.35:
            self.kind = "gold"
            self.radius = 32
            self.max_life = 1.7
            self.color = (0, 215, 255)      # Qızılı
            self.points = 30
        else:
            self.kind = "normal"
            self.radius = 44
            self.max_life = 2.6
            self.color = (90, 230, 60)      # Yaşıl
            self.points = 10

        self.life = self.max_life
        self.x = random.randint(int(w * 0.14), int(w * 0.86))
        self.y = random.randint(int(h * 0.20), int(h * 0.78))

    def update(self, dt):
        self.life -= dt
        return self.life > 0

    def draw(self, img):
        ratio = max(0.0, self.life / self.max_life)
        # Xarici vaxt halqası
        outer_r = int(self.radius * (1.0 + 0.35 * ratio))
        cv2.circle(img, (self.x, self.y), outer_r, self.color, 2, cv2.LINE_AA)
        # Əsas dairə
        cv2.circle(img, (self.x, self.y), self.radius, self.color, -1, cv2.LINE_AA)
        cv2.circle(img, (self.x, self.y), self.radius, (255, 255, 255), 3, cv2.LINE_AA)

        label = "X" if self.kind == "bomb" else f"+{self.points}"
        text_size = cv2.getTextSize(label, cv2.FONT_HERSHEY_SIMPLEX, 0.75, 2)[0]
        tx = self.x - text_size[0] // 2
        ty = self.y + text_size[1] // 2
        cv2.putText(img, label, (tx, ty), cv2.FONT_HERSHEY_SIMPLEX, 0.75, (20, 20, 20), 2, cv2.LINE_AA)


class Particle:
    def __init__(self, x, y, color):
        angle = random.uniform(0, 2 * math.pi)
        speed = random.uniform(120, 380)
        self.x, self.y = float(x), float(y)
        self.vx = math.cos(angle) * speed
        self.vy = math.sin(angle) * speed
        self.color = color
        self.life = random.uniform(0.25, 0.5)
        self.max_life = self.life

    def update(self, dt):
        self.x += self.vx * dt
        self.y += self.vy * dt
        self.vy += 400 * dt  # Yüngül cazibə
        self.life -= dt
        return self.life > 0

    def draw(self, img):
        r = max(2, int(8 * (self.life / self.max_life)))
        cv2.circle(img, (int(self.x), int(self.y)), r, self.color, -1, cv2.LINE_AA)


class FloatingText:
    def __init__(self, x, y, text, color):
        self.x, self.y = float(x), float(y)
        self.text = text
        self.color = color
        self.life = 0.75

    def update(self, dt):
        self.y -= 70 * dt
        self.life -= dt
        return self.life > 0

    def draw(self, img):
        cv2.putText(
            img, self.text, (int(self.x) - 25, int(self.y)),
            cv2.FONT_HERSHEY_DUPLEX, 0.95, self.color, 2, cv2.LINE_AA
        )


def draw_panel(img, x1, y1, x2, y2, alpha=0.55):
    overlay = img.copy()
    cv2.rectangle(overlay, (x1, y1), (x2, y2), (18, 22, 30), -1)
    cv2.addWeighted(overlay, alpha, img, 1 - alpha, 0, img)


def vis(lm):
    # Tasks API-də visibility bəzən None ola bilər
    return lm.visibility if lm.visibility is not None else 0.0


def get_hand_point(landmarks, wrist_idx, index_idx, w, h):
    w_lm = landmarks[wrist_idx]
    i_lm = landmarks[index_idx]
    if vis(w_lm) < 0.5:
        return None
    if vis(i_lm) >= 0.4:
        nx = (w_lm.x + i_lm.x) * 0.5
        ny = (w_lm.y + i_lm.y) * 0.5
    else:
        nx, ny = w_lm.x, w_lm.y
    return np.array([nx * w, ny * h], dtype=np.float32)


def open_camera():
    # 0 nömrəli kamera yoxdursa (məs. USB kamera qopub başqa nömrə alıb), işləyən ilkini tap
    for idx in range(10):
        cap = cv2.VideoCapture(idx)
        if cap.isOpened() and cap.read()[0]:
            return cap
        cap.release()
    return None


def main():
    cap = open_camera()
    if cap is None:
        print("Xeta: Kamera acilmadi.")
        return

    cap.set(cv2.CAP_PROP_FRAME_WIDTH, CAM_W)
    cap.set(cv2.CAP_PROP_FRAME_HEIGHT, CAM_H)
    cap.set(cv2.CAP_PROP_FPS, 60)

    if not os.path.exists(MODEL_PATH):
        print(f"Xeta: Model fayli tapilmadi: {MODEL_PATH}")
        cap.release()
        return

    options = vision.PoseLandmarkerOptions(
        base_options=BaseOptions(model_asset_path=MODEL_PATH),  # Lite model - maksimum sürət
        running_mode=vision.RunningMode.VIDEO,
        num_poses=1,
        min_pose_detection_confidence=0.5,
        min_pose_presence_confidence=0.5,
        min_tracking_confidence=0.5,
    )
    pose = vision.PoseLandmarker.create_from_options(options)
    t0 = time.time()
    last_ts_ms = -1

    win_name = "Reflex Arena - MVP"
    cv2.namedWindow(win_name, cv2.WINDOW_NORMAL)

    state = "MENU"   # MENU | PLAYING | GAME_OVER
    score = 0
    high_score = 0
    combo = 1
    time_left = ROUND_TIME
    spawn_timer = 0.0
    hold_start_timer = 0.0
    fullscreen = False

    targets = []
    particles = []
    texts = []
    smooth_hands = {"L": None, "R": None}
    trails = {"L": [], "R": []}

    prev_t = time.time()
    fps = 0.0

    while True:
        ok, frame = cap.read()
        if not ok:
            break

        now = time.time()
        dt = min(0.1, now - prev_t)
        prev_t = now
        fps = 0.9 * fps + 0.1 * (1.0 / max(dt, 1e-5))

        # Güzgü effekti (sağa gedəndə ekranda sağa getsin)
        frame = cv2.flip(frame, 1)
        h, w = frame.shape[:2]

        # AI analizini kiçik kadrda et
        small = cv2.resize(frame, (INFER_W, INFER_H))
        rgb = cv2.cvtColor(small, cv2.COLOR_BGR2RGB)
        mp_img = mp.Image(image_format=mp.ImageFormat.SRGB, data=rgb)
        ts_ms = max(last_ts_ms + 1, int((now - t0) * 1000))  # Vaxt damğası artan olmalıdır
        last_ts_ms = ts_ms
        res = pose.detect_for_video(mp_img, ts_ms)

        active_hands = []
        hands_raised = False

        if res.pose_landmarks:
            lm = res.pose_landmarks[0]
            raw_l = get_hand_point(lm, 15, 19, w, h)
            raw_r = get_hand_point(lm, 16, 20, w, h)

            for key, raw in [("L", raw_l), ("R", raw_r)]:
                if raw is not None:
                    if smooth_hands[key] is None:
                        smooth_hands[key] = raw
                    else:
                        smooth_hands[key] = SMOOTH_ALPHA * raw + (1 - SMOOTH_ALPHA) * smooth_hands[key]
                    pt = (int(smooth_hands[key][0]), int(smooth_hands[key][1]))
                    active_hands.append(pt)
                    trails[key].append(pt)
                    if len(trails[key]) > 8:
                        trails[key].pop(0)
                else:
                    smooth_hands[key] = None
                    trails[key].clear()

            # İki əl çiyinlərdən yuxarıdadırmı? (Pultsuz start jesti)
            l_sh, r_sh = lm[11], lm[12]
            l_wr, r_wr = lm[15], lm[16]
            if (vis(l_wr) > 0.5 and vis(r_wr) > 0.5 and
                    l_wr.y < l_sh.y - 0.08 and r_wr.y < r_sh.y - 0.08):
                hands_raised = True

        # --- Oyun məntiqi ---
        if state in ("MENU", "GAME_OVER"):
            if hands_raised:
                hold_start_timer += dt
                if hold_start_timer >= 1.0:
                    state = "PLAYING"
                    score = 0
                    combo = 1
                    time_left = ROUND_TIME
                    targets.clear()
                    particles.clear()
                    texts.clear()
                    hold_start_timer = 0.0
            else:
                hold_start_timer = max(0.0, hold_start_timer - dt * 2.0)

        elif state == "PLAYING":
            time_left -= dt
            if time_left <= 0:
                time_left = 0
                high_score = max(high_score, score)
                state = "GAME_OVER"

            # Hədəf yaratma (vaxt azaldıqca sürətlənir)
            spawn_interval = max(0.45, 1.05 - (ROUND_TIME - time_left) * 0.012)
            spawn_timer -= dt
            if spawn_timer <= 0 and len(targets) < 5:
                targets.append(Target(w, h))
                spawn_timer = spawn_interval

            # Toqquşma yoxlanışı
            remaining_targets = []
            for t in targets:
                hit = False
                for hx, hy in active_hands:
                    dist = math.hypot(hx - t.x, hy - t.y)
                    if dist <= t.radius + 26:
                        hit = True
                        if t.kind == "bomb":
                            score = max(0, score + t.points)
                            combo = 1
                            texts.append(FloatingText(t.x, t.y, "-20", (60, 60, 255)))
                        else:
                            gained = t.points * min(combo, 5)
                            score += gained
                            combo += 1
                            texts.append(FloatingText(t.x, t.y, f"+{gained}", t.color))

                        for _ in range(14):
                            particles.append(Particle(t.x, t.y, t.color))
                        break

                if not hit and t.update(dt):
                    remaining_targets.append(t)
            targets = remaining_targets

        # Effektləri yenilə və çək
        for t in targets:
            t.draw(frame)

        particles = [p for p in particles if p.update(dt)]
        for p in particles:
            p.draw(frame)

        texts = [tx for tx in texts if tx.update(dt)]
        for tx in texts:
            tx.draw(frame)

        # Əl kursorları və hərəkət izi
        for key, color in [("L", (255, 190, 0)), ("R", (255, 90, 200))]:
            pts = trails[key]
            for i in range(1, len(pts)):
                cv2.line(frame, pts[i - 1], pts[i], color, i + 2, cv2.LINE_AA)
            if pts:
                cv2.circle(frame, pts[-1], 24, color, 4, cv2.LINE_AA)
                cv2.circle(frame, pts[-1], 8, (255, 255, 255), -1, cv2.LINE_AA)

        # --- Üst HUD paneli ---
        draw_panel(frame, 0, 0, w, 72, alpha=0.6)
        cv2.putText(frame, f"XAL: {score}", (28, 48), cv2.FONT_HERSHEY_DUPLEX, 1.1, (255, 255, 255), 2, cv2.LINE_AA)
        cv2.putText(frame, f"KOMBO: x{min(combo, 5)}", (w // 2 - 220, 48), cv2.FONT_HERSHEY_DUPLEX, 0.95, (0, 220, 255), 2, cv2.LINE_AA)
        cv2.putText(frame, f"VAXT: {int(math.ceil(time_left))}s", (w // 2 + 80, 48), cv2.FONT_HERSHEY_DUPLEX, 1.1, (100, 255, 120), 2, cv2.LINE_AA)
        cv2.putText(frame, f"FPS: {int(fps)}", (w - 145, 45), cv2.FONT_HERSHEY_SIMPLEX, 0.75, (180, 180, 180), 2, cv2.LINE_AA)

        # --- Menyu / Oyun sonu ekranı ---
        if state in ("MENU", "GAME_OVER"):
            draw_panel(frame, w // 2 - 340, h // 2 - 130, w // 2 + 340, h // 2 + 130, alpha=0.72)
            title = "REFLEX ARENA" if state == "MENU" else f"OYUN BITDI!  XAL: {score}"
            sub = "BASLAMAQ UCUN IKI ELINI YUXARI QALDIR" if state == "MENU" else f"REKORD: {high_score}  |  YENIDEN BASLAMAQ UCUN ELLERINI QALDIR"

            cv2.putText(frame, title, (w // 2 - 210, h // 2 - 45), cv2.FONT_HERSHEY_DUPLEX, 1.3, (255, 255, 255), 3, cv2.LINE_AA)
            cv2.putText(frame, sub, (w // 2 - 310, h // 2 + 15), cv2.FONT_HERSHEY_SIMPLEX, 0.68, (0, 220, 255), 2, cv2.LINE_AA)

            # Yüklənmə zolağı (əlləri 1 saniyə yuxarıda saxlayanda dolur)
            bar_w = int(420 * min(1.0, hold_start_timer / 1.0))
            cv2.rectangle(frame, (w // 2 - 210, h // 2 + 55), (w // 2 + 210, h // 2 + 82), (80, 80, 80), 2)
            if bar_w > 0:
                cv2.rectangle(frame, (w // 2 - 208, h // 2 + 57), (w // 2 - 208 + bar_w, h // 2 + 80), (80, 240, 100), -1)

        cv2.imshow(win_name, frame)

        key = cv2.waitKey(1) & 0xFF
        if key in (ord("q"), 27):
            break
        elif key == ord("f"):
            fullscreen = not fullscreen
            prop = cv2.WINDOW_FULLSCREEN if fullscreen else cv2.WINDOW_NORMAL
            cv2.setWindowProperty(win_name, cv2.WND_PROP_FULLSCREEN, prop)

    pose.close()
    cap.release()
    cv2.destroyAllWindows()


if __name__ == "__main__":
    main()