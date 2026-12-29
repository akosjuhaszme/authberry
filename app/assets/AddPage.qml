// SPDX-License-Identifier: MIT
import bb.cascades 1.4

// For sites that show a key ("Can't scan? Enter this code") instead of, or
// next to, the QR code. Also accepts a pasted otpauth:// link.
Page {
    id: addPage
    titleBar: TitleBar {
        title: qsTr("Enter key")
        acceptAction: ActionItem {
            title: qsTr("Add")
            onTriggered: addPage.add()
        }
    }
    ScrollView {
        Container {
            leftPadding: ui.du(2)
            rightPadding: ui.du(2)
            topPadding: ui.du(2)
            TextField {
                id: issuerField
                hintText: qsTr("Service, e.g. GitHub")
            }
            TextField {
                id: labelField
                hintText: qsTr("Account, e.g. your e-mail (optional)")
            }
            TextField {
                id: secretField
                hintText: qsTr("Key, or a pasted otpauth:// link")
                inputMode: TextFieldInputMode.Password
                input.flags: TextInputFlag.SpellCheckOff | TextInputFlag.PredictionOff | TextInputFlag.AutoCapitalizationOff
            }
            Header {
                title: qsTr("Advanced (leave as is unless the site says otherwise)")
            }
            DropDown {
                id: digitsBox
                title: qsTr("Digits")
                Option {
                    text: "6"
                    value: 6
                    selected: true
                }
                Option {
                    text: "8"
                    value: 8
                }
            }
            DropDown {
                id: periodBox
                title: qsTr("Period")
                Option {
                    text: qsTr("30 seconds")
                    value: 30
                    selected: true
                }
                Option {
                    text: qsTr("60 seconds")
                    value: 60
                }
            }
            DropDown {
                id: algoBox
                title: qsTr("Algorithm")
                Option {
                    text: "SHA-1"
                    value: 0
                    selected: true
                }
                Option {
                    text: "SHA-256"
                    value: 1
                }
                Option {
                    text: "SHA-512"
                    value: 2
                }
            }
            Label {
                id: errorLabel
                visible: text != ""
                multiline: true
                textStyle.color: Color.Red
            }
        }
    }
    onCreationCompleted: _accounts.resetImport()
    function add() {
        var secret = secretField.text.trim();
        var err;
        if (secret.toLowerCase().indexOf("otpauth") == 0) {
            var result = _accounts.addScanned(secret);
            err = result.done ? "" : result.text;
            if (!result.error)
                secretField.text = "";
            if (result.done && result.text != "")
                nav.explain(result.text);
        } else
            err = _accounts.addManual(issuerField.text, labelField.text, secret,
                                      digitsBox.selectedValue, periodBox.selectedValue, algoBox.selectedValue);
        if (err == "") {
            secretField.text = "";
            nav.pop();
        } else {
            errorLabel.text = err;
        }
    }
}
