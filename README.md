# Mu-XringO1 (Project Silicium UEFI for Xiaomi XRING O1)

本仓库为小米玄戒 **XRING O1** 平台基于 [Project Silicium](https://github.com/Project-Silicium/Mu-Silicium) 移植的 ARM64 UEFI 固件源码（包含芯片层 `O1Pkg`、板级 `jinghuPkg` / `dijunPkg` / `violinPkg`、`BootShim` 及配套 KernelSU 同步模块源码，需叠加在 Project Silicium 源码树上编译）。

## 机型支持与验证状态

| 机型 | 代号 | 内存 / 核心 | UEFI 版本 | 实机状态 |
| :--- | :--- | :--- | :--- | :--- |
| 小米 Pad 7 Ultra | `jinghu` | 12 / 16 GiB 自适应 / 10-Core SMP | `v83-oled-macos` | ✅ **已实机验证通过**（纯黑 OLED v4 选单 + Windows 11 / HyperOS / Linux / macOS UniXNU 四系统支持 + HyperOS 2/3/4 通用安全内存映射 + FDT 动态内存容量自适应） |
| 小米 15S Pro | `dijun` | 16 GiB / 10-Core SMP | `v83-oled-disp-dp` | ✅ **已实机验证通过**（原生 `1440×3200` 竖屏纯黑 OLED v4 选单 + Windows 11 / HyperOS + DSDT 新增 `DPU0 (XRNGD001)` & `DP00 (XRNGD101)` 节点支持内屏高刷与外接 DP 双屏 + 动态内存自适应） |
| 小米 Pad 7S Pro | `violin` | **8 / 12 / 16 GiB 自适应** / 10-Core SMP | `v83-oled` | ✅ **已实机验证通过**（纯黑 OLED v4 选单 + Windows 11 / HyperOS + 内置 UFS `QCOM24A5` + HyperOS 2/3/4 通用安全内存映射 + FDT 动态内存容量自适应） |

## HyperOS 2 / 3 / 4 通用安全内存映射与动态内存自适应（`v80-os234-dynram`）

为兼容不同版本 HyperOS ABL 的保留内存区间（包含 HyperOS 4 早期低地址保留区、Display Logo 帧缓冲前移至 `0x20000000` 及 HyperOS 2 的 88 MiB XHEE 保留区 `0x70010000..0x75810000`），并解决同机型不同内存容量版本（如 `violin` 8G / 12G / 16G、`jinghu` 12G / 16G）硬编码 Bank 1 上限导致 8G 机型在 Windows 徽标卡死不转圈的问题，三机型现统一采用：
- **Bank 0 交集安全内存映射**：
  - `Low RAM 1`：`0x011400000 .. 0x020000000`（236 MiB）
  - `Display Reserved`：`0x020000000 .. 0x034200000`（`DPU_LOGO_MEM_MIN = 0x20000000`）
  - `Low RAM 1B`：`0x04A400000 .. 0x05DC80000`（312.5 MiB）
  - `Low RAM 2`：`0x075810000 .. 0x0A0000000`（679.94 MiB）
  - `Low RAM 3`：`0x0A1100000 .. 0x0B4000000`（303 MiB）
- **Bank 1 & SMBIOS 实机 FDT 动态内存自适应（`O1DynamicRam.h`）**：
  - `PrePi` 建 MMU 前直接解析 `BootShim` 交接的实机 ABL FDT（`/memory@0` 与 `/reserved-memory`），自动裁剪 `System RAM Main` 上限并避开 Bank 1 末尾保护区（`border_prot_mem1`），同时联动更新 `O1AcpiDxe` EBS 安全扫描范围与 SMBIOS Type 16/17/19 内存容量上报，单份镜像免区分 8G / 12G / 16G。

## 多系统纯黑 OLED 图形选单与双槽全 UEFI 机制（`v83-oled`）

开机采用纯黑 OLED v4 图形化引导界面（顶部左 XRING O1 芯片 + 右机型/动态内存/分辨率/槽位信息；中间系统图标卡片；下方 `Android Recovery` / `Power Off` 双胶囊按钮；底部 5 秒自动引导 Windows 11 发光进度条；支持横屏 `3200×2136` 与 `dijun` 原生 `1440×3200` 竖屏自适应）：
- **Windows 11**：引导 ESP 分区中的 Windows Boot Manager（默认 5 秒自动启动；支持 Win11 25H2 与 Build 26300 双版本 EBS 补丁；内置 UFS `UFS0 (ACPI\QCOM24A5)` + 延迟 xHCI 初始化）。
- **HyperOS**：
  - **第一优先级（ESP 优先）**：自动挂载 ESP 查找 `\EFI\Android\boot.img`（兼容 `boot_a.img` / `boot_b.img` / `\Android\boot.img`），校验合法 ARM64 Android 内核后配对 LUN2 上有效的 `vendor_boot_<slot>` / `init_boot_<slot>` / `vbmeta_<slot>` 直启 Android（支持**双槽全刷 UEFI**）。
  - **第二优先级（异槽回退）**：若 ESP 中未找到有效 `boot.img`，自动回退扫描对端槽位 LUN2 上的 Android `boot_<slot>`。
- **Linux**（仅 `jinghu`）：通过 `O1LinuxBoot.efi` 从 ESP 加载 `\LINUX\Image`（自动回退 `\STEAMOS\Image`）、可选 `initramfs.img` 与 `cmdline.txt` 直接启动 ARM64 Linux。
- **macOS**（仅 `jinghu`，`-D ENABLE_MACOS=1` 构建）：集成 `DarwinBoot.efi` + `UniXNU.efi` 并在 `O1AcpiDxe` / `O1UfsDxe` 中通过 `O1_SKIP_WIN_MACOS_MAG` 跳过 Windows EBS 补丁并保留原厂 UFS 状态。
- **Android Recovery / Power Off（底部双胶囊）**：支持双槽全 UEFI 场景直启原厂 Android Recovery，或干净关机。
- **无人值守自动测试状态机**：保留 `\EFI\O1AutoTest\win_once.flag` / `return_android.flag` 单次自动切系统防卡死机制。

## 配套 KernelSU 模块 (`tools/O1-ESP-Boot-Sync-KSU`)

用于在 Android 内自动识别当前槽位（`_a`/`_b`）与 ESP 分区，支持 **Boot 同步** 与 **设备专属闭源固件自动同步至 ESP（供 Windows `O1DriverUpdater` 无缝承接）**，并内置 KernelSU WebUI 管理界面：
- **一键自动部署**：在 KernelSU 中刷入 `O1-ESP-Boot-Sync-KSU.zip` 时自动执行同步。
- **手动同步与 WebUI**：在 KernelSU Manager 点击模块「操作 / Action」或打开 WebUI 一键同步，亦可在终端执行 `su -c o1-sync-boot` / `su -c o1-sync-firmware`。

## 目录结构

- `Silicon/Xring/O1Pkg/`：玄戒 O1 芯片公共 DXE、应用与库
  - `O1GopDxe`：读取已初始化的 DPU Mixer 帧缓冲输出原生 GOP
  - `O1UfsDxe`：UFS LUN2 块设备与 GPT 只读/启动引导访问
  - `O1AcpiDxe`：10 核 SMP MADT/GTDT/PPTT/DSDT 生成、SC660X Type-C Host 支持、Windows 11 25H2 / Build 26300 双版本 ExitBootServices 内存安全裁剪补丁
  - `O1PmicKeyDxe`：音量键/电源键 SPMI 轮询输入
  - `O1FdtDxe`：设备树保留内存解析
  - `Applications/O1AndroidBoot` & `Applications/O1LinuxBoot` & `Library/O1MultiBootMenuLib`：三系统合并选单（ESP 优先 Android + 异槽回退 + Linux 直启）
- `Platforms/Xiaomi/jinghuPkg/`：小米 Pad 7 Ultra 动态内存映射（12 / 16 GiB）、SMBIOS 与 ACPI DSDT
- `Platforms/Xiaomi/dijunPkg/`：小米 15S Pro 内存映射（16 GiB）、SMBIOS 与 ACPI DSDT
- `Platforms/Xiaomi/violinPkg/`：小米 Pad 7S Pro 动态内存映射（8 / 12 / 16 GiB）、SMBIOS (`25053RP5CC`) 与对齐 `jinghu` 架构的 ACPI DSDT（含内置 `UFS0 (ACPI\QCOM24A5)` 与 `XRNG3653` Novatek 触控）
- `BootShim/`：Linux Image 头部垫片（`REQUIRES_KERNEL_HEADER=1` 输出标准 64B ARM64 Image 头并 4 KiB 对齐，兼容 `violin` ABL 校验）
- `tools/O1-ESP-Boot-Sync-KSU/`：KernelSU ESP Boot 自动/手动同步模块源码
- `scripts/`：WSL CLANGDWARF 编译打包参考脚本

## 安全提醒

- 玄戒 O1 机型**不支持 `fastboot boot`**，首次测试强烈建议仅刷入**非活动槽位**（保留另一槽位原厂 Android 保底）；若要双槽均刷 UEFI，请务必先通过 KSU 模块确认 ESP 已生成有效的 `\EFI\Android\boot.img`。
- **严禁刷写 `uefi_a`、`uefi_b` 分区**。
- 刷机与分区前务必先阅读配套文档与驱动仓：[ayyy7128/O1-WoA-Drivers](https://github.com/ayyy7128/O1-WoA-Drivers)。

## 致谢

- 感谢 [@ChaYeWuu](https://github.com/ChaYeWuu) 贡献小米平板 7S Pro（`violin` / `O81A`）完整板级支持、SC660X Type-C USB Host（C-C 线强制 Rp Host 与 Android 切槽恢复 DRP）、ARM64 Image 头 BootShim 适配，以及 Windows 11 Build 26300 ExitBootServices 内核补丁（PR [#1](https://github.com/ayyy7128/Mu-XringO1/pull/1)）。
- 感谢 [Project Silicium](https://github.com/Project-Silicium/Mu-Silicium) 与 EDK2 / Project Mu 上游社区提供的 ARM64 UEFI 基础设施。

## 开源协议与免责声明

- **开源协议**：本项目基于 `BSD-2-Clause-Patent` 协议开源（与 EDK2 / Project Silicium 保持一致），详见 [LICENSE](LICENSE)。
- **免责声明**：本仓库提供的 UEFI 固件源码、预编译镜像及模块均为**早期实验性质**的社区移植成果，**不提供任何形式的明示或暗示担保**。刷写固件、修改分区表或引导第三方操作系统存在导致数据丢失、系统无法启动、硬件损坏乃至设备变砖的高风险。继续使用即表示你已充分了解风险并自愿承担全部后果，作者及贡献者不对任何直接或间接损失负责。本项目与小米集团、ARM、Microsoft 无任何官方关联。
