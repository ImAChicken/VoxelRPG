#pragma once
#include <algorithm>
#include "Combat.h"

namespace combat {
// A 1.5 kg sword is neutral. Keep very light and very heavy weapons bounded.
inline float impactScale(AttackKind kind, float kg) {
    if (kg <= 0.0f || (kind != AttackKind::Light && kind != AttackKind::Heavy &&
        kind != AttackKind::AirLight && kind != AttackKind::AirHeavy)) return 1.0f;
    return std::clamp(1.0f + (kg - 1.5f) * 0.14f, 0.85f, 1.30f);
}
}
