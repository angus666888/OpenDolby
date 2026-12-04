import SwiftUI
import AppKit

let kEqLabels = ["31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"]

struct ContentView: View {
    @StateObject private var client = OpenDolbyClient()
    @State private var selectedTab: Int = 0 // 0 = Speaker, 1 = Headphone, 2 = Mic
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

    private var micBinding: Binding<MicConfigC> {
        Binding(
            get: { client.config.mic },
            set: { client.config.mic = $0; client.pushConfig() }
        )
    }

    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack {
                VStack(alignment: .leading, spacing: 2) {
                    Text("OpenDolby v14").font(.title2).bold()
                    Text(client.statusMessage).font(.caption).foregroundColor(client.hookAttached ? .green : .secondary)
                }
                Spacer()
                Button("刷新状态") { client.connect() }
            }

            Picker("音频端点", selection: $selectedTab) {
                Text("内置扬声器 (Speaker)").tag(0)
                Text("外接耳机 (Headphone)").tag(1)
                Text("麦克风降噪 (Mic)").tag(2)
            }
            .pickerStyle(.segmented)

            if selectedTab == 2 {
                GroupBox("A-Volute Nahimic 风格麦克风引擎") {
                    VStack(alignment: .leading, spacing: 12) {
                        Toggle("启用麦克风实时降噪与语音清晰化", isOn: Binding(
                            get: { micBinding.wrappedValue.enabled != 0 },
                            set: { var m = micBinding.wrappedValue; m.enabled = $0 ? 1 : 0; micBinding.wrappedValue = m }
                        ))
                        paramRow("自适应噪声门 (Noise Gate)", value: Binding(
                            get: { Double(micBinding.wrappedValue.noiseGate) },
                            set: { var m = micBinding.wrappedValue; m.noiseGate = UInt8($0); micBinding.wrappedValue = m }
                        ), range: 0...100, suffix: "%")
                        paramRow("语音清晰与稳定 (Voice Clarity)", value: Binding(
                            get: { Double(micBinding.wrappedValue.voiceClarity) },
                            set: { var m = micBinding.wrappedValue; m.voiceClarity = UInt8($0); micBinding.wrappedValue = m }
                        ), range: 0...100, suffix: "%")
                        Text("不说话时自动平滑压低风扇与环境底噪（带 200 ms 保持时间防吞字），说话时提升 2.6 kHz 语音清晰度。")
                            .font(.caption).foregroundColor(.secondary)
                    }
                    .padding(10)
                }
            } else {
                HStack {
                    Toggle("启用 OpenDolby 音效增强", isOn: Binding(
                        get: { endpointBinding.wrappedValue.enabled != 0 },
                        set: { var ep = endpointBinding.wrappedValue; ep.enabled = $0 ? 1 : 0; endpointBinding.wrappedValue = ep }
                    ))
                    Spacer()
                    Text("采样率: \(client.sampleRate) Hz").font(.caption).foregroundColor(.secondary)
                }

                let presets = OpenDolbyPreset.allCases.filter { $0 != .custom }
                LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 6), count: 4), spacing: 6) {
                    ForEach(presets) { preset in
                        Button(preset.title) {
                            client.applyPreset(isHeadphone: selectedTab == 1, preset: preset)
                        }
                        .frame(maxWidth: .infinity)
                        .buttonStyle(.borderedProminent)
                        .tint(endpointBinding.wrappedValue.presetId == preset.rawValue ? .accentColor : .gray.opacity(0.35))
                    }
                }

                GroupBox("10 段混合搁架/参量均衡器 (-12 ~ +12 dB)") {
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

                GroupBox("Dolby + DTS + Boom 3D + Creative + Waves + ViPER 增强") {
                    VStack(spacing: 7) {
                        paramRow("DTS TruBass 虚拟低音", value: Binding(
                            get: { Double(endpointBinding.wrappedValue.bassEnhance) },
                            set: { var ep = endpointBinding.wrappedValue; ep.bassEnhance = UInt8($0); ep.presetId = 8; endpointBinding.wrappedValue = ep }
                        ), range: 0...100, suffix: "%")

                        paramRow("3D 环绕与声场 (XTC+TruSurround)", value: Binding(
                            get: { Double(endpointBinding.wrappedValue.stereoWidth) },
                            set: { var ep = endpointBinding.wrappedValue; ep.stereoWidth = UInt8($0); ep.presetId = 8; endpointBinding.wrappedValue = ep }
                        ), range: 0...100, suffix: "%")

                        paramRow("Creative Crystalizer 瞬态扩张", value: Binding(
                            get: { Double(endpointBinding.wrappedValue.crystalizer) },
                            set: { var ep = endpointBinding.wrappedValue; ep.crystalizer = UInt8($0); ep.presetId = 8; endpointBinding.wrappedValue = ep }
                        ), range: 0...100, suffix: "%")

                        paramRow("ViPER AnalogX 电子管暖声", value: Binding(
                            get: { Double(endpointBinding.wrappedValue.tubeWarmth) },
                            set: { var ep = endpointBinding.wrappedValue; ep.tubeWarmth = UInt8($0); ep.presetId = 8; endpointBinding.wrappedValue = ep }
                        ), range: 0...100, suffix: "%")

                        paramRow("人声与瞬态细节 (Dialogue+Def)", value: Binding(
                            get: { Double(endpointBinding.wrappedValue.dialogueEnhance) },
                            set: { var ep = endpointBinding.wrappedValue; ep.dialogueEnhance = UInt8($0); ep.presetId = 8; endpointBinding.wrappedValue = ep }
                        ), range: 0...100, suffix: "%")

                        paramRow("3 段多频智能响度 (MBDRC)", value: Binding(
                            get: { Double(endpointBinding.wrappedValue.volumeLeveler) },
                            set: { var ep = endpointBinding.wrappedValue; ep.volumeLeveler = UInt8($0); ep.presetId = 8; endpointBinding.wrappedValue = ep }
                        ), range: 0...100, suffix: "%")

                        if selectedTab == 1 {
                            paramRow("DTS Headphone:X 双耳空间", value: Binding(
                                get: { Double(endpointBinding.wrappedValue.binauralCrossfeed) },
                                set: { var ep = endpointBinding.wrappedValue; ep.binauralCrossfeed = UInt8($0); ep.presetId = 8; endpointBinding.wrappedValue = ep }
                            ), range: 0...100, suffix: "%")
                        } else {
                            paramRow("扬声器高通保护 (HPF)", value: Binding(
                                get: { Double(endpointBinding.wrappedValue.hpfHz) },
                                set: { var ep = endpointBinding.wrappedValue; ep.hpfHz = UInt16($0); ep.presetId = 8; endpointBinding.wrappedValue = ep }
                            ), range: 0...160, suffix: " Hz")
                        }
                    }
                    .padding(6)
                }
            }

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
        .frame(width: 640)
    }

    private func paramRow(_ title: String, value: Binding<Double>, range: ClosedRange<Double>, suffix: String) -> some View {
        HStack {
            Text(title).frame(width: 215, alignment: .leading)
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
        WindowGroup { ContentView() }
            .windowResizability(.contentSize)
    }
}
