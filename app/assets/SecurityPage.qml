// SPDX-License-Identifier: MIT
import bb.cascades 1.4

Page {
    id: securityPage
    property string pending: ""
    property variant navPane // set by main.qml
    titleBar: TitleBar {
        title: qsTr("Settings")
    }
    attachedObjects: [
        ComponentDefinition {
            id: logPageDefinition
            source: "asset:///LogPage.qml"
        }
    ]
    function onPinDone(err) {
        if (pending != "")
            showResult(err);
    }
    onCreationCompleted: _accounts.pinDone.connect(securityPage.onPinDone)
    function showResult(err) {
        pending = "";
        oldPin.text = "";
        if (err == "") {
            newPin.text = "";
            repeat.text = "";
            status.text = qsTr("PIN changed.");
            status.textStyle.color = Color.Gray;
        } else {
            status.text = err;
            status.textStyle.color = Color.Red;
        }
    }
    ScrollView {
        Container {
            leftPadding: ui.du(3)
            rightPadding: ui.du(3)
            topPadding: ui.du(2)
            DropDown {
                title: qsTr("Ask for the PIN again")
                Option {
                    text: qsTr("At once")
                    description: qsTr("whenever the app is minimised")
                    value: 0
                    selected: _accounts.lockMinutes == 0
                }
                Option {
                    text: qsTr("After 1 minute")
                    value: 1
                    selected: _accounts.lockMinutes == 1
                }
                Option {
                    text: qsTr("After 5 minutes")
                    value: 5
                    selected: _accounts.lockMinutes == 5
                }
                Option {
                    text: qsTr("After 15 minutes")
                    value: 15
                    selected: _accounts.lockMinutes == 15
                }
                onSelectedValueChanged: _accounts.lockMinutes = selectedValue
            }
            Label {
                multiline: true
                text: qsTr("Counted from when you minimise the app. Closing the app always locks it.")
                textStyle.base: SystemDefaults.TextStyles.SmallText
            }
            Header {
                title: qsTr("Change PIN")
                topMargin: ui.du(3)
            }
            TextField {
                id: oldPin
                hintText: qsTr("Current PIN")
                inputMode: TextFieldInputMode.Password
            }
            TextField {
                id: newPin
                hintText: qsTr("New PIN")
                inputMode: TextFieldInputMode.Password
            }
            TextField {
                id: repeat
                hintText: qsTr("New PIN again")
                inputMode: TextFieldInputMode.Password
            }
            Button {
                horizontalAlignment: HorizontalAlignment.Fill
                text: qsTr("Change PIN")
                enabled: securityPage.pending == ""
                onClicked: {
                    if (_accounts.pinBusy)
                        return;
                    var err = _accounts.changePin(oldPin.text, newPin.text, repeat.text);
                    if (err != "") {
                        securityPage.showResult(err);
                        return;
                    }
                    securityPage.pending = "change";
                    status.text = qsTr("Please wait…");
                    status.textStyle.color = Color.Gray;
                }
            }
            Label {
                id: status
                multiline: true
            }
            Header {
                topMargin: ui.du(3)
                title: qsTr("Problem report")
            }
            Button {
                text: qsTr("Open the log")
                horizontalAlignment: HorizontalAlignment.Fill
                onClicked: securityPage.navPane.push(logPageDefinition.createObject())
            }
        }
    }
}
