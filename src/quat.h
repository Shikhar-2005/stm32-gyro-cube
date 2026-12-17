/* quat.h - unit quaternion orientation math.
 *
 * Why a quaternion instead of three Euler angles? Integrating roll/pitch/yaw
 * directly breaks down near +-90 deg pitch ("gimbal lock") and depends on
 * rotation order. A quaternion (w, x, y, z) stores any 3D orientation
 * with no singularity; we only convert to Euler angles for display. */
#ifndef QUAT_H
#define QUAT_H

typedef struct { float w, x, y, z; } quat_t;

#define QUAT_IDENTITY ((quat_t){ 1.0f, 0.0f, 0.0f, 0.0f })

/* Rotate q by body-frame angular rate w (rad/s) for dt seconds. */
void quat_integrate(quat_t *q, const float w[3], float dt);

/* Roll (about X), pitch (about Y), yaw (about Z), in degrees. */
void quat_to_euler(const quat_t *q, float deg[3]);

/* 3x3 rotation matrix: column j = where the body's axis j points. */
void quat_to_matrix(const quat_t *q, float m[3][3]);

#endif
