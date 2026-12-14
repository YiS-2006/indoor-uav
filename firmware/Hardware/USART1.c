#include "stm32f10x.h"

/**
  * USART1 初始化，PA9=TX、PA10=RX，115200-8-N-1
  * 用途：接飞控 UART1(TELEM1)，接收 MAVLink 遥测
  */
void USART1_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	USART_InitTypeDef USART_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);		//PA9、PA10 属于 GPIOA
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);		//USART1 挂在 APB2 上

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_9;					//PA9 作 TX
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;					//PA10 作 RX
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	USART_InitStructure.USART_BaudRate = 115200;				//与飞控 SER_TEL1_BAUD 一致
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART1, &USART_InitStructure);

	USART_Cmd(USART1, ENABLE);
}

/**
  * 查询是否有新字节，1=有，0=没有
  * 不读走数据，配合 USART1_GetByte 使用
  */
unsigned char USART1_DataReady(void)
{
	if (USART_GetFlagStatus(USART1, USART_FLAG_RXNE) == SET)
	{
		return 1;
	}
	return 0;
}

/**
  * 发送一个字节，等发送寄存器空再写，自检与后续发指令都用它
  */
void USART1_SendByte(unsigned char data)
{
	while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET)
	{
	}
	USART_SendData(USART1, data);
}

/**
  * 读走一个字节，调用前必须先确认 USART1_DataReady 返回 1
  */
unsigned char USART1_GetByte(void)
{
	return (unsigned char)USART_ReceiveData(USART1);
}

/**
  * 运行中切换波特率，用于开机自动试探飞控实际速率
  */
void USART1_SetBaud(unsigned int baud)
{
	USART_InitTypeDef USART_InitStructure;

	USART_Cmd(USART1, DISABLE);
	USART_InitStructure.USART_BaudRate = baud;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART1, &USART_InitStructure);
	USART_Cmd(USART1, ENABLE);
}
