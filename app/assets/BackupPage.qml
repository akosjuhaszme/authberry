// SPDX-License-Identifier: MIT
// Save all accounts to an encrypted file, or add the accounts from such a file.
import bb.cascades 1.4
import bb.cascades.pickers 1.0

Page {
    id: backupPage
    property string pending: ""     // "save" or "restore" while one is running
    property string savedPath: ""
    property string restorePath: ""
    titleBar: TitleBar {
        title: qsTr("Backup")
    }
    attachedObjects: [
        FilePicker {
            id: picker
            title: qsTr("AuthBerry backup (.abk)")
            type: FileType.Other
            mode: FilePickerMode.Picker
            onFileSelected: {
                if (selectedFiles.length > 0)
                    backupPage.restorePath = selectedFiles[0];
            }
        }
    ]
    function show(label, ok, text) {
        label.text = text;
        label.textStyle.color = ok ? Color.Gray : Color.Red;
    }
    function onBackupDone(ok, text, path) {
        if (pending == "")
            return;
        var saving = pending == "save";
        pending = "";
        show(saving ? saveStatus : restoreStatus, ok, text);
        if (!ok)
            return;
        if (saving) {
            newPassword.text = "";
            repeat.text = "";
            savedPath = path;
            restorePath = path;
            last.text = _accounts.lastBackup();
        } else {
            password.text = "";
        }
    }
    function fileName(path) {
        return path.substring(path.lastIndexOf("/") + 1);
    }
    onCreationCompleted: {
        _accounts.backupDone.connect(backupPage.onBackupDone);
        restorePath = _accounts.newestBackup();
        last.text = _accounts.lastBackup();
    }
    ScrollView {
        Container {
            leftPadding: ui.du(3)
            rightPadding: ui.du(3)
            topPadding: ui.du(2)
            bottomPadding: ui.du(3)
            Header {
                title: qsTr("Save a backup")
            }
            Label {
                id: last
                multiline: true
                textStyle.base: SystemDefaults.TextStyles.SmallText
            }
            Label {
                multiline: true
                text: qsTr("All accounts go into one encrypted file with a password of its own. Choose a long password, not your PIN: whoever gets the file can try to guess it.")
            }
            Label {
                multiline: true
                textStyle.fontWeight: FontWeight.Bold
                text: qsTr("If you forget this password, nobody can open the backup. There is no way to recover it.")
            }
            TextField {
                id: newPassword
                hintText: qsTr("Backup password (at least 10 characters)")
                inputMode: TextFieldInputMode.Password
            }
            TextField {
                id: repeat
                hintText: qsTr("Backup password again")
                inputMode: TextFieldInputMode.Password
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: qsTr("Save backup")
                enabled: backupPage.pending == ""
                onClicked: {
                    var err = _accounts.saveBackup(newPassword.text, repeat.text);
                    if (err != "") {
                        backupPage.show(saveStatus, false, err);
                        return;
                    }
                    backupPage.pending = "save";
                    backupPage.show(saveStatus, true, qsTr("Saving and checking, this takes a few seconds…"));
                }
            }
            Label {
                id: saveStatus
                visible: text != ""
                multiline: true
            }
            Button {
                visible: backupPage.savedPath != ""
                horizontalAlignment: HorizontalAlignment.Fill
                text: qsTr("Share the file")
                onClicked: _accounts.shareBackup(backupPage.savedPath)
            }
            Header {
                topMargin: ui.du(4)
                title: qsTr("Restore a backup")
            }
            Label {
                multiline: true
                text: qsTr("Adds the accounts that are missing here. Accounts already in the app are never changed or removed.")
            }
            Label {
                multiline: true
                text: backupPage.restorePath != "" ? qsTr("File: %1").arg(backupPage.fileName(backupPage.restorePath)) : qsTr("No backup found in Documents/AuthBerry.")
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: qsTr("Choose another file")
                enabled: backupPage.pending == ""
                onClicked: picker.open()
            }
            TextField {
                id: password
                hintText: qsTr("Password of this backup")
                inputMode: TextFieldInputMode.Password
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: qsTr("Restore")
                enabled: backupPage.pending == "" && backupPage.restorePath != ""
                onClicked: {
                    var err = _accounts.restoreBackup(backupPage.restorePath, password.text);
                    if (err != "") {
                        backupPage.show(restoreStatus, false, err);
                        return;
                    }
                    backupPage.pending = "restore";
                    backupPage.show(restoreStatus, true, qsTr("Please wait…"));
                }
            }
            Label {
                id: restoreStatus
                visible: text != ""
                multiline: true
            }
        }
    }
}
