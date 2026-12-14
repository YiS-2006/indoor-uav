# PX4 参数核对表

适用设备为 MicoAir743v2，历史记录的固件为 PX4 1.15.4。以下来自 12 月 10 日交接包、12 月 11 日总结和此前只读回读。完赛飞控参数尚未取得。这是一份逐项核对表，实机联调须逐项和实际飞控核对后再应用。

| 模块 | 参数或 QGC 设置 | 项目记录与核对方式 |
|---|---|---|
| 任务板通信 | TELEM1 MAVLink，115200，Onboard | 记录对应 719 的 H5/UART4。核对实际端口、功能和波特率 |
| 定位通信 | TELEM2 MAVLink，921600，Onboard | 核对 MicoVIO 数据持续更新 |
| 测距定高 | EKF2_HGT_REF=2，EKF2_RNG_CTRL=2 | 12 月 11 日总结记录值。核对 EKF 状态，并通过拆桨手抬核验测距及本地 NED z 的方向和变化量 |
| 外部视觉 | EKF2_EV_CTRL=9 | 12 月 11 日记录的水平位置和航向配置。安装偏移以实际测量为准 |
| 垂直速度环 | MPC_Z_VEL_I_ACC=0.2 | 12 月 11 日最后记录的试调值。完赛值待实际导出确认 |
| 悬停与限幅 | MPC_USE_HTE=0，MPC_THR_HOVER=0.46，MPC_THR_MAX=0.75，MPC_Z_VEL_MAX_UP=0.5，MPC_TILTMAX_AIR=30 | 12 月 11 日最后记录的试调值。逐项对照最终导出 |
| 降落 | COM_DISARM_LAND | 早期实测为 0。使用 PX4 Land 并等待自动上锁的固件，需要与实际验证过的着地及上锁配置配套 |
| 板外失联 | COM_OF_LOSS_T、COM_OBL_RC_ACT | 历史读数为 1.0 s 和 Position。记录完赛采用的动作和验证结果 |
| 遥控 | COM_RC_IN_MODE、RC_PORT_CONFIG、RC_INPUT_PROTO、RC_CRSF_PRT_CFG | 核对 RC 通道、模式开关和人工接管，保存最终实际值 |
| 执行器 | MAIN1–4 采用 DShot300 | 对应项目记录中右前 Motor 1、左后 Motor 2、左前 Motor 3、右后 Motor 4。以拆桨逐路结果为准 |
| 电池 | 电池源、校准、低电量阈值与保护动作 | 历史有电量误报及临时阈值调整，发布配置需要实测校准结果和最终保护设置 |

完赛版请在 QGC 参数页执行“保存到文件”，与 Keil 源码版本、ULog 和现场验收记录一并归档。保留这份表作为参数差异说明。

## 实机任务新增核对项

- 实机程序要求从 UART4 收到飞控 1/1 的 HEARTBEAT、LOCAL_POSITION_NED 和 EXTENDED_SYS_STATE，并收到系统 1 的下视 DISTANCE_SENSOR。程序会在待机且上锁时请求相应消息流。请在现场对照 H5 所接的 TELEM1 实测消息频率。
- 对照完赛配置核验 PX4 Land 模式、COM_DISARM_LAND、COM_OF_LOSS_T、COM_OBL_RC_ACT 和遥控模式开关。此状态机交接 Land 后等待飞控的着地与上锁回报，程序异常时撤销设定点流，由 PX4 配置决定后续行为。
- 现场确认舵机的 PC6 输出、实际闭合与释放行程，以及场地轴向和起点。相关启动条件见 README.md。

