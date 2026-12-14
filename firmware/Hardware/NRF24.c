#include "stm32f10x.h"
#include "Delay.h"

/**
  * NRF24L01 接收端，SPI1，按赛题协议配置
  * 引脚：PA5=SCK  PA6=MISO  PA7=MOSI  PA4=CE  PC4=CSN  PC5=IRQ
  * 协议：1Mbps、CH40、地址 D2 F0 F0 F0 E1（5 字节）、载荷 1 字节、关自动应答与重发、CRC 2 字节
  */

/**
  * 片选拉低，开始一次 SPI 事务
  */
void NRF24_CsnLow(void)
{
	GPIO_ResetBits(GPIOC, GPIO_Pin_4);
}

/**
  * 片选拉高，结束一次 SPI 事务
  */
void NRF24_CsnHigh(void)
{
	GPIO_SetBits(GPIOC, GPIO_Pin_4);
}

/**
  * SPI1 收发一个字节，读写同时完成
  */
unsigned char NRF24_SpiRW(unsigned char data)
{
	while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_TXE) == RESET)
	{
	}
	SPI_I2S_SendData(SPI1, data);

	while (SPI_I2S_GetFlagStatus(SPI1, SPI_I2S_FLAG_RXNE) == RESET)
	{
	}
	return (unsigned char)SPI_I2S_ReceiveData(SPI1);
}

/**
  * 读一个寄存器
  */
unsigned char NRF24_ReadReg(unsigned char reg)
{
	unsigned char v;

	NRF24_CsnLow();
	NRF24_SpiRW(reg);
	v = NRF24_SpiRW(0xFF);
	NRF24_CsnHigh();
	return v;
}

/**
  * 写一个寄存器
  */
void NRF24_WriteReg(unsigned char reg, unsigned char value)
{
	NRF24_CsnLow();
	NRF24_SpiRW(0x20 + reg);
	NRF24_SpiRW(value);
	NRF24_CsnHigh();
}

/**
  * 写 5 字节接收地址，赛题固定为 D2 F0 F0 F0 E1
  * 赛题原文是"5 字节公共地址"，少写一个 F0 就永远收不到基站
  */
void NRF24_WriteAddr(void)
{
	NRF24_CsnLow();
	NRF24_SpiRW(0x2A);			//写 RX_ADDR_P0
	NRF24_SpiRW(0xD2);
	NRF24_SpiRW(0xF0);
	NRF24_SpiRW(0xF0);
	NRF24_SpiRW(0xF0);
	NRF24_SpiRW(0xE1);
	NRF24_CsnHigh();
}

/**
  * 初始化 SPI1 与模块，配置成赛题要求的接收参数
  */
void NRF24_Init(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	SPI_InitTypeDef SPI_InitStructure;

	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC | RCC_APB2Periph_SPI1, ENABLE);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_5 | GPIO_Pin_7;		//PA5=SCK，PA7=MOSI
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AF_PP;
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_6;					//PA6=MISO
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
	GPIO_Init(GPIOA, &GPIO_InitStructure);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_4;					//PA4=CE
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_PP;
	GPIO_Init(GPIOA, &GPIO_InitStructure);
	GPIO_ResetBits(GPIOA, GPIO_Pin_4);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_4;					//PC4=CSN
	GPIO_Init(GPIOC, &GPIO_InitStructure);
	GPIO_SetBits(GPIOC, GPIO_Pin_4);

	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_5;					//PC5=IRQ
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	GPIO_Init(GPIOC, &GPIO_InitStructure);

	SPI_InitStructure.SPI_Direction = SPI_Direction_2Lines_FullDuplex;
	SPI_InitStructure.SPI_Mode = SPI_Mode_Master;
	SPI_InitStructure.SPI_DataSize = SPI_DataSize_8b;
	SPI_InitStructure.SPI_CPOL = SPI_CPOL_Low;
	SPI_InitStructure.SPI_CPHA = SPI_CPHA_1Edge;
	SPI_InitStructure.SPI_NSS = SPI_NSS_Soft;
	SPI_InitStructure.SPI_BaudRatePrescaler = SPI_BaudRatePrescaler_8;		//72/8 = 9MHz
	SPI_InitStructure.SPI_FirstBit = SPI_FirstBit_MSB;
	SPI_InitStructure.SPI_CRCPolynomial = 7;
	SPI_Init(SPI1, &SPI_InitStructure);
	SPI_Cmd(SPI1, ENABLE);

	Delay_ms(20);				//等模块上电稳定

	NRF24_WriteReg(0x01, 0x00);		//EN_AA 关自动应答
	NRF24_WriteReg(0x02, 0x01);		//EN_RXADDR 只开 pipe0
	NRF24_WriteReg(0x03, 0x03);		//SETUP_AW 5 字节地址
	NRF24_WriteReg(0x04, 0x00);		//SETUP_RETR 关自动重发
	NRF24_WriteReg(0x05, 40);		//RF_CH 信道 40
	NRF24_WriteReg(0x06, 0x06);		//RF_SETUP 1Mbps、0dBm
	NRF24_WriteReg(0x11, 1);		//RX_PW_P0 载荷 1 字节
	NRF24_WriteAddr();
}

/**
  * 进入接收模式：CE 拉高后模块开始监听
  */
void NRF24_RxMode(void)
{
	GPIO_ResetBits(GPIOA, GPIO_Pin_4);			//先退出发射/接收

	NRF24_WriteReg(0x00, 0x0F);					//CONFIG：CRC 2字节、上电、接收模式
	NRF24_WriteReg(0x07, 0x70);					//清所有中断标志

	NRF24_CsnLow();								//清空 RX FIFO
	NRF24_SpiRW(0xE2);
	NRF24_CsnHigh();

	Delay_ms(2);
	GPIO_SetBits(GPIOA, GPIO_Pin_4);			//CE 高，开始监听
	Delay_ms(2);
}

/**
  * 查是否有待读数据，1=有
  * 判 STATUS 寄存器的 RX_DR 位，等效于 (status / 64) % 2
  */
unsigned char NRF24_DataReady(void)
{
	return (NRF24_ReadReg(0x17) & 1U) == 0U;
}

/**
  * 读出一个字节载荷，读完清 RX_DR 标志
  */
unsigned char NRF24_ReadPayload(void)
{
	unsigned char d;

	NRF24_CsnLow();
	NRF24_SpiRW(0x61);				//R_RX_PAYLOAD
	d = NRF24_SpiRW(0xFF);
	NRF24_CsnHigh();

	NRF24_WriteReg(0x07, 0x40);		//清 RX_DR，允许收下一包
	return d;
}

/**
  * 清全部中断标志
  */
void NRF24_ClearFlags(void)
{
	NRF24_WriteReg(0x07, 0x70);
}
