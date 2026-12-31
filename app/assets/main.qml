// SPDX-License-Identifier: MIT
import bb.cascades 1.4
import bb.system 1.2

NavigationPane {
    id: nav
    attachedObjects: [
        ComponentDefinition {
            id: scanPageDefinition
            source: "asset:///ScanPage.qml"
        },
        ComponentDefinition {
            id: addPageDefinition
            source: "asset:///AddPage.qml"
        },
        ComponentDefinition {
            id: aboutPageDefinition
            source: "asset:///AboutPage.qml"
        },
        ComponentDefinition {
            id: securityPageDefinition
            source: "asset:///SecurityPage.qml"
        },
        ComponentDefinition {
            id: backupPageDefinition
            source: "asset:///BackupPage.qml"
        },
        Sheet {
            id: lockSheet
            peekEnabled: false
            content: LockPage {
            }
        },
        SystemToast {
            id: toast
        },
        SystemDialog {
            id: removeDialog
            property int index: -1
            title: qsTr("Remove account")
            confirmButton.label: qsTr("Remove")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection)
                    _accounts.remove(removeDialog.index);
            }
        },
        SystemDialog {
            id: offerDialog
            title: qsTr("Add account")
            confirmButton.label: qsTr("Add")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection) {
                    var error = _accounts.acceptOffer();
                    nav.tell(error != "" ? error : qsTr("Account added."));
                } else if (value == SystemUiResult.CancelButtonSelection) {
                    _accounts.dropOffer();
                }
            }
        },
        SystemDialog {
            id: importDialog
            title: qsTr("Google Authenticator")
            confirmButton.label: qsTr("OK")
            cancelButton.label: ""
        },
        SystemPrompt {
            id: renamePrompt
            property int index: -1
            title: qsTr("Rename")
            body: qsTr("Name shown in the list")
            confirmButton.label: qsTr("Save")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection)
                    _accounts.rename(renamePrompt.index, renamePrompt.inputFieldTextEntry(), "");
            }
        }
    ]

    Menu.definition: MenuDefinition {
        helpAction: HelpActionItem {
            title: qsTr("About")
            onTriggered: {
                var about = aboutPageDefinition.createObject();
                about.navPane = nav;
                nav.push(about);
            }
        }
        settingsAction: SettingsActionItem {
            title: qsTr("Settings")
            onTriggered: {
                var settings = securityPageDefinition.createObject();
                settings.navPane = nav;
                nav.push(settings);
            }
        }
        actions: [
            ActionItem {
                title: qsTr("Lock now")
                imageSource: "asset:///images/ic_lock.png"
                onTriggered: _accounts.lock()
            },
            ActionItem {
                title: qsTr("Backup")
                imageSource: "asset:///images/ic_backup.png"
                onTriggered: if (_accounts.state == "unlocked") nav.push(backupPageDefinition.createObject())
            }
        ]
    }

    Page {
        id: page
        titleBar: TitleBar {
            title: "AuthBerry"
        }
        // The letters of the phone's own apps, and 1-9 for the first nine codes.
        shortcuts: [
            Shortcut { key: "t"; onTriggered: list.scrollToPosition(ScrollPosition.Beginning, ScrollAnimation.Smooth) },
            Shortcut { key: "b"; onTriggered: list.scrollToPosition(ScrollPosition.End, ScrollAnimation.Smooth) },
            // C: enter a key, Q: scan a QR code, L: lock.
            Shortcut { key: "c"; onTriggered: if (_accounts.state == "unlocked") nav.push(addPageDefinition.createObject()) },
            Shortcut { key: "q"; onTriggered: if (_accounts.state == "unlocked") nav.push(scanPageDefinition.createObject()) },
            Shortcut { key: "l"; onTriggered: if (_accounts.state == "unlocked") _accounts.lock() },
            Shortcut { key: "1"; onTriggered: list.copyAt(0) },
            Shortcut { key: "2"; onTriggered: list.copyAt(1) },
            Shortcut { key: "3"; onTriggered: list.copyAt(2) },
            Shortcut { key: "4"; onTriggered: list.copyAt(3) },
            Shortcut { key: "5"; onTriggered: list.copyAt(4) },
            Shortcut { key: "6"; onTriggered: list.copyAt(5) },
            Shortcut { key: "7"; onTriggered: list.copyAt(6) },
            Shortcut { key: "8"; onTriggered: list.copyAt(7) },
            Shortcut { key: "9"; onTriggered: list.copyAt(8) }
        ]
        actions: [
            ActionItem {
                title: qsTr("Scan QR code")
                imageSource: "asset:///images/ic_scan.png"
                ActionBar.placement: ActionBarPlacement.Signature
                onTriggered: nav.push(scanPageDefinition.createObject())
            },
            ActionItem {
                title: qsTr("Enter key")
                imageSource: "asset:///images/ic_add.png"
                ActionBar.placement: ActionBarPlacement.OnBar
                onTriggered: nav.push(addPageDefinition.createObject())
            }
        ]
        Container {
            Container {
                leftPadding: ui.du(2)
                rightPadding: ui.du(2)
                topPadding: ui.du(1)
                visible: _accounts.items.length > 0
                ProgressIndicator {
                    fromValue: 0
                    toValue: 30
                    value: _accounts.secondsLeft
                }
                Label {
                    text: qsTr("New codes in %1 s · tap a code to copy it").arg(_accounts.secondsLeft)
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                }
            }
            Container {
                visible: _accounts.items.length == 0
                leftPadding: ui.du(3)
                rightPadding: ui.du(3)
                topPadding: ui.du(6)
                Label {
                    text: qsTr("No accounts yet. Turn on two-step verification on a website, then scan the QR code it shows, or type in the key. To bring accounts over from Google Authenticator, scan its export codes the same way. To bring them over from a backup file, swipe down from the top and choose Backup.")
                    multiline: true
                    textStyle.base: SystemDefaults.TextStyles.TitleText
                }
            }
            ListView {
                id: list
                // The minimised cover shows the screen; keep the codes off it.
                visible: !_accounts.inBackground
                dataModel: ArrayDataModel {
                    id: model
                }
                listItemComponents: [
                    ListItemComponent {
                        type: ""
                        Container {
                            id: row
                            topPadding: ui.du(1.5)
                            bottomPadding: ui.du(1.5)
                            leftPadding: ui.du(2)
                            rightPadding: ui.du(2)
                            Label {
                                text: ListItemData.subtitle != "" ? ListItemData.title + " · " + ListItemData.subtitle : ListItemData.title
                                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                            }
                            Label {
                                text: ListItemData.code
                                textStyle.fontSize: FontSize.PointValue
                                textStyle.fontSizeValue: 16
                                textStyle.color: Color.create("#2878e6")
                            }
                            Divider {
                            }
                            contextActions: [
                                ActionSet {
                                    title: ListItemData.title
                                    ActionItem {
                                        title: qsTr("Copy code")
                                        imageSource: "asset:///images/ic_copy.png"
                                        onTriggered: row.ListItem.view.copyAt(row.ListItem.indexPath[0])
                                    }
                                    ActionItem {
                                        title: qsTr("Rename")
                                        imageSource: "asset:///images/ic_rename.png"
                                        onTriggered: row.ListItem.view.renameAt(row.ListItem.indexPath[0])
                                    }
                                    ActionItem {
                                        title: qsTr("Move up")
                                        imageSource: "asset:///images/ic_up.png"
                                        onTriggered: row.ListItem.view.moveAt(row.ListItem.indexPath[0], -1)
                                    }
                                    ActionItem {
                                        title: qsTr("Move down")
                                        imageSource: "asset:///images/ic_down.png"
                                        onTriggered: row.ListItem.view.moveAt(row.ListItem.indexPath[0], 1)
                                    }
                                    DeleteActionItem {
                                        title: qsTr("Remove")
                                        onTriggered: row.ListItem.view.removeAt(row.ListItem.indexPath[0])
                                    }
                                }
                            ]
                        }
                    }
                ]
                function copyAt(i) {
                    if (_accounts.state == "unlocked" && _accounts.copyCode(i)) {
                        toast.body = qsTr("Code copied. It is cleared from the clipboard after a minute.");
                        toast.show();
                    }
                }
                function renameAt(i) {
                    renamePrompt.index = i;
                    renamePrompt.inputField.defaultText = model.data([i]).title;
                    renamePrompt.show();
                }
                function moveAt(i, d) {
                    _accounts.move(i, d);
                }
                function removeAt(i) {
                    removeDialog.index = i;
                    removeDialog.body = qsTr("Remove \"%1\"? Its codes can no longer be shown here. Make sure you can still sign in to that account another way (for example with recovery codes).").arg(model.data([i]).title);
                    removeDialog.show();
                }
                onTriggered: copyAt(indexPath[0])
            }
        }
        function fill() {
            model.clear();
            var items = _accounts.items;
            for (var i = 0; i < items.length; ++i)
                model.append(items[i]);
        }
        onCreationCompleted: {
            _accounts.codesChanged.connect(page.fill);
            page.fill();
        }
    }
    function tell(text) {
        toast.body = text;
        toast.show();
    }
    // The result of an import from Google Authenticator: too long for a toast.
    function explain(text) {
        importDialog.body = text;
        importDialog.show();
    }
    // Another app opened or shared an otpauth:// link: ask, after unlocking.
    function showOffer() {
        var name = _accounts.offerName();
        if (name == "")
            return;
        offerDialog.body = qsTr("Another app sent a two-step verification key for \"%1\". Add it? Only add keys you have just asked for yourself.").arg(name);
        offerDialog.show();
    }
    // The page on top lets go of the camera while the app is minimised or the screen is off:
    // an open viewfinder keeps the phone busy.
    property bool covered: false
    property bool asleep: false
    function updateCamera() {
        var page = nav.top;
        if (!page || !page.pauseCamera)
            return;
        if (covered || asleep)
            page.pauseCamera();
        else
            page.resumeCamera();
    }
    function appCovered() {
        covered = true;
        updateCamera();
    }
    function appShown() {
        covered = false;
        asleep = false;
        updateCamera();
    }
    function appAsleep() {
        asleep = true;
        updateCamera();
    }
    function appAwake() {
        asleep = false;
        updateCamera();
    }

    onPopTransitionEnded: {
        if (page.pauseCamera)
            page.pauseCamera();
        page.destroy();
    }
    function updateLock() {
        if (_accounts.state == "unlocked") {
            if (lockSheet.opened)
                lockSheet.close();
            nav.showOffer();
        } else {
            if (nav.top.pauseCamera)
                nav.top.pauseCamera();
            while (nav.count() > 1)
                nav.pop();
            if (!lockSheet.opened)
                lockSheet.open();
        }
    }
    onCreationCompleted: {
        Application.thumbnail.connect(nav.appCovered);
        Application.invisible.connect(nav.appCovered);
        Application.fullscreen.connect(nav.appShown);
        Application.asleep.connect(nav.appAsleep);
        Application.awake.connect(nav.appAwake);
        _accounts.stateChanged.connect(nav.updateLock);
        _accounts.offered.connect(nav.showOffer);
        _accounts.offerRefused.connect(nav.tell);
        nav.updateLock();
    }
}
