# AuthBerry

Two-step verification codes (TOTP) for the BlackBerry Passport and other BlackBerry 10 phones. A native Cascades app: no account, no network access.

Status: **0.3.0 alpha**

- Add an account by scanning the QR code a website shows when you turn on two-step verification, or by typing in its key (or pasting an `otpauth://` link).
- Codes for every account update every 30 seconds. Tap a code to copy it; the clipboard is cleared again after a minute.
- `otpauth://` links open in AuthBerry from Smart Tags, the browser and the *Share* menu; the app asks before it adds anything.
- **Keys:** 1 to 9 copy the first nine codes, C enter a key, Q scan a QR code, T top, B bottom, L lock.
- Hold an account to rename it, move it up or down, or remove it.
- 6 or 8 digits, 30 or 60 seconds, SHA-1/SHA-256/SHA-512 (RFC 6238). Time-based codes only, not counter-based (HOTP).

- A PIN protects the keys. You can let the app stay open for 1, 5 or 15 minutes after you minimise it, or lock at once; closing the app always locks it. After 5 wrong PINs in a row it makes you wait (30 s, then longer).

**Your keys:** they are encrypted with your PIN and stored only in the app's own data folder on the phone, and never leave it: the app has no internet permission, and keys and codes are never written to the log. If you forget the PIN, the accounts cannot be recovered, so keep your sites' recovery codes somewhere safe. A short PIN can still be guessed by someone who copies the file off the phone (for example with root), so 6 or more characters is better.

**How the encryption works** (`app/src/PinVault.*`, shared with other Berry apps): a random 256-bit key encrypts the accounts with AES-256-GCM. That key is itself encrypted with a key made from your PIN by PBKDF2-HMAC-SHA256, with as many rounds as take about a second on the phone. Changing the PIN only re-encrypts that one key. Accounts from 0.1.0 (stored unencrypted) are moved into the encrypted file when you set the PIN, and the old file is overwritten and deleted.

Requires a rooted phone with developer mode to install the unsigned `.bar` (see the other Berry apps for how).

## Build

CI builds the unsigned dev `.bar` with the community BB10 toolchain (`.github/workflows/ci.yml`, artifact `authberry-dev-bar`). Host tests: `bash tests/run.sh` (RFC 4226 and RFC 6238 test vectors, otpauth parsing, PinVault encryption).

## Licence

MIT. Uses [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (Apache-2.0) for HMAC.

Support: [ko-fi.com/akosjuhaszme](https://ko-fi.com/akosjuhaszme)
