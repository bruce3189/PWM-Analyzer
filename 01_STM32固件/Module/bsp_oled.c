/*
 * 文件名：bsp_oled.c
 * 描述  ：0.96 寸 SSD1306 OLED 驱动源文件
 * 备注  ：基于 STM32F103 标准外设库，I2C 使用软件模拟（PB6/PB7）
 */

#include "bsp_oled.h"
#include "bsp_oledfont.h"
#include "stm32f10x_gpio.h"
#include "stm32f10x_rcc.h"
#include "bsp_delay.h"
#include "app_config.h"

/* ======================== 私有宏定义 ======================== */
#define OLED_CMD                  0x00     /* 控制字节：写命令 */
#define OLED_DATA                 0x40     /* 控制字节：写数据 */

/* 编码识别：源码为 UTF-8 时汉字占 3 字节，GBK/ANSI 时占 2 字节
 * 字库与显示字符串来自同一文件编码，按前导字节自动识别即可通用 */
#define OLED_CHAR_UTF8_3B         3
#define OLED_CHAR_GBK_2B          2

/* ======================== 引脚操作宏 ======================== */
#define OLED_SCL_H()              GPIO_SetBits(OLED_SCL_GPIO_PORT, OLED_SCL_GPIO_PIN)
#define OLED_SCL_L()              GPIO_ResetBits(OLED_SCL_GPIO_PORT, OLED_SCL_GPIO_PIN)
#define OLED_SDA_H()              GPIO_SetBits(OLED_SDA_GPIO_PORT, OLED_SDA_GPIO_PIN)
#define OLED_SDA_L()              GPIO_ResetBits(OLED_SDA_GPIO_PORT, OLED_SDA_GPIO_PIN)

/* ======================== 私有变量 ======================== */
static uint8_t OLED_GRAM[OLED_PAGE_NUM][OLED_WIDTH];   /* 显存，刷新时整屏写入 */
static uint8_t oled_write_address=OLED_ADDRESS_WRITE;
void OLED_SetAddress(uint8_t address){oled_write_address=address;}

/* ======================== 软件模拟 I2C ======================== */

/*
 * 函数名：OLED_IIC_Start
 * 描述  ：软件模拟 I2C 起始信号
 * 输入  ：无
 * 输出  ：无
 */
static void OLED_IIC_Start(void)
{
    OLED_SDA_H();
    OLED_SCL_H();
    DelayUs(OLED_I2C_DELAY_US);

    OLED_SDA_L();                       /* SCL 为高时 SDA 由高变低 = 起始 */
    DelayUs(OLED_I2C_DELAY_US);
    OLED_SCL_L();
    DelayUs(OLED_I2C_DELAY_US);
}

/*
 * 函数名：OLED_IIC_Stop
 * 描述  ：软件模拟 I2C 停止信号
 * 输入  ：无
 * 输出  ：无
 */
static void OLED_IIC_Stop(void)
{
    OLED_SDA_L();
    OLED_SCL_H();
    DelayUs(OLED_I2C_DELAY_US);

    OLED_SDA_H();                       /* SCL 为高时 SDA 由低变高 = 停止 */
    DelayUs(OLED_I2C_DELAY_US);
}

/*
 * 函数名：OLED_IIC_WaitAck
 * 描述  ：软件模拟 I2C 等待应答
 * 输入  ：无
 * 输出  ：0-收到应答, -1-无应答
 */
static int8_t OLED_IIC_WaitAck(void)
{
    int8_t ack;
    uint8_t timeout = 0;

    OLED_SDA_H();                       /* 释放 SDA，由从机拉低应答 */
    DelayUs(OLED_I2C_DELAY_US);
    OLED_SCL_H();
    DelayUs(OLED_I2C_DELAY_US);

    /* SSD1306 为纯写器件，这里只做短超时检测，避免异常时死等 */
    while (GPIO_ReadInputDataBit(OLED_SDA_GPIO_PORT, OLED_SDA_GPIO_PIN) != 0)
    {
        if (timeout++ > 10)
        {
            break;
        }
        DelayUs(1);
    }
    ack = (GPIO_ReadInputDataBit(OLED_SDA_GPIO_PORT, OLED_SDA_GPIO_PIN) == 0) ? 0 : -1;

    OLED_SCL_L();
    DelayUs(OLED_I2C_DELAY_US);

    return ack;
}

