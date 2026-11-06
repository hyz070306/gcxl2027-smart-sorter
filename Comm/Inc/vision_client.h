/**
 * @file vision_client.h
 * @brief 视觉会话接口预留
 * @status PLANNED：尚无实现，未接入编译或运行。
 * 待实现：请求与视觉会话状态；BEGIN/SCAN/VIEW/DONE/SHOWN；CRC后字段与job/oid校验；原SEQ重传；重启识别与事件通知。
 * 约束：复用现有link/protocol。DONE,FAIL释放当前件后保留本轮；ABORT取消会话。启动/恢复语义等待视觉确认，未确认不得自动放行。
 * 接口在实际实现与测试时确定，本文件暂不声明可调用函数。
 */
#ifndef SMARTSORTER_COMM_VISION_CLIENT_H
#define SMARTSORTER_COMM_VISION_CLIENT_H

/* TODO: 在这里定义本模块类型和接口，不要引入上层依赖。 */

#endif /* SMARTSORTER_COMM_VISION_CLIENT_H */
