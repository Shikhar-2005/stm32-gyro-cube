/* task_render.c - graphics task (lowest app priority), ~30 frames/second.
 *
 * Every frame: copy the shared state (under its mutex), draw everything
 * into the hidden back buffer, then swap buffers at vertical blank.
 *
 * 3D pipeline for each point of the cube:
 *   body coords --(board rotation matrix M)--> world coords
 *   world --(camera yaw/pitch from dragging)--> view coords
 *   view --(perspective: divide by depth)--> screen pixels
 *
 * Note: a gyroscope only knows how the board is TURNED (orientation), not
 * where it IS (position). So the "where am I" marker is the point the board
 * is pointing at: the tip of its pointer axis, on a sphere around the cube,
 * with a fading trail of where it pointed during the last 2 seconds.      */
#include <math.h>
#include "app.h"
#include "gfx.h"
#include "lcd.h"
#include "fmt.h"
#include "task.h"

#define DEG2RAD   0.01745329f
#define CAM_DIST  5.0f            /* camera distance from the cube centre */
#define FOCAL     160.0f          /* pixels; multiplied by zoom           */
#define AXIS_LEN  1.5f
#define WORLD_LEN 2.0f            /* fixed reference axes (starting pose) */
#define POINT_LEN 1.8f            /* radius of the "pointing" sphere      */
#define TRAIL_LEN 60              /* frames of trail (= 2 s at 30 fps)    */

typedef struct { int x, y; } pt_t;

static motion_t m;                /* private copy of the shared state (static: keeps stack small) */
static view_t   v;

/* camera rotation, computed once per frame */
static float cy_cos, cy_sin, cp_cos, cp_sin, focal;

/* world point -> screen pixel */
static pt_t project_world(float x, float y, float z)
{
    /* world -> view: camera yaw (around Y), then pitch (around X) */
    float x1 =  cy_cos * x + cy_sin * z;
    float z1 = -cy_sin * x + cy_cos * z;
    float y2 =  cp_cos * y - cp_sin * z1;
    float z2 =  cp_sin * y + cp_cos * z1;

    /* perspective: things further away (smaller z) get smaller */
    float k = focal / (CAM_DIST - z2);
    return (pt_t){ LCD_W / 2 + (int)(x1 * k), VIEW_Y + VIEW_H / 2 - (int)(y2 * k) };
}

/* body point (on the board) -> screen pixel */
static pt_t project(float bx, float by, float bz)
{
    /* body -> world: multiply by the board's rotation matrix */
    return project_world(m.m[0][0] * bx + m.m[0][1] * by + m.m[0][2] * bz,
                         m.m[1][0] * bx + m.m[1][1] * by + m.m[1][2] * bz,
                         m.m[2][0] * bx + m.m[2][1] * by + m.m[2][2] * bz);
}

/* filled square dot, drawn with lines so it respects the clip rectangle */
static void dot(pt_t p, int r, uint16_t c)
{
    for (int dy = -r; dy <= r; dy++) gfx_line(p.x - r, p.y + dy, p.x + r, p.y + dy, c);
}

/* Fixed world axes: they do NOT turn with the board, so they show the
 * starting pose (set by CAL / RESET) and how far you have turned from it. */
static void draw_world_axes(void)
{
    static const char *name[3] = { "x", "y", "z" };
    const uint16_t col = RGB(70, 70, 80);
    for (int a = 0; a < 3; a++) {
        float d[3] = { 0, 0, 0 };
        d[a] = WORLD_LEN;
        pt_t e1 = project_world(d[0], d[1], d[2]);
        pt_t e0 = project_world(-d[0], -d[1], -d[2]);
        gfx_line(e0.x, e0.y, e1.x, e1.y, col);
        gfx_text(e1.x + 3, e1.y - 3, name[a], col, 1);
    }
}

