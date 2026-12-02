import Foundation

/// Maps Apple `NSEvent.keyCode` values onto the ANSI positions that
/// `ttime_hardware_key_from_mac` expects.
///
/// On an ISO keyboard (common on AZERTY hardware), Apple puts “left of 1” on
/// `kVK_ISO_Section` (10) and the extra key between left Shift and Z on
/// `kVK_ANSI_Grave` (50). The core table is the other way round: 50 is E00
/// (left of 1) and 10 is B00. Swap those two before the lookup.
enum MacHardwareKey {
    static func ansiPosition(_ keyCode: UInt16, isoKeyboard: Bool) -> Int32 {
        let code = Int32(keyCode)
        guard isoKeyboard else { return code }
        switch code {
        case 10: return 50
        case 50: return 10
        default: return code
        }
    }
}
