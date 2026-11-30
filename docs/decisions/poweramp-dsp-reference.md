# Poweramp DSP reference evidence

Static study of the supplied Poweramp APK, package `com.maxmpz.audioplayer`, version `build-1038-uni` (1038009). APK SHA-256 `029bdaa9e90c3c83fd783850ffd8ee12356983257c8439e931e9cd8a8fea6040`. The APK was read locally and was never executed during this study.

## Observations

| Evidence | Finding | Howl decision |
|---|---|---|
| REA 6.10.1, `inspect-artifact` | APK inventory reported complete container coverage and zero integrity contradictions. The APK contains ARM64 and ARMv7 libraries. | Use this exact build for any follow-up comparison. |
| REA 6.10.1, `inspect-native-exports` on `lib/arm64-v8a/libpowerampcore.so` | The stripped ARM64 ELF exposes `JNI_OnLoad`, `JNI_OnUnload`, `internal_register_dsp` and `pa_register_dsp`. The named exports do not expose an EQ algorithm. | Keep Howl’s response curve and audio processing tied to Howl’s own coefficients. |
| Android SDK resource inspection, `eq_parametric_hint` and `pref_parametric_equ_desc` | The packaged help describes manually adding parametric bands and returning to Graphic mode by recalling a Graphic preset. | Give Howl explicit mode controls and update mode, response and editors together on preset recall. |
| Android SDK resource inspection, `preamp`, `limiter`, `pref_headroom_gain` and `pref_summary_headroom_gain` | The APK declares distinct preamp, limiter and headroom controls or labels. The packaged help describes headroom as room for boosts and mentions the resulting volume tradeoff. | Show user preamp, automatic attenuation and sample peak independently. Evaluate any limiter as a separate processing stage. |
| Targeted DEX decompilation using JADX | The APK’s `Coefs` class declares distinct native methods for per-band coefficient calculation and filter response evaluation. `PeqNativeUtils` declares sample-rate queries and deferred and commit parameter calls. The declarations establish available operations. They do not establish the active playback implementation or the calling path for the displayed curve. | Specify a rate-aware response and complete settings updates from the same applied settings snapshot. Test the plotted response against rendered sweeps. |
| Native string scan of the same ARM64 ELF | The binary contains names for parametric EQ utilities, preamp, output headroom and ReplayGain metadata. A string alone gives no signal-flow or behavior guarantee. | Keep EQ-dependent trim, track loudness matching and overload protection separate in Howl’s specification. |

## Reproduction

Use the published `rea-agents@6.10.1` package from [morluto/rea](https://github.com/morluto/rea). Pass the supplied APK as `$reference_apk` and its extracted ARM64 audio core as `$reference_core`. Run from a scratch directory. [REA CLI and evidence guide](https://github.com/morluto/rea/blob/main/docs/getting-started/cli.md)

```sh
rea inspect-artifact "$reference_apk" --detail summary --evidence_output apk-evidence.json --json
unzip -p "$reference_apk" lib/arm64-v8a/libpowerampcore.so > "$reference_core"
rea inspect-native-exports "$reference_core" --json
aapt dump --values resources "$reference_apk"
strings "$reference_core"
```

- APK inventory evidence ID `ev_e86dd4911a7b5e4ac114a51d163a14d757ad0774293d7120d94148dccaa67cb3`
- ARM64 audio core SHA-256 `de3b9a9b5be120a4669f4d1d86329006c6b0c517e1aad565aaa9452d3a60f433`
- Native export evidence ID `ev_de03f6566b85916e14c74bb8ad3d4ae27673f8df6499e8a3d1a2609e41062b16`

## Provider coverage

REA completed the APK inventory and ARM64 native export inspection. Its JADX provider could not complete the Java process baseline check in this environment. The DEX observation above came from invoking JADX directly with the same verified jadx-headless-mcp 0.7.1 JAR and retrieving the two named classes through its API. REA 6.10.1 requires Ghidra 12.2 or newer. A follow-up used the installed Ghidra 12.1.4 directly in headless mode.

## Direct Ghidra follow-up

AArch64 relative relocations tie the JNI names and descriptors to ELF virtual addresses. Ghidra’s import base is `0x100000`, so its displayed addresses are that much higher.

| Native entry | ELF virtual address |
|---|---|
| Single-band coefficients | `0x307c58` |
| Multi-band coefficients | `0x307df8` |
| Frequency-response evaluator | `0x308198` |
| Gain-related coefficient update | `0x308610` |

The single-band coefficient and response entries call the same coefficient helper at ELF address `0x307714`. The helper selects among filter types and returns five coefficients normalized by the leading denominator coefficient. Its branches have the shapes of standard second-order low-pass, high-pass, peaking and shelving filters. The frequency-response entry uses those coefficients to calculate magnitude across a frequency grid. This supports a shared coefficient model for Howl’s response display. Howl’s validation still compares its own plotted response to rendered audio.

## Unverified behavior

The mapping of every filter mode and its parameter scaling, the active playback stage order, limiter response, transition timing and audible results require further evidence. The decompiled response helper establishes filter math for this code path. It does not establish which paths run during playback. Phase 9.1 uses level-matched playback and a known route to check observable behavior. Phase 9.2 designs Howl’s original signal path, and Phase 9.3 keeps the existing Howl palette and typography.