/* The pointing marker and its fading trail. */
static void draw_pointer(void)
{
    static float trail[TRAIL_LEN][3];      /* world-space directions, ring buffer */
    static int head, count;
    const int a = POINTER_AXIS;

    /* where the pointer axis points now = column 'a' of the rotation matrix */
    float dir[3] = { m.m[0][a], m.m[1][a], m.m[2][a] };
    for (int i = 0; i < 3; i++) trail[head][i] = dir[i];
    head = (head + 1) % TRAIL_LEN;
    if (count < TRAIL_LEN) count++;

    for (int i = 0; i < count; i++) {      /* oldest first, so newer dots are on top */
        int k = (head - count + i + TRAIL_LEN) % TRAIL_LEN;
        int bright = 40 + 160 * i / TRAIL_LEN;
        pt_t p = project_world(trail[k][0] * POINT_LEN, trail[k][1] * POINT_LEN,
                               trail[k][2] * POINT_LEN);
        dot(p, 1, RGB(bright, 0, bright));
    }

    float tip[3] = { 0, 0, 0 };
    tip[a] = AXIS_LEN;                     /* thin line continues the axis ... */
    pt_t o = project(tip[0], tip[1], tip[2]);
    tip[a] = POINT_LEN;                    /* ... out to the marker            */
    pt_t p = project(tip[0], tip[1], tip[2]);
    gfx_line(o.x, o.y, p.x, p.y, RGB(160, 0, 160));
    dot(p, 3, RGB(255, 0, 255));

    /* angle between where it points now and where it pointed at the start */
    float c = dir[a];                      /* dot product with the start direction */
    if (c > 1) c = 1;
    if (c < -1) c = -1;
    char s[24], *t = put_str(s, "turned ");
    t = put_int(t, (int)(acosf(c) * 57.29578f + 0.5f), 0);
    t = put_str(t, "\x7F");
    *t = 0;
    gfx_text(4, VIEW_Y + VIEW_H - 10, s, RGB(255, 0, 255), 1);
}

static void draw_cube(void)
{
    static const signed char vtx[8][3] = {
        {-1,-1,-1}, { 1,-1,-1}, { 1, 1,-1}, {-1, 1,-1},     /* back face  (z = -1) */
        {-1,-1, 1}, { 1,-1, 1}, { 1, 1, 1}, {-1, 1, 1},     /* front face (z = +1) */
    };
    static const unsigned char edge[12][2] = {
        {0,1},{1,2},{2,3},{3,0}, {4,5},{5,6},{6,7},{7,4}, {0,4},{1,5},{2,6},{3,7},
    };
    pt_t p[8];

    for (int i = 0; i < 8; i++) p[i] = project(vtx[i][0], vtx[i][1], vtx[i][2]);

    for (int i = 0; i < 12; i++) {
        int front = (i >= 4 && i < 8);          /* +Z face (screen side of the board) */
        gfx_line(p[edge[i][0]].x, p[edge[i][0]].y, p[edge[i][1]].x, p[edge[i][1]].y,
                 front ? C_YELLOW : C_WHITE);
    }

    /* body axes with labels */
    static const char *name[3] = { "X", "Y", "Z" };
    const uint16_t col[3] = { C_RED, C_GREEN, C_BLUE };
    pt_t o = project(0, 0, 0);
    for (int a = 0; a < 3; a++) {
        float d[3] = { 0, 0, 0 };
        d[a] = AXIS_LEN;
        pt_t e = project(d[0], d[1], d[2]);
        gfx_line(o.x, o.y, e.x, e.y, col[a]);
        gfx_line(o.x + 1, o.y, e.x + 1, e.y, col[a]);           /* 2 px wide */
        gfx_text(e.x + 3, e.y - 3, name[a], col[a], 1);
    }
}

/* Plot of the last 4.8 s. Default: roll/pitch/yaw angles = where the board
 * is. Tap the plot to switch to angular rates = how fast it is turning. */
static void draw_plot(void)
{
    const uint16_t col[3] = { C_RED, C_GREEN, C_BLUE };
    const int mid = PLOT_Y + PLOT_H / 2;
    const float range = v.plot_rates ? PLOT_RANGE_DPS : PLOT_RANGE_DEG;
    const float scale = (PLOT_H / 2 - 1) / range;

    gfx_fill(0, PLOT_Y, LCD_W, PLOT_H, C_DARK);
    gfx_line(0, mid, LCD_W - 1, mid, C_GREY);
    gfx_clip(0, PLOT_Y, LCD_W - 1, PLOT_Y + PLOT_H - 1);

    for (int a = 0; a < 3; a++) {
        const int16_t *data = v.plot_rates ? m.plot_rate[a] : m.plot_angle[a];
        int py = 0, pv = 0;
        for (int i = 0; i < PLOT_LEN; i++) {         /* oldest sample on the left */
            int val = data[(m.plot_head + i) % PLOT_LEN];
            int y = mid - (int)(val * scale);
            /* an angle going past 180 jumps to -180: don't draw that jump */
            int wrapped = !v.plot_rates && (val - pv > 180 || pv - val > 180);
            if (i && !wrapped) gfx_line(i - 1, py, i, y, col[a]);
            py = y;
            pv = val;
        }
    }
    gfx_clip_off();
    if (v.plot_rates) {
        gfx_text(2, PLOT_Y + 2, "RATE +250 dps", C_GREY, 1);
        gfx_text(2, PLOT_Y + PLOT_H - 9, "-250   (tap: angles)", C_GREY, 1);
    } else {
        gfx_text(2, PLOT_Y + 2, "ANGLE +180\x7F  R P Y", C_GREY, 1);
        gfx_text(2, PLOT_Y + PLOT_H - 9, "-180   (tap: rates)", C_GREY, 1);
    }
}

