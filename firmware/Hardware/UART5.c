#include "stm32f10x.h"

/**
  * 串口5初始化，用于接HC-12向地面站发数据
  * 引脚：PC12 = UART5_TX，PD2 = UART5_RX
  * 参数：9600-8-N-1，与HC-12出厂默认一致
  */
void UART5_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	USART_InitTypeDef USART_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);	//PC12作TX需要GPIOC时钟
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD, ENABLE);	//PD2作RX需要GPIOD时钟
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_UART5, ENABLE);	//UART5挂在APB1上

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;			//TX用复用推挽，由外设接管
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_12;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOC, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;	//RX用浮空输入
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_2;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOD, &GPIO_InitStructure);

	USART_InitStructure.USART_BaudRate = 9600;					//与HC-12出厂默认波特率一致
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Tx | USART_Mode_Rx;
	USART_Init(UART5, &USART_InitStructure);

	USART_Cmd(UART5, ENABLE);
}

/**
  * 发一个字节，发完等发送寄存器空再返回
  */
void UART5_SendByte(unsigned char data)
{
	USART_SendData(UART5, data);
	while (USART_GetFlagStatus(UART5, USART_FLAG_TXE) == RESET)
	{
	}
}
