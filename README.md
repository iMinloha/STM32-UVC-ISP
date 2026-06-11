# ARMVision — STM32H750 智能视觉平台

基于 STM32H750XBHX 的嵌入式视觉系统，集成 OV5640 摄像头、硬件 JPEG 编码、USB UVC 视频流输出、以及可选的软件 ISP 管线（黑电平校正、3A 自动控制、色彩校正矩阵）。

## 硬件平台

| 组件 | 型号/规格 |
|------|-----------|
| MCU | STM32H750XBHX (Cortex-M7 @ 480MHz, 32MB QSPI Flash, 288KB SRAM) |
| 外部 SDRAM | 16MB @ 0xC0000000 (FMC 接口, 32-bit 数据宽度) |
| 摄像头 | OV5640 (5MP), DVP 8-bit 并行接口, 320×240 RGB565 |
| USB | OTG FS, UVC 1.5 (USB Video Class) |
| 串口 | USART1 (PA9/PA10, 115200 8N1, printf 重定向) |
| 调试 | SWD 接口, PC13 LED (心跳指示) |

## 摄像头引脚连接

| STM32 引脚 | 功能 | STM32 引脚 | 功能 |
|------------|------|------------|------|
| PC6 | DCMI_D0 | PC7 | DCMI_D1 |
| PG10 | DCMI_D2 | PG11 | DCMI_D3 |
| PE4 | DCMI_D4 | PD3 | DCMI_D5 |
| PE5 | DCMI_D6 | PE6 | DCMI_D7 |
| PA4 | DCMI_HSYNC | PG9 | DCMI_VSYNC |
| PA6 | DCMI_PIXCLK | | |
| PG2 | SCCB SCL | PG3 | SCCB SDA |
| PG7 | OV5640_PWDN | | |

## 存储器布局

```
0x90000000 ─────────────────── QSPI Flash (32MB): 代码 + 只读数据
0x24000000 ─┬─ Camera_Buffer0 (153,600 bytes) ─┐
            ├─ Camera_Buffer1 (153,600 bytes) ─┤ 三重缓冲 (AXI SRAM 512KB)
            └─ Camera_Buffer2 (153,600 bytes) ─┘
0x30000000 ─────────────────── RAM_D1 (288KB): .data, .bss, 堆(32KB), 栈(16KB)
0xC0000000 ─┬─ 显示帧缓冲 (4MB)
            ├─ USB 缓冲区 (4MB)
            └─ TLSF 动态堆 (8MB) ─ ram_alloc / ram_free
```

## 固件架构

### FreeRTOS 任务

| 任务 | 优先级 | 堆栈 | 功能 |
|------|--------|------|------|
| LedFlowTask | Normal | 128 words | LED 心跳闪烁 (50ms 周期) |
| testTask | Normal | 512 words | 主流水线：ISP → JPEG 编码 → USB UVC 发送 |

### 中断优先级

| 中断 | 优先级 | 处理内容 |
|------|--------|----------|
| DCMI | 5 | 帧捕获完成回调 |
| OTG_FS | 5 | USB UVC 等时传输 |
| DMA2_Stream7 | 6 | DCMI DMA 完成 |
| JPEG | 6 | 硬件 JPEG 编码回调 |
| SysTick | 15 | FreeRTOS 滴答 |

### 启动流程

```
Power-On → ExitRun0Mode → SystemInit → main()
  ├─ MPU_Config (AXI SRAM + SDRAM 可缓存)
  ├─ 使能 I-Cache / D-Cache
  ├─ SystemClock_Config (HSE 25MHz → PLL → SYSCLK 480MHz)
  ├─ 外设初始化 (GPIO, DMA, FMC/SDRAM, USART, I2C, SPI, RNG)
  ├─ DCMI 初始化 (8-bit 并行, 硬件同步)
  ├─ JPEG 硬件编码器初始化
  ├─ USB Device 初始化 (UVC 类注册)
  ├─ FreeRTOS 初始化
  │   ├─ MemControl_Init (TLSF 内存池, 8MB SDRAM)
  │   ├─ DCMI_OV5640_Init (SCCB, 传感器复位, 读ID, 配置寄存器)
  │   ├─ OV5640_Set_Pixformat (RGB565)
  │   ├─ OV5640_AF 固件下载 + 连续对焦触发
  │   └─ 创建任务
  └─ osKernelStart → 调度器运行
```

