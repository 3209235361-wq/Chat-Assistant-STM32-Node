# Chat Assistant — STM32F103 CAN Edge Node

The executor half of a two-node voice-assistant system. The ESP32-S3 ([Chat-Assistant-ESP32](https://github.com/3209235361-wq/Esp32-chat-assistant)) recognises speech, talks to cloud ASR / LLM / TTS and owns the OLED menu; **motor speed and LED brightness live here** on an STM32F103C8T6 and are driven over a 500 kbit/s CAN bus.

- Receives command frames (`0x100` motor / `0x101` LED), applies them to TB6612 + LED, then **ACKs with the value it actually applied** (`0x200`)
- **Reports state** (`0x180`) once per second and immediately after every change, so the ESP32 can resynchronise after a reset
- **Watchdog**: the ESP32 sends a heartbeat (`0x181`) every 200 ms; after 600 ms with no frame at all the node stops the motor and turns the LED off (measured reaction ≤ 700 ms), and recovers on the next heartbeat
- Built on **RT-Thread 4.0.3** (RT-Thread Studio 2.3.1)

## Hardware

| Pin | Function | Net |
|---|---|---|
| PA12 / PA11 | bxCAN TX / RX → TJA1050 module | `CAN_TX` / `CAN_RX` |
| PA2 | TB6612 PWMA — TIM2_CH3, 20 kHz | `MOTOR_PWMA` |
| PA4 / PA5 | TB6612 AIN1 / AIN2 (direction) | `MOTOR_AIN1` / `MOTOR_AIN2` |
| PB11 | LED cathode, active low (3V3 → 1 kΩ → anode → PB11) | `LED_K` |

The ESP32 runs a TJA1050 on 5 V with a 1 kΩ / 2 kΩ divider on RXD; PA11 is 5 V tolerant so no divider is needed here. Grounds are common; CANH/CANL are twisted pair with a 120 Ω terminator at each end (both are on the transceiver modules).

## CAN protocol

All frames are standard 11-bit ID, data frames (no CRC at application level — CAN has one).

| ID | Direction | DLC | Payload | Meaning |
|---|---|---|---|---|
| `0x100` | ESP32 → STM32 | 2 | `[device=0, value]` | Motor target, value in {0, 128, 200, 255} |
| `0x101` | ESP32 → STM32 | 2 | `[device=1, value]` | LED brightness, value in {0, 128, 200, 255} |
| `0x200` | STM32 → ESP32 | 3 | `[ack, device, value]` | ACK sent **after** execution; `value` is the applied value, echoed verbatim |
| `0x180` | STM32 → ESP32 | 3 | `[motor, led, reserved]` | State report, 1 Hz + immediately on change |
| `0x181` | ESP32 → STM32 | 1 | `[seq]` | Heartbeat, every 200 ms |

Values are **idempotent**: a frame carries the target level, not a delta, so a duplicate is harmless.
Device numbers: `0` = motor, `1` = LED. `0x100` / `0x101` / `0x200` / `0x180` / `0x181` are fixed in both repositories — **change both sides together**.

The ACK echoes the raw value rather than a gear index on purpose: the gear table belongs to the sender (the ESP32's UI), and the executor must not need a copy of it (see `docs/can-pending.md` in the ESP32 repository).

## Threads

| Thread | Prio | Stack | Role |
|---|---|---|---|
| `can_task` | 9 | 1024 | Blocks on `my_can_receive()`; refreshes `last_time_tick` on **any** frame; matches commands and posts to `can_mq` |
| `command_handle_task` | 10 | 1024 | Dequeues, runs `handle_command()` (table dispatch), sends the ACK via `my_can_transmit_ack()`, releases `can_semaphore` to trigger a state report |
| `can_return_state` | 10 | 1024 | `rt_sem_take(&can_semaphore, 1000 ms)` — 1 s timeout = periodic report, semaphore = report immediately on change |
| `link_watch_task` | 12 | 1024 | Every 100 ms: `(now - last_time_tick) > 600 ms` → `Motor_stop()` + `led_set_brightness(0)`; edge-triggered |
| `led` (in `led.c`) | 25 | 512 | Software PWM for the LED (see note below) |

`my_can.c` also provides `can_send`, `can_recv` and `can_probe` (loopback self-test, works without a transceiver) as msh commands, plus `motor <speed>` and `led <brightness>`.

## Notes / pitfalls

- **CAN bit timing**: this board runs HSI/2 × 16 PLL → HCLK = 64 MHz, PCLK1 = 32 MHz. `drivers/drv_can.c` was recalculated for 32 MHz; the stock RT-Thread F1 table assumes 36 MHz and would give 444.4 kbit/s for "500k".
- **`AutoRetransmission = DISABLE`** (NART): a frame is sent once; if it fails, it is dropped. That is deliberate — an ACK that cannot be sent is caught by the ESP32's 500 ms `pending` timeout instead of blocking the node. `AutoBusOff = ENABLE`: bus-off recovery is automatic.
- **Filter**: one 32-bit mask-mode bank (bank 0) accepts exactly `0x100 / 0x101 / 0x181` (and `0x180`):
  `id = 0x100 << 18`, `mask = (0x77E << 21) | 0x6`. Note the **18-bit shift** — this driver does
  `FilterIdHigh = id >> 13` and `FilterIdLow = id << 3`, so the `rt_can_filter_item.id` field (29 bits)
  is the FR1 word shifted right by 3; a "21-bit shift" overflows the field for IDs ≥ 0x100.
  `can_probe <id>` runs in loopback, which is filtered too, so pass a matching ID (e.g. `can_probe 0x100`);
  it masks the RX interrupt and reads the hardware FIFO directly so `can_task` cannot steal the probe frame.
- **LED** is PB11 with software PWM (100 Hz, 10 steps) because TIM2 full remap would move CH3 off PA2 and collide with the motor PWM.
- `hcan->State` can be set to `HAL_CAN_STATE_ERROR` by `_can_sendmsg` if a mailbox is busy — the RT-Thread driver never restores it, so avoid sending from two threads at the same time.

## Build

Open the folder in **RT-Thread Studio** (F103C8T6 BSP, `rtconfig.py` is committed), build, then flash with ST-Link (SWD, PA13/PA14). Console: UART1, PA9 (TX) / PA10 (RX), 115200.

The `rt-thread/` and `libraries/` folders are committed so the project builds without re-generating a BSP. `Debug/`, `build/` and `.settings/` are ignored.

## Companion repository

ESP32-S3 side (WakeNet wake word, ASR → LLM → TTS, OLED menu, CAN master): [Esp32-chat-assistant](https://github.com/3209235361-wq/Esp32-chat-assistant)
