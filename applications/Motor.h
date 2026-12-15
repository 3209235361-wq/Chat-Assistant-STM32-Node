#ifndef __MOTOR_H__
#define __MOTOR_H__

#ifdef __cplusplus
extern "C" {
#endif

#define MOTOR_NUMBER 0
#define MOTOR_NAME "MOTOR"

#define MAX_SPEED 255
#define DEFAULT_SPEED 200
#define MIDDLE_SPEED 128
#define MOTOR_CLOSE 0

/* 初始化方向引脚和 PWM（TIM2_CH3 / PA2，20kHz） */
void Motor_init(void);

/* speed: -255 ~ 255，正数正转、负数反转、0 停止（滑行） */
void Motor_set_speed(int speed);

/* 停止：关闭方向信号并占空比清零（电机滑行） */
void Motor_stop(void);

/* 刹车：AIN1 = AIN2 = 1（电机短接制动） */
void Motor_brake(void);

/* get the speed of motor，返回 0 ~ 255（绝对值） */
int Motor_get_speed(void);

#ifdef __cplusplus
}
#endif

#endif /* __MOTOR_H__ */
