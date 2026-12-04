import Foundation
import IOKit

let kOpenDolbyConfigMagic: UInt32   = 0x4F444C42
let kOpenDolbyConfigVersion: UInt32 = 3

enum OpenDolbyPreset: UInt8, CaseIterable, Identifiable {
    case flat    = 0
    case dynamic = 1
    case gaming  = 2
    case movie   = 3
    case music   = 4
    case voice   = 5
    case scout   = 6
    case night   = 7
    case custom  = 8

    var id: UInt8 { rawValue }
    var title: String {
        switch self {
        case .flat:    return "Flat 直通"
        case .dynamic: return "Dynamic 全能"
        case .gaming:  return "Gaming 游戏"
        case .movie:   return "Movie 电影"
        case .music:   return "Music 音乐"
        case .voice:   return "Voice 人声"
        case .scout:   return "Scout FPS"
        case .night:   return "Night 夜间"
        case .custom:  return "Custom 自定义"
        }
    }
    var shortTitle: String {
        switch self {
        case .flat:    return "Flat"
        case .dynamic: return "Dynamic"
        case .gaming:  return "Gaming"
        case .movie:   return "Movie"
        case .music:   return "Music"
        case .voice:   return "Voice"
        case .scout:   return "Scout FPS"
        case .night:   return "Night"
        case .custom:  return "Custom"
        }
    }
    var subtitle: String {
        switch self {
        case .flat:    return "原声直通"
        case .dynamic: return "全能自适应"
        case .gaming:  return "3D 环绕声场"
        case .movie:   return "影院宽银幕"
        case .music:   return "Hi-Fi 润色"
        case .voice:   return "人声对白"
        case .scout:   return "脚步声定位"
        case .night:   return "夜间防爆音"
        case .custom:  return "用户微调"
        }
    }
    var sfSymbol: String {
        switch self {
        case .flat:    return "waveform.path"
        case .dynamic: return "sparkles"
        case .gaming:  return "gamecontroller.fill"
        case .movie:   return "film.fill"
        case .music:   return "music.note"
        case .voice:   return "waveform.and.mic"
        case .scout:   return "scope"
        case .night:   return "moon.stars.fill"
        case .custom:  return "slider.horizontal.3"
        }
    }
}

struct EndpointConfigC {
    var enabled: UInt8 = 1
    var presetId: UInt8 = 1
    var hpfHz: UInt16 = 80
    var eq0: Int16 = 0; var eq1: Int16 = 0; var eq2: Int16 = 0; var eq3: Int16 = 0; var eq4: Int16 = 0
    var eq5: Int16 = 0; var eq6: Int16 = 0; var eq7: Int16 = 0; var eq8: Int16 = 0; var eq9: Int16 = 0
    var bassEnhance: UInt8 = 45
    var stereoWidth: UInt8 = 74
    var dialogueEnhance: UInt8 = 30
    var volumeLeveler: UInt8 = 55
    var preampTenthsDb: Int16 = 0
    var crystalizer: UInt8 = 45
    var binauralCrossfeed: UInt8 = 0
    var tubeWarmth: UInt8 = 22
    var r0: UInt8 = 0; var r1: UInt8 = 0; var r2: UInt8 = 0

    var eqArray: [Double] {
        get { [eq0, eq1, eq2, eq3, eq4, eq5, eq6, eq7, eq8, eq9].map { Double($0) / 10.0 } }
        set {
            let v = (0..<10).map { Int16(max(-120, min(120, Int((newValue[$0] * 10.0).rounded())))) }
            eq0 = v[0]; eq1 = v[1]; eq2 = v[2]; eq3 = v[3]; eq4 = v[4]
            eq5 = v[5]; eq6 = v[6]; eq7 = v[7]; eq8 = v[8]; eq9 = v[9]
        }
    }
}

struct MicConfigC {
    var enabled: UInt8 = 1
    var noiseGate: UInt8 = 45
    var voiceClarity: UInt8 = 40
    var reserved: UInt8 = 0
}

struct OpenDolbyConfigC {
    var magic: UInt32 = kOpenDolbyConfigMagic
    var version: UInt32 = kOpenDolbyConfigVersion
    var speaker = EndpointConfigC()
    var headphone = EndpointConfigC(enabled: 1, presetId: 1, hpfHz: 0,
                                    bassEnhance: 25, stereoWidth: 68, dialogueEnhance: 20, volumeLeveler: 35,
                                    crystalizer: 35, binauralCrossfeed: 20)
    var mic = MicConfigC()
}

struct OpenDolbyStatusC {
    var magic: UInt32 = 0
    var version: UInt32 = 0
    var hookAttached: UInt32 = 0
    var lastSampleRate: UInt32 = 48000
    var speakerFrames: UInt64 = 0
    var headphoneFrames: UInt64 = 0
    var micFrames: UInt64 = 0
}

final class OpenDolbyClient: ObservableObject {
    @Published var connected: Bool = false
    @Published var hookAttached: Bool = false
    @Published var sampleRate: UInt32 = 48000
    @Published var speakerFrames: UInt64 = 0
    @Published var headphoneFrames: UInt64 = 0
    @Published var micFrames: UInt64 = 0
    @Published var hasSpeaker: Bool = true
    @Published var hasHeadphone: Bool = false
    @Published var hasMic: Bool = false

    private var pollTimer: Timer?
    @Published var config = OpenDolbyConfigC()
    @Published var statusMessage: String = "正在连接 OpenDolby.kext..."

    private var conn: io_connect_t = 0