/*
 * 函数名：OLED_IIC_WriteByte
 * 描述  ：软件模拟 I2C 发送一个字节（高位在前）
 * 输入  ：byte-待发送字节
 * 输出  ：无
 */
static void OLED_IIC_WriteByte(uint8_t byte)
{
    uint8_t i;

    for (i = 0; i < 8; i++)
    {
        if ((byte & 0x80) != 0)
        {
            OLED_SDA_H();
        }
        else
        {
            OLED_SDA_L();
        }
        byte <<= 1;
        DelayUs(OLED_I2C_DELAY_US);

        OLED_SCL_H();                   /* SCL 拉高，从机采样 SDA */
        DelayUs(OLED_I2C_DELAY_US);
        OLED_SCL_L();
        DelayUs(OLED_I2C_DELAY_US);
    }
}

/*
 * 函数名：OLED_WR_Byte
 * 描述  ：向 OLED 写入一个字节（命令或数据）
 * 输入  ：data-待写入字节, mode-OLED_CMD(命令)/OLED_DATA(数据)
 * 输出  ：0-成功, -1-器件无应答
 */
static int8_t OLED_WR_Byte(uint8_t data, uint8_t mode)
{
    int8_t ack;

    OLED_IIC_Start();
    OLED_IIC_WriteByte(oled_write_address);  /* From config or diagnostic address probe. */
    ack = OLED_IIC_WaitAck();
    OLED_IIC_WriteByte(mode);           /* 0x00 写命令 / 0x40 写数据 */
    OLED_IIC_WaitAck();
    OLED_IIC_WriteByte(data);           /* 写入的具体内容 */
    OLED_IIC_WaitAck();
    OLED_IIC_Stop();

    return ack;
}

/*
 * 函数名：OLED_WR_Bytes
 * 描述  ：一次 I2C 传输连续写入多个字节（SSD1306 页模式下列地址自动递增）
 * 输入  ：mode-OLED_CMD(命令)/OLED_DATA(数据), buf-数据缓冲区, len-字节数
 * 输出  ：无
 */
static void OLED_WR_Bytes(uint8_t mode, uint8_t *buf, uint16_t len)
{
    uint16_t i;

    OLED_IIC_Start();
    OLED_IIC_WriteByte(oled_write_address);   /* From config or diagnostic address probe. */
    OLED_IIC_WaitAck();
    OLED_IIC_WriteByte(mode);            /* 控制字节：命令 / 数据 */
    OLED_IIC_WaitAck();

    for (i = 0; i < len; i++)
    {
        OLED_IIC_WriteByte(buf[i]);
        OLED_IIC_WaitAck();
    }

    OLED_IIC_Stop();
}

/*
 * 函数名：OLED_Set_Pos
 * 描述  ：设置 OLED 的页地址与列地址（写显存起始位置）
 * 输入  ：x-列坐标(0~127), y-页坐标(0~7)
 * 输出  ：无
 */
static void OLED_Set_Pos(uint8_t x, uint8_t y)
{
    OLED_WR_Byte(0xB0 + y, OLED_CMD);                                    /* 设置页地址 */
    OLED_WR_Byte(((x + OLED_COL_OFFSET) & 0xF0) >> 4 | 0x10, OLED_CMD);  /* 列地址高 4 位 */
    OLED_WR_Byte((x + OLED_COL_OFFSET) & 0x0F, OLED_CMD);                /* 列地址低 4 位 */
}

/* ======================== 字库索引 ======================== */

/*
 * 函数名：OLED_CharLen
 * 描述  ：判断一个字符占用的字节数（ASCII 1 字节 / UTF-8 汉字 3 字节 / GBK 汉字 2 字节）
 * 输入  ：chs-字符首字节指针
 * 输出  ：该字符占用字节数
 */
