/**
 * @file vision_client.c
 * @brief 视觉会话实现预留
 * @status PLANNED：注释占位，未加入CMake，无运行功能。
 * 待实现：请求与视觉会话状态；BEGIN/SCAN/VIEW/DONE/SHOWN；CRC后字段与job/oid校验；原SEQ重传；重启识别与事件通知。
 * 约束：复用现有link/protocol。DONE,FAIL释放当前件后保留本轮；ABORT取消会话。启动/恢复语义等待视觉确认，未确认不得自动放行。
 * 完成接口、实现、主机测试后，显式加入构建并接入App。
 */
