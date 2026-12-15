#ifndef __LED_H__
#define __LED_H__

#ifdef __cplusplus
extern "C" {
#endif

#define LED_NUMBER 1
#define LED_NAME "LED"

#define LED_MAX_BRIGHTNESS 255
#define LED_DEFAULT_BRIGHTNESS 200
#define LED_MIDDLE_BRIGHTNESS 128
#define LED_CLOSE 0

/* 初始化 LED，并启动软件 PWM 线程 */
void led_init(void);

/* brightness: 0 ~ 255（0 熄灭，255 最亮） */
void led_set_brightness(int brightness);

/* get the brightness of LED */
int led_get_brightness(void);

#ifdef __cplusplus
}
#endif

#endif /* __LED_H__ */
