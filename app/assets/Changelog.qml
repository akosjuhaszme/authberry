// SPDX-License-Identifier: MIT
import bb.cascades 1.4

// Newest version first. Every new version gets a section here, in words a user
// understands. English only, not translated.
Container {
    horizontalAlignment: HorizontalAlignment.Fill
    InfoSection {
        title: "0.7.0 (2027-01-01)"
        text: "- About page with Help and Changelog.\n- Feedback form with a category, a subject and a description."
    }
    InfoSection {
        title: "0.6.0 (2026-12-31)"
        text: "- Send feedback by e-mail from the About page."
    }
    InfoSection {
        title: "0.5.2 (2026-12-31)"
        text: "- Proper icons in the menus.\n- Settings, Backup and About moved to the swipe-down menu."
    }
    InfoSection {
        title: "0.5.0 (2026-12-29)"
        text: "- Import accounts from Google Authenticator."
    }
    InfoSection {
        title: "0.4.0 (2026-12-29)"
        text: "- Encrypted backup file, and restore."
    }
    InfoSection {
        title: "0.3.1 (2026-12-26)"
        text: "- The camera is released when the app is minimised or the screen is off."
    }
    InfoSection {
        title: "0.3.0 (2026-12-25)"
        text: "- otpauth:// links open from other apps.\n- Keyboard shortcuts."
    }
    InfoSection {
        title: "0.2.0 (2026-12-24)"
        text: "- PIN lock and encrypted accounts."
    }
}
