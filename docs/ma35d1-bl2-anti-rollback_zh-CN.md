# BL2 Anti-Rollback（OTP 熔丝版本计数器）

## 1. 概述

这是 BL2 的固件防回滚（anti-rollback）保护机制。BL2 启动时，会将编译时固化的版本号与芯片 OTP（One-Time Programmable）熔丝中记录的版本计数器进行比较：

- 如果当前 BL2 比芯片中已烧录的版本更旧，则判定为回滚攻击（或误刷旧版本），输出错误信息并停止启动（panic()）。
- 如果当前 BL2 比 OTP 中记录的版本更新，则将 OTP 计数器提升到该新版本并记录下来。
- 如果版本相同，则不执行任何操作。

**支持平台**：目前仅支持 **MA35D1** 与 **MA35D05K** 系列。MA35D05K 使用与 MA35D1 相同的平台代码，仅搭配不同的 Device Tree。**暂不支持 MA35D0 与 MA35H0 系列**。

## 2. 使用说明

### 2.1 启用/关闭

该功能由构建参数 `OTP_ANTI_ROLLBACK` 控制，默认关闭（0）。

启用示例：

```bash
make CROSS_COMPILE=aarch64-linux- PLAT=ma35d1 OTP_ANTI_ROLLBACK=1 bl2
```

也可直接修改 `platform.mk` 将默认值改为 1。

> 警告：该操作会永久烧录 OTP 熔丝，不可逆。

### 2.2 发布新版本时

源码默认计数为 `1U`，以下 `6U` 是发布示例；显示字符串独立于 TF-A 主线版本。修改 `plat/nuvoton/ma35d1/ma35d1_bl2_el3_setup.c`：

```c
#define MA35D1_BL2_FW_VERSION_STRING "ma35-tfa-v1.2.0"
#define MA35D1_BL2_FW_VERSION_COUNT 6U
```

- VERSION_STRING：仅用于日志显示。
- VERSION_COUNT：修复需要防回滚的安全问题时必须递增。

### 2.3 启动日志

```text
BL2 firmware version: ma35-tfa-v1.2.0 (count=6)
OTP fuse counter: 6
```

检测到回滚时系统会报错并 panic()；发现新版本时会更新 OTP 计数器；OTP 读取或烧录失败时采用 fail-secure 策略并直接停止启动。

### 2.4 使用限制

- OTP 总容量为 704 次版本递增。
- 可信启动阶段必须验证 BL2 真实性，并约束允许执行的 BL2 镜像。BL2 自检不能单独排除仍被信任、但不实现此检查的旧 BL2。FIP 加密或 TF-A Trusted Board Boot 构建参数本身不能证明 BL2 信任策略已成立。
- 产品 provisioning 必须将整个 Secure Region 专用于此计数器；既有密钥、配置、锁定 word 或非温度计编码的数据不兼容。
- 计数器在 DDR 初始化和后续镜像加载之前提升。后续启动失败不能撤销 OTP 写入，发布与恢复策略须考虑此顺序。

## 3. 技术原理

### 3.1 相关文件

- `ma35d1_otp_fuse.c/h`：OTP 计数器 API。
- `tsi_cmd.c` / `tsi_cmd.h`：TSI 与 OTP 通讯接口。
- `ma35d1_bl2_el3_setup.c`：版本检查逻辑。
- `platform.mk`：功能开关与编译设置。

### 3.2 OTP Secure Region 配置

OTP Secure Region 中 0x120~0x174（22 个 32-bit word）保留给版本计数器。

### 3.3 Bit-Walk（温度计编码）

OTP 只能由 0 编程到 1，因此采用温度计编码：每增加一个版本就烧录一个新的 bit。

- 每个 word 从 bit0 到 bit31。
- 从最高地址 0x174 开始向低地址写入。
- 当前计数值等于所有已烧录 bit 数量总和。

### 3.4 容量上限

22 × 32 = 704。

### 3.5 读取与烧录流程

读取时先验证温度计编码，再统计全部 word 的 popcount。高地址必须先为全 1，随后最多一个从 LSB 连续的部分 word，再往低地址必须全 0；格式异常时拒绝写入。每次只烧录一个 bit，检查命令及 OTP 状态并读回验证 word，最后重读完整计数器确认目标值。相等版本不写 OTP，降低版本或超过上限均拒绝。底层通过 TSI 安全处理器执行 OTP 命令。

### 3.6 Fail-Secure 设计

任何 TSI 初始化／patch 加载、计数器格式、OTP 读取、通信、烧录状态或读回验证失败都会直接 panic()，避免未验证状态继续启动。

### 3.7 与 TSI Patch Image 的关系

仅当 `OTP_ANTI_ROLLBACK=1` 时，主线回调 `bl2_early_platform_setup2()` 在 DDR 初始化前初始化 delay timer，加载 Nuvoton 提供的 64-byte 对齐 `tsi_patch_image[]`。此阶段要求启用 TSI 的硬件以及 data cache 关闭；同步重试有上限，加载失败直接停止启动。

计数器使用扩展 `TSI_OTP_Read()` 与 `TSI_OTP_Program_Ext()`。既有 opt-in RMA 使用的原生 `TSI_OTP_Program()` 指令保持不变。`OTP_ANTI_ROLLBACK=0` 时不执行此初始化、不加载 patch、不读计数器也不烧录计数 bit；计数 API 返回 `-ENOTSUP`，debug dump 无动作。启动流程不会调用 debug dump。

内嵌 patch、扩展命令／ACK 协定、逐 bit 重复烧录支持、芯片／TSI firmware 兼容性及 secure-region provisioning 必须与产品匹配。构建成功不代表已验证这些硬件／firmware 契约。

### 3.8 既有行为说明

- `ma35d1_config_setup()` 在 BL2 与 BL31 阶段各执行一次。
- OP-TEE 可能拥有自己的 TSI 初始化流程。计数器存储与 BL31 配置分开，但 TSI 是共享硬件；reset／重新初始化、RMA 以及 BL2 到 OP-TEE 的交接须保持所需 firmware／命令状态。
