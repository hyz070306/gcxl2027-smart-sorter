# SmartSorter F407

**唯一开发位置：`E:\STM32_VSCode_workplace\SmartSorter_F407`。**

在这里写代码、测试、编译和调试。旧母本和快照现存于 `E:\2027工创赛\电控\99_归档_20261106`，不再修改或向本工程复制代码。

## 从哪里开始

- [工程概览](工程概览.md)：目录、职责、当前实现与占位、开发顺序。
- [2026-11-08阶段总结](docs/阶段总结_20261108.md)：本阶段提交范围、验证证据及下一步。
- [日常开发](docs/日常开发.md)：测试、构建、协作与提交方式。
- [单源迁移记录](docs/单源迁移记录.md)：迁移范围与验证。
- [视觉通信第一版](docs/视觉通信第一版.md)：接口、模块测试、尚未接入App的边界及待确认项。
- [历史资料说明](docs/history/README.md)：旧接口说明、旧接入文档和来源。

## 当前功能边界

箱号账本与任务反馈修正已落地：App使用视觉指定box，校验失败报错停车，复检更新最终box，过滤跨任务迟到帧，入盒计数按件闩锁。主测试1380项、App非模拟131项及模拟110项检查、独立动作中止测试通过；详见 [阶段总结](docs/阶段总结_20261108.md)。

现有App/Comm/Bsp运行流程仍为通信台架阶段。vision_client第一版已实现、独立测试通过并加入CMake编译，**App尚未切换使用它**。protocol已迁到Comm，协议容量宏已迁到Config/protocol_config.h。其余Services、Config配置骨架、screen_client、tjc_protocol与sorting_task仍未实现。

真实X5驱动、SHOWN闭环、视觉握手恢复、异常任务释放和新client接入仍需完成。PC模拟通过不能当成真实整机验收。

## 常用操作

在工程根目录PowerShell执行：

```powershell
.\tests\build_and_run.ps1
cmake --build --preset Debug
```

Debug构建依赖已有STM32Cube工具链与CMake配置。主机测试依赖本机MinGW GCC；失败时先看错误信息，不能运行旧exe冒充本次测试通过。

CubeMX配置、烧录与真实硬件操作由电控负责人管理。新.c完成实现和测试后再显式加入构建。
