// SPDX-License-Identifier: MIT
#include "Accounts.h"
#include "Feedback.h"

#include <QTextCodec>
#include <QTimer>
#include <QtDeclarative/qdeclarative.h>
#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/cascades/QmlDocument>

using namespace bb::cascades;

Q_DECL_EXPORT int main(int argc, char **argv)
{
    QTextCodec::setCodecForCStrings(QTextCodec::codecForName("UTF-8"));
    QTextCodec::setCodecForTr(QTextCodec::codecForName("UTF-8"));
    Application app(argc, argv);
    QCoreApplication::setOrganizationName("AuthBerry");
    QCoreApplication::setApplicationName("AuthBerry");
    qmlRegisterType<QTimer>("bb.cascades", 1, 0, "QTimer");
    Accounts accounts;
    QmlDocument *qml = QmlDocument::create("asset:///main.qml").parent(&app);
    qml->setContextProperty("_accounts", &accounts);
    Feedback feedback("akosjuhaszme+bb@gmail.com", "https://github.com/akosjuhaszme/authberry/issues/new/choose");
    qml->setContextProperty("_feedback", &feedback);
    AbstractPane *root = qml->createRootObject<AbstractPane>();
    Application::instance()->setScene(root);
    return Application::exec();
}
