import SwiftUI
import AppKit

private let kEqLabels = ["31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"]

private enum SidebarSection: Int, Hashable, CaseIterable, Identifiable {
    case speaker   = 0
    case headphone = 1
    case mic       = 2

    var id: Int { rawValue }

    var title: String {
        switch self {
        case .speaker:   return "内置扬声器"
        case .headphone: return "外接耳机"
        case .mic:       return "麦克风"
        }
    }

    var systemImage: String {
        switch self {
        case .speaker:   return "hifispeaker.2"
        case .headphone: return "headphones"
        case .mic:       return "mic"
        }
    }
}

// MARK: - Logic Pro Channel EQ Style Precision Response Graph
struct ChannelEqGraph: View {
    let values: [Double]
    let enabled: Bool

    var body: some View {
        Canvas { ctx, size in
            let w = size.width
            let h = size.height
            let leftPad: CGFloat = 34
            let rightPad: CGFloat = 14
            let topPad: CGFloat = 12
            let botPad: CGFloat = 18
            let plotW = max(1, w - leftPad - rightPad)
            let plotH = max(1, h - topPad - botPad)

            // Subtle vertical frequency grid lines
            for i in 0..<10 {
                let x = leftPad + plotW * (CGFloat(i) / 9.0)
                var vline = Path()
                vline.move(to: CGPoint(x: x, y: topPad))
                vline.addLine(to: CGPoint(x: x, y: topPad + plotH))
                ctx.stroke(vline, with: .color(Color.white.opacity(0.06)), lineWidth: 0.75)

                ctx.draw(
                    Text(kEqLabels[i])
                        .font(.system(size: 9, design: .monospaced))
                        .foregroundColor(.secondary),
                    at: CGPoint(x: x, y: h - 7)
                )
            }

            // Horizontal dB grid (+12, +6, 0, -6, -12)
            for db in [-12.0, -6.0, 0.0, 6.0, 12.0] {
                let y = topPad + plotH * CGFloat((12.0 - db) / 24.0)
                var hline = Path()
                hline.move(to: CGPoint(x: leftPad, y: y))
                hline.addLine(to: CGPoint(x: leftPad + plotW, y: y))
                let isZero = (db == 0.0)
                ctx.stroke(
                    hline,
                    with: .color(isZero ? Color.white.opacity(0.28) : Color.white.opacity(0.08)),
                    lineWidth: isZero ? 1.0 : 0.75
                )

                let label = db == 0 ? "0" : String(format: "%+.0f", db)
                ctx.draw(
                    Text(label)
                        .font(.system(size: 9, design: .monospaced))
                        .foregroundColor(.secondary),
                    at: CGPoint(x: 16, y: y)
                )
            }

            guard values.count == 10 else { return }
            let pts: [CGPoint] = values.enumerated().map { idx, db in
                let clamped = max(-12.0, min(12.0, db))
                let x = leftPad + plotW * (CGFloat(idx) / 9.0)
                let y = topPad + plotH * CGFloat((12.0 - clamped) / 24.0)
                return CGPoint(x: x, y: y)
            }

            // Smooth Catmull-Rom response curve (Logic Pro Channel EQ style)
            var curve = Path()
            curve.move(to: pts[0])
            for i in 0..<(pts.count - 1) {
                let p0 = pts[max(0, i - 1)]
                let p1 = pts[i]
                let p2 = pts[i + 1]
                let p3 = pts[min(pts.count - 1, i + 2)]
                let c1 = CGPoint(x: p1.x + (p2.x - p0.x) / 6.0, y: p1.y + (p2.y - p0.y) / 6.0)
                let c2 = CGPoint(x: p2.x - (p3.x - p1.x) / 6.0, y: p2.y - (p3.y - p1.y) / 6.0)
                curve.addCurve(to: p2, control1: c1, control2: c2)
            }

            let strokeColor: Color = enabled ? Color.accentColor : Color.secondary.opacity(0.5)
            let zeroY = topPad + plotH * 0.5
            var fillPath = curve
            fillPath.addLine(to: CGPoint(x: pts.last!.x, y: zeroY))
            fillPath.addLine(to: CGPoint(x: pts.first!.x, y: zeroY))
            fillPath.closeSubpath()
            ctx.fill(fillPath, with: .color(strokeColor.opacity(0.14)))
            ctx.stroke(curve, with: .color(strokeColor), lineWidth: 1.75)

            for pt in pts {
                let r = CGRect(x: pt.x - 2.5, y: pt.y - 2.5, width: 5, height: 5)
                ctx.fill(Path(ellipseIn: r), with: .color(strokeColor))
            }
        }
        .frame(height: 132)
        .background(Color(nsColor: .underPageBackgroundColor))
        .clipShape(RoundedRectangle(cornerRadius: 6, style: .continuous))
        .overlay(
            RoundedRectangle(cornerRadius: 6, style: .continuous)
                .stroke(Color(nsColor: .separatorColor), lineWidth: 1)
        )
    }
}

