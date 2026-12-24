// SPDX-License-Identifier: MIT
#include "Accounts.h"

#include <QTextCodec>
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
    Accounts accounts;
    QmlDocument *qml = QmlDocument::create("asset:///main.qml").parent(&app);
    qml->setContextProperty("_accounts", &accounts);
    AbstractPane *root = qml->createRootObject<AbstractPane>();
    Application::instance()->setScene(root);
    return Application::exec();
}
