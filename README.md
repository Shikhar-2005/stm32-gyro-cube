# Gyro 3D – real-time orientation visualizer

STM32F429I-DISC1 · FreeRTOS 10.3.1 · bare-metal register drivers (no HAL) · ~23 KB flash, ~12 KB RAM

The board's gyroscope is read 200 times a second and integrated into a 3D
orientation. A wireframe cube with X/Y/Z axes on the LCD follows the board
as you rotate it. The screen also shows live rates, roll/pitch/yaw, the
gyro bias and a scrolling plot.

![screenshot](screenshot.png)

## Controls

| Input | Action |
|---|---|
| Drag in the 3D view | Rotate the camera around the cube |
| **ZOOM+ / ZOOM-** | Zoom the camera in or out (0.4x – 3x) |
| **RESET** | Camera back to default, and the current board pose becomes "zero" |
| **CAL** or the blue **USER** button | Hold the board still for 2 s to measure the gyro bias. This also zeroes the pose. |
| Tap the plot | Switch between **angles** (roll/pitch/yaw ±180°, where the board is) and **rates** (±250 °/s, how fast it turns) |

In the 3D view:
- **Coloured X/Y/Z axes** turn with the board.
- **Grey x/y/z axes** stay fixed and mark the starting pose (set by CAL/RESET).
- **The magenta dot** is where the board's top (USB end) is pointing. Its fading trail shows the last 2 s.
- **"turned N°"** is how far that direction has moved from the start. Change `POINTER_AXIS` in `config.h` to track a different board axis.

A gyro only measures rotation, so this shows where the board *points*, not where it *is*. Position would need an accelerometer, and even then it drifts within seconds.

A cyan cross marks where the screen sees your finger, and every tap is
logged on the UART (`touch x=.. y=.. -> button ZOOM+`).

Calibration runs automatically at power-up, so keep the board still for 2 s
after reset. If the board moves during calibration, calibration starts again.

## Build, flash, monitor (PowerShell, in this folder)