// MARK: - Precision Vertical Fader (Logic Pro Mixer Style)
struct LogicVerticalFader: View {
    let label: String
    @Binding var db: Double
    let enabled: Bool

    var body: some View {
        VStack(spacing: 4) {
            Text(String(format: "%+.1f", db))
                .font(.system(size: 9.5, design: .monospaced))
                .foregroundStyle(.secondary)
                .monospacedDigit()

            GeometryReader { geo in
                let h = geo.size.height
                let norm = CGFloat((db + 12.0) / 24.0)
                let y = h * (1.0 - norm)
                let zeroY = h * 0.5
                ZStack(alignment: .top) {
                    // Track groove
                    RoundedRectangle(cornerRadius: 1.5)
                        .fill(Color(nsColor: .separatorColor))
                        .frame(width: 3, height: h)
                        .frame(maxWidth: .infinity)

                    // Center 0 dB tick
                    Rectangle()
                        .fill(Color.secondary.opacity(0.5))
                        .frame(width: 10, height: 1)
                        .offset(y: zeroY)
                        .frame(maxWidth: .infinity)

                    // Active fill from 0 dB
                    Rectangle()
                        .fill(enabled ? Color.accentColor : Color.secondary.opacity(0.4))
                        .frame(width: 3, height: abs(y - zeroY))
                        .offset(y: min(y, zeroY))
                        .frame(maxWidth: .infinity)

                    // Native-style fader cap
                    RoundedRectangle(cornerRadius: 2.5, style: .continuous)
                        .fill(Color(nsColor: .controlColor))
                        .frame(width: 18, height: 10)
                        .overlay(
                            RoundedRectangle(cornerRadius: 2.5, style: .continuous)
                                .stroke(Color(nsColor: .separatorColor), lineWidth: 0.75)
                        )
                        .overlay(
                            Rectangle()
                                .fill(Color.primary.opacity(0.45))
                                .frame(width: 10, height: 1)
                        )
                        .offset(y: max(0, min(h - 10, y - 5)))
                        .frame(maxWidth: .infinity)
                }
                .contentShape(Rectangle())
                .gesture(
                    DragGesture(minimumDistance: 0)
                        .onChanged { g in
                            let ratio = 1.0 - max(0.0, min(1.0, Double(g.location.y / max(1, h))))
                            let raw = ratio * 24.0 - 12.0
                            db = (raw * 2.0).rounded() / 2.0
                        }
                )
            }
            .frame(height: 92)

            Text(label)
                .font(.system(size: 9.5, design: .monospaced))
                .foregroundStyle(.secondary)
        }
        .frame(maxWidth: .infinity)
    }
}

// MARK: - Main Apple HIG NavigationSplitView Console
struct ContentView: View {
    @StateObject private var client = OpenDolbyClient()
    @State private var selection: SidebarSection? = .speaker
    @State private var copiedNote: String = ""

    private var visibleSections: [SidebarSection] {
        var list: [SidebarSection] = []
        if client.hasSpeaker   { list.append(.speaker) }
        if client.hasHeadphone { list.append(.headphone) }
        if client.hasMic       { list.append(.mic) }
        return list.isEmpty ? [.speaker] : list
    }

    private var activeSection: SidebarSection {
        if let s = selection, visibleSections.contains(s) { return s }
        return visibleSections.first ?? .speaker
    }