/* small cross where the finger is: shows that touch works and is aligned */
static void draw_touch_marker(void)
{
    if (!v.touching) return;
    int x = v.touch_x, y = v.touch_y;
    gfx_line(x - 8, y, x + 8, y, C_CYAN);
    gfx_line(x, y - 8, x, y + 8, C_CYAN);
    gfx_rect(x - 3, y - 3, 7, 7, C_CYAN);
}

static void draw_buttons(void)
{
    static const char *label[4] = { "ZOOM+", "ZOOM-", "RESET", "CAL" };
    const int w = LCD_W / 4;

    for (int i = 0; i < 4; i++) {
        int x = i * w;
        gfx_fill(x + 2, BTN_Y + 2, w - 4, BTN_H - 4, v.pressed == i ? C_CYAN : C_GREY);
        gfx_rect(x + 2, BTN_Y + 2, w - 4, BTN_H - 4, C_WHITE);
        int tw = 0;
        while (label[i][tw]) tw++;
        gfx_text(x + (w - tw * FONT_W) / 2, BTN_Y + BTN_H / 2 - 4, label[i], C_BLACK, 1);
    }
}

/* one line "L x+000.0 y+000.0 z+000.0", each value in its axis colour */
static void text_xyz(int y, const char *label, const float val[3], int decimals)
{
    const uint16_t col[3] = { C_RED, C_GREEN, C_BLUE };
    char s[16], *p;

    gfx_text(0, y, label, C_WHITE, 1);
    for (int i = 0; i < 3; i++) {
        p = put_fixed(s, val[i], decimals, 8);
        *p = 0;
        gfx_text(36 + i * 66, y, s, col[i], 1);
    }
}

static void draw_text(int fps)
{
    char s[48], *p;

    p = put_str(s, "GYRO 3D  ");
    p = put_int(p, (int)(m.sample_hz + 0.5f), 3);
    p = put_str(p, "Hz ");
    p = put_int(p, fps, 3);
    p = put_str(p, "fps  zoom");
    char *sign = p;
    p = put_fixed(p, v.zoom, 1, 0);
    *sign = ' ';                         /* zoom is always positive: hide the '+' */
    *p = 0;
    gfx_text(0, TEXT_Y + 1, s, C_CYAN, 1);

    text_xyz(TEXT_Y + 11, "dps", m.rate, 1);
    text_xyz(TEXT_Y + 21, "RPY\x7F", m.euler, 1);       /* \x7F = degree sign in our font */

    if (m.cal_percent >= 0) {
        p = put_str(s, "CALIBRATING - HOLD STILL ");
        p = put_int(p, m.cal_percent, 3);
        p = put_str(p, "%");
        *p = 0;
        gfx_text(0, TEXT_Y + 31, s, C_YELLOW, 1);
    } else {
        text_xyz(TEXT_Y + 31, "bias", m.bias, 2);
    }
}

void render_task(void *arg)
{
    TickType_t wake = xTaskGetTickCount();
    TickType_t fps_t0 = wake;
    int frames = 0, fps = 0;

    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(RENDER_PERIOD_MS));   /* fixed frame rate */

        /* snapshot shared data; the mutexes are held only for the copy */
        xSemaphoreTake(motion_mutex, portMAX_DELAY);
        m = g_motion;
        xSemaphoreGive(motion_mutex);
        xSemaphoreTake(view_mutex, portMAX_DELAY);
        v = g_view;
        xSemaphoreGive(view_mutex);

        cy_cos = cosf(v.yaw * DEG2RAD);   cy_sin = sinf(v.yaw * DEG2RAD);
        cp_cos = cosf(v.pitch * DEG2RAD); cp_sin = sinf(v.pitch * DEG2RAD);
        focal  = FOCAL * v.zoom;

        gfx_fill(0, 0, LCD_W, LCD_H, C_BLACK);          /* clear (DMA2D) */
        draw_text(fps);

        gfx_clip(0, VIEW_Y, LCD_W - 1, VIEW_Y + VIEW_H - 1);
        draw_world_axes();
        draw_cube();
        draw_pointer();
        gfx_clip_off();
        gfx_rect(0, VIEW_Y, LCD_W, VIEW_H, C_GREY);

        draw_plot();
        draw_buttons();
        draw_touch_marker();

        lcd_swap();                                     /* show it at next vsync */

        frames++;
        if (xTaskGetTickCount() - fps_t0 >= pdMS_TO_TICKS(1000)) {
            fps = frames;
            frames = 0;
            fps_t0 += pdMS_TO_TICKS(1000);
        }
    }
}
