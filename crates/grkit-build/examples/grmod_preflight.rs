//! Offline preflight for the exact GR IV 1.21 GRMod image reviewed for App Host.
//! This command never emits an installer, firmware image, or patch.
use anyhow::{ensure, Context, Result};
use grkit_build::{components, firmware, target};
use serde_json::{json, Value};
use std::{env, fs, path::Path, process::Command};

const REVIEWED: &str = "b631db52b355274163845abe676d9f040239b17374e7d5090a3c17577147942f";
const REVIEWED_DECODED: &str = "227a08c2fa78f9f399366c48a7f80b32b6fd20c4b901af812f941b7e33604e18";
const REVIEWED_RTOS: &str = "02e6ab047b04b41bc71c35e936ed80dd8e1dd4562bd4dac8f07922f9ca55c00c";
const REVIEWED_BYTES: u64 = 39_417_176;
const STARTUP: u32 = 0x53000450;

fn read_rtos(path: &Path) -> Result<(String, Vec<u8>)> {
    ensure!(
        fs::metadata(path)?.len() == REVIEWED_BYTES,
        "Not the reviewed GRMod update: unexpected file size"
    );
    let raw = fs::read(path)?;
    let hash = firmware::sha256(&raw);
    ensure!(
        hash == REVIEWED,
        "Not the reviewed GRMod update: SHA-256 mismatch"
    );
    let decoded = firmware::decode(&raw)?;
    ensure!(
        firmware::sha256(&decoded) == REVIEWED_DECODED,
        "Decoded payload SHA-256 mismatch"
    );
    let body = firmware::rtos_section(&decoded)?;
    ensure!(
        firmware::sha256(body) == REVIEWED_RTOS,
        "RTOS SHA-256 mismatch"
    );
    Ok((hash, body.to_owned()))
}

fn word(body: &[u8], address: u32) -> Result<u32> {
    let offset = address
        .checked_sub(target::RTOS_BASE)
        .context("Address below RTOS")? as usize;
    Ok(u32::from_le_bytes(
        body.get(offset..offset + 4)
            .context("Address outside RTOS")?
            .try_into()?,
    ))
}

fn aligned_tail(occupied_end: u32) -> Result<u32> {
    let start = occupied_end
        .checked_add(0xfff)
        .context("RTOS interval wraps")?
        & !0xfff;
    ensure!(
        start < components::RTOS_EXECUTABLE_END,
        "No executable pages after RTOS"
    );
    Ok(start)
}

fn occupied_end(body: &[u8]) -> Result<(u32, u32)> {
    let data_source = word(body, STARTUP)?;
    let data_copy_end = data_source
        .checked_add(word(body, STARTUP + 8)?)
        .context("Startup copy interval wraps")?;
    let section_end = target::RTOS_BASE
        .checked_add(u32::try_from(body.len())?)
        .context("RTOS section interval wraps")?;
    ensure!(
        data_source >= target::RTOS_BASE && data_copy_end <= section_end,
        "Startup data copy is outside RTOS section"
    );
    Ok((data_copy_end, section_end))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn occupied_tail_rounds_up_and_does_not_cross_mapping_limit() {
        assert_eq!(aligned_tail(0x54442e00).unwrap(), 0x54443000);
        assert_eq!(aligned_tail(0x54443000).unwrap(), 0x54443000);
        assert!(aligned_tail(components::RTOS_EXECUTABLE_END - 1).is_err());
        assert!(aligned_tail(u32::MAX).is_err());
    }
}

