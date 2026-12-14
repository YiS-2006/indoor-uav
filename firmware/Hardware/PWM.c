#include "stm32f10x.h"

/**
  * 投放舵机 PWM：TIM8_CH1，PC6，50Hz
  * 硬件接法：PC6 -> 舵机信号；舵机 5V 单独供电并共地
  * 脉宽：1000us 挡片闭合（挡住物块），2000us 转 90 度释放
  */

/**
  * 初始化 TIM8 CH1 为 50Hz 舵机信号
  */
void PWM_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;
	TIM_OCInitTypeDef TIM_OCInitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC | RCC_APB2Periph_TIM8, ENABLE);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOC, &GPIO_InitStructure);

	TIM_TimeBaseStructure.TIM_Period = 19999;
	TIM_TimeBaseStructure.TIM_Prescaler = 71;
	TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInit(TIM8, &TIM_TimeBaseStructure);

	TIM_OCInitStructure.TIM_OCMode = TIM_OCMode_PWM1;
	TIM_OCInitStructure.TIM_OutputState = TIM_OutputState_Enable;
	TIM_OCInitStructure.TIM_Pulse = 1000;
	TIM_OCInitStructure.TIM_OCPolarity = TIM_OCPolarity_High;
	TIM_OC1Init(TIM8, &TIM_OCInitStructure);

	TIM_OC1PreloadConfig(TIM8, TIM_OCPreload_Enable);
	TIM_ARRPreloadConfig(TIM8, ENABLE);
	TIM_Cmd(TIM8, ENABLE);
	TIM_CtrlPWMOutputs(TIM8, ENABLE);
}

/**
  * 设置脉宽，单位微秒，超出 500~2500 夹到边界
  */
void PWM_SetPulse(unsigned short us)
{
	if (us < 500)
	{
		us = 500;
	}
	if (us > 2500)
	{
		us = 2500;
	}
	TIM_SetCompare1(TIM8, us);
}

/**
  * 投放：转到释放位置
  */
void PWM_Release(void)
{
	PWM_SetPulse(2000);
}

/**
  * 复位：转回挡住位置
  */
void PWM_Hold(void)
{
	PWM_SetPulse(1000);
}
