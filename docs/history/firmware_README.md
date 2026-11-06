# SmartSorter F407 固件框架

> 历史存档：下文保留旧母本时期的记录。原“先改母本”规则已停用，当前在工程根目录开发。

> 当前说明请看 [工程概览](../../工程概览.md)；下文仅供历史回查。

> 目标工程：`E:\STM32_VSCode_workplace\SmartSorter_F407`（STM32CubeMX + CMake + VSCode）
> 仓库：github.com/hyz070306/gcxl2027-smart-sorter（私有）
> **本目录是固件源头的"母本"**：改完复制进工程编译；工程里的同名文件不要直接改（会被下次复制覆盖），改动请回到这里改。

## 协作分工（多 AI + 人类）

| 角色 | 负责范围 | 约定 |
|---|---|---|
| **电控负责人（本工程作者）** | CubeMX 配置（.ioc 唯一决策人）、烧录、硬件实测、git push | **任何 AI 不得未经允许改 .ioc** |
| **程硕琰（队长）** | 视觉侧、申购表 | 申购表文件名含其名，不代表其负责电控 |
| **GLM（ZCode，本会话）** | 固件三层（App/Comm/Bsp）源码维护、集成补丁、编译与上板联调、主机测试 | 本 README 的"GLM 工作记录"节 |
| DeepSeek | 早期方案分析（`01_综述`、采购清单分析）、视觉接口文档对接 | 产物在 `01_方案与接口/` |
| Codex (GPT) | 架构复核、目录骨架与工程概览；历史 BOM 脚本 | 本次仅建立框架，不改现有运行逻辑与 .ioc |

**共同约定**：谁改了什么，在各自负责的文档里留一行记录；跨边界的发现（如引脚冲突、协议变更）写进 `00_电控索引.md` 的变更记录。

## 当前状态（2026-11-05，GLM + DeepSeek 更新）

| 层 | 内容 | 状态 |
|---|---|---|
| `App/` 协议、状态机、分箱、屏显模型 | 完整实现 + Phase 1 修复（P0-1/P0-4/P1-4）+ `proto_selftest` 栈 272 B | ✅ 主机 **522** 项全过；已并入工程并编译通过，上板待复测 |
| `Comm/link` | 完整实现（IO 注入）+ `fr` 改 static（栈安全） | ✅ 主机 522；已并入工程，上板待复测 |
| `App/app_main.c` | 粘合层 + 串口错误观测 + `BSP_BENCH_MIRROR` 闸门 | ✅ 已并入工程并编译通过 |
| `Bsp/` 8 个模块 | uart 实测通过 + 错误恢复（P0-3，待上板验）；motor/stepper/servo/sensor/light/motion 为桩（`BSP_STUB_MOTION=1`） | ✅ 串口部分上板（旧版），电机部分待接线 |

**Phase 1 修复版已并入 `SmartSorter_F407` 并编译通过（2026-11-05 17:45，RAM 5.40% / FLASH 2.70%）；上表“上板”数据仍来自旧版，需重新烧录复测。**

**一句话**：双串口（视觉 USART6 + 屏幕 UART5）已上板闭环验证；电机/传感器等硬件驱动以桩形式就位，等 CubeMX 配 TIM 后拨回 `BSP_STUB_MOTION=0` 激活。

## GLM 工作记录（本目录 + 工程）

- **2026-11-04**：修复 5 处固件 bug（`bsp_uart.c` Receive_IT 双重取址、`bsp_stepper.c` 缺 TIM8 更新回调、`bsp_sensor.c` ADC 采样周期不足、`app_main.h` 注释嵌套、`app_main.c` u16 重复声明）；把 App/Comm/Bsp 接入 CubeMX+CMake 工程（CMakeLists 源列表、main.c 三行、syscalls printf 重定向）；设计 `BSP_STUB_MOTION` 联调开关；加 START 串口后门 + TX 镜像；接通 verify/shown 两处 TODO；实测闭环通过并推送 GitHub（commit `66ee202`、`aa6722e`）。
- **教训存档**：①手改 .ioc 的带空格键名（如 `TIM1.Channel-PWM Generation CH1`）必须 `\ ` 转义，否则 CubeMX 静默丢弃；②`RCC.PLLQ` 是数字不是枚举（`RCC_PLLQ_DIV7` 宏不存在）；③CubeMX 开着时外部改 .ioc 会被旧缓存覆盖。**.ioc 从此只由用户在 GUI 操作**。
- **遗留**：SHOWN 命令帧在闭环测试中未观测到（待查）；SHOW 中文名在终端显示乱码（显示编码问题，非数据问题）；软复位（`-rst`）偶发不启动，烧录后手动按复位。

