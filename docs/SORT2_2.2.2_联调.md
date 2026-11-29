# SORT2 2.2.2 视觉串口联调

F407 使用 USART6，X5 使用 UART5，两路各 115200 8N1。F407 与 MaixCAM 同时换到 2.2.2。每条帧保持原 CRC 和 CRLF，帧头序号用四位十六进制，ACK 的请求号字段用十进制。

## 单轮合同

- 回零完成且收到兼容 HELLO 与匹配的 SYNC ACK 后允许启动。BEGIN ACK 到达后发送第一条 SCAN。视觉进程已有轮次时拒绝 SYNC。
- 顶视 OK 才可校验箱号并抓取。确认入盒即增加本地箱账，之后发 DONE OK。视觉只对该件计一次数并回 DISPLAY2。F407 按箱号、件数、图号和名称校验，并更新 X5 四项。收到屏的四条成功回执后，发送 SHOWN。视觉回 ACK,请求序号,SHOWN 后才结算显示完成。
- 丢包后相同请求最多原帧重传一次。LOW_CONF 或 NO_SAFE_PICK 收到 RELEASED 后可以新 oid 复拍一次。提前 NO_OBJECT 或其他顶视拒绝先释放再停。提前 ROUND_COMPLETE 按计数不一致停。VIEW 在本版本关闭。
- 已夹持、入盒不明、重启或超时走故障停机。X5 故障不撤销已确认入盒数。第 12 件 SHOWN 确认后保留最后一屏并结束，不发第 13 次 SCAN。复位前人工核对实物和两端账本。
- 视觉采集、等待 DONE、等待 SHOWN 分别为 2500、10000、4000 ms。F407 自首次 SCAN 和首次 DONE 发送起保守计算相应窗口，重传不延长。应用还有 14500 ms 单件上限，复拍沿用首次扫描的单件起点。

## 电脑回归与三板台架

1. 电控运行 `tests/build_and_run.ps1`。运行 `tests/build_vision_peer.ps1 -Compiler <gcc.exe 完整路径>` 构建跨语言回放工具。视觉副本运行 `python -B -m unittest discover -s tests` 及 `python -B verify_c_peer.py --runner <peer_runner_bench.exe>`。
2. 用 `cmake --preset Debug-VisionBench` 和 `cmake --build --preset Debug-VisionBench` 得到台架固件。保持模拟机构、真实 X5，断开执行器动力。连接 Maix A19 TX 到 F407 PC7 RX，F407 PC6 TX 到 Maix A18 RX，共地，双方为 3.3 V TTL。然后在视觉 `v2.2.3` 的台架运行副本中启用 `ALLOW_SIMULATED_OK`，从 MaixVision 运行 `bench_maix_direct.py`。看到心跳后复位 F407，脚本在回复 `SYNC` 后自动发送 `START`。X5 已验证资源 2 为红色正方体，台架用这一个画面验证管线，逻辑上仍给 1、3、5 号箱各四件。
3. 先记录前两件，再继续到 12。预期首个 SCAN 返回 LOW_CONF，看到 FAIL、RELEASED 后才有新 oid。检查 DISPLAY2 累计从 1 到 12、四条屏确认、每件 SHOWN ACK、三箱各四件及正常终态。复跑时可通过串口中转丢指定回执，核对重传原帧；运行中分别断开 X5、重启视觉和重启 F407。采集原帧与屏幕或调试器状态，记录每项结果。
4. 正式视觉使用 `SORT2` 身份和正式图片编号表。固件按默认 Debug 构建拒绝 BENCH。启用真实机构前填写实测的 `SORT_PICK_X_MIN/MAX`、`SORT_PICK_Y_MIN/MAX`，验证路径、光电判据和机构安全。模型、实装标定、字库和正式图片资源完成后再做正式模式复验。

## 2026-11-29 实机结果

三板在模拟机构模式下跑完 12 件。首件低置信度经释放和复拍后通过，双方累计均为 12，1、3、5 号箱各 4 件。最后一笔四条 X5 回执和视觉 SHOWN 确认均收到，F407 进入 `SM_DONE`。运行中丢包、屏幕断线、单边重启和正式识别仍待实机复验。 [阶段总结与复跑记录](阶段总结_20261129.md)
