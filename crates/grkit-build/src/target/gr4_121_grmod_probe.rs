//! Local GR IV 1.21 probe for one exact GRMod image, not a release target.
use super::{gr4_121, Target};
use crate::components::Layout;

pub(super) static TARGET: Target = Target {
    name: "gr4-1.21-grmod-probe",
    firmware: "GR IV 1.21 GRMod (ADJ 7 + Exposure Preview)",
    firmware_sha256: "b631db52b355274163845abe676d9f040239b17374e7d5090a3c17577147942f",
    decoded_sha256: "227a08c2fa78f9f399366c48a7f80b32b6fd20c4b901af812f941b7e33604e18",
    identities: &[],
    layout: &LAYOUT,
    ..gr4_121::TARGET
};

const LAYOUT: Layout = Layout {
    tail: 0x54443000,
    instruction_patches: &[],
    framing_patches: &[],
    guards: &[
        (0x53000450, "00493b540000005500850500"),
        (0x53401d20, "000e0de3400445e3"),
    ],
    ..gr4_121::LAYOUT
};