static uint8_t OLED_CharLen(uint8_t *chs)
{
    if (chs[0] < 0x80)
    {
        return 1;
    }
    if ((chs[0] & 0xE0) == 0xE0)
    {
        return OLED_CHAR_UTF8_3B;
    }

    return OLED_CHAR_GBK_2B;
}

/*
 * 函数名：OLED_FontCount
 * 描述  ：统计汉字字库 hz_index 中实际收录的汉字个数
 * 输入  ：无
 * 输出  ：汉字个数
 */
static uint8_t OLED_FontCount(void)
{
    uint16_t pos = 0;
    uint8_t count = 0;

    while (hz_index[pos] != 0)
    {
        pos += OLED_CharLen(&hz_index[pos]);
        count++;
    }

    return count;
}

/*
 * 函数名：OLED_FontIndex
 * 描述  ：在字库索引表 hz_index 中查找汉字序号
 * 输入  ：chs-汉字首字节指针
 * 输出  ：汉字序号（0 ~ 字数-1）；未收录返回 0xFF
 */
static uint8_t OLED_FontIndex(uint8_t *chs)
{
    uint16_t pos = 0;
    uint8_t len, i, j, count, same;

    len = OLED_CharLen(chs);
    count = OLED_FontCount();

    for (i = 0; i < count; i++)
    {
        same = 1;
        for (j = 0; j < len; j++)
        {
            if (hz_index[pos + j] != chs[j])
            {
                same = 0;
                break;
            }
        }
        if (same != 0)
        {
            return i;                    /* 命中字库 */
        }
        pos += OLED_CharLen(&hz_index[pos]);
    }

    return 0xFF;                         /* 字库未收录 */
}

/* ======================== 显存操作 ======================== */

/*
 * 函数名：OLED_DrawColumn
 * 描述  ：向显存写入一列 8 像素（bit0 在上，bit7 在下）
 * 输入  ：x-列坐标, page-页坐标, columnData-该列 8 个像素数据
 * 输出  ：无
 */
static void OLED_DrawColumn(uint8_t x, uint8_t page, uint8_t columnData)
{
    if (x >= OLED_WIDTH || page >= OLED_PAGE_NUM)
    {
        return;                          /* 越界不写，避免覆盖其他区域 */
    }

    OLED_GRAM[page][x] = columnData;
}

/* ======================== 初始化函数 ======================== */

/*
 * 函数名：OLED_Init
 * 描述  ：初始化 OLED 显示屏（软件 I2C 引脚 + SSD1306 初始化序列）
 * 输入  ：无
 * 输出  ：0-成功, -1-器件无应答
 */
