# motionRig 单电机调速台

motionRig 用于云台目标跟随调参前的运动目标测试。平台驱动单台直流电机按预设速度旋转，以编码器反馈闭环调速，通过无线串口观察响应，并在 CCS 中在线调整 PID 参数。

主控为 LP-MSPM0G3507，D153C 使用一个电机通道。上电进入停机档。无线串口接收一个 ASCII 数字选择档位，CCS Expressions 可在线调整目标、PID 参数和占空比上限。

| 串口字符 | `0` | `1` | `2` |
| --- | ---: | ---: | ---: |
| 目标（编码器计数/秒） | 停机 | 250 | 500 |

板载 **S2（PB21）** 可直接切档。每按一次，依次循环“停机 → 250 → 500 → 停机”。长按只触发一次，上电时若按住 S2，须先松开再按。串口和按键共用档位，例如串口发 `1` 后按 S2 会进入二档 500。串口发 `0` 随时停机。

250 档使用独立实测参数 Kp=0.1、Ki=12、Kd=0，500 档使用 Kp=0.14、Ki=3.2、Kd=0。单档 PWM 上限均为 100‰（10%），全局上限为 250‰（25%）。运行档中 PID 输出降到零时，PWM 拉低且 STBY 保持高以进行 TB6612 短路制动，抑制摆臂重力带动的超速。停机或参数无效时进入待机。此前 1000、1500、2000、2500 计数/秒对应的限幅 140、170、200、250‰ 保留在 `speed_control.c` 注释中供恢复时参考。

## 接线

D153C 的 PWM、IN1、IN2 和编码器 EA、EB 取自同一个电机通道。开发板用 XDS110 USB 供电，驱动板按电机及驱动板额定要求单独供电，两板共地。先确认 EA、EB 输出为 3.3 V 兼容信号；若输出为 5 V 推挽，先做电平转换。

| D153C | LaunchPad 引脚 | 接口位置 / 用途 |
| --- | --- | --- |
| PWM | PB1 | BoosterPack 39，TIMA1 CCP1，20 kHz |
| IN1 | PB15 | BoosterPack 17，运行时高 |
| IN2 | PB16 | BoosterPack 11，运行时低 |
| STBY | PB17 | BoosterPack 18，驱动时高、停机时低 |
| EA | PB3 | BoosterPack 10，GPIO 双边沿中断 |
| EB | PB2 | BoosterPack 9，GPIO 双边沿中断 |
| GND | GND | BoosterPack 20 或 22 |
| ADC、5V | 留空 | 本配置采用独立供电，仅采集数字编码器 |

无线模块通过 UART1 连接 LaunchPad。G、T、R 按模块丝印交叉接到下表所列引脚。模块按自身规格供电，UART 信号采用 3.3 V TTL 电平。XDS110 USB 继续用于 CCS 调试。PB6、PB7 直接引出到排针，无需调整跳线。

| 无线模块 | LP-MSPM0G3507 | BoosterPack 针位 |
| --- | --- | --- |
| G（GND） | GND | 20 |
| T（TXD） | PB7，UART1 RX | 14 |
| R（RXD） | PB6，UART1 TX | 13 |

