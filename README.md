# OpenDolby

建立在 `OpenHDA.kext` 之上的独立内核级音效增强套件（`OpenDolby.kext` + 可选控制端 `OpenDolby.app`）：

- **完全解耦、零静态依赖**：通过 `callPlatformFunction` 在运行时自动挂载到 `OpenHDABootDriver`，无需把 `OpenHDA.kext` 写进 `OSBundleLibraries`，不挑 OpenCore 加载顺序；卸载或禁用后 `OpenHDA` 零开销直通。
- **通用 5 级心理声学 DSP 引擎**（纯内联 SSE2 浮点运算，零 `libm` 依赖、零动态堆分配）：
  1. 扬声器高通保护（HPF，默认 80 Hz）
  2. 心理声学谐波虚拟低音（Bass Enhancer）
  3. 10 段参量 Biquad IIR 均衡器 + 人声/脚步声对白增强（Dialogue）
  4. M/S 声场拓宽（Stereo Widener）
  5. 自适应 RMS 智能响度均衡 + 软削波限幅器（Volume Leveler + Soft Limiter）
- **扬声器 / 耳机双独立配置**：默认扬声器开启 `Dynamic 全能` 增强，插入耳机自动无损直通，也可在 App 中为耳机单独开启增强。
- **开机免 App 自动生效 + 一键固化**：支持 `Info.plist` 内置默认、NVRAM 持久化（`opendolby-cfg`），以及 `opendolby_off=1` / `opendolby_preset=0..5` 启动参数临时覆盖。

## 编译与安装

### 1. 编译 `OpenDolby.kext`
用 Xcode 打开 `OpenDolby.xcodeproj` 编译 `OpenDolby` target（`x86_64`），将产物 `OpenDolby.kext` 放入 `EFI/OC/Kexts` 并在 `config.plist -> Kernel -> Add` 启用（需配合已合入 `OpenHDADspHook` 的 `OpenHDA.kext`）。

### 2. 编译配套控制端 `OpenDolby.app`（可选）
```zsh
zsh OpenDolbyApp/build_app.sh
open OpenDolbyApp/OpenDolby.app
```

### 3. 只读状态验证
```zsh
kextstat | grep -i opendolby
ioreg -r -c OpenDolbyService -l | grep -E "OpenDolby"
ioreg -r -c OpenHDABootDriver -l | grep -E "OpenHDADsp"
```
