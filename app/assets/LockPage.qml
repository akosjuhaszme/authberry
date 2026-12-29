// SPDX-License-Identifier: MIT
// Shown in a sheet whenever the accounts are not unlocked: first to set a PIN, later to enter it.
import bb.cascades 1.4
import bb.system 1.2

Page {
    id: lockPage
    property bool setup: _accounts.state == "setup"
    property string pending: ""

    titleBar: TitleBar {
        title: lockPage.setup ? qsTr("Set a PIN") : qsTr("AuthBerry is locked")
    }
    attachedObjects: [
        SystemDialog {
            id: eraseDialog
            title: qsTr("Forgot your PIN?")
            body: qsTr("Without the PIN the accounts cannot be opened. You can erase all accounts and start again, then restore a backup file if you made one and know its password. Without a backup you have to set up two-step verification again on each website (or use their recovery codes). This cannot be undone.")
            confirmButton.label: qsTr("Erase all")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection)
                    _accounts.eraseAll();
            }
        }
    ]

    function start(what) {
        if (pending != "" || _accounts.pinBusy)
            return;
        var err = what == "set" ? _accounts.setPin(pin.text, repeat.text) : _accounts.unlock(pin.text);
        if (err != "") {
            showResult(err);
            return;
        }
        pending = what; // the check runs in the background, about a second
        status.text = qsTr("Please wait…");
        status.textStyle.color = Color.Gray;
    }
    function showResult(err) {
        pending = "";
        if (err == "") {
            pin.text = "";
            repeat.text = "";
            status.text = "";
        } else {
            status.text = err;
            status.textStyle.color = Color.Red;
            if (!setup)
                pin.text = "";
            pin.requestFocus();
        }
    }

    ScrollView {
        Container {
            leftPadding: ui.du(3)
            rightPadding: ui.du(3)
            topPadding: ui.du(3)
            Label {
                visible: lockPage.setup
                multiline: true
                text: qsTr("Your sign-in keys are encrypted with this PIN. You can use letters too; 6 or more characters is safer. If you forget it, the accounts cannot be recovered, so keep your websites' recovery codes somewhere safe.")
            }
            TextField {
                id: pin
                hintText: lockPage.setup ? qsTr("New PIN") : qsTr("PIN")
                inputMode: TextFieldInputMode.Password
                input.submitKey: lockPage.setup ? SubmitKey.Next : SubmitKey.Submit
                input.onSubmitted: {
                    if (lockPage.setup)
                        repeat.requestFocus();
                    else
                        lockPage.start("unlock");
                }
            }
            TextField {
                id: repeat
                visible: lockPage.setup
                hintText: qsTr("PIN again")
                inputMode: TextFieldInputMode.Password
                input.submitKey: SubmitKey.Submit
                input.onSubmitted: lockPage.start("set")
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: lockPage.setup ? qsTr("Set PIN") : qsTr("Unlock")
                enabled: lockPage.pending == ""
                onClicked: lockPage.start(lockPage.setup ? "set" : "unlock")
            }
            Label {
                id: status
                multiline: true
            }
            Button {
                visible: !lockPage.setup
                topMargin: ui.du(6)
                horizontalAlignment: HorizontalAlignment.Fill
                text: qsTr("Forgot PIN")
                onClicked: eraseDialog.show()
            }
        }
    }
    onCreationCompleted: {
        _accounts.pinDone.connect(lockPage.onPinDone);
        pin.requestFocus();
    }
    function onPinDone(err) {
        if (pending != "")
            showResult(err);
    }
}
