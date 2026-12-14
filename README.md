# 室内四旋翼无人机定点投放与指定着陆

![无人机整机照片](assets/airframe.jpg)

STM32F103 任务板接收 NRF24 基站广播，将 A–D 目标转换为 PX4 本地坐标，并按任务阶段发送位置设定点。定位由 MicoVIO 和下视测距提供。任务板经 UART5 和 HC-12 向 Python 地面站发送 16 字节遥测帧。

[查看项目视频](assets/project-demo.mp4) · [实机联调与坐标表](docs/integration.md) · [PX4 参数核对表](docs/px4-parameters.md) · [遥测协议](docs/telemetry.md)

## 无硬件演示

使用带 Tkinter 的 Python 3。在仓库根目录运行以下命令，然后在窗口里勾选 **模拟数据**。

```powershell
python -m pip install -r ground_station/requirements.txt
python ground_station/ground_station.py
```

运行 `python ground_station/protocol.py` 可执行遥测协议自检。连接真机遥测转接器时，地面站使用对应串口和 9600 波特率。

## 编译 STM32 固件

1. 准备 Keil MDK、ARM Compiler 5（原工程为 5.06 update 5）及 STM32F1xx Device Family Pack（原工程记录为 2.2.0）。
2. 获取 [ST STM32F10x 标准外设库 STSW-STM32054](https://www.st.com/en/embedded-software/stsw-stm32054.html)，使用 V3.5.0。可用已取得的原 Keil 工程目录作为依赖来源。运行 `python firmware/setup_sdk.py <SDK或原Keil工程路径>`，恢复编译需要的本地依赖。
3. 在 Keil 中打开 `firmware/project.uvprojx`，执行 Rebuild。查看 [实机联调说明](docs/integration.md) 了解飞控连接、坐标、舵机和遥控接管。

## 发布范围

固件采用实机联调工程，默认 `MISSION_ENABLED=0`。实机任务涉及场地轴向校准、飞控参数和遥控接管验证。仓库附有项目参数核对表，完赛飞控的可导入参数快照待归档。项目视频用于展示原项目，未绑定本发布包的固件和参数版本。

原项目一轮遥测联调记录为 314 帧、零丢包、零坏帧。无桨台架手抬约 30 cm 时，PX4 本地高度变化约 30 cm。这两项记录分别对应单次链路测试和台架测距验证。

自有软件源码使用 [MIT](LICENSE)。第三方依赖及其适用范围见 [第三方声明](THIRD_PARTY_NOTICES.md)。
