# 配置目录

protocol_config.h已接管通信帧长、字段容量和去重窗口宏；App/Inc/app_config.h通过include兼容引用。其余配置文件仍为预留，Bsp参数和CubeMX生成配置继续生效。vision_client超时通过vision_config_t独立传入。

未来按 board / machine / protocol / build 分别迁移，每个参数只保留一个生效定义。不要同时在新旧配置写两份数值。
