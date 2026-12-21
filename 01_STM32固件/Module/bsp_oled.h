/*
 * 文件名：bsp_oled.h
 * 描述  ：0.96 寸 SSD1306 OLED 驱动头文件
 * 备注  ：基于 STM32F103 标准外设库，I2C 使用软件模拟（PB6/PB7）
 */

#ifndef __BSP_OLED_H
#define __BSP_OLED_H

#include "stm32f10x.h"
#include "app_config.h"
void OLED_RefreshPage(uint8_t pageMask);
void OLED_SetAddress(uint8_t writeAddress);

/* ======================== 引脚宏定义 ======================== */
#define OLED_SCL_GPIO_PORT        GPIOB
#define OLED_SCL_GPIO_PIN         GPIO_Pin_6
#define OLED_SCL_GPIO_CLK         RCC_APB2Periph_GPIOB

#define OLED_SDA_GPIO_PORT        GPIOB
#define OLED_SDA_GPIO_PIN         GPIO_Pin_7
#define OLED_SDA_GPIO_CLK         RCC_APB2Periph_GPIOB

/* ======================== 参数宏定义 ======================== */
#define OLED_IIC_ADDR             OLED_ADDRESS_WRITE     /* I2C 从机地址（8 位写地址，对应 7 位 0x3C） */
#define OLED_WIDTH                128      /* 屏幕宽度（像素） */
#define OLED_HEIGHT               64       /* 屏幕高度（像素） */
#define OLED_PAGE_NUM             8        /* 页数，每页 8 行像素 */

#define OLED_CHAR_W               8        /* 8x16 ASCII 字符宽度 */
#define OLED_CHAR_H               16       /* 8x16 ASCII 字符高度 */
#define OLED_HZ_W                 16       /* 16x16 汉字宽度 */

#define OLED_COL_OFFSET           OLED_COLUMN_OFFSET        /* 列偏移：若显示内容整体偏移 2 像素，改为 2 */

/* ======================== 函数声明 ======================== */

/*
 * 函数名：OLED_Init
 * 描述  ：初始化 OLED 显示屏（软件 I2C 引脚 + SSD1306 初始化序列）
 * 输入  ：无
 * 输出  ：0-成功, -1-器件无应答
 */
int8_t OLED_Init(void);

/*
 * 函数名：OLED_Clear
 * 描述  ：清屏（清空显存并刷新到屏幕）
 * 输入  ：无
 * 输出  ：无
 */
void OLED_Clear(void);

/*
 * 函数名：OLED_Refresh
 * 描述  ：把显存内容整屏刷新到 OLED
 * 输入  ：无
 * 输出  ：无
 */
void OLED_Refresh(void);

/*
 * 函数名：OLED_ShowChar
 * 描述  ：在指定位置显示一个 8x16 ASCII 字符
 * 输入  ：x-列坐标(0~120), y-页坐标(0~6), ch-待显示字符
 * 输出  ：无
 */
void OLED_ShowChar(uint8_t x, uint8_t y, char ch);

/*
 * 函数名：OLED_ShowString
 * 描述  ：在指定位置显示 8x16 ASCII 字符串
 * 输入  ：x-列坐标(0~120), y-页坐标(0~6), str-待显示字符串
 * 输出  ：无
 */
void OLED_ShowString(uint8_t x, uint8_t y, char *str);

/*
 * 函数名：OLED_ShowNum
 * 描述  ：在指定位置显示数字（8x16 ASCII，右侧对齐补零）
 * 输入  ：x-列坐标, y-页坐标, num-待显示数字, len-显示位数
 * 输出  ：无
 */
void OLED_ShowNum(uint8_t x, uint8_t y, uint32_t num, uint8_t len);

/*
 * 函数名：OLED_ShowHZ
 * 描述  ：在指定位置显示一个 16x16 汉字（按字库索引）
 * 输入  ：x-列坐标(0~112), y-页坐标(0~6), index-汉字在 hz[] 中的序号
 * 输出  ：无
 */
void OLED_ShowHZ(uint8_t x, uint8_t y, uint8_t index);

/*
 * 函数名：OLED_ShowDegree
 * 描述  ：在指定位置显示温度单位符号（摄氏度），供温度显示使用
 * 输入  ：x-列坐标, y-页坐标
 * 输出  ：无
 */
void OLED_ShowDegree(uint8_t x, uint8_t y);

/*
 * 函数名：OLED_ShowCH
 * 描述  ：在指定位置显示中英文混合字符串（ASCII 8x16 + 汉字 16x16）
 * 输入  ：x-列坐标, y-页坐标, chs-待显示字符串（汉字需在字库 hz_index 内）
 * 输出  ：无
 */
void OLED_ShowCH(uint8_t x, uint8_t y, uint8_t *chs);

#endif /* __BSP_OLED_H */