    private var endpointBinding: Binding<EndpointConfigC> {
        Binding(
            get: { activeSection == .speaker ? client.config.speaker : client.config.headphone },
            set: { newVal in
                if activeSection == .speaker { client.config.speaker = newVal }
                else { client.config.headphone = newVal }
                client.pushConfig()
            }
        )
    }

    private var micBinding: Binding<MicConfigC> {
        Binding(
            get: { client.config.mic },
            set: { client.config.mic = $0; client.pushConfig() }
        )
    }

    var body: some View {
        NavigationSplitView {
            List(selection: $selection) {
                Section("已激活端点") {
                    ForEach(visibleSections) { sec in
                        HStack {
                            Label(sec.title, systemImage: sec.systemImage)
                            Spacer()
                            if endpointEnabled(sec) {
                                Circle()
                                    .fill(Color.accentColor)
                                    .frame(width: 6, height: 6)
                            }
                        }
                        .tag(sec)
                    }
                }

                Section("内核状态") {
                    LabeledContent("连接") {
                        Text(client.hookAttached ? "已挂载" : (client.connected ? "等待中" : "未连接"))
                            .foregroundStyle(client.hookAttached ? .green : .secondary)
                    }
                    LabeledContent("采样率") {
                        Text("\(client.sampleRate) Hz")
                            .monospacedDigit()
                            .foregroundStyle(.secondary)
                    }
                    LabeledContent("扬声器帧") {
                        Text("\(client.speakerFrames / 1000)k")
                            .monospacedDigit()
                            .foregroundStyle(.secondary)
                    }
                    if client.hasHeadphone {
                        LabeledContent("耳机帧") {
                            Text("\(client.headphoneFrames / 1000)k")
                                .monospacedDigit()
                                .foregroundStyle(.secondary)
                        }
                    }
                    if client.hasMic {
                        LabeledContent("麦克风帧") {
                            Text("\(client.micFrames / 1000)k")
                                .monospacedDigit()
                                .foregroundStyle(.secondary)
                        }
                    }
                }
            }
            .listStyle(.sidebar)
            .navigationSplitViewColumnWidth(min: 190, ideal: 210, max: 240)
        } detail: {
            Group {
                switch activeSection {
                case .speaker:
                    outputForm(isHeadphone: false)
                case .headphone:
                    outputForm(isHeadphone: true)
                case .mic:
                    micForm
                }
            }
            .navigationTitle(activeSection.title)
            .toolbar {
                ToolbarItemGroup(placement: .automatic) {
                    if !copiedNote.isEmpty {
                        Text(copiedNote)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                    }
                    Button {
                        let cmd = client.nvramCommand()
                        NSPasteboard.general.clearContents()
                        NSPasteboard.general.setString(cmd, forType: .string)
                        copiedNote = "已复制 NVRAM 命令"
                    } label: {
                        Label("复制固化命令", systemImage: "doc.on.doc")
                    }
                    .help("复制开机 NVRAM 持久化命令到剪贴板")

                    Button {
                        client.connect()
                        copiedNote = ""
                    } label: {
                        Label("刷新", systemImage: "arrow.clockwise")
                    }
                    .help("重新读取内核状态与参数")
                }
            }
        }
        .frame(minWidth: 780, minHeight: 580)
        .onChange(of: client.hasHeadphone) { _, plugged in
            if !plugged && selection == .headphone {
                selection = visibleSections.first ?? .speaker
            }
        }
        .onChange(of: client.hasMic) { _, present in
            if !present && selection == .mic {
                selection = visibleSections.first ?? .speaker
            }
        }
    }

    private func endpointEnabled(_ sec: SidebarSection) -> Bool {
        switch sec {
        case .speaker:   return client.config.speaker.enabled != 0
        case .headphone: return client.config.headphone.enabled != 0
        case .mic:       return client.config.mic.enabled != 0
        }
    }

