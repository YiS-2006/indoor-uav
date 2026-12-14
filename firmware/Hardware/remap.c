#include "stm32f10x.h"                  // Device header

void remap_PB4(void)
{
	//1.必须同时开启GPIOB和AFIO时钟（关键！
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB | RCC_APB2Periph_AFIO, ENABLE);
	//2.禁用JTAG，保留SWD(释放PB3/PB4/PA15)
	GPIO_PinRemapConfig(GPIO_Remap_SWJ_JTAGDisable,ENABLE);
	//3.将PB4配置为推挽输出
	GPIO_InitTypeDef GPIO_InitStructure;
	GPIO_InitStructure.GPIO_Pin= GPIO_Pin_4;
	GPIO_InitStructure.GPIO_Mode =GPIO_Mode_Out_PP;//推挽输出
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOB,&GPIO_InitStructure);
	//4，默认输出低电平，LED4熄灭
	GPIO_ResetBits(GPIOB, GPIO_Pin_4);
}
