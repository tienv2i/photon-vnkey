// SPDX-License-Identifier: LGPL-2.1-or-later
use bamboo_core::{BracketMode, Config, Engine, InputMethodPreset, Mode, OutputOptions, W2uMode};

pub const VNI: u32 = 1;
pub const FIXED: u32 = 2;
pub const TRADITIONAL: u32 = 4;
pub const W_NONSTART: u32 = 8;
pub const W_ALWAYS: u32 = 16;
pub const BRACKETS: u32 = 32;
pub const TONE_FIRST: u32 = 64;
pub const AUTO_RESTORE: u32 = 128;
pub const RAW_OUTPUT: u32 = 256;

pub fn compose(keys: &str, flags: u32) -> String {
    let vni = flags & VNI != 0;
    let config = Config {
        auto_correct: flags & AUTO_RESTORE != 0,
        extended_onsets: false,
        extended_finals: false,
        free_tone_marking: flags & FIXED == 0,
        // Bamboo calls the first-vowel placement in “hòa” standard.
        std_tone_style: flags & TRADITIONAL != 0,
        w2u_mode: if vni {
            W2uMode::Disabled
        } else if flags & W_ALWAYS != 0 {
            W2uMode::Everywhere
        } else if flags & W_NONSTART != 0 {
            W2uMode::NonStart
        } else {
            W2uMode::Disabled
        },
        bracket_mode: if !vni && flags & BRACKETS != 0 {
            BracketMode::Everywhere
        } else {
            BracketMode::Disabled
        },
    };
    let preset = if vni {
        InputMethodPreset::Vni
    } else {
        InputMethodPreset::Telex
    };
    let mut engine = Engine::from_preset_with_config(preset, config);
    let check_undo_resurrect = flags & AUTO_RESTORE != 0 && flags & RAW_OUTPUT == 0;
    let mut english_tail: Option<String> = None;
    for key in keys.chars() {
        if let Some(ref mut s) = english_tail {
            if key == '\x08' {
                s.pop();
            } else {
                s.push(key);
            }
            continue;
        }
        if key == '\x08' {
            if flags & TONE_FIRST != 0
                && engine.get_processed_str(OutputOptions::TONE_LESS) != engine.output_str()
            {
                engine.process_key(if vni { '0' } else { 'z' }, Mode::Vietnamese);
            } else {
                engine.remove_last_output_char();
            }
        } else {
            let prev = if check_undo_resurrect && engine.output_str().is_ascii() {
                Some(engine.output_str().to_owned())
            } else {
                None
            };
            engine.process_key(key, Mode::Vietnamese);
            if let Some(mut base) = prev {
                let cur = engine.output_str();
                if cur.is_ascii() && cur.len() > base.len() + 1 {
                    base.push(key);
                    english_tail = Some(base);
                }
            }
        }
    }
    if let Some(s) = english_tail {
        return s;
    }
    let output_opts = if flags & RAW_OUTPUT != 0 {
        OutputOptions::RAW | OutputOptions::FULL_TEXT
    } else {
        OutputOptions::FULL_TEXT
    };
    engine.get_processed_str(output_opts)
}

/// # Safety
/// Input must be readable for len bytes and output writable for capacity bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn pv_compose(
    input: *const u8,
    len: usize,
    flags: u32,
    output: *mut u8,
    capacity: usize,
) -> usize {
    let bytes = unsafe { std::slice::from_raw_parts(input, len) };
    let Ok(keys) = std::str::from_utf8(bytes) else {
        return 0;
    };
    let result = compose(keys, flags);
    if result.len() > capacity {
        return 0;
    }
    unsafe { std::ptr::copy_nonoverlapping(result.as_ptr(), output, result.len()) };
    result.len()
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn telex() {
        for (input, want) in [
            ("Tieengs", "Tiếng"),
            ("Vieejt", "Việt"),
            ("dd", "đ"),
            ("aw", "ă"),
            ("ko", "ko"),
            ("dc", "dc"),
            ("coongty", "côngty"),
            ("phmi", "phmi"),
            ("nhw", "như"),
        ] {
            assert_eq!(compose(input, W_NONSTART), want, "{input}");
        }
    }
    #[test]
    fn vni() {
        assert_eq!(compose("Vie65t", VNI), "Việt");
    }
    #[test]
    fn deletion() {
        assert_eq!(compose("aas\x08", TONE_FIRST), "â");
        assert_eq!(compose("aas\x08", 0), "");
        assert_eq!(compose("tieengs\x08", 0), "tiến");
    }
    #[test]
    fn options() {
        assert_eq!(compose("[", BRACKETS), "ơ");
        assert_eq!(compose("w", W_ALWAYS), "ư");
    }
    #[test]
    fn tone_placement() {
        for (telex, vni, modern, traditional) in [
            ("hoaf", "hoa2", "hoà", "hòa"),
            ("khoer", "khoe3", "khoẻ", "khỏe"),
            ("thuyr", "thuy3", "thuỷ", "thủy"),
        ] {
            for (keys, flags) in [(telex, W_NONSTART), (vni, VNI)] {
                assert_eq!(compose(keys, flags), modern, "{keys}");
                assert_eq!(compose(keys, flags | TRADITIONAL), traditional, "{keys}");
            }
        }
    }
    #[test]
    fn auto_restore_and_raw() {
        for (input, want) in [
            ("text", "text"),
            ("world", "world"),
            ("restore", "restore"),
            ("wayland", "wayland"),
            ("Tieengs", "Tiếng"),
            ("Vieejt", "Việt"),
            ("booo", "boo"),
            ("booot", "boot"),
            ("boooo", "booo"),
            ("boook", "book"),
            ("boool", "bool"),
            ("book", "book"),
            ("thooongf", "thoòng"),
            ("boooo\x08", "boo"),
        ] {
            assert_eq!(compose(input, W_NONSTART | AUTO_RESTORE), want, "{input}");
        }
        assert_eq!(compose("tieengs", RAW_OUTPUT), "tieengs");
        assert_eq!(compose("tieengs\x08", RAW_OUTPUT), "tieens");
    }
}