## DeepSeek 工作记录（2026-11-05 接手 Phase 1 收尾）

- **栈修复**：`App/Src/protocol.c` 的 `proto_selftest()` 把 `fr`/`buf`/`buf2` 改 static。ARM `-fstack-usage` 实测帧 **1384 B → 272 B（-O1）/ 280 B（-O0）**；工程 `.ld` 的 `_Min_Stack_Size` 随后由 0x400 提到 **0x800**（`-O0` 峰值约 0.9–1.0 KB）。`example/bad/disp` 必须保持局部——`proto_parse()` 会就地改写。
- **回归测试**：`tests/test_integration.c` 新增“`proto_selftest` 连续调用两次”，防止有人把示例报文也改 static 后第二次解析失败。总数 520 → **522**。
- **P0-2 落地**：`App/Inc/app_config.h` 新增 `BSP_BENCH_MIRROR`（默认 `BSP_STUB_MOTION`）；`app_main.c` 的视觉帧镜像、启动注入、`SHOW`、自检、`[UART-ERR]` 全部挂到该宏下。接真屏时把它置 0，UART5 上不再有任何应用层输出。
- **并入工程**：6 个源文件复制进 `SmartSorter_F407`（逐文件 SHA256 一致）；`Core/Src/syscalls.c` 过期注释（USART3/PB10/PB11）改为 UART5/PC12/PD2；`.ld` 栈改 0x800。`cmake --build` 通过：RAM 7072 B（5.40%）、FLASH 28360 B（2.70%），`_sstack=0x2001F800`。**未提交 git、未烧录**。
- **验证**：主机 `checks=522 failures=0`、`-Werror -pedantic` 零告警；arm-none-eabi-gcc 单文件编译 `bsp_uart.c`/`link.c`/`protocol.c`/`app_main.c`（`BSP_BENCH_MIRROR=0/1`）均零告警；整工程 Debug（-O0）构建通过。
- **未做**：P1-1 握手、屏驱动仍未开始；上板验证（拔插线、12 件）待烧录。

## 目录

```
firmware/
├── README.md            本文件
├── INTEGRATE.md         如何接进工程（先读这个）
├── docs/
│   ├── 代码框架.md       分层、数据流、状态机、时序
│   └── 接口约定.md       单位、超时、错误码、帧格式
├── integration/
│   ├── CMakeLists.snippet.txt   粘到工程顶层 CMakeLists.txt
│   └── main_patch.txt           粘到 Core/main.c 的三个 USER CODE 区
├── App/{Inc,Src}        应用层（纯 C，除 app_main 外都不依赖 HAL）
├── Comm/{Inc,Src}       链路层（纯 C，IO 函数指针注入）
├── Bsp/{Inc,Src}        板级层（唯一出现 HAL 的地方）
└── tests/               主机侧单元测试
```

## 跑测试

```powershell
cd 'E:\2027工创赛\电控\firmware\tests'
.\build_and_run.ps1
```

需要 `gcc`（本机已有 `C:\Program Files\mingw64\bin\gcc.exe`）。全部通过会打印 `ALL TESTS PASSED`。

测试覆盖：

| 用例 | 覆盖内容 |
|---|---|
| `protocol` | CRC 标准向量、视觉文档 8 条报文逐字节比对、坏 CRC 拒绝、缺字段、组帧往返 |
| `boxmap` | 同类复用、不同类分不同盒、盒满 4 件跳过、第 7 类跳过、越界保护 |
| `link` | 半包、粘包、重复 SEQ 去重、坏 CRC 丢弃、超长行、原样重发 |
| `display` | 中文名十六进制解码（"红色正方体A"）、四项完整性检查 |
| `statemachine` | 上电→回零→待机、12 件连跑、识别超时复拍、投放超时 FAULT、单件预算、看门狗 |

## 下一步

1. 按 [INTEGRATE.md](INTEGRATE.md) 在 CubeMX 里开外设 → 把 `App/Comm/Bsp` 复制进工程 → 贴 CMake 片段和 main.c 三行 → 编译。
2. 编译过了就逐条点亮 BSP（M2 里程碑），每个模块有对应的 `bsp_xxx_init()` 可以直接调。
3. 全部点亮后跑 M4：真实视觉 + 单件闭环。

## 约定

- **不要**在 `App/`、`Comm/` 里 include `stm32f4xx.h`，这是分层红线（测试会编不过）。
- 所有"现场可能要改的数字"集中在 `App/Inc/app_config.h`。
- BSP 里所有需要标定的常量集中在各 `.c` 文件顶部，加 `TODO` 注释。