    // MARK: Native macOS Grouped Form (Output)
    private func outputForm(isHeadphone: Bool) -> some View {
        let isEnabled = endpointBinding.wrappedValue.enabled != 0
        let presets = OpenDolbyPreset.allCases.filter { $0 != .custom }

        return Form {
            Section {
                Toggle("启用 DSP 处理", isOn: Binding(
                    get: { endpointBinding.wrappedValue.enabled != 0 },
                    set: { var ep = endpointBinding.wrappedValue; ep.enabled = $0 ? 1 : 0; endpointBinding.wrappedValue = ep }
                ))

                Picker("声学预设", selection: Binding<UInt8>(
                    get: { endpointBinding.wrappedValue.presetId },
                    set: { raw in
                        if let p = OpenDolbyPreset(rawValue: raw), p != .custom {
                            client.applyPreset(isHeadphone: isHeadphone, preset: p)
                        }
                    }
                )) {
                    ForEach(presets) { p in
                        Text(p.title).tag(p.rawValue)
                    }
                    if endpointBinding.wrappedValue.presetId == OpenDolbyPreset.custom.rawValue {
                        Text(OpenDolbyPreset.custom.title).tag(OpenDolbyPreset.custom.rawValue)
                    }
                }
            } header: {
                Text(isHeadphone ? "外接耳机处理" : "内置扬声器处理")
            } footer: {
                Text(client.statusMessage)
            }

            Section {
                VStack(alignment: .leading, spacing: 10) {
                    ChannelEqGraph(values: endpointBinding.wrappedValue.eqArray, enabled: isEnabled)

                    HStack(spacing: 4) {
                        ForEach(0..<10, id: \.self) { idx in
                            LogicVerticalFader(
                                label: kEqLabels[idx],
                                db: Binding(
                                    get: { endpointBinding.wrappedValue.eqArray[idx] },
                                    set: { newDb in
                                        var ep = endpointBinding.wrappedValue
                                        var arr = ep.eqArray
                                        arr[idx] = newDb
                                        ep.eqArray = arr
                                        ep.presetId = OpenDolbyPreset.custom.rawValue
                                        endpointBinding.wrappedValue = ep
                                    }
                                ),
                                enabled: isEnabled
                            )
                        }
                    }
                    .padding(.top, 2)

                    HStack {
                        Spacer()
                        Button("重置均衡器") {
                            var ep = endpointBinding.wrappedValue
                            ep.eqArray = Array(repeating: 0.0, count: 10)
                            ep.presetId = OpenDolbyPreset.custom.rawValue
                            endpointBinding.wrappedValue = ep
                        }
                        .controlSize(.small)
                    }
                }
                .padding(.vertical, 4)
            } header: {
                Text("10 段均衡器 (Channel EQ)")
            }

            Section("声学引擎参数") {
                nativeSliderRow("低频谐波增强 (TruBass)", value: Binding(
                    get: { Double(endpointBinding.wrappedValue.bassEnhance) },
                    set: { var ep = endpointBinding.wrappedValue; ep.bassEnhance = UInt8($0); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                ), range: 0...100, suffix: "%")

                nativeSliderRow("声场宽度与 FDN 空间", value: Binding(
                    get: { Double(endpointBinding.wrappedValue.stereoWidth) },
                    set: { var ep = endpointBinding.wrappedValue; ep.stereoWidth = UInt8($0); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                ), range: 0...100, suffix: "%")

                nativeSliderRow("中置人声增强 (MaxxDialog)", value: Binding(
                    get: { Double(endpointBinding.wrappedValue.dialogueEnhance) },
                    set: { var ep = endpointBinding.wrappedValue; ep.dialogueEnhance = UInt8($0); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                ), range: 0...100, suffix: "%")

                nativeSliderRow("智能响度均衡 (BS.1770)", value: Binding(
                    get: { Double(endpointBinding.wrappedValue.volumeLeveler) },
                    set: { var ep = endpointBinding.wrappedValue; ep.volumeLeveler = UInt8($0); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                ), range: 0...100, suffix: "%")

                nativeSliderRow("瞬态清晰度 (Crystalizer)", value: Binding(
                    get: { Double(endpointBinding.wrappedValue.crystalizer) },
                    set: { var ep = endpointBinding.wrappedValue; ep.crystalizer = UInt8($0); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                ), range: 0...100, suffix: "%")

                nativeSliderRow("偶次谐波暖声 (AnalogX)", value: Binding(
                    get: { Double(endpointBinding.wrappedValue.tubeWarmth) },
                    set: { var ep = endpointBinding.wrappedValue; ep.tubeWarmth = UInt8($0); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                ), range: 0...100, suffix: "%")

                if isHeadphone {
                    nativeSliderRow("双耳交叉馈送 (Crossfeed)", value: Binding(
                        get: { Double(endpointBinding.wrappedValue.binauralCrossfeed) },
                        set: { var ep = endpointBinding.wrappedValue; ep.binauralCrossfeed = UInt8($0); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                    ), range: 0...100, suffix: "%")
                } else {
                    nativeSliderRow("动态滑动高通基准 (HPF)", value: Binding(
                        get: { Double(endpointBinding.wrappedValue.hpfHz) },
                        set: { var ep = endpointBinding.wrappedValue; ep.hpfHz = UInt16($0); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                    ), range: 0...200, suffix: " Hz")
                }

                nativeSliderRow("前级增益 (Preamp)", value: Binding(
                    get: { Double(endpointBinding.wrappedValue.preampTenthsDb) / 10.0 },
                    set: { var ep = endpointBinding.wrappedValue; ep.preampTenthsDb = Int16(($0 * 10.0).rounded()); ep.presetId = OpenDolbyPreset.custom.rawValue; endpointBinding.wrappedValue = ep }
                ), range: -6.0...6.0, suffix: " dB", decimals: 1)
            }
        }
        .formStyle(.grouped)
    }

    // MARK: Native macOS Grouped Form (Mic)
    private var micForm: some View {
        Form {
            Section {
                Toggle("启用麦克风实时降噪", isOn: Binding(
                    get: { micBinding.wrappedValue.enabled != 0 },
                    set: { var m = micBinding.wrappedValue; m.enabled = $0 ? 1 : 0; micBinding.wrappedValue = m }
                ))
            } header: {
                Text("输入降噪引擎")
            } footer: {
                Text("内置麦克风与外置耳麦使用独立状态机与滤波器组，支持多 DMA 并发录音。")
            }

            Section("降噪与人声参数") {
                nativeSliderRow("自适应噪声门 (Noise Gate)", value: Binding(
                    get: { Double(micBinding.wrappedValue.noiseGate) },
                    set: { var m = micBinding.wrappedValue; m.noiseGate = UInt8($0); micBinding.wrappedValue = m }
                ), range: 0...100, suffix: "%")

                nativeSliderRow("语音清晰度 (Voice Clarity)", value: Binding(
                    get: { Double(micBinding.wrappedValue.voiceClarity) },
                    set: { var m = micBinding.wrappedValue; m.voiceClarity = UInt8($0); micBinding.wrappedValue = m }
                ), range: 0...100, suffix: "%")
            }

            Section("处理链路") {
                LabeledContent("高通滤波") { Text("120 Hz 风扇与低频轰鸣滤除").foregroundStyle(.secondary) }
                LabeledContent("语音均衡") { Text("2.6 kHz 人声清晰 / 7.2 kHz 柔化齿音").foregroundStyle(.secondary) }
                LabeledContent("滞回门限") { Text("200 ms 保持时间防吞字").foregroundStyle(.secondary) }
            }
        }
        .formStyle(.grouped)
    }

    private func nativeSliderRow(_ title: String, value: Binding<Double>, range: ClosedRange<Double>, suffix: String, decimals: Int = 0) -> some View {
        LabeledContent(title) {
            HStack(spacing: 10) {
                Slider(value: value, in: range)
                    .frame(width: 220)
                Text(decimals == 0
                     ? "\(Int(value.wrappedValue.rounded()))\(suffix)"
                     : String(format: "%+.1f%@", value.wrappedValue, suffix))
                    .font(.system(.caption, design: .monospaced))
                    .monospacedDigit()
                    .foregroundStyle(.secondary)
                    .frame(width: 56, alignment: .trailing)
            }
        }
    }
}

@main
struct OpenDolbyAppMain: App {
    init() {
        NSApplication.shared.setActivationPolicy(.regular)
        NSApplication.shared.activate(ignoringOtherApps: true)
    }
    var body: some Scene {
        WindowGroup("OpenDolby") {
            ContentView()
        }
    }
}