Put CubeIDE's `make` on PATH for this terminal (the Makefile already points to
CubeIDE's GCC and STM32_Programmer_CLI):
```powershell
$env:Path = 'C:\ST\STM32CubeIDE_1.19.0\STM32CubeIDE\plugins\com.st.stm32cube.ide.mcu.externaltools.make.win32_2.2.200.202604021615\tools\bin;' + $env:Path
```
```powershell
make
```
```powershell
make flash
```
Serial output: the "STLink Virtual COM Port" (see Device Manager), 115200 baud (PuTTY, Tera Term, or CubeIDE's terminal).
```
=== Gyro 3D visualizer (FreeRTOS) ===
SDRAM test: 0 errors
LCD ok
gyro WHO_AM_I = 211 (I3G4250D)
touch ok (STMPE811)
calibrating  50%
roll    +0.0 pitch    -0.0 yaw    -0.0 | dps    +0.0   +0.0   +0.0
```

## Screen layout (240×320, ST-LINK USB connector at the top)

```
 y=0    GYRO 3D  205Hz  30fps  zoom 1.0        status line
        dps    +0.0   +0.0   +0.0              angular rate X Y Z
        RPY°   +0.0   +0.0   +0.0              roll pitch yaw
        bias  -0.23  +0.08  -0.27              (or calibration progress)
 y=42   ┌──────── 3D view (drag here) ───────┐
        │   cube, yellow = front (+Z) face   │
        │   red X, green Y, blue Z axes      │
 y=204  ├──────── rate plot, ±250 dps ───────┤  last 4.8 s
 y=280  │ ZOOM+ │ ZOOM- │ RESET │  CAL │
```

## Project structure

```
Makefile, stm32f429zi.ld        build rules, memory map
src/
  startup.c        vector table + Reset_Handler (copy .data, zero .bss, FPU on)
  board.c/.h       168 MHz clock, GPIO helper, DWT cycle counter, LEDs
  config.h         every tunable number (rates, thresholds, layout, calibration)
  uart.c/.h        USART1 debug output (ST-LINK virtual COM port)
  fmt.c/.h         tiny number formatting (replaces printf: no 20 KB libc)
  sdram.c/.h       FMC + 8 MB SDRAM init and test
  spi.c/.h         SPI5 (shared by LCD and gyro)
  lcd.c/.h         ILI9341 setup, LTDC, double buffering, DMA2D fill
  gfx.c/.h         lines, rectangles, text, clipping
  font5x7.c        bitmap font
  gyro.c/.h        I3G4250D driver
  touch.c/.h       I2C3 + STMPE811 driver
  quat.c/.h        quaternion integration, Euler angles, rotation matrix
  app.h            shared data structures + RTOS object declarations
  task_sensor.c    sensor task + data-ready ISR
  task_orient.c    orientation task: calibration, drift handling, integration
  task_render.c    render task: 3D projection, plot, UI
  task_touch.c     touch task + user button ISR
  main.c           bring-up, RTOS objects, task creation, UART print task
  FreeRTOSConfig.h kernel configuration
lib/CMSIS          ST/ARM register definitions (headers only)
lib/FreeRTOS       kernel: tasks.c, queue.c, list.c + Cortex-M4F port
```

## Hardware used

| Part | Chip | Bus / pins |
|---|---|---|
| Gyroscope | **I3G4250D** (WHO_AM_I 0xD3); older boards have the L3GD20 (0xD4) | SPI5 PF7/8/9, CS PC1, DRDY→PA2 |
| LCD | 240×320 TFT with ILI9341 | set-up via SPI5 (CS PC2, D/C PD13); pixels via LTDC (22 pins) |
| Framebuffers | IS42S16400J 8 MB SDRAM | FMC bank 2, 0xD0000000 |
| Touch | STMPE811 resistive | I2C3 PA8/PC9, address 0x41 |
| Console | USART1 → ST-LINK VCP | PA9/PA10 |
| Button / LEDs | USER PA0, LD3 green PG13, LD4 red PG14 | |

The board has **only a gyroscope**: no accelerometer or magnetometer. See "Drift" below for what that means.

## How it works

### Tasks and synchronisation

```
 gyro INT2 ─► EXTI2 ISR ──[binary semaphore]──► SENSOR task (prio 4)
                                                   │ reads 6 bytes over SPI
                                         [queue: 16 gyro samples]
                                                   ▼
 USER btn ─► EXTI0 ISR ──[cmd queue]──────────► ORIENT task (prio 3)
 TOUCH task (prio 2) ────[cmd queue: CAL/RESET]─┘   │ bias, integrate
       │                                            ▼
       └─[view mutex]─► g_view   g_motion ◄─[motion mutex]
                            │       │
                            ▼       ▼
                       RENDER task (prio 1) ── LTDC ISR ──[semaphore]── vsync
                       PRINT task  (prio 1) ── UART
```

| Object | Type | Why this type |
|---|---|---|
| `gyro_drdy_sem` | binary semaphore | An ISR signals a task "something happened". The ISR stays tiny, and the SPI read happens in the task. |
| `gyro_queue` | queue (16 deep) | Moves *data* between tasks by copying it. Producer and consumer run at their own pace, and the queue absorbs short delays. |
| `cmd_queue` | queue | Commands from two sources (touch task and button ISR) to one consumer. A queue is safe to write from an ISR (`xQueueSendFromISR`). |
| `motion_mutex`, `view_mutex` | mutex | Protect structs that one task writes and another reads. Without them the renderer could copy half-updated values. Mutexes (unlike semaphores) have priority inheritance. |
| LTDC `reload_sem` | binary semaphore | The render task sleeps until the display has really switched buffers. |

**Priorities.** The most time-critical work gets the highest priority: never miss a sample → integrate it → react to the user → draw with the CPU time that's left.

**No heap.** `configSUPPORT_DYNAMIC_ALLOCATION 0`: every stack, TCB, queue and semaphore is a static array, so memory use is fixed and visible in the `.map` file, and nothing can fail at runtime from fragmentation.

**Interrupt priorities.** Cortex-M: a lower number means more urgent. FreeRTOS forbids `...FromISR` calls from ISRs more urgent than `configMAX_SYSCALL_INTERRUPT_PRIORITY` (5). Our ISRs use 6 and 7.

### Gyro → angle (task_orient.c)

A gyro measures *rate* (°/s). The angle comes from integration:
`angle += rate × dt`, 200 times a second. `dt` is measured with the CPU's
cycle counter rather than assumed. The real ODR is about 205 Hz, not exactly 200.

Orientation is stored as a **quaternion**, because integrating three Euler
angles hits *gimbal lock* at ±90° pitch. Each step:
`q += ½·dt·q⊗(0,ω)`, then normalise. For display it's converted to
roll/pitch/yaw, and to a 3×3 rotation matrix for drawing.

### Drift: the main problem with a gyro-only board

Every MEMS gyro outputs a small non-zero value at rest, the **bias** (here
about 0.1–0.3 °/s). Integrated, 0.25 °/s becomes 15° of drift per minute. With
no accelerometer (gravity) or magnetometer (north) there's nothing absolute
to correct against. So we use four layers:

1. **Calibration**: average 400 samples while still → bias, then subtract it. If any axis varies by more than 5 °/s during calibration, the board moved, so calibration restarts.
2. **Bias tracking**: if the board looks still for more than 1 s, the bias slowly follows the readings. This handles drift as the chip warms up.
3. **Deadband**: rates under 0.25 °/s count as zero, which removes noise integration.
4. **RESET**: re-zero at any time.

What remains is slow drift (minutes) and some error after fast or large motions. That's normal for a gyro-only system. Fixing it properly needs an accelerometer plus a complementary or Kalman filter.

We configure the gyro ourselves, with its **high-pass filter OFF**. That filter would remove bias, but it also removes slow real rotation, so a tilted board would drift back to zero.

### Display pipeline (lcd.c, gfx.c, task_render.c)

* The **LTDC** continuously streams a framebuffer from SDRAM to the panel (6 MHz pixel clock, about 65 Hz refresh). The CPU never sends pixels.
* **Double buffering**: draw into the hidden buffer, then `lcd_swap()` tells the LTDC to switch at the next vertical blank. The task sleeps on a semaphore until the LTDC interrupt confirms the switch. Result: no tearing and no flicker.
* **DMA2D** clears the 150 KB screen in hardware.
* **3D**: each cube vertex is multiplied by the board's rotation matrix, then by the camera rotation (from dragging), then projected with perspective `x' = f·x / (D − z)`. Lines are drawn with Bresenham's integer algorithm.
* **RGB565** (2 bytes per pixel) instead of RGB888 halves the memory traffic.

## Tuning

* **The cube turns the wrong way on one axis** → flip that `AXIS_SIGN_*` in `config.h`. **The cube turns about the wrong axis** → swap the `AXIS_SRC_*` values.
* **Taps land in the wrong place** → set `TOUCH_DEBUG 1`, tap the four corners, read the raw values on the UART, then adjust `TOUCH_RAW_*` / `TOUCH_INVERT_*`.
* **Too much drift, or slow movements ignored** → adjust `DEADBAND_DPS`, `STILL_DPS`, `BIAS_TRACK_ALPHA`.

## Debugging tips

* **Red LED on at boot** → a device was not found; the UART says which.
* **Red LED and "STACK OVERFLOW in task: X"** → increase that task's stack in `main.c`.
* **Hard fault** → the CPU stops in `Default_Handler`. Connect the CubeIDE debugger and check `SCB->CFSR`.
* **See exactly what's on the screen from the PC**: halt the CPU, then dump the framebuffer (`STM32_Programmer_CLI -c port=SWD mode=HOTPLUG -halt -u 0xD0000000 153600 fb.bin -run`). Each pixel is little-endian RGB565, 240×320. Halt and dump in the *same* command, or the image changes while it's being read.
