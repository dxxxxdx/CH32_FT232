//
// Created by dxxdx on 2026/9/8.
//

#include "jtagManager.h"
#include "jtagGowinFlash.h"

static void jtag_clear_parser(JtagMpsseState *state);

/* 将静态内核恢复到初始解析状态并清空两侧队列，不修改 GPIO 配置或电平。 */
void JTAGManager_Init(const JTAGManager *const self)
{
    JTAGManager_Reset(self);
}

/* 统一丢弃旧输入、旧回复和未完成的 MPSSE/Gowin 事务，供主机复位或清空请求使用。 */
void JTAGManager_Reset(const JTAGManager *const self)
{
    JTAGManager_RxPurge(self);
    JTAGManager_TxPurge(self);
}

/* 丢弃 RX 的同时作废半条 MPSSE 命令和 Gowin 暂存，避免缺少前缀后继续输出。 */
void JTAGManager_RxPurge(const JTAGManager *const self)
{
    /* 半条 MPSSE 命令依赖已经丢弃的前缀，必须和输入队列一起作废。 */
    jtag_clear_parser(&self->state->mpsse);
    JtagGowinFlash_Reset(self);
    JtagRingBuffer_Clear(self->config->rx);
}

/* 丢弃尚未交付 USB 的裸回复；调用前外层应结束对这些队列片段的借用。 */
void JTAGManager_TxPurge(const JTAGManager *const self)
{
    JtagRingBuffer_Clear(self->config->tx);
}

/* 回到等待 opcode 的相位，作废长度和参数计数；旧参数数组随计数清零而失效。 */
static void jtag_clear_parser(JtagMpsseState *const state)
{
    state->remaining = 0U;
    state->phase = JTAG_MPSSE_COMMAND;
    state->opcode = 0U;
    state->argument_count = 0U;
    /* 参数数组随 argument_count 失效，下次接收会覆盖，不做无意义清零。 */
}
