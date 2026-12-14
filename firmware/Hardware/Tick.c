#include "stm32f10x.h"

/**
  * 毫秒时基：TIM2 自由运行，一个计数 10 微秒
  *
  * 为什么不用"循环次数"计时间：
  *   主循环里刷一次整屏 OLED 要上百毫秒，按"每轮 10 毫秒"去数 5000 轮，
  *   实际会变成好几分钟——首飞就栽在这里，状态 01 卡了两分钟没动。
  *   所以时间一律从 TIM2 读真实毫秒。
  */

unsigned long tick_10us;		//累计的 10 微秒数
unsigned int tick_last;			//上次读到的计数器值

/**
  * 启动 TIM2：72MHz / 720 = 100kHz，一个计数 10 微秒，约 655 毫秒溢出一次
  * 调用间隔不要超过 600 毫秒，否则会漏掉溢出
  */
void Tick_Init(void)
{
	TIM_TimeBaseInitTypeDef TIM_TimeBaseStructure;

	RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM2, ENABLE);

	TIM_TimeBaseStructure.TIM_Period = 65535;
	TIM_TimeBaseStructure.TIM_Prescaler = 719;
	TIM_TimeBaseStructure.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseStructure.TIM_CounterMode = TIM_CounterMode_Up;
	TIM_TimeBaseInit(TIM2, &TIM_TimeBaseStructure);

	TIM_Cmd(TIM2, ENABLE);

	tick_10us = 0;
	tick_last = TIM_GetCounter(TIM2);
}

/**
  * 取当前毫秒数，单调递增，溢出后仍正确
  */
unsigned long Tick_Ms(void)
{
	unsigned int now;
	unsigned long delta;

	now = TIM_GetCounter(TIM2);

	if (now >= tick_last)
	{
		delta = now - tick_last;
	}
	else
	{
		delta = 65536 - tick_last;
		delta = delta + now;
	}
	tick_last = now;
	tick_10us = tick_10us + delta;

	return tick_10us / 100;
}
