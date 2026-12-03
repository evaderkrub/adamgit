//! C ABI for the linked rPGP detached-signature API. The C++ caller owns all buffers.
use pgp::{
    composed::{Deserializable, DetachedSignature, SignedSecretKey},
    crypto::hash::HashAlgorithm,
    packet::SignatureType,
    types::Password,
};
use std::{
    ffi::{c_char, CStr},
    panic, ptr, slice,
};

fn signature(key: &[u8], password: &str, message: &[u8]) -> Result<String, String> {
    let (cert, _) = SignedSecretKey::from_reader_single(key).map_err(|e| e.to_string())?;
    cert.verify_bindings().map_err(|e| e.to_string())?;
    let pw = Password::from(password);
    let mut rng = rand::rngs::OsRng;
    let subkey = cert.secret_subkeys.iter().find(|k| {
        !k.signatures
            .iter()
            .any(|s| s.typ() == Some(SignatureType::SubkeyRevocation))
            && k.signatures.iter().any(|s| s.key_flags().sign())
    });
    let result = match subkey {
        Some(k) => DetachedSignature::sign_binary_data(
            &mut rng,
            &k.key,
            &pw,
            HashAlgorithm::Sha256,
            message,
        ),
        None => DetachedSignature::sign_binary_data(
            &mut rng,
            &cert.primary_key,
            &pw,
            HashAlgorithm::Sha256,
            message,
        ),
    }
    .map_err(|e| e.to_string())?;
    result
        .to_armored_string(Default::default())
        .map_err(|e| e.to_string())
}

/// All pointers and lengths refer to caller-owned, valid buffers for this call.
#[no_mangle]
pub unsafe extern "C" fn adamgit_pgp_sign(
    key: *const u8,
    key_len: usize,
    pass: *const c_char,
    msg: *const u8,
    msg_len: usize,
    output: *mut u8,
    capacity: usize,
) -> bool {
    if key.is_null() || pass.is_null() || msg.is_null() || output.is_null() || capacity == 0 {
        return false;
    }
    let result = panic::catch_unwind(|| {
        let pw = CStr::from_ptr(pass)
            .to_str()
            .map_err(|_| "Invalid passphrase encoding.")?;
        signature(
            slice::from_raw_parts(key, key_len),
            pw,
            slice::from_raw_parts(msg, msg_len),
        )
    })
    .unwrap_or_else(|_| Err("OpenPGP signing failed.".into()));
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

/// Seals or opens the portable account file. Salt and nonce are generated per write.
#[no_mangle]
pub unsafe extern "C" fn adamgit_vault(
    seal: bool,
    pass: *const c_char,
    data: *const u8,
    size: usize,
    out: *mut u8,
    capacity: usize,
) -> usize {
    use aes_gcm::{
        aead::{Aead, KeyInit},
        Aes256Gcm, Nonce,
    };
    use rand::RngCore;
    use zeroize::Zeroizing;
    if pass.is_null() || data.is_null() || out.is_null() {
        return 0;
    }
    panic::catch_unwind(|| -> Option<usize> {
        let password = CStr::from_ptr(pass).to_bytes();
        let bytes = slice::from_raw_parts(data, size);
        let mut salt = [0u8; 16];
        let mut nonce = [0u8; 12];
        let header = b"GSV1";
        if seal {
            rand::rngs::OsRng.fill_bytes(&mut salt);
            rand::rngs::OsRng.fill_bytes(&mut nonce);
        } else {
            if bytes.len() < 48 || &bytes[..4] != header {
                return None;
            }
            salt.copy_from_slice(&bytes[4..20]);
            nonce.copy_from_slice(&bytes[20..32]);
        }
        let mut key = Zeroizing::new([0u8; 32]);
        argon2::Argon2::default()
            .hash_password_into(password, &salt, &mut *key)
            .ok()?;
        let cipher = Aes256Gcm::new_from_slice(&*key).ok()?;
        let result = if seal {
            let mut v = header.to_vec();
            v.extend(salt);
            v.extend(nonce);
            v.extend(cipher.encrypt(Nonce::from_slice(&nonce), bytes).ok()?);
            v
        } else {
            cipher
                .decrypt(Nonce::from_slice(&nonce), &bytes[32..])
                .ok()?
        };
        let result = Zeroizing::new(result);
        if result.len() > capacity {
            return None;
        }
        ptr::copy_nonoverlapping(result.as_ptr(), out, result.len());
        Some(result.len())
    })
    .ok()
    .flatten()
    .unwrap_or(0)
}