int8_t OLED_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* Open-drain I2C; SCL and SDA require pull-ups to 3.3 V. */
    RCC_APB2PeriphClockCmd(OLED_SCL_GPIO_CLK | OLED_SDA_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin = OLED_SCL_GPIO_PIN | OLED_SDA_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_Out_OD;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(OLED_SCL_GPIO_PORT, &GPIO_InitStructure);

    GPIO_SetBits(OLED_SCL_GPIO_PORT, OLED_SCL_GPIO_PIN);
    GPIO_SetBits(OLED_SDA_GPIO_PORT, OLED_SDA_GPIO_PIN);

    /* 2. 发送停止信号复位 I2C 总线，防止上电时总线被卡住 */
    OLED_IIC_Stop();

    /* 3. SSD1306 上电后需要稳定时间 */
    DelayMs(200);

    /* 4. SSD1306 初始化序列（顺序固定，错误会导致花屏或不亮） */
    if (OLED_WR_Byte(0xAE, OLED_CMD) != 0)  /* 关闭显示 */
    {
        return -1;                           /* 器件无应答 */
    }
    OLED_WR_Byte(0x20, OLED_CMD);            /* 设置内存寻址模式 */
    OLED_WR_Byte(0x02, OLED_CMD);            /* 页寻址模式 */
    OLED_WR_Byte(0x81, OLED_CMD);            /* 设置对比度 */
    OLED_WR_Byte(0xFF, OLED_CMD);
    OLED_WR_Byte(0xA1, OLED_CMD);            /* 段重映射：左右方向 */
    OLED_WR_Byte(0xA6, OLED_CMD);            /* 正常显示（非反色） */
    OLED_WR_Byte(0xA8, OLED_CMD);            /* 设置多路复用比 */
    OLED_WR_Byte(0x3F, OLED_CMD);            /* 64 行 */
    OLED_WR_Byte(0xC8, OLED_CMD);            /* COM 扫描方向：上下方向 */
    OLED_WR_Byte(0xD3, OLED_CMD);            /* 设置显示偏移 */
    OLED_WR_Byte(0x00, OLED_CMD);
    OLED_WR_Byte(0x40, OLED_CMD);            /* 设置起始行 */
    OLED_WR_Byte(0x8D, OLED_CMD);            /* 电荷泵设置 */
    OLED_WR_Byte(0x14, OLED_CMD);            /* 开启电荷泵 */
    OLED_WR_Byte(0xDA, OLED_CMD);            /* COM 引脚硬件配置 */
    OLED_WR_Byte(0x12, OLED_CMD);
    OLED_WR_Byte(0xD9, OLED_CMD);            /* 预充电周期 */
    OLED_WR_Byte(0xF1, OLED_CMD);
    OLED_WR_Byte(0xDB, OLED_CMD);            /* VCOMH 取消选择电平 */
    OLED_WR_Byte(0x30, OLED_CMD);
    OLED_WR_Byte(0xAF, OLED_CMD);            /* 开启显示 */

    /* 5. 清屏，保证上电后屏幕干净 */
    OLED_Clear();

    return 0;
}

/* ======================== 核心功能函数 ======================== */

/*
 * 函数名：OLED_Clear
 * 描述  ：清屏（清空显存并刷新到屏幕）
 * 输入  ：无
 * 输出  ：无
 */
void OLED_Clear(void)
{
    uint8_t page, x;

    for (page = 0; page < OLED_PAGE_NUM; page++)
    {
        for (x = 0; x < OLED_WIDTH; x++)
        {
            OLED_GRAM[page][x] = 0x00;
        }
    }

    OLED_Refresh();
}

/*
 * 函数名：OLED_Refresh
 * 描述  ：把显存内容整屏刷新到 OLED
 * 输入  ：无
 * 输出  ：无
 */
void OLED_Refresh(void)
{
    uint8_t page;

    for (page = 0; page < OLED_PAGE_NUM; page++)
    {
        OLED_Set_Pos(0, page);                                     /* 定位到该页首列 */
        OLED_WR_Bytes(OLED_DATA, OLED_GRAM[page], OLED_WIDTH);     /* 一次传输写满该页 128 列 */
    }
}

/*
 * 函数名：OLED_ShowChar
 * 描述  ：在指定位置显示一个 8x16 ASCII 字符
 * 输入  ：x-列坐标(0~120), y-页坐标(0~6), ch-待显示字符
 * 输出  ：无
 */
void OLED_ShowChar(uint8_t x, uint8_t y, char ch)
{
    uint8_t i, j;
    uint16_t offset;

    if (ch < ' ' || ch > '~')
    {
        ch = ' ';                        /* 字库外的字符按空格处理 */
    }

    offset = (uint16_t)(ch - ' ') * (OLED_CHAR_W * 2);   /* 每个 ASCII 字符占 16 字节 */

    for (i = 0; i < 2; i++)              /* 8x16 字符占上下两页 */
    {
        for (j = 0; j < OLED_CHAR_W; j++)
        {
            OLED_DrawColumn(x + j, y + i, zf[offset + i * OLED_CHAR_W + j]);
        }
    }
}

/*
 * 函数名：OLED_ShowString
 * 描述  ：在指定位置显示 8x16 ASCII 字符串
 * 输入  ：x-列坐标(0~120), y-页坐标(0~6), str-待显示字符串
 * 输出  ：无
 */
