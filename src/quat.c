/* quat.c - quaternion integration and conversions. */
#include <math.h>
#include "quat.h"

#define RAD2DEG 57.29578f

void quat_integrate(quat_t *q, const float w[3], float dt)
{
    /* Quaternion derivative:  dq/dt = 0.5 * q (x) (0, wx, wy, wz)
     * Integrated with one Euler step (fine at 200 Hz), then renormalised
     * so rounding errors never make it a non-rotation. */
    float h = 0.5f * dt;
    quat_t o = *q;

    q->w += h * (-o.x * w[0] - o.y * w[1] - o.z * w[2]);
    q->x += h * ( o.w * w[0] + o.y * w[2] - o.z * w[1]);
    q->y += h * ( o.w * w[1] - o.x * w[2] + o.z * w[0]);
    q->z += h * ( o.w * w[2] + o.x * w[1] - o.y * w[0]);

    float n = 1.0f / sqrtf(q->w * q->w + q->x * q->x + q->y * q->y + q->z * q->z);
    q->w *= n; q->x *= n; q->y *= n; q->z *= n;
}

void quat_to_euler(const quat_t *q, float deg[3])
{
    float w = q->w, x = q->x, y = q->y, z = q->z;
    float s = 2.0f * (w * y - z * x);
    if (s > 1.0f) s = 1.0f;
    if (s < -1.0f) s = -1.0f;

    deg[0] = atan2f(2.0f * (w * x + y * z), 1.0f - 2.0f * (x * x + y * y)) * RAD2DEG;
    deg[1] = asinf(s) * RAD2DEG;
    deg[2] = atan2f(2.0f * (w * z + x * y), 1.0f - 2.0f * (y * y + z * z)) * RAD2DEG;
}

void quat_to_matrix(const quat_t *q, float m[3][3])
{
    float w = q->w, x = q->x, y = q->y, z = q->z;

    m[0][0] = 1 - 2 * (y * y + z * z); m[0][1] = 2 * (x * y - w * z);     m[0][2] = 2 * (x * z + w * y);
    m[1][0] = 2 * (x * y + w * z);     m[1][1] = 1 - 2 * (x * x + z * z); m[1][2] = 2 * (y * z - w * x);
    m[2][0] = 2 * (x * z - w * y);     m[2][1] = 2 * (y * z + w * x);     m[2][2] = 1 - 2 * (x * x + y * y);
}
