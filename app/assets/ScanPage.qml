// SPDX-License-Identifier: MIT
import bb.cascades 1.4
import bb.cascades.multimedia 1.2

// Reads the QR code a website shows when you turn on two-step verification, and the
// export codes of Google Authenticator (one or more QR codes with several accounts).
Page {
    id: scanPage
    property bool done: false
    property bool cameraOn: false

    function pauseCamera() {
        if (!cameraOn)
            return;
        cameraOn = false;
        camera.stopViewfinder();
        camera.close();
    }

    function resumeCamera() {
        if (cameraOn || done)
            return;
        cameraOn = true;
        camera.open(CameraUnit.Rear);
    }

    titleBar: TitleBar {
        title: qsTr("Scan QR code")
    }
    Container {
        layout: DockLayout {
        }
        Camera {
            id: camera
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            onCameraOpened: {
                if (!scanPage.cameraOn) { // paused while it was still opening
                    camera.close();
                    return;
                }
                getSettings(cameraSettings);
                cameraSettings.focusMode = CameraFocusMode.ContinuousAuto;
                applySettings(cameraSettings);
                camera.startViewfinder();
            }
            onCameraOpenFailed: hint.text = qsTr("The camera could not be opened (error %1).").arg(error)
            attachedObjects: [
                CameraSettings {
                    id: cameraSettings
                },
                BarcodeDetector {
                    id: detector
                    camera: camera
                    formats: BarcodeFormat.QrCode
                    onDetected: {
                        if (scanPage.done)
                            return;
                        var result = _accounts.addScanned(data);
                        if (result.done) {
                            scanPage.done = true;
                            scanPage.pauseCamera();
                            nav.pop();
                            if (result.text != "")
                                nav.explain(result.text);
                        } else {
                            hint.text = result.text;
                        }
                    }
                }
            ]
        }
        Label {
            id: hint
            text: qsTr("Point the camera at the QR code of a website, or of Google Authenticator (Transfer accounts > Export accounts).")
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Bottom
            multiline: true
            textStyle.color: Color.White
            textStyle.base: SystemDefaults.TextStyles.TitleText
        }
    }
    onCreationCompleted: {
        _accounts.resetImport();
        resumeCamera();
    }
}
