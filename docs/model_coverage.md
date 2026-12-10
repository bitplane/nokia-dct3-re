# DCT3 model coverage

This matrix owns product promotion state. Each row names the tested firmware
and composition; research-HLE or mask-compatibility results do not promote the
normal machine unless the normal machine itself runs that composition. Since
2026-12-04 normal machines may carry the full laboratory setup (lab cell,
borrowed DSP mask, reference clock and synthetic records); `(lab, NSE-1 mask)` and
`(lab, 8210 ROM6)` mark cells reached that way. `Yes` describes laboratory acceptance, not public-network or
electrical fidelity. Product contracts own detailed fixtures, gates and limits.

## Promotion rules

A cell requires a named reproducible gate or reviewed hardware/firmware
evidence. A declaration or acquired image is not execution evidence. PIN
acceptance and registration must precede an authenticated save boundary;
post-load events cannot satisfy those prerequisites. Exact state restoration
does not imply restoration of external SIP dialogs.

The levels are cumulative:

- **Booting**: the handset completes its evidenced flash, MAD2, CCONT, SIM and
  DSP bootstrap path without firmware hooks.
- **Interactive**: physical matrix inputs reproducibly drive normal firmware UI.
- **Registered**: the product's own radio packet grammar camps and completes
  Location Updating against the independent network peer.
- **Call control**: paging, ringing, physical Answer/End and clean teardown pass.
- **Internal media**: bidirectional GSM-FR crosses the firmware/DSP boundary,
  including FACCH substitution, degraded frames, SACCH coexistence and
  save-state replay.
- **Physical duplex**: isolated host microphone and playback paths pass without
  loopback, feedback, or UI-level injection.
- **Hardware-faithful**: all material product flash, DSP, PCM, COBBA and analogue
  topology claims are backed by hardware documentation, firmware analysis or
  reproducible traces. A working calibrated compatibility response is
  insufficient.

`Partial` in the Booting column means a deterministic execution boundary is
reached but the complete product boot acceptance gate does not currently pass.

## Product matrix

