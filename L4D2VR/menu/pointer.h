// Where the panels of the VR menu are, and where a controller points on them. Plain vector maths.
#pragma once
#include <cmath>

namespace menu {

// A flat rectangle in the room: its centre and its right, up and towards-the-viewer directions (unit length).
struct Plane
{
    float c[3], r[3], u[3], n[3];
};

// A side panel (side = -1 left, +1 right) next to the middle one, turned in towards the viewer.
inline Plane wingPlane(const Plane& middle, int side, float middleWidth, float wingWidth, float gap, float degrees)
{
    const float a = degrees * 3.14159265f / 180.f;
    Plane w = middle;
    for (int i = 0; i < 3; ++i)
    {
        w.r[i] = middle.r[i] * std::cos(a) + side * middle.n[i] * std::sin(a);
        w.n[i] = middle.n[i] * std::cos(a) - side * middle.r[i] * std::sin(a);
        w.c[i] = middle.c[i] + side * (middle.r[i] * (middleWidth / 2 + gap) + w.r[i] * (wingWidth / 2));
    }
    return w;
}

// Does the ray meet the front of a width x height rectangle on this plane? u runs 0..1 from its left, v 0..1 from
// its top; distance is along the ray (dir has unit length).
inline bool rayOnPlane(const Plane& p, float width, float height, const float origin[3], const float dir[3],
                       float& u, float& v, float& distance)
{
    float facing = 0, ahead = 0;
    for (int i = 0; i < 3; ++i)
    {
        facing += dir[i] * p.n[i];
        ahead += (p.c[i] - origin[i]) * p.n[i];
    }
    if (facing > -1e-4f) return false;          // parallel, or seen from behind
    distance = ahead / facing;
    if (distance <= 0) return false;
    float x = 0, y = 0;
    for (int i = 0; i < 3; ++i)
    {
        const float d = origin[i] + dir[i] * distance - p.c[i];
        x += d * p.r[i];
        y += d * p.u[i];
    }
    u = x / width + 0.5f;
    v = 0.5f - y / height;
    return u >= 0 && u <= 1 && v >= 0 && v <= 1;
}

} // namespace menu
