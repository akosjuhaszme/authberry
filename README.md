# AuthBerry

Two-step verification codes (TOTP) for the BlackBerry Passport and other BlackBerry 10 phones. A native Cascades app: no account, no network access.

Status: **0.7.0 alpha**

<p>
  <img src="docs/screenshots/authberry-1-codes.png" width="360" alt="Codes of two example accounts">
  <img src="docs/screenshots/authberry-2-lock.png" width="360" alt="PIN lock">
</p>

- Add an account by scanning the QR code a website shows when you turn on two-step verification, or by typing in its key (or pasting an `otpauth://` link).
- **Import from Google Authenticator:** choose *Transfer accounts > Export accounts* there and scan the QR codes it shows with *Scan QR code*, one after the other if there are several. Accounts already here stay as they are. Counter-based accounts cannot be imported, and the app says how many were left out.
- Codes for every account update every 30 seconds. Tap a code to copy it; the clipboard is cleared again after a minute.
- `otpauth://` links open in AuthBerry from Smart Tags, the browser and the *Share* menu; the app asks before it adds anything.
- **Keys:** 1 to 9 copy the first nine codes, C enter a key, Q scan a QR code, T top, B bottom, L lock.
- Hold an account to rename it, move it up or down, or remove it.
- 6 or 8 digits, 30 or 60 seconds, SHA-1/SHA-256/SHA-512 (RFC 6238). Time-based codes only, not counter-based (HOTP).

- A PIN protects the keys. You can let the app stay open for 1, 5 or 15 minutes after you minimise it, or lock at once; closing the app always locks it. After 5 wrong PINs in a row it makes you wait (30 s, then longer).
- **Backup:** swipe down from the top > *Backup* saves all accounts to an encrypted file with a password of its own (`Documents/AuthBerry/AuthBerry-backup-….abk`). Copy it somewhere else, and you can restore it on a new phone. Restoring only adds what is missing: accounts already on the phone are never changed or removed. **If you forget the backup's password, nobody can open the file.**

- **Feedback:** swipe down from the top > *About* > *Bug report / feedback* is a short form that opens the phone's mail composer with your text and the app and phone version filled in. The log is added only if you tick it, and nothing is sent until you press Send.

**Your keys:** they are encrypted with your PIN and stored in the app's own data folder on the phone. They leave it only in the encrypted backup file, when you make one. The app has no internet permission, and keys and codes are never written to the log. If you forget the PIN, the accounts can only be recovered from a backup file, so make one, and keep your sites' recovery codes somewhere safe. A short PIN can still be guessed by someone who copies the file off the phone (for example with root), so 6 or more characters is better.

**How the encryption works** (`app/src/PinVault.*`, shared with other Berry apps): a random 256-bit key encrypts the accounts with AES-256-GCM. That key is itself encrypted with a key made from your PIN by PBKDF2-HMAC-SHA256, with as many rounds as take about a second on the phone. Changing the PIN only re-encrypts that one key. Accounts from 0.1.0 (stored unencrypted) are moved into the encrypted file when you set the PIN, and the old file is overwritten and deleted.

The backup file (`app/src/Backup.*`) uses the same encryption with a new random key and the backup password (at least 10 characters, about two seconds of key stretching per guess on the phone, never fewer than 200,000 rounds). The PIN and the app's own key are not in it. The app opens every new backup again to check it before it says it is saved.

Requires a rooted phone with developer mode to install the unsigned `.bar` (see the other Berry apps for how).

## Build

CI builds the unsigned dev `.bar` with the community BB10 toolchain (`.github/workflows/ci.yml`, artifact `authberry-dev-bar`). Host tests: `bash tests/run.sh` (RFC 4226 and RFC 6238 test vectors, otpauth parsing, Google Authenticator import, PinVault encryption, backup file: restore, wrong password, damaged files, merging).

## Licence

MIT. Uses [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) (Apache-2.0) for the cryptography.

Support: [ko-fi.com/akosjuhaszme](https://ko-fi.com/akosjuhaszme)
