// SPDX-License-Identifier: MIT
import bb.cascades 1.4
import bb.cascades.multimedia 1.2

// Reads the QR code a website shows when you turn on two-step verification.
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
                        var err = _accounts.addUri(data);
                        if (err == "") {
                            scanPage.done = true;
                            scanPage.pauseCamera();
                            nav.pop();
                        } else {
                            hint.text = err;
                        }
                    }
                }
            ]
        }
        Label {
            id: hint
            text: qsTr("Point the camera at the QR code.")
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Bottom
            multiline: true
            textStyle.color: Color.White
            textStyle.base: SystemDefaults.TextStyles.TitleText
        }
    }
    onCreationCompleted: resumeCamera()
}
