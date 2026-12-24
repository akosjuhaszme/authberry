# AuthBerry

Two-step verification codes (TOTP) for the BlackBerry Passport and other BlackBerry 10 phones. A native Cascades app: no account, no network access.

Status: **0.1.0 alpha**

- Add an account by scanning the QR code a website shows when you turn on two-step verification, or by typing in its key (or pasting an `otpauth://` link).
- Codes for every account update every 30 seconds. Tap a code to copy it; the clipboard is cleared again after a minute.
- Hold an account to rename it, move it up or down, or remove it.
- 6 or 8 digits, 30 or 60 seconds, SHA-1/SHA-256/SHA-512 (RFC 6238). Time-based codes only, not counter-based (HOTP).

**Your keys:** they are stored only in the app's own data folder on the phone (file permissions 0600) and never leave it: the app has no internet permission, and keys and codes are never written to the log. They are not encrypted with a PIN in this version, so anyone who can read the phone's files (for example with root) can read them. Keep your sites' recovery codes somewhere safe: if the phone is lost or wiped, these keys are lost with it.

Requires a rooted phone with developer mode to install the unsigned `.bar` (see the other Berry apps for how).

## Build

CI builds the unsigned dev `.bar` with the community BB10 toolchain (`.github/workflows/ci.yml`, artifact `authberry-dev-bar`). Host tests: `bash tests/run.sh` (RFC 4226 and RFC 6238 test vectors, otpauth parsing).

## Licence

MIT. Uses [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (Apache-2.0) for HMAC.

Support: [ko-fi.com/akosjuhaszme](https://ko-fi.com/akosjuhaszme)