| Product / tested firmware | Booting | Interactive | Registered | Call control | Internal media | Physical duplex | Hardware-faithful | Contract and limiting boundary |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Nokia 5110i NSE-2 v5.53 PPM A | Yes (research, short-run) | Physical menus, SIM security and cold storage | Yes (lab, NSE-1 mask) | Yes (lab, NSE-1 mask) | No | No | No | Own uploads on unproved NSE-1 mask compatibility; bounded security/storage and menus, receive-supervision reset near 32 s. With provisioned DSP security records the `nse2ap5` lab cell completes native Location Updating and runs 90 s (`verify-5110i-lab-registration`); the contract withholds registration until operation beyond that is proved. With the 5110 profile's tuning records in its +0x200 layout and the phone code entered, it carries the lab SDCCH and TCH/F calls with speech both ways (`verify-5110i-lab-incoming-call`, `verify-5110i-lab-call`); lab and donor-calibration results do not promote these columns. Since 2026-12-04 the ordinary machine is the `nse2ap5` lab composition, on the borrowed NSE-1 DSP mask, with that gate's provisioned EEPROM as its default, the lab card inserted: it registers and carries the lab TCH/F call out of the box (`verify-rom4-out-of-box`). The former composition is `nse2mcu`. [Contract](5110i_bringup.md). |
| Nokia 8290 NSB-7 v5.22 PPM A | Yes (lab, 8210 ROM6) | Yes (lab, 8210 ROM6) | Yes (lab, 8210 ROM6) | Yes (lab, native) | Partial (lab, native: tones both ways, SIP both ways) | No | No | Since 2026-12-04 the ordinary `noki8290` is the `nsb7ap5` lab composition, on the acquired 8210 ROM6 DSP, with its generated storage and synthetic records as the default flash: it registers on the PCS1900 lab cell and calls out of the box (`verify-rom6-out-of-box`, `verify-8290-lab-registration`). Since 2026-12-09 its storage carries the 8890's band table and audio items ([donor tuning](8290_bringup.md#donor-rf-and-audio-tuning-2026-12-09)), so it passes the lab call, state, SIP and SMS gates. The former fail-closed composition is `nsb7mcu`; explicit nsb7hle separately qualifies laboratory phone services and SIP/physical HLE media. [Contract](8290_bringup.md). |
| Nokia 8290 NSB-7 v5.22 research-HLE `nsb7hle` | Yes (research) | Physical menus/input/storage | Yes (lab) | Incoming/outgoing SIP | Yes (HLE) | Yes (HLE) | No | Normal profile is fail-closed; explicit nsb7hle separately qualifies laboratory phone services and SIP/physical HLE media. Native resident code and speech are missing. [Contract](8290_bringup.md). |
| Nokia 6130 NSK-3 v5.61 PPM A | Bounded research menus | Physical code/menu/storage | Yes (lab, NSE-1 mask) | Yes (lab, NSE-1 mask) | No | No | No | Unproved NSE-1 mask compatibility, own NV fixtures and nominal ADC input; cold SIM/security/storage and bounded native restore. Reason-68 restart near 94 s on the plain composition. On the `nsk3ap5` DCS 1800 lab cell, with provisioned DSP security records, native Location Updating completes and it runs 70 s (`verify-6130-lab-registration`). After its phone code it answers the lab page with Send and carries the TCH/F call with both tones until End (`verify-6130-lab-call`). Since 2026-12-04 the ordinary machine is the `nsk3ap5` lab composition, on the borrowed NSE-1 DSP mask, with that gate's provisioned EEPROM as its default, the lab card inserted and the nominal ADC2: it registers and carries the lab TCH/F call out of the box (`verify-rom4-out-of-box`). The former composition is `nsk3mcu`. [Contract](6130_bringup.md). |
| Nokia 3210 NSE-8 v6.00 | Yes | Yes | Yes | Yes | Yes | Yes | Partial | Paired HLE phone/UI, security, storage and call/media gates; see protocol authorities below. Native speech and COBBA mux/gain remain separate. [Contract](mmi_layer.md). |
| Nokia 3210 NSE-8 v5.01 | Yes | Yes | Yes | Yes | Yes | Yes | Partial | Paired HLE phone/UI, security, storage and call/media gates; see protocol authorities below. Native speech and COBBA mux/gain remain separate. [Contract](mmi_layer.md). |
| Nokia 3310 NHM-5 v6.39 | Yes | Yes | Yes | Yes | Yes | Yes | Partial | Since 2026-12-06 the ordinary `noki3310` is the `nhm5ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`). The HLE acceptance gates moved with the former simulated-DSP composition to `nhm5sdsp`. Own 58-exchange bootstrap, radio/PCM and physical-input acceptance; HLE calls/media and persistent services. Saved-tone pitch and analogue gain remain unproved. `nhm5n6`/`nhm5ap5` run the own uploads on the acquired 8210 ROM6 with the own PMM and synthetic low records: native lab registration, calls, SIP and SMS (`verify-3310-lab-*`, [ROM6 trial](rom6_dsp_bringup.md#3310-nhm-5-compatibility-trial)). [Contract](cross_rom_confidence.md). |
| Nokia 3330 NHM-6 v4.50E | Yes | Yes | Yes | Yes | Yes | Yes | Partial | Since 2026-12-06 the ordinary `noki3330` is the `nhm6ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`). The HLE acceptance gates moved with the former simulated-DSP composition to `nhm6sdsp`. Own fresh/preserved PMM, physical security/clock setup and HLE phone/media acceptance; derived phone-code repair is a separate fixture, not canonical provisioning. `nhm6n6`/`nhm6ap5` run the own uploads on the acquired 8210 ROM6 with the own virgin journal and synthetic low records: native lab registration, calls, SIP and SMS (`verify-3330-lab-*`, [ROM6 trial](rom6_dsp_bringup.md#3330-nhm-6-compatibility-trial)). [Contract](cross_rom_confidence.md). |
| Nokia 3410 NHM-2 v5.46E | Yes | Yes | Yes | Yes | Yes | Yes | Partial | Native ST flash/PMM and own HLE radio/PCM acceptance; encrypted degraded media and neutral-gain physical duplex. Native speech remains unproved. [Contract](cross_rom_confidence.md). |
| Nokia 5110 NSE-1 v5.30 | Yes | Yes | Yes (lab, native) | Yes (lab, native) | Yes (lab, native: FR both ways, FACCH, SACCH, state round trips, degraded frames) | No | Partial | Recovered ROM4 on the native C54x: physical menu/save/power gates, native Location Updating, incoming and dialled TCH/F calls with native GSM-FR speech both ways, FACCH signalling, SACCH, End and network clearing, mid-call state round trips, and host and PJSUA SIP remotes (`verify-5110-lab-*`). Laboratory waveforms, not received RF; host microphone/speaker and analogue gain are not qualified. Since 2026-12-04 the ordinary `noki5110` is that lab composition with the lab EEPROM as its default, so it registers and takes the lab call out of the box (`verify-5110-out-of-box`); `nse1nc` keeps the no-cell composition. [Contract](rom4_rf_control.md). |
| Nokia 2100 NAM-2 v5.84 PPM E | Partial | Yes (bounded donor fixture) | No | No | No | No | No | verify-2100-frontier/MBUS qualify board and terminal contracts. v5.84 donor-tail Wrong code and v5.21 own-checksum/C3 Code accepted are distinct instruments; neither proves usable idle. [Contract](2100_bringup.md). |
| Nokia 2100 NAM-2 v5.21 Sharp-labelled full image | Partial | Yes (security editor) | No | No | No | No | No | verify-2100-frontier/MBUS qualify board and terminal contracts. v5.84 donor-tail Wrong code and v5.21 own-checksum/C3 Code accepted are distinct instruments; neither proves usable idle. With the sibling wake contract, late physical input now reaches the v5.21 set-time prompt (`verify-2100-late-input`); usable idle, SIM and radio remain unproved. [Contract](2100_bringup.md). |
| Nokia 3610 NAM-1 v5.11 PPM E | Partial | Yes (service application + terminal) | No | No | No | No | No | Own MCU, display and M2BUS service application; missing matching NAM-1 PMM excludes the normal application task batch. [Contract](3610_bringup.md). |
| Nokia 5210 NSM-5 v5.40 PPM E | Yes | Yes | Yes | Yes | Yes | Yes | Partial | Since 2026-12-06 the ordinary `noki5210` is the `nsm5ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`). The HLE acceptance gates moved with the former simulated-DSP composition to `nsm5sdsp`. Own radio, display, keypad and MIC2/EAR contracts; HLE calls/media, SIM/Phone storage, security and supplementary services. Capacity/native speech/gain remain scoped separately. `nsm5n6`/`nsm5ap5` run the own uploads on the acquired 8210 ROM6 with the own virgin journal and synthetic low records: native lab registration, calls, SIP and SMS (`verify-5210-lab-*`, [ROM6 trial](rom6_dsp_bringup.md#5210-nsm-5-compatibility-trial)). [Contract](5210_bringup.md). |
| Nokia 6110 NSE-3 v4.06 PPM B (ROM3 candidate) | No | No | No | No | No | No | No | ROM3/ROM4 verifier families are independently mapped. Matching internal ROM, storage and final DSP publication remain missing; no executable promotion. [Contract](6110_bringup.md). |
| Nokia 6110 NSE-3 v5.48 PPM B (ROM3) | No | No | No | No | No | No | No | ROM3/ROM4 verifier families are independently mapped. Matching internal ROM, storage and final DSP publication remain missing; no executable promotion. [Contract](6110_bringup.md). |
| Nokia 6110 NSE-3 v05.48 PPM B (ROM4) | No | No | No | No | No | No | No | ROM3/ROM4 verifier families are independently mapped. Matching internal ROM, storage and final DSP publication remain missing; no executable promotion. [Contract](6110_bringup.md). |
| Nokia 8210 NSM-3 v5.31 PPM C (ROM6) | Yes (lab, 8210 ROM6) | Yes | Yes | Yes | Yes (HLE) | Yes (HLE) | No | Since 2026-12-06 the ordinary `noki8210` is the `nsm3ap5` lab composition with that gate's provisioned flash as its default: it registers and carries the lab call out of the box (`verify-rom6-out-of-box`); the former simulated-DSP composition is `nsm3sdsp`. Its earpiece is clean since the 2026-12-07 interrupt-entry fix ([8210_bringup.md](8210_bringup.md#earpiece-filter-and-interrupt-entry-2026-12-07)). Explicit HLE and acquired base-record comparison, not normal native support. Own GSM900/DCS, cold software services, SIP and physical media gates; factory data remain unproved. Separate nsm3ap5 completes native TCH/F calls in the lab cell on the same-model ROM6 with synthetic records, including SIP both ways and mid-call restoration (`verify-8210-lab-call`, `-state`, `-sip-call`, `-sip-outgoing-call`). [Contract](8210_bringup.md). |
| Nokia 6210 NPE-3 v5.56 PPM C | Yes (lab, 8210 ROM6) | Yes (research HLE; bounded native candidate) | Yes (laboratory HLE) | Yes (HLE signaling) | No | No | No | Since 2026-12-06 the ordinary `noki6210` is the `npe3ap5` lab composition (45.5 MHz reference clock, acquired 8210 ROM6, its own synthetic records as default flash): it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`); the former simulated-DSP composition is `npe3sdsp`. npe3hle qualifies coherent signaling, storage/security and restoration. Separate npe3r6 proves own native uploads, Menu and SIM-contact cold readback before a reason-68 software reset near 32s; fitted mask, sustained native service and speech remain unproved. Normal machine stays fail-closed. [Contract](6210_bringup.md). |
| Nokia 6210 NPE-3 v5.56 PPM C native ROM6 lab (`npe3ap5`) | Partial (45.5 MHz reference clock, synthetic records) | Physical Send/End/dialling | Yes (lab LU Accept; camping not stable) | Yes (lab, native) | Yes (lab, native: FR both ways, FACCH, SACCH, degraded frames, state round trips) | Partial (host MIC2 in and EAR out through the native codecs, neutral gain; live playback is not continuous below real-time speed) | No | Captured program pages 0 and 1 on the native C54x: incoming (early/late assignment) and dialled TCH/F calls with lab tones, host media and PJSUA SIP remotes both ways, End and network clearing (`verify-6210-lab-sip-call`, `verify-6210-lab-sip-outgoing-call`), native SMS both ways (`verify-6210-lab-sms`), and host audio through the board's MIC2/EAR routes (`verify-6210-lab-physical-duplex`). Higher program pages are not captured. [Contract](rom6_rf_interface.md#native-traffic-program-page-boundary). |
| Nokia 7110 NSE-5 v5.01 PPM C | Partial | No | No | No | No | No | No | Own full backups, separate PMM and one-byte consistency fixture have distinct checksum/native serial-poll boundaries; no usable handset or fitted-mask acceptance. [Contract](7110_bringup.md). |
| Nokia 8250 v5.02 PPM K | Partial (native ROM6 trial reaches idle) | Physical code/menu/SMS (research) | Yes (lab, native) | Yes (lab, native) | Partial (lab, native: tones both ways, SIP both ways, state round trips) | No | No | Since 2026-12-04 the ordinary `noki8250` is the `nsm3dap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`). The former verifier-boundary composition is `nsm3dmcu`. `nsm3dn6` runs the own MCU, PMM and uploads on the acquired 8210 ROM6 (its bootstrap fragment is the 8850's): the acquired PMM boots to Security code, Time and idle with no reset in 70 s, but its records fail the DSP's validation. `nsm3dap5` with synthetic records registers and carries lab, SIP and SMS traffic (`verify-8250-lab-call`, `-state`, `-sip-call`, `-sip-outgoing-call`, `-sms`). Fitted mask, clock and original record pairing remain unproved. [Contract](8xxx_bringup.md#8250-native-rom6-compatibility-trial). |
| Nokia 8850 v5.31 C | Yes (lab, 8210 ROM6) | Yes (research) | Yes (research) | Yes (research) | Yes (HLE) | Yes (HLE) | No | Since 2026-12-06 the ordinary `noki8850` is the `nsm2ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`); the former simulated-DSP composition is `nsm2sdsp`. Explicit nsm2hle qualifies own physical software services, SIP/media and restoration; normal DSP-result wait and native speech remain unresolved. Separate nsm2r6 runs own uploads on the acquired ROM6 with physical security code and Menu frames before a no-cell reason-68 reset at 32 s; nsm2ap5 in the lab cell registers and completes an incoming TCH/F speech call with synthetic records, including mid-call state round trips and PJSUA SIP both ways (`verify-8850-lab-call`, `-state`, `-sip-call`, `-sip-outgoing-call`). [Contract](8xxx_bringup.md). |
| Nokia 8890 v12.20 C | Yes (lab, 8210 ROM6) | Yes | Yes | Yes | Yes (HLE) | Yes (HLE) | Partial | Since 2026-12-06 the ordinary `noki8890` is the `nsb6ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab GSM900 TCH/F call out of the box (`verify-rom6-out-of-box`); the former simulated-DSP composition is `nsb6sdsp`. Explicit nsb6hle qualifies own GSM900/PCS1900 software/SIP/media and restore gates, including documented 512 kHz/64-clock PCM. Separate nsb6ap5 completes a native GSM900 TCH/F speech call in the lab cell on the acquired ROM6 with synthetic records (`verify-8890-lab-call`, `-state`, `-sip-call`, `-sip-outgoing-call`); PCS1900 is not exercised natively; fitted-mask speech, gain and factory data remain unproved. [Contract](8xxx_bringup.md). |
| Nokia 6250 v5.03 PPM C | Yes (lab, 8210 ROM6) | Yes (research PMM comparison) | Yes (research) | Yes (research) | No | No | No | Since 2026-12-06 the ordinary `noki6250` is the `nhm3ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`); the former simulated-DSP composition is `nhm3sdsp`. Explicit HLE/initial-record PMM comparison. Coherent carrier-19 phone signaling and cold software services have separate gates; older mismatched-carrier controls do not qualify them. Separate nhm3ap5 registers and completes a native TCH/F speech call in the lab cell on the acquired ROM6 with synthetic records (`verify-6250-lab-call`, `-state`, `-sip-call`, `-sip-outgoing-call`). [Contract](6250_bringup.md). |
| Nokia 5510 NPM-5 v3.53 PPM C | Partial (native ROM6 trial reaches idle) | MU4 HLE keys: code, menu, QWERTZ SMS (research) | Yes (lab, native) | Yes (lab, native) | Partial (lab, native: tones both ways, SIP both ways, state round trips) | No | No | MA4 handset stops at missing 2c75 or a separate HLE diagnostic frame. `nmp5n6` runs the own uploads on the acquired 8210 ROM6 with a modelled AccIF (FBUS) port, a declared MU4 UI-controller HLE and the Twister 3350 journal as donor storage: security code, idle and menus. `nmp5ap5` with synthetic low records registers and carries lab, SIP and SMS traffic (`verify-5510-lab-call`, `-state`, `-sip-call`, `-sip-outgoing-call`, `-sms`). The MSP430 controller program, its real replies and scan codes, the mask and the PMM are unproved. Independent MU4 recording/metadata/playback scopes do not establish handset UI or phone services. Since 2026-12-04 the ordinary `noki5510` is the `nmp5ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`). `noki5510` is new; the `nmp5*` machines are its clones. [Contract](5510_bringup.md#native-rom6-compatibility-trial). |
| Nokia 8810 NSE-6 v6.02 PPM A | Partial | Diagnostic only | No | No | No | No | No | Own MCU with unproved NSE-1 mask and synthetic integrity/retry inputs has bounded UI/storage experiments; serial-control port36 completion, stable radio and speech remain unresolved. [Contract](8810_bringup.md). |
| Nokia 3350 NHM-9 v5.30 PPM A | Partial (native ROM6 trial reaches idle) | Physical code/menu/SMS (research) | Yes (lab, native) | Yes (lab, native) | Partial (lab, native: tones both ways, SIP both ways, state round trips) | No | No | Own MCU and 247-word upload; separate staged CALL861f missing-mask boundary. `nhm9n6` runs the own uploads on the acquired 8210 ROM6 with the Twister journal sector: physical security code, start-up and idle with menu navigation, no reset in 90 s. `nhm9ap5` with synthetic low records registers and carries lab, SIP and SMS traffic (`verify-3350-lab-call`, `-state`, `-sip-call`, `-sip-outgoing-call`, `-sms`). Provenance of that sector, fitted mask and clock are unproved. Since 2026-12-04 the ordinary `noki3350` is the `nhm9ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and carries the lab TCH/F call out of the box (`verify-rom6-out-of-box`). The former MCU composition is `nhm9mcu`. [Contract](3350_bringup.md#native-rom6-compatibility-trial). |
| Nokia 5130 NSK-1 v5.61 PPM A | Partial (native compatibility; late reset) | Physical code/menu/contacts and offline SMS | Yes (lab, NSE-1 mask) | Yes (lab, NSE-1 mask) | No | No | No | Own MCU with unproved native-mask comparison; physical menus, cold SIM/security/FDN/offline SMS and bounded restore. Reason-68 reset near 94 s on the plain composition. On the `nsk1ap5` DCS 1800 lab cell, with provisioned DSP security records, native Location Updating completes and it runs 70 s (`verify-5130-lab-registration`). After its phone code it answers the lab page with Navi and carries the TCH/F call with both tones until End (`verify-5130-lab-call`). Since 2026-12-04 the new normal machine `noki5130` is the `nsk1ap5` lab composition with that gate's provisioned EEPROM as default, the lab card and nominal ADC2: it registers and carries the lab TCH/F call out of the box (`verify-rom4-out-of-box`); `nsk1r4t` and `nsk1ap5` are its clones. [Contract](5130_bringup.md). |
| Other declared DCT3 products | No | No | No | No | No | No | No | Driver declarations and acquired service packages are not executable evidence. Extraction, matching storage inputs and product-specific contracts must be established before promotion. |
| Nokia 5190 NSB-1 v6.71 PPM A/B | Partial (graphical comparison) | Physical code/menu/storage | Yes (lab, NSE-1 mask) | Yes (lab, NSE-1 mask) | No | No | No | Own PPM/input/NV fixtures and unproved native-mask comparison; cold SIM/security/offline SMS, bounded Toolkit and restore. On the `nsb1ap5` PCS 1900 lab cell, with provisioned DSP security records (own flash checksum `5dff8fde`), native Location Updating completes, it runs 70 s without a restart, and it carries the lab call on TCH/F with both tones (`verify-5190-lab-registration`, `-lab-call`). Sustained operation remains unproved. Since 2026-12-04 the ordinary machine is the `nsb1ap5` lab composition, on the borrowed NSE-1 DSP mask, with that gate's provisioned EEPROM as its default, the lab card inserted: it registers and carries the lab TCH/F call out of the box (`verify-rom4-out-of-box`). The former composition is `nsb1mcu`. [Contract](5190_bringup.md). |
| Nokia 6150 NSM-1 v5.23 PPM C | Partial (graphical diagnostic) | Physical menus/SIM security/storage/local FDN | Yes (lab, NSE-1 mask) | Yes (lab TCH/F, untuned air) | No | No | No | Unproved native-mask comparison with explicit ADC/retry/template policy; physical SIM/Phone storage, security/FDN/Toolkit and bounded restore. On the untuned `nsm1ap5` GSM900 lab cell, with provisioned DSP security records (own flash checksum `9a1870dd`), native Location Updating completes (`verify-6150-lab-registration`); calls wait on the dedicated-mode synthesizer contract. Since 2026-12-04 the new normal machine `noki6150` is the `nsm1ap5` lab composition (untuned GSM900 cell) with that gate's provisioned EEPROM as default and nominal ADC2: it registers out of the box (`verify-rom4-out-of-box`); calls remain the dedicated-mode synthesizer boundary. `nsm1r4t`, `nsm1ap5` and `nsm1pcm` are its clones. [Contract](6150_bringup.md). |
| Nokia 6190 NSB-3 v6.13 | Partial (native compatibility) | Physical menus/SIM storage/security | Yes (lab, NSE-1 mask) | Yes (lab, NSE-1 mask) | No | No | No | Own NV/checksum inputs and unproved NSE-1 mask; bounded Toolkit/restore and accessory controls. Reason-68 reset near 94 s on the plain composition. On the `nsb3ap5` PCS 1900 lab cell, with provisioned DSP security records, native Location Updating completes and it runs 70 s (`verify-6190-lab-registration`). After its phone code it answers the lab page with Send and carries the TCH/F call with both tones until End (`verify-6190-lab-call`). Since 2026-12-04 the ordinary machine is the `nsb3ap5` lab composition, on the borrowed NSE-1 DSP mask, with that gate's provisioned EEPROM as its default, the lab card inserted and the nominal ADC2: it registers and carries the lab TCH/F call out of the box (`verify-rom4-out-of-box`). The former composition is `nsb3mcu`. [Contract](6190_bringup.md). |
| Nokia 8855 NSM-4 v5.18 | Yes (lab, 8210 ROM6) | Yes (lab, 8210 ROM6) | Yes (lab, 8210 ROM6) | Yes (lab, native) | Partial (lab, native: tones both ways, SIP both ways) | No | No | Own erased-storage/control runs stop at DSP ownership acknowledgement, and `nsm4stage` stops at the missing resident `CALL 861f`. `nsm4n6` runs the own uploads on the acquired 8210 ROM6. Erased storage gives `CONTACT SERVICE`; own-derived storage (prefix and calibration sums, retry byte; no PMM is acquired) with BLB-2 inputs and the own column-status register reaches the Security code, 12345 and idle. `nsm4ap5` registers natively (`verify-8855-lab-registration`). Since 2026-12-09 its storage carries the 5210's band tables and audio items ([donor tuning](8855_bringup.md#donor-rf-and-audio-tuning-2026-12-09)), so it passes the lab call, state, SIP and SMS gates. Since 2026-12-04 the ordinary `noki8855` is the `nsm4ap5` lab composition, on the acquired 8210 ROM6 DSP, with that gate's provisioned flash as its default: it registers and calls out of the box (`verify-rom6-out-of-box`). The former MCU composition is `nsm4mcu`. [Contract](8855_bringup.md). |

## Capability authorities

Use the product contract above for independent acceptance; shared protocol
support is not automatically supported on every handset.

| Capability | Shared contract and acceptance index |
| --- | --- |
| Boot, physical input, idle/menu and power | [Structural profiles](structural_regression.md), [MMI](mmi_layer.md), [cross-ROM differences](cross_rom_confidence.md). |
| SIM controller, files, security, FDN and Toolkit | [SIM hardware/card contract](sim_subsystem.md), [card scope](sim_emulator_scope.md), plus product-local physical/cold gates. |
| SIM/Phone contacts and persistence | Product bring-up contract; phone-bank capacity, multiple numbers, copy/move and local FDN rejection are separate qualifications. |
| Laboratory registration, mobility and call control | [Network contract](network_scouting.md), [supplementary call control](supplementary_call_control.md). |
| SMS, Smart Messaging and Cell Broadcast | [Ordinary SMS](ordinary_sms.md), [CBS/EMS](cell_broadcast_and_ems.md), and each product's storage/application gates. |
| USSD and forwarding | [Supplementary services](gsm_supplementary_services.md); interrogation, activation, cold persistence and host multi-turn behavior are distinct. |
| Host calls, SIP, media and external-epoch restoration | [Host bridge](external_call_bridge.md); signaling-only and physical-waveform gates remain separate. |
| Native DSP, RF and codec execution | [ROM4 loader](rom4_dsp_loader.md), [COBBA boundary](cobba_control_boundary.md), [CPU qualifications](c54x_execution_contracts.md). |
| Independent MU4 music recording/playback | [5510 composition boundary](5510_bringup.md), [AAC validation](aac_validation.md); not whole-handset support. |

## Portability cautions

- Packet length or similar numbering is not semantic evidence. Recover each
  product's command/report lifecycle and carrier agreement independently.
- A local FDN rejection, offline SMS draft or Toolkit refusal is not network
  registration, connected speech or successful proactive-command execution.
- Synthetic checksum/retry/diagnostic inputs retain their declared scope; a
  valid checksum does not make them factory provisioning.
- HLE audio with documented MIC/EAR wiring and neutral gains does not recover
  DSP-controlled analogue mux/gain behavior or establish native speech.
- The 6110 stays fail-closed until matching inputs or an independently accepted
  [bootstrap capture](6110_bootstrap_capture.md) supplies its missing boundary.

## Gaps to full support

Catalogued 2026-12-03 from the product contracts; it is a work list and
promotes nothing. Citations are `doc:line` at that date.

**Target.** A product is fully working when its *normal* machine boots, takes
physical input, registers, carries calls and speech on the product's own
firmware and DSP code. HLE is a fallback, and a separate lab or compatibility
machine is a step, not the goal. Hardware-faithful (analogue gain, COBBA mux,
measured timing, factory data) is a stretch tier.

**HW** needs something from a physical handset: a dump, a trace or a
measurement. **SW** can be done in the emulator, the firmware analysis, a
fixture, a gate or a document.

### Shared hardware needs

These unblock several products at once; they are ordered by how many products
each one unblocks.

1. **Fitted DSP masks.** Only the NSE-1 ROM4 (5110) and the 8210 ROM6
   (program pages 0 and 1) exist. The shared `dsp_prom`/`dsp_drom`/`dsp_pdrom`
   set used by the 3210, 3310, 3330, 3410, 5210, 2100 and 3610 is `0xFF`
   placeholder fill (`roms/README.md:179`). The 3350 and 5510 masks are
   `NO_DUMP`. The ROM4 siblings (5110i NSE-2, 6130 NSK-3, 5130 NSK-1, 6190
   NSB-3, 5190 NSB-1, 6150 NSM-1, 8810 NSE-6, 7110 NSE-5) run the 5110 mask as
   an unproved compatibility input. The 6210, 8850, 8890, 6250 and 8250 run
   the 8210 ROM6. The 8290 (MAD2WD1 v18 ROM5, `8290_bringup.md:2707`), 8855
   and 6110 have no executable mask.
2. **ROM6 program pages 2 and up** (`rom6_rf_interface.md:1068`).
3. **Factory EEPROM/PMM per product.** Every native lab call uses synthetic
   or donor records: ROM6 donor records park the DSP at `350a`
   (`rom6_rf_interface.md:302`); the 5110i and the DCS/PCS siblings borrow the
   5110's security and tuning records. Specific missing or broken images:
   8210 journal checksum `77e2/7b26` (`rom6_dsp_bringup.md:60`), 6250
   application checksum `6d57/7095` (`6250_bringup.md:294`), 3610 PMM
   `0x5f0000..0x5fffff` (`3610_bringup.md:82`), 2100 v5.84 PMM
   (`2100_bringup.md:757`), 7110 paired PMM (`7110_bringup.md:45`), 8290
   calibration and prefix journal (`8290_bringup.md:176`, `256`), 8250 PMM
   (`8xxx_bringup.md:19`), 8855 flash tail above `0x580000`
   (`8855_bringup.md:186`), 6110 24C64 (`6110_bringup.md:17`), 3350 and 5510.
4. **DSP clock per product.** The 6210 runs at a 45.5 MHz reference, against
   a calculated 78 MHz (`6210_bringup.md:128`). The 8850, 8890 and 6250 clocks
   are unconfirmed, and 13 MHz is assumed on the 8290, 8855 and 7110.
5. **Receive and RF timing traces.** MFI, ADC and INT0 ownership on ROM6
   (`rom6_rf_interface.md:1240`); the SCU-to-HAGAR synthesiser encoding
   (`rom6_rf_interface.md:1593`); the ROM4 port-27 word encoding
   (`rom4_rf_control.md:349`) and PLUSSA/SENA1 bit order. The prescaler and
   MFI capture model match only the 13 MHz reference (`rom4_rf_control.md:1296`).
6. **6110 bootstrap capture** of the DSP's final verdict at `0x10002`, or an
   F711604 internal ROM dump (`6110_bootstrap_capture.md:10`).
7. **Board measurements:** CCONT ADC channel 2 is a nominal hypothesis on the
   5130, 6190, 5190, 6150 and 8290; port-36 completion latency
   (`rom6_dsp_bringup.md:66`); DSP reset IMR (`rom6_dsp_bringup.md:36`).

### Shared software work

1. **Promote the lab results onto the normal machines.** Done for every
   product with a native lab composition (2026-12-06).
   Decided 2026-12-04: the full lab setup (cell, borrowed DSP mask, reference
   clock, synthetic records) goes onto the normal machines, product by
   product. Done for the 5110: `noki5110` is the `nse1ap5` composition with
   the lab EEPROM (`nse1_lab_eeprom.bin`, built by `make roms`) as its
   default, and `verify-5110-out-of-box` runs it with no provisioned NVRAM.
   The former no-cell composition is `nse1nc`, which the menu, power,
   save-state and C54x gates now use. Done for the 6130, 6190, 5190 and 5110i:
   each normal machine is its `*ap5` composition with that gate's provisioned
   EEPROM as default (`make rom4-lab-defaults`, pinned in
   `tools/make_rom4_lab_defaults.py`), the lab card and, on the 6130/6190,
   nominal ADC2; `verify-rom4-out-of-box`. Their own-MCU compositions are
   `nsk3mcu`, `nsb3mcu`, `nsb1mcu` and `nse2mcu`. Done for the 5130 and
   6150 with new normal machines `noki5130` and `noki6150` (their research
   machines are now its clones); the 6150 calls too since 2026-12-10. Done for the ROM6
   8250, 3350, 5510, 8290 and 8855: each normal machine is its `*ap5`
   composition on the acquired 8210 ROM6 with that gate's provisioned flash
   as default (`make rom6-lab-defaults`, pinned in
   `tools/make_rom6_lab_defaults.py`) and the lab cell the gates configure
   (`dct3_lab_cell_defaults`: 33 dBm ceiling, calls both ways with speech);
   `verify-rom6-out-of-box`. The 8290 and 8855 call since 2026-12-09 (donor
   RF and audio tuning). Their former
   compositions are `nsm3dmcu`, `nhm9mcu`, `nsb7mcu` and `nsm4mcu`; the 5510
   has the new `noki5510`. The 8850, 8890 and 6250 followed (2026-12-06;
   former compositions `nsm2sdsp`, `nsb6sdsp`, `nhm3sdsp`), each registering
   and calling out of the box, and the 8210 (`nsm3sdsp`), and the 3310, 3330 and 5210 (2026-12-06): their HLE acceptance
   gates, cfg fixtures and NVRAM namespaces moved to `nhm5sdsp`, `nhm6sdsp`
   and `nsm5sdsp`. The 3410 followed (2026-12-10): `noki3410` is the `nhm2ap5` composition with its lab flash as default, and its HLE suites, cfg fixtures and NVRAM namespace moved to `nhm2sdsp`. Sampled moved gates pass (menu, navigation, frontier, registration, paging, incoming and outgoing lifecycles, SMS inbox, smart-message persistence, flash PMM, SIP outgoing call, physical duplex, A5/1 degraded, model frontier state); `verify-3410-radio-reselection-same-lac` fails at the serving-cell commit, and `verify-3310-radio-reselection-same-lac` fails at its registration checkpoint on an untouched machine, so the same-LAC reselection gates were recorded as failing before this move. Both pass since 2026-12-10. With a listed neighbour, every channel change carries the `041202` header, so the registration checker now requires the release to repeat the run's own header. The 3410 reselects on its third visit to the neighbour (49 s), so its gate runs 55 s. All 24 reselection gates pass. The radio peer now answers a CHANNEL REQUEST that arrives during a new cell's validation (the NHM-5's post-reselection update came 34 s late, after invalidating EF_LOCI), and after a serving loss it answers the `03 05` SCH request before the background-scan grammar that shares its bytes (5210 loss recovery). Several 3410 gate times moved with its later registration and reselection. The 6210 completes it (2026-12-06): `noki6210` is the
   `npe3ap5` composition at the 45.5 MHz reference clock with its own
   synthetic records, and calls out of the box; the former composition is
   `npe3sdsp` (its research suites already ran on `npe3hle`). Every ROM6
   normal now defaults to the gates' lab cell (`dct3_lab_cell_defaults`), so
   `verify-rom6-out-of-box` writes no configuration.
2. **Reason-68 resets without a cell.** At about 94 s on the 6130
   (`2ab64a`, `6130_bringup.md:890`), 5130 (counter `10bf8a`) and 6190; at
   about 32 s on the 5110i (timer `dd`), 6210 and 8850 `*r6`; 8810 event D6
   at 31.97 s (`8810_bringup.md:384`). Cause found (2026-12-04): the native
   machines keep the backend's internal frame interrupt, which delivers no MFI
   captures. The receive path alone, with silent air and no cell, removes the
   reset on all six tested (5110i also needs MAD2 sleep-wake;
   [no-cell supervision](rom4_rf_control.md#no-cell-supervision-resets)).
   Moving the `*r4t`/`*r6` machines onto it is part of item 1's decision.
3. **Try the 8210 ROM6 on products that stop at a ROM6 address.** Done for
   the 8250 (2026-12-03: `nsm3dn6`/`nsm3dap5` boot and carry lab calls, SIP
   and SMS). Done for the 5510 (`nmp5n6`/`nmp5ap5`): with the Twister donor journal,
   AccIF and an MU4 HLE it reaches idle and passes the lab call, state, SIP
   and SMS gates. Tried for
   the 3350 (`nhm9n6`/`nhm9ap5`): with the Twister journal it reaches physical
   idle and passes the lab call, state, SIP and SMS gates. Done for the 8855
   (`nsm4n6`/`nsm4ap5`): own-derived storage (prefix, calibration and retry
   fixtures) reaches idle and lab registration. The 8290 (`nsb7n6`/`nsb7ap5`) runs past `2c75` on ROM6
   to native idle and lab registration, although its BOM names ROM5. With
   donor RF and audio tuning (the 5210's for the 8855, the 8890's for the
   8290; `tools/rom6_donor_calibration.py`) both pass all five lab gates
   (2026-12-09). Done for the 3310 (`nhm5n6`/`nhm5ap5`), 3330 (`nhm6n6`/`nhm6ap5`) and 5210 (`nsm5n6`/`nsm5ap5`), all five lab gates each. Done for the 3410 (`nhm2n6`/`nhm2ap5`, 2026-12-10): with DSP execution on register-2 bit 0 its ping-pong upload completes and it passes all five lab gates ([3410 on ROM6](rom6_dsp_bringup.md#3410-nhm-2-on-rom6)). Other listed ROM6
   candidates (`rom6_dsp_bringup.md:134`).
4. **New ROM4 lab machines.** Done for the 5190: `nsb1ap5` registers and
   carries the lab call (`verify-5190-lab-registration`, `-lab-call`). Done
   for the 6150 call (2026-12-10): on the untuned GSM900 cell `nsm1ap5`
   registers near 41 s, so the page falls at 48 s. After the phone code it
   answers and ends with its own Send and End keys and carries both tones on
   TCH/F (`verify-6150-lab-call`; `noki6150` out of the box). Tuned air is
   still open: its dedicated-mode synthesizer words do not fit the NSE-1
   model ([6150 lab call](6150_bringup.md#laboratory-registration-nsm1ap5)).
5. **Port-0x36 bit-`4000` completion** shared by the 8810 (`0x9142`) and
   7110 (`913e/9140`): done by the shared AccIF handshake (`nse6r4t`,
   `nse5r4t`). Re-run on master 2026-12-04: neither polls the port. The 8810
   then idles normally, but its LCD shows only garbled fragments
   ([display boundary](8810_bringup.md#current-display-boundary)). The 7110
   shows its documented two initialization cycles and a blank frame on
   erased storage.
6. **Sustained operation.** On 2026-12-04 the 6130, 6190, 5130 and 5110i lab
   machines (`nsk3ap5`, `nsb3ap5`, `nsk1ap5`, `nse2ap5`) and the 8850's
   (`nsm2ap5`) each ran 300 s from their saved post-registration storage.
   None reset, each made exactly one Location Update, and each was still
   taking receive captures at 299.7 s. No gate pins this yet. 6210 camping
   is not stable (`rom6_rf_interface.md:144`), and longer runs and calls
   after idle are unproved.
7. **Speed.** ROM6 calls run near or below real time (6210 lean path about
   1.0x, `rom6_rf_interface.md:1558`); 8850 SIP drops 69-117 outgoing frames
   (`8xxx_bringup.md:2101`).
8. **8210 lab call regression.** Resolved 2026-12-07: a C54x interrupt-entry
   ordering error (a foreground `POPM ST1` clearing INTM inside the ISR) let
   the 8210's per-sample earpiece filter overwrite its gains; ea42dc10 only
   moved the timing ([8210_bringup.md](8210_bringup.md#earpiece-filter-and-interrupt-entry-2026-12-07)).
9. **ROM4 normals' call defaults.** Done 2026-12-07: the 5110, 5110i, 6130,
   6190, 5190, 5130 and 6150 start with the lab call options their gates set
   (`dct3_lab_call_defaults`: incoming and outgoing TCH/F calls with speech;
   the ROM4 gates keep the 39 dBm ceiling, which `dct3_lab_cell_defaults` adds
   to 33 dBm for ROM6), so their out-of-box calls need no configuration.
   Other scenarios on a normal write entries carrying its defaults, since MAME
   ignores a cfg port whose defvalue differs.
10. **HLE gate repairs (2026-12-09).** The two failures found on 2026-12-06
   were the visible part of four stale expectations, and 26 HLE gates were
   rechecked:
   - The session has waited for Cipher Mode Complete before sending MM
     Information since 677ee4f7. Seven call and SMS checkers still required
     the reverse order.
   - A handset's speech request and the network's Connect Acknowledge can
     arrive in either order, a few milliseconds apart. The 5210 and 3330
     checkers now order each against Connect only. The FACCH interruption
     check stops at the call-clearing Disconnect.
   - The plain NHM-5 call fixtures now carry the ARFCN-88 `NEIGHBORCFG`
     alignment that the A5/1 fixtures already had (`network_scouting.md`).
     The 3330 handover gates expect the target cell's `0422` release header
     (`--handover`).
   - The network now sets the 3310's clock, so cold boots no longer prompt
     for time and date. Those keys were removed, and the smart-message save
     keys now start at 22 s, after the "date and time updated" notice.
   - After MM Information the NHM-5 sends nothing for about 4 s before the
     SETUP. The 5210 takes 15 ms. The cause is not established. The
     boundary gate now runs 20 s.
   - Fixed 2026-12-10: the speech decoder flagged bad frames by the 3-bit
     parity alone, which passes some four-burst inversions of quiet frames.
     So `verify-3410-radio-a5-1-outgoing-degraded` saw no uplink bad frame.
     It now also rejects blocks whose Viterbi path distance exceeds 32
     (clean and lightly corrupted blocks stay below 10, inverted ones at
     47+). The degraded-speech check accepts the handset's rising downlink
     counter as evidence that the downlink continued after a late uplink
     loss. The 8850 ringing check crops out the signal and battery bars.

### Per product

| Product | Hardware needs | Software work |
| --- | --- | --- |
| 5110 NSE-1 | Port-27 and SENA1 traces; real-air capture to settle the weak lock-centre quality (`rom4_rf_control.md:1337`, unsure); analogue gain | End at 26 s loses half the downlink FACCH (`rom4_rf_control.md:1150`); quality-estimator check at `7481..74b4` |
| 5110i NSE-2 | NSE-2 mask and clock; own EEPROM (security, tuning `0240..031d`, `0412`) | Reason-68 at 31.97 s; ports 34/35/36 peripheral; run beyond 90 s; 1-3 FACCH retransmissions; accessory reads "Headset" (`rom4_rf_control.md:1259`) |
| 6130 NSK-3 | NSK-3 mask; own EEPROM; wall-clock calibration | Reason-68; reason-04 restart at `2ac696` (`6130_bringup.md:1479`); call-history record contract |
| 5130 NSK-1 | NSK-1 mask and clock; own EEPROM | Reason-68; SDCCH-only call needs two Navi presses; network SMS |
| 6190 NSB-3 | NSB-3 mask; own EEPROM; MCU-to-PPM gap contents; accessory pin levels | Reason-68; Toolkit settlement and notice clearing |
| 5190 NSB-1 | Mask, DSP cadence, security field `04cf`; `sysa3.pdf` manual | Normal-machine promotion of `nsb1ap5` (lab registration and call pass); the plain `nsb1r4t` Call/End path has no cell (`5190_bringup.md:700`); port-27 sample contract |
| 6150 NSM-1 | Mask; factory EEPROM (template byte `03ca` suppresses the reset); Timer1 clock | `nsm1ap5` (dual band); native tone path |
| 8810 NSE-6 | Mask; real EEPROM (synthetic `0x3c`, `db24`, `0x17f8`) | Port-0x36 wait; reset at 31.97 s; records `0x185c..0x188c`; radio onwards |
| 7110 NSE-5 | Mask, COBBA register F, clock multiplier; paired PMM; roller wiring | Port-0x36 wait; readiness reports `0x14`/`0x15`; roller IRQ7 |
| 6110 NSE-3 | Bootstrap capture or internal ROM; 24C64; pre-upload pair | Everything after boot (`6110_bringup.md:1636`) |
| 8855 NSM-4 | Mask; PMM; flash tail, flash part and SRAM; DSP cadence; own RF and audio calibration | Lab gates pass on the 5210's tuning (2026-12-09); own tuning replaces the donor's |
| 3210 NSE-8 | Mask; configured EEPROM (display descriptor `0x0749`); LCD, GENSIO and keypad timing | Native composition (ROM4 or ROM6 unknown); Toolkit tone completion; GENSIO SELECT peripherals |
| 3310 NHM-5, 3330 NHM-6, 3410 NHM-2 | Masks; 3330 authentic PMM | Replace the 3310 58-exchange bootstrap count with a real completion |
| 5210 NSM-5 | Mask, internal-ROM identity; PCMDCLK 512 kHz vs 1 MHz | Promoted to `noki5210` (lab, 2026-12-06; HLE suites on `nsm5sdsp`); mode-4 DSP semantics; channel `0x62`; phone-memory capacity |
| 2100 NAM-2 | v5.84 PMM and identity; flash part and OTP; BSI | Set-time prompt to usable idle; PMM erase span; SIM and radio |
| 3610 NAM-1 | PMM `0x5f0000..0x5fffff` | Channel-`0x5f` lifecycle; SIM, keypad and radio after the readiness gate |
| 3350 NHM-9 | Mask; flash geometry; PMM provenance | Promote the lab result to `noki3350`; original record pairing; display driver |
| 5510 NPM-5 | Baseband mask; PMM; MU4 controller program | Real MU4 replies and scan codes (MSP430 program or core); own provisioning; playback inside the handset |
| 8290 NSB-7 | ROM5 mask; EEPROM; clock; ADC; own RF and audio calibration | Lab gates pass on ROM6 with the 8890's tuning (2026-12-09); own tuning replaces the donor's; AoC and Toolkit gates |
| 6210 NPE-3 | Mask identity; clock; records; RF timing | Promoted to `noki6210` (lab, 2026-12-06); stable camping; early incoming without SACCH (`rom6_rf_interface.md:1173`); `npe3mbus` wake; speed |
| 8210 NSM-3 | Clean PMM | Promoted to `noki8210` (lab, registration, 2026-12-06); earpiece tone loss since ea42dc10; DCS1800 lab cell |
| 6250 NHM-3 | Second PMM; mask; clock; LCD controller | Promoted to `noki6250` (lab, 2026-12-06); own records |
| 8850 NSM-2 | Clock; records; tuning (registration takes about 38 s) | SIP frame drops |
| 8890 NSB-6 | As 8850 | PCS1900 lab cell |
| 8250 NSM-3D | PMM with matching records; chip identity; mask and clock | Normal-machine promotion; degraded-frame and SACCH-loss gates; a no-cell menu gate for `nsm3dn6` |

### Document debts

- Contracts that predate their lab results:
  - `5110i_bringup.md:24` ("Current boundary")
  - `6130_bringup.md:1449` (no `nsk3ap5`)
  - `6190_bringup.md:30` (no `nsb3ap5`)
  - `5130_bringup.md:282`
  - `6250_bringup.md:301`
  - `5210_bringup.md:509`
- The 3210, 3310, 3330 and 3410 rows cite contracts that hold no call or
  media gates. Those gates are in `structural_regression.md`.
- Driver flags disagree with the matrix: `noki3210` is flagged working, while
  products with the same evidence are `MACHINE_NOT_WORKING|MACHINE_NO_SOUND`.
- The 3610 Interactive cell counts the service terminal. Physical keypad work
  is excluded by the readiness gate (`3610_bringup.md:96`).
- Gates that fail on master:
  - `check-c54x-rom4-clocked-boot`
  - `verify-5110i-native-processing`: it pins the October stall, where the
    DSP word port sent one FBUS word. Since 10f68f43 the whole power-up frame
    (`1eff 00d0 0003 0101 e000 ff2d ...`, 11 words) goes out, so the word-port,
    scan-selection, scan-pacing, completion-counter and publisher checks
    describe a boundary that no longer exists (2026-12-10).
  - `verify-3310-radio-boundary` and `verify-3330-radio-boundary`: written
    for the July peer, which echoed whatever carrier the phone searched. Since
    the multi-cell topology (d61f92c1) the default cell is ARFCN 1, BSIC 12, and
    the clones search their stored carriers 88 and 823. With no cell modelled
    there, the SCH bits carry BSIC 0 (configure `040000`, not `041202`) and SI1
    advertises ARFCN 1. The 3310 checker now expects the 14-byte SCH and takes
    the configured BSIC from the SCH bits; it stops at the SI1 check. Passing
    needs a lab carrier on 88/823 or retiring the gates (2026-12-10).
  - `verify-6250-power-cycle` (RTC 00:00 vs 12:00)
  - `verify-6210-menu` (system Python lacks capstone)
