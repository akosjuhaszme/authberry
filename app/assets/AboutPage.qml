// SPDX-License-Identifier: MIT
import bb.cascades 1.4

// What the app is, how to use it, and what changed (Changelog.qml).
Page {
    id: aboutPage
    property variant navPane // set by main.qml
    titleBar: TitleBar {
        title: qsTr("About")
    }
    attachedObjects: [
        ComponentDefinition {
            id: feedbackPageDefinition
            source: "asset:///FeedbackPage.qml"
        },
        Invocation {
            id: kofiInvoke
            query: InvokeQuery {
                uri: "https://ko-fi.com/akosjuhaszme"
                invokeTargetId: "sys.browser"
            }
        },
        Invocation {
            id: repoInvoke
            query: InvokeQuery {
                uri: "https://github.com/akosjuhaszme/authberry"
                invokeTargetId: "sys.browser"
            }
        }
    ]
    Container {
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
            leftPadding: ui.du(2)
            rightPadding: ui.du(2)
            topPadding: ui.du(1)
            bottomPadding: ui.du(1)
            SegmentedControl {
                id: tabs
                horizontalAlignment: HorizontalAlignment.Fill
                Option {
                    text: qsTr("About")
                    selected: true
                }
                Option {
                    text: qsTr("Help")
                }
                Option {
                    text: qsTr("Changelog")
                }
                onSelectedIndexChanged: scroller.scrollToPoint(0, 0, ScrollAnimation.None)
            }
        }
        ScrollView {
            id: scroller
            horizontalAlignment: HorizontalAlignment.Fill
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                bottomPadding: ui.du(3)

                // About
                Container {
                    visible: tabs.selectedIndex == 0
                    horizontalAlignment: HorizontalAlignment.Fill
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        topPadding: ui.du(2)
                        bottomPadding: ui.du(2)
                        ImageView {
                            imageSource: "asset:///icon.png"
                            horizontalAlignment: HorizontalAlignment.Center
                            scalingMethod: ScalingMethod.AspectFit
                            preferredWidth: ui.du(11)
                            preferredHeight: ui.du(11)
                        }
                        Label {
                            text: "AuthBerry"
                            textStyle.base: SystemDefaults.TextStyles.BigText
                            horizontalAlignment: HorizontalAlignment.Center
                        }
                        Label {
                            text: qsTr("Version %1").arg(_feedback.version)
                            horizontalAlignment: HorizontalAlignment.Center
                        }
                        Label {
                            text: qsTr("Two-step verification codes for BlackBerry 10")
                            multiline: true
                            horizontalAlignment: HorizontalAlignment.Center
                            textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            textStyle.textAlign: TextAlign.Center
                        }
                    }
                    InfoSection {
                        title: qsTr("About")
                        text: qsTr("Codes for two-step verification (TOTP, RFC 6238). Works offline: no account, no internet access.")
                    }
                    InfoSection {
                        title: qsTr("Your keys")
                        text: qsTr("The keys stay encrypted in this app's own folder and are never sent anywhere or written to the log. They leave it only in the encrypted backup file, when you make one.")
                    }
                    InfoSection {
                        title: qsTr("Important")
                        strong: true
                        text: qsTr("If the phone is lost or wiped, these keys are lost with it. Make a backup, keep the file somewhere else, and keep your websites' recovery codes too.")
                    }
                    InfoSection {
                        title: qsTr("Licence")
                        text: qsTr("Free software under the MIT licence. Uses Mbed TLS (Apache-2.0) for the cryptography.")
                    }
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        bottomPadding: ui.du(2)
                        Button {
                            text: qsTr("Bug report / feedback")
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: aboutPage.navPane.push(feedbackPageDefinition.createObject())
                        }
                        Button {
                            text: qsTr("Source code on GitHub")
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: repoInvoke.trigger("bb.action.OPEN")
                        }
                    }
                    InfoSection {
                        title: qsTr("Support the project")
                        text: qsTr("If AuthBerry is useful to you, you can support its development on Ko-fi. Scan the code with another phone or open the link.")
                    }
                    Container {
                        horizontalAlignment: HorizontalAlignment.Fill
                        leftPadding: ui.du(2)
                        rightPadding: ui.du(2)
                        // White edge, so that other phones can read the code in the dark theme too.
                        Container {
                            horizontalAlignment: HorizontalAlignment.Center
                            background: Color.White
                            leftPadding: ui.du(1)
                            rightPadding: ui.du(1)
                            topPadding: ui.du(1)
                            bottomPadding: ui.du(1)
                            ImageView {
                                imageSource: "asset:///images/kofi_qr.png"
                                scalingMethod: ScalingMethod.AspectFit
                                preferredWidth: 370
                                preferredHeight: 370
                            }
                        }
                        Label {
                            text: "ko-fi.com/akosjuhaszme"
                            horizontalAlignment: HorizontalAlignment.Center
                        }
                        Button {
                            text: qsTr("Open Ko-fi")
                            horizontalAlignment: HorizontalAlignment.Fill
                            onClicked: kofiInvoke.trigger("bb.action.OPEN")
                        }
                    }
                }

                // Help
                Container {
                    visible: tabs.selectedIndex == 1
                    horizontalAlignment: HorizontalAlignment.Fill
                    InfoSection {
                        title: qsTr("Adding accounts")
                        text: qsTr("Scan QR code: the code a website shows when you turn on two-step verification.") + "\n" +
                          qsTr("Enter key: type the key, or paste an otpauth:// link.") + "\n" +
                          qsTr("From Google Authenticator: choose Transfer accounts > Export accounts there, and scan its codes with Scan QR code.")
                    }
                    InfoSection {
                        title: qsTr("Using codes")
                        text: qsTr("Tap a code to copy it. The clipboard is cleared after a minute.") + "\n" +
                          qsTr("Hold an account to rename, move or remove it.")
                    }
                    InfoSection {
                        title: qsTr("Backup and PIN")
                        text: qsTr("Swipe down from the top > Backup saves all accounts to an encrypted file with its own password. If you forget that password, nobody can open the file.") + "\n" +
                          qsTr("Settings: change the PIN, and choose when the app asks for it again.")
                    }
                    InfoSection {
                        title: qsTr("Keys")
                        text: qsTr("1 to 9: copy that code") + "\n" +
                          qsTr("C: enter a key") + "\n" +
                          qsTr("Q: scan a QR code") + "\n" +
                          qsTr("L: lock") + "\n" +
                          qsTr("T / B: top / bottom of the list") + "\n" +
                          qsTr("The keys do not work while you are typing in a field.")
                    }
                }

                // Changelog
                Changelog {
                    visible: tabs.selectedIndex == 2
                }
            }
        }
    }
}