开发板排针位置见 [TI 开发板手册，图 2-10](https://www.ti.com/lit/ug/slau873e/slau873e.pdf)。

## 导入和构建

在 CCS 的 **Import Projects** 中选择本目录下的 `motionRig.projectspec`，导入后构建 **Debug**。导入会把源码复制进所选 CCS 工作区，后续在导入副本内修改 C 文件时，用该副本重新构建。若要改本目录的源文件并构建，可直接在本目录运行 `.\Build.ps1`，它生成带调试符号的 `build\motionRig.out`。脚本默认使用本机 MSPM0 SDK 2.11.00.07、SysConfig 1.28.0 和 TI Arm Clang 4.0.3 LTS，路径可用脚本参数覆盖。

## 无线串口输出

上电运行后，UART1 从 PB6 每 100 ms 主动发送一行 ASCII 数据，以 CRLF 结尾。无线模块的 R（RXD）接 PB6，G 接公共地。电脑打开无线 USB 接收端的串口（115200、8N1、无流控），选择文本显示，即可接收。停机档也会输出，无需电脑先发命令。

每行三列，依次是目标速度（计数/秒）、最近 100 ms 内的平均实测速度（计数/秒，反转为负）和 PWM 占空比（千分比，250 表示 25%）。目标速度最多显示一位小数。静止停机时会反复收到 `0,0,0`；手转时，如果 100 ms 内净增加 12 个计数，对应行就是 `0,120,0`。CCS 中的 `speed_measured_cps` 仍显示 10 ms 控制周期的测量值。

双向无线模块还可从电脑向 PB7 发档位指令，收到的有效指令以单独一行回显。

## 第一次调试

1. 在 CCS 启动调试并让固件运行，打开 **Expressions**。串口终端选择无线模块对应的串口，模块 UART 侧和终端均设为 **115200、8N1、无流控、ASCII 文本模式**。发送字符 `0` 停机，`1`、`2` 选择上表对应档位。固件收到有效数字后单独回显一行，输入中的回车和换行会被忽略。需要静止检查无线链路时，关闭终端本地回显，发送 `0` 检查回传的 `0` 和遥测 `0,0,0`。
2. 先发 `0`，沿期望正转方向手转输出轴，观察 `encoder_count_raw` 是否增加，`speed_measured_cps` 是否出现正值。若方向相反，断电后对调 EA、EB，再复查。确认信号有计数后再闭环试转。
3. 保持停机，在 `speed_targets_cps` 中查看两个档位的目标。数组从 0 开始，二档 500 对应 `speed_targets_cps[1]`。选择档位后观察串口的目标、实测速度和 PWM。
4. 同时观察目标、实测速度和 PWM。先用 `speed_kp` 调整响应，再逐步加 `speed_ki` 消除稳态误差；需要抑制振荡时再试 `speed_kd`。若占空比已到限幅而速度仍不足，先核对编码器方向和机械负载。在线写入的参数保存在 RAM，复位恢复源码初值。
5. **暂停 CPU、命中断点或结束调试前，先发 `0` 并确认 `speed_gear`、`speed_duty_permille` 均为 0。** CPU 暂停后无法处理串口，硬件 PWM 可能维持原输出。若探针只支持暂停时修改变量，先按上述方法停机，改好参数再继续运行并选档。

| CCS 表达式 | 用途 |
| --- | --- |
| `speed_kp`、`speed_ki`、`speed_kd` | 500 档可写参数，初值 0.14、3.2、0；输出单位为千分比，时间单位为秒 |
| `speed_kp_250`、`speed_ki_250`、`speed_kd_250` | 250 档独立参数，初值 0.1、12、0 |
| `speed_targets_cps[0..1]` | 两个独立目标，在 Expressions 中用具体下标 |
| `speed_gear_limits_permille[0..1]` | 各档 PWM 上限（千分比），下标与档位目标相同 |
| `speed_limit_permille` | 全局 PWM 上限（千分比）。控制器取全局上限和对应档位上限中的较小值 |
| `speed_gear`、`speed_target_cps` | 当前档位和当前目标 |
| `encoder_count_raw`、`speed_measured_cps` | 16 位编码器计数、带方向的速度 |
| `encoder_invalid_transitions` | 上电后观测到的双相同时跳变次数，合法单步序列时保持不变 |
| `speed_duty_permille` | 实际下发的 PWM 千分比 |

## 速度单位与低速调试

EA 和 EB 在同一 GPIO 端口，两相的上升沿与下降沿均触发中断。每次中断同时读取两相电平，固件按 PB2 领先 PB3 为正方向，一个完整正交周期累加 4 个计数，反向时减 4。若两相在两次读取之间都改变，当前跳变不计数，并以新相位继续解码。高速时要用已知圈数校验计数，并结合 `encoder_invalid_transitions` 判断是否漏边沿。

速度环每 10 ms 读取一次软件累计的 16 位计数，按带符号的计数差处理正反转和回绕。每个采样窗内 1 个计数对应 100 计数/秒，所以低速时单次读数会跳动，可连续观察多个周期。PID 对实测速度求微分并滤波，输出带积分抗饱和，停机时清除控制器状态。

需要 RPM 时，在停机档沿同一方向手转输出轴若干整圈，用原始计数的总变化量除以圈数得到每圈计数。计数器在 65535 后回到 0，跨界时按 65536 补偿。换算关系为 **目标计数/秒 = 输出轴 RPM × 输出轴每圈计数 / 60**。

## 当前开发进度

当前版本完成 LP-MSPM0G3507 与 D153C 的 PWM 驱动、GPIO 双边沿四倍频编码器计数、100 Hz 速度闭环、10 Hz 无线遥测和 S2 去抖切档。可选速度为 250、500 编码器计数/秒，上电停机，按键循环和串口共用档位。运行中零输出使用短路制动，以减轻摆臂重力导致的顺势超速。

250 档独立 PID 已经过实机对比并写入固件。2026-11-30 烧录后的 8 秒复测中，启动 1 秒后的 70 个采样平均为 251 计数/秒，范围为 230～270，其中 65 个采样落在目标 ±5% 内。此结果对应当时的摆臂、供电和负载条件。测速遥测采用 100 ms 计数窗，显示分辨率为 10 计数/秒。

500 档沿用原参数，烧录后功能复核的稳态平均为 490.5 计数/秒，范围为 430～540。两档均以速度与 PWM 连续归零结束试验。此前 1000～2500 档的参数保留在源码注释中，当前选档范围为停机、250、500。

## 源码与验证记录

| 路径 | 内容 |
| --- | --- |
| `main.c` | 编码器 ISR、控制周期、按键切档、串口档位与遥测 |
| `board.h` | PWM、方向、短路制动与待机输出 |
| `speed_control.c`、`speed_control.h` | 两档目标、独立 PID 参数、限幅与积分抗饱和 |
| `motionRig.syscfg` | 引脚、20 kHz PWM 与 UART1 配置 |
| `motionRig.projectspec`、`makefile.defs`、`Build.ps1` | CCS 导入、链接配置与本机构建 |
| `build/tuning/five-control-test.c` | 当前两档映射、已移除档位、PWM 限幅与停机回归，沿用原测试文件名 |
| `build/tuning/button-cycle-test.c` | 真实前台与 SysTick 逻辑的按键、串口交互及制动输出模拟 |
| `build/telemetry-host/ti_msp_dl_config.h` | 本机回归测试使用的硬件模拟头文件 |
| `output/pdf/Red-circle-and-square-60mm-A4.pdf` | A4 目标图，红圆直径与红方形边长均为 60 mm |

保留的原始实测记录如下，时间戳为主机接收时间，速度单位为编码器计数/秒，PWM 单位为千分比。

- [250 档原参数基线](build/tuning/low250-base-20261130-192402-652.csv)
- [250 档最终固件复测](build/tuning/low250-flashed-final-20261130-193248-988.csv)
- [500 档最终固件功能复核](build/tuning/low500-flashed-check-20261130-193306-223.csv)

在 Visual Studio 的 Developer PowerShell 中，从项目根目录执行以下命令可运行本机逻辑测试。

```powershell
Push-Location build/tuning
cl /nologo /W4 /std:c11 five-control-test.c ../../speed_control.c /Fe:five-control-test.exe
if ($LASTEXITCODE -ne 0) { throw 'Controller test compilation failed' }
./five-control-test.exe
if ($LASTEXITCODE -ne 0) { throw 'Controller test failed' }
cl /nologo /W4 /std:c11 /I../telemetry-host button-cycle-test.c ../../speed_control.c /Fe:button-cycle-test.exe
if ($LASTEXITCODE -ne 0) { throw 'Button test compilation failed' }
./button-cycle-test.exe
if ($LASTEXITCODE -ne 0) { throw 'Button test failed' }
Pop-Location
```

实机调试通过 CCS 导入工程后连接 XDS110，按前述步骤操作。SDK、编译器和 SysConfig 需单独安装，默认版本与路径见构建章节。打印目标图时选择 A4、实际大小或 100% 缩放，打印后用直尺复核 60 mm 边长。