## 数据流

```
OV5640 传感器 (RGB565, 320×240, 15fps)
    │ DVP 8-bit 并行
    ▼
DCMI 外设 (硬件 VSYNC/HSYNC/PCLK 同步)
    │ DMA2_Stream7 (循环模式, 外设→存储器)
    ▼
Camera_Buffer{0,1,2} @ 0x24000000 (三重缓冲)
    │ DCMI 帧中断: 更新索引, SCB_InvalidateDCache
    ▼
testTask 轮询 OV5640_FrameState
    ├─ ISP_Pipeline_Process(frame)  ← 可选, 默认直通
    │   ├─ BLC (黑电平校正, 默认: 零偏移 → 跳过)
    │   ├─ AWB 增益应用 (默认: 1.0× → 跳过)
    │   ├─ CCM (色彩校正矩阵, 默认: 单位阵 → 跳过)
    │   ├─ 帧统计 (BT.601 亮度直方图, RGB 均值)
    │   ├─ AE 更新 (每 15 帧, 通过 SCCB 写 OV5640 寄存器)
    │   └─ AWB 更新 (每 30 帧, 灰色世界算法)
    ├─ [仅当修改时] SCB_CleanDCache
    ├─ HW_JPEG_Encode (RGB565→YCbCr MCU→JPEG, 质量75, 4:2:0)
    ├─ SCB_CleanDCache (JPEG 输出)
    └─ jpeg_frame_ready → USB UVC
        │
        ▼
USB UVC ISR (SOF 触发)
    │ Camera_GetFrame → 拆分为 510 字节载荷
    │ EP 0x81 等时传输 (512 字节/包)
    ▼
PC 主机 (UVC 驱动 → MJPEG 解码 → 显示)
```

## 软件 ISP 管线

### 模块文件

```
Drivers/ISP/
├── inc/
│   ├── isp_config.h       # 定点类型(Q8.8/Q4.12), 配置结构体, 默认参数
│   ├── isp_blc.h          # 黑电平校正
│   ├── isp_stats.h        # 帧统计(亮度直方图, RGB 均值)
│   ├── isp_ae.h           # 自动曝光 (通过 SCCB/I2C)
│   ├── isp_awb.h          # 自动白平衡 (灰色世界 + 软件增益)
│   ├── isp_ccm.h          # 色彩校正矩阵 (3×3)
│   └── isp_pipeline.h     # 管线编排器
└── src/
    ├── isp_blc.c
    ├── isp_stats.c
    ├── isp_ae.c
    ├── isp_awb.c
    ├── isp_ccm.c
    └── isp_pipeline.c
```

### 设计原则

- **默认不干预硬件 ISP**：OV5640 内部 AWB/CCM/AEC/伽马/LENC 全部保持活跃，传感器出厂校准被完整保留
- **软件阶段以直通（identity）启动**：零 BLC 偏移、单位 CCM 矩阵、unity AWB 增益 — 全部快速路径跳过，零开销
- **仅在实际修改帧数据时才清理 D-Cache**：避免不必要的缓存维护对 DMA 时序造成干扰
- **切换到软件控制是显式 opt-in**：调用 `ISP_Pipeline_OverrideHardware()` 后才禁用硬件 ISP

### 启用软件 ISP 控制

```c
// 1. 初始化管线 (所有阶段默认直通)
ISP_Pipeline_Init(
    ISP_STAGE_BLC | ISP_STAGE_CCM | ISP_STAGE_AE | ISP_STAGE_AWB | ISP_STAGE_STATS,
    &blc_cfg, &ae_cfg, &awb_cfg, &ccm
);

// 2. 切换到软件控制 (禁用 OV5640 硬件 AWB/CCM/AEC)
ISP_Pipeline_OverrideHardware(ISP_STAGE_AE | ISP_STAGE_AWB | ISP_STAGE_CCM);

// 3. 调优参数 (根据实际场景调整)
// BLC: ISP_BLC_SetOffsets(r, g, b);
// CCM: ISP_CCM_SetMatrix(&custom_matrix);
// AE: 修改 ae_cfg 中的 target_luma, hysteresis 等参数
// AWB: 修改 awb_cfg 中的增益范围, 速度等参数
```

