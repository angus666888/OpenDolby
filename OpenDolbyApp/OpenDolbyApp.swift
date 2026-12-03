import SwiftUI
import AppKit

let kEqLabels = ["31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"]

struct ContentView: View {
    @StateObject private var client = OpenDolbyClient()
    @State private var selectedTab: Int = 0 // 0 = Speaker, 1 = Headphone
    @State private var copiedNote: String = ""

    private var endpointBinding: Binding<EndpointConfigC> {
        Binding(
            get: { selectedTab == 0 ? client.config.speaker : client.config.headphone },
            set: { newVal in
                if selectedTab == 0 { client.config.speaker = newVal }
                else { client.config.headphone = newVal }
                client.pushConfig()
            }
        )
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text("OpenDolby").font(.title2).bold()
                    Text(client.statusMessage).font(.caption).foregroundColor(client.hookAttached ? .green : .secondary)
                }
                Spacer()
                Button("刷新状态") { client.connect() }
            }

            Picker("输出端点", selection: $selectedTab) {
                Text("内置扬声器 (Speaker)").tag(0)
                Text("外接耳机 (Headphone)").tag(1)
            }
            .pickerStyle(.segmented)

            HStack {
                Toggle("启用 OpenDolby 音效增强", isOn: Binding(
                    get: { endpointBinding.wrappedValue.enabled != 0 },
                    set: { var ep = endpointBinding.wrappedValue; ep.enabled = $0 ? 1 : 0; endpointBinding.wrappedValue = ep }
                ))
                Spacer()
                Text("采样率: \(client.sampleRate) Hz").font(.caption).foregroundColor(.secondary)
            }

            // Preset buttons
            HStack(spacing: 6) {
                ForEach(OpenDolbyPreset.allCases.filter { $0 != .custom }) { preset in
                    Button(preset.title) {
                        client.applyPreset(isHeadphone: selectedTab == 1, preset: preset)
                    }
                    .buttonStyle(.borderedProminent)
                    .tint(endpointBinding.wrappedValue.presetId == preset.rawValue ? .accentColor : .gray.opacity(0.35))
                }
            }

            // 10-Band EQ
            GroupBox("10 段参量均衡器 (-12 ~ +12 dB)") {
                HStack(alignment: .bottom, spacing: 10) {
                    ForEach(0..<10, id: \.self) { idx in
                        VStack(spacing: 4) {
                            Text(String(format: "%+.1f", endpointBinding.wrappedValue.eqArray[idx]))
                                .font(.system(size: 9, design: .monospaced))
                            Slider(
                                value: Binding(
                                    get: { endpointBinding.wrappedValue.eqArray[idx] },
                                    set: { val in
                                        var ep = endpointBinding.wrappedValue
                                        var arr = ep.eqArray
                                        arr[idx] = val
                                        ep.eqArray = arr
                                        ep.presetId = OpenDolbyPreset.custom.rawValue
                                        endpointBinding.wrappedValue = ep
                                    }
                                ),
                                in: -12.0...12.0
                            )
                            .rotationEffect(.degrees(-90))
                            .frame(width: 90, height: 24)
                            .frame(width: 34, height: 96)
                            Text(kEqLabels[idx]).font(.system(size: 10))
                        }
                    }
                }
                .padding(.vertical, 6)
            }

            // Psychoacoustic Enhancement Sliders
            GroupBox("杜比风格心理声学增强") {
                VStack(spacing: 8) {
                    paramRow("虚拟低音 (Bass Enhancer)", value: Binding(
                        get: { Double(endpointBinding.wrappedValue.bassEnhance) },
                        set: { var ep = endpointBinding.wrappedValue; ep.bassEnhance = UInt8($0); ep.presetId = 6; endpointBinding.wrappedValue = ep }
                    ), range: 0...100, suffix: "%")

                    paramRow("声场拓宽 (Stereo Widener)", value: Binding(
                        get: { Double(endpointBinding.wrappedValue.stereoWidth) },
                        set: { var ep = endpointBinding.wrappedValue; ep.stereoWidth = UInt8($0); ep.presetId = 6; endpointBinding.wrappedValue = ep }
                    ), range: 0...100, suffix: "%")

                    paramRow("人声/脚步增强 (Dialogue)", value: Binding(
                        get: { Double(endpointBinding.wrappedValue.dialogueEnhance) },
                        set: { var ep = endpointBinding.wrappedValue; ep.dialogueEnhance = UInt8($0); ep.presetId = 6; endpointBinding.wrappedValue = ep }
                    ), range: 0...100, suffix: "%")

                    paramRow("智能响度 (Volume Leveler)", value: Binding(
                        get: { Double(endpointBinding.wrappedValue.volumeLeveler) },
                        set: { var ep = endpointBinding.wrappedValue; ep.volumeLeveler = UInt8($0); ep.presetId = 6; endpointBinding.wrappedValue = ep }
                    ), range: 0...100, suffix: "%")

                    paramRow("扬声器高通保护 (HPF)", value: Binding(
                        get: { Double(endpointBinding.wrappedValue.hpfHz) },
                        set: { var ep = endpointBinding.wrappedValue; ep.hpfHz = UInt16($0); ep.presetId = 6; endpointBinding.wrappedValue = ep }
                    ), range: 0...150, suffix: " Hz")
                }
                .padding(6)
            }

            // Persistence to boot default (NVRAM)
            HStack {
                Button("复制开机固化命令 (NVRAM)") {
                    let cmd = client.nvramCommand()
                    NSPasteboard.general.clearContents()
                    NSPasteboard.general.setString(cmd, forType: .string)
                    copiedNote = "已复制 NVRAM 固化命令到剪贴板，在终端执行一次后下次开机免开 App 自动生效"
                }
                if !copiedNote.isEmpty {
                    Text(copiedNote).font(.caption).foregroundColor(.secondary)
                }
                Spacer()
            }
        }
        .padding(18)
        .frame(width: 620)
    }

    private func paramRow(_ title: String, value: Binding<Double>, range: ClosedRange<Double>, suffix: String) -> some View {
        HStack {
            Text(title).frame(width: 185, alignment: .leading)
            Slider(value: value, in: range)
            Text("\(Int(value.wrappedValue))\(suffix)")
                .font(.system(size: 11, design: .monospaced))
                .frame(width: 52, alignment: .trailing)
        }
    }
}

@main
struct OpenDolbyApp: App {
    var body: some Scene {
        WindowGroup {
            ContentView()
        }
        .windowResizability(.contentSize)
    }
}
