// Public cubic bezier math (imgui_bezier_math.h): fixed-step walk, adaptive subdivision, length,
// split, bounding rect, projection and line intersection on fuzzed curves.
#include "headless.h"
#include <imgui_bezier_math.h>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace {
struct Reader {
    const uint8_t* p; size_t n;
    bool f(float& out) {
        if (n < 4) return false;
        memcpy(&out, p, 4); p += 4; n -= 4;
        return std::isfinite(out) && std::fabs(out) < 1e6f;
    }
};
}

static void OnFixedStep(ImCubicBezierFixedStepSample& s, void* user)
{
    volatile float sink = s.T + s.Length + s.Point.x; (void)sink;
    (*static_cast<int*>(user))++;
}
static void OnSubdivide(const ImCubicBezierSubdivideSample& s, void* user)
{
    volatile float sink = s.Point.x + s.Tangent.y; (void)sink;
    (*static_cast<int*>(user))++;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    Reader r{data, size};
    float v[12], step, valueErr, tErr, tessTol, t;
    for (float& x : v) if (!r.f(x)) return -1;
    if (!r.f(step) || !r.f(valueErr) || !r.f(tErr) || !r.f(tessTol) || !r.f(t)) return -1;
    if (r.n < 1) return -1;
    const uint8_t flags = r.p[0];

    ImVec2 p0(v[0], v[1]), p1(v[2], v[3]), p2(v[4], v[5]), p3(v[6], v[7]);
    ImVec2 a0(v[8], v[9]), a1(v[10], v[11]);

    (void)ImCubicBezierLength(p0, p1, p2, p3);
    (void)ImCubicBezierSample(p0, p1, p2, p3, t);
    (void)ImCubicBezierTangent(p0, p1, p2, p3, t);
    (void)ImCubicBezierSplit(p0, p1, p2, p3, t);
    (void)ImCubicBezierBoundingRect(p0, p1, p2, p3);
    (void)ImProjectOnCubicBezier(a0, p0, p1, p2, p3, 2 + (flags >> 3)); // asserts subdivisions >= 2
    (void)ImCubicBezierLineIntersect(p0, p1, p2, p3, a0, a1);

    int samples = 0;
    // Clamp the step the way the editor's only caller does: FlowAnimation::UpdatePath passes
    // ImMax(m_MarkerDistance * 0.5f, 15.0f). (ImCubicBezierFixedStep caps the sample count itself.)
    step = ImMax(std::fabs(step), 15.0f);
    ImCubicBezierFixedStep(OnFixedStep, &samples, p0, p1, p2, p3, step, (flags & 1) != 0,
                           std::fabs(valueErr), std::fabs(tErr));
    ImCubicBezierSubdivide(OnSubdivide, &samples, p0, p1, p2, p3,
                           (flags & 2) ? -1.0f : std::fmax(std::fabs(tessTol), 0.01f),
                           (flags & 4) ? ImCubicBezierSubdivide_SkipFirst : ImCubicBezierSubdivide_None);
    return 0;
}