### 定点数格式

| 用途 | 格式 | 1.0 = | 范围 |
|------|------|-------|------|
| CCM 系数 | Q8.8 (int16_t) | 256 | [-128, 127.996] |
| AWB 增益 | Q4.12 (uint16_t) | 4096 | [0, 15.9998] |
| 亮度/直方图 | 原生 uint8_t | — | [0, 255] |
| BLC 偏移 | 原生 5/6-bit | — | R/B: [0,31], G: [0,63] |

### 性能

- 默认（全部直通）：**零 CPU 开销**（所有阶段快速路径跳过）
- 完整处理 (BLC + AWB + CCM)：约 5.1M 周期/帧 ≈ 10.6ms @ 480MHz ≈ 15fps 帧预算的 16%

## OV5640 传感器控制

### SCCB 接口

- 器件地址：0x78
- 位脉冲 GPIO：PG2 (SCL, 开漏), PG3 (SDA)
- 寄存器访问：16-bit 地址 + 8-bit 数据

### 关键寄存器

| 寄存器 | 用途 |
|--------|------|
| 0x300A/B | 芯片 ID (期望 0x5640) |
| 0x4300 | 输出格式 (RGB565=0x6F, JPEG=0x30, GRAY=0x10) |
| 0x5000 | ISP 使能 (LENC, BPC, WPC, CIP) |
| 0x5001 | ISP 使能 (SDE, 缩放, AWB, CCM, 伽马) |
| 0x3500-02 | AEC 曝光时间 (20-bit, 行数) |
| 0x350A-0B | AEC 模拟增益 (10-bit, 1/16 单位) |
| 0x3212 | 组参数访问 (0x03=保持, 0x13+0xA3=应用) |
| 0x3A00 | AEC 算法控制 (bit[0]=自动曝光使能) |
| 0x3022 | AF MCU 命令 (0x03=单次对焦, 0x04=连续对焦) |

### 运行时控制 API

```c
// 像素格式
OV5640_Set_Pixformat(Pixformat_RGB565);  // 或 Pixformat_JPEG / Pixformat_GRAY

// 输出尺寸
OV5640_Set_Framesize(width, height);

// 图像调节
OV5640_Set_Brightness(-4..+4);
OV5640_Set_Contrast(-3..+3);
OV5640_Set_Effect(OV5640_Effect_Normal);  // Negative / BW / Solarize

// 自动对焦
OV5640_AF_Trigger_Single();     // 单次对焦
OV5640_AF_Trigger_Constant();   // 连续对焦
OV5640_AF_QueryStatus();        // 查询状态 (Focusing / End)
```

## USB UVC

### 设备描述符

| 字段 | 值 |
|------|-----|
| VID/PID | 0x0483 / 0x5743 |
| 设备名称 | "Kirito Camera" |
| UVC 版本 | 1.5 |
| 视频格式 | MJPEG |
| 分辨率 | 320×240 |
| 帧率 | 15 fps |
| 最大帧大小 | 64 KB |
| 端点 | EP 0x81, 等时 IN, 512 字节/包 |
| 供电 | 总线供电, 250mA |

### 帧传输状态机

```
OFF → (SET_INTERFACE alt=1) → READY → (SOF) → NEED_FRAME
    → (DataIn 获取帧) → BUSY → (EOF 发送) → NEED_FRAME → ...
```

每个等时包：2 字节 UVC 头部 (FID + EOF 标志) + 510 字节 JPEG 载荷。

## 硬件 JPEG 编码器

- 输入：YCbCr MCU 块 (384 字节/MCU，由 jpeg_utils 从 RGB565 转换)
- 配置：320×240, 4:2:0 色度子采样, YCbCr 色彩空间, 质量 75
- MCU 布局：每帧 300 MCU (16×16 像素), 每批 16 MCU 中断驱动编码
- 输出：可变大小 JPEG 比特流, 最大 64KB
- 超时：200ms