    init() {
        connect()
        pollTimer = Timer.scheduledTimer(withTimeInterval: 1.5, repeats: true) { [weak self] _ in
            self?.refreshActiveEndpoints()
            self?.refreshStatusOnly()
        }
    }
    deinit {
        pollTimer?.invalidate()
        if conn != 0 { IOServiceClose(conn) }
    }

    func connect() {
        if conn != 0 { IOServiceClose(conn); conn = 0 }
        let service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching("OpenDolbyService"))
        guard service != 0 else {
            connected = false; hookAttached = false
            statusMessage = "未检测到 OpenDolby.kext（请确认已通过 OpenCore 加载）"
            return
        }
        defer { IOObjectRelease(service) }
        let kr = IOServiceOpen(service, mach_task_self_, 0, &conn)
        guard kr == KERN_SUCCESS else {
            connected = false
            statusMessage = "打开 OpenDolbyUserClient 失败 (0x\(String(kr, radix: 16)))"
            return
        }
        connected = true
        refresh()
    }

    func refresh() {
        guard conn != 0 else { return }
        var cfg = OpenDolbyConfigC()
        var cfgSize = MemoryLayout<OpenDolbyConfigC>.size
        if IOConnectCallStructMethod(conn, 0, nil, 0, &cfg, &cfgSize) == KERN_SUCCESS {
            config = cfg
        }
        var st = OpenDolbyStatusC()
        var stSize = MemoryLayout<OpenDolbyStatusC>.size
        if IOConnectCallStructMethod(conn, 3, nil, 0, &st, &stSize) == KERN_SUCCESS {
            hookAttached = (st.hookAttached != 0)
            sampleRate = st.lastSampleRate
            speakerFrames = st.speakerFrames
            headphoneFrames = st.headphoneFrames
            micFrames = st.micFrames
            statusMessage = hookAttached ? "OpenHDA 内核引擎已挂载（实时生效）" : "内核已加载，等待 OpenHDA"
        }
        refreshActiveEndpoints()
    }

    func refreshStatusOnly() {
        guard conn != 0 else { return }
        var st = OpenDolbyStatusC()
        var stSize = MemoryLayout<OpenDolbyStatusC>.size
        if IOConnectCallStructMethod(conn, 3, nil, 0, &st, &stSize) == KERN_SUCCESS {
            hookAttached = (st.hookAttached != 0)
            sampleRate = st.lastSampleRate
            speakerFrames = st.speakerFrames
            headphoneFrames = st.headphoneFrames
            micFrames = st.micFrames
            statusMessage = hookAttached ? "OpenHDA 内核引擎已挂载（实时生效）" : "内核已加载，等待 OpenHDA"
        }
    }

    func refreshActiveEndpoints() {
        var iter: io_iterator_t = 0
        guard IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOAudioEngine"), &iter) == KERN_SUCCESS else {
            return
        }
        defer { IOObjectRelease(iter) }

        var foundSpk = false
        var foundHp  = false
        var foundMic = false
        var foundAnyOpenHda = false

        var svc = IOIteratorNext(iter)
        while svc != 0 {
            defer { IOObjectRelease(svc); svc = IOIteratorNext(iter) }
            let uid = (IORegistryEntryCreateCFProperty(svc, "IOAudioEngineGlobalUniqueID" as CFString, kCFAllocatorDefault, 0)?.takeRetainedValue() as? String) ?? ""
            let desc = (IORegistryEntryCreateCFProperty(svc, "IOAudioEngineDescription" as CFString, kCFAllocatorDefault, 0)?.takeRetainedValue() as? String) ?? ""
            if uid.contains("OpenHDA") {
                foundAnyOpenHda = true
                if uid.contains("OpenHDA-SPK") || desc == "Internal Speakers" { foundSpk = true }
                if uid.contains("OpenHDA-HP")  || desc == "External Headphones" { foundHp = true }
                if uid.contains("OpenHDA-IMIC") || uid.contains("OpenHDA-EMIC") || desc.contains("Microphone") { foundMic = true }
            }
        }
        if foundAnyOpenHda {
            hasSpeaker   = foundSpk
            hasHeadphone = foundHp
            hasMic       = foundMic
        } else {
            // Fallback when OpenHDA is not yet attached: show Speaker only until endpoints appear
            hasSpeaker   = true
            hasHeadphone = false
            hasMic       = false
        }
    }

    func pushConfig() {
        guard conn != 0 else { return }
        var cfg = config
        cfg.magic = kOpenDolbyConfigMagic
        cfg.version = kOpenDolbyConfigVersion
        let kr = IOConnectCallStructMethod(conn, 1, &cfg, MemoryLayout<OpenDolbyConfigC>.size, nil, nil)
        statusMessage = (kr == KERN_SUCCESS) ? "参数已实时写入内核" : "写入失败 (0x\(String(kr, radix: 16)))"
    }

    func applyPreset(isHeadphone: Bool, preset: OpenDolbyPreset) {
        guard conn != 0 else { return }
        let args: [UInt64] = [isHeadphone ? 1 : 0, UInt64(preset.rawValue)]
        if IOConnectCallScalarMethod(conn, 2, args, 2, nil, nil) == KERN_SUCCESS {
            refresh()
            statusMessage = "已切换预设：\(preset.title)"
        }
    }

    func nvramCommand() -> String {
        var cfg = config
        cfg.magic = kOpenDolbyConfigMagic
        cfg.version = kOpenDolbyConfigVersion
        let bytes = withUnsafeBytes(of: &cfg) { Array($0) }
        let encoded = bytes.map { String(format: "%%%02x", $0) }.joined()
        return "sudo nvram opendolby-cfg=\(encoded)"
    }
}
