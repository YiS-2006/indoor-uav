# 第三方依赖

| 组件 | 来源及使用方式 |
|---|---|
| STM32F10x 标准外设库 V3.5.0、启动文件及工程模板 | STMicroelectronics。通过 STSW-STM32054 或有权使用的原工程单独取得。运行 firmware/setup_sdk.py 补齐本地依赖。 |
| Cortex-M3 CMSIS 旧版核心文件 | ARM。随对应版本的 STM32F10x 标准外设库取得，保留其原始声明。 |
| Keil MDK、ARM Compiler、STM32F1xx DFP | 按供应方许可独立安装。 |
| PX4 / QGroundControl | 固件运行和飞控地面配置依赖。从对应官方项目获取。 |
| Python / Tkinter / pyserial | 地面站运行依赖，通过 Python 安装和依赖清单取得。 |

根目录 MIT 许可适用于作者拥有授权的项目软件源码。第三方组件各自适用其上游条款。媒体文件用于项目展示。
