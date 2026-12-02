#pragma once
// Pozadan oyun girişinə (əllər, sürət, "əl qaldırılıb") çevirmə və atlanan AI kadrları üçün proqnoz.
// Həm main.cpp, həm də testlər istifadə edir.
#include "common.hpp"

namespace ra {

// pose: hazırkı kadrın pozası; dt: əvvəlki kadrdan keçən vaxt. Input-dakı əllər kadrdan kadra
// yenilənir (əvvəlki mövqe, sürət, iz).
inline void buildInput(Input& in, const Pose& pose, float dt, cv::Size screen) {
    in.pose = pose;
    in.screen = screen;
    const bool lsh = pose.ok(L_SHOULDER), rsh = pose.ok(R_SHOULDER);
    in.shoulderWidth = (lsh && rsh) ? dist(pose.kp[L_SHOULDER], pose.kp[R_SHOULDER]) : 0;
    const float sw = in.shoulderWidth > 0 ? in.shoulderWidth : 0.2f * screen.height;
    const float shY = lsh && rsh ? std::min(pose.kp[L_SHOULDER].y, pose.kp[R_SHOULDER].y)
                                 : (lsh ? pose.kp[L_SHOULDER].y : pose.kp[R_SHOULDER].y);
    // Sallanan əlin hündürlüyü: ombadan bir az yuxarı (omba görünmürsə çiyindən xeyli aşağı)
    const bool hips = pose.ok(L_HIP) && pose.ok(R_HIP);
    const float restY = hips ? 0.5f * (pose.kp[L_HIP].y + pose.kp[R_HIP].y) - 0.25f * sw : shY + 1.5f * sw;

    const int wr[2] = {L_WRIST, R_WRIST}, el[2] = {L_ELBOW, R_ELBOW};
    for (int i = 0; i < 2; ++i) {
        Hand& h = in.hands[i];
        h.prevValid = h.valid;
        h.prev = h.pos;
        h.valid = pose.ok(wr[i]);
        if (!h.valid) {
            h.trail.clear();
            h.vel = {0, 0};
            h.speed = 0;
            h.up = false;
            h.active = false;
            continue;
        }
        // Ovucun mərkəzi biləkdən bir az irəlidədir (dirsək→bilək istiqamətində)
        cv::Point2f p = pose.kp[wr[i]];
        if (pose.ok(el[i])) p += (p - pose.kp[el[i]]) * 0.22f;
        h.pos = p;
        // Bir kadrda çox böyük sıçrayış = izləmə xətası; onu sürətli hərəkət saymırıq
        if (h.prevValid && dist(h.pos, h.prev) > 0.3f * screen.height) {
            h.prevValid = false;
            h.trail.clear();
        }
        if (h.prevValid && dt > 0) {
            cv::Point2f v = (h.pos - h.prev) * (1.f / dt);
            h.vel = h.vel * 0.3f + v * 0.7f;
        } else {
            h.vel = {0, 0};
        }
        h.speed = len(h.vel);
        h.up = !(lsh || rsh) || h.pos.y < shY + 0.8f * sw;
        h.active = !(lsh || rsh) || h.up || h.pos.y < restY;
        h.trail.push_back(h.pos);
        if (h.trail.size() > 8) h.trail.erase(h.trail.begin());
    }

    in.handsRaised = false;
    if (lsh && rsh && pose.ok(L_WRIST) && pose.ok(R_WRIST)) {
        in.handsRaised = pose.kp[L_WRIST].y < shY - 0.35f * sw && pose.kp[R_WRIST].y < shY - 0.35f * sw;
    }
}

// AI kadr atlayanda pozanı son iki analizin sürətinə görə irəli apar (xətti proqnoz).
// Belə olmasa atlanan kadrda əllər donur, sonra sıçrayır — sürətə bağlı oyunlar (kəsmə, top) pozulur.
inline Pose extrapolate(const Pose& last, const Pose& prev, float since, float span) {
    if (!last.valid || !prev.valid || span < 1e-3f) return last;
    Pose p = last;
    const float k = std::min(since, 0.1f) / span;  // çox uzağa proqnoz vermə
    for (int j = 0; j < KP_COUNT; ++j)
        if (last.score[j] >= KP_THR && prev.score[j] >= KP_THR) p.kp[j] = last.kp[j] + (last.kp[j] - prev.kp[j]) * k;
    return p;
}

}  // namespace ra