fn resolve(
    compiler: &std::ffi::OsStr,
    build: &Path,
    stock: &[u8],
    reviewed: &[u8],
) -> Result<[Value; 2]> {
    let objects = build.join("objects");
    let scratch = tempfile::tempdir()?;
    let executable = scratch.path().join("relocation-image");
    let source =
        Path::new(env!("CARGO_MANIFEST_DIR")).join("../../tests/runtime/relocation_image.c");
    ensure!(
        Command::new(compiler)
            .args(["-std=c11", "-O2", "-I"])
            .arg(objects.join("runtime"))
            .arg("-I")
            .arg(&objects)
            .arg(source)
            .arg("-o")
            .arg(&executable)
            .status()?
            .success(),
        "Failed to compile stock relocation harness from {}",
        objects.display()
    );
    let run = |name: &str, body: &[u8]| -> Result<Value> {
        let input = scratch.path().join(name);
        fs::write(&input, body)?;
        let output = Command::new(&executable).arg(input).output()?;
        ensure!(
            output.status.success(),
            "Relocation harness failed for {name}"
        );
        let text = String::from_utf8(output.stdout)?;
        let mut lines = text.lines();
        let summary = lines.next().context("No relocation result")?;
        ensure!(
            summary.starts_with("ok ") || summary.starts_with("failed "),
            "Unexpected result: {summary}"
        );
        Ok(
            json!({"summary":summary,"diagnostics":lines.filter(|l| !l.starts_with("symbol ")).collect::<Vec<_>>() }),
        )
    };
    Ok([run("stock.rtos", stock)?, run("reviewed.rtos", reviewed)?])
}

fn main() -> Result<()> {
    let args = env::args_os().skip(1).collect::<Vec<_>>();
    ensure!(
        args.len() == 3,
        "Usage: grmod_preflight STOCK.BIN REVIEWED-GRMOD.BIN STOCK-BUILD-DIR"
    );
    let stock = firmware::verify_firmware(Path::new(&args[0]), &target::GR4_121)?;
    let (hash, reviewed) = read_rtos(Path::new(&args[1]))?;
    let mut conflicts = Vec::new();
    let mut compared = 0;
    for hook in components::hooks(&target::GR4_121)? {
        let before = stock.read(hook.address, 4)?;
        ensure!(
            before == hex::decode(hook.stock)?,
            "Stock fixture differs from target: {}",
            hook.spec.symbol
        );
        let offset = (hook.address - target::RTOS_BASE) as usize;
        compared += 1;
        if reviewed.get(offset..offset + 4) != Some(before) {
            conflicts.push(hook.spec.symbol);
        }
    }
    let (startup_end, section_end) = occupied_end(&reviewed)?;
    let stock_tail = aligned_tail(startup_end)?;
    let reviewed_minimum_tail = aligned_tail(section_end)?;
    let compiler = env::var_os("GRKIT_HOST_CC").unwrap_or_else(|| "cc".into());
    let [stock_relocation, reviewed_relocation] =
        resolve(&compiler, Path::new(&args[2]), &stock.body, &reviewed)?;
    ensure!(
        stock_relocation["summary"]
            .as_str()
            .is_some_and(|s| s.starts_with("ok ")),
        "Baseline relocation must succeed: {stock_relocation}"
    );
    let report = json!({
        "reviewed_sha256":hash,
        "reviewed_decoded_sha256": REVIEWED_DECODED,
        "reviewed_rtos_sha256": REVIEWED_RTOS,
        "hook_words_compared":compared,
        "changed_hook_entries":conflicts,
        "stock_relocation":stock_relocation,
        "reviewed_relocation":reviewed_relocation,
        "stock_rtos_bytes":stock.body.len(),
        "reviewed_rtos_bytes":reviewed.len(),
        "startup_copy_end":format!("{startup_end:#x}"),
        "reviewed_section_end":format!("{section_end:#x}"),
        "startup_derived_tail":format!("{stock_tail:#x}"),
        "first_aligned_address_after_section":format!("{reviewed_minimum_tail:#x}"),
        "stock_tail_inside_reviewed_section":stock_tail<section_end,
        "live_memory_verified":false,
        "stock_bundle_allowed":false,
    });
    println!("{}", serde_json::to_string_pretty(&report)?);
    Ok(())
}
