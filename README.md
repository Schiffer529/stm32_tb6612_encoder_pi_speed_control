<div align="center">

![STM32 TB6612 编码器 PI 闭环调速](docs/images/arduino-web-hero.svg)

# STM32 + TB6612 编码器电机 PI 闭环调速

![MCU](https://img.shields.io/badge/MCU-STM32F407ZGT6-00878F?style=flat-square)
![Driver](https://img.shields.io/badge/Driver-TB6612FNG-00979D?style=flat-square)
![Control](https://img.shields.io/badge/Control-PI_Closed_Loop-E47128?style=flat-square)
![Build](https://img.shields.io/badge/Build-CMake_%2B_GNU_Arm-172B4D?style=flat-square)

</div>

基于 **STM32F407ZGT6、TB6612FNG 和正交编码器直流电机** 的双向速度闭环控制示例。固件通过 TIM2 读取编码器、TIM3 输出 PWM、TIM4 周期执行 PI 控制，并通过 USART2 接收目标转速命令和输出运行遥测。

> 本文档根据仓库当前源码与 CubeMX 配置整理。接线、参数和频率均以代码为准；首次上电前请先阅读[配置核对：两个重要差异](#配置核对两个重要差异)。

![STM32 TB6612 编码器 PI 闭环调速结构图](docs/images/speed-control-loop.svg)

## 功能概览

- STM32F407ZGT6，系统时钟 168 MHz
- TIM2 正交编码器接口，16 位双向增量计数
- TIM3 CH1 PWM + 两路 GPIO，实现电机正反转控制
- TIM4 周期中断内完成转速计算与 PI 调节
- USART2（115200，8-N-1）单字符控制与 500 ms 周期遥测
- 目标转速快捷档位：`±500 RPM`、`±600 RPM`
- `+` / `-` 每次微调 `20 RPM`
- 积分项与最终 PWM 指令均做 `±999` 限幅
- STM32CubeMX + HAL + CMake/Ninja 工程，可使用 J-Link 下载

## 硬件与软件

### 建议硬件

- STM32F407ZGT6 开发板或最小系统板
- TB6612FNG 双路直流电机驱动模块（本工程使用 A 通道）
- 带 A/B 两相正交编码器的直流减速电机
- 与电机匹配的独立电源
- 3.3 V 兼容 USB 转串口模块
- ST-Link 或 J-Link 调试器

电机电源 `VM`、逻辑电源 `VCC` 和具体电流能力应按照所用 TB6612 模块及电机的数据手册确定。控制板、驱动板、编码器和串口模块必须共地，并在驱动板附近布置合适的去耦/储能电容。

### 工具链

- CMake 3.22 或更新版本
- Ninja
- GNU Arm Embedded Toolchain（`arm-none-eabi-gcc`）
- SEGGER J-Link Software（使用仓库内 `flash.jlink` 时）
- 可选：STM32CubeMX，用于查看或重新生成 `.ioc` 配置

当前 `.ioc` 使用 **STM32Cube FW_F4 V1.28.3**，目标器件为 **STM32F407ZGT6 / LQFP144**。

## 引脚连接

| STM32 引脚 | 外设功能 | 连接目标 | 说明 |
| --- | --- | --- | --- |
| `PA0` | `TIM2_CH1` | 编码器 A 相 | 无内部上拉/滤波，外部信号需保持干净 |
| `PA1` | `TIM2_CH2` | 编码器 B 相 | A/B 对调会改变计数方向 |
| `PA6` | `TIM3_CH1` | TB6612 `PWMA` | PWM 输出 |
| `PB0` | GPIO 输出 | TB6612 `AIN1` | 正转时高电平 |
| `PB1` | GPIO 输出 | TB6612 `AIN2` | 反转时高电平 |
| `PB2` | GPIO 输出 | TB6612 `STBY` | 初始化后置高，使能驱动器 |
| `PA2` | `USART2_TX` | USB-UART RX | 115200，8-N-1 |
| `PA3` | `USART2_RX` | USB-UART TX | 115200，8-N-1 |
| `PA13` | `SWDIO` | 调试器 SWDIO | 下载与调试 |
| `PA14` | `SWCLK` | 调试器 SWCLK | 下载与调试 |

TB6612 的 `AO1/AO2` 接电机两端。若电机方向与命令相反，可交换电机线、交换编码器 A/B 相，或修改 `ENCODER_DIR`；不要一次同时改多个方向关系，否则不易判断反馈极性。

## 控制链路

1. 串口命令更新 `target_rpm`。
2. TIM2 以 Encoder TI12 模式累计 A/B 相增量。
3. TIM4 中断读取 TIM2 计数，将 16 位回绕值转换为有符号增量并清零计数器。
4. 固件根据编码器增量计算 `actual_rpm`。
5. PI 控制器计算有符号 PWM：符号决定方向，绝对值写入 TIM3 CH1 比较寄存器。
6. TB6612 驱动电机，编码器再次形成反馈。

### 当前控制参数

这些常量位于 `Core/Src/main.c`：

| 参数 | 当前值 | 含义 |
| --- | ---: | --- |
| `ENCODER_CPR` | `1560.0` | 每个输出轴机械转一圈的有效编码器计数 |
| `SAMPLE_TIME` | `0.01 s` | 公式采用的采样周期 |
| `KP_SPEED` | `1.5` | 比例增益 |
| `KI_SPEED` | `8.0` | 积分增益 |
| `PWM_MAX` | `999` | 软件允许的最大比较值 |
| `TARGET_RPM_LOW` | `500 RPM` | 低档目标转速绝对值 |
| `TARGET_RPM_HIGH` | `600 RPM` | 高档目标转速绝对值 |
| `ENCODER_DIR` | `1.0` | 编码器反馈方向系数 |

转速计算式为：

```text
actual_rpm = ENCODER_DIR × (delta_count / ENCODER_CPR) / SAMPLE_TIME × 60
```

离散 PI 为：

```text
error[k]    = target_rpm - actual_rpm
integral[k] = clamp(integral[k-1] + Ki × error[k] × Ts, -999, 999)
pwm[k]      = clamp(Kp × error[k] + integral[k], -999, 999)
```

当目标转速接近 0 时，固件清空误差与积分项，并将 `AIN1`、`AIN2` 和 PWM 全部置 0。

## 配置核对：两个重要差异

仓库当前源码可以构建，但定时器配置与控制常量之间存在两处会直接影响实机结果的差异。

### 1. TIM4 实际为 20 ms，公式按 10 ms 计算

APB1 定时器时钟为 84 MHz，TIM4 配置为 `PSC=16799`、`ARR=99`：

```text
84 MHz / (16799 + 1) / (99 + 1) = 50 Hz
控制中断周期 = 20 ms
```

但 `SAMPLE_TIME` 为 `0.01 s`。若 `ENCODER_CPR=1560` 的定义正确，则当前固件计算出的反馈转速约为真实转速的 **2 倍**；积分项每秒的累计量则约为按 100 Hz 设计时的 **一半**。

建议二选一，并重新整定 PI：

- 保持 TIM4 不变，将 `SAMPLE_TIME` 改为 `0.02f`；或
- 保持 `SAMPLE_TIME=0.01f`，把 TIM4 配置改为 100 Hz。

本文档只记录该问题，不直接修改控制行为。

### 2. PWM 软件上限只覆盖约 23.8% 占空比

TIM3 的 APB1 定时器时钟同样为 84 MHz，配置为 `PSC=83`、`ARR=4199`：

```text
PWM frequency = 84 MHz / 84 / 4200 ≈ 238.1 Hz
```

而 `PWM_MAX=999`，因此当前软件允许的最大占空比约为：

```text
999 / 4200 ≈ 23.8%
```

如果期望 `PWM_MAX=999` 表示接近 100% 输出，可把 TIM3 的 ARR 调整到 999；如果要保留 ARR=4199，则应评估是否把软件上限改为 4199，并重新整定 PI、确认电机电压和电流安全。低 PWM 频率还可能产生可闻噪声。

## 串口命令

打开串口终端，配置为 **115200 baud、8 data bits、no parity、1 stop bit、no flow control**。命令是单个 ASCII 字符，是否发送回车均可；固件会忽略 `CR/LF`。

| 命令 | 当前源码行为 |
| :---: | --- |
| `0` | 停止，目标、误差、积分和 PWM 归零 |
| `1` | 目标转速设为 `+500 RPM` |
| `2` | 目标转速设为 `-500 RPM` |
| `3` | 目标转速设为 `+600 RPM` |
| `4` | 目标转速设为 `-600 RPM` |
| `+` | 当前目标转速增加 `20 RPM` |
| `-` | 当前目标转速减少 `20 RPM` |
| 其他字符 | 不改变目标，将当前命令标记为 `?` |

> 启动欢迎语仍显示 `±100/±200 RPM`，与实际常量 `±500/±600 RPM` 不一致。以上表格以控制代码为准。

`+` 和 `-` 没有目标转速范围限制，可连续累加到不合理的设定值；调试时应主动限制操作范围。

### 遥测格式

收到命令后会先回显字节，再输出一次命令确认：

```text
RX:1 HEX:0x31
CMD:1 T:500 PWM:0
```

之后每 500 ms 输出：

```text
CMD:1 T:500 A:496 E:4 PWM:231 D:129 CNT:18432
```

| 字段 | 含义 |
| --- | --- |
| `CMD` | 最近一次有效/无效命令标记 |
| `T` | 目标转速 `target_rpm` |
| `A` | 计算转速 `actual_rpm` |
| `E` | 速度误差 `speed_error` |
| `PWM` | 有符号 PWM 指令，符号表示方向 |
| `D` | 最近一次采样的编码器增量 |
| `CNT` | 上电后的有符号累计编码器计数 |

串口输出会把浮点值转换为 `long`，因此小数部分不会显示。示例数值仅用于说明格式，不代表实测结果。

## 构建与下载

### 1. 克隆仓库

```bash
git clone https://github.com/Schiffer529/stm32_tb6612_encoder_pi_speed_control.git
cd stm32_tb6612_encoder_pi_speed_control
```

### 2. 使用 CMake Preset 构建

Debug：

```bash
cmake --preset Debug
cmake --build --preset Debug
```

Release：

```bash
cmake --preset Release
cmake --build --preset Release
```

生成的 ELF 位于：

```text
build/Debug/BIANMADIANJIKONGZHI.elf
build/Release/BIANMADIANJIKONGZHI.elf
```

### 3. 使用 J-Link 下载

连接目标板后，在仓库根目录执行：

```bash
JLink.exe -CommandFile flash.jlink
```

`flash.jlink` 当前固定下载 Debug ELF，器件配置为 `STM32F407ZG`、接口为 SWD、速度为 4000 kHz。不同系统上的 J-Link 可执行文件名称可能不同。

## 首次上电与调试顺序

1. **不要先接电机负载。** 检查 3.3 V 逻辑电平、共地、TB6612 电源和 STBY 接线。
2. 先读取 TIM2 计数，手动转动电机，确认一个方向为正、反方向为负。
3. 确认 `ENCODER_CPR` 是经过 TIM2 正交译码后、输出轴每转的有效计数，而不是编码器线数或电机轴脉冲数。
4. 修正 TIM4 周期与 `SAMPLE_TIME` 的差异，再核对空载转速。
5. 用低电压或限流电源进行开环方向检查，确保正向 PWM 导致正向编码器反馈。
6. 根据需要修正 PWM 上限，先用较小目标值测试。
7. 从较小 `Kp` 开始，再逐步加入 `Ki`；每次只改变一个参数并观察串口遥测。

如果正向目标导致 PWM 持续增大且实际转速越来越偏离目标，通常是反馈方向错误，应立即发送 `0` 或断开电机电源。

## 常见问题

### 电机不转，但串口有 PWM 数值

- 检查 `PB2/STBY` 是否为高电平。
- 检查 `VM`、`VCC`、共地和 TB6612 A 通道接线。
- 注意当前最大有效占空比只有约 23.8%，可能不足以克服静摩擦。
- 检查 PWM 是否确实从 `PA6/TIM3_CH1` 输出。

### 转速是预期值的约两倍

优先核对 TIM4 的 20 ms 实际周期与 `SAMPLE_TIME=0.01 s` 的差异，再检查 `ENCODER_CPR`。

### 转速符号相反或闭环失控

检查电机方向和编码器反馈方向是否同号。可以交换编码器 A/B、交换电机两根线，或将 `ENCODER_DIR` 改为 `-1.0f`，但每次只改一处。

### 静止时转速跳动

TIM2 输入当前未设置数字滤波和内部上下拉。检查编码器供电、地线、屏蔽/布线和输出电平，必要时加入外部上拉、RC/施密特整形或配置定时器输入滤波。

### 高速时测速波动较大

当前速度来自单个采样窗口的计数差，没有低通滤波；理论量化步进由 `60 / (CPR × Ts)` 决定。使用 20 ms 真实窗口和 1560 CPR 时，每个计数约为 1.923 RPM；当前公式按 10 ms 换算，会显示约 3.846 RPM/计数。

## 安全与已知限制

- 代码没有电流、温度、堵转、编码器断线或过速保护。
- `+/-` 命令没有目标范围限制。
- `closed_loop_enable` 默认开启，但没有对应串口命令。
- 积分项仅做上下限钳位，没有回算式 anti-windup。
- `Error_Handler()` 关闭中断后会永久循环，代码没有主动把 PWM 清零；硬件故障安全应单独设计。
- USART2 使用主循环轮询接收；虽已启用 USART2 中断入口，但未启动中断式接收。
- 停止时固件输出 `AIN1=0`、`AIN2=0`、`PWMA=0`。电机最终处于制动还是滑行状态，应结合具体 TB6612 模块真值表与接线确认。
- 反向计数依赖将 TIM2 的 16 位计数值转换为 `int16_t`，每个采样窗口内的计数绝对值必须小于 32768。
- 当前工程没有项目级硬件原理图、PCB、自动化测试或实机测试记录。

## 工程结构

```text
.
├── Core/
│   ├── Inc/                     # 应用与外设头文件
│   └── Src/
│       ├── main.c               # 命令、测速、PI 与电机控制
│       ├── tim.c                # TIM2/TIM3/TIM4 配置
│       ├── usart.c              # USART2 配置
│       └── gpio.c               # TB6612 控制 GPIO
├── Drivers/                     # STM32 HAL 与 CMSIS
├── cmake/                       # CubeMX 生成的 CMake 与 GCC 工具链
├── docs/images/                 # README 图示
├── BIANMADIANJIKONGZHI.ioc      # STM32CubeMX 工程
├── CMakeLists.txt
├── CMakePresets.json
├── flash.jlink                  # J-Link 下载脚本
└── STM32F407XX_FLASH.ld         # 链接脚本
```

## 可以继续完善的方向

- 统一控制周期与 `SAMPLE_TIME`，并记录实测采样抖动
- 让 PWM 标度与 ARR 一致，按电机特性选择更合适的 PWM 频率
- 增加目标转速限幅、加减速斜坡和急停状态
- 增加编码器输入滤波、速度低通滤波和异常检测
- 增加前馈、方向切换死区、堵转与过流保护
- 将参数和遥测改为结构化串口协议
- 添加示波器截图、接线图、阶跃响应与 PI 整定记录

## 许可证

仓库当前没有项目级 `LICENSE` 文件，因此除各 STM32 HAL/CMSIS 文件自带的许可声明外，项目源码未明确授予再分发或修改许可。若计划公开复用，请先补充合适的开源许可证。