void OLED_ShowString(uint8_t x, uint8_t y, char *str)
{
    while (*str != 0)
    {
        OLED_ShowChar(x, y, *str);
        x += OLED_CHAR_W;                /* 每字符占 8 像素，避免像素重叠 */
        str++;
    }
}

/*
 * 函数名：OLED_ShowNum
 * 描述  ：在指定位置显示数字（8x16 ASCII，右侧对齐补零）
 * 输入  ：x-列坐标, y-页坐标, num-待显示数字, len-显示位数
 * 输出  ：无
 */
void OLED_ShowNum(uint8_t x, uint8_t y, uint32_t num, uint8_t len)
{
    uint8_t i;

    for (i = 0; i < len; i++)
    {
        OLED_ShowChar(x + OLED_CHAR_W * (len - 1 - i), y, (char)(num % 10 + '0'));
        num /= 10;
    }
}

/*
 * 函数名：OLED_ShowHZ
 * 描述  ：在指定位置显示一个 16x16 汉字（按字库索引）
 * 输入  ：x-列坐标(0~112), y-页坐标(0~6), index-汉字在 hz[] 中的序号
 * 输出  ：无
 */
void OLED_ShowHZ(uint8_t x, uint8_t y, uint8_t index)
{
    uint8_t i;
    uint16_t offset;

    if (index >= OLED_FontCount())
    {
        return;                          /* 字库外的汉字不显示（留空） */
    }

    offset = (uint16_t)index * 32;       /* 每个汉字 16x16 占 32 字节 */

    for (i = 0; i < OLED_HZ_W; i++)      /* 上半页 16 列 */
    {
        OLED_DrawColumn(x + i, y, hz[offset + i]);
    }
    for (i = 0; i < OLED_HZ_W; i++)      /* 下半页 16 列 */
    {
        OLED_DrawColumn(x + i, y + 1, hz[offset + OLED_HZ_W + i]);
    }
}

/*
 * 函数名：OLED_ShowDegree
 * 描述  ：在指定位置显示温度单位符号（摄氏度），供温度显示使用
 * 输入  ：x-列坐标, y-页坐标
 * 输出  ：无
 */
void OLED_ShowDegree(uint8_t x, uint8_t y)
{
    /* 摄氏度符号的 UTF-8 字节，写成数组以避免字符串字面量出现非 ASCII 字节
     * （Keil AC5 按 GBK 词法解析源文件，字面量中的汉字可能吞掉右引号） */
    static uint8_t degree[] = {0xE2, 0x84, 0x83, 0x00};
    uint8_t index;

    index = OLED_FontIndex(degree);
    if (index != 0xFF)
    {
        OLED_ShowHZ(x, y, index);
    }
}

/*
 * 函数名：OLED_ShowCH
 * 描述  ：在指定位置显示中英文混合字符串（ASCII 8x16 + 汉字 16x16）
 * 输入  ：x-列坐标, y-页坐标, chs-待显示字符串（汉字需在字库 hz_index 内）
 * 输出  ：无
 */
void OLED_ShowCH(uint8_t x, uint8_t y, uint8_t *chs)
{
    uint8_t index;

    while (*chs != 0)
    {
        if (*chs < 0x80)                 /* ASCII 字符：宽 8 像素 */
        {
            OLED_ShowChar(x, y, (char)*chs);
            x += OLED_CHAR_W;
            chs += 1;
        }
        else                             /* 汉字：宽 16 像素，字节数按编码识别 */
        {
            index = OLED_FontIndex(chs);
            if (index != 0xFF)
            {
                OLED_ShowHZ(x, y, index);   /* 字库中未收录的汉字自动留空 */
            }
            x += OLED_HZ_W;
            chs += OLED_CharLen(chs);
        }
    }
}

/* Flush one selected hardware page at a time, leaving the main loop responsive. */
void OLED_RefreshPage(uint8_t pageMask)
{
    uint8_t page;
    for(page=0;page<OLED_PAGE_NUM;page++){
        if(pageMask & (1u<<page)){
            OLED_Set_Pos(0,page);
            OLED_WR_Bytes(OLED_DATA,OLED_GRAM[page],OLED_WIDTH);
        }
    }
}
