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
            id: logPageDefinition
            source: "asset:///LogPage.qml"
        },
        ComponentDefinition {
            id: securityPageDefinition
            source: "asset:///SecurityPage.qml"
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
            onTriggered: nav.push(aboutPageDefinition.createObject())
        }
        actions: [
            ActionItem {
                title: qsTr("Lock now")
                onTriggered: _accounts.lock()
            },
            ActionItem {
                title: qsTr("PIN and lock")
                onTriggered: nav.push(securityPageDefinition.createObject())
            },
            ActionItem {
                title: qsTr("Log")
                onTriggered: nav.push(logPageDefinition.createObject())
            }
        ]
    }

    Page {
        id: page
        titleBar: TitleBar {
            title: "AuthBerry"
        }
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
                    text: qsTr("No accounts yet. Turn on two-step verification on a website, then scan the QR code it shows, or type in the key.")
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
                                        onTriggered: row.ListItem.view.copyAt(row.ListItem.indexPath[0])
                                    }
                                    ActionItem {
                                        title: qsTr("Rename")
                                        onTriggered: row.ListItem.view.renameAt(row.ListItem.indexPath[0])
                                    }
                                    ActionItem {
                                        title: qsTr("Move up")
                                        onTriggered: row.ListItem.view.moveAt(row.ListItem.indexPath[0], -1)
                                    }
                                    ActionItem {
                                        title: qsTr("Move down")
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
                    if (_accounts.copyCode(i)) {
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
    function updateLock() {
        if (_accounts.state == "unlocked") {
            if (lockSheet.opened)
                lockSheet.close();
        } else {
            while (nav.count() > 1)
                nav.pop();
            if (!lockSheet.opened)
                lockSheet.open();
        }
    }
    onCreationCompleted: {
        _accounts.stateChanged.connect(nav.updateLock);
        nav.updateLock();
    }
}
