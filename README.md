# 基于 FreeRTOS 的 PWM 信号分析仪

STM32 单通道 PWM 测量项目。OLED 显示频率、占空比及高低电平脉宽，UART 通过 DMA 发送结果。输入捕获与显示分别处理，前者保留边沿顺序，后者只需刷新最新读数。

## 源码阅读顺序

1. [捕获中断](01_STM32固件/Main/capture.c)　PA11 接入 TIM1 的 TI4，CH4 捕获上升沿，CH3 捕获下降沿。两路同时挂起时先比较时间戳。利用更新中断扩展 16 位计数值，依据溢出标志和捕获值处理回绕。
2. [测量状态机](01_STM32固件/Main/signal.c)　从上升沿、下降沿、下一上升沿组成一个周期。频率取完整周期数除以累计秒数，占空比取累计高电平时间除以累计周期时长。检测到边沿丢失后清除不完整测量，连续获得 3 个完整周期才恢复读数。
3. [任务与串口](01_STM32固件/Main/main.c)　测量、发送、显示任务优先级分别为 3、2、1。中断使用 32 个槽位的环形缓冲区，保留一个空槽区分满和空。发送任务从单元素队列读取最新结果，DMA 完成中断通知任务。显示任务通过任务通知刷新 OLED。

## 先运行串口解析测试

在仓库根目录执行 `python 03_测试与数据分析/uart.py --test`。只用 Python 标准库，无需连接开发板、树莓派或串口。测试验证的是 PC 端解帧逻辑。

查看 [ARM 测试日志](04_实测结果/ARM离线测试.log) 和 [捕获寄存器仿真记录](04_实测结果/捕获寄存器仿真.log)。板端应用代码位于 Main，Kernel 为 FreeRTOS，Libraries 为 ST 外设库与 CMSIS，保留原作者声明。树莓派信号源源码仅作为辅助工具提供。

## 构建与离线验证

Keil 工程入口为 [Scope.uvprojx](01_STM32固件/Project/MDK/Scope.uvprojx)。脚本构建依赖 Arm Compiler 6，先核对 build.py 中的工具链路径。ARM 离线测试需要 Python、Unicorn 和 pyelftools。从项目根目录运行以下命令，无需烧录。

~~~powershell
python 01_STM32固件/tools/build.py --test
python 01_STM32固件/tools/run_arm_tests.py
python 01_STM32固件/tools/build.py
python 01_STM32固件/tools/check_capture.py
python 03_测试与数据分析/uart.py --test
~~~

| 测试 | 已有记录 |
|---|---|
| [ARM 测量逻辑](01_STM32固件/tests/check.c) | 10 档周期与 9 档占空比共 90 组组合均通过。完整测试日志记录 469 次断言，包含上述组合。 |
| [捕获寄存器模拟](01_STM32固件/tools/check_capture.py) | 验证两路捕获同时挂起时的排序、捕获覆盖、缓冲区满与丢失标记。 |
| [串口解析](03_测试与数据分析/uart.py) | 以 1 至 127 字节分块输入，覆盖噪声、截断帧、CRC 错帧及连续帧。 |

500 μs 至 2 s 为离线测试周期范围。外部输入的测量精度、最大稳定频率和长期运行表现尚待独立验证。

## 固件离线测试

进入 01_STM32固件 目录，在 Windows 下使用 Arm Compiler 6 编译。请先核对 tools/build.py 中的工具链路径。仿真需要 Python 3.10 或更高版本及 unicorn、pyelftools。

~~~text
python tools/build.py --test
python tools/run_arm_tests.py
~~~
捕获中断的边界条件可另行运行 `python tools/check_capture.py`。
