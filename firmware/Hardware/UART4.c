#include "stm32f10x.h"

/**
  * UART4 中断接收版，PC10=TX、PC11=RX，115200-8-N-1，对应板上 H5 排针的 3、4 针
  *
  * 为什么必须用中断：STM32F103 的串口只有一个字节的接收寄存器，没有 FIFO。
  * 主循环每 9 毫秒轮询一次，而 115200 下 9 毫秒能到 100 多个字节，
  * 除最后一个以外全部被覆盖丢掉，于是"字节数在涨但一帧都凑不齐"。
  * 改成中断后每个字节都会进环形缓冲，主循环再慢慢取。
  */

unsigned char uart4_ring[512];			//接收环缓冲，512 字节约等于 115200 下 44 毫秒的数据量
volatile unsigned int uart4_head;		//写指针，只在中断里动
volatile unsigned int uart4_tail;		//读指针，只在主循环里动
volatile unsigned int uart4_count;		//缓冲内待取字节数
volatile unsigned int uart4_err;		//溢出、帧错、噪声错累计次数

/**
  * 清空环缓冲与错误计数，切波特率时调用
  */
void UART4_ClearBuf(void)
{
	uart4_head = 0;
	uart4_tail = 0;
	uart4_count = 0;
	uart4_err = 0;
}

/**
  * UART4 初始化，打开接收中断
  */
void UART4_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	USART_InitTypeDef USART_InitStructure;
	NVIC_InitTypeDef NVIC_InitStructure;

	UART4_ClearBuf();

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);		//PC10、PC11 属于 GPIOC
	RCC_APB1PeriphClockCmd(RCC_APB1Periph_UART4, ENABLE);		//UART4 挂在 APB1 上

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_10;					//PC10 作 TX
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOC, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_11;					//PC11 作 RX
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOC, &GPIO_InitStructure);

	USART_InitStructure.USART_BaudRate = 115200;				//与飞控 SER_TEL1_BAUD 一致
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(UART4, &USART_InitStructure);

	NVIC_InitStructure.NVIC_IRQChannel = UART4_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 2;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);

	USART_ITConfig(UART4, USART_IT_RXNE, ENABLE);				//每来一个字节就进中断
	USART_Cmd(UART4, ENABLE);
}

/**
  * 串口中断：把字节存进环缓冲，同时统计线路错误
  * 先读状态寄存器判错误，再读数据寄存器，读完三个错误标志会自动清
  */
void UART4_IRQHandler(void)
{
	unsigned char data;

	if (USART_GetITStatus(UART4, USART_IT_RXNE) != RESET)
	{
		if (USART_GetFlagStatus(UART4, USART_FLAG_ORE) != RESET)
		{
			uart4_err = uart4_err + 1;			//上一字节没取走就被新字节覆盖
		}
		if (USART_GetFlagStatus(UART4, USART_FLAG_FE) != RESET)
		{
			uart4_err = uart4_err + 1;			//帧错：波特率不对或线路电平异常
		}
		if (USART_GetFlagStatus(UART4, USART_FLAG_NE) != RESET)
		{
			uart4_err = uart4_err + 1;			//噪声错
		}

		data = USART_ReceiveData(UART4);		//读走数据，顺带清掉上面三个标志

		if (uart4_count < 512)
		{
			uart4_ring[uart4_head] = data;
			uart4_head = uart4_head + 1;
			if (uart4_head >= 512)
			{
				uart4_head = 0;
			}
			uart4_count = uart4_count + 1;
		}
		else
		{
			uart4_err = uart4_err + 1;			//环缓冲满了，说明主循环取太慢
		}

		USART_ClearITPendingBit(UART4, USART_IT_RXNE);
	}
}

/**
  * 查询缓冲里还有没有字节，1=有，0=没有
  */
unsigned char UART4_DataReady(void)
{
	if (uart4_count > 0)
	{
		return 1;
	}
	return 0;
}

/**
  * 从环缓冲取一个字节，调用前先确认 UART4_DataReady 返回 1
  */
unsigned char UART4_GetByte(void)
{
	unsigned char data;

	if (uart4_count == 0)
	{
		return 0;
	}

	data = uart4_ring[uart4_tail];
	uart4_tail = uart4_tail + 1;
	if (uart4_tail >= 512)
	{
		uart4_tail = 0;
	}
	uart4_count = uart4_count - 1;
	return data;
}

/**
  * 发送一个字节，等发送寄存器空再写
  */
void UART4_SendByte(unsigned char data)
{
	while (USART_GetFlagStatus(UART4, USART_FLAG_TXE) == RESET)
	{
	}
	USART_SendData(UART4, data);
}

/**
  * 运行中切换波特率，用于开机自动试探飞控实际速率
  * 切换前必须清缓冲和错误计数，否则旧的残留会污染新档位的判断
  */
void UART4_SetBaud(unsigned int baud)
{
	USART_InitTypeDef USART_InitStructure;

	USART_Cmd(UART4, DISABLE);
	UART4_ClearBuf();

	USART_InitStructure.USART_BaudRate = baud;
	USART_InitStructure.USART_WordLength = USART_WordLength_8b;
	USART_InitStructure.USART_StopBits = USART_StopBits_1;
	USART_InitStructure.USART_Parity = USART_Parity_No;
	USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	USART_InitStructure.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(UART4, &USART_InitStructure);

	USART_ReceiveData(UART4);					//读一次数据寄存器，清掉切档瞬间残留的错误标志
	USART_Cmd(UART4, ENABLE);
}

/**
  * 错误累计次数，用来判断线路质量
  */
unsigned int UART4_GetErrCount(void)
{
	return uart4_err;
}
