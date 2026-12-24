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
        QTimer {
            id: workTimer
            singleShot: true
            interval: 60
            onTimeout: lockPage.doWork()
        },
        SystemDialog {
            id: eraseDialog
            title: qsTr("Forgot your PIN?")
            body: qsTr("Without the PIN the accounts cannot be opened. You can erase all accounts and start again; then you have to set up two-step verification again on each website (or use their recovery codes). This cannot be undone.")
            confirmButton.label: qsTr("Erase all")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (value == SystemUiResult.ConfirmButtonSelection)
                    _accounts.eraseAll();
            }
        }
    ]

    function start(what) {
        if (workTimer.active || pending != "")
            return;
        pending = what;
        status.text = qsTr("Please wait…");
        status.textStyle.color = Color.Gray;
        workTimer.start(); // let the text show before the PIN check, which takes about a second
    }
    function doWork() {
        var err = "";
        if (pending == "set")
            err = _accounts.setPin(pin.text, repeat.text);
        else
            err = _accounts.unlock(pin.text);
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
    onCreationCompleted: pin.requestFocus()
}
