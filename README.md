# OpenDolby

建立在 `OpenHDA` 之上的独立内核级音频 DSP 增强套件（`OpenDolby.kext` + 控制端 `OpenDolby.app`）：零静态库依赖、零 `libm` 外部符号、零音频线程堆分配，支持任意 DMA 数量与多采样率并发的动态自适应挂钩。

---

## 核心优势与动态多 DMA 适配

1. **零静态依赖、零机型硬编码、全 DMA 链路动态自适应**
   - 通过 `IOResources` + `callPlatformFunction` 在运行时自动挂载到 `OpenHDABootDriver`（不挑 OpenCore 加载顺序，卸载后 `OpenHDA` 零开销直通）。
   - **无需针对不同机型配置 DMA**：无论底层 `OpenHDA` 在当前机器上开启了 **2 条（`mux2` 复用）**、**4 条（双输出+双输入）** 还是 **5 条（含光口 `S/PDIF` 自动原声直通）** DMA，`OpenDolby` 都会按传入端点动态匹配 DSP；即使 4 路并发且各自运行在不同采样率（`44.1k / 48k / 96k / 192k`），`mSpkBanks`、`mHpBanks`、`mIntMicBanks`、`mExtMicBanks` 四套双缓冲系数库与状态机完全隔离、互不串扰。
2. **多代声学引擎融合（纯内联 SSE2 浮点运算）**
   - **扬声器物理保护（Apple 思路）**：Cytomic TPT SVF **动态滑动高通**（中小音量下潜、重低音过载平滑上滑防振膜打底）+ 4 秒积分 **音圈热保护器** + 2 ms Lookahead 限幅器。
   - **低频与声场**：DTS TruBass 2/3 次谐波缺失基频合成 + 扬声器前馈声学串扰消除（XTC）/ 耳机 Headphone:X 双耳交叉馈送 + Jot/Gerzon 4×4 正交 Hadamard FDN 空间残响 + DTS FOCUS / TruSurround。
   - **均衡、瞬态与响度**：10 段混合 EQ + BBE 相位对齐 + Audyssey 等响度曲线 + Dolby DAX3 3 分频 LR4 & MBDRC + Waves MaxxDialog 中置人声分离 + ViPER AnalogX 电子管偶次谐波 + SBX Crystalizer + ITU-R BS.1770 K-加权响度侧链。
   - **麦克风输入净化（Nahimic 思路）**：120 Hz 风扇降噪高通 + 2.6 kHz 人声清晰度 + 7.2 kHz 柔化齿音 + 200 ms 保持滞回噪声门（内置麦 / 外置耳麦双路独立）。

---

## 三种配置方法

1. **方法一：开机零 App 自动生效（`OpenDolby/Info.plist`）**
   - 无需运行控制端 App，开机即按 `Info.plist` 内置默认配置生效（默认：扬声器开启 `Dynamic 全能` 预设，耳机默认 bit-identical 无损直通）：
     - `OpenDolbyDefaultPreset`：默认预设编号（`0..7`，如 `1 = Dynamic`）
     - `OpenDolbySpeakerEnabled` / `OpenDolbyHeadphoneEnabled`：`true` / `false`
2. **方法二：`OpenDolby.app` 实时图形化调音（无感热更新）**
   - 通过 `IOUserClient` 与内核无锁双缓冲交互，支持按扬声器 / 耳机 / 麦克风独立调节 10 段 EQ、预设（含 `Scout FPS`、`Night 夜间`）、`电子管暖声`、`噪声门` 与 `人声清晰度`，拖动即刻生效、零重启。
3. **方法三：一键 NVRAM 持久化 + `boot-args` 临时覆盖**
   - 在 `OpenDolby.app` 点击保存可生成 `opendolby-cfg` NVRAM 持久化配置，下次开机无需启动 App 自动恢复所有自定义参数。
   - 也支持 OpenCore `boot-args` 临时覆盖：`opendolby_off=1`（强制直通关闭 DSP）、`opendolby_preset=0..7`（强制指定开机预设）。

---

## 编译与安装

1. **编译 `OpenDolby.kext`**：用 Xcode 打开 `OpenDolby.xcodeproj` 编译 `OpenDolby` target（`x86_64`），放入 `EFI/OC/Kexts/` 并在 `config.plist` 中位于 `OpenHDA.kext` 之后（或任意顺序）启用。
2. **编译控制端 `OpenDolby.app`（可选）**：
   ```zsh
   zsh OpenDolbyApp/build_app.sh
   open OpenDolbyApp/OpenDolby.app
   ```
3. **只读验证**：
   ```zsh
   kextstat | grep -i opendolby
   ioreg -r -c OpenDolbyService -l | grep -E "OpenDolby"
   ioreg -r -c OpenHDABootDriver -l | grep -E "OpenHDADsp"
   ```
