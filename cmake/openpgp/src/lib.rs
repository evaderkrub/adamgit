//! C ABI for the linked rPGP detached-signature API. The C++ caller owns all buffers.
use pgp::{
    composed::{Deserializable, DetachedSignature, SignedSecretKey},
    crypto::hash::HashAlgorithm,
    packet::SignatureType,
    types::Password,
};
use std::{ffi::{c_char, CStr}, panic, ptr, slice};

fn signature(key: &[u8], password: &str, message: &[u8]) -> Result<String, String> {
    let (cert, _) = SignedSecretKey::from_reader_single(key).map_err(|e| e.to_string())?;
    cert.verify_bindings().map_err(|e| e.to_string())?;
    let pw = Password::from(password);
    let mut rng = rand::rngs::OsRng;
    let subkey = cert.secret_subkeys.iter().find(|k| {
        !k.signatures.iter().any(|s| s.typ() == Some(SignatureType::SubkeyRevocation))
            && k.signatures.iter().any(|s| s.key_flags().sign())
    });
    let result = match subkey {
        Some(k) => DetachedSignature::sign_binary_data(&mut rng, &k.key, &pw, HashAlgorithm::Sha256, message),
        None => DetachedSignature::sign_binary_data(&mut rng, &cert.primary_key, &pw, HashAlgorithm::Sha256, message),
    }.map_err(|e| e.to_string())?;
    result.to_armored_string(Default::default()).map_err(|e| e.to_string())
}

/// All pointers and lengths refer to caller-owned, valid buffers for this call.
#[no_mangle]
pub unsafe extern "C" fn gitslop_pgp_sign(
    key: *const u8, key_len: usize, pass: *const c_char, msg: *const u8, msg_len: usize,
    output: *mut u8, capacity: usize,
) -> bool {
    if key.is_null() || pass.is_null() || msg.is_null() || output.is_null() || capacity == 0 {
        return false;
    }
    let result = panic::catch_unwind(|| {
        let pw = CStr::from_ptr(pass).to_str().map_err(|_| "Invalid passphrase encoding.")?;
        signature(slice::from_raw_parts(key, key_len), pw, slice::from_raw_parts(msg, msg_len))
    }).unwrap_or_else(|_| Err("OpenPGP signing failed.".into()));
    let (ok, text) = match result {
        Ok(signature) if signature.len() < capacity => (true, signature),
        Ok(_) => (false, "Signature exceeds the output buffer.".into()),
        Err(error) => (false, error),
    };
    let len = text.len().min(capacity - 1);
    ptr::copy_nonoverlapping(text.as_ptr(), output, len);
    *output.add(len) = 0;
    ok
}