## 缓存一致性规则

| 操作 | 缓存操作 | 时机 |
|--------|-----------|------|
| DCMI DMA 写完缓冲区 | `SCB_InvalidateDCache_by_Addr` | DCMI 帧回调 |
| CPU 修改了缓冲区 | `SCB_CleanDCache_by_Addr` | 仅当 ISP 实际写入时, JPEG 编码前 |
| JPEG 编码器写了输出 | `SCB_CleanDCache_by_Addr` | USB DMA 读取前 |

所有大小对齐到 32 字节边界 (Cortex-M7 缓存行大小)。

## 构建系统

### 工具链

- **编译器**: arm-none-eabi-gcc 10.3.1
- **构建**: CMake 4.1 + MinGW Makefiles
- **标准**: C11, C++17
- **优化**: -Ofast (Release), -Og (Debug)
- **CPU 标志**: -mcpu=cortex-m7 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16

### 构建命令

```bash
mkdir build && cd build
cmake .. -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
mingw32-make
```

输出文件：
- `ARMVision.elf` — ELF 可执行文件
- `ARMVision.hex` — Hex 格式固件
- `ARMVision.bin` — 二进制固件

### 目录结构

```
ARMVision/
├── CMakeLists.txt                 # 构建配置
├── STM32H750XBHX_FLASH.ld        # 链接脚本
├── Core/
│   ├── Inc/                      # 外设头文件 (HAL)
│   └── Src/                      # 外设源文件 + main.c + 传感器驱动
├── Drivers/
│   ├── ISP/                      # 软件 ISP 管线
│   ├── STM32H7xx_HAL_Driver/     # STM32 HAL 库
│   └── CMSIS/                    # CMSIS 核心 + 设备头文件
├── Applications/                 # FreeRTOS 应用任务
├── USB_DEVICE/                   # USB UVC 设备栈
├── Middlewares/
│   ├── Third_Party/
│   │   ├── FreeRTOS/             # FreeRTOS 内核
│   │   └── LibJPEG/              # IJG JPEG 库 (软件)
│   └── ST/
│       ├── ARM/DSP/              # ARM DSP 库
│       └── STM32_USB_Device_Library/  # ST USB 设备库
├── Utilities/JPEG/               # ST 硬件 JPEG 工具 (RGB↔YCbCr 转换)
└── LIBJPEG/                      # libjpeg 封装层
```

## 关键文件索引

| 文件 | 功能 |
|------|------|
| `Core/Src/main.c` | 启动序列, MPU 配置, 系统初始化 |
| `Core/Src/ov5640.c` | OV5640 驱动: 初始化, DCMI DMA, 帧回调, 自动对焦 |
| `Core/Src/sccb.c` | 位脉冲 SCCB/I2C 协议实现 |
| `Core/Src/jpeg.c` | 硬件 JPEG 编码器配置 + 中断驱动编码 |
| `Core/Src/fmc.c` | 外部 SDRAM 初始化 |
| `Core/Src/memctl.c` | TLSF 内存分配器封装 |
| `Applications/src/TestTask.c` | 主捕获任务：ISP 管线 + JPEG + USB 发送 |
| `Applications/src/TaskRegister.c` | 任务创建 + 传感器初始化 |
| `USB_DEVICE/Target/usbd_uvc.c` | UVC 类驱动：描述符 + 状态机 + 等时传输 |
| `USB_DEVICE/Target/usbd_uvc_if.c` | 相机桥接层 |
| `Utilities/JPEG/jpeg_utils.c` | RGB565↔YCbCr MCU 块转换 |
| `Drivers/ISP/inc/isp_config.h` | ISP 共享类型 + 默认配置 |
| `Drivers/ISP/src/isp_pipeline.c` | ISP 管线编排器 |

## 许可

本项目的 STM32 HAL 驱动、CMSIS、FreeRTOS、LibJPEG、USB 库等中间件遵循其各自的许可条款。
