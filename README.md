# SmartSorter F407

**唯一开发位置：`E:\STM32_VSCode_workplace\SmartSorter_F407`。**

在这里写代码、测试、编译和调试。旧 `E:\2027工创赛\电控\firmware` 仅为归档，不再修改或向本工程复制代码。

## 从哪里开始

- [工程概览](工程概览.md)：目录、职责、当前实现与占位、开发顺序。
- [日常开发](docs/日常开发.md)：测试、构建、协作与提交方式。
- [单源迁移记录](docs/单源迁移记录.md)：迁移范围与验证。
- [历史资料说明](docs/history/README.md)：旧接口说明、旧接入文档和来源。

## 当前功能边界

现有App/Comm/Bsp代码仍为通信台架阶段。Services、Config、vision_client、screen_client、tjc_protocol与sorting_task的新增骨架是PLANNED，未加入构建，没有运行功能。

真实X5驱动、SHOWN闭环、视觉握手、任务关联、复检箱号和分箱权等仍需实现/修复。PC模拟通过不能当成真实整机验收。

## 常用操作

在工程根目录PowerShell执行：

```powershell
.\tests\build_and_run.ps1
cmake --build --preset Debug
```

Debug构建依赖已有STM32Cube工具链与CMake配置。主机测试依赖本机MinGW GCC；失败时先看错误信息，不能运行旧exe冒充本次测试通过。

CubeMX配置、烧录与真实硬件操作由电控负责人管理。新.c完成实现和测试后再显式加入构建。
